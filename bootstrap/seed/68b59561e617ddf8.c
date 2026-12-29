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
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km7q0ie45th_t;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { unsigned __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_t9p38b040grms;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; uint32_t f2; } gm_tba3spc7ecv13;
typedef struct { void * f0; void * f1; void * f2; } gm_tbbqefuhv2r8h;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; } gm_t2i8ne5ibd7v4;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; gm_b16_8 f2; uint8_t f3; uint8_t f4; uint8_t pe[6]; } gm_t91vm1g0k2rpm;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9p38b040grms) == 32 && _Alignof(gm_t9p38b040grms) == 16 && offsetof(gm_t9p38b040grms, f0) == 0 && offsetof(gm_t9p38b040grms, f1) == 16, "layout of `?u128`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tba3spc7ecv13) == 12 && _Alignof(gm_tba3spc7ecv13) == 4 && offsetof(gm_tba3spc7ecv13, f0) == 0 && offsetof(gm_tba3spc7ecv13, f1) == 4 && offsetof(gm_tba3spc7ecv13, f2) == 8, "layout of `Taken`");
_Static_assert(sizeof(gm_tbbqefuhv2r8h) == 24 && _Alignof(gm_tbbqefuhv2r8h) == 8 && offsetof(gm_tbbqefuhv2r8h, f0) == 0 && offsetof(gm_tbbqefuhv2r8h, f1) == 8 && offsetof(gm_tbbqefuhv2r8h, f2) == 16, "layout of `Arm`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_b16_8 a[4]; } gm_tdmi4fk9nhqa7;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tep2drsl9408b;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
typedef struct { gm_tba3spc7ecv13 f0; uint8_t f1; uint8_t pe[3]; } gm_tf38rotgtqq79;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; } gm_thsh8t5u55gps;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_t3mf58gv9kf3n v1; } f1; } gm_tlr9dp305htm7;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 a[1]; } gm_tpmdr2hmdhsqr;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_b16_8 v1; } f1; } gm_tvbp5g7fh5fh0;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t2i8ne5ibd7v4) == 16 && _Alignof(gm_t2i8ne5ibd7v4) == 4 && offsetof(gm_t2i8ne5ibd7v4, f0) == 0 && offsetof(gm_t2i8ne5ibd7v4, f1) == 4, "layout of `(ty: Ty, span: Span)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_t91vm1g0k2rpm) == 40 && _Alignof(gm_t91vm1g0k2rpm) == 8 && offsetof(gm_t91vm1g0k2rpm, f0) == 0 && offsetof(gm_t91vm1g0k2rpm, f1) == 4 && offsetof(gm_t91vm1g0k2rpm, f2) == 16 && offsetof(gm_t91vm1g0k2rpm, f3) == 32 && offsetof(gm_t91vm1g0k2rpm, f4) == 33, "layout of `NumericObligation`");
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
typedef struct { gm_tep2drsl9408b f0; uint8_t f1; uint8_t pe[7]; } gm_tdlpv0q69lov1;
_Static_assert(sizeof(gm_tdmi4fk9nhqa7) == 64 && _Alignof(gm_tdmi4fk9nhqa7) == 8 && offsetof(gm_tdmi4fk9nhqa7, a) == 0, "layout of `[4]string`");
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tep2drsl9408b) == 24 && _Alignof(gm_tep2drsl9408b) == 8 && offsetof(gm_tep2drsl9408b, f0) == 0 && offsetof(gm_tep2drsl9408b, f1) == 16, "layout of `(addr: string, t: Ty)`");
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tf38rotgtqq79) == 16 && _Alignof(gm_tf38rotgtqq79) == 4 && offsetof(gm_tf38rotgtqq79, f0) == 0 && offsetof(gm_tf38rotgtqq79, f1) == 12, "layout of `?(signed: bool, min: u32, max: u32)`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thsh8t5u55gps) == 20 && _Alignof(gm_thsh8t5u55gps) == 4 && offsetof(gm_thsh8t5u55gps, f0) == 0 && offsetof(gm_thsh8t5u55gps, f1) == 4 && offsetof(gm_thsh8t5u55gps, f2) == 8, "layout of `(from: Ty, to: Ty, span: Span)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2i8ne5ibd7v4 v0; gm_thsh8t5u55gps v1; gm_t2i8ne5ibd7v4 v2; gm_t91vm1g0k2rpm v3; } f1; } gm_tpm220j5qhjke;
_Static_assert(sizeof(gm_tpmdr2hmdhsqr) == 16 && _Alignof(gm_tpmdr2hmdhsqr) == 8 && offsetof(gm_tpmdr2hmdhsqr, a) == 0, "layout of `[1]string`");
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tvbp5g7fh5fh0) == 24 && _Alignof(gm_tvbp5g7fh5fh0) == 8 && offsetof(gm_tvbp5g7fh5fh0, f0) == 0 && offsetof(gm_tvbp5g7fh5fh0, f1) == 8, "layout of `LiftResult`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdlpv0q69lov1) == 32 && _Alignof(gm_tdlpv0q69lov1) == 8 && offsetof(gm_tdlpv0q69lov1, f0) == 0 && offsetof(gm_tdlpv0q69lov1, f1) == 24, "layout of `?(variants: []VariantDef, tag: Ty)`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tpm220j5qhjke) == 48 && _Alignof(gm_tpm220j5qhjke) == 8 && offsetof(gm_tpm220j5qhjke, f0) == 0 && offsetof(gm_tpm220j5qhjke, f1) == 8, "layout of `Obligation`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { gm_tbil905j7kv47 a[2]; } gm_tbm7ht09h2v7b;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbil905j7kv47 f2; } gm_tn8h8p6g79tcs;
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
_Static_assert(sizeof(gm_tbm7ht09h2v7b) == 96 && _Alignof(gm_tbm7ht09h2v7b) == 8 && offsetof(gm_tbm7ht09h2v7b, a) == 0, "layout of `[2]Int`");
_Static_assert(sizeof(gm_tn8h8p6g79tcs) == 72 && _Alignof(gm_tn8h8p6g79tcs) == 8 && offsetof(gm_tn8h8p6g79tcs, f0) == 0 && offsetof(gm_tn8h8p6g79tcs, f1) == 16 && offsetof(gm_tn8h8p6g79tcs, f2) == 24, "layout of `VariantDef`");
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
struct gm_fr_add_label_50fj7vv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_bits_lr3of4i {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint64_t ret;
};
struct gm_fr_byte_char_error_35ma0p6 {
    gm_frame h;
    gm_tbil905j7kv47 l2; /* v */
    gm_t4gut2c9fj1kt l5; /* d */
    gm_b0_1 ret;
};
struct gm_fr_check_obligation_ss66lhk {
    gm_frame h;
    gm_tpm220j5qhjke l1; /* o */
    void * l2; /* tys */
    gm_t4gut2c9fj1kt l6; /* d */
    gm_tdmi4fk9nhqa7 l14; /* <temporary array> */
    gm_tdmi4fk9nhqa7 l15; /* <temporary array> */
    gm_trqfvmjtt4sij l27; /* parts */
    gm_t91vm1g0k2rpm l34; /* n */
    gm_b0_1 ret;
};
struct gm_fr_clear_a02qt6l {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_clear_p214f4b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_cmp_i1knrgu {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    int32_t ret;
};
struct gm_fr_compare_uncu8t8 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    int32_t ret;
};
struct gm_fr_conversion_ok_qftumna {
    gm_frame h;
    uint8_t ret;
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
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jbu9fo3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r81t436 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_eq_60fjn21 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    uint8_t ret;
};
struct gm_fr_eq_ceufbo4 {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* a */
    gm_t5sshbe29di0m l1; /* b */
    uint8_t ret;
};
struct gm_fr_equal_78mfdqc {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    uint8_t ret;
};
struct gm_fr_error_89glhjr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_error_9huj44a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_error_count_omtt6qd {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_error_expr_o6qt7e2 {
    gm_frame h;
    void * ret;
};
struct gm_fr_error_ki8i3k6 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_fin_cond_32pmhkp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fin_expr_rk98p2r {
    gm_frame h;
    void * l0; /* cx */
    gm_t710lsrq1m8gk l8; /* x */
    gm_tbil905j7kv47 l14; /* v */
    gm_t4gut2c9fj1kt l15; /* d */
    gm_b0_1 ret;
};
struct gm_fr_fin_float_9k2be5v {
    gm_frame h;
    gm_t5sshbe29di0m l2; /* r */
    gm_b0_1 ret;
};
struct gm_fr_fin_pat_92m9fnd {
    gm_frame h;
    void * l0; /* cx */
    gm_tbil905j7kv47 l2; /* lo */
    gm_tbil905j7kv47 l3; /* hi */
    gm_tbm7ht09h2v7b l4; /* <tmp> */
    gm_tbil905j7kv47 l7; /* v */
    gm_b0_1 ret;
};
struct gm_fr_finalize_k1g9q48 {
    gm_frame h;
    gm_tpm220j5qhjke l13; /* o */
    gm_b0_1 ret;
};
struct gm_fr_fn_020eo6n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_513k31a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_9a1fl4j {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_l0sp0te {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_095q43u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_2d2knap {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_407qqln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5k1v0hr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_61q4vm1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7ja8q3l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8vjsods {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c5b6tc3 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_du48r1i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ebi1ob2 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_ff04b4o {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gi4f67m {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_i1v5tqv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_i8teo07 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_iqm6gco {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_isu6baa {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_ivdm7m9 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_ja2c5em {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lhid49k {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ns6dben {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_o9tvoie {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_qm09p7m {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_sl0efd0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_teush0i {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_from_int_ofjuoqh {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* i */
    gm_t5sshbe29di0m ret;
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
struct gm_fr_has_payload_4er6cr7 {
    gm_frame h;
    gm_tn8h8p6g79tcs l3; /* v */
    uint8_t ret;
};
struct gm_fr_int_range_jdeefnh {
    gm_frame h;
    gm_tf38rotgtqq79 ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_integer_ab2ohk2 {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    uint8_t ret;
};
struct gm_fr_is_unit_n83ttnb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_literal_core_ii46ie6 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_lossless_a54o69s {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_note_char_u3pd81h {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_numeric_v4pf9o5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_0mk7udh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_kiclmcn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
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
struct gm_fr_regrow_8skjmj4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_v0p8ic9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_settle_h9ikvs5 {
    gm_frame h;
    gm_t88rcucg1b7uk l6; /* src */
    uint8_t l7; /* mentioned */
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_show_8uijkbs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_fsnl6fa {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_int_ub6npub {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* v */
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_show_rat_1s624db {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_to_f32_8bnhsji {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    float ret;
};
struct gm_fr_to_f64_4avhrht {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    double ret;
};
struct gm_fr_to_float_o1iop8t {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    double ret;
};
struct gm_fr_to_u128_6mpj0l5 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_t9p38b040grms ret;
};
struct gm_fr_to_u64_m01t1da {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_to_u64_r5ea3is {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_walk_v858co7 {
    gm_frame h;
    void * l0; /* s */
    gm_closure l2; /* f */
    gm_tlehlk3mrhb8h l3; /* k */
    gm_b0_1 ret;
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
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqs65r2l0loh(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_apply_fallbacks_gcbql0t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_apply_fallbacks_gcbql0t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_apply_steps_fd8cr97(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_apply_steps_fd8cr97_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint64_t gm_f_bit_len_d9k8v6t(const void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_struct_ty_l1kjtap(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_byte_char_error_35ma0p6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_byte_char_error_35ma0p6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_const_index_ur2ucl9(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_const_index_ur2ucl9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_const_slice_51ra88c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_const_slice_51ra88c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_deferred_match_742e2u5(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_deferred_match_742e2u5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_obligation_ss66lhk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_obligation_ss66lhk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_clear_a02qt6l(void * a0);
inline __attribute__((aligned(4))) void gm_f_clear_p214f4b(void * a0);
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1);
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_conversion_ok_qftumna(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2, uint64_t a3);
__attribute__((aligned(4))) uint8_t gm_f_converts_s0g6ok6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_converts_s0g6ok6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jbu9fo3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void);
inline __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_eq_ceufbo4(const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_equal_78mfdqc(const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_error_count_omtt6qd(void * a0);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) double gm_f_f16_value_42vkfhl(uint16_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fin_cond_32pmhkp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fin_cond_32pmhkp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fin_expr_rk98p2r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fin_expr_rk98p2r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fin_float_9k2be5v(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, uint8_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_fin_float_9k2be5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, uint8_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_fin_pat_92m9fnd(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fin_pat_92m9fnd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_finalize_k1g9q48(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_finalize_k1g9q48_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_toceffb697p0u gm_f_fixed_by_afiovc1(void * a0, void * a1, gm_csguankko4lmhd a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_020eo6n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_513k31a(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_9a1fl4j(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_l0sp0te(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_for_each_component_o5cuh7c(void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_for_each_subpat_arlrtrm(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_095q43u(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_095q43u_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2d2knap(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2d2knap_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_407qqln(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_407qqln_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_61q4vm1(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_61q4vm1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7ja8q3l(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7ja8q3l_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8vjsods(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8vjsods_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c5b6tc3(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c5b6tc3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_du48r1i(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_du48r1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ebi1ob2(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ebi1ob2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ff04b4o(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ff04b4o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gi4f67m(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gi4f67m_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i1v5tqv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i1v5tqv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i8teo07(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i8teo07_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ig8f8pl(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ig8f8pl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iqm6gco(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iqm6gco_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_isu6baa(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_isu6baa_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ivdm7m9(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ivdm7m9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ja2c5em(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ja2c5em_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lhid49k(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lhid49k_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ns6dben(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ns6dben_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o9tvoie(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o9tvoie_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qm09p7m(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qm09p7m_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sl0efd0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sl0efd0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_teush0i(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_teush0i_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_from_f64_1parp9j(void *gm_out, void *env, gm_node *cx, gm_node *inst, double a0);
__attribute__((aligned(4))) void gm_f_from_f64_1parp9j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, double a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) uint8_t gm_f_has_ord_1io9knm(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_has_payload_4er6cr7(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_hidden_reason_9q2q4h5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_hidden_reason_9q2q4h5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2);
__attribute__((aligned(4))) uint8_t gm_f_int_fits_imbqv0c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_int_fits_imbqv0c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_tf38rotgtqq79 gm_f_int_range_jdeefnh(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_ab2ohk2(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_plain_n60iihm(void * a0, gm_csguankko4lmhd a1, uint64_t a2);
__attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_s66djm7(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_lift_variant_ptko7np(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_lift_variant_ptko7np_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_literal_core_ii46ie6(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_lossless_a54o69s(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) void gm_f_low128_j3ssqrq(void *gm_out, const void * a0);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_4n5ua3o(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_char_u3pd81h(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_char_u3pd81h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint8_t gm_f_numeric_v4pf9o5(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint64_t gm_f_pack_ieee_sssgvfm(void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint64_t gm_f_pack_ieee_sssgvfm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint8_t gm_f_param_has_2r09oc7(void * a0, uint32_t a1, gm_t9qkh0rsooc8d a2);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_h9ikvs5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_h9ikvs5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_vars_vpp9ov6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_vars_vpp9ov6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_rat_1s624db(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_rat_1s624db_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) float gm_f_to_f32_8bnhsji(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) float gm_f_to_f32_8bnhsji_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) double gm_f_to_float_o1iop8t(void *env, gm_node *cx, gm_node *inst, const void * a0, uint16_t a1);
inline __attribute__((aligned(4))) double gm_f_to_float_o1iop8t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, uint16_t a1);
inline __attribute__((aligned(4))) void gm_f_to_u128_6mpj0l5(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da(const void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is(const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void gm_f_union_variants_a7khaqp(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_var_kind_1sl5sig(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_var_kind_1sl5sig_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_walk_v858co7(void * a0, gm_csguankko4lmhd a1, gm_closure a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_v26t591(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_v26t591_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern const gm_km7q0ie45th_t gm_km7q0ie45th[1] __attribute__((aligned(8)));
extern const uint8_t gm_s02419ud122hi[8];
extern const uint8_t gm_s03s7smc9pnp4[8];
extern const uint8_t gm_s117vpht2ap2c[34];
extern const uint8_t gm_s2igul7hf09t2[55];
extern const uint8_t gm_s5n7j87m9k09e[36];
extern const uint8_t gm_s75gqsar0656b[50];
extern const uint8_t gm_s794tb9qjlq1h[42];
extern const uint8_t gm_s7f68g16j7a3o[6];
extern const uint8_t gm_s7s25m3nlrif2[6];
extern const uint8_t gm_s8do5bq6atbr2[188];
extern const uint8_t gm_s95cbsclgo7gk[36];
extern const uint8_t gm_s9jrvf2ogt807[17];
extern const uint8_t gm_s9tjtf1373ti5[5];
extern const uint8_t gm_sapo478crafsp[47];
extern const uint8_t gm_savtbnmf9bjnr[17];
extern const uint8_t gm_sbanjlvk3n14i[4];
extern const uint8_t gm_sd9r0l17bbuoe[5];
extern const uint8_t gm_sfrjcsmisriv1[3];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sgbib360sn2mu[131];
extern const uint8_t gm_sgpahsg79gte4[26];
extern const uint8_t gm_sgujtgfflv5dk[8];
extern const uint8_t gm_sh0adpq1lnkpj[40];
extern const uint8_t gm_sh57gpir0vvh2[24];
extern const uint8_t gm_siflgunfq3r7b[11];
extern const uint8_t gm_sjb60mo5hejk2[6];
extern const uint8_t gm_sjcocjnsa7u7g[85];
extern const uint8_t gm_sjirdmoe0hp1g[80];
extern const uint8_t gm_sjrvlb7869u1f[57];
extern const uint8_t gm_sks5ueb3h9e10[24];
extern const uint8_t gm_sl85di9lce6ej[128];
extern const uint8_t gm_sllaecjankikg[63];
extern const uint8_t gm_smfcg1br7cqb0[5];
extern const uint8_t gm_snoj0t5lf2lht[4];
extern const uint8_t gm_snqm9b8h9b70a[120];
extern const uint8_t gm_sq89uknu8mulu[8];
extern const uint8_t gm_sqlp5qu42o606[11];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr8du5b2u9c7v[33];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcoov8ipalkii5[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcseljft758gtd[];
extern const uint8_t gm_sruk98mc5gf6c[44];
extern const uint8_t gm_sub4l1sjl3q6o[66];
extern const uint8_t gm_sub9rknupld7d[52];
extern const uint8_t gm_svknltl22rlbs[9];
extern const gm_tmpl gm_tpl1dirc8ldrsao;
extern const gm_tmpl gm_tpl1ige45obm306;
extern const gm_tmpl gm_tpl1rfj3tqlepqo;
extern const gm_tmpl gm_tpl4r3nb3bvll23;
extern const gm_tmpl gm_tpl57cbaklhraah;
extern const gm_tmpl gm_tpl6ih523lg42o0;
extern const gm_tmpl gm_tpl9v8qcr7jilen;
extern const gm_tmpl gm_tplc9tp23qd34hn;
extern const gm_tmpl gm_tplcbc0rm8gc6d9;
extern const gm_tmpl gm_tplcs33nfcb37s3;
extern const gm_tmpl gm_tplf579fe8ol0qp;
extern const gm_tmpl gm_tplh05i67kfcnal;
extern const gm_tmpl gm_tplj2fkvs2pglcq;
extern const gm_tmpl gm_tpllgrg03l2v74l;
extern const gm_tmpl gm_tpllnpq25q3a5a4;
extern const gm_tmpl gm_tpllo1j5d36u8hp;
extern const gm_tmpl gm_tplmghq7vvcvnvi;
extern const gm_tmpl gm_tplnkb386hrc6va;
extern const gm_tmpl gm_tplr0qnbmgpa2m5;
extern const gm_tmpl gm_tpltt9gd20e1v7c;
extern const gm_tmpl gm_tplu2tisf3oaee8;
extern const gm_tmpl gm_tpluue9jh13g9df;
extern const gm_tmpl gm_tplvle6f1rmlmjh;
extern const gm_tmpl gm_tplvpehcchgo971;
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
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eqs65r2l0loh(const uint8_t *a, const uint8_t *b) {
    if (a[4] != b[4]) return false;
    return !a[4] || gm_eq9m6mvtmgde(a, b);
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_add_label_50fj7vv F;
    void * gm_l0; /* d */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 40);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_tbgd14esf0jvi t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b0_1 t7 = gm_f_push_kiclmcn((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_add_label_50fj7vv F;
    void * gm_l0; /* d */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 40);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_tbgd14esf0jvi t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b0_1 t7 = gm_f_push_kiclmcn_sso7d0d((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_note_46v502s F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* note */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 80);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_note_46v502s F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* note */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 80);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_clear_a02qt6l(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_a02qt6l F;
    void * gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint64_t t6 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t7 = (uintptr_t)((uint64_t)0ULL);
    if (t6 > t7 || t7 > (uintptr_t)t5) gm_trap_slice(t6, t7, t5, gm_srcrgc9bkquf6nr, 155, 15);
    uint64_t t8 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_clear_p214f4b(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_p214f4b F;
    void * gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint64_t t6 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t7 = (uintptr_t)((uint64_t)0ULL);
    if (t6 > t7 || t7 > (uintptr_t)t5) gm_trap_slice(t6, t7, t5, gm_srcrgc9bkquf6nr, 155, 15);
    uint64_t t8 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 20)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cmp_i1knrgu F;
    GM_STACK_CHECK_SHALLOW(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t t2 = gm_f_compare_uncu8t8(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_compare_uncu8t8 F;
    int32_t gm_l2; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t gm_l3;
    int32_t gm_l4;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (!(t2 == t3));
    if (t4) {
        uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)a0));
        if (t5) {
            gm_l3 = ((int32_t)-1LL);
        } else {
            gm_l3 = ((int32_t)1LL);
        }
        int32_t t6 = gm_l3;
        F.ret = t6;
        goto gm_fret;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
    int32_t t11 = gm_f_mag_cmp_4n5ua3o(t8, t10);
    gm_l2 = t11;
    uint8_t t12 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t12) {
        int32_t t13 = gm_l2;
        if (t13 == ((int32_t)-2147483648LL)) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 174, 22);
        int32_t t14 = (int32_t)((uint32_t)0 - (uint32_t)t13);
        gm_l4 = t14;
    } else {
        int32_t t15 = gm_l2;
        gm_l4 = t15;
    }
    int32_t t16 = gm_l4;
    F.ret = t16;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_emit_dph5v1e F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_b0_1 t5 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t4, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_emit_dph5v1e F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_b0_1 t5 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t4, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_g3tddrb_2 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jbu9fo3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jbu9fo3 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_r81t436 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 12)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eq_60fjn21 F;
    GM_STACK_CHECK_SHALLOW(&F, 3u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = gm_f_equal_78mfdqc(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_eq_ceufbo4(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eq_ceufbo4 F;
    GM_STACK_CHECK(&F, 6u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l2;
    {
        uint8_t t2 = gm_f_eq_60fjn21(&(*(gm_tbil905j7kv47 *)((uint8_t *)a0)), &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
        if (t2) {
            uint8_t t3 = gm_f_eq_60fjn21(&(*(gm_tbil905j7kv47 *)(((uint8_t *)a0) + 48)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)a1) + 48)));
            gm_l2 = t3;
        } else {
            gm_l2 = ((uint8_t)0);
        }
    }
    uint8_t t4 = gm_l2;
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_equal_78mfdqc(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_equal_78mfdqc F;
    GM_STACK_CHECK_SHALLOW(&F, 7u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t t2 = gm_f_compare_uncu8t8(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
    uint8_t t3 = ((t2 == ((int32_t)0LL)));
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_error_9huj44a F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* msg */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_b0_1 t6 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t3, t4, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_error_9huj44a F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* msg */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_b0_1 t6 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t3, t4, t5);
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
inline __attribute__((aligned(4))) uint64_t gm_f_error_count_omtt6qd(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_error_count_omtt6qd F;
    void * gm_l0; /* ds */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 48));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_error_expr_o6qt7e2 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_f_empty_slice_g3tddrb_2();
    gm_tl874t2atnlh3 t6 = gm_l1;
    gm_t2utdmquh0c0o t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)36ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t5);
    void * t8 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t4, &t7, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_error_expr_o6qt7e2 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_error_ki8i3k6_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_f_empty_slice_g3tddrb_2();
    gm_tl874t2atnlh3 t6 = gm_l1;
    gm_t2utdmquh0c0o t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)36ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t5);
    void * t8 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t4, &t7, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_020eo6n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_020eo6n F;
    gm_t88rcucg1b7uk gm_l0; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 13u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_settle_h9ikvs5 *)((&F.h)->up))->l6));
    uint8_t t4 = (gm_eq9m6mvtmgde(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_settle_h9ikvs5 *)((&F.h)->up))->l7), ((uint8_t)1));
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_513k31a(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_513k31a F;
    void * gm_l0; /* q */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_fin_pat_92m9fnd *)((&F.h)->up))->l0));
    void * t3 = gm_l0;
    gm_b0_1 t4 = gm_f_fin_pat_92m9fnd((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_9a1fl4j(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_9a1fl4j F;
    gm_t88rcucg1b7uk gm_l0; /* c */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_walk_v858co7 *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t3 = gm_l0;
    gm_closure t4 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_walk_v858co7 *)((&F.h)->up))->l2));
    gm_f_walk_v858co7(t2, GM_CONV(gm_csguankko4lmhd, t3), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_l0sp0te(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_l0sp0te F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_fin_expr_rk98p2r *)((&F.h)->up))->l0));
    void * t3 = gm_l0;
    gm_b0_1 t4 = gm_f_fin_expr_rk98p2r((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_095q43u(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_095q43u F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sruk98mc5gf6c));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(43));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmghq7vvcvnvi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_095q43u_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_095q43u F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sruk98mc5gf6c));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(43));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmghq7vvcvnvi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2d2knap(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_2d2knap F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjcocjnsa7u7g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(84));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4r3nb3bvll23), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2d2knap_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_2d2knap F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjcocjnsa7u7g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(84));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4r3nb3bvll23), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_407qqln(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_407qqln F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd9r0l17bbuoe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvpehcchgo971), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_407qqln_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_407qqln F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd9r0l17bbuoe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvpehcchgo971), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_5k1v0hr F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_savtbnmf9bjnr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvle6f1rmlmjh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_5k1v0hr F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_savtbnmf9bjnr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvle6f1rmlmjh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_61q4vm1(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_61q4vm1 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqlp5qu42o606));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllnpq25q3a5a4), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_61q4vm1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_61q4vm1 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqlp5qu42o606));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllnpq25q3a5a4), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7ja8q3l(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7ja8q3l F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjrvlb7869u1f));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(56));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl57cbaklhraah), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7ja8q3l_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7ja8q3l F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjrvlb7869u1f));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(56));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl57cbaklhraah), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8vjsods(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_8vjsods F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8do5bq6atbr2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(187));
    gm_b16_8 t4 = gm_f_format_ig8f8pl((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6ih523lg42o0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8vjsods_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_8vjsods F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8do5bq6atbr2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(187));
    gm_b16_8 t4 = gm_f_format_ig8f8pl_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6ih523lg42o0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c5b6tc3(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c5b6tc3 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sh0adpq1lnkpj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(39));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl1dirc8ldrsao), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c5b6tc3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c5b6tc3 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sh0adpq1lnkpj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(39));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl1dirc8ldrsao), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_du48r1i(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_du48r1i F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sub9rknupld7d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(51));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplr0qnbmgpa2m5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_du48r1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_du48r1i F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sub9rknupld7d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(51));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplr0qnbmgpa2m5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ebi1ob2(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ebi1ob2 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl85di9lce6ej));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(127));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplf579fe8ol0qp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ebi1ob2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ebi1ob2 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl85di9lce6ej));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(127));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplf579fe8ol0qp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ff04b4o(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ff04b4o F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sub4l1sjl3q6o));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(65));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplcbc0rm8gc6d9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ff04b4o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ff04b4o F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sub4l1sjl3q6o));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(65));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplcbc0rm8gc6d9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gi4f67m(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_gi4f67m F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2igul7hf09t2));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(54));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplcs33nfcb37s3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gi4f67m_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_gi4f67m F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2igul7hf09t2));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(54));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplcs33nfcb37s3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i1v5tqv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_i1v5tqv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s75gqsar0656b));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu2tisf3oaee8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i1v5tqv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_i1v5tqv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s75gqsar0656b));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu2tisf3oaee8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i8teo07(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_i8teo07 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgbib360sn2mu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(130));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplnkb386hrc6va), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i8teo07_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_i8teo07 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgbib360sn2mu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(130));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplnkb386hrc6va), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iqm6gco(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_iqm6gco F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sapo478crafsp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(46));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplc9tp23qd34hn), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iqm6gco_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_iqm6gco F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sapo478crafsp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(46));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplc9tp23qd34hn), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_isu6baa(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_isu6baa F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5n7j87m9k09e));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpluue9jh13g9df), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_isu6baa_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_isu6baa F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5n7j87m9k09e));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpluue9jh13g9df), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ivdm7m9(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ivdm7m9 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s117vpht2ap2c));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplj2fkvs2pglcq), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ivdm7m9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ivdm7m9 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s117vpht2ap2c));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplj2fkvs2pglcq), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ja2c5em(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ja2c5em F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9jrvf2ogt807));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tpltt9gd20e1v7c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ja2c5em_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ja2c5em F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9jrvf2ogt807));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpltt9gd20e1v7c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lhid49k(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lhid49k F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s95cbsclgo7gk));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplh05i67kfcnal), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lhid49k_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lhid49k F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s95cbsclgo7gk));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplh05i67kfcnal), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ns6dben(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ns6dben F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgpahsg79gte4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(25));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9v8qcr7jilen), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ns6dben_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ns6dben F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgpahsg79gte4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(25));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9v8qcr7jilen), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o9tvoie(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_o9tvoie F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s794tb9qjlq1h));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpllgrg03l2v74l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o9tvoie_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_o9tvoie F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s794tb9qjlq1h));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpllgrg03l2v74l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qm09p7m(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_qm09p7m F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sks5ueb3h9e10));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1ige45obm306), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qm09p7m_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_qm09p7m F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sks5ueb3h9e10));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1ige45obm306), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sl0efd0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_sl0efd0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sllaecjankikg));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(62));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1rfj3tqlepqo), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sl0efd0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_sl0efd0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sllaecjankikg));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(62));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1rfj3tqlepqo), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_teush0i(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_teush0i F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjirdmoe0hp1g));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(79));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpllo1j5d36u8hp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_teush0i_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_teush0i F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjirdmoe0hp1g));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(79));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpllo1j5d36u8hp), t2);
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l0));
    gm_tbil905j7kv47 t3;
    gm_f_one_08qg1op((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 0), t2);
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 48), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l0));
    gm_tbil905j7kv47 t3;
    gm_f_one_08qg1op_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 0), t2);
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 48), t3);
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
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_9bc97fd F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_t2utdmquh0c0o t4 = GM_LD(gm_t2utdmquh0c0o, ((uint8_t *)&F.l1));
    gm_tu9od693vb52r t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 84, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 72), t3);
    void * t6 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_km7q0ie45th)));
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
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_9bc97fd F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_t2utdmquh0c0o t4 = GM_LD(gm_t2utdmquh0c0o, ((uint8_t *)&F.l1));
    gm_tu9od693vb52r t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 84, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 72), t3);
    void * t6 = gm_f_new_ve8bb01_2_sso7d0d((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_km7q0ie45th)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_v0p8ic9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_v0p8ic9_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kiclmcn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_jbu9fo3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8skjmj4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kiclmcn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_jbu9fo3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8skjmj4_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8skjmj4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8skjmj4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_v0p8ic9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_v0p8ic9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_fsnl6fa F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b16_8 t5 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_fsnl6fa F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b16_8 t5 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_show_int_ub6npub F;
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        uint64_t t2 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        uint8_t t3 = (t2 <= ((uint64_t)512ULL));
        if (t3) {
            gm_b16_8 t4 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
            F.ret = t5;
            goto gm_fret;
        }
    }
    {
        uint64_t t6 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        gm_t4ce0jd3tdro4 t7;
        GM_ST(uint64_t, ((uint8_t *)&t7 + 0), t6);
        gm_b16_8 t8 = gm_f_format_5k1v0hr((void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        F.ret = t9;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_show_int_ub6npub F;
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        uint64_t t2 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        uint8_t t3 = (t2 <= ((uint64_t)512ULL));
        if (t3) {
            gm_b16_8 t4 = gm_f_to_decimal_8bshn5b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
            F.ret = t5;
            goto gm_fret;
        }
    }
    {
        uint64_t t6 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        gm_t4ce0jd3tdro4 t7;
        GM_ST(uint64_t, ((uint8_t *)&t7 + 0), t6);
        gm_b16_8 t8 = gm_f_format_5k1v0hr_sso7d0d((void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        F.ret = t9;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_rat_1s624db(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_show_rat_1s624db F;
    GM_STACK_CHECK(&F, 112u);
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
        gm_b0_1 t4 = gm_f_write_v26t591((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_rat_1s624db_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_show_rat_1s624db F;
    GM_STACK_CHECK(&F, 112u);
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
        gm_b0_1 t4 = gm_f_write_v26t591_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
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
inline __attribute__((aligned(4))) float gm_f_to_f32_8bnhsji(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_f32_8bnhsji F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_pack_ieee_sssgvfm((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)a0)), ((uint32_t)24ULL), ((uint32_t)8ULL), ((int64_t)127LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t3 = (uint32_t)t2;
    float t4;
    memset(&t4, 0, sizeof t4); memcpy(&t4, ((uint8_t *)&t3), sizeof t4 < 4 ? sizeof t4 : 4);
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
inline __attribute__((aligned(4))) float gm_f_to_f32_8bnhsji_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_f32_8bnhsji F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_pack_ieee_sssgvfm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)a0)), ((uint32_t)24ULL), ((uint32_t)8ULL), ((int64_t)127LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t3 = (uint32_t)t2;
    float t4;
    memset(&t4, 0, sizeof t4); memcpy(&t4, ((uint8_t *)&t3), sizeof t4 < 4 ? sizeof t4 : 4);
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
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_f64_4avhrht F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_pack_ieee_sssgvfm((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)a0)), ((uint32_t)53ULL), ((uint32_t)11ULL), ((int64_t)1023LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3;
    memset(&t3, 0, sizeof t3); memcpy(&t3, ((uint8_t *)&t2), sizeof t3 < 8 ? sizeof t3 : 8);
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
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_f64_4avhrht F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_pack_ieee_sssgvfm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)a0)), ((uint32_t)53ULL), ((uint32_t)11ULL), ((int64_t)1023LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3;
    memset(&t3, 0, sizeof t3); memcpy(&t3, ((uint8_t *)&t2), sizeof t3 < 8 ? sizeof t3 : 8);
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
inline __attribute__((aligned(4))) double gm_f_to_float_o1iop8t(void *env, gm_node *cx, gm_node *inst, const void * a0, uint16_t a1) {
    struct gm_fr_to_float_o1iop8t F;
    uint16_t gm_l1; /* bits */
    GM_STACK_CHECK(&F, 62u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    uint16_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint16_t)16ULL)));
    if (t3) {
        uint64_t t4 = gm_f_pack_ieee_sssgvfm((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)), ((uint32_t)11ULL), ((uint32_t)5ULL), ((int64_t)15LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint16_t t5 = (uint16_t)t4;
        double t6 = gm_f_f16_value_42vkfhl(t5);
        F.ret = t6;
        goto gm_fret;
    }
    uint16_t t7 = gm_l1;
    uint8_t t8 = ((t7 == ((uint16_t)32ULL)));
    if (t8) {
        float t9 = gm_f_to_f32_8bnhsji((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        double t10 = (double)t9;
        F.ret = t10;
        goto gm_fret;
    }
    double t11 = gm_f_to_f64_4avhrht((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t11;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) double gm_f_to_float_o1iop8t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, uint16_t a1) {
    struct gm_fr_to_float_o1iop8t F;
    uint16_t gm_l1; /* bits */
    GM_STACK_CHECK(&F, 62u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    uint16_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint16_t)16ULL)));
    if (t3) {
        uint64_t t4 = gm_f_pack_ieee_sssgvfm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)), ((uint32_t)11ULL), ((uint32_t)5ULL), ((int64_t)15LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint16_t t5 = (uint16_t)t4;
        double t6 = gm_f_f16_value_42vkfhl(t5);
        F.ret = t6;
        goto gm_fret;
    }
    uint16_t t7 = gm_l1;
    uint8_t t8 = ((t7 == ((uint16_t)32ULL)));
    if (t8) {
        float t9 = gm_f_to_f32_8bnhsji_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        double t10 = (double)t9;
        F.ret = t10;
        goto gm_fret;
    }
    double t11 = gm_f_to_f64_4avhrht_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t11;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_to_u128_6mpj0l5(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u128_6mpj0l5 F;
    GM_STACK_CHECK_SHALLOW(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t2) {
        memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
        goto gm_fdone;
    }
    {
        gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_low128_j3ssqrq((void *)&(*(gm_t9p38b040grms *)gm_out), &t3);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u64_m01t1da F;
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tf5srh4mp4b3i t2 = gm_f_to_u64_r5ea3is(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u64_r5ea3is F;
    unsigned __int128 gm_l1; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 233u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9p38b040grms gm_l2;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_to_u128_6mpj0l5((void *)&gm_l2, &t2);
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t3) {
        unsigned __int128 t4 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l2));
        gm_l1 = t4;
    } else {
        gm_tf5srh4mp4b3i t5;
        memset(&t5, 0, sizeof t5);
        F.ret = t5;
        goto gm_fret;
    }
    unsigned __int128 t6 = gm_l1;
    gm_tf5srh4mp4b3i t7;
    uint64_t t8 = (uint64_t)t6;
    gm_tf5srh4mp4b3i t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t9), t8);
    ((uint8_t *)&t9)[8] = 1;
    gm_tf5srh4mp4b3i t10;
    memset(&t10, 0, sizeof t10);
    t7 = ((unsigned __int128)(t6) <= (((unsigned __int128)0ULL << 64) | 18446744073709551615ULL)) ? t9 : t10;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_walk_v858co7(void * a0, gm_csguankko4lmhd a1, gm_closure a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_walk_v858co7 F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 172u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    F.l2 = a2;
    gm_closure t2 = F.l2;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_closure t4 = t2;
    gm_node *ccx5 = t4.cx;
    void * t6 = t4.code;
    gm_b0_1 t7;
    if (GM_PTR_TAGGED(t6)) {
        ((void (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t6))(GM_CONV(gm_csguankko4lmhd, t3));
    } else {
        t7 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t6)(t4.env, ccx5, NULL, t3);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = F.l0;
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_tlehlk3mrhb8h t11;
    gm_f_kind_jcnt4hm((void *)&t11, t9, GM_CONV(gm_csguankko4lmhd, t10));
    F.l3 = t11;
    void * t12 = (void *)((uint8_t *)&F.l3);
    gm_closure t13 = ((gm_closure){(void *)gm_f_fn_9a1fl4j, (void *)&F.h, cx});
    gm_f_for_each_component_o5cuh7c(t12, t13);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_byte_char_error_35ma0p6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_byte_char_error_35ma0p6 F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    uint64_t gm_l4; /* code */
    GM_STACK_CHECK(&F, 433u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_tf5srh4mp4b3i gm_l6;
    {
        gm_tf5srh4mp4b3i t2 = gm_f_to_u64_m01t1da(&(*(gm_tbil905j7kv47 *)((uint8_t *)a2)));
        gm_l6 = t2;
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
    if (t3) {
        uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l4 = t4;
    } else {
        gm_l4 = ((uint64_t)0ULL);
    }
    {
        gm_tl874t2atnlh3 t5 = gm_l1;
        void * t6 = gm_l0;
        gm_t88rcucg1b7uk t7 = gm_l3;
        gm_b16_8 t8 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t8);
        gm_b16_8 t10 = gm_f_format_iqm6gco((void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_t4gut2c9fj1kt t12;
        gm_f_error_s6hn871((void *)&t12, (void *)NULL, cx, NULL, t5, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t12;
    }
    void * t13 = (void *)((uint8_t *)&F.l5);
    uint64_t t14 = gm_l4;
    uint64_t t15 = gm_l4;
    gm_t2lqu8jsj511d t16;
    GM_ST(uint64_t, ((uint8_t *)&t16 + 0), t14);
    GM_ST(uint64_t, ((uint8_t *)&t16 + 8), t15);
    gm_b16_8 t17 = gm_f_format_8vjsods((void *)NULL, cx, NULL, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
    gm_b0_1 t19 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t13, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t20 = gm_l0;
        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
        gm_b0_1 t22 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t21, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l5)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_byte_char_error_35ma0p6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_byte_char_error_35ma0p6 F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    uint64_t gm_l4; /* code */
    GM_STACK_CHECK(&F, 433u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_tf5srh4mp4b3i gm_l6;
    {
        gm_tf5srh4mp4b3i t2 = gm_f_to_u64_m01t1da(&(*(gm_tbil905j7kv47 *)((uint8_t *)a2)));
        gm_l6 = t2;
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
    if (t3) {
        uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l4 = t4;
    } else {
        gm_l4 = ((uint64_t)0ULL);
    }
    {
        gm_tl874t2atnlh3 t5 = gm_l1;
        void * t6 = gm_l0;
        gm_t88rcucg1b7uk t7 = gm_l3;
        gm_b16_8 t8 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t8);
        gm_b16_8 t10 = gm_f_format_iqm6gco_sso7d0d((void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_t4gut2c9fj1kt t12;
        gm_f_error_s6hn871_sso7d0d((void *)&t12, (void *)NULL, cx, NULL, t5, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t12;
    }
    void * t13 = (void *)((uint8_t *)&F.l5);
    uint64_t t14 = gm_l4;
    uint64_t t15 = gm_l4;
    gm_t2lqu8jsj511d t16;
    GM_ST(uint64_t, ((uint8_t *)&t16 + 0), t14);
    GM_ST(uint64_t, ((uint8_t *)&t16 + 8), t15);
    gm_b16_8 t17 = gm_f_format_8vjsods_sso7d0d((void *)NULL, cx, NULL, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
    gm_b0_1 t19 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t13, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t20 = gm_l0;
        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
        gm_b0_1 t22 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t21, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l5)));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_check_obligation_ss66lhk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_check_obligation_ss66lhk F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_t88rcucg1b7uk gm_l5; /* t */
    gm_t88rcucg1b7uk gm_l7; /* from0 */
    gm_t88rcucg1b7uk gm_l8; /* to */
    gm_tl874t2atnlh3 gm_l9; /* span */
    gm_t88rcucg1b7uk gm_l10; /* from */
    gm_closure gm_l11; /* numeric */
    uint8_t gm_l12; /* ff */
    uint8_t gm_l13; /* tf */
    gm_tpmdr2hmdhsqr gm_l16; /* <temporary array> */
    gm_b16_8 gm_l17; /* methods */
    gm_b16_8 gm_l18; /* hint */
    gm_b16_8 gm_l19; /* hidden */
    gm_tep2drsl9408b gm_l20; /* uv */
    gm_t88rcucg1b7uk gm_l21; /* e1 */
    gm_t88rcucg1b7uk gm_l22; /* ok1 */
    gm_t88rcucg1b7uk gm_l23; /* e2 */
    gm_t88rcucg1b7uk gm_l24; /* ok2 */
    gm_tep2drsl9408b gm_l25; /* uv */
    gm_b16_8 gm_l26; /* why */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    gm_b16_8 gm_l30; /* m */
    gm_t88rcucg1b7uk gm_l31; /* ty */
    gm_tl874t2atnlh3 gm_l32; /* span */
    gm_t88rcucg1b7uk gm_l33; /* t */
    gm_t88rcucg1b7uk gm_l35; /* t */
    uint8_t gm_l36; /* is_float */
    uint8_t gm_l37; /* ok */
    uint32_t gm_l38; /* p */
    gm_b16_8 gm_l39; /* what */
    GM_STACK_CHECK(&F, 4705u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l40;
    gm_tlehlk3mrhb8h gm_l41;
    gm_tlehlk3mrhb8h gm_l42;
    uint8_t gm_l43;
    gm_b16_8 gm_l44;
    gm_b16_8 gm_l45;
    gm_b16_8 gm_l46;
    gm_tdlpv0q69lov1 gm_l47;
    gm_tlehlk3mrhb8h gm_l48;
    gm_tlehlk3mrhb8h gm_l49;
    gm_b16_8 gm_l50;
    gm_tdlpv0q69lov1 gm_l51;
    uint8_t gm_l52;
    gm_tvbp5g7fh5fh0 gm_l53;
    uint8_t gm_l54;
    gm_tdlpv0q69lov1 gm_l55;
    uint8_t gm_l56;
    gm_tlehlk3mrhb8h gm_l57;
    gm_tlehlk3mrhb8h gm_l58;
    gm_tlehlk3mrhb8h gm_l59;
    uint8_t gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    gm_b16_8 gm_l67;
    {
        void * t48 = gm_l0;
        void * t49 = GM_LD(void *, (((uint8_t *)t48) + 384));
        void * t50 = (void *)(((uint8_t *)t49) + 8);
        F.l2 = t50;
        {
            {
                {
                    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)0ULL));
                    if (!t52) {
                        goto gm_lb2;
                    }
                    gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
                    gm_l3 = t53;
                    gm_tl874t2atnlh3 t54 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)a1) + 8) + 4));
                    gm_l4 = t54;
                    void * t55 = gm_l0;
                    void * t56 = (void *)(((uint8_t *)t55) + 440);
                    void * t57 = gm_l0;
                    void * t58 = GM_LD(void *, (((uint8_t *)t57) + 384));
                    gm_t88rcucg1b7uk t59 = gm_l3;
                    gm_t88rcucg1b7uk t60 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t56, t58, t59);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l5 = t60;
                    {
                        {
                            void * t61 = F.l2;
                            gm_t88rcucg1b7uk t62 = gm_l5;
                            uint8_t t63 = gm_f_is_unit_n83ttnb(t61, GM_CONV(gm_csguankko4lmhd, t62));
                            uint8_t t64 = (uint8_t)!t63;
                            if (!t64) {
                                goto gm_lb4;
                            }
                            {
                                void * t65 = F.l2;
                                gm_t88rcucg1b7uk t66 = gm_l5;
                                gm_tlehlk3mrhb8h t67;
                                gm_f_kind_jcnt4hm((void *)&t67, t65, GM_CONV(gm_csguankko4lmhd, t66));
                                uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&t67) + 0));
                                uint8_t t69 = (uint8_t)(!(t68 == ((uint8_t)5ULL)));
                                if (!t69) {
                                    goto gm_lb4;
                                }
                            }
                            void * t70 = F.l2;
                            gm_t88rcucg1b7uk t71 = gm_l5;
                            uint8_t t72 = gm_f_is_error_8k27gd1(t70, GM_CONV(gm_csguankko4lmhd, t71));
                            uint8_t t73 = (uint8_t)!t72;
                            if (!t73) {
                                goto gm_lb4;
                            }
                            {
                                gm_tl874t2atnlh3 t74 = gm_l4;
                                void * t75 = gm_l0;
                                gm_t88rcucg1b7uk t76 = gm_l5;
                                gm_b16_8 t77 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t75, t76);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t78;
                                GM_ST(gm_b16_8, ((uint8_t *)&t78 + 0), t77);
                                gm_b16_8 t79 = gm_f_format_2d2knap((void *)NULL, cx, NULL, t78);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                                gm_t4gut2c9fj1kt t81;
                                gm_f_error_s6hn871((void *)&t81, (void *)NULL, cx, NULL, t74, t80);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l6 = t81;
                            }
                            void * t82 = (void *)((uint8_t *)&F.l6);
                            gm_b16_8 t83;
                            GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sr8du5b2u9c7v));
                            GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(32));
                            uint32_t t84 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
                            uint32_t t85 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
                            uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
                            gm_tl874t2atnlh3 t87;
                            GM_ST(uint32_t, ((uint8_t *)&t87 + 0), t84);
                            GM_ST(uint32_t, ((uint8_t *)&t87 + 4), t85);
                            GM_ST(uint32_t, ((uint8_t *)&t87 + 8), t86);
                            gm_b16_8 t88;
                            GM_ST(void *, (uint8_t *)&t88, (void *)(gm_s9tjtf1373ti5));
                            GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(4));
                            gm_b0_1 t89 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t82, t83, t87, t88);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t90 = gm_l0;
                                void * t91 = GM_LD(void *, (((uint8_t *)t90) + 384));
                                gm_b0_1 t92 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t91, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l6)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    {
                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                        uint8_t t94 = (uint8_t)(t93 == ((uint8_t)1ULL));
                        if (!t94) {
                            goto gm_lb5;
                        }
                        gm_t88rcucg1b7uk t95 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
                        gm_l7 = t95;
                        gm_t88rcucg1b7uk t96 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)a1) + 8) + 4));
                        gm_l8 = t96;
                        gm_tl874t2atnlh3 t97 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)a1) + 8) + 8));
                        gm_l9 = t97;
                        void * t98 = gm_l0;
                        void * t99 = (void *)(((uint8_t *)t98) + 440);
                        void * t100 = gm_l0;
                        void * t101 = GM_LD(void *, (((uint8_t *)t100) + 384));
                        gm_t88rcucg1b7uk t102 = gm_l7;
                        gm_t88rcucg1b7uk t103 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t99, t101, t102);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l10 = t103;
                        void * t104 = F.l2;
                        gm_t88rcucg1b7uk t105 = gm_l10;
                        uint8_t t106 = gm_f_is_error_8k27gd1(t104, GM_CONV(gm_csguankko4lmhd, t105));
                        if (t106) {
                            gm_l40 = ((uint8_t)1);
                        } else {
                            void * t107 = gm_l0;
                            void * t108 = GM_LD(void *, (((uint8_t *)t107) + 384));
                            gm_t88rcucg1b7uk t109 = gm_l10;
                            gm_t88rcucg1b7uk t110 = gm_l8;
                            void * t111 = gm_l0;
                            uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t111) + 392));
                            uint8_t t113 = gm_f_conversion_ok_qftumna(t108, GM_CONV(gm_csguankko4lmhd, t109), GM_CONV(gm_csguankko4lmhd, t110), t112);
                            gm_l40 = t113;
                        }
                        uint8_t t114 = gm_l40;
                        if (t114) {
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
                        gm_closure t115 = ((gm_closure){(void *)gm_f_numeric_v4pf9o5, (void *)&F.h, cx});
                        gm_l11 = t115;
                        void * t116 = F.l2;
                        gm_t88rcucg1b7uk t117 = gm_l10;
                        gm_f_kind_jcnt4hm((void *)&gm_l41, t116, GM_CONV(gm_csguankko4lmhd, t117));
                        {
                            {
                                uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                                uint8_t t119 = (uint8_t)(t118 == ((uint8_t)3ULL));
                                if (!t119) {
                                    goto gm_lb7;
                                }
                                gm_l12 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l12 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 66, 19);
                        }
gm_lb6:;
                        void * t120 = F.l2;
                        gm_t88rcucg1b7uk t121 = gm_l8;
                        gm_f_kind_jcnt4hm((void *)&gm_l42, t120, GM_CONV(gm_csguankko4lmhd, t121));
                        {
                            {
                                uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                                uint8_t t123 = (uint8_t)(t122 == ((uint8_t)3ULL));
                                if (!t123) {
                                    goto gm_lb10;
                                }
                                gm_l13 = ((uint8_t)1);
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                gm_l13 = ((uint8_t)0);
                                goto gm_lb9;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 67, 19);
                        }
gm_lb9:;
                    }
                    {
                        gm_closure t124 = gm_l11;
                        gm_t88rcucg1b7uk t125 = gm_l10;
                        gm_closure t126 = t124;
                        gm_node *ccx127 = t126.cx;
                        void * t128 = t126.code;
                        uint8_t t129;
                        if (GM_PTR_TAGGED(t128)) {
                            t129 = ((uint8_t (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t128))(GM_CONV(gm_csguankko4lmhd, t125));
                        } else {
                            t129 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t128)(t126.env, ccx127, NULL, t125);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t130 = (uint8_t)!t129;
                        if (t130) {
                            gm_l43 = ((uint8_t)1);
                        } else {
                            gm_closure t131 = gm_l11;
                            gm_t88rcucg1b7uk t132 = gm_l8;
                            gm_closure t133 = t131;
                            gm_node *ccx134 = t133.cx;
                            void * t135 = t133.code;
                            uint8_t t136;
                            if (GM_PTR_TAGGED(t135)) {
                                t136 = ((uint8_t (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t135))(GM_CONV(gm_csguankko4lmhd, t132));
                            } else {
                                t136 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t135)(t133.env, ccx134, NULL, t132);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t137 = (uint8_t)!t136;
                            gm_l43 = t137;
                        }
                        uint8_t t138 = gm_l43;
                        if (t138) {
                            gm_b16_8 t139 = gm_f_empty_slice_5nn7ph0();
                            gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&t139));
                            gm_l17 = t140;
                        } else {
                            {
                                {
                                    uint8_t t141 = gm_l12;
                                    uint8_t t142 = (uint8_t)!t141;
                                    if (!t142) {
                                        goto gm_lb13;
                                    }
                                    uint8_t t143 = gm_l13;
                                    uint8_t t144 = (uint8_t)!t143;
                                    if (!t144) {
                                        goto gm_lb13;
                                    }
                                    gm_b16_8 t145;
                                    GM_ST(void *, (uint8_t *)&t145, (void *)(gm_sfrjcsmisriv1));
                                    GM_ST(uintptr_t, (uint8_t *)&t145 + 8, (uintptr_t)(2));
                                    gm_b16_8 t146;
                                    GM_ST(void *, (uint8_t *)&t146, (void *)(gm_smfcg1br7cqb0));
                                    GM_ST(uintptr_t, (uint8_t *)&t146 + 8, (uintptr_t)(4));
                                    gm_b16_8 t147;
                                    GM_ST(void *, (uint8_t *)&t147, (void *)(gm_s02419ud122hi));
                                    GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(7));
                                    gm_b16_8 t148;
                                    GM_ST(void *, (uint8_t *)&t148, (void *)(gm_sbanjlvk3n14i));
                                    GM_ST(uintptr_t, (uint8_t *)&t148 + 8, (uintptr_t)(3));
                                    gm_tdmi4fk9nhqa7 t149;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t149 + 0), t145);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t149 + 16), t146);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t149 + 32), t147);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t149 + 48), t148);
                                    F.l14 = t149;
                                    void * t150 = (void *)((uint8_t *)&F.l14);
                                    uint64_t t151 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
                                    gm_b16_8 t152;
                                    GM_ST(void *, (uint8_t *)&t152, (void *)(((uint8_t *)t150 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                    GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(t151));
                                    gm_l44 = t152;
                                    goto gm_lb12;
                                }
gm_lb13:;
                                {
                                    {
                                        uint8_t t153 = gm_l12;
                                        if (!t153) {
                                            goto gm_lb15;
                                        }
                                        uint8_t t154 = gm_l13;
                                        uint8_t t155 = (uint8_t)!t154;
                                        if (!t155) {
                                            goto gm_lb15;
                                        }
                                        gm_b16_8 t156;
                                        GM_ST(void *, (uint8_t *)&t156, (void *)(gm_s7f68g16j7a3o));
                                        GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(5));
                                        gm_b16_8 t157;
                                        GM_ST(void *, (uint8_t *)&t157, (void *)(gm_sjb60mo5hejk2));
                                        GM_ST(uintptr_t, (uint8_t *)&t157 + 8, (uintptr_t)(5));
                                        gm_b16_8 t158;
                                        GM_ST(void *, (uint8_t *)&t158, (void *)(gm_s02419ud122hi));
                                        GM_ST(uintptr_t, (uint8_t *)&t158 + 8, (uintptr_t)(7));
                                        gm_b16_8 t159;
                                        GM_ST(void *, (uint8_t *)&t159, (void *)(gm_sbanjlvk3n14i));
                                        GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(3));
                                        gm_tdmi4fk9nhqa7 t160;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t160 + 0), t156);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t160 + 16), t157);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t160 + 32), t158);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t160 + 48), t159);
                                        F.l15 = t160;
                                        void * t161 = (void *)((uint8_t *)&F.l15);
                                        uint64_t t162 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
                                        gm_b16_8 t163;
                                        GM_ST(void *, (uint8_t *)&t163, (void *)(((uint8_t *)t161 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                        GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(t162));
                                        gm_l45 = t163;
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    gm_b16_8 t164;
                                    GM_ST(void *, (uint8_t *)&t164, (void *)(gm_sfrjcsmisriv1));
                                    GM_ST(uintptr_t, (uint8_t *)&t164 + 8, (uintptr_t)(2));
                                    gm_tpmdr2hmdhsqr t165;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t165 + 0), t164);
                                    gm_l16 = t165;
                                    void * t166 = (void *)((uint8_t *)&gm_l16);
                                    uint64_t t167 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                    gm_b16_8 t168;
                                    GM_ST(void *, (uint8_t *)&t168, (void *)(((uint8_t *)t166 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                    GM_ST(uintptr_t, (uint8_t *)&t168 + 8, (uintptr_t)(t167));
                                    gm_l45 = t168;
                                }
gm_lb14:;
                                gm_b16_8 t169 = gm_l45;
                                gm_l44 = t169;
                            }
gm_lb12:;
                            gm_b16_8 t170 = gm_l44;
                            gm_l17 = t170;
                        }
                        gm_b16_8 t171;
                        GM_ST(void *, (uint8_t *)&t171, (void *)(gm_svknltl22rlbs));
                        GM_ST(uintptr_t, (uint8_t *)&t171 + 8, (uintptr_t)(8));
                        gm_l18 = t171;
                        void * t172 = gm_l0;
                        void * t173 = GM_LD(void *, (((uint8_t *)t172) + 384));
                        gm_t88rcucg1b7uk t174 = gm_l8;
                        gm_tkn42u7na3t81 t175 = gm_f_bits_struct_ty_l1kjtap(t173, GM_CONV(gm_csguankko4lmhd, t174));
                        gm_t88rcucg1b7uk t176 = gm_l10;
                        gm_tkn42u7na3t81 t177;
                        GM_ST(uint8_t, (uint8_t *)&t177 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t177 + 6, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t177), t176);
                        ((uint8_t *)&t177)[4] = 1;
                        uint8_t t178 = (gm_eqs65r2l0loh(((uint8_t *)&t175), ((uint8_t *)&t177)));
                        if (t178) {
                            void * t179 = gm_l0;
                            void * t180 = GM_LD(void *, (((uint8_t *)t179) + 384));
                            gm_t88rcucg1b7uk t181 = gm_l8;
                            void * t182 = gm_l0;
                            uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)t182) + 392));
                            gm_b16_8 t184 = gm_f_hidden_reason_9q2q4h5((void *)NULL, cx, NULL, t180, t181, t183);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l19 = t184;
                        } else {
                            void * t185 = gm_l0;
                            void * t186 = GM_LD(void *, (((uint8_t *)t185) + 384));
                            gm_t88rcucg1b7uk t187 = gm_l10;
                            gm_tkn42u7na3t81 t188 = gm_f_bits_struct_ty_l1kjtap(t186, GM_CONV(gm_csguankko4lmhd, t187));
                            gm_t88rcucg1b7uk t189 = gm_l8;
                            gm_tkn42u7na3t81 t190;
                            GM_ST(uint8_t, (uint8_t *)&t190 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t190 + 6, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t190), t189);
                            ((uint8_t *)&t190)[4] = 1;
                            uint8_t t191 = (gm_eqs65r2l0loh(((uint8_t *)&t188), ((uint8_t *)&t190)));
                            if (t191) {
                                void * t192 = gm_l0;
                                void * t193 = GM_LD(void *, (((uint8_t *)t192) + 384));
                                gm_t88rcucg1b7uk t194 = gm_l10;
                                void * t195 = gm_l0;
                                uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)t195) + 392));
                                gm_b16_8 t197 = gm_f_hidden_reason_9q2q4h5((void *)NULL, cx, NULL, t193, t194, t196);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l46 = t197;
                            } else {
                                gm_b16_8 t198;
                                GM_ST(void *, (uint8_t *)&t198, (void *)(gm_sr4qbrk6tlgaa));
                                GM_ST(uintptr_t, (uint8_t *)&t198 + 8, (uintptr_t)(0));
                                gm_l46 = t198;
                            }
                            gm_b16_8 t199 = gm_l46;
                            gm_l19 = t199;
                        }
                    }
                    {
                        gm_b16_8 t200 = gm_l19;
                        gm_b16_8 t201;
                        GM_ST(void *, (uint8_t *)&t201, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t201 + 8, (uintptr_t)(0));
                        uint8_t t202 = (!gm_eq0iqiubfm7e(((uint8_t *)&t200), ((uint8_t *)&t201)));
                        if (t202) {
                            gm_b16_8 t203 = gm_l19;
                            gm_l18 = t203;
                        } else {
                            void * t204 = gm_l0;
                            void * t205 = GM_LD(void *, (((uint8_t *)t204) + 384));
                            gm_t88rcucg1b7uk t206 = gm_l8;
                            gm_tkn42u7na3t81 t207 = gm_f_bits_struct_ty_l1kjtap(t205, GM_CONV(gm_csguankko4lmhd, t206));
                            gm_t88rcucg1b7uk t208 = gm_l10;
                            gm_tkn42u7na3t81 t209;
                            GM_ST(uint8_t, (uint8_t *)&t209 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t209 + 6, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t209), t208);
                            ((uint8_t *)&t209)[4] = 1;
                            uint8_t t210 = (gm_eqs65r2l0loh(((uint8_t *)&t207), ((uint8_t *)&t209)));
                            if (t210) {
                                void * t211 = gm_l0;
                                gm_t88rcucg1b7uk t212 = gm_l10;
                                gm_b16_8 t213 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t211, t212);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t214 = gm_l0;
                                gm_t88rcucg1b7uk t215 = gm_l8;
                                gm_b16_8 t216 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t214, t215);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t217 = gm_l0;
                                gm_t88rcucg1b7uk t218 = gm_l8;
                                gm_b16_8 t219 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t217, t218);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tfeab279c16rr t220;
                                GM_ST(gm_b16_8, ((uint8_t *)&t220 + 0), t213);
                                GM_ST(gm_b16_8, ((uint8_t *)&t220 + 16), t216);
                                GM_ST(gm_b16_8, ((uint8_t *)&t220 + 32), t219);
                                gm_b16_8 t221 = gm_f_format_ebi1ob2((void *)NULL, cx, NULL, &t220);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
                                gm_l18 = t222;
                            } else {
                                {
                                    {
                                        {
                                            void * t223 = gm_l0;
                                            void * t224 = GM_LD(void *, (((uint8_t *)t223) + 384));
                                            gm_t88rcucg1b7uk t225 = gm_l10;
                                            gm_f_union_variants_a7khaqp((void *)&gm_l47, t224, GM_CONV(gm_csguankko4lmhd, t225));
                                        }
                                        uint8_t t226 = (uint8_t)((((uint8_t *)&gm_l47))[24] != 0);
                                        if (!t226) {
                                            goto gm_lb17;
                                        }
                                        {
                                            memmove(((uint8_t *)&gm_l20), ((uint8_t *)&gm_l47), 24);
                                        }
                                        void * t227 = F.l2;
                                        gm_t88rcucg1b7uk t228 = gm_l8;
                                        uint8_t t229 = gm_f_is_integer_8d4f9ek(t227, GM_CONV(gm_csguankko4lmhd, t228));
                                        if (!t229) {
                                            goto gm_lb17;
                                        }
                                        {
                                            void * t230 = gm_l0;
                                            gm_t88rcucg1b7uk t231 = gm_l10;
                                            gm_b16_8 t232 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t230, t231);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t233 = gm_l0;
                                            gm_t88rcucg1b7uk t234 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l20) + 16));
                                            gm_b16_8 t235 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t233, t234);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t236 = gm_l0;
                                            gm_t88rcucg1b7uk t237 = gm_l8;
                                            gm_b16_8 t238 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t236, t237);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tfeab279c16rr t239;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t239 + 0), t232);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t239 + 16), t235);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t239 + 32), t238);
                                            gm_b16_8 t240 = gm_f_format_teush0i((void *)NULL, cx, NULL, &t239);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t241 = GM_LD(gm_b16_8, ((uint8_t *)&t240));
                                            gm_l18 = t241;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    {
                                        {
                                            {
                                                void * t242 = F.l2;
                                                gm_t88rcucg1b7uk t243 = gm_l10;
                                                gm_f_kind_jcnt4hm((void *)&gm_l48, t242, GM_CONV(gm_csguankko4lmhd, t243));
                                            }
                                            uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)&gm_l48) + 0));
                                            uint8_t t245 = (uint8_t)(t244 == ((uint8_t)14ULL));
                                            if (!t245) {
                                                goto gm_lb19;
                                            }
                                            gm_t88rcucg1b7uk t246 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l48) + 8));
                                            gm_l21 = t246;
                                            gm_t88rcucg1b7uk t247 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l48) + 8) + 4));
                                            gm_l22 = t247;
                                            {
                                                void * t248 = F.l2;
                                                gm_t88rcucg1b7uk t249 = gm_l8;
                                                gm_f_kind_jcnt4hm((void *)&gm_l49, t248, GM_CONV(gm_csguankko4lmhd, t249));
                                            }
                                            uint8_t t250 = GM_LD(uint8_t, (((uint8_t *)&gm_l49) + 0));
                                            uint8_t t251 = (uint8_t)(t250 == ((uint8_t)14ULL));
                                            if (!t251) {
                                                goto gm_lb19;
                                            }
                                            gm_t88rcucg1b7uk t252 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l49) + 8));
                                            gm_l23 = t252;
                                            gm_t88rcucg1b7uk t253 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l49) + 8) + 4));
                                            gm_l24 = t253;
                                            void * t254 = gm_l0;
                                            gm_t88rcucg1b7uk t255 = gm_l21;
                                            gm_t88rcucg1b7uk t256 = gm_l23;
                                            uint8_t t257 = gm_f_converts_s0g6ok6((void *)NULL, cx, NULL, t254, t255, t256);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t258 = (uint8_t)!t257;
                                            if (t258) {
                                                void * t259 = gm_l0;
                                                gm_t88rcucg1b7uk t260 = gm_l21;
                                                gm_b16_8 t261 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t259, t260);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t262 = gm_l0;
                                                gm_t88rcucg1b7uk t263 = gm_l23;
                                                gm_b16_8 t264 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t262, t263);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t6j6smj7qoctu t265;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t265 + 0), t261);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t265 + 16), t264);
                                                gm_b16_8 t266 = gm_f_format_gi4f67m((void *)NULL, cx, NULL, &t265);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t267 = GM_LD(gm_b16_8, ((uint8_t *)&t266));
                                                gm_l50 = t267;
                                            } else {
                                                void * t268 = gm_l0;
                                                gm_t88rcucg1b7uk t269 = gm_l22;
                                                gm_b16_8 t270 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t268, t269);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t271 = gm_l0;
                                                gm_t88rcucg1b7uk t272 = gm_l24;
                                                gm_b16_8 t273 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t271, t272);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t6j6smj7qoctu t274;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t274 + 0), t270);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t274 + 16), t273);
                                                gm_b16_8 t275 = gm_f_format_7ja8q3l((void *)NULL, cx, NULL, &t274);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t276 = GM_LD(gm_b16_8, ((uint8_t *)&t275));
                                                gm_l50 = t276;
                                            }
                                            gm_b16_8 t277 = gm_l50;
                                            gm_l18 = t277;
                                            goto gm_lb18;
                                        }
gm_lb19:;
                                        {
                                            {
                                                {
                                                    void * t278 = gm_l0;
                                                    void * t279 = GM_LD(void *, (((uint8_t *)t278) + 384));
                                                    gm_t88rcucg1b7uk t280 = gm_l8;
                                                    gm_f_union_variants_a7khaqp((void *)&gm_l51, t279, GM_CONV(gm_csguankko4lmhd, t280));
                                                }
                                                uint8_t t281 = (uint8_t)((((uint8_t *)&gm_l51))[24] != 0);
                                                if (!t281) {
                                                    goto gm_lb21;
                                                }
                                                {
                                                    memmove(((uint8_t *)&gm_l25), ((uint8_t *)&gm_l51), 24);
                                                }
                                                void * t282 = F.l2;
                                                gm_t88rcucg1b7uk t283 = gm_l10;
                                                uint8_t t284 = gm_f_is_integer_8d4f9ek(t282, GM_CONV(gm_csguankko4lmhd, t283));
                                                uint8_t t285 = (uint8_t)!t284;
                                                if (t285) {
                                                    gm_l52 = ((uint8_t)1);
                                                } else {
                                                    gm_b16_8 t286 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l25));
                                                    gm_b16_8 t287 = GM_LD(gm_b16_8, ((uint8_t *)&t286));
                                                    uint8_t t288 = gm_f_has_payload_4er6cr7(t287);
                                                    gm_l52 = t288;
                                                }
                                                uint8_t t289 = gm_l52;
                                                if (!t289) {
                                                    goto gm_lb21;
                                                }
                                                {
                                                    {
                                                        void * t290 = gm_l0;
                                                        gm_t88rcucg1b7uk t291 = gm_l10;
                                                        gm_t88rcucg1b7uk t292 = gm_l8;
                                                        gm_f_lift_variant_ptko7np((void *)&gm_l53, (void *)NULL, cx, NULL, t290, t291, t292);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint8_t t293 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                                                        uint8_t t294 = (uint8_t)(t293 == ((uint8_t)4ULL));
                                                        if (!t294) {
                                                            goto gm_lb23;
                                                        }
                                                        gm_b16_8 t295 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                                                        gm_l26 = t295;
                                                        gm_b16_8 t296 = gm_l26;
                                                        gm_tnpifv20irnph t297;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t297 + 0), t296);
                                                        gm_b16_8 t298 = gm_f_format_407qqln((void *)NULL, cx, NULL, t297);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&t298));
                                                        gm_l18 = t299;
                                                        goto gm_lb22;
                                                    }
gm_lb23:;
                                                }
gm_lb22:;
                                                goto gm_lb20;
                                            }
gm_lb21:;
                                            {
                                                {
                                                    void * t300 = F.l2;
                                                    gm_t88rcucg1b7uk t301 = gm_l10;
                                                    uint8_t t302 = gm_f_is_integer_8d4f9ek(t300, GM_CONV(gm_csguankko4lmhd, t301));
                                                    if (!t302) {
                                                        goto gm_lb25;
                                                    }
                                                    void * t303 = gm_l0;
                                                    void * t304 = GM_LD(void *, (((uint8_t *)t303) + 384));
                                                    gm_t88rcucg1b7uk t305 = gm_l8;
                                                    gm_f_union_variants_a7khaqp((void *)&gm_l55, t304, GM_CONV(gm_csguankko4lmhd, t305));
                                                    {
                                                        {
                                                            uint8_t t306 = (uint8_t)((((uint8_t *)&gm_l55))[24] != 0);
                                                            if (t306) {
                                                                goto gm_lb27;
                                                            }
                                                            gm_l54 = ((uint8_t)0);
                                                            goto gm_lb26;
                                                        }
gm_lb27:;
                                                        {
                                                            gm_l54 = ((uint8_t)1);
                                                            goto gm_lb26;
                                                        }
gm_lb28:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 100, 48);
                                                    }
gm_lb26:;
                                                    uint8_t t307 = gm_l54;
                                                    if (!t307) {
                                                        goto gm_lb25;
                                                    }
                                                    void * t308 = gm_l0;
                                                    gm_t88rcucg1b7uk t309 = gm_l8;
                                                    gm_b16_8 t310 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t308, t309);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tnpifv20irnph t311;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t311 + 0), t310);
                                                    gm_b16_8 t312 = gm_f_format_ff04b4o((void *)NULL, cx, NULL, t311);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)&t312));
                                                    gm_l18 = t313;
                                                    goto gm_lb24;
                                                }
gm_lb25:;
                                                uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                                uint8_t t315 = (t314 > ((uint64_t)0ULL));
                                                if (t315) {
                                                    gm_trqfvmjtt4sij t316;
                                                    gm_f_list_epvducg((void *)&t316, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    F.l27 = t316;
                                                    gm_b16_8 t317 = gm_l17;
                                                    gm_l28 = t317;
                                                    gm_l29 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t319 = gm_l29;
                                                            uint64_t t320 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                            uint8_t t321 = (t319 < t320);
                                                            if (!t321) {
                                                                goto gm_lb29;
                                                            }
                                                            {
                                                                void * t322 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                                                uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                                uint64_t t324 = gm_l29;
                                                                {
                                                                    {
                                                                        gm_b16_8 t325 = GM_LD(gm_b16_8, (((uint8_t *)t322) + (uintptr_t)t324 * 16));
                                                                        gm_l30 = t325;
                                                                        void * t326 = (void *)((uint8_t *)&F.l27);
                                                                        gm_b16_8 t327 = gm_l30;
                                                                        void * t328 = gm_l0;
                                                                        gm_t88rcucg1b7uk t329 = gm_l8;
                                                                        gm_b16_8 t330 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t328, t329);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll318;
                                                                        }
                                                                        gm_t6j6smj7qoctu t331;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t331 + 0), t327);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t331 + 16), t330);
                                                                        gm_b16_8 t332 = gm_f_format_61q4vm1((void *)NULL, cx, NULL, &t331);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll318;
                                                                        }
                                                                        gm_b16_8 t333 = GM_LD(gm_b16_8, ((uint8_t *)&t332));
                                                                        gm_b0_1 t334 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t326, t333);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll318;
                                                                        }
                                                                        goto gm_lb32;
                                                                    }
gm_lb33:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 104, 17);
                                                                }
gm_lb32:;
                                                            }
gm_lb31:;
                                                            uint64_t t335 = gm_l29;
                                                            uint64_t t336 = (uint64_t)((uint64_t)t335 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l29 = t336;
                                                        }
                                                    }
                                                    goto gm_ls337;
gm_ll318:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb29; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb31; }
                                                    }
                                                    goto gm_lad;
gm_ls337:;
gm_lb29:;
                                                    gm_b16_8 t338 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
                                                    gm_b16_8 t339 = GM_LD(gm_b16_8, ((uint8_t *)&t338));
                                                    gm_b16_8 t340;
                                                    GM_ST(void *, (uint8_t *)&t340, (void *)(gm_sg5gdnrith2i6));
                                                    GM_ST(uintptr_t, (uint8_t *)&t340 + 8, (uintptr_t)(2));
                                                    gm_b16_8 t341 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t339, t340);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tnpifv20irnph t342;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t342 + 0), t341);
                                                    gm_b16_8 t343 = gm_f_format_ja2c5em((void *)NULL, cx, NULL, t342);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t344 = GM_LD(gm_b16_8, ((uint8_t *)&t343));
                                                    gm_l18 = t344;
                                                }
                                            }
gm_lb24:;
                                        }
gm_lb20:;
                                    }
gm_lb18:;
                                }
gm_lb16:;
                            }
                        }
                    }
                    {
                        void * t345 = gm_l0;
                        gm_tl874t2atnlh3 t346 = gm_l9;
                        void * t347 = gm_l0;
                        gm_t88rcucg1b7uk t348 = gm_l8;
                        gm_b16_8 t349 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t347, t348);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t350 = gm_l0;
                        gm_t88rcucg1b7uk t351 = gm_l10;
                        gm_b16_8 t352 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t350, t351);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t353 = gm_l18;
                        gm_tfeab279c16rr t354;
                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 0), t349);
                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 16), t352);
                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 32), t353);
                        gm_b16_8 t355 = gm_f_format_c5b6tc3((void *)NULL, cx, NULL, &t354);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t356 = GM_LD(gm_b16_8, ((uint8_t *)&t355));
                        gm_b0_1 t357 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t345, t346, t356);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb1;
                    }
                }
gm_lb5:;
            }
            {
                {
                    uint8_t t358 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t359 = (uint8_t)(t358 == ((uint8_t)2ULL));
                    if (!t359) {
                        goto gm_lb34;
                    }
                    gm_t88rcucg1b7uk t360 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
                    gm_l31 = t360;
                    gm_tl874t2atnlh3 t361 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)a1) + 8) + 4));
                    gm_l32 = t361;
                    void * t362 = gm_l0;
                    void * t363 = (void *)(((uint8_t *)t362) + 440);
                    void * t364 = gm_l0;
                    void * t365 = GM_LD(void *, (((uint8_t *)t364) + 384));
                    gm_t88rcucg1b7uk t366 = gm_l31;
                    gm_t88rcucg1b7uk t367 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t363, t365, t366);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l33 = t367;
                    {
                        {
                            void * t368 = F.l2;
                            gm_t88rcucg1b7uk t369 = gm_l33;
                            uint8_t t370 = gm_f_is_error_8k27gd1(t368, GM_CONV(gm_csguankko4lmhd, t369));
                            uint8_t t371 = (uint8_t)!t370;
                            if (!t371) {
                                goto gm_lb36;
                            }
                            void * t372 = gm_l0;
                            void * t373 = GM_LD(void *, (((uint8_t *)t372) + 384));
                            gm_t88rcucg1b7uk t374 = gm_l33;
                            uint8_t t375 = gm_f_has_ord_1io9knm(t373, GM_CONV(gm_csguankko4lmhd, t374));
                            uint8_t t376 = (uint8_t)!t375;
                            if (!t376) {
                                goto gm_lb36;
                            }
                            void * t377 = gm_l0;
                            gm_tl874t2atnlh3 t378 = gm_l32;
                            void * t379 = gm_l0;
                            gm_t88rcucg1b7uk t380 = gm_l33;
                            gm_b16_8 t381 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t379, t380);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t382;
                            GM_ST(gm_b16_8, ((uint8_t *)&t382 + 0), t381);
                            gm_b16_8 t383 = gm_f_format_095q43u((void *)NULL, cx, NULL, t382);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t384 = GM_LD(gm_b16_8, ((uint8_t *)&t383));
                            gm_b0_1 t385 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t377, t378, t384);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb35;
                        }
gm_lb36:;
                    }
gm_lb35:;
                    goto gm_lb1;
                }
gm_lb34:;
                {
                    uint8_t t386 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t387 = (uint8_t)(t386 == ((uint8_t)3ULL));
                    if (!t387) {
                        goto gm_lb37;
                    }
                    {
                        memmove(((uint8_t *)&F.l34), (((uint8_t *)a1) + 8), 40);
                    }
                    void * t388 = gm_l0;
                    void * t389 = (void *)(((uint8_t *)t388) + 440);
                    void * t390 = gm_l0;
                    void * t391 = GM_LD(void *, (((uint8_t *)t390) + 384));
                    gm_t88rcucg1b7uk t392 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l34));
                    gm_t88rcucg1b7uk t393 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t389, t391, t392);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l35 = t393;
                    {
                        void * t394 = F.l2;
                        gm_t88rcucg1b7uk t395 = gm_l35;
                        gm_f_kind_jcnt4hm((void *)&gm_l57, t394, GM_CONV(gm_csguankko4lmhd, t395));
                    }
                    {
                        {
                            uint8_t t396 = GM_LD(uint8_t, (((uint8_t *)&gm_l57) + 0));
                            uint8_t t397 = (uint8_t)(t396 == ((uint8_t)11ULL));
                            if (!t397) {
                                goto gm_lb39;
                            }
                            gm_l56 = ((uint8_t)1);
                            goto gm_lb38;
                        }
gm_lb39:;
                        {
                            uint8_t t398 = GM_LD(uint8_t, (((uint8_t *)&gm_l57) + 0));
                            uint8_t t399 = (uint8_t)(t398 == ((uint8_t)20ULL));
                            if (!t399) {
                                goto gm_lb40;
                            }
                            gm_l56 = ((uint8_t)1);
                            goto gm_lb38;
                        }
gm_lb40:;
                        {
                            gm_l56 = ((uint8_t)0);
                            goto gm_lb38;
                        }
gm_lb41:;
                        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 117, 16);
                    }
gm_lb38:;
                    uint8_t t400 = gm_l56;
                    if (t400) {
                        void * t401 = gm_l0;
                        gm_tl874t2atnlh3 t402 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l34) + 4));
                        gm_b16_8 t403;
                        GM_ST(void *, (uint8_t *)&t403, (void *)(gm_snqm9b8h9b70a));
                        GM_ST(uintptr_t, (uint8_t *)&t403 + 8, (uintptr_t)(119));
                        gm_b0_1 t404 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t401, t402, t403);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    void * t405 = F.l2;
                    gm_t88rcucg1b7uk t406 = gm_l35;
                    uint8_t t407 = gm_f_is_error_8k27gd1(t405, GM_CONV(gm_csguankko4lmhd, t406));
                    if (t407) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t408 = F.l2;
                        gm_t88rcucg1b7uk t409 = gm_l35;
                        gm_f_kind_jcnt4hm((void *)&gm_l58, t408, GM_CONV(gm_csguankko4lmhd, t409));
                    }
                    {
                        {
                            uint8_t t410 = GM_LD(uint8_t, (((uint8_t *)&gm_l58) + 0));
                            uint8_t t411 = (uint8_t)(t410 == ((uint8_t)3ULL));
                            if (!t411) {
                                goto gm_lb43;
                            }
                            gm_l36 = ((uint8_t)1);
                            goto gm_lb42;
                        }
gm_lb43:;
                        {
                            gm_l36 = ((uint8_t)0);
                            goto gm_lb42;
                        }
gm_lb44:;
                        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 122, 25);
                    }
gm_lb42:;
                    gm_l37 = ((uint8_t)0);
                    {
                        {
                            void * t412 = F.l2;
                            gm_t88rcucg1b7uk t413 = gm_l35;
                            gm_f_kind_jcnt4hm((void *)&gm_l59, t412, GM_CONV(gm_csguankko4lmhd, t413));
                            uint8_t t414 = GM_LD(uint8_t, (((uint8_t *)&gm_l59) + 0));
                            uint8_t t415 = (uint8_t)(t414 == ((uint8_t)19ULL));
                            if (!t415) {
                                goto gm_lb46;
                            }
                            uint32_t t416 = GM_LD(uint32_t, (((uint8_t *)&gm_l59) + 8));
                            gm_l38 = t416;
                            uint8_t t417 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 32));
                            if (t417) {
                                void * t418 = gm_l0;
                                void * t419 = GM_LD(void *, (((uint8_t *)t418) + 384));
                                uint32_t t420 = gm_l38;
                                gm_t9qkh0rsooc8d t421;
                                GM_ST(uint8_t, ((uint8_t *)&t421 + 0), ((uint8_t)3ULL));
                                uint8_t t422 = gm_f_param_has_2r09oc7(t419, t420, t421);
                                gm_l61 = t422;
                            } else {
                                void * t423 = gm_l0;
                                void * t424 = GM_LD(void *, (((uint8_t *)t423) + 384));
                                uint32_t t425 = gm_l38;
                                gm_t9qkh0rsooc8d t426;
                                GM_ST(uint8_t, ((uint8_t *)&t426 + 0), ((uint8_t)2ULL));
                                uint8_t t427 = gm_f_param_has_2r09oc7(t424, t425, t426);
                                gm_l61 = t427;
                            }
                            uint8_t t428 = gm_l61;
                            if (t428) {
                                uint8_t t429 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 33));
                                uint8_t t430 = (uint8_t)!t429;
                                if (t430) {
                                    gm_l62 = ((uint8_t)1);
                                } else {
                                    void * t431 = gm_l0;
                                    void * t432 = GM_LD(void *, (((uint8_t *)t431) + 384));
                                    uint32_t t433 = gm_l38;
                                    gm_t9qkh0rsooc8d t434;
                                    GM_ST(uint8_t, ((uint8_t *)&t434 + 0), ((uint8_t)4ULL));
                                    uint8_t t435 = gm_f_param_has_2r09oc7(t432, t433, t434);
                                    gm_l62 = t435;
                                }
                                uint8_t t436 = gm_l62;
                                gm_l60 = t436;
                            } else {
                                gm_l60 = ((uint8_t)0);
                            }
                            uint8_t t437 = gm_l60;
                            gm_l37 = t437;
                            goto gm_lb45;
                        }
gm_lb46:;
                        uint8_t t438 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 32));
                        if (t438) {
                            void * t439 = F.l2;
                            gm_t88rcucg1b7uk t440 = gm_l35;
                            uint8_t t441 = gm_f_is_integer_8d4f9ek(t439, GM_CONV(gm_csguankko4lmhd, t440));
                            if (t441) {
                                uint8_t t442 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 33));
                                uint8_t t443 = (uint8_t)!t442;
                                if (t443) {
                                    gm_l64 = ((uint8_t)1);
                                } else {
                                    void * t444 = F.l2;
                                    gm_t88rcucg1b7uk t445 = gm_l35;
                                    uint8_t t446 = gm_f_is_signed_integer_s66djm7(t444, GM_CONV(gm_csguankko4lmhd, t445));
                                    gm_l64 = t446;
                                }
                                uint8_t t447 = gm_l64;
                                gm_l63 = t447;
                            } else {
                                gm_l63 = ((uint8_t)0);
                            }
                            uint8_t t448 = gm_l63;
                            gm_l37 = t448;
                        } else {
                            uint8_t t449 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 33));
                            if (t449) {
                                void * t450 = F.l2;
                                gm_t88rcucg1b7uk t451 = gm_l35;
                                uint8_t t452 = gm_f_is_signed_integer_s66djm7(t450, GM_CONV(gm_csguankko4lmhd, t451));
                                if (t452) {
                                    gm_l65 = ((uint8_t)1);
                                } else {
                                    uint8_t t453 = gm_l36;
                                    gm_l65 = t453;
                                }
                                uint8_t t454 = gm_l65;
                                gm_l37 = t454;
                            } else {
                                void * t455 = F.l2;
                                gm_t88rcucg1b7uk t456 = gm_l35;
                                uint8_t t457 = gm_f_is_integer_8d4f9ek(t455, GM_CONV(gm_csguankko4lmhd, t456));
                                if (t457) {
                                    gm_l66 = ((uint8_t)1);
                                } else {
                                    uint8_t t458 = gm_l36;
                                    gm_l66 = t458;
                                }
                                uint8_t t459 = gm_l66;
                                gm_l37 = t459;
                            }
                        }
                    }
gm_lb45:;
                    uint8_t t460 = gm_l37;
                    uint8_t t461 = (uint8_t)!t460;
                    if (t461) {
                        uint8_t t462 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 32));
                        if (t462) {
                            gm_b16_8 t463;
                            GM_ST(void *, (uint8_t *)&t463, (void *)(gm_sgujtgfflv5dk));
                            GM_ST(uintptr_t, (uint8_t *)&t463 + 8, (uintptr_t)(7));
                            gm_l39 = t463;
                        } else {
                            uint8_t t464 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 33));
                            if (t464) {
                                gm_b16_8 t465;
                                GM_ST(void *, (uint8_t *)&t465, (void *)(gm_sh57gpir0vvh2));
                                GM_ST(uintptr_t, (uint8_t *)&t465 + 8, (uintptr_t)(23));
                                gm_l67 = t465;
                            } else {
                                gm_b16_8 t466;
                                GM_ST(void *, (uint8_t *)&t466, (void *)(gm_s03s7smc9pnp4));
                                GM_ST(uintptr_t, (uint8_t *)&t466 + 8, (uintptr_t)(7));
                                gm_l67 = t466;
                            }
                            gm_b16_8 t467 = gm_l67;
                            gm_l39 = t467;
                        }
                        void * t468 = gm_l0;
                        gm_tl874t2atnlh3 t469 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l34) + 4));
                        gm_b16_8 t470 = GM_LD(gm_b16_8, (((uint8_t *)&F.l34) + 16));
                        gm_b16_8 t471 = gm_l39;
                        void * t472 = gm_l0;
                        gm_t88rcucg1b7uk t473 = gm_l35;
                        gm_b16_8 t474 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t472, t473);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tfeab279c16rr t475;
                        GM_ST(gm_b16_8, ((uint8_t *)&t475 + 0), t470);
                        GM_ST(gm_b16_8, ((uint8_t *)&t475 + 16), t471);
                        GM_ST(gm_b16_8, ((uint8_t *)&t475 + 32), t474);
                        gm_b16_8 t476 = gm_f_format_isu6baa((void *)NULL, cx, NULL, &t475);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t477 = GM_LD(gm_b16_8, ((uint8_t *)&t476));
                        gm_b0_1 t478 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t468, t469, t477);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb37:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 53, 5);
            }
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_check_obligation_ss66lhk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_check_obligation_ss66lhk F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_t88rcucg1b7uk gm_l5; /* t */
    gm_t88rcucg1b7uk gm_l7; /* from0 */
    gm_t88rcucg1b7uk gm_l8; /* to */
    gm_tl874t2atnlh3 gm_l9; /* span */
    gm_t88rcucg1b7uk gm_l10; /* from */
    gm_closure gm_l11; /* numeric */
    uint8_t gm_l12; /* ff */
    uint8_t gm_l13; /* tf */
    gm_tpmdr2hmdhsqr gm_l16; /* <temporary array> */
    gm_b16_8 gm_l17; /* methods */
    gm_b16_8 gm_l18; /* hint */
    gm_b16_8 gm_l19; /* hidden */
    gm_tep2drsl9408b gm_l20; /* uv */
    gm_t88rcucg1b7uk gm_l21; /* e1 */
    gm_t88rcucg1b7uk gm_l22; /* ok1 */
    gm_t88rcucg1b7uk gm_l23; /* e2 */
    gm_t88rcucg1b7uk gm_l24; /* ok2 */
    gm_tep2drsl9408b gm_l25; /* uv */
    gm_b16_8 gm_l26; /* why */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    gm_b16_8 gm_l30; /* m */
    gm_t88rcucg1b7uk gm_l31; /* ty */
    gm_tl874t2atnlh3 gm_l32; /* span */
    gm_t88rcucg1b7uk gm_l33; /* t */
    gm_t88rcucg1b7uk gm_l35; /* t */
    uint8_t gm_l36; /* is_float */
    uint8_t gm_l37; /* ok */
    uint32_t gm_l38; /* p */
    gm_b16_8 gm_l39; /* what */
    GM_STACK_CHECK(&F, 4705u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l40;
    gm_tlehlk3mrhb8h gm_l41;
    gm_tlehlk3mrhb8h gm_l42;
    uint8_t gm_l43;
    gm_b16_8 gm_l44;
    gm_b16_8 gm_l45;
    gm_b16_8 gm_l46;
    gm_tdlpv0q69lov1 gm_l47;
    gm_tlehlk3mrhb8h gm_l48;
    gm_tlehlk3mrhb8h gm_l49;
    gm_b16_8 gm_l50;
    gm_tdlpv0q69lov1 gm_l51;
    uint8_t gm_l52;
    gm_tvbp5g7fh5fh0 gm_l53;
    uint8_t gm_l54;
    gm_tdlpv0q69lov1 gm_l55;
    uint8_t gm_l56;
    gm_tlehlk3mrhb8h gm_l57;
    gm_tlehlk3mrhb8h gm_l58;
    gm_tlehlk3mrhb8h gm_l59;
    uint8_t gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    gm_b16_8 gm_l67;
    {
        void * t48 = gm_l0;
        void * t49 = GM_LD(void *, (((uint8_t *)t48) + 384));
        void * t50 = (void *)(((uint8_t *)t49) + 8);
        F.l2 = t50;
        {
            {
                {
                    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)0ULL));
                    if (!t52) {
                        goto gm_lb2;
                    }
                    gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
                    gm_l3 = t53;
                    gm_tl874t2atnlh3 t54 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)a1) + 8) + 4));
                    gm_l4 = t54;
                    void * t55 = gm_l0;
                    void * t56 = (void *)(((uint8_t *)t55) + 440);
                    void * t57 = gm_l0;
                    void * t58 = GM_LD(void *, (((uint8_t *)t57) + 384));
                    gm_t88rcucg1b7uk t59 = gm_l3;
                    gm_t88rcucg1b7uk t60 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t56, t58, t59);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l5 = t60;
                    {
                        {
                            void * t61 = F.l2;
                            gm_t88rcucg1b7uk t62 = gm_l5;
                            uint8_t t63 = gm_f_is_unit_n83ttnb(t61, GM_CONV(gm_csguankko4lmhd, t62));
                            uint8_t t64 = (uint8_t)!t63;
                            if (!t64) {
                                goto gm_lb4;
                            }
                            {
                                void * t65 = F.l2;
                                gm_t88rcucg1b7uk t66 = gm_l5;
                                gm_tlehlk3mrhb8h t67;
                                gm_f_kind_jcnt4hm((void *)&t67, t65, GM_CONV(gm_csguankko4lmhd, t66));
                                uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&t67) + 0));
                                uint8_t t69 = (uint8_t)(!(t68 == ((uint8_t)5ULL)));
                                if (!t69) {
                                    goto gm_lb4;
                                }
                            }
                            void * t70 = F.l2;
                            gm_t88rcucg1b7uk t71 = gm_l5;
                            uint8_t t72 = gm_f_is_error_8k27gd1(t70, GM_CONV(gm_csguankko4lmhd, t71));
                            uint8_t t73 = (uint8_t)!t72;
                            if (!t73) {
                                goto gm_lb4;
                            }
                            {
                                gm_tl874t2atnlh3 t74 = gm_l4;
                                void * t75 = gm_l0;
                                gm_t88rcucg1b7uk t76 = gm_l5;
                                gm_b16_8 t77 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t75, t76);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t78;
                                GM_ST(gm_b16_8, ((uint8_t *)&t78 + 0), t77);
                                gm_b16_8 t79 = gm_f_format_2d2knap_sso7d0d((void *)NULL, cx, NULL, t78);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                                gm_t4gut2c9fj1kt t81;
                                gm_f_error_s6hn871_sso7d0d((void *)&t81, (void *)NULL, cx, NULL, t74, t80);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l6 = t81;
                            }
                            void * t82 = (void *)((uint8_t *)&F.l6);
                            gm_b16_8 t83;
                            GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sr8du5b2u9c7v));
                            GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(32));
                            uint32_t t84 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
                            uint32_t t85 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
                            uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
                            gm_tl874t2atnlh3 t87;
                            GM_ST(uint32_t, ((uint8_t *)&t87 + 0), t84);
                            GM_ST(uint32_t, ((uint8_t *)&t87 + 4), t85);
                            GM_ST(uint32_t, ((uint8_t *)&t87 + 8), t86);
                            gm_b16_8 t88;
                            GM_ST(void *, (uint8_t *)&t88, (void *)(gm_s9tjtf1373ti5));
                            GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(4));
                            gm_b0_1 t89 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t82, t83, t87, t88);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t90 = gm_l0;
                                void * t91 = GM_LD(void *, (((uint8_t *)t90) + 384));
                                gm_b0_1 t92 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t91, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l6)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    {
                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                        uint8_t t94 = (uint8_t)(t93 == ((uint8_t)1ULL));
                        if (!t94) {
                            goto gm_lb5;
                        }
                        gm_t88rcucg1b7uk t95 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
                        gm_l7 = t95;
                        gm_t88rcucg1b7uk t96 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)a1) + 8) + 4));
                        gm_l8 = t96;
                        gm_tl874t2atnlh3 t97 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)a1) + 8) + 8));
                        gm_l9 = t97;
                        void * t98 = gm_l0;
                        void * t99 = (void *)(((uint8_t *)t98) + 440);
                        void * t100 = gm_l0;
                        void * t101 = GM_LD(void *, (((uint8_t *)t100) + 384));
                        gm_t88rcucg1b7uk t102 = gm_l7;
                        gm_t88rcucg1b7uk t103 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t99, t101, t102);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l10 = t103;
                        void * t104 = F.l2;
                        gm_t88rcucg1b7uk t105 = gm_l10;
                        uint8_t t106 = gm_f_is_error_8k27gd1(t104, GM_CONV(gm_csguankko4lmhd, t105));
                        if (t106) {
                            gm_l40 = ((uint8_t)1);
                        } else {
                            void * t107 = gm_l0;
                            void * t108 = GM_LD(void *, (((uint8_t *)t107) + 384));
                            gm_t88rcucg1b7uk t109 = gm_l10;
                            gm_t88rcucg1b7uk t110 = gm_l8;
                            void * t111 = gm_l0;
                            uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t111) + 392));
                            uint8_t t113 = gm_f_conversion_ok_qftumna(t108, GM_CONV(gm_csguankko4lmhd, t109), GM_CONV(gm_csguankko4lmhd, t110), t112);
                            gm_l40 = t113;
                        }
                        uint8_t t114 = gm_l40;
                        if (t114) {
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
                        gm_closure t115 = ((gm_closure){(void *)gm_f_numeric_v4pf9o5, (void *)&F.h, cx});
                        gm_l11 = t115;
                        void * t116 = F.l2;
                        gm_t88rcucg1b7uk t117 = gm_l10;
                        gm_f_kind_jcnt4hm((void *)&gm_l41, t116, GM_CONV(gm_csguankko4lmhd, t117));
                        {
                            {
                                uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                                uint8_t t119 = (uint8_t)(t118 == ((uint8_t)3ULL));
                                if (!t119) {
                                    goto gm_lb7;
                                }
                                gm_l12 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l12 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 66, 19);
                        }
gm_lb6:;
                        void * t120 = F.l2;
                        gm_t88rcucg1b7uk t121 = gm_l8;
                        gm_f_kind_jcnt4hm((void *)&gm_l42, t120, GM_CONV(gm_csguankko4lmhd, t121));
                        {
                            {
                                uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                                uint8_t t123 = (uint8_t)(t122 == ((uint8_t)3ULL));
                                if (!t123) {
                                    goto gm_lb10;
                                }
                                gm_l13 = ((uint8_t)1);
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                gm_l13 = ((uint8_t)0);
                                goto gm_lb9;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 67, 19);
                        }
gm_lb9:;
                    }
                    {
                        gm_closure t124 = gm_l11;
                        gm_t88rcucg1b7uk t125 = gm_l10;
                        gm_closure t126 = t124;
                        gm_node *ccx127 = t126.cx;
                        void * t128 = t126.code;
                        uint8_t t129;
                        if (GM_PTR_TAGGED(t128)) {
                            t129 = ((uint8_t (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t128))(GM_CONV(gm_csguankko4lmhd, t125));
                        } else {
                            t129 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t128)(t126.env, ccx127, NULL, t125);
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t130 = (uint8_t)!t129;
                        if (t130) {
                            gm_l43 = ((uint8_t)1);
                        } else {
                            gm_closure t131 = gm_l11;
                            gm_t88rcucg1b7uk t132 = gm_l8;
                            gm_closure t133 = t131;
                            gm_node *ccx134 = t133.cx;
                            void * t135 = t133.code;
                            uint8_t t136;
                            if (GM_PTR_TAGGED(t135)) {
                                t136 = ((uint8_t (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t135))(GM_CONV(gm_csguankko4lmhd, t132));
                            } else {
                                t136 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t135)(t133.env, ccx134, NULL, t132);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t137 = (uint8_t)!t136;
                            gm_l43 = t137;
                        }
                        uint8_t t138 = gm_l43;
                        if (t138) {
                            gm_b16_8 t139 = gm_f_empty_slice_5nn7ph0();
                            gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&t139));
                            gm_l17 = t140;
                        } else {
                            {
                                {
                                    uint8_t t141 = gm_l12;
                                    uint8_t t142 = (uint8_t)!t141;
                                    if (!t142) {
                                        goto gm_lb13;
                                    }
                                    uint8_t t143 = gm_l13;
                                    uint8_t t144 = (uint8_t)!t143;
                                    if (!t144) {
                                        goto gm_lb13;
                                    }
                                    gm_b16_8 t145;
                                    GM_ST(void *, (uint8_t *)&t145, (void *)(gm_sfrjcsmisriv1));
                                    GM_ST(uintptr_t, (uint8_t *)&t145 + 8, (uintptr_t)(2));
                                    gm_b16_8 t146;
                                    GM_ST(void *, (uint8_t *)&t146, (void *)(gm_smfcg1br7cqb0));
                                    GM_ST(uintptr_t, (uint8_t *)&t146 + 8, (uintptr_t)(4));
                                    gm_b16_8 t147;
                                    GM_ST(void *, (uint8_t *)&t147, (void *)(gm_s02419ud122hi));
                                    GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(7));
                                    gm_b16_8 t148;
                                    GM_ST(void *, (uint8_t *)&t148, (void *)(gm_sbanjlvk3n14i));
                                    GM_ST(uintptr_t, (uint8_t *)&t148 + 8, (uintptr_t)(3));
                                    gm_tdmi4fk9nhqa7 t149;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t149 + 0), t145);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t149 + 16), t146);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t149 + 32), t147);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t149 + 48), t148);
                                    F.l14 = t149;
                                    void * t150 = (void *)((uint8_t *)&F.l14);
                                    uint64_t t151 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
                                    gm_b16_8 t152;
                                    GM_ST(void *, (uint8_t *)&t152, (void *)(((uint8_t *)t150 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                    GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(t151));
                                    gm_l44 = t152;
                                    goto gm_lb12;
                                }
gm_lb13:;
                                {
                                    {
                                        uint8_t t153 = gm_l12;
                                        if (!t153) {
                                            goto gm_lb15;
                                        }
                                        uint8_t t154 = gm_l13;
                                        uint8_t t155 = (uint8_t)!t154;
                                        if (!t155) {
                                            goto gm_lb15;
                                        }
                                        gm_b16_8 t156;
                                        GM_ST(void *, (uint8_t *)&t156, (void *)(gm_s7f68g16j7a3o));
                                        GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(5));
                                        gm_b16_8 t157;
                                        GM_ST(void *, (uint8_t *)&t157, (void *)(gm_sjb60mo5hejk2));
                                        GM_ST(uintptr_t, (uint8_t *)&t157 + 8, (uintptr_t)(5));
                                        gm_b16_8 t158;
                                        GM_ST(void *, (uint8_t *)&t158, (void *)(gm_s02419ud122hi));
                                        GM_ST(uintptr_t, (uint8_t *)&t158 + 8, (uintptr_t)(7));
                                        gm_b16_8 t159;
                                        GM_ST(void *, (uint8_t *)&t159, (void *)(gm_sbanjlvk3n14i));
                                        GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(3));
                                        gm_tdmi4fk9nhqa7 t160;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t160 + 0), t156);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t160 + 16), t157);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t160 + 32), t158);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t160 + 48), t159);
                                        F.l15 = t160;
                                        void * t161 = (void *)((uint8_t *)&F.l15);
                                        uint64_t t162 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
                                        gm_b16_8 t163;
                                        GM_ST(void *, (uint8_t *)&t163, (void *)(((uint8_t *)t161 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                        GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(t162));
                                        gm_l45 = t163;
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    gm_b16_8 t164;
                                    GM_ST(void *, (uint8_t *)&t164, (void *)(gm_sfrjcsmisriv1));
                                    GM_ST(uintptr_t, (uint8_t *)&t164 + 8, (uintptr_t)(2));
                                    gm_tpmdr2hmdhsqr t165;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t165 + 0), t164);
                                    gm_l16 = t165;
                                    void * t166 = (void *)((uint8_t *)&gm_l16);
                                    uint64_t t167 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                    gm_b16_8 t168;
                                    GM_ST(void *, (uint8_t *)&t168, (void *)(((uint8_t *)t166 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                    GM_ST(uintptr_t, (uint8_t *)&t168 + 8, (uintptr_t)(t167));
                                    gm_l45 = t168;
                                }
gm_lb14:;
                                gm_b16_8 t169 = gm_l45;
                                gm_l44 = t169;
                            }
gm_lb12:;
                            gm_b16_8 t170 = gm_l44;
                            gm_l17 = t170;
                        }
                        gm_b16_8 t171;
                        GM_ST(void *, (uint8_t *)&t171, (void *)(gm_svknltl22rlbs));
                        GM_ST(uintptr_t, (uint8_t *)&t171 + 8, (uintptr_t)(8));
                        gm_l18 = t171;
                        void * t172 = gm_l0;
                        void * t173 = GM_LD(void *, (((uint8_t *)t172) + 384));
                        gm_t88rcucg1b7uk t174 = gm_l8;
                        gm_tkn42u7na3t81 t175 = gm_f_bits_struct_ty_l1kjtap(t173, GM_CONV(gm_csguankko4lmhd, t174));
                        gm_t88rcucg1b7uk t176 = gm_l10;
                        gm_tkn42u7na3t81 t177;
                        GM_ST(uint8_t, (uint8_t *)&t177 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t177 + 6, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t177), t176);
                        ((uint8_t *)&t177)[4] = 1;
                        uint8_t t178 = (gm_eqs65r2l0loh(((uint8_t *)&t175), ((uint8_t *)&t177)));
                        if (t178) {
                            void * t179 = gm_l0;
                            void * t180 = GM_LD(void *, (((uint8_t *)t179) + 384));
                            gm_t88rcucg1b7uk t181 = gm_l8;
                            void * t182 = gm_l0;
                            uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)t182) + 392));
                            gm_b16_8 t184 = gm_f_hidden_reason_9q2q4h5_sso7d0d((void *)NULL, cx, NULL, t180, t181, t183);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l19 = t184;
                        } else {
                            void * t185 = gm_l0;
                            void * t186 = GM_LD(void *, (((uint8_t *)t185) + 384));
                            gm_t88rcucg1b7uk t187 = gm_l10;
                            gm_tkn42u7na3t81 t188 = gm_f_bits_struct_ty_l1kjtap(t186, GM_CONV(gm_csguankko4lmhd, t187));
                            gm_t88rcucg1b7uk t189 = gm_l8;
                            gm_tkn42u7na3t81 t190;
                            GM_ST(uint8_t, (uint8_t *)&t190 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t190 + 6, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t190), t189);
                            ((uint8_t *)&t190)[4] = 1;
                            uint8_t t191 = (gm_eqs65r2l0loh(((uint8_t *)&t188), ((uint8_t *)&t190)));
                            if (t191) {
                                void * t192 = gm_l0;
                                void * t193 = GM_LD(void *, (((uint8_t *)t192) + 384));
                                gm_t88rcucg1b7uk t194 = gm_l10;
                                void * t195 = gm_l0;
                                uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)t195) + 392));
                                gm_b16_8 t197 = gm_f_hidden_reason_9q2q4h5_sso7d0d((void *)NULL, cx, NULL, t193, t194, t196);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l46 = t197;
                            } else {
                                gm_b16_8 t198;
                                GM_ST(void *, (uint8_t *)&t198, (void *)(gm_sr4qbrk6tlgaa));
                                GM_ST(uintptr_t, (uint8_t *)&t198 + 8, (uintptr_t)(0));
                                gm_l46 = t198;
                            }
                            gm_b16_8 t199 = gm_l46;
                            gm_l19 = t199;
                        }
                    }
                    {
                        gm_b16_8 t200 = gm_l19;
                        gm_b16_8 t201;
                        GM_ST(void *, (uint8_t *)&t201, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t201 + 8, (uintptr_t)(0));
                        uint8_t t202 = (!gm_eq0iqiubfm7e(((uint8_t *)&t200), ((uint8_t *)&t201)));
                        if (t202) {
                            gm_b16_8 t203 = gm_l19;
                            gm_l18 = t203;
                        } else {
                            void * t204 = gm_l0;
                            void * t205 = GM_LD(void *, (((uint8_t *)t204) + 384));
                            gm_t88rcucg1b7uk t206 = gm_l8;
                            gm_tkn42u7na3t81 t207 = gm_f_bits_struct_ty_l1kjtap(t205, GM_CONV(gm_csguankko4lmhd, t206));
                            gm_t88rcucg1b7uk t208 = gm_l10;
                            gm_tkn42u7na3t81 t209;
                            GM_ST(uint8_t, (uint8_t *)&t209 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t209 + 6, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t209), t208);
                            ((uint8_t *)&t209)[4] = 1;
                            uint8_t t210 = (gm_eqs65r2l0loh(((uint8_t *)&t207), ((uint8_t *)&t209)));
                            if (t210) {
                                void * t211 = gm_l0;
                                gm_t88rcucg1b7uk t212 = gm_l10;
                                gm_b16_8 t213 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t211, t212);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t214 = gm_l0;
                                gm_t88rcucg1b7uk t215 = gm_l8;
                                gm_b16_8 t216 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t214, t215);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t217 = gm_l0;
                                gm_t88rcucg1b7uk t218 = gm_l8;
                                gm_b16_8 t219 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t217, t218);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tfeab279c16rr t220;
                                GM_ST(gm_b16_8, ((uint8_t *)&t220 + 0), t213);
                                GM_ST(gm_b16_8, ((uint8_t *)&t220 + 16), t216);
                                GM_ST(gm_b16_8, ((uint8_t *)&t220 + 32), t219);
                                gm_b16_8 t221 = gm_f_format_ebi1ob2_sso7d0d((void *)NULL, cx, NULL, &t220);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
                                gm_l18 = t222;
                            } else {
                                {
                                    {
                                        {
                                            void * t223 = gm_l0;
                                            void * t224 = GM_LD(void *, (((uint8_t *)t223) + 384));
                                            gm_t88rcucg1b7uk t225 = gm_l10;
                                            gm_f_union_variants_a7khaqp((void *)&gm_l47, t224, GM_CONV(gm_csguankko4lmhd, t225));
                                        }
                                        uint8_t t226 = (uint8_t)((((uint8_t *)&gm_l47))[24] != 0);
                                        if (!t226) {
                                            goto gm_lb17;
                                        }
                                        {
                                            memmove(((uint8_t *)&gm_l20), ((uint8_t *)&gm_l47), 24);
                                        }
                                        void * t227 = F.l2;
                                        gm_t88rcucg1b7uk t228 = gm_l8;
                                        uint8_t t229 = gm_f_is_integer_8d4f9ek(t227, GM_CONV(gm_csguankko4lmhd, t228));
                                        if (!t229) {
                                            goto gm_lb17;
                                        }
                                        {
                                            void * t230 = gm_l0;
                                            gm_t88rcucg1b7uk t231 = gm_l10;
                                            gm_b16_8 t232 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t230, t231);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t233 = gm_l0;
                                            gm_t88rcucg1b7uk t234 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l20) + 16));
                                            gm_b16_8 t235 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t233, t234);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t236 = gm_l0;
                                            gm_t88rcucg1b7uk t237 = gm_l8;
                                            gm_b16_8 t238 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t236, t237);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tfeab279c16rr t239;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t239 + 0), t232);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t239 + 16), t235);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t239 + 32), t238);
                                            gm_b16_8 t240 = gm_f_format_teush0i_sso7d0d((void *)NULL, cx, NULL, &t239);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t241 = GM_LD(gm_b16_8, ((uint8_t *)&t240));
                                            gm_l18 = t241;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    {
                                        {
                                            {
                                                void * t242 = F.l2;
                                                gm_t88rcucg1b7uk t243 = gm_l10;
                                                gm_f_kind_jcnt4hm((void *)&gm_l48, t242, GM_CONV(gm_csguankko4lmhd, t243));
                                            }
                                            uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)&gm_l48) + 0));
                                            uint8_t t245 = (uint8_t)(t244 == ((uint8_t)14ULL));
                                            if (!t245) {
                                                goto gm_lb19;
                                            }
                                            gm_t88rcucg1b7uk t246 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l48) + 8));
                                            gm_l21 = t246;
                                            gm_t88rcucg1b7uk t247 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l48) + 8) + 4));
                                            gm_l22 = t247;
                                            {
                                                void * t248 = F.l2;
                                                gm_t88rcucg1b7uk t249 = gm_l8;
                                                gm_f_kind_jcnt4hm((void *)&gm_l49, t248, GM_CONV(gm_csguankko4lmhd, t249));
                                            }
                                            uint8_t t250 = GM_LD(uint8_t, (((uint8_t *)&gm_l49) + 0));
                                            uint8_t t251 = (uint8_t)(t250 == ((uint8_t)14ULL));
                                            if (!t251) {
                                                goto gm_lb19;
                                            }
                                            gm_t88rcucg1b7uk t252 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l49) + 8));
                                            gm_l23 = t252;
                                            gm_t88rcucg1b7uk t253 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l49) + 8) + 4));
                                            gm_l24 = t253;
                                            void * t254 = gm_l0;
                                            gm_t88rcucg1b7uk t255 = gm_l21;
                                            gm_t88rcucg1b7uk t256 = gm_l23;
                                            uint8_t t257 = gm_f_converts_s0g6ok6_sso7d0d((void *)NULL, cx, NULL, t254, t255, t256);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t258 = (uint8_t)!t257;
                                            if (t258) {
                                                void * t259 = gm_l0;
                                                gm_t88rcucg1b7uk t260 = gm_l21;
                                                gm_b16_8 t261 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t259, t260);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t262 = gm_l0;
                                                gm_t88rcucg1b7uk t263 = gm_l23;
                                                gm_b16_8 t264 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t262, t263);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t6j6smj7qoctu t265;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t265 + 0), t261);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t265 + 16), t264);
                                                gm_b16_8 t266 = gm_f_format_gi4f67m_sso7d0d((void *)NULL, cx, NULL, &t265);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t267 = GM_LD(gm_b16_8, ((uint8_t *)&t266));
                                                gm_l50 = t267;
                                            } else {
                                                void * t268 = gm_l0;
                                                gm_t88rcucg1b7uk t269 = gm_l22;
                                                gm_b16_8 t270 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t268, t269);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t271 = gm_l0;
                                                gm_t88rcucg1b7uk t272 = gm_l24;
                                                gm_b16_8 t273 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t271, t272);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t6j6smj7qoctu t274;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t274 + 0), t270);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t274 + 16), t273);
                                                gm_b16_8 t275 = gm_f_format_7ja8q3l_sso7d0d((void *)NULL, cx, NULL, &t274);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t276 = GM_LD(gm_b16_8, ((uint8_t *)&t275));
                                                gm_l50 = t276;
                                            }
                                            gm_b16_8 t277 = gm_l50;
                                            gm_l18 = t277;
                                            goto gm_lb18;
                                        }
gm_lb19:;
                                        {
                                            {
                                                {
                                                    void * t278 = gm_l0;
                                                    void * t279 = GM_LD(void *, (((uint8_t *)t278) + 384));
                                                    gm_t88rcucg1b7uk t280 = gm_l8;
                                                    gm_f_union_variants_a7khaqp((void *)&gm_l51, t279, GM_CONV(gm_csguankko4lmhd, t280));
                                                }
                                                uint8_t t281 = (uint8_t)((((uint8_t *)&gm_l51))[24] != 0);
                                                if (!t281) {
                                                    goto gm_lb21;
                                                }
                                                {
                                                    memmove(((uint8_t *)&gm_l25), ((uint8_t *)&gm_l51), 24);
                                                }
                                                void * t282 = F.l2;
                                                gm_t88rcucg1b7uk t283 = gm_l10;
                                                uint8_t t284 = gm_f_is_integer_8d4f9ek(t282, GM_CONV(gm_csguankko4lmhd, t283));
                                                uint8_t t285 = (uint8_t)!t284;
                                                if (t285) {
                                                    gm_l52 = ((uint8_t)1);
                                                } else {
                                                    gm_b16_8 t286 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l25));
                                                    gm_b16_8 t287 = GM_LD(gm_b16_8, ((uint8_t *)&t286));
                                                    uint8_t t288 = gm_f_has_payload_4er6cr7(t287);
                                                    gm_l52 = t288;
                                                }
                                                uint8_t t289 = gm_l52;
                                                if (!t289) {
                                                    goto gm_lb21;
                                                }
                                                {
                                                    {
                                                        void * t290 = gm_l0;
                                                        gm_t88rcucg1b7uk t291 = gm_l10;
                                                        gm_t88rcucg1b7uk t292 = gm_l8;
                                                        gm_f_lift_variant_ptko7np_sso7d0d((void *)&gm_l53, (void *)NULL, cx, NULL, t290, t291, t292);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint8_t t293 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                                                        uint8_t t294 = (uint8_t)(t293 == ((uint8_t)4ULL));
                                                        if (!t294) {
                                                            goto gm_lb23;
                                                        }
                                                        gm_b16_8 t295 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                                                        gm_l26 = t295;
                                                        gm_b16_8 t296 = gm_l26;
                                                        gm_tnpifv20irnph t297;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t297 + 0), t296);
                                                        gm_b16_8 t298 = gm_f_format_407qqln_sso7d0d((void *)NULL, cx, NULL, t297);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&t298));
                                                        gm_l18 = t299;
                                                        goto gm_lb22;
                                                    }
gm_lb23:;
                                                }
gm_lb22:;
                                                goto gm_lb20;
                                            }
gm_lb21:;
                                            {
                                                {
                                                    void * t300 = F.l2;
                                                    gm_t88rcucg1b7uk t301 = gm_l10;
                                                    uint8_t t302 = gm_f_is_integer_8d4f9ek(t300, GM_CONV(gm_csguankko4lmhd, t301));
                                                    if (!t302) {
                                                        goto gm_lb25;
                                                    }
                                                    void * t303 = gm_l0;
                                                    void * t304 = GM_LD(void *, (((uint8_t *)t303) + 384));
                                                    gm_t88rcucg1b7uk t305 = gm_l8;
                                                    gm_f_union_variants_a7khaqp((void *)&gm_l55, t304, GM_CONV(gm_csguankko4lmhd, t305));
                                                    {
                                                        {
                                                            uint8_t t306 = (uint8_t)((((uint8_t *)&gm_l55))[24] != 0);
                                                            if (t306) {
                                                                goto gm_lb27;
                                                            }
                                                            gm_l54 = ((uint8_t)0);
                                                            goto gm_lb26;
                                                        }
gm_lb27:;
                                                        {
                                                            gm_l54 = ((uint8_t)1);
                                                            goto gm_lb26;
                                                        }
gm_lb28:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 100, 48);
                                                    }
gm_lb26:;
                                                    uint8_t t307 = gm_l54;
                                                    if (!t307) {
                                                        goto gm_lb25;
                                                    }
                                                    void * t308 = gm_l0;
                                                    gm_t88rcucg1b7uk t309 = gm_l8;
                                                    gm_b16_8 t310 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t308, t309);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tnpifv20irnph t311;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t311 + 0), t310);
                                                    gm_b16_8 t312 = gm_f_format_ff04b4o_sso7d0d((void *)NULL, cx, NULL, t311);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)&t312));
                                                    gm_l18 = t313;
                                                    goto gm_lb24;
                                                }
gm_lb25:;
                                                uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                                uint8_t t315 = (t314 > ((uint64_t)0ULL));
                                                if (t315) {
                                                    gm_trqfvmjtt4sij t316;
                                                    gm_f_list_epvducg_sso7d0d((void *)&t316, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    F.l27 = t316;
                                                    gm_b16_8 t317 = gm_l17;
                                                    gm_l28 = t317;
                                                    gm_l29 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t319 = gm_l29;
                                                            uint64_t t320 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                            uint8_t t321 = (t319 < t320);
                                                            if (!t321) {
                                                                goto gm_lb29;
                                                            }
                                                            {
                                                                void * t322 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                                                uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                                uint64_t t324 = gm_l29;
                                                                {
                                                                    {
                                                                        gm_b16_8 t325 = GM_LD(gm_b16_8, (((uint8_t *)t322) + (uintptr_t)t324 * 16));
                                                                        gm_l30 = t325;
                                                                        void * t326 = (void *)((uint8_t *)&F.l27);
                                                                        gm_b16_8 t327 = gm_l30;
                                                                        void * t328 = gm_l0;
                                                                        gm_t88rcucg1b7uk t329 = gm_l8;
                                                                        gm_b16_8 t330 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t328, t329);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll318;
                                                                        }
                                                                        gm_t6j6smj7qoctu t331;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t331 + 0), t327);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t331 + 16), t330);
                                                                        gm_b16_8 t332 = gm_f_format_61q4vm1_sso7d0d((void *)NULL, cx, NULL, &t331);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll318;
                                                                        }
                                                                        gm_b16_8 t333 = GM_LD(gm_b16_8, ((uint8_t *)&t332));
                                                                        gm_b0_1 t334 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t326, t333);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll318;
                                                                        }
                                                                        goto gm_lb32;
                                                                    }
gm_lb33:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 104, 17);
                                                                }
gm_lb32:;
                                                            }
gm_lb31:;
                                                            uint64_t t335 = gm_l29;
                                                            uint64_t t336 = (uint64_t)((uint64_t)t335 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l29 = t336;
                                                        }
                                                    }
                                                    goto gm_ls337;
gm_ll318:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb29; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb31; }
                                                    }
                                                    goto gm_lad;
gm_ls337:;
gm_lb29:;
                                                    gm_b16_8 t338 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
                                                    gm_b16_8 t339 = GM_LD(gm_b16_8, ((uint8_t *)&t338));
                                                    gm_b16_8 t340;
                                                    GM_ST(void *, (uint8_t *)&t340, (void *)(gm_sg5gdnrith2i6));
                                                    GM_ST(uintptr_t, (uint8_t *)&t340 + 8, (uintptr_t)(2));
                                                    gm_b16_8 t341 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t339, t340);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tnpifv20irnph t342;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t342 + 0), t341);
                                                    gm_b16_8 t343 = gm_f_format_ja2c5em_sso7d0d((void *)NULL, cx, NULL, t342);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t344 = GM_LD(gm_b16_8, ((uint8_t *)&t343));
                                                    gm_l18 = t344;
                                                }
                                            }
gm_lb24:;
                                        }
gm_lb20:;
                                    }
gm_lb18:;
                                }
gm_lb16:;
                            }
                        }
                    }
                    {
                        void * t345 = gm_l0;
                        gm_tl874t2atnlh3 t346 = gm_l9;
                        void * t347 = gm_l0;
                        gm_t88rcucg1b7uk t348 = gm_l8;
                        gm_b16_8 t349 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t347, t348);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t350 = gm_l0;
                        gm_t88rcucg1b7uk t351 = gm_l10;
                        gm_b16_8 t352 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t350, t351);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t353 = gm_l18;
                        gm_tfeab279c16rr t354;
                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 0), t349);
                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 16), t352);
                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 32), t353);
                        gm_b16_8 t355 = gm_f_format_c5b6tc3_sso7d0d((void *)NULL, cx, NULL, &t354);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t356 = GM_LD(gm_b16_8, ((uint8_t *)&t355));
                        gm_b0_1 t357 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t345, t346, t356);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb1;
                    }
                }
gm_lb5:;
            }
            {
                {
                    uint8_t t358 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t359 = (uint8_t)(t358 == ((uint8_t)2ULL));
                    if (!t359) {
                        goto gm_lb34;
                    }
                    gm_t88rcucg1b7uk t360 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
                    gm_l31 = t360;
                    gm_tl874t2atnlh3 t361 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)a1) + 8) + 4));
                    gm_l32 = t361;
                    void * t362 = gm_l0;
                    void * t363 = (void *)(((uint8_t *)t362) + 440);
                    void * t364 = gm_l0;
                    void * t365 = GM_LD(void *, (((uint8_t *)t364) + 384));
                    gm_t88rcucg1b7uk t366 = gm_l31;
                    gm_t88rcucg1b7uk t367 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t363, t365, t366);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l33 = t367;
                    {
                        {
                            void * t368 = F.l2;
                            gm_t88rcucg1b7uk t369 = gm_l33;
                            uint8_t t370 = gm_f_is_error_8k27gd1(t368, GM_CONV(gm_csguankko4lmhd, t369));
                            uint8_t t371 = (uint8_t)!t370;
                            if (!t371) {
                                goto gm_lb36;
                            }
                            void * t372 = gm_l0;
                            void * t373 = GM_LD(void *, (((uint8_t *)t372) + 384));
                            gm_t88rcucg1b7uk t374 = gm_l33;
                            uint8_t t375 = gm_f_has_ord_1io9knm(t373, GM_CONV(gm_csguankko4lmhd, t374));
                            uint8_t t376 = (uint8_t)!t375;
                            if (!t376) {
                                goto gm_lb36;
                            }
                            void * t377 = gm_l0;
                            gm_tl874t2atnlh3 t378 = gm_l32;
                            void * t379 = gm_l0;
                            gm_t88rcucg1b7uk t380 = gm_l33;
                            gm_b16_8 t381 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t379, t380);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t382;
                            GM_ST(gm_b16_8, ((uint8_t *)&t382 + 0), t381);
                            gm_b16_8 t383 = gm_f_format_095q43u_sso7d0d((void *)NULL, cx, NULL, t382);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t384 = GM_LD(gm_b16_8, ((uint8_t *)&t383));
                            gm_b0_1 t385 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t377, t378, t384);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb35;
                        }
gm_lb36:;
                    }
gm_lb35:;
                    goto gm_lb1;
                }
gm_lb34:;
                {
                    uint8_t t386 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t387 = (uint8_t)(t386 == ((uint8_t)3ULL));
                    if (!t387) {
                        goto gm_lb37;
                    }
                    {
                        memmove(((uint8_t *)&F.l34), (((uint8_t *)a1) + 8), 40);
                    }
                    void * t388 = gm_l0;
                    void * t389 = (void *)(((uint8_t *)t388) + 440);
                    void * t390 = gm_l0;
                    void * t391 = GM_LD(void *, (((uint8_t *)t390) + 384));
                    gm_t88rcucg1b7uk t392 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l34));
                    gm_t88rcucg1b7uk t393 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t389, t391, t392);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l35 = t393;
                    {
                        void * t394 = F.l2;
                        gm_t88rcucg1b7uk t395 = gm_l35;
                        gm_f_kind_jcnt4hm((void *)&gm_l57, t394, GM_CONV(gm_csguankko4lmhd, t395));
                    }
                    {
                        {
                            uint8_t t396 = GM_LD(uint8_t, (((uint8_t *)&gm_l57) + 0));
                            uint8_t t397 = (uint8_t)(t396 == ((uint8_t)11ULL));
                            if (!t397) {
                                goto gm_lb39;
                            }
                            gm_l56 = ((uint8_t)1);
                            goto gm_lb38;
                        }
gm_lb39:;
                        {
                            uint8_t t398 = GM_LD(uint8_t, (((uint8_t *)&gm_l57) + 0));
                            uint8_t t399 = (uint8_t)(t398 == ((uint8_t)20ULL));
                            if (!t399) {
                                goto gm_lb40;
                            }
                            gm_l56 = ((uint8_t)1);
                            goto gm_lb38;
                        }
gm_lb40:;
                        {
                            gm_l56 = ((uint8_t)0);
                            goto gm_lb38;
                        }
gm_lb41:;
                        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 117, 16);
                    }
gm_lb38:;
                    uint8_t t400 = gm_l56;
                    if (t400) {
                        void * t401 = gm_l0;
                        gm_tl874t2atnlh3 t402 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l34) + 4));
                        gm_b16_8 t403;
                        GM_ST(void *, (uint8_t *)&t403, (void *)(gm_snqm9b8h9b70a));
                        GM_ST(uintptr_t, (uint8_t *)&t403 + 8, (uintptr_t)(119));
                        gm_b0_1 t404 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t401, t402, t403);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    void * t405 = F.l2;
                    gm_t88rcucg1b7uk t406 = gm_l35;
                    uint8_t t407 = gm_f_is_error_8k27gd1(t405, GM_CONV(gm_csguankko4lmhd, t406));
                    if (t407) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t408 = F.l2;
                        gm_t88rcucg1b7uk t409 = gm_l35;
                        gm_f_kind_jcnt4hm((void *)&gm_l58, t408, GM_CONV(gm_csguankko4lmhd, t409));
                    }
                    {
                        {
                            uint8_t t410 = GM_LD(uint8_t, (((uint8_t *)&gm_l58) + 0));
                            uint8_t t411 = (uint8_t)(t410 == ((uint8_t)3ULL));
                            if (!t411) {
                                goto gm_lb43;
                            }
                            gm_l36 = ((uint8_t)1);
                            goto gm_lb42;
                        }
gm_lb43:;
                        {
                            gm_l36 = ((uint8_t)0);
                            goto gm_lb42;
                        }
gm_lb44:;
                        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 122, 25);
                    }
gm_lb42:;
                    gm_l37 = ((uint8_t)0);
                    {
                        {
                            void * t412 = F.l2;
                            gm_t88rcucg1b7uk t413 = gm_l35;
                            gm_f_kind_jcnt4hm((void *)&gm_l59, t412, GM_CONV(gm_csguankko4lmhd, t413));
                            uint8_t t414 = GM_LD(uint8_t, (((uint8_t *)&gm_l59) + 0));
                            uint8_t t415 = (uint8_t)(t414 == ((uint8_t)19ULL));
                            if (!t415) {
                                goto gm_lb46;
                            }
                            uint32_t t416 = GM_LD(uint32_t, (((uint8_t *)&gm_l59) + 8));
                            gm_l38 = t416;
                            uint8_t t417 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 32));
                            if (t417) {
                                void * t418 = gm_l0;
                                void * t419 = GM_LD(void *, (((uint8_t *)t418) + 384));
                                uint32_t t420 = gm_l38;
                                gm_t9qkh0rsooc8d t421;
                                GM_ST(uint8_t, ((uint8_t *)&t421 + 0), ((uint8_t)3ULL));
                                uint8_t t422 = gm_f_param_has_2r09oc7(t419, t420, t421);
                                gm_l61 = t422;
                            } else {
                                void * t423 = gm_l0;
                                void * t424 = GM_LD(void *, (((uint8_t *)t423) + 384));
                                uint32_t t425 = gm_l38;
                                gm_t9qkh0rsooc8d t426;
                                GM_ST(uint8_t, ((uint8_t *)&t426 + 0), ((uint8_t)2ULL));
                                uint8_t t427 = gm_f_param_has_2r09oc7(t424, t425, t426);
                                gm_l61 = t427;
                            }
                            uint8_t t428 = gm_l61;
                            if (t428) {
                                uint8_t t429 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 33));
                                uint8_t t430 = (uint8_t)!t429;
                                if (t430) {
                                    gm_l62 = ((uint8_t)1);
                                } else {
                                    void * t431 = gm_l0;
                                    void * t432 = GM_LD(void *, (((uint8_t *)t431) + 384));
                                    uint32_t t433 = gm_l38;
                                    gm_t9qkh0rsooc8d t434;
                                    GM_ST(uint8_t, ((uint8_t *)&t434 + 0), ((uint8_t)4ULL));
                                    uint8_t t435 = gm_f_param_has_2r09oc7(t432, t433, t434);
                                    gm_l62 = t435;
                                }
                                uint8_t t436 = gm_l62;
                                gm_l60 = t436;
                            } else {
                                gm_l60 = ((uint8_t)0);
                            }
                            uint8_t t437 = gm_l60;
                            gm_l37 = t437;
                            goto gm_lb45;
                        }
gm_lb46:;
                        uint8_t t438 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 32));
                        if (t438) {
                            void * t439 = F.l2;
                            gm_t88rcucg1b7uk t440 = gm_l35;
                            uint8_t t441 = gm_f_is_integer_8d4f9ek(t439, GM_CONV(gm_csguankko4lmhd, t440));
                            if (t441) {
                                uint8_t t442 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 33));
                                uint8_t t443 = (uint8_t)!t442;
                                if (t443) {
                                    gm_l64 = ((uint8_t)1);
                                } else {
                                    void * t444 = F.l2;
                                    gm_t88rcucg1b7uk t445 = gm_l35;
                                    uint8_t t446 = gm_f_is_signed_integer_s66djm7(t444, GM_CONV(gm_csguankko4lmhd, t445));
                                    gm_l64 = t446;
                                }
                                uint8_t t447 = gm_l64;
                                gm_l63 = t447;
                            } else {
                                gm_l63 = ((uint8_t)0);
                            }
                            uint8_t t448 = gm_l63;
                            gm_l37 = t448;
                        } else {
                            uint8_t t449 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 33));
                            if (t449) {
                                void * t450 = F.l2;
                                gm_t88rcucg1b7uk t451 = gm_l35;
                                uint8_t t452 = gm_f_is_signed_integer_s66djm7(t450, GM_CONV(gm_csguankko4lmhd, t451));
                                if (t452) {
                                    gm_l65 = ((uint8_t)1);
                                } else {
                                    uint8_t t453 = gm_l36;
                                    gm_l65 = t453;
                                }
                                uint8_t t454 = gm_l65;
                                gm_l37 = t454;
                            } else {
                                void * t455 = F.l2;
                                gm_t88rcucg1b7uk t456 = gm_l35;
                                uint8_t t457 = gm_f_is_integer_8d4f9ek(t455, GM_CONV(gm_csguankko4lmhd, t456));
                                if (t457) {
                                    gm_l66 = ((uint8_t)1);
                                } else {
                                    uint8_t t458 = gm_l36;
                                    gm_l66 = t458;
                                }
                                uint8_t t459 = gm_l66;
                                gm_l37 = t459;
                            }
                        }
                    }
gm_lb45:;
                    uint8_t t460 = gm_l37;
                    uint8_t t461 = (uint8_t)!t460;
                    if (t461) {
                        uint8_t t462 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 32));
                        if (t462) {
                            gm_b16_8 t463;
                            GM_ST(void *, (uint8_t *)&t463, (void *)(gm_sgujtgfflv5dk));
                            GM_ST(uintptr_t, (uint8_t *)&t463 + 8, (uintptr_t)(7));
                            gm_l39 = t463;
                        } else {
                            uint8_t t464 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 33));
                            if (t464) {
                                gm_b16_8 t465;
                                GM_ST(void *, (uint8_t *)&t465, (void *)(gm_sh57gpir0vvh2));
                                GM_ST(uintptr_t, (uint8_t *)&t465 + 8, (uintptr_t)(23));
                                gm_l67 = t465;
                            } else {
                                gm_b16_8 t466;
                                GM_ST(void *, (uint8_t *)&t466, (void *)(gm_s03s7smc9pnp4));
                                GM_ST(uintptr_t, (uint8_t *)&t466 + 8, (uintptr_t)(7));
                                gm_l67 = t466;
                            }
                            gm_b16_8 t467 = gm_l67;
                            gm_l39 = t467;
                        }
                        void * t468 = gm_l0;
                        gm_tl874t2atnlh3 t469 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l34) + 4));
                        gm_b16_8 t470 = GM_LD(gm_b16_8, (((uint8_t *)&F.l34) + 16));
                        gm_b16_8 t471 = gm_l39;
                        void * t472 = gm_l0;
                        gm_t88rcucg1b7uk t473 = gm_l35;
                        gm_b16_8 t474 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t472, t473);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tfeab279c16rr t475;
                        GM_ST(gm_b16_8, ((uint8_t *)&t475 + 0), t470);
                        GM_ST(gm_b16_8, ((uint8_t *)&t475 + 16), t471);
                        GM_ST(gm_b16_8, ((uint8_t *)&t475 + 32), t474);
                        gm_b16_8 t476 = gm_f_format_isu6baa_sso7d0d((void *)NULL, cx, NULL, &t475);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t477 = GM_LD(gm_b16_8, ((uint8_t *)&t476));
                        gm_b0_1 t478 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t468, t469, t477);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb37:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 53, 5);
            }
        }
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
inline __attribute__((aligned(4))) uint8_t gm_f_conversion_ok_qftumna(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_conversion_ok_qftumna F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* from */
    gm_t88rcucg1b7uk gm_l2; /* to */
    uint64_t gm_l3; /* module */
    gm_t88rcucg1b7uk gm_l4; /* b */
    gm_t88rcucg1b7uk gm_l5; /* b */
    gm_tep2drsl9408b gm_l6; /* u */
    GM_STACK_CHECK(&F, 284u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    gm_l3 = a3;
    gm_tkn42u7na3t81 gm_l7;
    gm_tkn42u7na3t81 gm_l8;
    gm_tdlpv0q69lov1 gm_l9;
    void * t8 = gm_l0;
    gm_t88rcucg1b7uk t9 = gm_l1;
    gm_t88rcucg1b7uk t10 = gm_l2;
    uint8_t t11 = gm_f_lossless_a54o69s(t8, GM_CONV(gm_csguankko4lmhd, t9), GM_CONV(gm_csguankko4lmhd, t10));
    if (t11) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    {
        {
            void * t12 = gm_l0;
            gm_t88rcucg1b7uk t13 = gm_l1;
            gm_tkn42u7na3t81 t14 = gm_f_bits_struct_ty_l1kjtap(t12, GM_CONV(gm_csguankko4lmhd, t13));
            gm_l7 = t14;
            uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l7))[4] != 0);
            if (!t15) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l7));
            gm_l4 = t16;
            gm_t88rcucg1b7uk t17 = gm_l4;
            gm_t88rcucg1b7uk t18 = gm_l2;
            uint8_t t19 = (gm_eq9m6mvtmgde(((uint8_t *)&t17), ((uint8_t *)&t18)));
            if (!t19) {
                goto gm_lb2;
            }
            void * t20 = gm_l0;
            gm_t88rcucg1b7uk t21 = gm_l1;
            uint64_t t22 = gm_l3;
            uint8_t t23 = gm_f_is_plain_n60iihm(t20, GM_CONV(gm_csguankko4lmhd, t21), t22);
            if (!t23) {
                goto gm_lb2;
            }
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t24 = gm_l0;
            gm_t88rcucg1b7uk t25 = gm_l2;
            gm_tkn42u7na3t81 t26 = gm_f_bits_struct_ty_l1kjtap(t24, GM_CONV(gm_csguankko4lmhd, t25));
            gm_l8 = t26;
            uint8_t t27 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
            if (!t27) {
                goto gm_lb4;
            }
            gm_t88rcucg1b7uk t28 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
            gm_l5 = t28;
            gm_t88rcucg1b7uk t29 = gm_l5;
            gm_t88rcucg1b7uk t30 = gm_l1;
            uint8_t t31 = (gm_eq9m6mvtmgde(((uint8_t *)&t29), ((uint8_t *)&t30)));
            if (!t31) {
                goto gm_lb4;
            }
            void * t32 = gm_l0;
            gm_t88rcucg1b7uk t33 = gm_l2;
            uint64_t t34 = gm_l3;
            uint8_t t35 = gm_f_is_plain_n60iihm(t32, GM_CONV(gm_csguankko4lmhd, t33), t34);
            if (!t35) {
                goto gm_lb4;
            }
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            {
                void * t36 = gm_l0;
                gm_t88rcucg1b7uk t37 = gm_l1;
                gm_f_union_variants_a7khaqp((void *)&gm_l9, t36, GM_CONV(gm_csguankko4lmhd, t37));
            }
            uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l9))[24] != 0);
            if (!t38) {
                goto gm_lb6;
            }
            {
                memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l9), 24);
            }
            void * t39 = gm_l0;
            void * t40 = (void *)(((uint8_t *)t39) + 8);
            gm_t88rcucg1b7uk t41 = gm_l2;
            uint8_t t42 = gm_f_is_integer_8d4f9ek(t40, GM_CONV(gm_csguankko4lmhd, t41));
            if (!t42) {
                goto gm_lb6;
            }
            void * t43 = gm_l0;
            gm_t88rcucg1b7uk t44 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 16));
            gm_t88rcucg1b7uk t45 = gm_l2;
            uint8_t t46 = gm_f_lossless_a54o69s(t43, GM_CONV(gm_csguankko4lmhd, t44), GM_CONV(gm_csguankko4lmhd, t45));
            F.ret = t46;
            goto gm_fret;
        }
gm_lb6:;
    }
gm_lb5:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fin_cond_32pmhkp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_fin_cond_32pmhkp F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* cond */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tlr9dp305htm7 gm_l4; /* c */
    void * gm_l5; /* p */
    GM_STACK_CHECK(&F, 179u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t9 = gm_l1;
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
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t13) + (uintptr_t)t15 * 24), 24);
                        {
                            {
                                uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
                                if (!t17) {
                                    goto gm_lb7;
                                }
                                void * t18 = GM_LD(void *, (((uint8_t *)&gm_l4) + 8));
                                gm_l5 = t18;
                                void * t19 = gm_l0;
                                void * t20 = gm_l5;
                                gm_b0_1 t21 = gm_f_fin_pat_92m9fnd((void *)NULL, cx, NULL, t19, t20);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 207, 5);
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
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fin_cond_32pmhkp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_fin_cond_32pmhkp F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* cond */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tlr9dp305htm7 gm_l4; /* c */
    void * gm_l5; /* p */
    GM_STACK_CHECK(&F, 179u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t9 = gm_l1;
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
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t13) + (uintptr_t)t15 * 24), 24);
                        {
                            {
                                uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
                                if (!t17) {
                                    goto gm_lb7;
                                }
                                void * t18 = GM_LD(void *, (((uint8_t *)&gm_l4) + 8));
                                gm_l5 = t18;
                                void * t19 = gm_l0;
                                void * t20 = gm_l5;
                                gm_b0_1 t21 = gm_f_fin_pat_92m9fnd_sso7d0d((void *)NULL, cx, NULL, t19, t20);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 207, 5);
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
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_fin_expr_rk98p2r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fin_expr_rk98p2r F;
    void * gm_l1; /* e */
    uint64_t gm_l2; /* errors */
    gm_b16_8 gm_l3; /* arms */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_tbbqefuhv2r8h gm_l6; /* a */
    gm_trl2khmuphncd gm_l7; /* x */
    void * gm_l9; /* b */
    void * gm_l10; /* i */
    gm_tao63pk3r18v5 gm_l11; /* sx */
    gm_toceffb697p0u gm_l12; /* fixed_by */
    void * gm_l13; /* tys */
    gm_tl874t2atnlh3 gm_l16; /* span */
    gm_b16_8 gm_l17; /* t */
    void * gm_l18; /* r */
    gm_tmn7n0n9raou5 gm_l19; /* kind */
    void * gm_l20; /* inner */
    gm_t88rcucg1b7uk gm_l21; /* target */
    gm_b16_8 gm_l22; /* steps */
    GM_STACK_CHECK(&F, 2819u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l23;
    uint8_t gm_l24;
    gm_tlehlk3mrhb8h gm_l25;
    uint8_t gm_l26;
    gm_tlehlk3mrhb8h gm_l27;
    gm_tlehlk3mrhb8h gm_l28;
    uint8_t gm_l29;
    gm_tlehlk3mrhb8h gm_l30;
    gm_th2lqbo77pvsc gm_l31;
    {
        void * t41 = F.l0;
        void * t42 = GM_LD(void *, (((uint8_t *)t41) + 384));
        void * t43 = GM_LD(void *, ((uint8_t *)t42));
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 8));
        uint64_t t45 = gm_f_error_count_omtt6qd(t44);
        gm_l2 = t45;
        void * t46 = gm_l1;
        gm_closure t47 = ((gm_closure){(void *)gm_f_fn_l0sp0te, (void *)&F.h, cx});
        gm_f_for_each_child_fm49s73(t46, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t48 = gm_l1;
        {
            {
                uint8_t t49 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                uint8_t t50 = (uint8_t)(t49 == ((uint8_t)45ULL));
                if (!t50) {
                    goto gm_lb2;
                }
                gm_b16_8 t51 = GM_LD(gm_b16_8, (((((uint8_t *)t48) + 8) + 8) + 8));
                gm_l3 = t51;
                gm_b16_8 t52 = gm_l3;
                gm_l4 = t52;
                gm_l5 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t54 = gm_l5;
                        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t56 = (t54 < t55);
                        if (!t56) {
                            goto gm_lb3;
                        }
                        {
                            void * t57 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t59 = gm_l5;
                            {
                                {
                                    memmove(((uint8_t *)&gm_l6), (((uint8_t *)t57) + (uintptr_t)t59 * 24), 24);
                                    void * t60 = F.l0;
                                    void * t61 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                    gm_b0_1 t62 = gm_f_fin_pat_92m9fnd((void *)NULL, cx, NULL, t60, t61);
                                    if (gm_unw.kind) {
                                        goto gm_ll53;
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                                gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 147, 13);
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint64_t t63 = gm_l5;
                        uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                        gm_l5 = t64;
                    }
                }
                goto gm_ls65;
gm_ll53:;
                if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb3; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb5; }
                }
                goto gm_lad;
gm_ls65:;
gm_lb3:;
                {
                    {
                        void * t66 = F.l0;
                        uint64_t t67 = GM_LD(uint64_t, ((((uint8_t *)t66) + 760) + 8));
                        uint8_t t68 = (t67 > ((uint64_t)0ULL));
                        if (!t68) {
                            goto gm_lb9;
                        }
                        void * t69 = F.l0;
                        void * t70 = GM_LD(void *, (((uint8_t *)t69) + 384));
                        void * t71 = GM_LD(void *, ((uint8_t *)t70));
                        void * t72 = GM_LD(void *, (((uint8_t *)t71) + 8));
                        uint64_t t73 = gm_f_error_count_omtt6qd(t72);
                        uint64_t t74 = gm_l2;
                        uint8_t t75 = ((t73 == t74));
                        if (!t75) {
                            goto gm_lb9;
                        }
                        void * t76 = F.l0;
                        void * t77 = gm_l1;
                        gm_b0_1 t78 = gm_f_check_deferred_match_742e2u5((void *)NULL, cx, NULL, t76, t77);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                }
gm_lb8:;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                uint8_t t80 = (uint8_t)(t79 == ((uint8_t)48ULL));
                if (!t80) {
                    goto gm_lb10;
                }
                memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t48) + 8) + 8), 32);
                void * t81 = F.l0;
                gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&t82));
                gm_b0_1 t84 = gm_f_fin_cond_32pmhkp((void *)NULL, cx, NULL, t81, t83);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb1;
            }
gm_lb10:;
            {
                uint8_t t85 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                uint8_t t86 = (uint8_t)(t85 == ((uint8_t)49ULL));
                if (!t86) {
                    goto gm_lb11;
                }
                memmove(((uint8_t *)&F.l8), ((((uint8_t *)t48) + 8) + 8), 40);
                void * t87 = F.l0;
                gm_b16_8 t88 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 8));
                gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                gm_b0_1 t90 = gm_f_fin_cond_32pmhkp((void *)NULL, cx, NULL, t87, t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb1;
            }
gm_lb11:;
            {
                uint8_t t91 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                uint8_t t92 = (uint8_t)(t91 == ((uint8_t)20ULL));
                if (!t92) {
                    goto gm_lb12;
                }
                void * t93 = GM_LD(void *, ((((uint8_t *)t48) + 8) + 8));
                gm_l9 = t93;
                void * t94 = GM_LD(void *, (((((uint8_t *)t48) + 8) + 8) + 8));
                gm_l10 = t94;
                uint8_t t95 = GM_LD(uint8_t, (((((uint8_t *)t48) + 8) + 8) + 16));
                uint8_t t96 = ((t95 == ((uint8_t)1)));
                if (!t96) {
                    goto gm_lb12;
                }
                void * t97 = F.l0;
                void * t98 = GM_LD(void *, (((uint8_t *)t97) + 384));
                void * t99 = GM_LD(void *, ((uint8_t *)t98));
                void * t100 = GM_LD(void *, (((uint8_t *)t99) + 8));
                uint64_t t101 = gm_f_error_count_omtt6qd(t100);
                uint64_t t102 = gm_l2;
                uint8_t t103 = ((t101 == t102));
                if (t103) {
                    void * t104 = F.l0;
                    void * t105 = gm_l9;
                    void * t106 = gm_l10;
                    gm_b0_1 t107 = gm_f_check_const_index_ur2ucl9((void *)NULL, cx, NULL, t104, t105, t106);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb1;
            }
gm_lb12:;
            {
                uint8_t t108 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                uint8_t t109 = (uint8_t)(t108 == ((uint8_t)21ULL));
                if (!t109) {
                    goto gm_lb13;
                }
                memmove(((uint8_t *)&gm_l11), ((((uint8_t *)t48) + 8) + 8), 32);
                void * t110 = F.l0;
                void * t111 = GM_LD(void *, (((uint8_t *)t110) + 384));
                void * t112 = GM_LD(void *, ((uint8_t *)t111));
                void * t113 = GM_LD(void *, (((uint8_t *)t112) + 8));
                uint64_t t114 = gm_f_error_count_omtt6qd(t113);
                uint64_t t115 = gm_l2;
                uint8_t t116 = ((t114 == t115));
                if (t116) {
                    void * t117 = F.l0;
                    void * t118 = (void *)((uint8_t *)&gm_l11);
                    gm_b0_1 t119 = gm_f_check_const_slice_51ra88c((void *)NULL, cx, NULL, t117, t118);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb1;
            }
gm_lb13:;
            {
                goto gm_lb1;
            }
gm_lb14:;
            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 145, 5);
        }
gm_lb1:;
    }
    {
        void * t120 = gm_l1;
        {
            {
                uint8_t t121 = GM_LD(uint8_t, ((((uint8_t *)t120) + 8) + 0));
                uint8_t t122 = (uint8_t)(t121 == ((uint8_t)0ULL));
                if (!t122) {
                    goto gm_lb16;
                }
                gm_l23 = ((uint8_t)1);
                goto gm_lb15;
            }
gm_lb16:;
            {
                gm_l23 = ((uint8_t)0);
                goto gm_lb15;
            }
gm_lb17:;
            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 157, 33);
        }
gm_lb15:;
        uint8_t t123 = gm_l23;
        if (t123) {
            void * t124 = F.l0;
            void * t125 = (void *)(((uint8_t *)t124) + 440);
            void * t126 = F.l0;
            void * t127 = GM_LD(void *, (((uint8_t *)t126) + 384));
            void * t128 = (void *)(((uint8_t *)t127) + 8);
            void * t129 = gm_l1;
            gm_t88rcucg1b7uk t130 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t129));
            gm_toceffb697p0u t131 = gm_f_fixed_by_afiovc1(t125, t128, GM_CONV(gm_csguankko4lmhd, t130));
            gm_l12 = t131;
        } else {
            gm_toceffb697p0u t132;
            memset(&t132, 0, sizeof t132);
            gm_l12 = t132;
        }
        void * t133 = gm_l1;
        void * t134 = F.l0;
        void * t135 = (void *)(((uint8_t *)t134) + 440);
        void * t136 = F.l0;
        void * t137 = GM_LD(void *, (((uint8_t *)t136) + 384));
        void * t138 = gm_l1;
        gm_t88rcucg1b7uk t139 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t138));
        gm_t88rcucg1b7uk t140 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t135, t137, t139);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)t133), t140);
        void * t141 = F.l0;
        void * t142 = GM_LD(void *, (((uint8_t *)t141) + 384));
        void * t143 = (void *)(((uint8_t *)t142) + 8);
        gm_l13 = t143;
        void * t144 = gm_l1;
        {
            {
                {
                    uint8_t t145 = GM_LD(uint8_t, ((((uint8_t *)t144) + 8) + 0));
                    uint8_t t146 = (uint8_t)(t145 == ((uint8_t)0ULL));
                    if (!t146) {
                        goto gm_lb19;
                    }
                    {
                        memmove(((uint8_t *)&F.l14), ((((uint8_t *)t144) + 8) + 8), 48);
                    }
                    {
                        void * t147 = gm_l13;
                        void * t148 = gm_l1;
                        gm_t88rcucg1b7uk t149 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t148));
                        gm_f_kind_jcnt4hm((void *)&gm_l25, t147, GM_CONV(gm_csguankko4lmhd, t149));
                    }
                    {
                        {
                            uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                            uint8_t t151 = (uint8_t)(t150 == ((uint8_t)19ULL));
                            if (!t151) {
                                goto gm_lb21;
                            }
                            gm_l24 = ((uint8_t)1);
                            goto gm_lb20;
                        }
gm_lb21:;
                        {
                            gm_l24 = ((uint8_t)0);
                            goto gm_lb20;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 162, 16);
                    }
gm_lb20:;
                    uint8_t t152 = gm_l24;
                    if (t152) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t153 = gm_l13;
                        void * t154 = gm_l1;
                        gm_t88rcucg1b7uk t155 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t154));
                        gm_f_kind_jcnt4hm((void *)&gm_l27, t153, GM_CONV(gm_csguankko4lmhd, t155));
                    }
                    {
                        {
                            uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                            uint8_t t157 = (uint8_t)(t156 == ((uint8_t)3ULL));
                            if (!t157) {
                                goto gm_lb24;
                            }
                            gm_l26 = ((uint8_t)1);
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            gm_l26 = ((uint8_t)0);
                            goto gm_lb23;
                        }
gm_lb25:;
                        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 163, 16);
                    }
gm_lb23:;
                    uint8_t t158 = gm_l26;
                    if (t158) {
                        void * t159 = F.l0;
                        void * t160 = gm_l1;
                        gm_t5sshbe29di0m t161;
                        gm_f_from_int_ofjuoqh((void *)&t161, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l14)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t162 = gm_f_fin_float_9k2be5v((void *)NULL, cx, NULL, t159, t160, &t161, ((uint8_t)1));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        {
                            {
                                void * t163 = gm_l13;
                                void * t164 = gm_l1;
                                gm_t88rcucg1b7uk t165 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t164));
                                uint8_t t166 = gm_f_is_error_8k27gd1(t163, GM_CONV(gm_csguankko4lmhd, t165));
                                uint8_t t167 = (uint8_t)!t166;
                                if (!t167) {
                                    goto gm_lb27;
                                }
                                {
                                    void * t168 = F.l0;
                                    void * t169 = GM_LD(void *, (((uint8_t *)t168) + 384));
                                    void * t170 = gm_l1;
                                    gm_t88rcucg1b7uk t171 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t170));
                                    uint8_t t172 = gm_f_int_fits_imbqv0c((void *)NULL, cx, NULL, t169, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l14)), t171);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t173 = (uint8_t)!t172;
                                    if (!t173) {
                                        goto gm_lb27;
                                    }
                                }
                                {
                                    void * t174 = gm_l1;
                                    gm_tl874t2atnlh3 t175 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t174) + 72));
                                    gm_b16_8 t176 = gm_f_show_int_ub6npub((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l14)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t177 = F.l0;
                                    void * t178 = gm_l1;
                                    gm_t88rcucg1b7uk t179 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t178));
                                    gm_b16_8 t180 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t177, t179);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6j6smj7qoctu t181;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t181 + 0), t176);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t181 + 16), t180);
                                    gm_b16_8 t182 = gm_f_format_lhid49k((void *)NULL, cx, NULL, &t181);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&t182));
                                    gm_t4gut2c9fj1kt t184;
                                    gm_f_error_s6hn871((void *)&t184, (void *)NULL, cx, NULL, t175, t183);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l15 = t184;
                                }
                                {
                                    {
                                        uint8_t t185 = (uint8_t)((((uint8_t *)&gm_l12))[12] != 0);
                                        if (!t185) {
                                            goto gm_lb29;
                                        }
                                        gm_tl874t2atnlh3 t186 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l12));
                                        gm_l16 = t186;
                                        void * t187 = F.l0;
                                        void * t188 = gm_l1;
                                        gm_t88rcucg1b7uk t189 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t188));
                                        gm_b16_8 t190 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t187, t189);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l17 = t190;
                                        void * t191 = (void *)((uint8_t *)&F.l15);
                                        gm_tl874t2atnlh3 t192 = gm_l16;
                                        gm_b16_8 t193 = gm_l17;
                                        gm_b16_8 t194 = gm_l17;
                                        gm_b16_8 t195 = gm_l17;
                                        gm_tfeab279c16rr t196;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t196 + 0), t193);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t196 + 16), t194);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t196 + 32), t195);
                                        gm_b16_8 t197 = gm_f_format_i8teo07((void *)NULL, cx, NULL, &t196);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t198 = GM_LD(gm_b16_8, ((uint8_t *)&t197));
                                        gm_b0_1 t199 = gm_f_add_label_50fj7vv((void *)NULL, cx, NULL, t191, t192, t198);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb28;
                                    }
gm_lb29:;
                                }
gm_lb28:;
                                {
                                    void * t200 = F.l0;
                                    void * t201 = GM_LD(void *, (((uint8_t *)t200) + 384));
                                    gm_b0_1 t202 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t201, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l15)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb26;
                            }
gm_lb27:;
                            {
                                {
                                    void * t203 = F.l0;
                                    uint64_t t204 = GM_LD(uint64_t, ((((uint8_t *)t203) + 616) + 8));
                                    uint8_t t205 = (t204 > ((uint64_t)0ULL));
                                    if (!t205) {
                                        goto gm_lb31;
                                    }
                                    {
                                        void * t206 = gm_l13;
                                        void * t207 = gm_l1;
                                        gm_t88rcucg1b7uk t208 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t207));
                                        gm_f_kind_jcnt4hm((void *)&gm_l28, t206, GM_CONV(gm_csguankko4lmhd, t208));
                                    }
                                    uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                                    uint8_t t210 = (uint8_t)(t209 == ((uint8_t)0ULL));
                                    if (!t210) {
                                        goto gm_lb31;
                                    }
                                    uint16_t t211 = GM_LD(uint16_t, ((((uint8_t *)&gm_l28) + 8) + 2));
                                    uint8_t t212 = ((t211 == ((uint16_t)8ULL)));
                                    if (!t212) {
                                        goto gm_lb31;
                                    }
                                    void * t213 = gm_l1;
                                    gm_tl874t2atnlh3 t214 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t213) + 72));
                                    void * t215 = F.l0;
                                    gm_b16_8 t216 = GM_LD(gm_b16_8, (((uint8_t *)t215) + 616));
                                    uint8_t t217 = 0;
                                    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t216) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t216))) + i * 12, ((uint8_t *)&t214))) { t217 = 1; break; }
                                    uint8_t t218 = (uint8_t)(t217);
                                    if (!t218) {
                                        goto gm_lb31;
                                    }
                                    {
                                        void * t219 = F.l0;
                                        void * t220 = gm_l1;
                                        gm_tl874t2atnlh3 t221 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t220) + 72));
                                        void * t222 = gm_l1;
                                        gm_t88rcucg1b7uk t223 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t222));
                                        gm_b0_1 t224 = gm_f_byte_char_error_35ma0p6((void *)NULL, cx, NULL, t219, t221, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l14)), t223);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb30;
                                }
gm_lb31:;
                            }
gm_lb30:;
                        }
gm_lb26:;
                    }
                    goto gm_lb18;
                }
gm_lb19:;
            }
            {
                {
                    uint8_t t225 = GM_LD(uint8_t, ((((uint8_t *)t144) + 8) + 0));
                    uint8_t t226 = (uint8_t)(t225 == ((uint8_t)2ULL));
                    if (!t226) {
                        goto gm_lb32;
                    }
                    void * t227 = GM_LD(void *, ((((uint8_t *)t144) + 8) + 8));
                    gm_l18 = t227;
                    void * t228 = gm_l13;
                    void * t229 = gm_l1;
                    gm_t88rcucg1b7uk t230 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t229));
                    gm_f_kind_jcnt4hm((void *)&gm_l30, t228, GM_CONV(gm_csguankko4lmhd, t230));
                    {
                        {
                            uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                            uint8_t t232 = (uint8_t)(t231 == ((uint8_t)19ULL));
                            if (!t232) {
                                goto gm_lb34;
                            }
                            gm_l29 = ((uint8_t)1);
                            goto gm_lb33;
                        }
gm_lb34:;
                        {
                            gm_l29 = ((uint8_t)0);
                            goto gm_lb33;
                        }
gm_lb35:;
                        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 178, 16);
                    }
gm_lb33:;
                    uint8_t t233 = gm_l29;
                    if (t233) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    void * t234 = gm_l13;
                    void * t235 = gm_l1;
                    gm_t88rcucg1b7uk t236 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t235));
                    uint8_t t237 = gm_f_is_integer_8d4f9ek(t234, GM_CONV(gm_csguankko4lmhd, t236));
                    if (t237) {
                        void * t238 = F.l0;
                        void * t239 = gm_l1;
                        gm_tl874t2atnlh3 t240 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t239) + 72));
                        void * t241 = F.l0;
                        void * t242 = gm_l1;
                        gm_t88rcucg1b7uk t243 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t242));
                        gm_b16_8 t244 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t241, t243);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t245;
                        GM_ST(gm_b16_8, ((uint8_t *)&t245 + 0), t244);
                        gm_b16_8 t246 = gm_f_format_i1v5tqv((void *)NULL, cx, NULL, t245);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t247 = GM_LD(gm_b16_8, ((uint8_t *)&t246));
                        gm_b0_1 t248 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t238, t240, t247);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            void * t249 = gm_l1;
                            gm_tbil905j7kv47 t250;
                            gm_f_zero_s25l990((void *)&t250, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t2utdmquh0c0o t251;
                            GM_ST(uint8_t, (uint8_t *)&t251 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t251 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t251 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t251 + 56, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t251 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t251 + 8), t250);
                            GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t249) + 8), t251);
                        }
                    } else {
                        void * t252 = F.l0;
                        void * t253 = gm_l1;
                        void * t254 = gm_l18;
                        gm_b0_1 t255 = gm_f_fin_float_9k2be5v((void *)NULL, cx, NULL, t252, t253, &(*(gm_t5sshbe29di0m *)((uint8_t *)t254)), ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb18;
                }
gm_lb32:;
                {
                    uint8_t t256 = GM_LD(uint8_t, ((((uint8_t *)t144) + 8) + 0));
                    uint8_t t257 = (uint8_t)(t256 == ((uint8_t)33ULL));
                    if (!t257) {
                        goto gm_lb36;
                    }
                    gm_tmn7n0n9raou5 t258 = GM_LD(gm_tmn7n0n9raou5, ((((uint8_t *)t144) + 8) + 8));
                    gm_l19 = t258;
                    void * t259 = GM_LD(void *, (((((uint8_t *)t144) + 8) + 8) + 8));
                    gm_l20 = t259;
                    gm_tmn7n0n9raou5 t260 = gm_l19;
                    uint8_t t261 = GM_LD(uint8_t, (((uint8_t *)&t260) + 0));
                    uint8_t t262 = (uint8_t)((t261 == ((uint8_t)15ULL)));
                    gm_tmn7n0n9raou5 t263;
                    GM_ST(uint8_t, (uint8_t *)&t263 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t263 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t263 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t263 + 0), ((uint8_t)15ULL));
                    if (t262) {
                        void * t264 = gm_l1;
                        gm_t88rcucg1b7uk t265 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t264));
                        gm_l21 = t265;
                        void * t266 = gm_l20;
                        gm_t88rcucg1b7uk t267 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t266));
                        gm_t88rcucg1b7uk t268 = gm_l21;
                        uint8_t t269 = (gm_eq9m6mvtmgde(((uint8_t *)&t267), ((uint8_t *)&t268)));
                        if (t269) {
                            void * t270 = gm_l1;
                            void * t271 = gm_l20;
                            memmove(((uint8_t *)t270), ((uint8_t *)t271), 88);
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
                        {
                            {
                                {
                                    void * t272 = F.l0;
                                    void * t273 = gm_l20;
                                    gm_t88rcucg1b7uk t274 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t273));
                                    gm_t88rcucg1b7uk t275 = gm_l21;
                                    gm_f_steps_for_768gb3b((void *)&gm_l31, (void *)NULL, cx, NULL, t272, t274, t275, ((uint8_t)0));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t276 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
                                if (!t276) {
                                    goto gm_lb38;
                                }
                                gm_b16_8 t277 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                gm_l22 = t277;
                                {
                                    void * t278 = gm_l1;
                                    void * t279 = gm_l20;
                                    gm_b16_8 t280 = gm_l22;
                                    gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&t280));
                                    void * t282 = gm_f_apply_steps_fd8cr97((void *)NULL, cx, NULL, t279, t281);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    memmove(((uint8_t *)t278), ((uint8_t *)t282), 88);
                                }
                                F.ret = GM_ZERO(gm_b0_1);
                                goto gm_fret;
                            }
gm_lb38:;
                        }
gm_lb37:;
                        void * t283 = gm_l20;
                        gm_tl874t2atnlh3 t284 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t283) + 72));
                        void * t285 = F.l0;
                        gm_b16_8 t286 = GM_LD(gm_b16_8, (((uint8_t *)t285) + 576));
                        uint8_t t287 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t286) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t286))) + i * 12, ((uint8_t *)&t284))) { t287 = 1; break; }
                        uint8_t t288 = (uint8_t)(!t287);
                        if (t288) {
                            void * t289 = F.l0;
                            void * t290 = gm_l20;
                            gm_tl874t2atnlh3 t291 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t290) + 72));
                            void * t292 = F.l0;
                            gm_t88rcucg1b7uk t293 = gm_l21;
                            gm_b16_8 t294 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t292, t293);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t295 = F.l0;
                            void * t296 = gm_l20;
                            gm_t88rcucg1b7uk t297 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t296));
                            gm_b16_8 t298 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t295, t297);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6j6smj7qoctu t299;
                            GM_ST(gm_b16_8, ((uint8_t *)&t299 + 0), t294);
                            GM_ST(gm_b16_8, ((uint8_t *)&t299 + 16), t298);
                            gm_b16_8 t300 = gm_f_format_ns6dben((void *)NULL, cx, NULL, &t299);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t301 = GM_LD(gm_b16_8, ((uint8_t *)&t300));
                            gm_b0_1 t302 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t289, t291, t301);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t303 = gm_l1;
                        void * t304 = F.l0;
                        void * t305 = GM_LD(void *, (((uint8_t *)t304) + 384));
                        void * t306 = gm_l20;
                        gm_tl874t2atnlh3 t307 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t306) + 72));
                        void * t308 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t305, t307);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memmove(((uint8_t *)t303), ((uint8_t *)t308), 88);
                    }
                    goto gm_lb18;
                }
gm_lb36:;
            }
            {
                {
                    goto gm_lb18;
                }
gm_lb39:;
                gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 160, 5);
            }
        }
gm_lb18:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_fin_expr_rk98p2r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fin_expr_rk98p2r F;
    void * gm_l1; /* e */
    uint64_t gm_l2; /* errors */
    gm_b16_8 gm_l3; /* arms */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_tbbqefuhv2r8h gm_l6; /* a */
    gm_trl2khmuphncd gm_l7; /* x */
    void * gm_l9; /* b */
    void * gm_l10; /* i */
    gm_tao63pk3r18v5 gm_l11; /* sx */
    gm_toceffb697p0u gm_l12; /* fixed_by */
    void * gm_l13; /* tys */
    gm_tl874t2atnlh3 gm_l16; /* span */
    gm_b16_8 gm_l17; /* t */
    void * gm_l18; /* r */
    gm_tmn7n0n9raou5 gm_l19; /* kind */
    void * gm_l20; /* inner */
    gm_t88rcucg1b7uk gm_l21; /* target */
    gm_b16_8 gm_l22; /* steps */
    GM_STACK_CHECK(&F, 2819u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l23;
    uint8_t gm_l24;
    gm_tlehlk3mrhb8h gm_l25;
    uint8_t gm_l26;
    gm_tlehlk3mrhb8h gm_l27;
    gm_tlehlk3mrhb8h gm_l28;
    uint8_t gm_l29;
    gm_tlehlk3mrhb8h gm_l30;
    gm_th2lqbo77pvsc gm_l31;
    {
        void * t41 = F.l0;
        void * t42 = GM_LD(void *, (((uint8_t *)t41) + 384));
        void * t43 = GM_LD(void *, ((uint8_t *)t42));
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 8));
        uint64_t t45 = gm_f_error_count_omtt6qd(t44);
        gm_l2 = t45;
        void * t46 = gm_l1;
        gm_closure t47 = ((gm_closure){(void *)gm_f_fn_l0sp0te, (void *)&F.h, cx});
        gm_f_for_each_child_fm49s73(t46, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t48 = gm_l1;
        {
            {
                uint8_t t49 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                uint8_t t50 = (uint8_t)(t49 == ((uint8_t)45ULL));
                if (!t50) {
                    goto gm_lb2;
                }
                gm_b16_8 t51 = GM_LD(gm_b16_8, (((((uint8_t *)t48) + 8) + 8) + 8));
                gm_l3 = t51;
                gm_b16_8 t52 = gm_l3;
                gm_l4 = t52;
                gm_l5 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t54 = gm_l5;
                        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t56 = (t54 < t55);
                        if (!t56) {
                            goto gm_lb3;
                        }
                        {
                            void * t57 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t59 = gm_l5;
                            {
                                {
                                    memmove(((uint8_t *)&gm_l6), (((uint8_t *)t57) + (uintptr_t)t59 * 24), 24);
                                    void * t60 = F.l0;
                                    void * t61 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                    gm_b0_1 t62 = gm_f_fin_pat_92m9fnd_sso7d0d((void *)NULL, cx, NULL, t60, t61);
                                    if (gm_unw.kind) {
                                        goto gm_ll53;
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                                gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 147, 13);
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint64_t t63 = gm_l5;
                        uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                        gm_l5 = t64;
                    }
                }
                goto gm_ls65;
gm_ll53:;
                if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb3; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb5; }
                }
                goto gm_lad;
gm_ls65:;
gm_lb3:;
                {
                    {
                        void * t66 = F.l0;
                        uint64_t t67 = GM_LD(uint64_t, ((((uint8_t *)t66) + 760) + 8));
                        uint8_t t68 = (t67 > ((uint64_t)0ULL));
                        if (!t68) {
                            goto gm_lb9;
                        }
                        void * t69 = F.l0;
                        void * t70 = GM_LD(void *, (((uint8_t *)t69) + 384));
                        void * t71 = GM_LD(void *, ((uint8_t *)t70));
                        void * t72 = GM_LD(void *, (((uint8_t *)t71) + 8));
                        uint64_t t73 = gm_f_error_count_omtt6qd(t72);
                        uint64_t t74 = gm_l2;
                        uint8_t t75 = ((t73 == t74));
                        if (!t75) {
                            goto gm_lb9;
                        }
                        void * t76 = F.l0;
                        void * t77 = gm_l1;
                        gm_b0_1 t78 = gm_f_check_deferred_match_742e2u5_sso7d0d((void *)NULL, cx, NULL, t76, t77);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                }
gm_lb8:;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                uint8_t t80 = (uint8_t)(t79 == ((uint8_t)48ULL));
                if (!t80) {
                    goto gm_lb10;
                }
                memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t48) + 8) + 8), 32);
                void * t81 = F.l0;
                gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&t82));
                gm_b0_1 t84 = gm_f_fin_cond_32pmhkp_sso7d0d((void *)NULL, cx, NULL, t81, t83);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb1;
            }
gm_lb10:;
            {
                uint8_t t85 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                uint8_t t86 = (uint8_t)(t85 == ((uint8_t)49ULL));
                if (!t86) {
                    goto gm_lb11;
                }
                memmove(((uint8_t *)&F.l8), ((((uint8_t *)t48) + 8) + 8), 40);
                void * t87 = F.l0;
                gm_b16_8 t88 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 8));
                gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                gm_b0_1 t90 = gm_f_fin_cond_32pmhkp_sso7d0d((void *)NULL, cx, NULL, t87, t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb1;
            }
gm_lb11:;
            {
                uint8_t t91 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                uint8_t t92 = (uint8_t)(t91 == ((uint8_t)20ULL));
                if (!t92) {
                    goto gm_lb12;
                }
                void * t93 = GM_LD(void *, ((((uint8_t *)t48) + 8) + 8));
                gm_l9 = t93;
                void * t94 = GM_LD(void *, (((((uint8_t *)t48) + 8) + 8) + 8));
                gm_l10 = t94;
                uint8_t t95 = GM_LD(uint8_t, (((((uint8_t *)t48) + 8) + 8) + 16));
                uint8_t t96 = ((t95 == ((uint8_t)1)));
                if (!t96) {
                    goto gm_lb12;
                }
                void * t97 = F.l0;
                void * t98 = GM_LD(void *, (((uint8_t *)t97) + 384));
                void * t99 = GM_LD(void *, ((uint8_t *)t98));
                void * t100 = GM_LD(void *, (((uint8_t *)t99) + 8));
                uint64_t t101 = gm_f_error_count_omtt6qd(t100);
                uint64_t t102 = gm_l2;
                uint8_t t103 = ((t101 == t102));
                if (t103) {
                    void * t104 = F.l0;
                    void * t105 = gm_l9;
                    void * t106 = gm_l10;
                    gm_b0_1 t107 = gm_f_check_const_index_ur2ucl9_sso7d0d((void *)NULL, cx, NULL, t104, t105, t106);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb1;
            }
gm_lb12:;
            {
                uint8_t t108 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                uint8_t t109 = (uint8_t)(t108 == ((uint8_t)21ULL));
                if (!t109) {
                    goto gm_lb13;
                }
                memmove(((uint8_t *)&gm_l11), ((((uint8_t *)t48) + 8) + 8), 32);
                void * t110 = F.l0;
                void * t111 = GM_LD(void *, (((uint8_t *)t110) + 384));
                void * t112 = GM_LD(void *, ((uint8_t *)t111));
                void * t113 = GM_LD(void *, (((uint8_t *)t112) + 8));
                uint64_t t114 = gm_f_error_count_omtt6qd(t113);
                uint64_t t115 = gm_l2;
                uint8_t t116 = ((t114 == t115));
                if (t116) {
                    void * t117 = F.l0;
                    void * t118 = (void *)((uint8_t *)&gm_l11);
                    gm_b0_1 t119 = gm_f_check_const_slice_51ra88c_sso7d0d((void *)NULL, cx, NULL, t117, t118);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb1;
            }
gm_lb13:;
            {
                goto gm_lb1;
            }
gm_lb14:;
            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 145, 5);
        }
gm_lb1:;
    }
    {
        void * t120 = gm_l1;
        {
            {
                uint8_t t121 = GM_LD(uint8_t, ((((uint8_t *)t120) + 8) + 0));
                uint8_t t122 = (uint8_t)(t121 == ((uint8_t)0ULL));
                if (!t122) {
                    goto gm_lb16;
                }
                gm_l23 = ((uint8_t)1);
                goto gm_lb15;
            }
gm_lb16:;
            {
                gm_l23 = ((uint8_t)0);
                goto gm_lb15;
            }
gm_lb17:;
            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 157, 33);
        }
gm_lb15:;
        uint8_t t123 = gm_l23;
        if (t123) {
            void * t124 = F.l0;
            void * t125 = (void *)(((uint8_t *)t124) + 440);
            void * t126 = F.l0;
            void * t127 = GM_LD(void *, (((uint8_t *)t126) + 384));
            void * t128 = (void *)(((uint8_t *)t127) + 8);
            void * t129 = gm_l1;
            gm_t88rcucg1b7uk t130 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t129));
            gm_toceffb697p0u t131 = gm_f_fixed_by_afiovc1(t125, t128, GM_CONV(gm_csguankko4lmhd, t130));
            gm_l12 = t131;
        } else {
            gm_toceffb697p0u t132;
            memset(&t132, 0, sizeof t132);
            gm_l12 = t132;
        }
        void * t133 = gm_l1;
        void * t134 = F.l0;
        void * t135 = (void *)(((uint8_t *)t134) + 440);
        void * t136 = F.l0;
        void * t137 = GM_LD(void *, (((uint8_t *)t136) + 384));
        void * t138 = gm_l1;
        gm_t88rcucg1b7uk t139 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t138));
        gm_t88rcucg1b7uk t140 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t135, t137, t139);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)t133), t140);
        void * t141 = F.l0;
        void * t142 = GM_LD(void *, (((uint8_t *)t141) + 384));
        void * t143 = (void *)(((uint8_t *)t142) + 8);
        gm_l13 = t143;
        void * t144 = gm_l1;
        {
            {
                {
                    uint8_t t145 = GM_LD(uint8_t, ((((uint8_t *)t144) + 8) + 0));
                    uint8_t t146 = (uint8_t)(t145 == ((uint8_t)0ULL));
                    if (!t146) {
                        goto gm_lb19;
                    }
                    {
                        memmove(((uint8_t *)&F.l14), ((((uint8_t *)t144) + 8) + 8), 48);
                    }
                    {
                        void * t147 = gm_l13;
                        void * t148 = gm_l1;
                        gm_t88rcucg1b7uk t149 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t148));
                        gm_f_kind_jcnt4hm((void *)&gm_l25, t147, GM_CONV(gm_csguankko4lmhd, t149));
                    }
                    {
                        {
                            uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                            uint8_t t151 = (uint8_t)(t150 == ((uint8_t)19ULL));
                            if (!t151) {
                                goto gm_lb21;
                            }
                            gm_l24 = ((uint8_t)1);
                            goto gm_lb20;
                        }
gm_lb21:;
                        {
                            gm_l24 = ((uint8_t)0);
                            goto gm_lb20;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 162, 16);
                    }
gm_lb20:;
                    uint8_t t152 = gm_l24;
                    if (t152) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t153 = gm_l13;
                        void * t154 = gm_l1;
                        gm_t88rcucg1b7uk t155 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t154));
                        gm_f_kind_jcnt4hm((void *)&gm_l27, t153, GM_CONV(gm_csguankko4lmhd, t155));
                    }
                    {
                        {
                            uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                            uint8_t t157 = (uint8_t)(t156 == ((uint8_t)3ULL));
                            if (!t157) {
                                goto gm_lb24;
                            }
                            gm_l26 = ((uint8_t)1);
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            gm_l26 = ((uint8_t)0);
                            goto gm_lb23;
                        }
gm_lb25:;
                        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 163, 16);
                    }
gm_lb23:;
                    uint8_t t158 = gm_l26;
                    if (t158) {
                        void * t159 = F.l0;
                        void * t160 = gm_l1;
                        gm_t5sshbe29di0m t161;
                        gm_f_from_int_ofjuoqh_sso7d0d((void *)&t161, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l14)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t162 = gm_f_fin_float_9k2be5v_sso7d0d((void *)NULL, cx, NULL, t159, t160, &t161, ((uint8_t)1));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        {
                            {
                                void * t163 = gm_l13;
                                void * t164 = gm_l1;
                                gm_t88rcucg1b7uk t165 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t164));
                                uint8_t t166 = gm_f_is_error_8k27gd1(t163, GM_CONV(gm_csguankko4lmhd, t165));
                                uint8_t t167 = (uint8_t)!t166;
                                if (!t167) {
                                    goto gm_lb27;
                                }
                                {
                                    void * t168 = F.l0;
                                    void * t169 = GM_LD(void *, (((uint8_t *)t168) + 384));
                                    void * t170 = gm_l1;
                                    gm_t88rcucg1b7uk t171 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t170));
                                    uint8_t t172 = gm_f_int_fits_imbqv0c_sso7d0d((void *)NULL, cx, NULL, t169, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l14)), t171);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t173 = (uint8_t)!t172;
                                    if (!t173) {
                                        goto gm_lb27;
                                    }
                                }
                                {
                                    void * t174 = gm_l1;
                                    gm_tl874t2atnlh3 t175 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t174) + 72));
                                    gm_b16_8 t176 = gm_f_show_int_ub6npub_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l14)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t177 = F.l0;
                                    void * t178 = gm_l1;
                                    gm_t88rcucg1b7uk t179 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t178));
                                    gm_b16_8 t180 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t177, t179);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6j6smj7qoctu t181;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t181 + 0), t176);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t181 + 16), t180);
                                    gm_b16_8 t182 = gm_f_format_lhid49k_sso7d0d((void *)NULL, cx, NULL, &t181);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&t182));
                                    gm_t4gut2c9fj1kt t184;
                                    gm_f_error_s6hn871_sso7d0d((void *)&t184, (void *)NULL, cx, NULL, t175, t183);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l15 = t184;
                                }
                                {
                                    {
                                        uint8_t t185 = (uint8_t)((((uint8_t *)&gm_l12))[12] != 0);
                                        if (!t185) {
                                            goto gm_lb29;
                                        }
                                        gm_tl874t2atnlh3 t186 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l12));
                                        gm_l16 = t186;
                                        void * t187 = F.l0;
                                        void * t188 = gm_l1;
                                        gm_t88rcucg1b7uk t189 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t188));
                                        gm_b16_8 t190 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t187, t189);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l17 = t190;
                                        void * t191 = (void *)((uint8_t *)&F.l15);
                                        gm_tl874t2atnlh3 t192 = gm_l16;
                                        gm_b16_8 t193 = gm_l17;
                                        gm_b16_8 t194 = gm_l17;
                                        gm_b16_8 t195 = gm_l17;
                                        gm_tfeab279c16rr t196;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t196 + 0), t193);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t196 + 16), t194);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t196 + 32), t195);
                                        gm_b16_8 t197 = gm_f_format_i8teo07_sso7d0d((void *)NULL, cx, NULL, &t196);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t198 = GM_LD(gm_b16_8, ((uint8_t *)&t197));
                                        gm_b0_1 t199 = gm_f_add_label_50fj7vv_sso7d0d((void *)NULL, cx, NULL, t191, t192, t198);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb28;
                                    }
gm_lb29:;
                                }
gm_lb28:;
                                {
                                    void * t200 = F.l0;
                                    void * t201 = GM_LD(void *, (((uint8_t *)t200) + 384));
                                    gm_b0_1 t202 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t201, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l15)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb26;
                            }
gm_lb27:;
                            {
                                {
                                    void * t203 = F.l0;
                                    uint64_t t204 = GM_LD(uint64_t, ((((uint8_t *)t203) + 616) + 8));
                                    uint8_t t205 = (t204 > ((uint64_t)0ULL));
                                    if (!t205) {
                                        goto gm_lb31;
                                    }
                                    {
                                        void * t206 = gm_l13;
                                        void * t207 = gm_l1;
                                        gm_t88rcucg1b7uk t208 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t207));
                                        gm_f_kind_jcnt4hm((void *)&gm_l28, t206, GM_CONV(gm_csguankko4lmhd, t208));
                                    }
                                    uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                                    uint8_t t210 = (uint8_t)(t209 == ((uint8_t)0ULL));
                                    if (!t210) {
                                        goto gm_lb31;
                                    }
                                    uint16_t t211 = GM_LD(uint16_t, ((((uint8_t *)&gm_l28) + 8) + 2));
                                    uint8_t t212 = ((t211 == ((uint16_t)8ULL)));
                                    if (!t212) {
                                        goto gm_lb31;
                                    }
                                    void * t213 = gm_l1;
                                    gm_tl874t2atnlh3 t214 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t213) + 72));
                                    void * t215 = F.l0;
                                    gm_b16_8 t216 = GM_LD(gm_b16_8, (((uint8_t *)t215) + 616));
                                    uint8_t t217 = 0;
                                    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t216) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t216))) + i * 12, ((uint8_t *)&t214))) { t217 = 1; break; }
                                    uint8_t t218 = (uint8_t)(t217);
                                    if (!t218) {
                                        goto gm_lb31;
                                    }
                                    {
                                        void * t219 = F.l0;
                                        void * t220 = gm_l1;
                                        gm_tl874t2atnlh3 t221 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t220) + 72));
                                        void * t222 = gm_l1;
                                        gm_t88rcucg1b7uk t223 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t222));
                                        gm_b0_1 t224 = gm_f_byte_char_error_35ma0p6_sso7d0d((void *)NULL, cx, NULL, t219, t221, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l14)), t223);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb30;
                                }
gm_lb31:;
                            }
gm_lb30:;
                        }
gm_lb26:;
                    }
                    goto gm_lb18;
                }
gm_lb19:;
            }
            {
                {
                    uint8_t t225 = GM_LD(uint8_t, ((((uint8_t *)t144) + 8) + 0));
                    uint8_t t226 = (uint8_t)(t225 == ((uint8_t)2ULL));
                    if (!t226) {
                        goto gm_lb32;
                    }
                    void * t227 = GM_LD(void *, ((((uint8_t *)t144) + 8) + 8));
                    gm_l18 = t227;
                    void * t228 = gm_l13;
                    void * t229 = gm_l1;
                    gm_t88rcucg1b7uk t230 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t229));
                    gm_f_kind_jcnt4hm((void *)&gm_l30, t228, GM_CONV(gm_csguankko4lmhd, t230));
                    {
                        {
                            uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                            uint8_t t232 = (uint8_t)(t231 == ((uint8_t)19ULL));
                            if (!t232) {
                                goto gm_lb34;
                            }
                            gm_l29 = ((uint8_t)1);
                            goto gm_lb33;
                        }
gm_lb34:;
                        {
                            gm_l29 = ((uint8_t)0);
                            goto gm_lb33;
                        }
gm_lb35:;
                        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 178, 16);
                    }
gm_lb33:;
                    uint8_t t233 = gm_l29;
                    if (t233) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    void * t234 = gm_l13;
                    void * t235 = gm_l1;
                    gm_t88rcucg1b7uk t236 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t235));
                    uint8_t t237 = gm_f_is_integer_8d4f9ek(t234, GM_CONV(gm_csguankko4lmhd, t236));
                    if (t237) {
                        void * t238 = F.l0;
                        void * t239 = gm_l1;
                        gm_tl874t2atnlh3 t240 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t239) + 72));
                        void * t241 = F.l0;
                        void * t242 = gm_l1;
                        gm_t88rcucg1b7uk t243 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t242));
                        gm_b16_8 t244 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t241, t243);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t245;
                        GM_ST(gm_b16_8, ((uint8_t *)&t245 + 0), t244);
                        gm_b16_8 t246 = gm_f_format_i1v5tqv_sso7d0d((void *)NULL, cx, NULL, t245);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t247 = GM_LD(gm_b16_8, ((uint8_t *)&t246));
                        gm_b0_1 t248 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t238, t240, t247);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            void * t249 = gm_l1;
                            gm_tbil905j7kv47 t250;
                            gm_f_zero_s25l990_sso7d0d((void *)&t250, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t2utdmquh0c0o t251;
                            GM_ST(uint8_t, (uint8_t *)&t251 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t251 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t251 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t251 + 56, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t251 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t251 + 8), t250);
                            GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t249) + 8), t251);
                        }
                    } else {
                        void * t252 = F.l0;
                        void * t253 = gm_l1;
                        void * t254 = gm_l18;
                        gm_b0_1 t255 = gm_f_fin_float_9k2be5v_sso7d0d((void *)NULL, cx, NULL, t252, t253, &(*(gm_t5sshbe29di0m *)((uint8_t *)t254)), ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb18;
                }
gm_lb32:;
                {
                    uint8_t t256 = GM_LD(uint8_t, ((((uint8_t *)t144) + 8) + 0));
                    uint8_t t257 = (uint8_t)(t256 == ((uint8_t)33ULL));
                    if (!t257) {
                        goto gm_lb36;
                    }
                    gm_tmn7n0n9raou5 t258 = GM_LD(gm_tmn7n0n9raou5, ((((uint8_t *)t144) + 8) + 8));
                    gm_l19 = t258;
                    void * t259 = GM_LD(void *, (((((uint8_t *)t144) + 8) + 8) + 8));
                    gm_l20 = t259;
                    gm_tmn7n0n9raou5 t260 = gm_l19;
                    uint8_t t261 = GM_LD(uint8_t, (((uint8_t *)&t260) + 0));
                    uint8_t t262 = (uint8_t)((t261 == ((uint8_t)15ULL)));
                    gm_tmn7n0n9raou5 t263;
                    GM_ST(uint8_t, (uint8_t *)&t263 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t263 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t263 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t263 + 0), ((uint8_t)15ULL));
                    if (t262) {
                        void * t264 = gm_l1;
                        gm_t88rcucg1b7uk t265 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t264));
                        gm_l21 = t265;
                        void * t266 = gm_l20;
                        gm_t88rcucg1b7uk t267 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t266));
                        gm_t88rcucg1b7uk t268 = gm_l21;
                        uint8_t t269 = (gm_eq9m6mvtmgde(((uint8_t *)&t267), ((uint8_t *)&t268)));
                        if (t269) {
                            void * t270 = gm_l1;
                            void * t271 = gm_l20;
                            memmove(((uint8_t *)t270), ((uint8_t *)t271), 88);
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
                        {
                            {
                                {
                                    void * t272 = F.l0;
                                    void * t273 = gm_l20;
                                    gm_t88rcucg1b7uk t274 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t273));
                                    gm_t88rcucg1b7uk t275 = gm_l21;
                                    gm_f_steps_for_768gb3b_sso7d0d((void *)&gm_l31, (void *)NULL, cx, NULL, t272, t274, t275, ((uint8_t)0));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t276 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
                                if (!t276) {
                                    goto gm_lb38;
                                }
                                gm_b16_8 t277 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                gm_l22 = t277;
                                {
                                    void * t278 = gm_l1;
                                    void * t279 = gm_l20;
                                    gm_b16_8 t280 = gm_l22;
                                    gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&t280));
                                    void * t282 = gm_f_apply_steps_fd8cr97_sso7d0d((void *)NULL, cx, NULL, t279, t281);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    memmove(((uint8_t *)t278), ((uint8_t *)t282), 88);
                                }
                                F.ret = GM_ZERO(gm_b0_1);
                                goto gm_fret;
                            }
gm_lb38:;
                        }
gm_lb37:;
                        void * t283 = gm_l20;
                        gm_tl874t2atnlh3 t284 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t283) + 72));
                        void * t285 = F.l0;
                        gm_b16_8 t286 = GM_LD(gm_b16_8, (((uint8_t *)t285) + 576));
                        uint8_t t287 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t286) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t286))) + i * 12, ((uint8_t *)&t284))) { t287 = 1; break; }
                        uint8_t t288 = (uint8_t)(!t287);
                        if (t288) {
                            void * t289 = F.l0;
                            void * t290 = gm_l20;
                            gm_tl874t2atnlh3 t291 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t290) + 72));
                            void * t292 = F.l0;
                            gm_t88rcucg1b7uk t293 = gm_l21;
                            gm_b16_8 t294 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t292, t293);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t295 = F.l0;
                            void * t296 = gm_l20;
                            gm_t88rcucg1b7uk t297 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t296));
                            gm_b16_8 t298 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t295, t297);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6j6smj7qoctu t299;
                            GM_ST(gm_b16_8, ((uint8_t *)&t299 + 0), t294);
                            GM_ST(gm_b16_8, ((uint8_t *)&t299 + 16), t298);
                            gm_b16_8 t300 = gm_f_format_ns6dben_sso7d0d((void *)NULL, cx, NULL, &t299);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t301 = GM_LD(gm_b16_8, ((uint8_t *)&t300));
                            gm_b0_1 t302 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t289, t291, t301);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t303 = gm_l1;
                        void * t304 = F.l0;
                        void * t305 = GM_LD(void *, (((uint8_t *)t304) + 384));
                        void * t306 = gm_l20;
                        gm_tl874t2atnlh3 t307 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t306) + 72));
                        void * t308 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t305, t307);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memmove(((uint8_t *)t303), ((uint8_t *)t308), 88);
                    }
                    goto gm_lb18;
                }
gm_lb36:;
            }
            {
                {
                    goto gm_lb18;
                }
gm_lb39:;
                gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 160, 5);
            }
        }
gm_lb18:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fin_float_9k2be5v(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, uint8_t a3) {
    struct gm_fr_fin_float_9k2be5v F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    uint8_t gm_l3; /* from_int */
    uint16_t gm_l4; /* bits */
    double gm_l5; /* x */
    GM_STACK_CHECK(&F, 745u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    gm_tlehlk3mrhb8h gm_l6;
    {
        {
            {
                void * t6 = gm_l0;
                void * t7 = GM_LD(void *, (((uint8_t *)t6) + 384));
                void * t8 = (void *)(((uint8_t *)t7) + 8);
                void * t9 = gm_l1;
                gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t9));
                gm_f_kind_jcnt4hm((void *)&gm_l6, t8, GM_CONV(gm_csguankko4lmhd, t10));
            }
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)3ULL));
            if (!t12) {
                goto gm_lb2;
            }
            uint16_t t13 = GM_LD(uint16_t, (((uint8_t *)&gm_l6) + 8));
            gm_l4 = t13;
            {
                uint16_t t14 = gm_l4;
                double t15 = gm_f_to_float_o1iop8t((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l2)), t14);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l5 = t15;
            }
            double t16 = gm_l5;
            double t17 = gm_l5;
            double t18 = (t16 - t17);
            uint8_t t19 = (!(t18 == ((double)0e0)));
            if (t19) {
                void * t20 = gm_l0;
                void * t21 = gm_l1;
                gm_tl874t2atnlh3 t22 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t21) + 72));
                void * t23 = gm_l0;
                void * t24 = gm_l1;
                gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t24));
                gm_b16_8 t26 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t23, t25);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t27;
                GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t26);
                gm_b16_8 t28 = gm_f_format_sl0efd0((void *)NULL, cx, NULL, t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
                gm_b0_1 t30 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t20, t22, t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t31 = gm_l1;
                gm_t2utdmquh0c0o t32;
                memset(&t32, 0, sizeof t32);
                GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)1ULL));
                GM_ST(double, ((uint8_t *)&t32 + 8), ((double)0e0));
                GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t31) + 8), t32);
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                {
                    uint8_t t33 = gm_l3;
                    if (!t33) {
                        goto gm_lb4;
                    }
                    {
                        double t34 = gm_l5;
                        gm_t5sshbe29di0m t35;
                        gm_f_from_f64_1parp9j((void *)&t35, (void *)NULL, cx, NULL, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t36 = gm_f_eq_ceufbo4(&t35, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l2)));
                        uint8_t t37 = (uint8_t)!t36;
                        if (!t37) {
                            goto gm_lb4;
                        }
                    }
                    {
                        void * t38 = gm_l0;
                        void * t39 = gm_l1;
                        gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t39) + 72));
                        gm_b16_8 t41 = gm_f_show_rat_1s624db((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l2)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t42 = gm_l0;
                        void * t43 = gm_l1;
                        gm_t88rcucg1b7uk t44 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t43));
                        gm_b16_8 t45 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t42, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t46;
                        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t41);
                        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 16), t45);
                        gm_b16_8 t47 = gm_f_format_du48r1i((void *)NULL, cx, NULL, &t46);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&t47));
                        gm_b0_1 t49 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t38, t40, t48);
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
                void * t50 = gm_l1;
                double t51 = gm_l5;
                gm_t2utdmquh0c0o t52;
                memset(&t52, 0, sizeof t52);
                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)1ULL));
                GM_ST(double, ((uint8_t *)&t52 + 8), t51);
                GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t50) + 8), t52);
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t53 = gm_l1;
        gm_t2utdmquh0c0o t54;
        memset(&t54, 0, sizeof t54);
        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)1ULL));
        GM_ST(double, ((uint8_t *)&t54 + 8), ((double)0e0));
        GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t53) + 8), t54);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fin_float_9k2be5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, uint8_t a3) {
    struct gm_fr_fin_float_9k2be5v F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    uint8_t gm_l3; /* from_int */
    uint16_t gm_l4; /* bits */
    double gm_l5; /* x */
    GM_STACK_CHECK(&F, 745u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    gm_tlehlk3mrhb8h gm_l6;
    {
        {
            {
                void * t6 = gm_l0;
                void * t7 = GM_LD(void *, (((uint8_t *)t6) + 384));
                void * t8 = (void *)(((uint8_t *)t7) + 8);
                void * t9 = gm_l1;
                gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t9));
                gm_f_kind_jcnt4hm((void *)&gm_l6, t8, GM_CONV(gm_csguankko4lmhd, t10));
            }
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)3ULL));
            if (!t12) {
                goto gm_lb2;
            }
            uint16_t t13 = GM_LD(uint16_t, (((uint8_t *)&gm_l6) + 8));
            gm_l4 = t13;
            {
                uint16_t t14 = gm_l4;
                double t15 = gm_f_to_float_o1iop8t_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l2)), t14);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l5 = t15;
            }
            double t16 = gm_l5;
            double t17 = gm_l5;
            double t18 = (t16 - t17);
            uint8_t t19 = (!(t18 == ((double)0e0)));
            if (t19) {
                void * t20 = gm_l0;
                void * t21 = gm_l1;
                gm_tl874t2atnlh3 t22 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t21) + 72));
                void * t23 = gm_l0;
                void * t24 = gm_l1;
                gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t24));
                gm_b16_8 t26 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t23, t25);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t27;
                GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t26);
                gm_b16_8 t28 = gm_f_format_sl0efd0_sso7d0d((void *)NULL, cx, NULL, t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
                gm_b0_1 t30 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t20, t22, t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t31 = gm_l1;
                gm_t2utdmquh0c0o t32;
                memset(&t32, 0, sizeof t32);
                GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)1ULL));
                GM_ST(double, ((uint8_t *)&t32 + 8), ((double)0e0));
                GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t31) + 8), t32);
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                {
                    uint8_t t33 = gm_l3;
                    if (!t33) {
                        goto gm_lb4;
                    }
                    {
                        double t34 = gm_l5;
                        gm_t5sshbe29di0m t35;
                        gm_f_from_f64_1parp9j_sso7d0d((void *)&t35, (void *)NULL, cx, NULL, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t36 = gm_f_eq_ceufbo4(&t35, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l2)));
                        uint8_t t37 = (uint8_t)!t36;
                        if (!t37) {
                            goto gm_lb4;
                        }
                    }
                    {
                        void * t38 = gm_l0;
                        void * t39 = gm_l1;
                        gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t39) + 72));
                        gm_b16_8 t41 = gm_f_show_rat_1s624db_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l2)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t42 = gm_l0;
                        void * t43 = gm_l1;
                        gm_t88rcucg1b7uk t44 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t43));
                        gm_b16_8 t45 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t42, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t46;
                        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t41);
                        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 16), t45);
                        gm_b16_8 t47 = gm_f_format_du48r1i_sso7d0d((void *)NULL, cx, NULL, &t46);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&t47));
                        gm_b0_1 t49 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t38, t40, t48);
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
                void * t50 = gm_l1;
                double t51 = gm_l5;
                gm_t2utdmquh0c0o t52;
                memset(&t52, 0, sizeof t52);
                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)1ULL));
                GM_ST(double, ((uint8_t *)&t52 + 8), t51);
                GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t50) + 8), t52);
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t53 = gm_l1;
        gm_t2utdmquh0c0o t54;
        memset(&t54, 0, sizeof t54);
        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)1ULL));
        GM_ST(double, ((uint8_t *)&t54 + 8), ((double)0e0));
        GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t53) + 8), t54);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fin_pat_92m9fnd(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fin_pat_92m9fnd F;
    void * gm_l1; /* p */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 622u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    void * t12 = gm_l1;
    void * t13 = F.l0;
    void * t14 = (void *)(((uint8_t *)t13) + 440);
    void * t15 = F.l0;
    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
    void * t17 = gm_l1;
    gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t17));
    gm_t88rcucg1b7uk t19 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t14, t16, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)t12), t19);
    void * t20 = gm_l1;
    {
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t20) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)3ULL));
            if (!t22) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((((uint8_t *)t20) + 8) + 8), 48);
            }
            {
                memmove(((uint8_t *)&F.l3), (((((uint8_t *)t20) + 8) + 8) + 48), 48);
            }
            {
                gm_tbil905j7kv47 t23 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l2));
                gm_tbil905j7kv47 t24 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l3));
                gm_tbm7ht09h2v7b t25;
                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t25 + 0), t23);
                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t25 + 48), t24);
                F.l4 = t25;
            }
            void * t26 = (void *)((uint8_t *)&F.l4);
            uint64_t t27 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t26 + (uintptr_t)((uint64_t)0ULL) * 48)));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
            gm_l5 = t28;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t30 = gm_l6;
                    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t32 = (t30 < t31);
                    if (!t32) {
                        goto gm_lb3;
                    }
                    {
                        void * t33 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t35 = gm_l6;
                        {
                            {
                                memmove(((uint8_t *)&F.l7), (((uint8_t *)t33) + (uintptr_t)t35 * 48), 48);
                                {
                                    {
                                        void * t36 = F.l0;
                                        void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
                                        void * t38 = (void *)(((uint8_t *)t37) + 8);
                                        void * t39 = gm_l1;
                                        gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t39));
                                        uint8_t t41 = gm_f_is_integer_8d4f9ek(t38, GM_CONV(gm_csguankko4lmhd, t40));
                                        if (!t41) {
                                            goto gm_lb9;
                                        }
                                        {
                                            void * t42 = F.l0;
                                            void * t43 = GM_LD(void *, (((uint8_t *)t42) + 384));
                                            void * t44 = gm_l1;
                                            gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t44));
                                            uint8_t t46 = gm_f_int_fits_imbqv0c((void *)NULL, cx, NULL, t43, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)), t45);
                                            if (gm_unw.kind) {
                                                goto gm_ll29;
                                            }
                                            uint8_t t47 = (uint8_t)!t46;
                                            if (!t47) {
                                                goto gm_lb9;
                                            }
                                        }
                                        {
                                            void * t48 = F.l0;
                                            void * t49 = gm_l1;
                                            gm_tl874t2atnlh3 t50 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t49) + 120));
                                            gm_b16_8 t51 = gm_f_show_int_ub6npub((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)));
                                            if (gm_unw.kind) {
                                                goto gm_ll29;
                                            }
                                            void * t52 = F.l0;
                                            void * t53 = gm_l1;
                                            gm_t88rcucg1b7uk t54 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t53));
                                            gm_b16_8 t55 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t52, t54);
                                            if (gm_unw.kind) {
                                                goto gm_ll29;
                                            }
                                            gm_t6j6smj7qoctu t56;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t51);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t55);
                                            gm_b16_8 t57 = gm_f_format_qm09p7m((void *)NULL, cx, NULL, &t56);
                                            if (gm_unw.kind) {
                                                goto gm_ll29;
                                            }
                                            gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
                                            gm_b0_1 t59 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t48, t50, t58);
                                            if (gm_unw.kind) {
                                                goto gm_ll29;
                                            }
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 231, 30);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t60 = gm_l6;
                    uint64_t t61 = (uint64_t)((uint64_t)t60 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t61;
                }
            }
            goto gm_ls62;
gm_ll29:;
            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb3; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb5; }
            }
            goto gm_lad;
gm_ls62:;
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            void * t63 = gm_l1;
            gm_closure t64 = ((gm_closure){(void *)gm_f_fn_513k31a, (void *)&F.h, cx});
            gm_f_for_each_subpat_arlrtrm(t63, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 229, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fin_pat_92m9fnd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fin_pat_92m9fnd F;
    void * gm_l1; /* p */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 622u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    void * t12 = gm_l1;
    void * t13 = F.l0;
    void * t14 = (void *)(((uint8_t *)t13) + 440);
    void * t15 = F.l0;
    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
    void * t17 = gm_l1;
    gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t17));
    gm_t88rcucg1b7uk t19 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t14, t16, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)t12), t19);
    void * t20 = gm_l1;
    {
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t20) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)3ULL));
            if (!t22) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((((uint8_t *)t20) + 8) + 8), 48);
            }
            {
                memmove(((uint8_t *)&F.l3), (((((uint8_t *)t20) + 8) + 8) + 48), 48);
            }
            {
                gm_tbil905j7kv47 t23 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l2));
                gm_tbil905j7kv47 t24 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l3));
                gm_tbm7ht09h2v7b t25;
                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t25 + 0), t23);
                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t25 + 48), t24);
                F.l4 = t25;
            }
            void * t26 = (void *)((uint8_t *)&F.l4);
            uint64_t t27 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t26 + (uintptr_t)((uint64_t)0ULL) * 48)));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
            gm_l5 = t28;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t30 = gm_l6;
                    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t32 = (t30 < t31);
                    if (!t32) {
                        goto gm_lb3;
                    }
                    {
                        void * t33 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t35 = gm_l6;
                        {
                            {
                                memmove(((uint8_t *)&F.l7), (((uint8_t *)t33) + (uintptr_t)t35 * 48), 48);
                                {
                                    {
                                        void * t36 = F.l0;
                                        void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
                                        void * t38 = (void *)(((uint8_t *)t37) + 8);
                                        void * t39 = gm_l1;
                                        gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t39));
                                        uint8_t t41 = gm_f_is_integer_8d4f9ek(t38, GM_CONV(gm_csguankko4lmhd, t40));
                                        if (!t41) {
                                            goto gm_lb9;
                                        }
                                        {
                                            void * t42 = F.l0;
                                            void * t43 = GM_LD(void *, (((uint8_t *)t42) + 384));
                                            void * t44 = gm_l1;
                                            gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t44));
                                            uint8_t t46 = gm_f_int_fits_imbqv0c_sso7d0d((void *)NULL, cx, NULL, t43, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)), t45);
                                            if (gm_unw.kind) {
                                                goto gm_ll29;
                                            }
                                            uint8_t t47 = (uint8_t)!t46;
                                            if (!t47) {
                                                goto gm_lb9;
                                            }
                                        }
                                        {
                                            void * t48 = F.l0;
                                            void * t49 = gm_l1;
                                            gm_tl874t2atnlh3 t50 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t49) + 120));
                                            gm_b16_8 t51 = gm_f_show_int_ub6npub_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)));
                                            if (gm_unw.kind) {
                                                goto gm_ll29;
                                            }
                                            void * t52 = F.l0;
                                            void * t53 = gm_l1;
                                            gm_t88rcucg1b7uk t54 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t53));
                                            gm_b16_8 t55 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t52, t54);
                                            if (gm_unw.kind) {
                                                goto gm_ll29;
                                            }
                                            gm_t6j6smj7qoctu t56;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t51);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t55);
                                            gm_b16_8 t57 = gm_f_format_qm09p7m_sso7d0d((void *)NULL, cx, NULL, &t56);
                                            if (gm_unw.kind) {
                                                goto gm_ll29;
                                            }
                                            gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
                                            gm_b0_1 t59 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t48, t50, t58);
                                            if (gm_unw.kind) {
                                                goto gm_ll29;
                                            }
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 231, 30);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t60 = gm_l6;
                    uint64_t t61 = (uint64_t)((uint64_t)t60 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t61;
                }
            }
            goto gm_ls62;
gm_ll29:;
            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb3; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb5; }
            }
            goto gm_lad;
gm_ls62:;
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            void * t63 = gm_l1;
            gm_closure t64 = ((gm_closure){(void *)gm_f_fn_513k31a, (void *)&F.h, cx});
            gm_f_for_each_subpat_arlrtrm(t63, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 229, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_finalize_k1g9q48(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_finalize_k1g9q48 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* body */
    void * gm_l2; /* tys */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_thsh8t5u55gps gm_l5; /* p */
    gm_t88rcucg1b7uk gm_l6; /* src */
    gm_t88rcucg1b7uk gm_l7; /* core */
    gm_b16_8 gm_l8; /* kind */
    gm_b16_8 gm_l9; /* hint */
    gm_b16_8 gm_l10; /* c */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 1176u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    gm_tlehlk3mrhb8h gm_l15;
    uint8_t gm_l16;
    gm_t9qkh0rsooc8d gm_l17;
    uint8_t gm_l18;
    gm_t9qkh0rsooc8d gm_l19;
    gm_taari1s0m51a7 gm_l20;
    uint8_t gm_l21;
    gm_tlehlk3mrhb8h gm_l22;
    void * t29 = gm_l0;
    void * t30 = GM_LD(void *, (((uint8_t *)t29) + 384));
    void * t31 = (void *)(((uint8_t *)t30) + 8);
    gm_l2 = t31;
    void * t32 = gm_l0;
    gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 496));
    gm_l3 = t33;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t34 = gm_l4;
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t36 = (t34 < t35);
            if (!t36) {
                goto gm_lb1;
            }
            {
                void * t37 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t39 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l5), (((uint8_t *)t37) + (uintptr_t)t39 * 20), 20);
                        }
                        void * t40 = gm_l0;
                        void * t41 = (void *)(((uint8_t *)t40) + 440);
                        void * t42 = gm_l0;
                        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 384));
                        gm_t88rcucg1b7uk t44 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l5));
                        gm_t88rcucg1b7uk t45 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t41, t43, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l6 = t45;
                        {
                            void * t46 = gm_l2;
                            gm_t88rcucg1b7uk t47 = gm_l6;
                            gm_f_kind_jcnt4hm((void *)&gm_l15, t46, GM_CONV(gm_csguankko4lmhd, t47));
                        }
                        {
                            {
                                uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                uint8_t t49 = (uint8_t)(t48 == ((uint8_t)24ULL));
                                if (!t49) {
                                    goto gm_lb7;
                                }
                                gm_l14 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l14 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 11, 12);
                        }
gm_lb6:;
                        uint8_t t50 = gm_l14;
                        if (t50) {
                            goto gm_lb3;
                        }
                        void * t51 = gm_l2;
                        gm_t88rcucg1b7uk t52 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 4));
                        gm_t88rcucg1b7uk t53 = GM_CONV(gm_t88rcucg1b7uk, gm_f_literal_core_ii46ie6(t51, GM_CONV(gm_csguankko4lmhd, t52)));
                        gm_l7 = t53;
                        {
                            {
                                void * t54 = gm_l0;
                                void * t55 = (void *)(((uint8_t *)t54) + 440);
                                void * t56 = gm_l2;
                                gm_t88rcucg1b7uk t57 = gm_l6;
                                gm_t88rcucg1b7uk t58 = gm_l7;
                                gm_t9qkh0rsooc8d t59 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t55, t56, t57, t58);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l17 = t59;
                                {
                                    {
                                        uint8_t t60 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                                        if (t60) {
                                            goto gm_lb12;
                                        }
                                        gm_l16 = ((uint8_t)1);
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    {
                                        gm_l16 = ((uint8_t)0);
                                        goto gm_lb11;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 13, 12);
                                }
gm_lb11:;
                                uint8_t t61 = gm_l16;
                                if (!t61) {
                                    goto gm_lb10;
                                }
                                void * t62 = gm_l0;
                                void * t63 = (void *)(((uint8_t *)t62) + 440);
                                void * t64 = gm_l2;
                                gm_t88rcucg1b7uk t65 = gm_l6;
                                gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 4));
                                gm_t9qkh0rsooc8d t67 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t63, t64, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l19 = t67;
                                {
                                    {
                                        uint8_t t68 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                                        if (t68) {
                                            goto gm_lb15;
                                        }
                                        gm_l18 = ((uint8_t)1);
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    {
                                        gm_l18 = ((uint8_t)0);
                                        goto gm_lb14;
                                    }
gm_lb16:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 13, 53);
                                }
gm_lb14:;
                                uint8_t t69 = gm_l18;
                                if (!t69) {
                                    goto gm_lb10;
                                }
                                void * t70 = gm_l0;
                                void * t71 = (void *)(((uint8_t *)t70) + 440);
                                void * t72 = gm_l2;
                                gm_t88rcucg1b7uk t73 = gm_l6;
                                gm_taari1s0m51a7 t74 = gm_f_var_kind_1sl5sig((void *)NULL, cx, NULL, t71, t72, t73);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l20 = t74;
                                {
                                    {
                                        uint8_t t75 = (uint8_t)((((uint8_t *)&gm_l20))[1] != 0);
                                        if (!t75) {
                                            goto gm_lb18;
                                        }
                                        uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                        uint8_t t77 = (uint8_t)(t76 == ((uint8_t)1ULL));
                                        if (!t77) {
                                            goto gm_lb18;
                                        }
                                        gm_b16_8 t78;
                                        GM_ST(void *, (uint8_t *)&t78, (void *)(gm_sq89uknu8mulu));
                                        GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(7));
                                        gm_l8 = t78;
                                        goto gm_lb17;
                                    }
gm_lb18:;
                                    {
                                        gm_b16_8 t79;
                                        GM_ST(void *, (uint8_t *)&t79, (void *)(gm_siflgunfq3r7b));
                                        GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(10));
                                        gm_l8 = t79;
                                        goto gm_lb17;
                                    }
gm_lb19:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 14, 21);
                                }
gm_lb17:;
                                gm_b16_8 t80;
                                GM_ST(void *, (uint8_t *)&t80, (void *)(gm_sr4qbrk6tlgaa));
                                GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(0));
                                gm_l9 = t80;
                                {
                                    void * t81 = gm_l2;
                                    gm_t88rcucg1b7uk t82 = gm_l7;
                                    gm_f_kind_jcnt4hm((void *)&gm_l22, t81, GM_CONV(gm_csguankko4lmhd, t82));
                                }
                                {
                                    {
                                        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
                                        uint8_t t84 = (uint8_t)(t83 == ((uint8_t)19ULL));
                                        if (!t84) {
                                            goto gm_lb21;
                                        }
                                        gm_l21 = ((uint8_t)1);
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    {
                                        gm_l21 = ((uint8_t)0);
                                        goto gm_lb20;
                                    }
gm_lb22:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 19, 16);
                                }
gm_lb20:;
                                uint8_t t85 = gm_l21;
                                if (t85) {
                                    gm_b16_8 t86 = gm_l8;
                                    gm_b16_8 t87;
                                    GM_ST(void *, (uint8_t *)&t87, (void *)(gm_sq89uknu8mulu));
                                    GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(7));
                                    uint8_t t88 = (gm_eq0iqiubfm7e(((uint8_t *)&t86), ((uint8_t *)&t87)));
                                    if (t88) {
                                        gm_b16_8 t89;
                                        GM_ST(void *, (uint8_t *)&t89, (void *)(gm_s7s25m3nlrif2));
                                        GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(5));
                                        gm_l10 = t89;
                                    } else {
                                        gm_b16_8 t90;
                                        GM_ST(void *, (uint8_t *)&t90, (void *)(gm_snoj0t5lf2lht));
                                        GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(3));
                                        gm_l10 = t90;
                                    }
                                    void * t91 = gm_l0;
                                    gm_t88rcucg1b7uk t92 = gm_l7;
                                    gm_b16_8 t93 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t91, t92);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t94 = gm_l10;
                                    void * t95 = gm_l0;
                                    gm_t88rcucg1b7uk t96 = gm_l7;
                                    gm_b16_8 t97 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t95, t96);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tfeab279c16rr t98;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t93);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 16), t94);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 32), t97);
                                    gm_b16_8 t99 = gm_f_format_o9tvoie((void *)NULL, cx, NULL, &t98);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
                                    gm_l9 = t100;
                                }
                                {
                                    void * t101 = gm_l0;
                                    gm_tl874t2atnlh3 t102 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 8));
                                    void * t103 = gm_l0;
                                    gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 4));
                                    gm_b16_8 t105 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t103, t104);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t106 = gm_l8;
                                    gm_b16_8 t107 = gm_l9;
                                    gm_tfeab279c16rr t108;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t105);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t108 + 16), t106);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t108 + 32), t107);
                                    gm_b16_8 t109 = gm_f_format_ivdm7m9((void *)NULL, cx, NULL, &t108);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                                    gm_b0_1 t111 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t101, t102, t110);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t112 = gm_l0;
                                void * t113 = (void *)(((uint8_t *)t112) + 576);
                                gm_tl874t2atnlh3 t114 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 8));
                                gm_b0_1 t115 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t113, t114);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                        }
gm_lb9:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 9, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t116 = gm_l4;
            uint64_t t117 = (uint64_t)((uint64_t)t116 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t117;
        }
    }
gm_lb1:;
    void * t118 = gm_l0;
    void * t119 = (void *)(((uint8_t *)t118) + 496);
    gm_f_clear_p214f4b(t119);
    void * t120 = gm_l0;
    void * t121 = (void *)(((uint8_t *)t120) + 440);
    void * t122 = gm_l2;
    gm_b0_1 t123 = gm_f_apply_fallbacks_gcbql0t((void *)NULL, cx, NULL, t121, t122);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t124 = gm_l0;
    gm_b16_8 t125 = GM_LD(gm_b16_8, (((uint8_t *)t124) + 536));
    gm_l11 = t125;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t126 = gm_l12;
            uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t128 = (t126 < t127);
            if (!t128) {
                goto gm_lb23;
            }
            {
                void * t129 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t131 = gm_l12;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l13), (((uint8_t *)t129) + (uintptr_t)t131 * 48), 48);
                        }
                        {
                            void * t132 = gm_l0;
                            gm_b0_1 t133 = gm_f_check_obligation_ss66lhk((void *)NULL, cx, NULL, t132, &(*(gm_tpm220j5qhjke *)((uint8_t *)&F.l13)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb26;
                    }
gm_lb27:;
                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 29, 5);
                }
gm_lb26:;
            }
gm_lb25:;
            uint64_t t134 = gm_l12;
            uint64_t t135 = (uint64_t)((uint64_t)t134 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t135;
        }
    }
gm_lb23:;
    void * t136 = gm_l0;
    void * t137 = (void *)(((uint8_t *)t136) + 536);
    gm_f_clear_a02qt6l(t137);
    void * t138 = gm_l0;
    void * t139 = gm_l1;
    gm_b0_1 t140 = gm_f_fin_expr_rk98p2r((void *)NULL, cx, NULL, t138, t139);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_finalize_k1g9q48_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_finalize_k1g9q48 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* body */
    void * gm_l2; /* tys */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_thsh8t5u55gps gm_l5; /* p */
    gm_t88rcucg1b7uk gm_l6; /* src */
    gm_t88rcucg1b7uk gm_l7; /* core */
    gm_b16_8 gm_l8; /* kind */
    gm_b16_8 gm_l9; /* hint */
    gm_b16_8 gm_l10; /* c */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 1176u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    gm_tlehlk3mrhb8h gm_l15;
    uint8_t gm_l16;
    gm_t9qkh0rsooc8d gm_l17;
    uint8_t gm_l18;
    gm_t9qkh0rsooc8d gm_l19;
    gm_taari1s0m51a7 gm_l20;
    uint8_t gm_l21;
    gm_tlehlk3mrhb8h gm_l22;
    void * t29 = gm_l0;
    void * t30 = GM_LD(void *, (((uint8_t *)t29) + 384));
    void * t31 = (void *)(((uint8_t *)t30) + 8);
    gm_l2 = t31;
    void * t32 = gm_l0;
    gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 496));
    gm_l3 = t33;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t34 = gm_l4;
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t36 = (t34 < t35);
            if (!t36) {
                goto gm_lb1;
            }
            {
                void * t37 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t39 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l5), (((uint8_t *)t37) + (uintptr_t)t39 * 20), 20);
                        }
                        void * t40 = gm_l0;
                        void * t41 = (void *)(((uint8_t *)t40) + 440);
                        void * t42 = gm_l0;
                        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 384));
                        gm_t88rcucg1b7uk t44 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l5));
                        gm_t88rcucg1b7uk t45 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t41, t43, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l6 = t45;
                        {
                            void * t46 = gm_l2;
                            gm_t88rcucg1b7uk t47 = gm_l6;
                            gm_f_kind_jcnt4hm((void *)&gm_l15, t46, GM_CONV(gm_csguankko4lmhd, t47));
                        }
                        {
                            {
                                uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                uint8_t t49 = (uint8_t)(t48 == ((uint8_t)24ULL));
                                if (!t49) {
                                    goto gm_lb7;
                                }
                                gm_l14 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l14 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 11, 12);
                        }
gm_lb6:;
                        uint8_t t50 = gm_l14;
                        if (t50) {
                            goto gm_lb3;
                        }
                        void * t51 = gm_l2;
                        gm_t88rcucg1b7uk t52 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 4));
                        gm_t88rcucg1b7uk t53 = GM_CONV(gm_t88rcucg1b7uk, gm_f_literal_core_ii46ie6(t51, GM_CONV(gm_csguankko4lmhd, t52)));
                        gm_l7 = t53;
                        {
                            {
                                void * t54 = gm_l0;
                                void * t55 = (void *)(((uint8_t *)t54) + 440);
                                void * t56 = gm_l2;
                                gm_t88rcucg1b7uk t57 = gm_l6;
                                gm_t88rcucg1b7uk t58 = gm_l7;
                                gm_t9qkh0rsooc8d t59 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t55, t56, t57, t58);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l17 = t59;
                                {
                                    {
                                        uint8_t t60 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                                        if (t60) {
                                            goto gm_lb12;
                                        }
                                        gm_l16 = ((uint8_t)1);
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    {
                                        gm_l16 = ((uint8_t)0);
                                        goto gm_lb11;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 13, 12);
                                }
gm_lb11:;
                                uint8_t t61 = gm_l16;
                                if (!t61) {
                                    goto gm_lb10;
                                }
                                void * t62 = gm_l0;
                                void * t63 = (void *)(((uint8_t *)t62) + 440);
                                void * t64 = gm_l2;
                                gm_t88rcucg1b7uk t65 = gm_l6;
                                gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 4));
                                gm_t9qkh0rsooc8d t67 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t63, t64, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l19 = t67;
                                {
                                    {
                                        uint8_t t68 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                                        if (t68) {
                                            goto gm_lb15;
                                        }
                                        gm_l18 = ((uint8_t)1);
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    {
                                        gm_l18 = ((uint8_t)0);
                                        goto gm_lb14;
                                    }
gm_lb16:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 13, 53);
                                }
gm_lb14:;
                                uint8_t t69 = gm_l18;
                                if (!t69) {
                                    goto gm_lb10;
                                }
                                void * t70 = gm_l0;
                                void * t71 = (void *)(((uint8_t *)t70) + 440);
                                void * t72 = gm_l2;
                                gm_t88rcucg1b7uk t73 = gm_l6;
                                gm_taari1s0m51a7 t74 = gm_f_var_kind_1sl5sig_sso7d0d((void *)NULL, cx, NULL, t71, t72, t73);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l20 = t74;
                                {
                                    {
                                        uint8_t t75 = (uint8_t)((((uint8_t *)&gm_l20))[1] != 0);
                                        if (!t75) {
                                            goto gm_lb18;
                                        }
                                        uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                        uint8_t t77 = (uint8_t)(t76 == ((uint8_t)1ULL));
                                        if (!t77) {
                                            goto gm_lb18;
                                        }
                                        gm_b16_8 t78;
                                        GM_ST(void *, (uint8_t *)&t78, (void *)(gm_sq89uknu8mulu));
                                        GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(7));
                                        gm_l8 = t78;
                                        goto gm_lb17;
                                    }
gm_lb18:;
                                    {
                                        gm_b16_8 t79;
                                        GM_ST(void *, (uint8_t *)&t79, (void *)(gm_siflgunfq3r7b));
                                        GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(10));
                                        gm_l8 = t79;
                                        goto gm_lb17;
                                    }
gm_lb19:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 14, 21);
                                }
gm_lb17:;
                                gm_b16_8 t80;
                                GM_ST(void *, (uint8_t *)&t80, (void *)(gm_sr4qbrk6tlgaa));
                                GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(0));
                                gm_l9 = t80;
                                {
                                    void * t81 = gm_l2;
                                    gm_t88rcucg1b7uk t82 = gm_l7;
                                    gm_f_kind_jcnt4hm((void *)&gm_l22, t81, GM_CONV(gm_csguankko4lmhd, t82));
                                }
                                {
                                    {
                                        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
                                        uint8_t t84 = (uint8_t)(t83 == ((uint8_t)19ULL));
                                        if (!t84) {
                                            goto gm_lb21;
                                        }
                                        gm_l21 = ((uint8_t)1);
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    {
                                        gm_l21 = ((uint8_t)0);
                                        goto gm_lb20;
                                    }
gm_lb22:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 19, 16);
                                }
gm_lb20:;
                                uint8_t t85 = gm_l21;
                                if (t85) {
                                    gm_b16_8 t86 = gm_l8;
                                    gm_b16_8 t87;
                                    GM_ST(void *, (uint8_t *)&t87, (void *)(gm_sq89uknu8mulu));
                                    GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(7));
                                    uint8_t t88 = (gm_eq0iqiubfm7e(((uint8_t *)&t86), ((uint8_t *)&t87)));
                                    if (t88) {
                                        gm_b16_8 t89;
                                        GM_ST(void *, (uint8_t *)&t89, (void *)(gm_s7s25m3nlrif2));
                                        GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(5));
                                        gm_l10 = t89;
                                    } else {
                                        gm_b16_8 t90;
                                        GM_ST(void *, (uint8_t *)&t90, (void *)(gm_snoj0t5lf2lht));
                                        GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(3));
                                        gm_l10 = t90;
                                    }
                                    void * t91 = gm_l0;
                                    gm_t88rcucg1b7uk t92 = gm_l7;
                                    gm_b16_8 t93 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t91, t92);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t94 = gm_l10;
                                    void * t95 = gm_l0;
                                    gm_t88rcucg1b7uk t96 = gm_l7;
                                    gm_b16_8 t97 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t95, t96);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tfeab279c16rr t98;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t93);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 16), t94);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 32), t97);
                                    gm_b16_8 t99 = gm_f_format_o9tvoie_sso7d0d((void *)NULL, cx, NULL, &t98);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
                                    gm_l9 = t100;
                                }
                                {
                                    void * t101 = gm_l0;
                                    gm_tl874t2atnlh3 t102 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 8));
                                    void * t103 = gm_l0;
                                    gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 4));
                                    gm_b16_8 t105 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t103, t104);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t106 = gm_l8;
                                    gm_b16_8 t107 = gm_l9;
                                    gm_tfeab279c16rr t108;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t105);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t108 + 16), t106);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t108 + 32), t107);
                                    gm_b16_8 t109 = gm_f_format_ivdm7m9_sso7d0d((void *)NULL, cx, NULL, &t108);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                                    gm_b0_1 t111 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t101, t102, t110);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t112 = gm_l0;
                                void * t113 = (void *)(((uint8_t *)t112) + 576);
                                gm_tl874t2atnlh3 t114 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 8));
                                gm_b0_1 t115 = gm_f_push_0mk7udh_sso7d0d((void *)NULL, cx, NULL, t113, t114);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                        }
gm_lb9:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 9, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t116 = gm_l4;
            uint64_t t117 = (uint64_t)((uint64_t)t116 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t117;
        }
    }
gm_lb1:;
    void * t118 = gm_l0;
    void * t119 = (void *)(((uint8_t *)t118) + 496);
    gm_f_clear_p214f4b(t119);
    void * t120 = gm_l0;
    void * t121 = (void *)(((uint8_t *)t120) + 440);
    void * t122 = gm_l2;
    gm_b0_1 t123 = gm_f_apply_fallbacks_gcbql0t_sso7d0d((void *)NULL, cx, NULL, t121, t122);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t124 = gm_l0;
    gm_b16_8 t125 = GM_LD(gm_b16_8, (((uint8_t *)t124) + 536));
    gm_l11 = t125;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t126 = gm_l12;
            uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t128 = (t126 < t127);
            if (!t128) {
                goto gm_lb23;
            }
            {
                void * t129 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t131 = gm_l12;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l13), (((uint8_t *)t129) + (uintptr_t)t131 * 48), 48);
                        }
                        {
                            void * t132 = gm_l0;
                            gm_b0_1 t133 = gm_f_check_obligation_ss66lhk_sso7d0d((void *)NULL, cx, NULL, t132, &(*(gm_tpm220j5qhjke *)((uint8_t *)&F.l13)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb26;
                    }
gm_lb27:;
                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 29, 5);
                }
gm_lb26:;
            }
gm_lb25:;
            uint64_t t134 = gm_l12;
            uint64_t t135 = (uint64_t)((uint64_t)t134 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t135;
        }
    }
gm_lb23:;
    void * t136 = gm_l0;
    void * t137 = (void *)(((uint8_t *)t136) + 536);
    gm_f_clear_a02qt6l(t137);
    void * t138 = gm_l0;
    void * t139 = gm_l1;
    gm_b0_1 t140 = gm_f_fin_expr_rk98p2r_sso7d0d((void *)NULL, cx, NULL, t138, t139);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_020eo6n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_513k31a(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_l0sp0te(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_payload_4er6cr7(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_payload_4er6cr7 F;
    gm_b16_8 gm_l0; /* vs */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 118u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    gm_b16_8 t10 = gm_l0;
    gm_l1 = t10;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l2;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t16 = gm_l2;
                {
                    {
                        memmove(((uint8_t *)&F.l3), (((uint8_t *)t14) + (uintptr_t)t16 * 72), 72);
                        {
                            {
                                uint8_t t17 = (uint8_t)(((((uint8_t *)&F.l3) + 16))[4] != 0);
                                if (t17) {
                                    goto gm_lb7;
                                }
                                gm_l4 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l4 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 309, 12);
                        }
gm_lb6:;
                        uint8_t t18 = gm_l4;
                        if (t18) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 308, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l2;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t20;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf38rotgtqq79 gm_f_int_range_jdeefnh(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_int_range_jdeefnh F;
    void * gm_l0; /* tys */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* s */
    uint16_t gm_l3; /* bits */
    GM_STACK_CHECK_SHALLOW(&F, 269u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_tf38rotgtqq79 gm_l4;
    gm_tlehlk3mrhb8h gm_l5;
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l5, t7, GM_CONV(gm_csguankko4lmhd, t8));
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb2;
            }
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 8));
            gm_l2 = t11;
            uint16_t t12 = GM_LD(uint16_t, ((((uint8_t *)&gm_l5) + 8) + 2));
            gm_l3 = t12;
            uint8_t t13 = gm_l2;
            uint16_t t14 = gm_l3;
            uint32_t t15 = (uint32_t)t14;
            uint16_t t16 = gm_l3;
            uint32_t t17 = (uint32_t)t16;
            gm_tba3spc7ecv13 t18;
            GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t18 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t18 + 0), t13);
            GM_ST(uint32_t, ((uint8_t *)&t18 + 4), t15);
            GM_ST(uint32_t, ((uint8_t *)&t18 + 8), t17);
            gm_tf38rotgtqq79 t19;
            GM_ST(uint8_t, (uint8_t *)&t19 + 13, 0);
            GM_ST(uint16_t, (uint8_t *)&t19 + 14, 0);
            GM_ST(gm_tba3spc7ecv13, ((uint8_t *)&t19), t18);
            ((uint8_t *)&t19)[12] = 1;
            gm_l4 = t19;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)1ULL));
            if (!t21) {
                goto gm_lb3;
            }
            gm_tba3spc7ecv13 t22;
            GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)0));
            GM_ST(uint32_t, ((uint8_t *)&t22 + 4), ((uint32_t)32ULL));
            GM_ST(uint32_t, ((uint8_t *)&t22 + 8), ((uint32_t)64ULL));
            gm_tf38rotgtqq79 t23;
            GM_ST(uint8_t, (uint8_t *)&t23 + 13, 0);
            GM_ST(uint16_t, (uint8_t *)&t23 + 14, 0);
            GM_ST(gm_tba3spc7ecv13, ((uint8_t *)&t23), t22);
            ((uint8_t *)&t23)[12] = 1;
            gm_l4 = t23;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)2ULL));
            if (!t25) {
                goto gm_lb4;
            }
            gm_tba3spc7ecv13 t26;
            GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t26 + 4), ((uint32_t)32ULL));
            GM_ST(uint32_t, ((uint8_t *)&t26 + 8), ((uint32_t)64ULL));
            gm_tf38rotgtqq79 t27;
            GM_ST(uint8_t, (uint8_t *)&t27 + 13, 0);
            GM_ST(uint16_t, (uint8_t *)&t27 + 14, 0);
            GM_ST(gm_tba3spc7ecv13, ((uint8_t *)&t27), t26);
            ((uint8_t *)&t27)[12] = 1;
            gm_l4 = t27;
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_tf38rotgtqq79 t28;
            memset(&t28, 0, sizeof t28);
            gm_l4 = t28;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 299, 94);
    }
gm_lb1:;
    gm_tf38rotgtqq79 t29 = gm_l4;
    F.ret = t29;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_literal_core_ii46ie6(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_literal_core_ii46ie6 F;
    void * gm_l0; /* tys */
    gm_t88rcucg1b7uk gm_l1; /* target */
    gm_t88rcucg1b7uk gm_l2; /* core */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_t88rcucg1b7uk gm_l4; /* ok */
    GM_STACK_CHECK_SHALLOW(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_tlehlk3mrhb8h gm_l5;
    gm_t88rcucg1b7uk t9 = gm_l1;
    gm_l2 = t9;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                gm_t88rcucg1b7uk t11 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l5, t10, GM_CONV(gm_csguankko4lmhd, t11));
                {
                    {
                        uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t13 = (uint8_t)(t12 == ((uint8_t)13ULL));
                        if (!t13) {
                            goto gm_lb5;
                        }
                        gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
                        gm_l3 = t14;
                        gm_t88rcucg1b7uk t15 = gm_l3;
                        gm_l2 = t15;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t17 = (uint8_t)(t16 == ((uint8_t)14ULL));
                        if (!t17) {
                            goto gm_lb6;
                        }
                        gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l5) + 8) + 4));
                        gm_l4 = t18;
                        gm_t88rcucg1b7uk t19 = gm_l4;
                        gm_l2 = t19;
                        goto gm_lb4;
                    }
gm_lb6:;
                    {
                        gm_t88rcucg1b7uk t20 = gm_l2;
                        F.ret = t20;
                        goto gm_fret;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 268, 9);
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
gm_fret:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
gm_fprop:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
}
__attribute__((aligned(4))) uint8_t gm_f_lossless_a54o69s(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lossless_a54o69s F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* from */
    gm_t88rcucg1b7uk gm_l2; /* to */
    void * gm_l3; /* tys */
    uint16_t gm_l4; /* b */
    gm_tba3spc7ecv13 gm_l5; /* r */
    uint32_t gm_l6; /* needed */
    uint16_t gm_l7; /* a */
    uint16_t gm_l8; /* b */
    gm_tba3spc7ecv13 gm_l9; /* f */
    gm_tba3spc7ecv13 gm_l10; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 731u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    gm_tlehlk3mrhb8h gm_l11;
    gm_tf38rotgtqq79 gm_l12;
    uint32_t gm_l13;
    uint32_t gm_l14;
    gm_tlehlk3mrhb8h gm_l15;
    gm_tlehlk3mrhb8h gm_l16;
    gm_tf38rotgtqq79 gm_l17;
    gm_tf38rotgtqq79 gm_l18;
    void * t10 = gm_l0;
    void * t11 = (void *)(((uint8_t *)t10) + 8);
    gm_l3 = t11;
    gm_t88rcucg1b7uk t12 = gm_l1;
    gm_t88rcucg1b7uk t13 = gm_l2;
    uint8_t t14 = (gm_eq9m6mvtmgde(((uint8_t *)&t12), ((uint8_t *)&t13)));
    if (t14) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    {
        void * t15 = gm_l3;
        gm_t88rcucg1b7uk t16 = gm_l1;
        gm_tlehlk3mrhb8h t17;
        gm_f_kind_jcnt4hm((void *)&t17, t15, GM_CONV(gm_csguankko4lmhd, t16));
        uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&t17) + 0));
        uint8_t t19 = (uint8_t)((t18 == ((uint8_t)4ULL)));
        gm_tlehlk3mrhb8h t20;
        memset(&t20, 0, sizeof t20);
        GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)4ULL));
        if (t19) {
            void * t21 = gm_l3;
            gm_t88rcucg1b7uk t22 = gm_l2;
            uint8_t t23 = gm_f_is_integer_8d4f9ek(t21, GM_CONV(gm_csguankko4lmhd, t22));
            F.ret = t23;
            goto gm_fret;
        }
    }
    {
        {
            void * t24 = gm_l3;
            gm_t88rcucg1b7uk t25 = gm_l2;
            gm_f_kind_jcnt4hm((void *)&gm_l11, t24, GM_CONV(gm_csguankko4lmhd, t25));
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)3ULL));
            if (!t27) {
                goto gm_lb2;
            }
            uint16_t t28 = GM_LD(uint16_t, (((uint8_t *)&gm_l11) + 8));
            gm_l4 = t28;
            void * t29 = gm_l3;
            gm_t88rcucg1b7uk t30 = gm_l1;
            uint8_t t31 = gm_f_is_integer_8d4f9ek(t29, GM_CONV(gm_csguankko4lmhd, t30));
            if (!t31) {
                goto gm_lb2;
            }
            void * t32 = gm_l3;
            gm_t88rcucg1b7uk t33 = gm_l1;
            gm_tf38rotgtqq79 t34 = gm_f_int_range_jdeefnh(t32, GM_CONV(gm_csguankko4lmhd, t33));
            gm_l12 = t34;
            uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l12))[12] != 0);
            if (t35) {
                gm_tba3spc7ecv13 t36 = GM_LD(gm_tba3spc7ecv13, ((uint8_t *)&gm_l12));
                gm_l5 = t36;
            } else {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            uint8_t t37 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
            if (t37) {
                uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 8));
                uint32_t x41 = t38;
                uint32_t r39 = (uint32_t)(x41 - ((uint32_t)1ULL)); bool o40 = r39 > x41;
                if (o40) gm_trap("integer overflow in `-`", gm_srcseljft758gtd, 284, 34);
                uint32_t t42 = r39;
                gm_l6 = t42;
            } else {
                uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 8));
                gm_l6 = t43;
            }
            uint32_t t44 = gm_l6;
            uint16_t t45 = gm_l4;
            uint8_t t46 = ((t45 == ((uint16_t)16ULL)));
            if (t46) {
                gm_l13 = ((uint32_t)11ULL);
            } else {
                uint16_t t47 = gm_l4;
                uint8_t t48 = ((t47 == ((uint16_t)32ULL)));
                if (t48) {
                    gm_l14 = ((uint32_t)24ULL);
                } else {
                    gm_l14 = ((uint32_t)53ULL);
                }
                uint32_t t49 = gm_l14;
                gm_l13 = t49;
            }
            uint32_t t50 = gm_l13;
            uint8_t t51 = (t44 <= t50);
            F.ret = t51;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            {
                void * t52 = gm_l3;
                gm_t88rcucg1b7uk t53 = gm_l1;
                gm_f_kind_jcnt4hm((void *)&gm_l15, t52, GM_CONV(gm_csguankko4lmhd, t53));
            }
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)3ULL));
            if (!t55) {
                goto gm_lb4;
            }
            uint16_t t56 = GM_LD(uint16_t, (((uint8_t *)&gm_l15) + 8));
            gm_l7 = t56;
            {
                void * t57 = gm_l3;
                gm_t88rcucg1b7uk t58 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l16, t57, GM_CONV(gm_csguankko4lmhd, t58));
            }
            uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)3ULL));
            if (!t60) {
                goto gm_lb4;
            }
            uint16_t t61 = GM_LD(uint16_t, (((uint8_t *)&gm_l16) + 8));
            gm_l8 = t61;
            uint16_t t62 = gm_l8;
            uint16_t t63 = gm_l7;
            uint8_t t64 = (t62 > t63);
            F.ret = t64;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            void * t65 = gm_l3;
            gm_t88rcucg1b7uk t66 = gm_l1;
            uint8_t t67 = gm_f_is_integer_8d4f9ek(t65, GM_CONV(gm_csguankko4lmhd, t66));
            if (!t67) {
                goto gm_lb6;
            }
            void * t68 = gm_l3;
            gm_t88rcucg1b7uk t69 = gm_l2;
            uint8_t t70 = gm_f_is_integer_8d4f9ek(t68, GM_CONV(gm_csguankko4lmhd, t69));
            if (!t70) {
                goto gm_lb6;
            }
            void * t71 = gm_l3;
            gm_t88rcucg1b7uk t72 = gm_l1;
            gm_tf38rotgtqq79 t73 = gm_f_int_range_jdeefnh(t71, GM_CONV(gm_csguankko4lmhd, t72));
            gm_l17 = t73;
            uint8_t t74 = (uint8_t)((((uint8_t *)&gm_l17))[12] != 0);
            if (t74) {
                gm_tba3spc7ecv13 t75 = GM_LD(gm_tba3spc7ecv13, ((uint8_t *)&gm_l17));
                gm_l9 = t75;
            } else {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            void * t76 = gm_l3;
            gm_t88rcucg1b7uk t77 = gm_l2;
            gm_tf38rotgtqq79 t78 = gm_f_int_range_jdeefnh(t76, GM_CONV(gm_csguankko4lmhd, t77));
            gm_l18 = t78;
            uint8_t t79 = (uint8_t)((((uint8_t *)&gm_l18))[12] != 0);
            if (t79) {
                gm_tba3spc7ecv13 t80 = GM_LD(gm_tba3spc7ecv13, ((uint8_t *)&gm_l18));
                gm_l10 = t80;
            } else {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            uint8_t t81 = GM_LD(uint8_t, ((uint8_t *)&gm_l9));
            uint8_t t82 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
            uint8_t t83 = ((t81 == t82));
            if (t83) {
                uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)&gm_l10) + 4));
                uint32_t t85 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 8));
                uint8_t t86 = (t84 >= t85);
                F.ret = t86;
                goto gm_fret;
            }
            {
                {
                    uint8_t t87 = GM_LD(uint8_t, ((uint8_t *)&gm_l9));
                    uint8_t t88 = (uint8_t)!t87;
                    if (!t88) {
                        goto gm_lb8;
                    }
                    uint8_t t89 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
                    if (!t89) {
                        goto gm_lb8;
                    }
                    uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)&gm_l10) + 4));
                    uint32_t t91 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t92 = (t90 > t91);
                    F.ret = t92;
                    goto gm_fret;
                }
gm_lb8:;
            }
gm_lb7:;
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb6:;
    }
gm_lb5:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_note_char_u3pd81h(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_note_char_u3pd81h F;
    void * gm_l0; /* cx */
    void * gm_l1; /* lit */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 174u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        {
            void * t4 = gm_l1;
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)t4) + 60));
            if (!t5) {
                goto gm_lb2;
            }
            {
                void * t6 = gm_l1;
                gm_tbil905j7kv47 t7 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)t6));
                gm_tbil905j7kv47 t8;
                gm_f_from_u64_ud13q5v((void *)&t8, (void *)NULL, cx, NULL, ((uint64_t)128ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                int32_t t9 = gm_f_cmp_i1knrgu(&t7, &t8);
                uint8_t t10 = (t9 >= ((int32_t)0LL));
                if (!t10) {
                    goto gm_lb2;
                }
            }
            void * t11 = gm_l0;
            void * t12 = (void *)(((uint8_t *)t11) + 616);
            gm_tl874t2atnlh3 t13 = gm_l2;
            gm_b0_1 t14 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t12, t13);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_note_char_u3pd81h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_note_char_u3pd81h F;
    void * gm_l0; /* cx */
    void * gm_l1; /* lit */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 174u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        {
            void * t4 = gm_l1;
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)t4) + 60));
            if (!t5) {
                goto gm_lb2;
            }
            {
                void * t6 = gm_l1;
                gm_tbil905j7kv47 t7 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)t6));
                gm_tbil905j7kv47 t8;
                gm_f_from_u64_ud13q5v_sso7d0d((void *)&t8, (void *)NULL, cx, NULL, ((uint64_t)128ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                int32_t t9 = gm_f_cmp_i1knrgu(&t7, &t8);
                uint8_t t10 = (t9 >= ((int32_t)0LL));
                if (!t10) {
                    goto gm_lb2;
                }
            }
            void * t11 = gm_l0;
            void * t12 = (void *)(((uint8_t *)t11) + 616);
            gm_tl874t2atnlh3 t13 = gm_l2;
            gm_b0_1 t14 = gm_f_push_0mk7udh_sso7d0d((void *)NULL, cx, NULL, t12, t13);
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
inline __attribute__((aligned(4))) uint8_t gm_f_numeric_v4pf9o5(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_numeric_v4pf9o5 F;
    gm_t88rcucg1b7uk gm_l0; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 93u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    gm_tlehlk3mrhb8h gm_l3;
    void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_check_obligation_ss66lhk *)((&F.h)->up))->l2));
    gm_t88rcucg1b7uk t6 = gm_l0;
    uint8_t t7 = gm_f_is_integer_8d4f9ek(t5, GM_CONV(gm_csguankko4lmhd, t6));
    if (t7) {
        gm_l1 = ((uint8_t)1);
    } else {
        void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_check_obligation_ss66lhk *)((&F.h)->up))->l2));
        gm_t88rcucg1b7uk t9 = gm_l0;
        gm_f_kind_jcnt4hm((void *)&gm_l3, t8, GM_CONV(gm_csguankko4lmhd, t9));
        {
            {
                uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                uint8_t t11 = (uint8_t)(t10 == ((uint8_t)3ULL));
                if (!t11) {
                    goto gm_lb2;
                }
                gm_l2 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l2 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 65, 66);
        }
gm_lb1:;
        uint8_t t12 = gm_l2;
        gm_l1 = t12;
    }
    uint8_t t13 = gm_l1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_h9ikvs5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_settle_h9ikvs5 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* at */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_thsh8t5u55gps gm_l5; /* p */
    gm_t88rcucg1b7uk gm_l8; /* core */
    GM_STACK_CHECK(&F, 556u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l9;
    gm_tlehlk3mrhb8h gm_l10;
    uint8_t gm_l11;
    gm_t9qkh0rsooc8d gm_l12;
    void * t13 = gm_l0;
    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t13) + 496));
    gm_l3 = t14;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l4;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t21 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l5), (((uint8_t *)t19) + (uintptr_t)t21 * 20), 20);
                        }
                        void * t22 = gm_l0;
                        void * t23 = (void *)(((uint8_t *)t22) + 440);
                        void * t24 = gm_l0;
                        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 384));
                        gm_t88rcucg1b7uk t26 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l5));
                        gm_t88rcucg1b7uk t27 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t23, t25, t26);
                        if (gm_unw.kind) {
                            goto gm_ll15;
                        }
                        F.l6 = t27;
                        {
                            void * t28 = gm_l0;
                            void * t29 = GM_LD(void *, (((uint8_t *)t28) + 384));
                            void * t30 = (void *)(((uint8_t *)t29) + 8);
                            gm_t88rcucg1b7uk t31 = F.l6;
                            gm_f_kind_jcnt4hm((void *)&gm_l10, t30, GM_CONV(gm_csguankko4lmhd, t31));
                        }
                        {
                            {
                                uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                                uint8_t t33 = (uint8_t)(t32 == ((uint8_t)24ULL));
                                if (!t33) {
                                    goto gm_lb7;
                                }
                                gm_l9 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l9 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 38, 12);
                        }
gm_lb6:;
                        uint8_t t34 = gm_l9;
                        if (t34) {
                            goto gm_lb3;
                        }
                        F.l7 = ((uint8_t)0);
                        void * t35 = gm_l0;
                        void * t36 = GM_LD(void *, (((uint8_t *)t35) + 384));
                        void * t37 = gm_l0;
                        void * t38 = (void *)(((uint8_t *)t37) + 440);
                        void * t39 = gm_l0;
                        void * t40 = GM_LD(void *, (((uint8_t *)t39) + 384));
                        gm_t88rcucg1b7uk t41 = gm_l1;
                        gm_t88rcucg1b7uk t42 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t38, t40, t41);
                        if (gm_unw.kind) {
                            goto gm_ll15;
                        }
                        gm_closure t43 = ((gm_closure){(void *)gm_f_fn_020eo6n, (void *)&F.h, cx});
                        gm_f_walk_v858co7(t36, GM_CONV(gm_csguankko4lmhd, t42), t43);
                        if (gm_unw.kind) {
                            goto gm_ll15;
                        }
                        uint8_t t44 = F.l7;
                        if (t44) {
                            void * t45 = gm_l0;
                            void * t46 = GM_LD(void *, (((uint8_t *)t45) + 384));
                            void * t47 = (void *)(((uint8_t *)t46) + 8);
                            gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 4));
                            gm_t88rcucg1b7uk t49 = GM_CONV(gm_t88rcucg1b7uk, gm_f_literal_core_ii46ie6(t47, GM_CONV(gm_csguankko4lmhd, t48)));
                            gm_l8 = t49;
                            void * t50 = gm_l0;
                            void * t51 = (void *)(((uint8_t *)t50) + 440);
                            void * t52 = gm_l0;
                            void * t53 = GM_LD(void *, (((uint8_t *)t52) + 384));
                            void * t54 = (void *)(((uint8_t *)t53) + 8);
                            gm_t88rcucg1b7uk t55 = F.l6;
                            gm_t88rcucg1b7uk t56 = gm_l8;
                            gm_t9qkh0rsooc8d t57 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t51, t54, t55, t56);
                            if (gm_unw.kind) {
                                goto gm_ll15;
                            }
                            gm_l12 = t57;
                            {
                                {
                                    uint8_t t58 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                                    if (t58) {
                                        goto gm_lb10;
                                    }
                                    gm_l11 = ((uint8_t)1);
                                    goto gm_lb9;
                                }
gm_lb10:;
                                {
                                    gm_l11 = ((uint8_t)0);
                                    goto gm_lb9;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 45, 16);
                            }
gm_lb9:;
                            uint8_t t59 = gm_l11;
                            if (t59) {
                                void * t60 = gm_l0;
                                void * t61 = (void *)(((uint8_t *)t60) + 440);
                                void * t62 = gm_l0;
                                void * t63 = GM_LD(void *, (((uint8_t *)t62) + 384));
                                void * t64 = (void *)(((uint8_t *)t63) + 8);
                                gm_t88rcucg1b7uk t65 = F.l6;
                                gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 4));
                                gm_t9qkh0rsooc8d t67 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t61, t64, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_ll15;
                                }
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 36, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t68 = gm_l4;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t69;
        }
    }
    goto gm_ls70;
gm_ll15:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls70:;
gm_lb1:;
    void * t71 = gm_l0;
    void * t72 = (void *)(((uint8_t *)t71) + 440);
    void * t73 = gm_l0;
    void * t74 = GM_LD(void *, (((uint8_t *)t73) + 384));
    gm_t88rcucg1b7uk t75 = gm_l1;
    gm_tl874t2atnlh3 t76 = gm_l2;
    gm_t88rcucg1b7uk t77 = gm_f_settle_vars_vpp9ov6((void *)NULL, cx, NULL, t72, t74, t75, t76);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t77;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_h9ikvs5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_settle_h9ikvs5 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* at */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_thsh8t5u55gps gm_l5; /* p */
    gm_t88rcucg1b7uk gm_l8; /* core */
    GM_STACK_CHECK(&F, 556u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l9;
    gm_tlehlk3mrhb8h gm_l10;
    uint8_t gm_l11;
    gm_t9qkh0rsooc8d gm_l12;
    void * t13 = gm_l0;
    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t13) + 496));
    gm_l3 = t14;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l4;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t21 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l5), (((uint8_t *)t19) + (uintptr_t)t21 * 20), 20);
                        }
                        void * t22 = gm_l0;
                        void * t23 = (void *)(((uint8_t *)t22) + 440);
                        void * t24 = gm_l0;
                        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 384));
                        gm_t88rcucg1b7uk t26 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l5));
                        gm_t88rcucg1b7uk t27 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t23, t25, t26);
                        if (gm_unw.kind) {
                            goto gm_ll15;
                        }
                        F.l6 = t27;
                        {
                            void * t28 = gm_l0;
                            void * t29 = GM_LD(void *, (((uint8_t *)t28) + 384));
                            void * t30 = (void *)(((uint8_t *)t29) + 8);
                            gm_t88rcucg1b7uk t31 = F.l6;
                            gm_f_kind_jcnt4hm((void *)&gm_l10, t30, GM_CONV(gm_csguankko4lmhd, t31));
                        }
                        {
                            {
                                uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                                uint8_t t33 = (uint8_t)(t32 == ((uint8_t)24ULL));
                                if (!t33) {
                                    goto gm_lb7;
                                }
                                gm_l9 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l9 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 38, 12);
                        }
gm_lb6:;
                        uint8_t t34 = gm_l9;
                        if (t34) {
                            goto gm_lb3;
                        }
                        F.l7 = ((uint8_t)0);
                        void * t35 = gm_l0;
                        void * t36 = GM_LD(void *, (((uint8_t *)t35) + 384));
                        void * t37 = gm_l0;
                        void * t38 = (void *)(((uint8_t *)t37) + 440);
                        void * t39 = gm_l0;
                        void * t40 = GM_LD(void *, (((uint8_t *)t39) + 384));
                        gm_t88rcucg1b7uk t41 = gm_l1;
                        gm_t88rcucg1b7uk t42 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t38, t40, t41);
                        if (gm_unw.kind) {
                            goto gm_ll15;
                        }
                        gm_closure t43 = ((gm_closure){(void *)gm_f_fn_020eo6n, (void *)&F.h, cx});
                        gm_f_walk_v858co7(t36, GM_CONV(gm_csguankko4lmhd, t42), t43);
                        if (gm_unw.kind) {
                            goto gm_ll15;
                        }
                        uint8_t t44 = F.l7;
                        if (t44) {
                            void * t45 = gm_l0;
                            void * t46 = GM_LD(void *, (((uint8_t *)t45) + 384));
                            void * t47 = (void *)(((uint8_t *)t46) + 8);
                            gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 4));
                            gm_t88rcucg1b7uk t49 = GM_CONV(gm_t88rcucg1b7uk, gm_f_literal_core_ii46ie6(t47, GM_CONV(gm_csguankko4lmhd, t48)));
                            gm_l8 = t49;
                            void * t50 = gm_l0;
                            void * t51 = (void *)(((uint8_t *)t50) + 440);
                            void * t52 = gm_l0;
                            void * t53 = GM_LD(void *, (((uint8_t *)t52) + 384));
                            void * t54 = (void *)(((uint8_t *)t53) + 8);
                            gm_t88rcucg1b7uk t55 = F.l6;
                            gm_t88rcucg1b7uk t56 = gm_l8;
                            gm_t9qkh0rsooc8d t57 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t51, t54, t55, t56);
                            if (gm_unw.kind) {
                                goto gm_ll15;
                            }
                            gm_l12 = t57;
                            {
                                {
                                    uint8_t t58 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                                    if (t58) {
                                        goto gm_lb10;
                                    }
                                    gm_l11 = ((uint8_t)1);
                                    goto gm_lb9;
                                }
gm_lb10:;
                                {
                                    gm_l11 = ((uint8_t)0);
                                    goto gm_lb9;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 45, 16);
                            }
gm_lb9:;
                            uint8_t t59 = gm_l11;
                            if (t59) {
                                void * t60 = gm_l0;
                                void * t61 = (void *)(((uint8_t *)t60) + 440);
                                void * t62 = gm_l0;
                                void * t63 = GM_LD(void *, (((uint8_t *)t62) + 384));
                                void * t64 = (void *)(((uint8_t *)t63) + 8);
                                gm_t88rcucg1b7uk t65 = F.l6;
                                gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 4));
                                gm_t9qkh0rsooc8d t67 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t61, t64, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_ll15;
                                }
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcseljft758gtd, 36, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t68 = gm_l4;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t69;
        }
    }
    goto gm_ls70;
gm_ll15:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls70:;
gm_lb1:;
    void * t71 = gm_l0;
    void * t72 = (void *)(((uint8_t *)t71) + 440);
    void * t73 = gm_l0;
    void * t74 = GM_LD(void *, (((uint8_t *)t73) + 384));
    gm_t88rcucg1b7uk t75 = gm_l1;
    gm_tl874t2atnlh3 t76 = gm_l2;
    gm_t88rcucg1b7uk t77 = gm_f_settle_vars_vpp9ov6_sso7d0d((void *)NULL, cx, NULL, t72, t74, t75, t76);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t77;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_rat_1s624db(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_rat_1s624db_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
