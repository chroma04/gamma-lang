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
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_10_t;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint16_t f0; } gm_tu0pangbbaeec;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; uint64_t f2; } gm_tuglhjjmj2g58;
typedef struct gm_csa3m9feqhg846 { uint64_t f0; gm_csguankko4lmhd f1; uint64_t f2; } gm_csa3m9feqhg846;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; uint64_t f4; } gm_t0j6181meiu4s;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; uint64_t f3; gm_b16_8 f4; } gm_t89vrq05jgle5;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; } gm_tftksr4op114e;
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; } gm_tgbgti82mf879;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; gm_b16_8 f6; } gm_th2d9c7aju8hp;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; } gm_tif3elqk01bdl;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; gm_b16_8 f3; uint64_t f4; gm_b16_8 f5; uint64_t f6; } gm_tihdgvqlhqk2h;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; uint64_t f2; } gm_tismvprs8r13f;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; uint64_t f5; } gm_tjftu5su6fh8e;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; uint64_t f6; gm_b16_8 f7; uint64_t f8; } gm_tl909o4qcusmv;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; gm_b16_8 f3; uint64_t f4; gm_b16_8 f5; gm_b16_8 f6; uint64_t f7; } gm_tluq8v6le4934;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; gm_b16_8 f3; } gm_tmr5oep1578tb;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_t88rcucg1b7uk a[1]; } gm_tnqk2qt7j42o9;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; uint64_t f3; uint64_t f4; uint64_t f5; } gm_tojgkug7b9arn;
typedef struct { gm_b16_8 a[1]; } gm_tpmdr2hmdhsqr;
typedef struct { gm_tuglhjjmj2g58 f0; uint8_t f1; uint8_t pe[7]; } gm_tqcc6dmlne11b;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; uint64_t f3; gm_b16_8 f4; gm_b16_8 f5; } gm_ttq7m9ctqad93;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; uint64_t f3; } gm_tttl9nsdo1iu6;
_Static_assert(sizeof(gm_tu0pangbbaeec) == 2 && _Alignof(gm_tu0pangbbaeec) == 2 && offsetof(gm_tu0pangbbaeec, f0) == 0, "layout of `(u16,)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
_Static_assert(sizeof(gm_tuglhjjmj2g58) == 16 && _Alignof(gm_tuglhjjmj2g58) == 8 && offsetof(gm_tuglhjjmj2g58, f0) == 0 && offsetof(gm_tuglhjjmj2g58, f1) == 4 && offsetof(gm_tuglhjjmj2g58, f2) == 8, "layout of `(signed: bool, bits: u32, storage: u64)`");
typedef struct { gm_b16_8 f0; uint16_t f1; uint8_t pe[6]; } gm_tvaas22dl64e0;
_Static_assert(sizeof(gm_csa3m9feqhg846) == 24 && _Alignof(gm_csa3m9feqhg846) == 8 && offsetof(gm_csa3m9feqhg846, f0) == 0 && offsetof(gm_csa3m9feqhg846, f1) == 8 && offsetof(gm_csa3m9feqhg846, f2) == 16, "layout of `VecParts`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0j6181meiu4s) == 72 && _Alignof(gm_t0j6181meiu4s) == 8 && offsetof(gm_t0j6181meiu4s, f0) == 0 && offsetof(gm_t0j6181meiu4s, f1) == 16 && offsetof(gm_t0j6181meiu4s, f2) == 32 && offsetof(gm_t0j6181meiu4s, f3) == 48 && offsetof(gm_t0j6181meiu4s, f4) == 64, "layout of `(string, string, string, string, usize)`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_b16_8 v1; } f1; } gm_t5o0tpv5jka2l;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t89vrq05jgle5) == 72 && _Alignof(gm_t89vrq05jgle5) == 8 && offsetof(gm_t89vrq05jgle5, f0) == 0 && offsetof(gm_t89vrq05jgle5, f1) == 16 && offsetof(gm_t89vrq05jgle5, f2) == 32 && offsetof(gm_t89vrq05jgle5, f3) == 48 && offsetof(gm_t89vrq05jgle5, f4) == 56, "layout of `(string, string, string, u64, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_tlcm4lvu3g1a8 f0; uint8_t f1; uint8_t pe[7]; } gm_tb7u19loo3j87;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tftksr4op114e) == 40 && _Alignof(gm_tftksr4op114e) == 8 && offsetof(gm_tftksr4op114e, f0) == 0 && offsetof(gm_tftksr4op114e, f1) == 16 && offsetof(gm_tftksr4op114e, f2) == 32, "layout of `(string, string, usize)`");
_Static_assert(sizeof(gm_tgbgti82mf879) == 32 && _Alignof(gm_tgbgti82mf879) == 8 && offsetof(gm_tgbgti82mf879, f0) == 0 && offsetof(gm_tgbgti82mf879, f1) == 16 && offsetof(gm_tgbgti82mf879, f2) == 24, "layout of `PayloadUnion`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2d9c7aju8hp) == 112 && _Alignof(gm_th2d9c7aju8hp) == 8 && offsetof(gm_th2d9c7aju8hp, f0) == 0 && offsetof(gm_th2d9c7aju8hp, f1) == 16 && offsetof(gm_th2d9c7aju8hp, f2) == 32 && offsetof(gm_th2d9c7aju8hp, f3) == 48 && offsetof(gm_th2d9c7aju8hp, f4) == 64 && offsetof(gm_th2d9c7aju8hp, f5) == 80 && offsetof(gm_th2d9c7aju8hp, f6) == 96, "layout of `(string, string, string, string, string, string, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tif3elqk01bdl) == 96 && _Alignof(gm_tif3elqk01bdl) == 8 && offsetof(gm_tif3elqk01bdl, f0) == 0 && offsetof(gm_tif3elqk01bdl, f1) == 16 && offsetof(gm_tif3elqk01bdl, f2) == 32 && offsetof(gm_tif3elqk01bdl, f3) == 48 && offsetof(gm_tif3elqk01bdl, f4) == 64 && offsetof(gm_tif3elqk01bdl, f5) == 80, "layout of `(string, string, string, string, string, string)`");
_Static_assert(sizeof(gm_tihdgvqlhqk2h) == 72 && _Alignof(gm_tihdgvqlhqk2h) == 8 && offsetof(gm_tihdgvqlhqk2h, f0) == 0 && offsetof(gm_tihdgvqlhqk2h, f1) == 8 && offsetof(gm_tihdgvqlhqk2h, f2) == 16 && offsetof(gm_tihdgvqlhqk2h, f3) == 24 && offsetof(gm_tihdgvqlhqk2h, f4) == 40 && offsetof(gm_tihdgvqlhqk2h, f5) == 48 && offsetof(gm_tihdgvqlhqk2h, f6) == 64, "layout of `(u64, u64, u64, string, u64, string, u64)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tismvprs8r13f) == 24 && _Alignof(gm_tismvprs8r13f) == 8 && offsetof(gm_tismvprs8r13f, f0) == 0 && offsetof(gm_tismvprs8r13f, f1) == 8 && offsetof(gm_tismvprs8r13f, f2) == 16, "layout of `VecParts`");
_Static_assert(sizeof(gm_tjftu5su6fh8e) == 88 && _Alignof(gm_tjftu5su6fh8e) == 8 && offsetof(gm_tjftu5su6fh8e, f0) == 0 && offsetof(gm_tjftu5su6fh8e, f1) == 16 && offsetof(gm_tjftu5su6fh8e, f2) == 32 && offsetof(gm_tjftu5su6fh8e, f3) == 48 && offsetof(gm_tjftu5su6fh8e, f4) == 64 && offsetof(gm_tjftu5su6fh8e, f5) == 80, "layout of `(string, string, string, string, string, u64)`");
_Static_assert(sizeof(gm_tl909o4qcusmv) == 120 && _Alignof(gm_tl909o4qcusmv) == 8 && offsetof(gm_tl909o4qcusmv, f0) == 0 && offsetof(gm_tl909o4qcusmv, f1) == 16 && offsetof(gm_tl909o4qcusmv, f2) == 32 && offsetof(gm_tl909o4qcusmv, f3) == 40 && offsetof(gm_tl909o4qcusmv, f4) == 56 && offsetof(gm_tl909o4qcusmv, f5) == 72 && offsetof(gm_tl909o4qcusmv, f6) == 88 && offsetof(gm_tl909o4qcusmv, f7) == 96 && offsetof(gm_tl909o4qcusmv, f8) == 112, "layout of `([]u8, []u8, u64, []u8, []u8, []u8, u64, []u8, u64)`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tluq8v6le4934) == 104 && _Alignof(gm_tluq8v6le4934) == 8 && offsetof(gm_tluq8v6le4934, f0) == 0 && offsetof(gm_tluq8v6le4934, f1) == 16 && offsetof(gm_tluq8v6le4934, f2) == 24 && offsetof(gm_tluq8v6le4934, f3) == 40 && offsetof(gm_tluq8v6le4934, f4) == 56 && offsetof(gm_tluq8v6le4934, f5) == 64 && offsetof(gm_tluq8v6le4934, f6) == 80 && offsetof(gm_tluq8v6le4934, f7) == 96, "layout of `(string, u64, string, string, u64, string, string, u64)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tmr5oep1578tb) == 56 && _Alignof(gm_tmr5oep1578tb) == 8 && offsetof(gm_tmr5oep1578tb, f0) == 0 && offsetof(gm_tmr5oep1578tb, f1) == 16 && offsetof(gm_tmr5oep1578tb, f2) == 32 && offsetof(gm_tmr5oep1578tb, f3) == 40, "layout of `(string, []u8, usize, []u8)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tnqk2qt7j42o9) == 4 && _Alignof(gm_tnqk2qt7j42o9) == 4 && offsetof(gm_tnqk2qt7j42o9, a) == 0, "layout of `[1]Ty`");
_Static_assert(sizeof(gm_tojgkug7b9arn) == 64 && _Alignof(gm_tojgkug7b9arn) == 8 && offsetof(gm_tojgkug7b9arn, f0) == 0 && offsetof(gm_tojgkug7b9arn, f1) == 16 && offsetof(gm_tojgkug7b9arn, f2) == 24 && offsetof(gm_tojgkug7b9arn, f3) == 40 && offsetof(gm_tojgkug7b9arn, f4) == 48 && offsetof(gm_tojgkug7b9arn, f5) == 56, "layout of `(string, u64, string, u64, u64, u64)`");
_Static_assert(sizeof(gm_tpmdr2hmdhsqr) == 16 && _Alignof(gm_tpmdr2hmdhsqr) == 8 && offsetof(gm_tpmdr2hmdhsqr, a) == 0, "layout of `[1]string`");
_Static_assert(sizeof(gm_tqcc6dmlne11b) == 24 && _Alignof(gm_tqcc6dmlne11b) == 8 && offsetof(gm_tqcc6dmlne11b, f0) == 0 && offsetof(gm_tqcc6dmlne11b, f1) == 16, "layout of `?IntInfo`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ttq7m9ctqad93) == 80 && _Alignof(gm_ttq7m9ctqad93) == 8 && offsetof(gm_ttq7m9ctqad93, f0) == 0 && offsetof(gm_ttq7m9ctqad93, f1) == 16 && offsetof(gm_ttq7m9ctqad93, f2) == 24 && offsetof(gm_ttq7m9ctqad93, f3) == 40 && offsetof(gm_ttq7m9ctqad93, f4) == 48 && offsetof(gm_ttq7m9ctqad93, f5) == 64, "layout of `(string, u64, string, u64, string, string)`");
_Static_assert(sizeof(gm_tttl9nsdo1iu6) == 56 && _Alignof(gm_tttl9nsdo1iu6) == 8 && offsetof(gm_tttl9nsdo1iu6, f0) == 0 && offsetof(gm_tttl9nsdo1iu6, f1) == 16 && offsetof(gm_tttl9nsdo1iu6, f2) == 32 && offsetof(gm_tttl9nsdo1iu6, f3) == 48, "layout of `(string, string, string, u64)`");
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
_Static_assert(sizeof(gm_tvaas22dl64e0) == 24 && _Alignof(gm_tvaas22dl64e0) == 8 && offsetof(gm_tvaas22dl64e0, f0) == 0 && offsetof(gm_tvaas22dl64e0, f1) == 16, "layout of `(string, u16)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t5o0tpv5jka2l) == 40 && _Alignof(gm_t5o0tpv5jka2l) == 8 && offsetof(gm_t5o0tpv5jka2l, f0) == 0 && offsetof(gm_t5o0tpv5jka2l, f1) == 8, "layout of `Unsup!string`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tb7u19loo3j87) == 24 && _Alignof(gm_tb7u19loo3j87) == 8 && offsetof(gm_tb7u19loo3j87, f0) == 0 && offsetof(gm_tb7u19loo3j87, f1) == 16, "layout of `?(len: u64, elem: Ty)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { gm_tlehlk3mrhb8h f0; gm_tlehlk3mrhb8h f1; } gm_tgepqu6jc57fg;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tgepqu6jc57fg) == 112 && _Alignof(gm_tgepqu6jc57fg) == 8 && offsetof(gm_tgepqu6jc57fg, f0) == 0 && offsetof(gm_tgepqu6jc57fg, f1) == 56, "layout of `(TyKind, TyKind)`");
struct gm_fr_bool_ty_kotvo8t {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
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
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_1cph3fd {
    gm_frame h;
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_fn_51u60jn {
    gm_frame h;
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_fn_7mvr54f {
    gm_frame h;
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_fn_aoinssl {
    gm_frame h;
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_fn_sn054ru {
    gm_frame h;
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_format_0gjpujh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_0gv6kss {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_12uv53h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_1amnh72 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_1mojd22 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_1pvcbbg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_21ahlbb {
    gm_frame h;
    gm_tif3elqk01bdl l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_27c89bp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_27m4ui1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_33tbt53 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_368205k {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3tnvb6a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_48m8fhm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4f5imdp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_61d2klb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7b3i5pt {
    gm_frame h;
    gm_tttl9nsdo1iu6 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_7lru3c2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_a7sbp9c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_adcs7to {
    gm_frame h;
    gm_tif3elqk01bdl l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_apgk46s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bl6h49l {
    gm_frame h;
    gm_tftksr4op114e l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_c0h6o29 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_cjnp8ds {
    gm_frame h;
    gm_tjftu5su6fh8e l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_dlemvkb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_eenp7hj {
    gm_frame h;
    gm_tftksr4op114e l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_eqjcikj {
    gm_frame h;
    gm_tud7oovfvnf43 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_f89fec3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h9otq43 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hcca65h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hjgrmth {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_iqjnutf {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_jo1gjr5 {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_kknqfnf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l0pq86n {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_l240hlh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l9df9v3 {
    gm_frame h;
    gm_th2d9c7aju8hp l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_lqnh3lt {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_lrf035r {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mdl3qib {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mdlbfc1 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_mnm0p9v {
    gm_frame h;
    gm_tttl9nsdo1iu6 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_n752vgl {
    gm_frame h;
    gm_tftksr4op114e l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_nhrpa25 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_njau13r {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_onjutb3 {
    gm_frame h;
    gm_tftksr4op114e l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_pkrd613 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_s4jotpe {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_s8juhic {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_sojmgl9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_t4gbkjg {
    gm_frame h;
    gm_tftksr4op114e l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_fresh_5kokjmg {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_is_float_gthejtb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_integer_eo6jkc5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_vector_builtin_njc3mga {
    gm_frame h;
    uint8_t ret;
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
struct gm_fr_linef_09tg3dl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_4bjepb3 {
    gm_frame h;
    gm_tif3elqk01bdl l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_4ht2lgi {
    gm_frame h;
    gm_tftksr4op114e l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_4sil7dp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_5476lg2 {
    gm_frame h;
    gm_tud7oovfvnf43 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_6cjbh5j {
    gm_frame h;
    gm_tftksr4op114e l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_6mfrmej {
    gm_frame h;
    gm_tmr5oep1578tb l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_6mvte4k {
    gm_frame h;
    gm_tihdgvqlhqk2h l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_6qtppba {
    gm_frame h;
    gm_tud7oovfvnf43 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_7852ibf {
    gm_frame h;
    gm_tftksr4op114e l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_7cnqmuh {
    gm_frame h;
    gm_tttl9nsdo1iu6 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_7e7j1ug {
    gm_frame h;
    gm_ttq7m9ctqad93 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_9cio9p4 {
    gm_frame h;
    gm_t0uuhaljsf410 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_ar0alse {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_bav9cte {
    gm_frame h;
    gm_tojgkug7b9arn l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_bq6igl9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_c0cfb71 {
    gm_frame h;
    gm_tif3elqk01bdl l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_cm3knm8 {
    gm_frame h;
    gm_tl909o4qcusmv l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_di76emp {
    gm_frame h;
    gm_tud7oovfvnf43 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_dol7o96 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_feiss5p {
    gm_frame h;
    gm_t89vrq05jgle5 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_gjfdarm {
    gm_frame h;
    gm_tmr5oep1578tb l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_hs6cbi8 {
    gm_frame h;
    gm_t0uuhaljsf410 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_i5pgj4l {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_k9acvu1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_ki2goma {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_mcgh0ca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_o569kms {
    gm_frame h;
    gm_t89vrq05jgle5 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_objd1bd {
    gm_frame h;
    gm_t0j6181meiu4s l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_ou0dv81 {
    gm_frame h;
    gm_t89vrq05jgle5 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_qno93os {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_redb2sl {
    gm_frame h;
    gm_tluq8v6le4934 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_rnj05jo {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_sk93pav {
    gm_frame h;
    gm_th2d9c7aju8hp l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_ssnaj62 {
    gm_frame h;
    gm_tud7oovfvnf43 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_uu8i6ue {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_ptr_bytes_eocneng {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_push_3ef746b {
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
struct gm_fr_safe_slice_len_tr8o01v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_slice_len_a3383br {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_slice_ptr_hojfgr5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_8ekedsl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_unit_ty_vgceilu {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_usize_ty_9mijhtc {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_vec_blend_2oerv54 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vec_compare_mask_1e833o5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vec_compare_vrcged3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vec_convert_94b6r5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vec_fill_r7ltf42 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vec_lane_at_i7st991 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vec_lane_bytes_c5pmsp6 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_vec_lane_loop_a3gvooh {
    gm_frame h;
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_vec_lane_map_3r4ppcn {
    gm_frame h;
    void * l0; /* fg */
    gm_tl874t2atnlh3 l1; /* span */
    gm_tismvprs8r13f l6; /* from */
    gm_t88rcucg1b7uk l7; /* to */
    gm_trqfvmjtt4sij l11; /* lanes */
    gm_b16_8 l15; /* px */
    gm_t15hmfia7l7vj l16; /* scalar */
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_vec_load_8m1nglt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vec_load_store_ng9gfpc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vec_mask_bits_bkr7u90 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* parts */
    gm_b16_8 ret;
};
struct gm_fr_vec_mask_first_8ffgm7f {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vec_mask_test_9mgimk6 {
    gm_frame h;
    gm_trqfvmjtt4sij l12; /* words */
    gm_trqfvmjtt4sij l16; /* counts */
    gm_b16_8 ret;
};
struct gm_fr_vec_minmax_abs_4le8bpj {
    gm_frame h;
    void * l0; /* fg */
    gm_t15hmfia7l7vj l3; /* op */
    gm_t88rcucg1b7uk l7; /* lane */
    uint64_t l8; /* bytes */
    gm_b16_8 l12; /* pa */
    gm_th2lqbo77pvsc l13; /* pb */
    gm_b16_8 l15; /* loc */
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_vec_parts_srl0rr9 {
    gm_frame h;
    gm_tismvprs8r13f ret;
};
struct gm_fr_vec_reduce_m5gdqn2 {
    gm_frame h;
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_vec_select_3f37tvf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vec_shuffle_j6jmffl {
    gm_frame h;
    gm_trqfvmjtt4sij l9; /* idx */
    gm_b16_8 ret;
};
struct gm_fr_vec_store_6d0dm94 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vec_swizzle_i6k84he {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vec_ty_adod8ur {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vector_binary_value_u702bne {
    gm_frame h;
    void * l0; /* fg */
    gm_tl874t2atnlh3 l1; /* span */
    gm_ts6oqppjh0ba3 l3; /* op */
    gm_b16_8 l5; /* b */
    gm_t88rcucg1b7uk l8; /* lane */
    uint64_t l9; /* bytes */
    gm_b16_8 l15; /* pa */
    gm_b16_8 l16; /* pa */
    gm_b16_8 l17; /* pb */
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_vector_builtin_values_cm12ee6 {
    gm_frame h;
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_vector_unary_value_o07noaa {
    gm_frame h;
    void * l0; /* fg */
    gm_tl874t2atnlh3 l1; /* span */
    gm_t88rcucg1b7uk l7; /* lane */
    uint64_t l8; /* bytes */
    gm_b16_8 l9; /* pv */
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_whole_adt2rgo {
    gm_frame h;
    gm_tftksr4op114e ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq543nn6o0a0(const uint8_t *a, const uint8_t *b);
inline bool gm_eq619isgabh7(const uint8_t *a, const uint8_t *b);
inline bool gm_eq7s86lfdeb4(const uint8_t *a, const uint8_t *b);
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b);
inline bool gm_eq988v99hgkn(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9hsqticlv5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqau1qc90fpr(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb2nno7n67r(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb2ul45tidi(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbjg8ftnf4m(const uint8_t *a, const uint8_t *b);
inline bool gm_eqc1q882lsb0(const uint8_t *a, const uint8_t *b);
inline bool gm_eqd5a8dm2ae7(const uint8_t *a, const uint8_t *b);
inline bool gm_eqeaqdnib092(const uint8_t *a, const uint8_t *b);
inline bool gm_eqfavatugqhv(const uint8_t *a, const uint8_t *b);
inline bool gm_eqfji27tihfo(const uint8_t *a, const uint8_t *b);
inline bool gm_eqhtsd4g094s(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjhn9ltvdau(const uint8_t *a, const uint8_t *b);
inline bool gm_eqk8j2lmau4l(const uint8_t *a, const uint8_t *b);
inline bool gm_eqlodtaomf24(const uint8_t *a, const uint8_t *b);
inline bool gm_eqmo5dsr34ei(const uint8_t *a, const uint8_t *b);
inline bool gm_eqnnl2fgb0uf(const uint8_t *a, const uint8_t *b);
inline bool gm_eqnnq3kn4n2p(const uint8_t *a, const uint8_t *b);
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b);
inline bool gm_eqq39g9duc08(const uint8_t *a, const uint8_t *b);
inline bool gm_eqrmvoa03cpj(const uint8_t *a, const uint8_t *b);
inline bool gm_eqssuf05leel(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b16_8 gm_f_addr_of_hiaqkn0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_addr_of_hiaqkn0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_kotvo8t(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_kotvo8t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_builtin_values_vqetei1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_float_from_r6b8fu0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_float_from_r6b8fu0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_fn_1cph3fd(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_fn_51u60jn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_fn_7mvr54f(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_fn_aoinssl(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_fn_sn054ru(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gjpujh(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gjpujh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gv6kss(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gv6kss_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_12uv53h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_12uv53h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1amnh72(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1amnh72_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1mojd22(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1mojd22_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_1o6fs38(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_1o6fs38_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1pvcbbg(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1pvcbbg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_21ahlbb(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_21ahlbb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_27c89bp(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_27c89bp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_27m4ui1(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_27m4ui1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_33tbt53(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_33tbt53_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_368205k(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_368205k_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3tnvb6a(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3tnvb6a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_48m8fhm(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_48m8fhm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4f5imdp(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4f5imdp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_61d2klb(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_61d2klb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6hrn7j8(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6hrn7j8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6ti8an5(void *env, gm_node *cx, gm_node *inst, gm_tu0pangbbaeec a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6ti8an5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tu0pangbbaeec a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_74pd3in(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_74pd3in_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7b3i5pt(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7b3i5pt_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7lru3c2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7lru3c2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a7sbp9c(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a7sbp9c_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_adcs7to(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_adcs7to_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_apgk46s(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_apgk46s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bl6h49l(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bl6h49l_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0h6o29(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0h6o29_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cjnp8ds(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cjnp8ds_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_cr9a627(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_cr9a627_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dlemvkb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dlemvkb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eenp7hj(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eenp7hj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eqjcikj(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eqjcikj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f89fec3(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f89fec3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fja4j2u(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fja4j2u_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fjqj2pj(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fjqj2pj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_flhcmdb(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_flhcmdb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h9otq43(void *env, gm_node *cx, gm_node *inst, gm_tu0pangbbaeec a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h9otq43_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tu0pangbbaeec a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hcca65h(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hcca65h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hjgrmth(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hjgrmth_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_id1j70k(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_id1j70k_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iqjnutf(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jo1gjr5(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jo1gjr5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kknqfnf(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kknqfnf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l0pq86n(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l0pq86n_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l240hlh(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l240hlh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l9df9v3(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l9df9v3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lqnh3lt(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lqnh3lt_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lrf035r(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lrf035r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_m5gqoqk(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_m5gqoqk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mdl3qib(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mdl3qib_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mdlbfc1(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mdlbfc1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mnm0p9v(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mnm0p9v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n752vgl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n752vgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nhrpa25(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nhrpa25_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_njau13r(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_njau13r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_nv3e0h2(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_nv3e0h2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_onjutb3(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_onjutb3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_p453i5r(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_p453i5r_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkrd613(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkrd613_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_q4qso5a(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_q4qso5a_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s4jotpe(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s4jotpe_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s8juhic(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s8juhic_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sojmgl9(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sojmgl9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t4gbkjg(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t4gbkjg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_te7kh3c(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_te7kh3c_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_5kokjmg(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_fresh_tmp_6tadl69(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_fresh_tmp_6tadl69_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_ii_min_lku7pdi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_indent_line_b3mckqa(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_indent_line_b3mckqa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_int_binary_kp3u7i8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) void gm_f_int_binary_kp3u7i8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) void gm_f_int_info_2tcdf1n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_int_lit_ai37456(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_gthejtb(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_eo6jkc5(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_temp_rrllgdr(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_is_vector_builtin_njc3mga(gm_t15hmfia7l7vj a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_kind_ghvav22(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t15hmfia7l7vj gm_f_lane_scalar_hgnqjfe(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_09tg3dl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_09tg3dl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_0kb0k9t(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_0kb0k9t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_0vclfnn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_0vclfnn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_1brv98k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_1brv98k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_1jnit4p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_1jnit4p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_386s21n(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_386s21n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_4bjepb3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_4bjepb3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_4ht2lgi(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_4ht2lgi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_4sil7dp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_4sil7dp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_5476lg2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_5476lg2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6cjbh5j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6cjbh5j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6mfrmej(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6mfrmej_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6mvte4k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6mvte4k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6qtppba(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6qtppba_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_7852ibf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_7852ibf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_7cnqmuh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_7cnqmuh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_7e7j1ug(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_7e7j1ug_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_7eut2cm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_7eut2cm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_8l5kikk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_8l5kikk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_8r881aa(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_8r881aa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_8ufqgs1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_8ufqgs1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_9379f24(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_9379f24_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_9cio9p4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_9cio9p4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ah3nlha(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ah3nlha_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ao39327(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ao39327_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ar0alse(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ar0alse_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bav9cte(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bav9cte_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bq6igl9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bq6igl9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_c0cfb71(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_c0cfb71_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ca85rcs(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ca85rcs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ckq6ifi(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ckq6ifi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_cm3knm8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_cm3knm8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_di76emp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_di76emp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_dol7o96(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_dol7o96_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_feiss5p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_feiss5p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_gjfdarm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_gjfdarm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_hs6cbi8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_hs6cbi8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i5pgj4l(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i5pgj4l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ijq6o5h(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ijq6o5h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_k9acvu1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_k9acvu1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ki2goma(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ki2goma_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_mcgh0ca(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_mcgh0ca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_msr3bde(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_msr3bde_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_o569kms(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_o569kms_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_objd1bd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_objd1bd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_os35pa0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_os35pa0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ou0dv81(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ou0dv81_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_pgpsu01(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_pgpsu01_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_qd0v194(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_qd0v194_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_qk177qj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_qk177qj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_qno93os(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_redb2sl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_redb2sl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_rho83iv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_rho83iv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rnj05jo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rnj05jo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ro0flsf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ro0flsf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_sbd4ln9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_sbd4ln9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_sk93pav(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_sk93pav_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_slpvrc7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_slpvrc7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ssnaj62(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ssnaj62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_t97l5gi(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_t97l5gi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_u25b6gb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_u25b6gb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_uu8i6ue(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_uu8i6ue_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_none_v2s8s0l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_none_v2s8s0l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_some_9aqq928(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_some_9aqq928_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_bytes_eocneng(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_safe_call_u5ruik1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_safe_call_u5ruik1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_len_tr8o01v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_len_tr8o01v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_ptr_ts9m8if(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_ptr_ts9m8if_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_simd_eafgrv9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_simd_eafgrv9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_len_a3383br(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_len_a3383br_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_ptr_hojfgr5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_ptr_hojfgr5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_src_loc_lrhtj7i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_src_loc_lrhtj7i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_tmp_uninit_jr39s5u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_tmp_uninit_jr39s5u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_tmp_uohsptq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_tmp_uohsptq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_8ekedsl(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_8ekedsl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_9mijhtc(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_9mijhtc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_blend_2oerv54(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_blend_2oerv54_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_compare_mask_1e833o5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_compare_mask_1e833o5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_compare_vrcged3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_compare_vrcged3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_convert_94b6r5u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_convert_94b6r5u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_fill_r7ltf42(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_fill_r7ltf42_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_lane_at_i7st991(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_lane_at_i7st991_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) uint64_t gm_f_vec_lane_bytes_c5pmsp6(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_vec_lane_loop_a3gvooh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_closure a3);
__attribute__((aligned(4))) void gm_f_vec_lane_loop_a3gvooh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_closure a3);
__attribute__((aligned(4))) void gm_f_vec_lane_map_3r4ppcn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_vec_lane_map_3r4ppcn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_load_8m1nglt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_load_8m1nglt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_load_store_ng9gfpc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_load_store_ng9gfpc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_mask_bits_bkr7u90(void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_mask_bits_bkr7u90_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_mask_first_8ffgm7f(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_mask_first_8ffgm7f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_mask_test_9mgimk6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_mask_test_9mgimk6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_vec_minmax_abs_4le8bpj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_vec_minmax_abs_4le8bpj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_vec_parts_srl0rr9(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_csa3m9feqhg846 gm_f_vec_parts_srl0rr9_c(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_vec_reduce_m5gdqn2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_vec_reduce_m5gdqn2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_select_3f37tvf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_select_3f37tvf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_shuffle_j6jmffl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_shuffle_j6jmffl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_store_6d0dm94(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_store_6d0dm94_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_swizzle_i6k84he(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_swizzle_i6k84he_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_ty_adod8ur(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2, gm_tqs5p4n2tq19v a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_ty_adod8ur_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2, gm_tqs5p4n2tq19v a3);
__attribute__((aligned(4))) void gm_f_vector_binary_value_u702bne(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_vector_binary_value_u702bne_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_vector_builtin_values_cm12ee6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) void gm_f_vector_builtin_values_cm12ee6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) void gm_f_vector_parts_crrfopm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_vector_typedef_vpgf6u8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_vector_typedef_vpgf6u8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) void gm_f_vector_unary_value_o07noaa(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_vector_unary_value_o07noaa_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) void gm_f_whole_adt2rgo(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_zero_tlk13aa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_zero_tlk13aa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern const gm_cgsmfcq937e_10_t gm_cgsmfcq937e_10[1] __attribute__((aligned(8)));
extern const uint8_t gm_s02ru83e3fffc[3];
extern const uint8_t gm_s02uuedsru1qu[9];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0m9d22aen6f8[2];
extern const uint8_t gm_s0p6vt35dv9nv[6];
extern const uint8_t gm_s0ugop4l95o1j[6];
extern const uint8_t gm_s12ng38ve3205[8];
extern const uint8_t gm_s17ni4sgeebq4[14];
extern const uint8_t gm_s1ecdmpgj8faq[24];
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s1tdsk62jj75n[8];
extern const uint8_t gm_s1vmof13bfgq5[29];
extern const uint8_t gm_s20mq4dk47bdd[4];
extern const uint8_t gm_s2cuflhqkkuaq[2];
extern const uint8_t gm_s2k0lgorflgl4[11];
extern const uint8_t gm_s2u5posfkbgnq[2];
extern const uint8_t gm_s35qfb045sqkh[59];
extern const uint8_t gm_s3jd29q0jj31m[71];
extern const uint8_t gm_s3lqm9addfamn[56];
extern const uint8_t gm_s4blsi4bpb05j[24];
extern const uint8_t gm_s4cess8gum6i7[6];
extern const uint8_t gm_s4g3cajt15dmi[3];
extern const uint8_t gm_s4j9ai316781v[125];
extern const uint8_t gm_s4kkkhvf6hmku[30];
extern const uint8_t gm_s4p53khe03les[18];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s4qqlf0cno16q[45];
extern const uint8_t gm_s4vbqplcfd84m[23];
extern const uint8_t gm_s565fgm0tsngr[15];
extern const uint8_t gm_s5cbc2v9e254r[37];
extern const uint8_t gm_s5ie9tn1qnf6v[9];
extern const uint8_t gm_s5nt88lj0viqk[4];
extern const uint8_t gm_s5uhm93lpt8jn[11];
extern const uint8_t gm_s5uu882g5sn42[11];
extern const uint8_t gm_s63o5blu3j46d[16];
extern const uint8_t gm_s63qpv8hba1m1[20];
extern const uint8_t gm_s6mq991cbd8md[53];
extern const uint8_t gm_s6s96daqmhcs9[2];
extern const uint8_t gm_s79cv04ve2r0t[6];
extern const uint8_t gm_s7fl8t4aje2e7[24];
extern const uint8_t gm_s7md88e2dla9a[9];
extern const uint8_t gm_s866ofni9sb8u[7];
extern const uint8_t gm_s87c4jti7ujk5[31];
extern const uint8_t gm_s8e4i8e286ns3[25];
extern const uint8_t gm_s8is4n14q2tho[12];
extern const uint8_t gm_s9c401vrbc2lj[21];
extern const uint8_t gm_s9d990kf69gae[7];
extern const uint8_t gm_s9grtrvtmi962[8];
extern const uint8_t gm_s9hi985r6f61m[3];
extern const uint8_t gm_s9tdiht68h68o[4];
extern const uint8_t gm_sadte2ukivobf[28];
extern const uint8_t gm_sajhum9b4nr96[2];
extern const uint8_t gm_sal17k00cm1q9[23];
extern const uint8_t gm_salbbur153hif[21];
extern const uint8_t gm_sanjdmvf4jkel[75];
extern const uint8_t gm_savs0ep448c40[33];
extern const uint8_t gm_sb22ajpcscr7v[41];
extern const uint8_t gm_sbe3dkgg2eh0v[29];
extern const uint8_t gm_sc103i8mmkjaq[41];
extern const uint8_t gm_scqusp7lgvp02[4];
extern const uint8_t gm_sd4qrpv3lpilp[4];
extern const uint8_t gm_sd70ob31745fn[4];
extern const uint8_t gm_sd7spmqdlcohl[25];
extern const uint8_t gm_sda3e1h0cqfji[23];
extern const uint8_t gm_sdd9j9qgq2abj[29];
extern const uint8_t gm_sdtu8c7ni8ljf[20];
extern const uint8_t gm_se20eu14i6umf[9];
extern const uint8_t gm_se43ddanqan26[38];
extern const uint8_t gm_se78cvrt2o6gk[149];
extern const uint8_t gm_seak1jbr9qmd1[9];
extern const uint8_t gm_selegotc7ki4q[11];
extern const uint8_t gm_sfbr39r30psvt[4];
extern const uint8_t gm_sg0d2oq6ikvj8[28];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sgjc0ebf56hf4[8];
extern const uint8_t gm_sgu6lo0f3s7dm[115];
extern const uint8_t gm_shde4bsckk9mt[4];
extern const uint8_t gm_si62ejtp0vbct[3];
extern const uint8_t gm_sicgmpca63jln[2];
extern const uint8_t gm_sitlbs33jqqal[2];
extern const uint8_t gm_siv1vjr1gaenb[13];
extern const uint8_t gm_sj718thiqudru[10];
extern const uint8_t gm_sjc00l2ljprs2[4];
extern const uint8_t gm_sjmccqdb90fnl[3];
extern const uint8_t gm_sk7bri4eh56ps[17];
extern const uint8_t gm_sk8it0s509dbd[38];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_sl34pggfk1a23[38];
extern const uint8_t gm_sl5h9isb3bijl[5];
extern const uint8_t gm_sl6fvbluu7spr[26];
extern const uint8_t gm_slh1s5ob3tkc3[68];
extern const uint8_t gm_slltll6ecd8rl[39];
extern const uint8_t gm_slof5tl7m8grj[4];
extern const uint8_t gm_sm12od3qhf29o[23];
extern const uint8_t gm_sm5be4659ulci[2];
extern const uint8_t gm_smdj5floh97je[10];
extern const uint8_t gm_smerqm8g793l6[2];
extern const uint8_t gm_smjg62rnkmnon[21];
extern const uint8_t gm_smk33hl0qg9hs[4];
extern const uint8_t gm_smk40q3nf1t3o[32];
extern const uint8_t gm_smu4nr5vl9nmm[39];
extern const uint8_t gm_smumnu530ub6a[11];
extern const uint8_t gm_sn9gq20tga4vu[35];
extern const uint8_t gm_snd30h4tliigb[12];
extern const uint8_t gm_sntcuckn2krlt[72];
extern const uint8_t gm_so31m6feg820p[4];
extern const uint8_t gm_soieg2e552k1j[31];
extern const uint8_t gm_speqccsekfe3i[19];
extern const uint8_t gm_sphr6fu31dtrl[3];
extern const uint8_t gm_spmgsv94458ho[59];
extern const uint8_t gm_sqdv9jbtf4ujj[46];
extern const uint8_t gm_sqfrv3g5v9m2n[5];
extern const uint8_t gm_sqng9e86ibuo8[19];
extern const uint8_t gm_sr16qvb2o4056[53];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sra71lq51089p[33];
extern const uint8_t gm_srbvuant59d1s[18];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src7hmnlrtmirgt[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srckfibkpt681aa[];
extern const char gm_srcmok80ho8hh01[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srmg4242g88aq[25];
extern const uint8_t gm_srs1vrn2uaams[2];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const uint8_t gm_stj03kcg480o9[89];
extern const uint8_t gm_stnlf4pvbut1c[3];
extern const uint8_t gm_stol2i9gi9a35[18];
extern const uint8_t gm_suftpl3n8736g[5];
extern const uint8_t gm_sutp11vt0fr4e[20];
extern const uint8_t gm_suvpgtuh49tp7[20];
extern const uint8_t gm_sv50rqlelu9jb[47];
extern const uint8_t gm_sv6dkmq38siqt[27];
extern const uint8_t gm_sv8qamggba7e1[18];
extern const uint8_t gm_svaet5ugb1fj3[22];
extern const gm_tmpl gm_tpl0epjr4745p10;
extern const gm_tmpl gm_tpl0pva6pvhuq6i;
extern const gm_tmpl gm_tpl1f1njss89nj4;
extern const gm_tmpl gm_tpl1rdf0mm7rjgv;
extern const gm_tmpl gm_tpl20t94jlvdndv;
extern const gm_tmpl gm_tpl2t32b8pbge3k;
extern const gm_tmpl gm_tpl31lgghh3mal3;
extern const gm_tmpl gm_tpl344kemfor61g;
extern const gm_tmpl gm_tpl3gep2a57gf23;
extern const gm_tmpl gm_tpl3kfnv3qa5itp;
extern const gm_tmpl gm_tpl4aenjc55fjmk;
extern const gm_tmpl gm_tpl4bj6lgqq92ev;
extern const gm_tmpl gm_tpl4upfck3qu2er;
extern const gm_tmpl gm_tpl51u3ki3ilqou;
extern const gm_tmpl gm_tpl5cbugllfe764;
extern const gm_tmpl gm_tpl5ikuibflsuu2;
extern const gm_tmpl gm_tpl6gc9e2atg845;
extern const gm_tmpl gm_tpl6getk9kgh5bo;
extern const gm_tmpl gm_tpl7077ik6tacjs;
extern const gm_tmpl gm_tpl737bm31hf71o;
extern const gm_tmpl gm_tpl7kmb2inm0gau;
extern const gm_tmpl gm_tpl7sqjangpsngf;
extern const gm_tmpl gm_tpl8g9lchslmbjf;
extern const gm_tmpl gm_tpl99gkjqjgohl8;
extern const gm_tmpl gm_tpl9e18q8to9md2;
extern const gm_tmpl gm_tpl9qg0hlqqke7e;
extern const gm_tmpl gm_tpla8ot4g3krbve;
extern const gm_tmpl gm_tplbgu1ah9e6d87;
extern const gm_tmpl gm_tplbmcpcu1c6osb;
extern const gm_tmpl gm_tplcb1495nujsb7;
extern const gm_tmpl gm_tplcd6nl7u265qf;
extern const gm_tmpl gm_tplclks93pirumq;
extern const gm_tmpl gm_tpld5inhq0v5s9r;
extern const gm_tmpl gm_tpld76me7t4lkag;
extern const gm_tmpl gm_tpldnca4vvdfaim;
extern const gm_tmpl gm_tpldofkl5m8hqug;
extern const gm_tmpl gm_tple6jpca094i2j;
extern const gm_tmpl gm_tple7ipevcaonst;
extern const gm_tmpl gm_tplei8v65ors6jc;
extern const gm_tmpl gm_tplf47ic67et8nk;
extern const gm_tmpl gm_tplfgpjeqkl6ivg;
extern const gm_tmpl gm_tplfjua3t6jsoe6;
extern const gm_tmpl gm_tplfuemip10iqt4;
extern const gm_tmpl gm_tplgi2upbkvrmlf;
extern const gm_tmpl gm_tplgja2nber62dc;
extern const gm_tmpl gm_tplhde3h0j19bik;
extern const gm_tmpl gm_tplhojm4dgu514i;
extern const gm_tmpl gm_tplhtbs9350pjmq;
extern const gm_tmpl gm_tpli0tmonaamd45;
extern const gm_tmpl gm_tpli8aunvo88ks7;
extern const gm_tmpl gm_tpljm82793skdqj;
extern const gm_tmpl gm_tpljv32on6ui3vn;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplkr4062p8a8bi;
extern const gm_tmpl gm_tpll66vdkdoc48m;
extern const gm_tmpl gm_tpllmofqkiu75lh;
extern const gm_tmpl gm_tplnm352386bmep;
extern const gm_tmpl gm_tplo86vjskljqn2;
extern const gm_tmpl gm_tplooqfb0umhrq0;
extern const gm_tmpl gm_tplpfavv7btb1m5;
extern const gm_tmpl gm_tplpkv0id9984vo;
extern const gm_tmpl gm_tplpvfl1p0n8is8;
extern const gm_tmpl gm_tplq0stkp3a31gd;
extern const gm_tmpl gm_tplq7vstpm0lgda;
extern const gm_tmpl gm_tplqbglsd979t5c;
extern const gm_tmpl gm_tplqfu63ajpo70a;
extern const gm_tmpl gm_tplqijsf4gm2gj7;
extern const gm_tmpl gm_tplqj931pe0994k;
extern const gm_tmpl gm_tplr35nagqnpmad;
extern const gm_tmpl gm_tplr658bpp0dnar;
extern const gm_tmpl gm_tplr8v2reffjkk5;
extern const gm_tmpl gm_tplrgc9dqk5ofi0;
extern const gm_tmpl gm_tplrgtnfea81qcj;
extern const gm_tmpl gm_tplrp27aeu2njq5;
extern const gm_tmpl gm_tplsbregmem9vqn;
extern const gm_tmpl gm_tplseoa473k1gbu;
extern const gm_tmpl gm_tplsrmv18emggok;
extern const gm_tmpl gm_tplt1qet9kkgdjv;
extern const gm_tmpl gm_tplt56hco5v1mvf;
extern const gm_tmpl gm_tpltpdi9dr9uccc;
extern const gm_tmpl gm_tplu7k4jvnnpqko;
extern const gm_tmpl gm_tplv1i7e9gejv6a;
extern const gm_tmpl gm_tplvj9n0kinsqlj;
extern const gm_tmpl gm_tplvp8cbldhvmbl;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq543nn6o0a0(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqlodtaomf24(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eq619isgabh7(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq929lennfd3(a + 0, b + 0)) return false;
    if (!gm_eq9m6mvtmgde(a + 4, b + 4)) return false;
    return true;
}
inline bool gm_eq7s86lfdeb4(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqjhn9ltvdau(a + 0, b + 0)) return false;
    if (!gm_eq9m6mvtmgde(a + 4, b + 4)) return false;
    if (!gm_eq9m6mvtmgde(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b) {
    return (a[0] != 0) == (b[0] != 0);
}
inline bool gm_eq988v99hgkn(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq0iqiubfm7e(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eq9hsqticlv5(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqrmvoa03cpj(a + 0, b + 0)) return false;
    if (!gm_eq9m6mvtmgde(a + 16, b + 16)) return false;
    if (!gm_eq543nn6o0a0(a + 24, b + 24)) return false;
    if (!gm_eq929lennfd3(a + 40, b + 40)) return false;
    return true;
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint16_t, a) == GM_LD(uint16_t, b);
}
inline bool gm_eqau1qc90fpr(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eq9m6mvtmgde(a + 8, b + 8);
    if (ta == (uint8_t)1) return gm_eqfavatugqhv(a + 8, b + 8);
    return true;
}
inline bool gm_eqb2nno7n67r(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eqb2ul45tidi(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)1) return gm_eq9m6mvtmgde(a + 4, b + 4);
    return true;
}
inline bool gm_eqbjg8ftnf4m(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq9m6mvtmgde(a + 0, b + 0)) return false;
    if (!gm_eq9m6mvtmgde(a + 4, b + 4)) return false;
    return true;
}
inline bool gm_eqc1q882lsb0(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqrmvoa03cpj(a + 0, b + 0)) return false;
    if (!gm_eqq39g9duc08(a + 16, b + 16)) return false;
    return true;
}
inline bool gm_eqd5a8dm2ae7(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eqfji27tihfo(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eqeaqdnib092(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq929lennfd3(a + 0, b + 0)) return false;
    if (!gm_eq9m6mvtmgde(a + 4, b + 4)) return false;
    return true;
}
inline bool gm_eqfavatugqhv(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eqssuf05leel(a + 8, b + 8);
    if (ta == (uint8_t)1) return gm_eq988v99hgkn(a + 8, b + 8);
    if (ta == (uint8_t)3) return gm_eq0iqiubfm7e(a + 8, b + 8);
    return true;
}
inline bool gm_eqfji27tihfo(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    for (uintptr_t i = 0; i < n; i++) if (!gm_eqau1qc90fpr(pa + i * 40, pb + i * 40)) return false;
    return true;
}
inline bool gm_eqhtsd4g094s(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq9m6mvtmgde(a + 4, b + 4)) return false;
    if (!gm_eqrmvoa03cpj(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eqjhn9ltvdau(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqk8j2lmau4l(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eqo3v9599nus(a + 8, b + 8);
    if (ta == (uint8_t)3) return gm_eq9oqmmiu8qc(a + 8, b + 8);
    if (ta == (uint8_t)8) return gm_eqeaqdnib092(a + 8, b + 8);
    if (ta == (uint8_t)9) return gm_eq619isgabh7(a + 8, b + 8);
    if (ta == (uint8_t)10) return gm_eq619isgabh7(a + 8, b + 8);
    if (ta == (uint8_t)11) return gm_eqmo5dsr34ei(a + 8, b + 8);
    if (ta == (uint8_t)12) return gm_eqc1q882lsb0(a + 8, b + 8);
    if (ta == (uint8_t)13) return gm_eq9m6mvtmgde(a + 8, b + 8);
    if (ta == (uint8_t)14) return gm_eqbjg8ftnf4m(a + 8, b + 8);
    if (ta == (uint8_t)15) return gm_eq9hsqticlv5(a + 8, b + 8);
    if (ta == (uint8_t)16) return gm_eq9hsqticlv5(a + 8, b + 8);
    if (ta == (uint8_t)17) return gm_eqnnq3kn4n2p(a + 8, b + 8);
    if (ta == (uint8_t)18) return gm_eq9m6mvtmgde(a + 8, b + 8);
    if (ta == (uint8_t)19) return gm_eq467d5cm1d5(a + 8, b + 8);
    if (ta == (uint8_t)20) return gm_eqnnl2fgb0uf(a + 8, b + 8);
    if (ta == (uint8_t)21) return gm_eqfavatugqhv(a + 8, b + 8);
    if (ta == (uint8_t)22) return gm_eq7s86lfdeb4(a + 8, b + 8);
    if (ta == (uint8_t)23) return gm_eqhtsd4g094s(a + 8, b + 8);
    if (ta == (uint8_t)24) return gm_eq467d5cm1d5(a + 8, b + 8);
    if (ta == (uint8_t)25) return gm_eq543nn6o0a0(a + 8, b + 8);
    if (ta == (uint8_t)26) return gm_eq467d5cm1d5(a + 8, b + 8);
    return true;
}
inline bool gm_eqlodtaomf24(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    for (uintptr_t i = 0; i < n; i++) if (!gm_eqd5a8dm2ae7(pa + i * 24, pb + i * 24)) return false;
    return true;
}
inline bool gm_eqmo5dsr34ei(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqb2nno7n67r(a + 0, b + 0)) return false;
    if (!gm_eq9m6mvtmgde(a + 8, b + 8)) return false;
    if (!gm_eqb2ul45tidi(a + 12, b + 12)) return false;
    return true;
}
inline bool gm_eqnnl2fgb0uf(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq9m6mvtmgde(a + 0, b + 0)) return false;
    if (!gm_eq9m6mvtmgde(a + 4, b + 4)) return false;
    return true;
}
inline bool gm_eqnnq3kn4n2p(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eqfji27tihfo(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq929lennfd3(a + 0, b + 0)) return false;
    if (!gm_eq9oqmmiu8qc(a + 2, b + 2)) return false;
    return true;
}
inline bool gm_eqq39g9duc08(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    for (uintptr_t i = 0; i < n; i++) if (!gm_eq0iqiubfm7e(pa + i * 16, pb + i * 16)) return false;
    return true;
}
inline bool gm_eqrmvoa03cpj(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    for (uintptr_t i = 0; i < n; i++) if (!gm_eq9m6mvtmgde(pa + i * 4, pb + i * 4)) return false;
    return true;
}
inline bool gm_eqssuf05leel(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq9m6mvtmgde(a + 0, b + 0)) return false;
    if (!gm_eq0iqiubfm7e(a + 8, b + 8)) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_kotvo8t(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_bool_ty_kotvo8t F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_kotvo8t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_bool_ty_kotvo8t F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_bool_ty_pn2p277 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)4ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_bool_ty_pn2p277 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gjpujh(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0gjpujh F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl6fvbluu7spr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(25));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl4upfck3qu2er), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gjpujh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0gjpujh F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl6fvbluu7spr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(25));
    gm_b16_8 t3 = gm_f_format_fjqj2pj_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl4upfck3qu2er), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gv6kss(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_0gv6kss F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_suftpl3n8736g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqfu63ajpo70a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gv6kss_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_0gv6kss F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_suftpl3n8736g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqfu63ajpo70a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_12uv53h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_12uv53h F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5nt88lj0viqk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbgu1ah9e6d87), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_12uv53h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_12uv53h F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5nt88lj0viqk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbgu1ah9e6d87), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1amnh72(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_1amnh72 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1amnh72_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_1amnh72 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1mojd22(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_1mojd22 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfbr39r30psvt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli8aunvo88ks7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1mojd22_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_1mojd22 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfbr39r30psvt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli8aunvo88ks7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1pvcbbg(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_1pvcbbg F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_selegotc7ki4q));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_01lon97((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplclks93pirumq), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1pvcbbg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_1pvcbbg F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_selegotc7ki4q));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_01lon97_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplclks93pirumq), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_27c89bp(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_27c89bp F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scqusp7lgvp02));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplr35nagqnpmad), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_27c89bp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_27c89bp F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scqusp7lgvp02));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplr35nagqnpmad), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_27m4ui1(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_27m4ui1 F;
    gm_tgbgti82mf879 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stj03kcg480o9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(88));
    gm_b16_8 t3 = gm_f_format_fja4j2u((void *)NULL, cx, NULL, &(*(gm_tgbgti82mf879 *)((uint8_t *)a0)), ((void *)&gm_tplhde3h0j19bik), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_27m4ui1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_27m4ui1 F;
    gm_tgbgti82mf879 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stj03kcg480o9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(88));
    gm_b16_8 t3 = gm_f_format_fja4j2u_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tgbgti82mf879 *)((uint8_t *)a0)), ((void *)&gm_tplhde3h0j19bik), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_33tbt53(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_33tbt53 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4vbqplcfd84m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplrgc9dqk5ofi0), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_33tbt53_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_33tbt53 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4vbqplcfd84m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplrgc9dqk5ofi0), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_368205k(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_368205k F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se20eu14i6umf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5ikuibflsuu2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_368205k_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_368205k F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se20eu14i6umf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5ikuibflsuu2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3tnvb6a(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_3tnvb6a F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slof5tl7m8grj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7kmb2inm0gau), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3tnvb6a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_3tnvb6a F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slof5tl7m8grj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7kmb2inm0gau), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_48m8fhm(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_48m8fhm F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1tdsk62jj75n));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfjua3t6jsoe6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_48m8fhm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_48m8fhm F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1tdsk62jj75n));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfjua3t6jsoe6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4f5imdp(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_4f5imdp F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd4qrpv3lpilp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli0tmonaamd45), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4f5imdp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_4f5imdp F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd4qrpv3lpilp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli0tmonaamd45), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_61d2klb(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_61d2klb F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smk33hl0qg9hs));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplt56hco5v1mvf), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_61d2klb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_61d2klb F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smk33hl0qg9hs));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplt56hco5v1mvf), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7b3i5pt(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7b3i5pt F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_speqccsekfe3i));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(18));
    gm_b16_8 t3 = gm_f_format_m5gqoqk((void *)NULL, cx, NULL, &(*(gm_tttl9nsdo1iu6 *)((uint8_t *)a0)), ((void *)&gm_tplrp27aeu2njq5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7b3i5pt_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7b3i5pt F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_speqccsekfe3i));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(18));
    gm_b16_8 t3 = gm_f_format_m5gqoqk_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tttl9nsdo1iu6 *)((uint8_t *)a0)), ((void *)&gm_tplrp27aeu2njq5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7lru3c2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7lru3c2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stol2i9gi9a35));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvj9n0kinsqlj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7lru3c2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7lru3c2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stol2i9gi9a35));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvj9n0kinsqlj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a7sbp9c(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_a7sbp9c F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s79cv04ve2r0t));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplseoa473k1gbu), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a7sbp9c_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_a7sbp9c F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s79cv04ve2r0t));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplseoa473k1gbu), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_adcs7to(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_adcs7to F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s87c4jti7ujk5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_1o6fs38((void *)NULL, cx, NULL, &(*(gm_tif3elqk01bdl *)((uint8_t *)a0)), ((void *)&gm_tpl0epjr4745p10), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_adcs7to_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_adcs7to F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s87c4jti7ujk5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_1o6fs38_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tif3elqk01bdl *)((uint8_t *)a0)), ((void *)&gm_tpl0epjr4745p10), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_apgk46s(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_apgk46s F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s20mq4dk47bdd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl20t94jlvdndv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_apgk46s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_apgk46s F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s20mq4dk47bdd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl20t94jlvdndv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bl6h49l(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_bl6h49l F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s17ni4sgeebq4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_cr9a627((void *)NULL, cx, NULL, &(*(gm_tftksr4op114e *)((uint8_t *)a0)), ((void *)&gm_tpl99gkjqjgohl8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bl6h49l_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_bl6h49l F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s17ni4sgeebq4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_cr9a627_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tftksr4op114e *)((uint8_t *)a0)), ((void *)&gm_tpl99gkjqjgohl8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cjnp8ds(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_cjnp8ds F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_savs0ep448c40));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_p453i5r((void *)NULL, cx, NULL, &(*(gm_tjftu5su6fh8e *)((uint8_t *)a0)), ((void *)&gm_tpl6gc9e2atg845), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cjnp8ds_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_cjnp8ds F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_savs0ep448c40));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_p453i5r_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tjftu5su6fh8e *)((uint8_t *)a0)), ((void *)&gm_tpl6gc9e2atg845), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eenp7hj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_eenp7hj F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1vmof13bfgq5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(28));
    gm_b16_8 t3 = gm_f_format_id1j70k((void *)NULL, cx, NULL, &(*(gm_tftksr4op114e *)((uint8_t *)a0)), ((void *)&gm_tplf47ic67et8nk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eenp7hj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_eenp7hj F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1vmof13bfgq5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(28));
    gm_b16_8 t3 = gm_f_format_id1j70k_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tftksr4op114e *)((uint8_t *)a0)), ((void *)&gm_tplf47ic67et8nk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eqjcikj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_eqjcikj F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smjg62rnkmnon));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_65ee4ra((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tplhojm4dgu514i), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eqjcikj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_eqjcikj F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smjg62rnkmnon));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_65ee4ra_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tplhojm4dgu514i), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f89fec3(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f89fec3 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sk8it0s509dbd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_b16_8 t3 = gm_f_format_74pd3in((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4bj6lgqq92ev), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f89fec3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f89fec3 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sk8it0s509dbd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_b16_8 t3 = gm_f_format_74pd3in_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4bj6lgqq92ev), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h9otq43(void *env, gm_node *cx, gm_node *inst, gm_tu0pangbbaeec a0) {
    struct gm_fr_format_h9otq43 F;
    gm_tu0pangbbaeec gm_l0; /* args */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tu0pangbbaeec t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so31m6feg820p));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_6ti8an5((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldofkl5m8hqug), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h9otq43_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tu0pangbbaeec a0) {
    struct gm_fr_format_h9otq43 F;
    gm_tu0pangbbaeec gm_l0; /* args */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tu0pangbbaeec t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so31m6feg820p));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_6ti8an5_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldofkl5m8hqug), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hcca65h(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hcca65h F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfbr39r30psvt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli8aunvo88ks7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hcca65h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hcca65h F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfbr39r30psvt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli8aunvo88ks7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hjgrmth(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hjgrmth F;
    gm_tvaas22dl64e0 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smdj5floh97je));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_te7kh3c((void *)NULL, cx, NULL, &(*(gm_tvaas22dl64e0 *)((uint8_t *)a0)), ((void *)&gm_tplpvfl1p0n8is8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hjgrmth_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hjgrmth F;
    gm_tvaas22dl64e0 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smdj5floh97je));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_te7kh3c_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tvaas22dl64e0 *)((uint8_t *)a0)), ((void *)&gm_tplpvfl1p0n8is8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iqjnutf(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_iqjnutf F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_suvpgtuh49tp7));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl1rdf0mm7rjgv), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jo1gjr5(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jo1gjr5 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8e4i8e286ns3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpll66vdkdoc48m), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jo1gjr5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jo1gjr5 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8e4i8e286ns3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpll66vdkdoc48m), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kknqfnf(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kknqfnf F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg0d2oq6ikvj8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpld5inhq0v5s9r), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kknqfnf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kknqfnf F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg0d2oq6ikvj8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_fjqj2pj_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpld5inhq0v5s9r), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l0pq86n(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l0pq86n F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sv8qamggba7e1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(17));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplv1i7e9gejv6a), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l0pq86n_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l0pq86n F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sv8qamggba7e1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(17));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplv1i7e9gejv6a), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l240hlh(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l240hlh F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5uu882g5sn42));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_74pd3in((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl2t32b8pbge3k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l240hlh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l240hlh F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5uu882g5sn42));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_74pd3in_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl2t32b8pbge3k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l9df9v3(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l9df9v3 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5cbc2v9e254r));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_q4qso5a((void *)NULL, cx, NULL, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a0)), ((void *)&gm_tplcb1495nujsb7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l9df9v3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l9df9v3 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5cbc2v9e254r));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_q4qso5a_sso7d0d((void *)NULL, cx, NULL, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a0)), ((void *)&gm_tplcb1495nujsb7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lqnh3lt(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lqnh3lt F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sv6dkmq38siqt));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpllmofqkiu75lh), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lqnh3lt_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lqnh3lt F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sv6dkmq38siqt));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpllmofqkiu75lh), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lrf035r(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_lrf035r F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sra71lq51089p));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7077ik6tacjs), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lrf035r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_lrf035r F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sra71lq51089p));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7077ik6tacjs), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mdl3qib(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mdl3qib F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9c401vrbc2lj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu7k4jvnnpqko), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mdl3qib_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mdl3qib F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9c401vrbc2lj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu7k4jvnnpqko), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mdlbfc1(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mdlbfc1 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5uhm93lpt8jn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl5cbugllfe764), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mdlbfc1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mdlbfc1 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5uhm93lpt8jn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl5cbugllfe764), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mnm0p9v(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mnm0p9v F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1ecdmpgj8faq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_nv3e0h2((void *)NULL, cx, NULL, &(*(gm_tttl9nsdo1iu6 *)((uint8_t *)a0)), ((void *)&gm_tpl31lgghh3mal3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mnm0p9v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mnm0p9v F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1ecdmpgj8faq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_nv3e0h2_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tttl9nsdo1iu6 *)((uint8_t *)a0)), ((void *)&gm_tpl31lgghh3mal3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n752vgl(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_n752vgl F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4kkkhvf6hmku));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_cr9a627((void *)NULL, cx, NULL, &(*(gm_tftksr4op114e *)((uint8_t *)a0)), ((void *)&gm_tplhtbs9350pjmq), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n752vgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_n752vgl F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4kkkhvf6hmku));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_cr9a627_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tftksr4op114e *)((uint8_t *)a0)), ((void *)&gm_tplhtbs9350pjmq), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nhrpa25(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nhrpa25 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjc00l2ljprs2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl344kemfor61g), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nhrpa25_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nhrpa25 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjc00l2ljprs2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl344kemfor61g), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_njau13r(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_njau13r F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7md88e2dla9a));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgja2nber62dc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_njau13r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_njau13r F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7md88e2dla9a));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgja2nber62dc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_onjutb3(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_onjutb3 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2k0lgorflgl4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_flhcmdb((void *)NULL, cx, NULL, &(*(gm_tftksr4op114e *)((uint8_t *)a0)), ((void *)&gm_tplt1qet9kkgdjv), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_onjutb3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_onjutb3 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2k0lgorflgl4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_flhcmdb_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tftksr4op114e *)((uint8_t *)a0)), ((void *)&gm_tplt1qet9kkgdjv), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkrd613(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pkrd613 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_seak1jbr9qmd1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_01lon97((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnm352386bmep), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkrd613_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pkrd613 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_seak1jbr9qmd1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_01lon97_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnm352386bmep), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s4jotpe(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_s4jotpe F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sj718thiqudru));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl8g9lchslmbjf), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s4jotpe_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_s4jotpe F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sj718thiqudru));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl8g9lchslmbjf), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s8juhic(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_s8juhic F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smk40q3nf1t3o));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(31));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqbglsd979t5c), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s8juhic_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_s8juhic F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smk40q3nf1t3o));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(31));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqbglsd979t5c), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sojmgl9(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_sojmgl9 F;
    gm_tvaas22dl64e0 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(4));
    gm_b16_8 t3 = gm_f_format_te7kh3c((void *)NULL, cx, NULL, &(*(gm_tvaas22dl64e0 *)((uint8_t *)a0)), ((void *)&gm_tplei8v65ors6jc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sojmgl9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_sojmgl9 F;
    gm_tvaas22dl64e0 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(4));
    gm_b16_8 t3 = gm_f_format_te7kh3c_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tvaas22dl64e0 *)((uint8_t *)a0)), ((void *)&gm_tplei8v65ors6jc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t4gbkjg(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_t4gbkjg F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sd7spmqdlcohl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_flhcmdb((void *)NULL, cx, NULL, &(*(gm_tftksr4op114e *)((uint8_t *)a0)), ((void *)&gm_tpl0pva6pvhuq6i), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t4gbkjg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_t4gbkjg F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sd7spmqdlcohl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_flhcmdb_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tftksr4op114e *)((uint8_t *)a0)), ((void *)&gm_tpl0pva6pvhuq6i), t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_gthejtb(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_float_gthejtb F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 102u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_tlehlk3mrhb8h gm_l3;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l3, t7, GM_CONV(gm_csguankko4lmhd, t8));
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)3ULL));
            if (!t10) {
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
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 115, 53);
    }
gm_lb1:;
    uint8_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_eo6jkc5(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_integer_eo6jkc5 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 43u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_integer_8d4f9ek(t4, GM_CONV(gm_csguankko4lmhd, t5));
    F.ret = t6;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_09tg3dl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_09tg3dl F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sr16qvb2o4056));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(52));
    gm_b0_1 t5 = gm_f_linef_9379f24((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplr8v2reffjkk5), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_09tg3dl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_09tg3dl F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sr16qvb2o4056));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(52));
    gm_b0_1 t5 = gm_f_linef_9379f24_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplr8v2reffjkk5), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_4bjepb3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_4bjepb3 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6mq991cbd8md));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b0_1 t4 = gm_f_linef_ah3nlha((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tpl7sqjangpsngf), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_4bjepb3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_4bjepb3 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6mq991cbd8md));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b0_1 t4 = gm_f_linef_ah3nlha_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tpl7sqjangpsngf), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_4ht2lgi(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_4ht2lgi F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s63qpv8hba1m1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_b0_1 t4 = gm_f_linef_rho83iv((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tpljv32on6ui3vn), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_4ht2lgi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_4ht2lgi F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s63qpv8hba1m1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_b0_1 t4 = gm_f_linef_rho83iv_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tpljv32on6ui3vn), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_4sil7dp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_4sil7dp F;
    void * gm_l0; /* fg */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sm12od3qhf29o));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b0_1 t4 = gm_f_linef_ro0flsf((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplqijsf4gm2gj7), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_4sil7dp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_4sil7dp F;
    void * gm_l0; /* fg */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sm12od3qhf29o));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b0_1 t4 = gm_f_linef_ro0flsf_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplqijsf4gm2gj7), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_5476lg2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_5476lg2 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn9gq20tga4vu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(34));
    gm_b0_1 t4 = gm_f_linef_u25b6gb((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tpldnca4vvdfaim), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_5476lg2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_5476lg2 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn9gq20tga4vu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(34));
    gm_b0_1 t4 = gm_f_linef_u25b6gb_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tpldnca4vvdfaim), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6cjbh5j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_6cjbh5j F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_salbbur153hif));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b0_1 t4 = gm_f_linef_rho83iv((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tpl737bm31hf71o), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6cjbh5j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_6cjbh5j F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_salbbur153hif));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b0_1 t4 = gm_f_linef_rho83iv_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tpl737bm31hf71o), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6mfrmej(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_6mfrmej F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl34pggfk1a23));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b0_1 t4 = gm_f_linef_msr3bde((void *)NULL, cx, NULL, t2, &(*(gm_tmr5oep1578tb *)((uint8_t *)a1)), ((void *)&gm_tplsrmv18emggok), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6mfrmej_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_6mfrmej F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl34pggfk1a23));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b0_1 t4 = gm_f_linef_msr3bde_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tmr5oep1578tb *)((uint8_t *)a1)), ((void *)&gm_tplsrmv18emggok), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6mvte4k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_6mvte4k F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sntcuckn2krlt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(71));
    gm_b0_1 t4 = gm_f_linef_1brv98k((void *)NULL, cx, NULL, t2, &(*(gm_tihdgvqlhqk2h *)((uint8_t *)a1)), ((void *)&gm_tplgi2upbkvrmlf), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6mvte4k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_6mvte4k F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sntcuckn2krlt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(71));
    gm_b0_1 t4 = gm_f_linef_1brv98k_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tihdgvqlhqk2h *)((uint8_t *)a1)), ((void *)&gm_tplgi2upbkvrmlf), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6qtppba(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_6qtppba F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soieg2e552k1j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b0_1 t4 = gm_f_linef_7eut2cm((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tplfgpjeqkl6ivg), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_6qtppba_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_6qtppba F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soieg2e552k1j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b0_1 t4 = gm_f_linef_7eut2cm_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tplfgpjeqkl6ivg), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_7852ibf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_7852ibf F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbe3dkgg2eh0v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b0_1 t4 = gm_f_linef_rho83iv((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tplfuemip10iqt4), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_7852ibf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_7852ibf F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbe3dkgg2eh0v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b0_1 t4 = gm_f_linef_rho83iv_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tplfuemip10iqt4), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_7cnqmuh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_7cnqmuh F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4p53khe03les));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b0_1 t4 = gm_f_linef_8r881aa((void *)NULL, cx, NULL, t2, &(*(gm_tttl9nsdo1iu6 *)((uint8_t *)a1)), ((void *)&gm_tplqj931pe0994k), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_7cnqmuh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_7cnqmuh F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4p53khe03les));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b0_1 t4 = gm_f_linef_8r881aa_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tttl9nsdo1iu6 *)((uint8_t *)a1)), ((void *)&gm_tplqj931pe0994k), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_7e7j1ug(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_7e7j1ug F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s35qfb045sqkh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b0_1 t4 = gm_f_linef_os35pa0((void *)NULL, cx, NULL, t2, &(*(gm_ttq7m9ctqad93 *)((uint8_t *)a1)), ((void *)&gm_tpl3gep2a57gf23), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_7e7j1ug_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_7e7j1ug F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s35qfb045sqkh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b0_1 t4 = gm_f_linef_os35pa0_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_ttq7m9ctqad93 *)((uint8_t *)a1)), ((void *)&gm_tpl3gep2a57gf23), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_9cio9p4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_9cio9p4 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slh1s5ob3tkc3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(67));
    gm_b0_1 t4 = gm_f_linef_8ufqgs1((void *)NULL, cx, NULL, t2, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a1)), ((void *)&gm_tpl4aenjc55fjmk), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_9cio9p4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_9cio9p4 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slh1s5ob3tkc3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(67));
    gm_b0_1 t4 = gm_f_linef_8ufqgs1_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a1)), ((void *)&gm_tpl4aenjc55fjmk), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ar0alse(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_ar0alse F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdd9j9qgq2abj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b0_1 t4 = gm_f_linef_qk177qj((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplq7vstpm0lgda), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ar0alse_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_ar0alse F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdd9j9qgq2abj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b0_1 t4 = gm_f_linef_qk177qj_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplq7vstpm0lgda), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bav9cte(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_bav9cte F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spmgsv94458ho));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b0_1 t4 = gm_f_linef_386s21n((void *)NULL, cx, NULL, t2, &(*(gm_tojgkug7b9arn *)((uint8_t *)a1)), ((void *)&gm_tple7ipevcaonst), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bav9cte_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_bav9cte F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spmgsv94458ho));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b0_1 t4 = gm_f_linef_386s21n_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tojgkug7b9arn *)((uint8_t *)a1)), ((void *)&gm_tple7ipevcaonst), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_c0cfb71(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_c0cfb71 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7fl8t4aje2e7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(23));
    gm_b0_1 t4 = gm_f_linef_pgpsu01((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tplbmcpcu1c6osb), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_c0cfb71_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_c0cfb71 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7fl8t4aje2e7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(23));
    gm_b0_1 t4 = gm_f_linef_pgpsu01_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tplbmcpcu1c6osb), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_cm3knm8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_cm3knm8 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sanjdmvf4jkel));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(74));
    gm_b0_1 t4 = gm_f_linef_ca85rcs((void *)NULL, cx, NULL, t2, &(*(gm_tl909o4qcusmv *)((uint8_t *)a1)), ((void *)&gm_tpltpdi9dr9uccc), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_cm3knm8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_cm3knm8 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sanjdmvf4jkel));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(74));
    gm_b0_1 t4 = gm_f_linef_ca85rcs_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tl909o4qcusmv *)((uint8_t *)a1)), ((void *)&gm_tpltpdi9dr9uccc), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_di76emp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_di76emp F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqdv9jbtf4ujj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b0_1 t4 = gm_f_linef_sbd4ln9((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tpl9e18q8to9md2), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_di76emp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_di76emp F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqdv9jbtf4ujj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b0_1 t4 = gm_f_linef_sbd4ln9_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tpl9e18q8to9md2), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_dol7o96(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_dol7o96 F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srbvuant59d1s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b0_1 t4 = gm_f_linef_slpvrc7((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpljm82793skdqj), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_dol7o96_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_dol7o96 F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srbvuant59d1s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b0_1 t4 = gm_f_linef_slpvrc7_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpljm82793skdqj), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_feiss5p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_feiss5p F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdtu8c7ni8ljf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_b0_1 t4 = gm_f_linef_8l5kikk((void *)NULL, cx, NULL, t2, &(*(gm_t89vrq05jgle5 *)((uint8_t *)a1)), ((void *)&gm_tpla8ot4g3krbve), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_feiss5p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_feiss5p F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdtu8c7ni8ljf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_b0_1 t4 = gm_f_linef_8l5kikk_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t89vrq05jgle5 *)((uint8_t *)a1)), ((void *)&gm_tpla8ot4g3krbve), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_gjfdarm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_gjfdarm F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se43ddanqan26));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b0_1 t4 = gm_f_linef_msr3bde((void *)NULL, cx, NULL, t2, &(*(gm_tmr5oep1578tb *)((uint8_t *)a1)), ((void *)&gm_tplooqfb0umhrq0), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_gjfdarm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_gjfdarm F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se43ddanqan26));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b0_1 t4 = gm_f_linef_msr3bde_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tmr5oep1578tb *)((uint8_t *)a1)), ((void *)&gm_tplooqfb0umhrq0), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_hs6cbi8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_hs6cbi8 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgu6lo0f3s7dm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(114));
    gm_b0_1 t4 = gm_f_linef_ijq6o5h((void *)NULL, cx, NULL, t2, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a1)), ((void *)&gm_tplcd6nl7u265qf), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_hs6cbi8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_hs6cbi8 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgu6lo0f3s7dm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(114));
    gm_b0_1 t4 = gm_f_linef_ijq6o5h_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a1)), ((void *)&gm_tplcd6nl7u265qf), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i5pgj4l(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_i5pgj4l F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smu4nr5vl9nmm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b0_1 t4 = gm_f_linef_slpvrc7((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl6getk9kgh5bo), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i5pgj4l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_i5pgj4l F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smu4nr5vl9nmm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b0_1 t4 = gm_f_linef_slpvrc7_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl6getk9kgh5bo), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_k9acvu1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_k9acvu1 F;
    void * gm_l0; /* fg */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sk7bri4eh56ps));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b0_1 t4 = gm_f_linef_ro0flsf((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplpfavv7btb1m5), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_k9acvu1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_k9acvu1 F;
    void * gm_l0; /* fg */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sk7bri4eh56ps));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b0_1 t4 = gm_f_linef_ro0flsf_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplpfavv7btb1m5), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ki2goma(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_ki2goma F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4j9ai316781v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(124));
    gm_b0_1 t4 = gm_f_linef_0vclfnn((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplr658bpp0dnar), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ki2goma_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_ki2goma F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4j9ai316781v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(124));
    gm_b0_1 t4 = gm_f_linef_0vclfnn_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplr658bpp0dnar), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_mcgh0ca(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_mcgh0ca F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srmg4242g88aq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
    gm_b0_1 t4 = gm_f_linef_slpvrc7((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplvp8cbldhvmbl), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_mcgh0ca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_mcgh0ca F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srmg4242g88aq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
    gm_b0_1 t4 = gm_f_linef_slpvrc7_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplvp8cbldhvmbl), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_o569kms(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_o569kms F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqng9e86ibuo8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b0_1 t4 = gm_f_linef_8l5kikk((void *)NULL, cx, NULL, t2, &(*(gm_t89vrq05jgle5 *)((uint8_t *)a1)), ((void *)&gm_tplsbregmem9vqn), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_o569kms_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_o569kms F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqng9e86ibuo8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b0_1 t4 = gm_f_linef_8l5kikk_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t89vrq05jgle5 *)((uint8_t *)a1)), ((void *)&gm_tplsbregmem9vqn), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_objd1bd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_objd1bd F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slltll6ecd8rl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b0_1 t4 = gm_f_linef_0kb0k9t((void *)NULL, cx, NULL, t2, &(*(gm_t0j6181meiu4s *)((uint8_t *)a1)), ((void *)&gm_tplpkv0id9984vo), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_objd1bd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_objd1bd F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slltll6ecd8rl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b0_1 t4 = gm_f_linef_0kb0k9t_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t0j6181meiu4s *)((uint8_t *)a1)), ((void *)&gm_tplpkv0id9984vo), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ou0dv81(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_ou0dv81 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc103i8mmkjaq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b0_1 t4 = gm_f_linef_1jnit4p((void *)NULL, cx, NULL, t2, &(*(gm_t89vrq05jgle5 *)((uint8_t *)a1)), ((void *)&gm_tplq0stkp3a31gd), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ou0dv81_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_ou0dv81 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc103i8mmkjaq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b0_1 t4 = gm_f_linef_1jnit4p_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t89vrq05jgle5 *)((uint8_t *)a1)), ((void *)&gm_tplq0stkp3a31gd), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_qno93os(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_qno93os F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3lqm9addfamn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(55));
    gm_b0_1 t4 = gm_f_linef_ao39327((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplkr4062p8a8bi), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_redb2sl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_redb2sl F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se78cvrt2o6gk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(148));
    gm_b0_1 t4 = gm_f_linef_ckq6ifi((void *)NULL, cx, NULL, t2, &(*(gm_tluq8v6le4934 *)((uint8_t *)a1)), ((void *)&gm_tpld76me7t4lkag), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_redb2sl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_redb2sl F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se78cvrt2o6gk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(148));
    gm_b0_1 t4 = gm_f_linef_ckq6ifi_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tluq8v6le4934 *)((uint8_t *)a1)), ((void *)&gm_tpld76me7t4lkag), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rnj05jo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_rnj05jo F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sv50rqlelu9jb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(46));
    gm_b0_1 t4 = gm_f_linef_ao39327((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplo86vjskljqn2), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rnj05jo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_rnj05jo F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sv50rqlelu9jb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(46));
    gm_b0_1 t4 = gm_f_linef_ao39327_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplo86vjskljqn2), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_sk93pav(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_sk93pav F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sadte2ukivobf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b0_1 t4 = gm_f_linef_qd0v194((void *)NULL, cx, NULL, t2, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a1)), ((void *)&gm_tpl3kfnv3qa5itp), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_sk93pav_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_sk93pav F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sadte2ukivobf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b0_1 t4 = gm_f_linef_qd0v194_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a1)), ((void *)&gm_tpl3kfnv3qa5itp), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ssnaj62(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_ssnaj62 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4qqlf0cno16q));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_b0_1 t4 = gm_f_linef_t97l5gi((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tpl51u3ki3ilqou), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ssnaj62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_ssnaj62 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4qqlf0cno16q));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_b0_1 t4 = gm_f_linef_t97l5gi_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tpl51u3ki3ilqou), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_uu8i6ue(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_uu8i6ue F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5ie9tn1qnf6v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b0_1 t4 = gm_f_linef_slpvrc7((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tple6jpca094i2j), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_uu8i6ue_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_uu8i6ue F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5ie9tn1qnf6v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b0_1 t4 = gm_f_linef_slpvrc7_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tple6jpca094i2j), t3);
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
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_bytes_eocneng(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ptr_bytes_eocneng F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t3) + 8) + 8));
    F.ret = t4;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_len_tr8o01v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_safe_slice_len_tr8o01v F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    gm_b16_8 gm_l3; /* n */
    GM_STACK_CHECK(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l2;
    uint8_t t3 = gm_f_is_temp_rrllgdr(t2);
    if (t3) {
        gm_b16_8 t4 = gm_l2;
        gm_l3 = t4;
    } else {
        void * t5 = gm_l0;
        gm_t88rcucg1b7uk t6 = gm_l1;
        gm_b16_8 t7 = gm_l2;
        gm_b16_8 t8 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t5, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t8;
    }
    gm_b16_8 t9 = gm_l3;
    void * t10 = gm_l0;
    uint64_t t11 = gm_f_ptr_bytes_eocneng(t10);
    gm_t3877pk7lv748 t12;
    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t9);
    GM_ST(uint64_t, ((uint8_t *)&t12 + 16), t11);
    gm_b16_8 t13 = gm_f_format_kknqfnf((void *)NULL, cx, NULL, &t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
    F.ret = t14;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_len_tr8o01v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_safe_slice_len_tr8o01v F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    gm_b16_8 gm_l3; /* n */
    GM_STACK_CHECK(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l2;
    uint8_t t3 = gm_f_is_temp_rrllgdr(t2);
    if (t3) {
        gm_b16_8 t4 = gm_l2;
        gm_l3 = t4;
    } else {
        void * t5 = gm_l0;
        gm_t88rcucg1b7uk t6 = gm_l1;
        gm_b16_8 t7 = gm_l2;
        gm_b16_8 t8 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t5, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t8;
    }
    gm_b16_8 t9 = gm_l3;
    void * t10 = gm_l0;
    uint64_t t11 = gm_f_ptr_bytes_eocneng(t10);
    gm_t3877pk7lv748 t12;
    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t9);
    GM_ST(uint64_t, ((uint8_t *)&t12 + 16), t11);
    gm_b16_8 t13 = gm_f_format_kknqfnf_sso7d0d((void *)NULL, cx, NULL, &t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
    F.ret = t14;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_len_a3383br(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_slice_len_a3383br F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* addr */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = gm_f_ptr_bytes_eocneng(t3);
    gm_t3877pk7lv748 t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&t5 + 16), t4);
    gm_b16_8 t6 = gm_f_format_0gjpujh((void *)NULL, cx, NULL, &t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    F.ret = t7;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_len_a3383br_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_slice_len_a3383br F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* addr */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = gm_f_ptr_bytes_eocneng(t3);
    gm_t3877pk7lv748 t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&t5 + 16), t4);
    gm_b16_8 t6 = gm_f_format_0gjpujh_sso7d0d((void *)NULL, cx, NULL, &t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    F.ret = t7;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_ptr_hojfgr5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_slice_ptr_hojfgr5 F;
    gm_b16_8 gm_l0; /* addr */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_7lru3c2((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_ptr_hojfgr5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_slice_ptr_hojfgr5 F;
    gm_b16_8 gm_l0; /* addr */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_7lru3c2_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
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
    gm_t88rcucg1b7uk t9 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t8);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_8ekedsl(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_8ekedsl F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    void * t5 = (void *)(((uint8_t *)t4) + 8);
    gm_t88rcucg1b7uk t6 = gm_f_unit_ty_vgceilu((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = gm_f_zero_tlk13aa((void *)NULL, cx, NULL, t2, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t7;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_8ekedsl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_8ekedsl F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    void * t5 = (void *)(((uint8_t *)t4) + 8);
    gm_t88rcucg1b7uk t6 = gm_f_unit_ty_vgceilu_sso7d0d((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = gm_f_zero_tlk13aa_sso7d0d((void *)NULL, cx, NULL, t2, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t7;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_ty_vgceilu F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_ty_vgceilu F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_9mijhtc(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_usize_ty_9mijhtc F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_9mijhtc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_usize_ty_9mijhtc F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_usize_ty_qnrd30f F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)1ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_usize_ty_qnrd30f F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)1ULL));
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
inline __attribute__((aligned(4))) void gm_f_whole_adt2rgo(void *gm_out, gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_whole_adt2rgo F;
    gm_b16_8 gm_l0; /* name */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgsmfcq937e_10));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tftksr4op114e *)gm_out) + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tftksr4op114e *)gm_out) + 16), t3);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tftksr4op114e *)gm_out) + 32), ((uint64_t)0ULL));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_fn_1cph3fd(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_1cph3fd F;
    gm_b16_8 gm_l0; /* i */
    gm_b16_8 gm_l1; /* x */
    gm_b16_8 gm_l2; /* y */
    GM_STACK_CHECK(&F, 335u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5o0tpv5jka2l gm_l3;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t3 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l8));
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l9));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l16));
    gm_b16_8 t6 = gm_l0;
    gm_b16_8 t7 = gm_f_vec_lane_at_i7st991((void *)NULL, cx, NULL, t2, t3, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t7;
    void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t9 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l8));
    uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l9));
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l17));
    gm_b16_8 t12 = gm_l0;
    gm_b16_8 t13 = gm_f_vec_lane_at_i7st991((void *)NULL, cx, NULL, t8, t9, t10, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t13;
    {
        void * t14 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l0));
        gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l1));
        gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l8));
        gm_ts6oqppjh0ba3 t17 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l3));
        gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l8));
        gm_b16_8 t19 = gm_l1;
        gm_b16_8 t20 = gm_l2;
        gm_f_int_binary_kp3u7i8((void *)&gm_l3, (void *)NULL, cx, NULL, t14, t15, t16, t17, t18, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t21) {
    } else {
        gm_t08olq97rscn3 t22 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l3) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t22);
        goto gm_fdone;
    }
    {
        gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t23);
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
inline __attribute__((aligned(4))) void gm_f_fn_51u60jn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_51u60jn F;
    gm_b16_8 gm_l0; /* i */
    gm_b16_8 gm_l1; /* x */
    gm_b16_8 gm_l2; /* pbv */
    gm_b16_8 gm_l3; /* y */
    gm_b16_8 gm_l4; /* f */
    gm_tuglhjjmj2g58 gm_l5; /* ii */
    gm_b16_8 gm_l6; /* min */
    GM_STACK_CHECK(&F, 856u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqcc6dmlne11b gm_l7;
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t5 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l7));
    uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l8));
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l12));
    gm_b16_8 t8 = gm_l0;
    gm_b16_8 t9 = gm_f_vec_lane_at_i7st991((void *)NULL, cx, NULL, t4, t5, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t9;
    {
        {
            uint8_t t10 = (uint8_t)((((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l13))[16] != 0);
            if (!t10) {
                goto gm_lb2;
            }
            gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l13));
            gm_l2 = t11;
            void * t12 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l7));
            uint64_t t14 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l8));
            gm_b16_8 t15 = gm_l2;
            gm_b16_8 t16 = gm_l0;
            gm_b16_8 t17 = gm_f_vec_lane_at_i7st991((void *)NULL, cx, NULL, t12, t13, t14, t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t17;
            gm_t15hmfia7l7vj t18 = GM_LD(gm_t15hmfia7l7vj, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l3));
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&t18) + 0));
            uint8_t t20 = (uint8_t)((t19 == ((uint8_t)55ULL)));
            gm_t15hmfia7l7vj t21;
            GM_ST(uint8_t, (uint8_t *)&t21 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t21 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t21 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)55ULL));
            if (t20) {
                gm_b16_8 t22;
                GM_ST(void *, (uint8_t *)&t22, (void *)(gm_s12ng38ve3205));
                GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(7));
                gm_l4 = t22;
            } else {
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sgjc0ebf56hf4));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(7));
                gm_l4 = t23;
            }
            {
                void * t24 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l0));
                gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l7));
                gm_b16_8 t26 = gm_l4;
                gm_b16_8 t27 = gm_l1;
                gm_b16_8 t28 = gm_l3;
                gm_tfeab279c16rr t29;
                GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t26);
                GM_ST(gm_b16_8, ((uint8_t *)&t29 + 16), t27);
                GM_ST(gm_b16_8, ((uint8_t *)&t29 + 32), t28);
                gm_b16_8 t30 = gm_f_format_lqnh3lt((void *)NULL, cx, NULL, &t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
                gm_b16_8 t32 = gm_f_float_from_r6b8fu0((void *)NULL, cx, NULL, t24, t25, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t32);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t33 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l0));
        gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l7));
        gm_f_int_info_2tcdf1n((void *)&gm_l7, (void *)NULL, cx, NULL, t33, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
    if (!t35) gm_trap("unwrap of null", gm_src7hmnlrtmirgt, 433, 19);
    gm_tuglhjjmj2g58 t36 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l7));
    gm_l5 = t36;
    {
        void * t37 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l0));
        gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l7));
        gm_tuglhjjmj2g58 t39 = gm_l5;
        gm_tbil905j7kv47 t40;
        gm_f_ii_min_lku7pdi((void *)&t40, (void *)NULL, cx, NULL, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t41 = gm_f_int_lit_ai37456((void *)NULL, cx, NULL, t37, t38, &t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t41;
    }
    {
        void * t42 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l0));
        gm_b16_8 t43 = gm_l1;
        gm_b16_8 t44 = gm_l6;
        gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_vec_minmax_abs_4le8bpj *)((&F.h)->up))->l15));
        gm_tfeab279c16rr t46;
        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t43);
        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 16), t44);
        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 32), t45);
        gm_b0_1 t47 = gm_f_linef_qno93os((void *)NULL, cx, NULL, t42, &t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t48 = gm_l1;
        gm_b16_8 t49 = gm_l1;
        gm_b16_8 t50 = gm_l1;
        gm_tfeab279c16rr t51;
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t48);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 16), t49);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 32), t50);
        gm_b16_8 t52 = gm_f_format_iqjnutf((void *)NULL, cx, NULL, &t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t53);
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
inline __attribute__((aligned(4))) void gm_f_fn_7mvr54f(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_7mvr54f F;
    gm_b16_8 gm_l0; /* i */
    gm_b16_8 gm_l1; /* y */
    GM_STACK_CHECK(&F, 252u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5o0tpv5jka2l gm_l2;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_unary_value_o07noaa *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t3 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vector_unary_value_o07noaa *)((&F.h)->up))->l7));
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_vector_unary_value_o07noaa *)((&F.h)->up))->l8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_vector_unary_value_o07noaa *)((&F.h)->up))->l9));
    gm_b16_8 t6 = gm_l0;
    gm_b16_8 t7 = gm_f_vec_lane_at_i7st991((void *)NULL, cx, NULL, t2, t3, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t7;
    {
        void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_unary_value_o07noaa *)((&F.h)->up))->l0));
        gm_tl874t2atnlh3 t9 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_vector_unary_value_o07noaa *)((&F.h)->up))->l1));
        gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vector_unary_value_o07noaa *)((&F.h)->up))->l7));
        gm_t9qkh0rsooc8d t11;
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)0ULL));
        gm_t88rcucg1b7uk t12 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vector_unary_value_o07noaa *)((&F.h)->up))->l7));
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_sicgmpca63jln));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(1));
        gm_b16_8 t14 = gm_l1;
        gm_ts6oqppjh0ba3 t15;
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 1), t11);
        gm_f_int_binary_kp3u7i8((void *)&gm_l2, (void *)NULL, cx, NULL, t8, t9, t10, t15, t12, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t16) {
    } else {
        gm_t08olq97rscn3 t17 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l2) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t17);
        goto gm_fdone;
    }
    {
        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t18);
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
inline __attribute__((aligned(4))) void gm_f_fn_aoinssl(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_aoinssl F;
    gm_b16_8 gm_l0; /* i */
    gm_b16_8 gm_l1; /* x */
    GM_STACK_CHECK(&F, 251u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5o0tpv5jka2l gm_l2;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t3 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l8));
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l9));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l15));
    gm_b16_8 t6 = gm_l0;
    gm_b16_8 t7 = gm_f_vec_lane_at_i7st991((void *)NULL, cx, NULL, t2, t3, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t7;
    {
        void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l0));
        gm_tl874t2atnlh3 t9 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l1));
        gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l8));
        gm_ts6oqppjh0ba3 t11 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l3));
        gm_t88rcucg1b7uk t12 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l8));
        gm_b16_8 t13 = gm_l1;
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_vector_binary_value_u702bne *)((&F.h)->up))->l5));
        gm_f_int_binary_kp3u7i8((void *)&gm_l2, (void *)NULL, cx, NULL, t8, t9, t10, t11, t12, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t15) {
    } else {
        gm_t08olq97rscn3 t16 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l2) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t16);
        goto gm_fdone;
    }
    {
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t17);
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
inline __attribute__((aligned(4))) void gm_f_fn_sn054ru(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_sn054ru F;
    gm_b16_8 gm_l0; /* i */
    gm_b16_8 gm_l1; /* x */
    gm_tnqk2qt7j42o9 gm_l2; /* <temporary array> */
    gm_tpmdr2hmdhsqr gm_l3; /* <temporary array> */
    GM_STACK_CHECK(&F, 349u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5o0tpv5jka2l gm_l4;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vec_lane_map_3r4ppcn *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t3 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vec_lane_map_3r4ppcn *)((&F.h)->up))->l6) + 8));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_vec_lane_map_3r4ppcn *)((&F.h)->up))->l6) + 16));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_vec_lane_map_3r4ppcn *)((&F.h)->up))->l15));
    gm_b16_8 t6 = gm_l0;
    gm_b16_8 t7 = gm_f_vec_lane_at_i7st991((void *)NULL, cx, NULL, t2, t3, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t7;
    {
        void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_vec_lane_map_3r4ppcn *)((&F.h)->up))->l0));
        gm_tl874t2atnlh3 t9 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_vec_lane_map_3r4ppcn *)((&F.h)->up))->l1));
        gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_vec_lane_map_3r4ppcn *)((&F.h)->up))->l7));
        gm_t15hmfia7l7vj t11 = GM_LD(gm_t15hmfia7l7vj, ((uint8_t *)&((struct gm_fr_vec_lane_map_3r4ppcn *)((&F.h)->up))->l16));
        gm_t88rcucg1b7uk t12 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&((struct gm_fr_vec_lane_map_3r4ppcn *)((&F.h)->up))->l6) + 8));
        gm_tnqk2qt7j42o9 t13;
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t13 + 0), t12);
        gm_l2 = t13;
        void * t14 = (void *)((uint8_t *)&gm_l2);
        uint64_t t15 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(((uint8_t *)t14 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(t15));
        gm_b16_8 t17 = gm_l1;
        gm_tpmdr2hmdhsqr t18;
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 0), t17);
        gm_l3 = t18;
        void * t19 = (void *)((uint8_t *)&gm_l3);
        uint64_t t20 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t19 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
        gm_f_builtin_values_vqetei1((void *)&gm_l4, (void *)NULL, cx, NULL, t8, t9, t10, t11, t16, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t22 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t22) {
    } else {
        gm_t08olq97rscn3 t23 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l4) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t23);
        goto gm_fdone;
    }
    {
        gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t24);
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
__attribute__((aligned(4))) uint8_t gm_f_is_vector_builtin_njc3mga(gm_t15hmfia7l7vj a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_vector_builtin_njc3mga F;
    gm_t15hmfia7l7vj gm_l0; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 62u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    {
        {
            {
                {
                    uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t34 = (uint8_t)(t33 == ((uint8_t)41ULL));
                    if (!t34) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t36 = (uint8_t)(t35 == ((uint8_t)42ULL));
                    if (!t36) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t38 = (uint8_t)(t37 == ((uint8_t)43ULL));
                    if (!t38) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t40 = (uint8_t)(t39 == ((uint8_t)44ULL));
                    if (!t40) {
                        goto gm_lb7;
                    }
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t42 = (uint8_t)(t41 == ((uint8_t)45ULL));
                    if (!t42) {
                        goto gm_lb8;
                    }
                    goto gm_lb3;
                }
gm_lb8:;
                {
                    uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t44 = (uint8_t)(t43 == ((uint8_t)46ULL));
                    if (!t44) {
                        goto gm_lb9;
                    }
                    goto gm_lb3;
                }
gm_lb9:;
                {
                    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t46 = (uint8_t)(t45 == ((uint8_t)47ULL));
                    if (!t46) {
                        goto gm_lb10;
                    }
                    goto gm_lb3;
                }
gm_lb10:;
                {
                    uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t48 = (uint8_t)(t47 == ((uint8_t)48ULL));
                    if (!t48) {
                        goto gm_lb11;
                    }
                    goto gm_lb3;
                }
gm_lb11:;
                {
                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)49ULL));
                    if (!t50) {
                        goto gm_lb12;
                    }
                    goto gm_lb3;
                }
gm_lb12:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l1 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)50ULL));
                    if (!t52) {
                        goto gm_lb15;
                    }
                    goto gm_lb14;
                }
gm_lb15:;
                {
                    uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t54 = (uint8_t)(t53 == ((uint8_t)51ULL));
                    if (!t54) {
                        goto gm_lb16;
                    }
                    goto gm_lb14;
                }
gm_lb16:;
                {
                    uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t56 = (uint8_t)(t55 == ((uint8_t)52ULL));
                    if (!t56) {
                        goto gm_lb17;
                    }
                    goto gm_lb14;
                }
gm_lb17:;
                {
                    uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t58 = (uint8_t)(t57 == ((uint8_t)53ULL));
                    if (!t58) {
                        goto gm_lb18;
                    }
                    goto gm_lb14;
                }
gm_lb18:;
                {
                    uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t60 = (uint8_t)(t59 == ((uint8_t)54ULL));
                    if (!t60) {
                        goto gm_lb19;
                    }
                    goto gm_lb14;
                }
gm_lb19:;
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)55ULL));
                    if (!t62) {
                        goto gm_lb20;
                    }
                    goto gm_lb14;
                }
gm_lb20:;
                {
                    uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t64 = (uint8_t)(t63 == ((uint8_t)56ULL));
                    if (!t64) {
                        goto gm_lb21;
                    }
                    goto gm_lb14;
                }
gm_lb21:;
                {
                    uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t66 = (uint8_t)(t65 == ((uint8_t)57ULL));
                    if (!t66) {
                        goto gm_lb22;
                    }
                    goto gm_lb14;
                }
gm_lb22:;
                {
                    uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t68 = (uint8_t)(t67 == ((uint8_t)58ULL));
                    if (!t68) {
                        goto gm_lb23;
                    }
                    goto gm_lb14;
                }
gm_lb23:;
                {
                    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t70 = (uint8_t)(t69 == ((uint8_t)59ULL));
                    if (!t70) {
                        goto gm_lb24;
                    }
                    goto gm_lb14;
                }
gm_lb24:;
                goto gm_lb13;
            }
gm_lb14:;
            gm_l1 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb13:;
        {
            {
                {
                    uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t72 = (uint8_t)(t71 == ((uint8_t)60ULL));
                    if (!t72) {
                        goto gm_lb27;
                    }
                    goto gm_lb26;
                }
gm_lb27:;
                {
                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)61ULL));
                    if (!t74) {
                        goto gm_lb28;
                    }
                    goto gm_lb26;
                }
gm_lb28:;
                {
                    uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t76 = (uint8_t)(t75 == ((uint8_t)62ULL));
                    if (!t76) {
                        goto gm_lb29;
                    }
                    goto gm_lb26;
                }
gm_lb29:;
                {
                    uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t78 = (uint8_t)(t77 == ((uint8_t)63ULL));
                    if (!t78) {
                        goto gm_lb30;
                    }
                    goto gm_lb26;
                }
gm_lb30:;
                goto gm_lb25;
            }
gm_lb26:;
            gm_l1 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb25:;
        {
            gm_l1 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb31:;
        gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 239, 53);
    }
gm_lb1:;
    uint8_t t79 = gm_l1;
    F.ret = t79;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_blend_2oerv54(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_vec_blend_2oerv54 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* m */
    gm_b16_8 gm_l3; /* a */
    gm_b16_8 gm_l4; /* b */
    gm_tismvprs8r13f gm_l5; /* vp */
    gm_b16_8 gm_l6; /* w */
    gm_b16_8 gm_l7; /* u */
    gm_b16_8 gm_l8; /* s */
    gm_b16_8 gm_l9; /* mm */
    GM_STACK_CHECK(&F, 762u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l5, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    gm_tqs5p4n2tq19v t7;
    GM_ST(uint8_t, ((uint8_t *)&t7), ((uint8_t)1));
    ((uint8_t *)&t7)[1] = 1;
    gm_b16_8 t8 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t4, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t8;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    gm_tqs5p4n2tq19v t12;
    GM_ST(uint8_t, ((uint8_t *)&t12), ((uint8_t)0));
    ((uint8_t *)&t12)[1] = 1;
    gm_b16_8 t13 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t9, t10, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t13;
    void * t14 = gm_l0;
    uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    gm_tqs5p4n2tq19v t17;
    memset(&t17, 0, sizeof t17);
    gm_b16_8 t18 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t14, t15, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t18;
    void * t19 = gm_l0;
    uint32_t t20 = gm_f_fresh_5kokjmg(t19);
    gm_t88rcucg1b7uk t21;
    GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t20);
    gm_b16_8 t22 = gm_f_format_apgk46s((void *)NULL, cx, NULL, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t22;
    {
        void * t23 = gm_l0;
        gm_b16_8 t24 = gm_l7;
        gm_b16_8 t25 = gm_l9;
        gm_b16_8 t26 = gm_l7;
        gm_b16_8 t27 = gm_l2;
        gm_b16_8 t28 = gm_l6;
        gm_tud7oovfvnf43 t29;
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t24);
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 16), t25);
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 32), t26);
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 48), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 64), t28);
        gm_b0_1 t30 = gm_f_linef_di76emp((void *)NULL, cx, NULL, t23, &t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t31 = gm_l8;
        gm_b16_8 t32 = gm_l7;
        gm_b16_8 t33 = gm_l3;
        gm_b16_8 t34 = gm_l9;
        gm_b16_8 t35 = gm_l7;
        gm_b16_8 t36 = gm_l4;
        gm_b16_8 t37 = gm_l9;
        gm_th2d9c7aju8hp t38;
        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 0), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 16), t32);
        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 32), t33);
        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 48), t34);
        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 64), t35);
        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 80), t36);
        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 96), t37);
        gm_b16_8 t39 = gm_f_format_l9df9v3((void *)NULL, cx, NULL, &t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
        F.ret = t40;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_blend_2oerv54_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_vec_blend_2oerv54 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* m */
    gm_b16_8 gm_l3; /* a */
    gm_b16_8 gm_l4; /* b */
    gm_tismvprs8r13f gm_l5; /* vp */
    gm_b16_8 gm_l6; /* w */
    gm_b16_8 gm_l7; /* u */
    gm_b16_8 gm_l8; /* s */
    gm_b16_8 gm_l9; /* mm */
    GM_STACK_CHECK(&F, 762u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l5, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    gm_tqs5p4n2tq19v t7;
    GM_ST(uint8_t, ((uint8_t *)&t7), ((uint8_t)1));
    ((uint8_t *)&t7)[1] = 1;
    gm_b16_8 t8 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t4, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t8;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    gm_tqs5p4n2tq19v t12;
    GM_ST(uint8_t, ((uint8_t *)&t12), ((uint8_t)0));
    ((uint8_t *)&t12)[1] = 1;
    gm_b16_8 t13 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t9, t10, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t13;
    void * t14 = gm_l0;
    uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    gm_tqs5p4n2tq19v t17;
    memset(&t17, 0, sizeof t17);
    gm_b16_8 t18 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t14, t15, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t18;
    void * t19 = gm_l0;
    uint32_t t20 = gm_f_fresh_5kokjmg(t19);
    gm_t88rcucg1b7uk t21;
    GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t20);
    gm_b16_8 t22 = gm_f_format_apgk46s_sso7d0d((void *)NULL, cx, NULL, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t22;
    {
        void * t23 = gm_l0;
        gm_b16_8 t24 = gm_l7;
        gm_b16_8 t25 = gm_l9;
        gm_b16_8 t26 = gm_l7;
        gm_b16_8 t27 = gm_l2;
        gm_b16_8 t28 = gm_l6;
        gm_tud7oovfvnf43 t29;
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t24);
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 16), t25);
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 32), t26);
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 48), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 64), t28);
        gm_b0_1 t30 = gm_f_linef_di76emp_sso7d0d((void *)NULL, cx, NULL, t23, &t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t31 = gm_l8;
        gm_b16_8 t32 = gm_l7;
        gm_b16_8 t33 = gm_l3;
        gm_b16_8 t34 = gm_l9;
        gm_b16_8 t35 = gm_l7;
        gm_b16_8 t36 = gm_l4;
        gm_b16_8 t37 = gm_l9;
        gm_th2d9c7aju8hp t38;
        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 0), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 16), t32);
        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 32), t33);
        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 48), t34);
        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 64), t35);
        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 80), t36);
        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 96), t37);
        gm_b16_8 t39 = gm_f_format_l9df9v3_sso7d0d((void *)NULL, cx, NULL, &t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
        F.ret = t40;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_compare_mask_1e833o5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_vec_compare_mask_1e833o5 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* sym */
    gm_b16_8 gm_l3; /* a */
    gm_b16_8 gm_l4; /* b */
    gm_tismvprs8r13f gm_l5; /* vp */
    void * gm_l6; /* tys */
    gm_t88rcucg1b7uk gm_l7; /* bool_ty */
    gm_b16_8 gm_l8; /* wide */
    gm_b16_8 gm_l9; /* m8 */
    gm_b16_8 gm_l10; /* c */
    GM_STACK_CHECK(&F, 700u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l5, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    gm_l6 = t7;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    void * t10 = (void *)(((uint8_t *)t9) + 8);
    gm_t88rcucg1b7uk t11 = gm_f_bool_ty_kotvo8t((void *)NULL, cx, NULL, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t11;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    gm_tqs5p4n2tq19v t15;
    GM_ST(uint8_t, ((uint8_t *)&t15), ((uint8_t)1));
    ((uint8_t *)&t15)[1] = 1;
    gm_b16_8 t16 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t12, t13, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t16;
    void * t17 = gm_l0;
    uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_t88rcucg1b7uk t19 = gm_l7;
    gm_tqs5p4n2tq19v t20;
    memset(&t20, 0, sizeof t20);
    gm_b16_8 t21 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t17, t18, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t21;
    void * t22 = gm_l0;
    uint32_t t23 = gm_f_fresh_5kokjmg(t22);
    gm_t88rcucg1b7uk t24;
    GM_ST(uint32_t, ((uint8_t *)&t24 + 0), t23);
    gm_b16_8 t25 = gm_f_format_3tnvb6a((void *)NULL, cx, NULL, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t25;
    {
        void * t26 = gm_l0;
        gm_b16_8 t27 = gm_l8;
        gm_b16_8 t28 = gm_l10;
        gm_b16_8 t29 = gm_l8;
        gm_b16_8 t30 = gm_l3;
        gm_b16_8 t31 = gm_l2;
        gm_b16_8 t32 = gm_l4;
        gm_tif3elqk01bdl t33;
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 16), t28);
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 32), t29);
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 48), t30);
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 64), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 80), t32);
        gm_b0_1 t34 = gm_f_linef_c0cfb71((void *)NULL, cx, NULL, t26, &t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t35 = gm_l0;
        void * t36 = gm_l6;
        uint64_t t37 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        gm_t88rcucg1b7uk t38 = gm_l7;
        gm_t88rcucg1b7uk t39 = gm_f_simd_eafgrv9((void *)NULL, cx, NULL, t36, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t40 = gm_l10;
        gm_b16_8 t41 = gm_l9;
        gm_t6j6smj7qoctu t42;
        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t40);
        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 16), t41);
        gm_b16_8 t43 = gm_f_format_f89fec3((void *)NULL, cx, NULL, &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
        gm_b16_8 t45 = gm_f_vec_store_6d0dm94((void *)NULL, cx, NULL, t35, t39, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t45;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_compare_mask_1e833o5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_vec_compare_mask_1e833o5 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* sym */
    gm_b16_8 gm_l3; /* a */
    gm_b16_8 gm_l4; /* b */
    gm_tismvprs8r13f gm_l5; /* vp */
    void * gm_l6; /* tys */
    gm_t88rcucg1b7uk gm_l7; /* bool_ty */
    gm_b16_8 gm_l8; /* wide */
    gm_b16_8 gm_l9; /* m8 */
    gm_b16_8 gm_l10; /* c */
    GM_STACK_CHECK(&F, 700u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l5, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    gm_l6 = t7;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    void * t10 = (void *)(((uint8_t *)t9) + 8);
    gm_t88rcucg1b7uk t11 = gm_f_bool_ty_kotvo8t_sso7d0d((void *)NULL, cx, NULL, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t11;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    gm_tqs5p4n2tq19v t15;
    GM_ST(uint8_t, ((uint8_t *)&t15), ((uint8_t)1));
    ((uint8_t *)&t15)[1] = 1;
    gm_b16_8 t16 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t12, t13, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t16;
    void * t17 = gm_l0;
    uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_t88rcucg1b7uk t19 = gm_l7;
    gm_tqs5p4n2tq19v t20;
    memset(&t20, 0, sizeof t20);
    gm_b16_8 t21 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t17, t18, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t21;
    void * t22 = gm_l0;
    uint32_t t23 = gm_f_fresh_5kokjmg(t22);
    gm_t88rcucg1b7uk t24;
    GM_ST(uint32_t, ((uint8_t *)&t24 + 0), t23);
    gm_b16_8 t25 = gm_f_format_3tnvb6a_sso7d0d((void *)NULL, cx, NULL, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t25;
    {
        void * t26 = gm_l0;
        gm_b16_8 t27 = gm_l8;
        gm_b16_8 t28 = gm_l10;
        gm_b16_8 t29 = gm_l8;
        gm_b16_8 t30 = gm_l3;
        gm_b16_8 t31 = gm_l2;
        gm_b16_8 t32 = gm_l4;
        gm_tif3elqk01bdl t33;
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 16), t28);
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 32), t29);
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 48), t30);
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 64), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 80), t32);
        gm_b0_1 t34 = gm_f_linef_c0cfb71_sso7d0d((void *)NULL, cx, NULL, t26, &t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t35 = gm_l0;
        void * t36 = gm_l6;
        uint64_t t37 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        gm_t88rcucg1b7uk t38 = gm_l7;
        gm_t88rcucg1b7uk t39 = gm_f_simd_eafgrv9_sso7d0d((void *)NULL, cx, NULL, t36, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t40 = gm_l10;
        gm_b16_8 t41 = gm_l9;
        gm_t6j6smj7qoctu t42;
        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t40);
        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 16), t41);
        gm_b16_8 t43 = gm_f_format_f89fec3_sso7d0d((void *)NULL, cx, NULL, &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
        gm_b16_8 t45 = gm_f_vec_store_6d0dm94_sso7d0d((void *)NULL, cx, NULL, t35, t39, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t45;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_compare_vrcged3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_vec_compare_vrcged3 F;
    void * gm_l0; /* fg */
    gm_t15hmfia7l7vj gm_l1; /* op */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* a */
    gm_b16_8 gm_l4; /* b */
    gm_b16_8 gm_l5; /* va */
    gm_b16_8 gm_l6; /* vb */
    gm_b16_8 gm_l7; /* sym */
    GM_STACK_CHECK(&F, 406u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l2;
    gm_b16_8 t11 = gm_l3;
    gm_b16_8 t12 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t12;
    void * t13 = gm_l0;
    gm_t88rcucg1b7uk t14 = gm_l2;
    gm_b16_8 t15 = gm_l4;
    gm_b16_8 t16 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t13, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t16;
    {
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)41ULL));
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19;
            GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sphr6fu31dtrl));
            GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(2));
            gm_l7 = t19;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)42ULL));
            if (!t21) {
                goto gm_lb3;
            }
            gm_b16_8 t22;
            GM_ST(void *, (uint8_t *)&t22, (void *)(gm_stnlf4pvbut1c));
            GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(2));
            gm_l7 = t22;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)43ULL));
            if (!t24) {
                goto gm_lb4;
            }
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_s1f440st4mnkp));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(1));
            gm_l7 = t25;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)44ULL));
            if (!t27) {
                goto gm_lb5;
            }
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_s4g3cajt15dmi));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(2));
            gm_l7 = t28;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)45ULL));
            if (!t30) {
                goto gm_lb6;
            }
            gm_b16_8 t31;
            GM_ST(void *, (uint8_t *)&t31, (void *)(gm_sm5be4659ulci));
            GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(1));
            gm_l7 = t31;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_b16_8 t32;
            GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s02ru83e3fffc));
            GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(2));
            gm_l7 = t32;
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 265, 19);
    }
gm_lb1:;
    void * t33 = gm_l0;
    gm_t88rcucg1b7uk t34 = gm_l2;
    gm_b16_8 t35 = gm_l7;
    gm_b16_8 t36 = gm_l5;
    gm_b16_8 t37 = gm_l6;
    gm_b16_8 t38 = gm_f_vec_compare_mask_1e833o5((void *)NULL, cx, NULL, t33, t34, t35, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_compare_vrcged3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_vec_compare_vrcged3 F;
    void * gm_l0; /* fg */
    gm_t15hmfia7l7vj gm_l1; /* op */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* a */
    gm_b16_8 gm_l4; /* b */
    gm_b16_8 gm_l5; /* va */
    gm_b16_8 gm_l6; /* vb */
    gm_b16_8 gm_l7; /* sym */
    GM_STACK_CHECK(&F, 406u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l2;
    gm_b16_8 t11 = gm_l3;
    gm_b16_8 t12 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t12;
    void * t13 = gm_l0;
    gm_t88rcucg1b7uk t14 = gm_l2;
    gm_b16_8 t15 = gm_l4;
    gm_b16_8 t16 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t16;
    {
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)41ULL));
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19;
            GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sphr6fu31dtrl));
            GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(2));
            gm_l7 = t19;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)42ULL));
            if (!t21) {
                goto gm_lb3;
            }
            gm_b16_8 t22;
            GM_ST(void *, (uint8_t *)&t22, (void *)(gm_stnlf4pvbut1c));
            GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(2));
            gm_l7 = t22;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)43ULL));
            if (!t24) {
                goto gm_lb4;
            }
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_s1f440st4mnkp));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(1));
            gm_l7 = t25;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)44ULL));
            if (!t27) {
                goto gm_lb5;
            }
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_s4g3cajt15dmi));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(2));
            gm_l7 = t28;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)45ULL));
            if (!t30) {
                goto gm_lb6;
            }
            gm_b16_8 t31;
            GM_ST(void *, (uint8_t *)&t31, (void *)(gm_sm5be4659ulci));
            GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(1));
            gm_l7 = t31;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_b16_8 t32;
            GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s02ru83e3fffc));
            GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(2));
            gm_l7 = t32;
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 265, 19);
    }
gm_lb1:;
    void * t33 = gm_l0;
    gm_t88rcucg1b7uk t34 = gm_l2;
    gm_b16_8 t35 = gm_l7;
    gm_b16_8 t36 = gm_l5;
    gm_b16_8 t37 = gm_l6;
    gm_b16_8 t38 = gm_f_vec_compare_mask_1e833o5_sso7d0d((void *)NULL, cx, NULL, t33, t34, t35, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_convert_94b6r5u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_vec_convert_94b6r5u F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* xt */
    gm_b16_8 gm_l3; /* v */
    gm_tismvprs8r13f gm_l4; /* vp */
    gm_b16_8 gm_l5; /* va */
    gm_b16_8 gm_l6; /* tv */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l4, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    void * t4 = gm_l0;
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_b16_8 t6 = gm_l3;
    gm_b16_8 t7 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t7;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
    gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l4) + 8));
    gm_tqs5p4n2tq19v t11;
    memset(&t11, 0, sizeof t11);
    gm_b16_8 t12 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t8, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t12;
    {
        void * t13 = gm_l0;
        gm_t88rcucg1b7uk t14 = gm_l1;
        gm_b16_8 t15 = gm_l5;
        gm_b16_8 t16 = gm_l6;
        gm_t6j6smj7qoctu t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
        gm_b16_8 t18 = gm_f_format_s8juhic((void *)NULL, cx, NULL, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
        gm_b16_8 t20 = gm_f_vec_store_6d0dm94((void *)NULL, cx, NULL, t13, t14, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t20;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_convert_94b6r5u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_vec_convert_94b6r5u F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* xt */
    gm_b16_8 gm_l3; /* v */
    gm_tismvprs8r13f gm_l4; /* vp */
    gm_b16_8 gm_l5; /* va */
    gm_b16_8 gm_l6; /* tv */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l4, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    void * t4 = gm_l0;
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_b16_8 t6 = gm_l3;
    gm_b16_8 t7 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t7;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
    gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l4) + 8));
    gm_tqs5p4n2tq19v t11;
    memset(&t11, 0, sizeof t11);
    gm_b16_8 t12 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t8, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t12;
    {
        void * t13 = gm_l0;
        gm_t88rcucg1b7uk t14 = gm_l1;
        gm_b16_8 t15 = gm_l5;
        gm_b16_8 t16 = gm_l6;
        gm_t6j6smj7qoctu t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
        gm_b16_8 t18 = gm_f_format_s8juhic_sso7d0d((void *)NULL, cx, NULL, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
        gm_b16_8 t20 = gm_f_vec_store_6d0dm94_sso7d0d((void *)NULL, cx, NULL, t13, t14, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t20;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_fill_r7ltf42(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_vec_fill_r7ltf42 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* x */
    gm_tismvprs8r13f gm_l3; /* p */
    gm_b16_8 gm_l4; /* vt */
    GM_STACK_CHECK(&F, 334u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l3, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
    gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l3) + 8));
    gm_tqs5p4n2tq19v t7;
    memset(&t7, 0, sizeof t7);
    gm_b16_8 t8 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t4, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t8;
    {
        void * t9 = gm_l0;
        gm_t88rcucg1b7uk t10 = gm_l1;
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        void * t13 = (void *)(((uint8_t *)t12) + 8);
        gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l3) + 8));
        gm_b16_8 t15 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t16 = gm_l2;
        gm_b16_8 t17 = gm_l4;
        gm_tfeab279c16rr t18;
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 16), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 32), t17);
        gm_b16_8 t19 = gm_f_format_33tbt53((void *)NULL, cx, NULL, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
        gm_b16_8 t21 = gm_f_vec_store_6d0dm94((void *)NULL, cx, NULL, t9, t10, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t21;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_fill_r7ltf42_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_vec_fill_r7ltf42 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* x */
    gm_tismvprs8r13f gm_l3; /* p */
    gm_b16_8 gm_l4; /* vt */
    GM_STACK_CHECK(&F, 334u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l3, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
    gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l3) + 8));
    gm_tqs5p4n2tq19v t7;
    memset(&t7, 0, sizeof t7);
    gm_b16_8 t8 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t4, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t8;
    {
        void * t9 = gm_l0;
        gm_t88rcucg1b7uk t10 = gm_l1;
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        void * t13 = (void *)(((uint8_t *)t12) + 8);
        gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l3) + 8));
        gm_b16_8 t15 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t16 = gm_l2;
        gm_b16_8 t17 = gm_l4;
        gm_tfeab279c16rr t18;
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 16), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 32), t17);
        gm_b16_8 t19 = gm_f_format_33tbt53_sso7d0d((void *)NULL, cx, NULL, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
        gm_b16_8 t21 = gm_f_vec_store_6d0dm94_sso7d0d((void *)NULL, cx, NULL, t9, t10, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t21;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_lane_at_i7st991(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_vec_lane_at_i7st991 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* lane */
    uint64_t gm_l2; /* bytes */
    gm_b16_8 gm_l3; /* p */
    gm_b16_8 gm_l4; /* i */
    gm_b16_8 gm_l5; /* ce */
    GM_STACK_CHECK(&F, 316u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_b16_8 t6 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t6;
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_b16_8 t9 = gm_l5;
    gm_b16_8 t10 = gm_l3;
    gm_b16_8 t11 = gm_l4;
    uint64_t t12 = gm_l2;
    gm_tttl9nsdo1iu6 t13;
    GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t9);
    GM_ST(gm_b16_8, ((uint8_t *)&t13 + 16), t10);
    GM_ST(gm_b16_8, ((uint8_t *)&t13 + 32), t11);
    GM_ST(uint64_t, ((uint8_t *)&t13 + 48), t12);
    gm_b16_8 t14 = gm_f_format_mnm0p9v((void *)NULL, cx, NULL, &t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
    gm_b16_8 t16 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t7, t8, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_lane_at_i7st991_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_vec_lane_at_i7st991 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* lane */
    uint64_t gm_l2; /* bytes */
    gm_b16_8 gm_l3; /* p */
    gm_b16_8 gm_l4; /* i */
    gm_b16_8 gm_l5; /* ce */
    GM_STACK_CHECK(&F, 316u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_b16_8 t6 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t6;
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_b16_8 t9 = gm_l5;
    gm_b16_8 t10 = gm_l3;
    gm_b16_8 t11 = gm_l4;
    uint64_t t12 = gm_l2;
    gm_tttl9nsdo1iu6 t13;
    GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t9);
    GM_ST(gm_b16_8, ((uint8_t *)&t13 + 16), t10);
    GM_ST(gm_b16_8, ((uint8_t *)&t13 + 32), t11);
    GM_ST(uint64_t, ((uint8_t *)&t13 + 48), t12);
    gm_b16_8 t14 = gm_f_format_mnm0p9v_sso7d0d((void *)NULL, cx, NULL, &t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
    gm_b16_8 t16 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t7, t8, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) uint64_t gm_f_vec_lane_bytes_c5pmsp6(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_vec_lane_bytes_c5pmsp6 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* lane */
    uint16_t gm_l2; /* bits */
    uint16_t gm_l3; /* bits */
    GM_STACK_CHECK_SHALLOW(&F, 176u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint64_t gm_l4;
    gm_tlehlk3mrhb8h gm_l5;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    void * t8 = (void *)(((uint8_t *)t7) + 8);
    gm_t88rcucg1b7uk t9 = gm_l1;
    gm_f_kind_ghvav22((void *)&gm_l5, t8, GM_CONV(gm_csguankko4lmhd, t9));
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint16_t t12 = GM_LD(uint16_t, ((((uint8_t *)&gm_l5) + 8) + 2));
            gm_l2 = t12;
            uint16_t t13 = gm_l2;
            uint64_t t14 = (uint64_t)t13;
            if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_src7hmnlrtmirgt, 23, 22);
            uint64_t t15 = (uint64_t)(t14 / ((uint64_t)8ULL));
            gm_l4 = t15;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)3ULL));
            if (!t17) {
                goto gm_lb3;
            }
            uint16_t t18 = GM_LD(uint16_t, (((uint8_t *)&gm_l5) + 8));
            gm_l3 = t18;
            uint16_t t19 = gm_l3;
            uint64_t t20 = (uint64_t)t19;
            if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_src7hmnlrtmirgt, 24, 21);
            uint64_t t21 = (uint64_t)(t20 / ((uint64_t)8ULL));
            gm_l4 = t21;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l4 = ((uint64_t)1ULL);
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 22, 54);
    }
gm_lb1:;
    uint64_t t22 = gm_l4;
    F.ret = t22;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_vec_lane_loop_a3gvooh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_closure a3) {
    struct gm_fr_vec_lane_loop_a3gvooh F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* res_t */
    uint64_t gm_l2; /* n */
    gm_closure gm_l3; /* f */
    gm_tismvprs8r13f gm_l4; /* p */
    gm_b16_8 gm_l5; /* ce */
    gm_b16_8 gm_l6; /* res */
    gm_b16_8 gm_l7; /* i */
    gm_b16_8 gm_l8; /* v */
    GM_STACK_CHECK(&F, 841u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t5o0tpv5jka2l gm_l9;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l4, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_t88rcucg1b7uk t7 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l4) + 8));
    gm_b16_8 t8 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t8;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_b16_8 t11 = gm_f_tmp_uninit_jr39s5u((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t11;
    void * t12 = gm_l0;
    uint32_t t13 = gm_f_fresh_5kokjmg(t12);
    gm_t88rcucg1b7uk t14;
    GM_ST(uint32_t, ((uint8_t *)&t14 + 0), t13);
    gm_b16_8 t15 = gm_f_format_c0h6o29((void *)NULL, cx, NULL, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t15;
    {
        void * t16 = gm_l0;
        gm_b16_8 t17 = gm_l7;
        gm_b16_8 t18 = gm_l7;
        uint64_t t19 = gm_l2;
        gm_b16_8 t20 = gm_l7;
        gm_tmr5oep1578tb t21;
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t17);
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 16), t18);
        GM_ST(uint64_t, ((uint8_t *)&t21 + 32), t19);
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 40), t20);
        gm_b0_1 t22 = gm_f_linef_gjfdarm((void *)NULL, cx, NULL, t16, &t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t23 = gm_l0;
    void * t24 = gm_l0;
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 168));
    uint64_t r26; bool o27 = __builtin_add_overflow(t25, ((uint64_t)1ULL), &r26);
    if (o27) gm_trap("integer overflow in `+`", gm_src7hmnlrtmirgt, 100, 5);
    uint64_t t28 = r26;
    GM_ST(uint64_t, (((uint8_t *)t23) + 168), t28);
    {
        gm_closure t29 = gm_l3;
        gm_b16_8 t30 = gm_l7;
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
        gm_closure t32 = t29;
        gm_node *ccx33 = t32.cx;
        gm_node cn34; { gm_node *f = gm_find(cx, 587034433); if (f) { cn34 = *f; cn34.next = ccx33; ccx33 = &cn34; } }
        gm_node cn35; { gm_node *f = gm_find(cx, 2126215853); if (f) { cn35 = *f; cn35.next = ccx33; ccx33 = &cn35; } }
        void * t36 = t32.code;
        gm_t5o0tpv5jka2l t37;
        if (GM_PTR_TAGGED(t36)) {
            t37 = ((gm_t5o0tpv5jka2l (*)(gm_b16_8))GM_PTR_UNTAG(t36))(t31);
        } else {
            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t36)((void *)&t37, t32.env, ccx33, NULL, t31);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t37;
    }
    uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t38) {
    } else {
        gm_t08olq97rscn3 t39 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l9) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t39);
        goto gm_fdone;
    }
    gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
    gm_l8 = t40;
    {
        void * t41 = gm_l0;
        gm_b16_8 t42 = gm_l5;
        gm_b16_8 t43 = gm_l6;
        gm_b16_8 t44 = gm_l7;
        uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 16));
        gm_b16_8 t46 = gm_l8;
        gm_t89vrq05jgle5 t47;
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t42);
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 16), t43);
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 32), t44);
        GM_ST(uint64_t, ((uint8_t *)&t47 + 48), t45);
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 56), t46);
        gm_b0_1 t48 = gm_f_linef_ou0dv81((void *)NULL, cx, NULL, t41, &t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t49 = gm_l0;
    void * t50 = gm_l0;
    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 168));
    uint64_t x54 = t51;
    uint64_t r52 = (uint64_t)(x54 - ((uint64_t)1ULL)); bool o53 = r52 > x54;
    if (o53) gm_trap("integer overflow in `-`", gm_src7hmnlrtmirgt, 103, 5);
    uint64_t t55 = r52;
    GM_ST(uint64_t, (((uint8_t *)t49) + 168), t55);
    void * t56 = gm_l0;
    gm_b16_8 t57;
    GM_ST(void *, (uint8_t *)&t57, (void *)(gm_s2cuflhqkkuaq));
    GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(1));
    gm_b0_1 t58 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t56, t57);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t59 = gm_l6;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t59);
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
inline __attribute__((aligned(4))) void gm_f_vec_lane_loop_a3gvooh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, gm_closure a3) {
    struct gm_fr_vec_lane_loop_a3gvooh F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* res_t */
    uint64_t gm_l2; /* n */
    gm_closure gm_l3; /* f */
    gm_tismvprs8r13f gm_l4; /* p */
    gm_b16_8 gm_l5; /* ce */
    gm_b16_8 gm_l6; /* res */
    gm_b16_8 gm_l7; /* i */
    gm_b16_8 gm_l8; /* v */
    GM_STACK_CHECK(&F, 841u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t5o0tpv5jka2l gm_l9;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l4, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_t88rcucg1b7uk t7 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l4) + 8));
    gm_b16_8 t8 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t8;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_b16_8 t11 = gm_f_tmp_uninit_jr39s5u_sso7d0d((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t11;
    void * t12 = gm_l0;
    uint32_t t13 = gm_f_fresh_5kokjmg(t12);
    gm_t88rcucg1b7uk t14;
    GM_ST(uint32_t, ((uint8_t *)&t14 + 0), t13);
    gm_b16_8 t15 = gm_f_format_c0h6o29_sso7d0d((void *)NULL, cx, NULL, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t15;
    {
        void * t16 = gm_l0;
        gm_b16_8 t17 = gm_l7;
        gm_b16_8 t18 = gm_l7;
        uint64_t t19 = gm_l2;
        gm_b16_8 t20 = gm_l7;
        gm_tmr5oep1578tb t21;
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t17);
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 16), t18);
        GM_ST(uint64_t, ((uint8_t *)&t21 + 32), t19);
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 40), t20);
        gm_b0_1 t22 = gm_f_linef_gjfdarm_sso7d0d((void *)NULL, cx, NULL, t16, &t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t23 = gm_l0;
    void * t24 = gm_l0;
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 168));
    uint64_t r26; bool o27 = __builtin_add_overflow(t25, ((uint64_t)1ULL), &r26);
    if (o27) gm_trap("integer overflow in `+`", gm_src7hmnlrtmirgt, 100, 5);
    uint64_t t28 = r26;
    GM_ST(uint64_t, (((uint8_t *)t23) + 168), t28);
    {
        gm_closure t29 = gm_l3;
        gm_b16_8 t30 = gm_l7;
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
        gm_closure t32 = t29;
        gm_node *ccx33 = t32.cx;
        gm_node cn34; { gm_node *f = gm_find(cx, 587034433); if (f) { cn34 = *f; cn34.next = ccx33; ccx33 = &cn34; } }
        gm_node cn35; { gm_node *f = gm_find(cx, 2126215853); if (f) { cn35 = *f; cn35.next = ccx33; ccx33 = &cn35; } }
        void * t36 = t32.code;
        gm_t5o0tpv5jka2l t37;
        if (GM_PTR_TAGGED(t36)) {
            t37 = ((gm_t5o0tpv5jka2l (*)(gm_b16_8))GM_PTR_UNTAG(t36))(t31);
        } else {
            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))t36)((void *)&t37, t32.env, ccx33, NULL, t31);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t37;
    }
    uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t38) {
    } else {
        gm_t08olq97rscn3 t39 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l9) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t39);
        goto gm_fdone;
    }
    gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
    gm_l8 = t40;
    {
        void * t41 = gm_l0;
        gm_b16_8 t42 = gm_l5;
        gm_b16_8 t43 = gm_l6;
        gm_b16_8 t44 = gm_l7;
        uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 16));
        gm_b16_8 t46 = gm_l8;
        gm_t89vrq05jgle5 t47;
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t42);
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 16), t43);
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 32), t44);
        GM_ST(uint64_t, ((uint8_t *)&t47 + 48), t45);
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 56), t46);
        gm_b0_1 t48 = gm_f_linef_ou0dv81_sso7d0d((void *)NULL, cx, NULL, t41, &t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t49 = gm_l0;
    void * t50 = gm_l0;
    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 168));
    uint64_t x54 = t51;
    uint64_t r52 = (uint64_t)(x54 - ((uint64_t)1ULL)); bool o53 = r52 > x54;
    if (o53) gm_trap("integer overflow in `-`", gm_src7hmnlrtmirgt, 103, 5);
    uint64_t t55 = r52;
    GM_ST(uint64_t, (((uint8_t *)t49) + 168), t55);
    void * t56 = gm_l0;
    gm_b16_8 t57;
    GM_ST(void *, (uint8_t *)&t57, (void *)(gm_s2cuflhqkkuaq));
    GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(1));
    gm_b0_1 t58 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t56, t57);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t59 = gm_l6;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t59);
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
__attribute__((aligned(4))) void gm_f_vec_lane_map_3r4ppcn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5) {
    struct gm_fr_vec_lane_map_3r4ppcn F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t9qkh0rsooc8d gm_l3; /* lop */
    gm_t88rcucg1b7uk gm_l4; /* xt */
    gm_b16_8 gm_l5; /* v */
    gm_b16_8 gm_l8; /* va */
    gm_b16_8 gm_l9; /* tv */
    gm_b16_8 gm_l10; /* fn_name */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    GM_STACK_CHECK(&F, 1189u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tismvprs8r13f gm_l17;
    gm_t5o0tpv5jka2l gm_l18;
    {
        void * t9 = F.l0;
        gm_t88rcucg1b7uk t10 = gm_l4;
        gm_tismvprs8r13f t11;
        gm_f_vec_parts_srl0rr9((void *)&t11, t9, GM_CONV(gm_csguankko4lmhd, t10));
        F.l6 = t11;
    }
    {
        void * t12 = F.l0;
        gm_t88rcucg1b7uk t13 = gm_l2;
        gm_f_vec_parts_srl0rr9((void *)&gm_l17, t12, GM_CONV(gm_csguankko4lmhd, t13));
    }
    gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l17) + 8));
    F.l7 = t14;
    {
        {
            gm_t9qkh0rsooc8d t15 = gm_l3;
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&t15) + 0));
            uint8_t t17 = (uint8_t)((t16 == ((uint8_t)0ULL)));
            if (!t17) {
                goto gm_lb2;
            }
            uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
            uint8_t t19 = (t18 <= ((uint64_t)16ULL));
            if (!t19) {
                goto gm_lb2;
            }
            {
                void * t20 = F.l0;
                void * t21 = GM_LD(void *, ((uint8_t *)t20));
                void * t22 = (void *)(((uint8_t *)t21) + 8);
                gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 8));
                gm_tlehlk3mrhb8h t24;
                gm_f_kind_ghvav22((void *)&t24, t22, GM_CONV(gm_csguankko4lmhd, t23));
                gm_tlehlk3mrhb8h t25;
                memset(&t25, 0, sizeof t25);
                GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)3ULL));
                GM_ST(uint16_t, ((uint8_t *)&t25 + 8), ((uint16_t)32ULL));
                gm_tlehlk3mrhb8h t26;
                memset(&t26, 0, sizeof t26);
                GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)3ULL));
                GM_ST(uint16_t, ((uint8_t *)&t26 + 8), ((uint16_t)64ULL));
                gm_tgepqu6jc57fg t27;
                GM_ST(gm_tlehlk3mrhb8h, ((uint8_t *)&t27 + 0), t25);
                GM_ST(gm_tlehlk3mrhb8h, ((uint8_t *)&t27 + 56), t26);
                uint8_t t28 = 0;
                if (gm_eqk8j2lmau4l(((uint8_t *)&t27) + 0, ((uint8_t *)&t24))) t28 = 1;
                if (gm_eqk8j2lmau4l(((uint8_t *)&t27) + 56, ((uint8_t *)&t24))) t28 = 1;
                uint8_t t29 = (uint8_t)(t28);
                if (!t29) {
                    goto gm_lb2;
                }
            }
            void * t30 = F.l0;
            gm_t88rcucg1b7uk t31 = gm_l4;
            gm_b16_8 t32 = gm_l5;
            gm_b16_8 t33 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t30, t31, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t33;
            void * t34 = F.l0;
            uint64_t t35 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
            gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 8));
            gm_tqs5p4n2tq19v t37;
            memset(&t37, 0, sizeof t37);
            gm_b16_8 t38 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t34, t35, t36, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t38;
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 16));
            uint8_t t40 = ((t39 == ((uint64_t)4ULL)));
            if (t40) {
                gm_b16_8 t41;
                GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s63o5blu3j46d));
                GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(15));
                gm_l10 = t41;
            } else {
                gm_b16_8 t42;
                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_s565fgm0tsngr));
                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(14));
                gm_l10 = t42;
            }
            {
                gm_trqfvmjtt4sij t43;
                gm_f_list_epvducg((void *)&t43, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l11 = t43;
            }
            gm_l13 = ((uint64_t)0ULL);
            uint64_t t44 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
            gm_l12 = t44;
            {
                for (;;) {
                    uint64_t t46 = gm_l13;
                    uint64_t t47 = gm_l12;
                    uint8_t t48 = (t46 < t47);
                    if (!t48) {
                        goto gm_lb3;
                    }
                    {
                        {
                            {
                                uint64_t t49 = gm_l13;
                                gm_l14 = t49;
                                void * t50 = (void *)((uint8_t *)&F.l11);
                                gm_b16_8 t51 = gm_l10;
                                gm_b16_8 t52 = gm_l8;
                                uint64_t t53 = gm_l14;
                                gm_tftksr4op114e t54;
                                GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t51);
                                GM_ST(gm_b16_8, ((uint8_t *)&t54 + 16), t52);
                                GM_ST(uint64_t, ((uint8_t *)&t54 + 32), t53);
                                gm_b16_8 t55 = gm_f_format_onjutb3((void *)NULL, cx, NULL, &t54);
                                if (gm_unw.kind) {
                                    goto gm_ll45;
                                }
                                gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                                gm_b0_1 t57 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t50, t56);
                                if (gm_unw.kind) {
                                    goto gm_ll45;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 478, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t58 = gm_l13;
                    uint64_t t59 = (uint64_t)((uint64_t)t58 + (uint64_t)((uint64_t)1ULL));
                    gm_l13 = t59;
                }
            }
            goto gm_ls60;
gm_ll45:;
            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb3; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb5; }
            }
            goto gm_lad;
gm_ls60:;
gm_lb3:;
            {
                void * t61 = F.l0;
                gm_t88rcucg1b7uk t62 = gm_l2;
                gm_b16_8 t63 = gm_l9;
                gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
                gm_b16_8 t66;
                GM_ST(void *, (uint8_t *)&t66, (void *)(gm_sg5gdnrith2i6));
                GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(2));
                gm_b16_8 t67 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t65, t66);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t68;
                GM_ST(gm_b16_8, ((uint8_t *)&t68 + 0), t63);
                GM_ST(gm_b16_8, ((uint8_t *)&t68 + 16), t67);
                gm_b16_8 t69 = gm_f_format_1pvcbbg((void *)NULL, cx, NULL, &t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&t69));
                gm_b16_8 t71 = gm_f_vec_store_6d0dm94((void *)NULL, cx, NULL, t61, t62, t70);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t71);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t72 = F.l0;
    gm_t88rcucg1b7uk t73 = gm_l4;
    gm_b16_8 t74 = gm_l5;
    gm_b16_8 t75 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t72, t73, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l15 = t75;
    gm_t9qkh0rsooc8d t76 = gm_l3;
    gm_t15hmfia7l7vj t77 = gm_f_lane_scalar_hgnqjfe(t76);
    F.l16 = t77;
    {
        void * t78 = F.l0;
        gm_t88rcucg1b7uk t79 = gm_l2;
        uint64_t t80 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
        gm_closure t81 = ((gm_closure){(void *)gm_f_fn_sn054ru, (void *)&F.h, cx});
        gm_f_vec_lane_loop_a3gvooh((void *)&gm_l18, (void *)NULL, cx, NULL, t78, t79, t80, t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t82 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
    if (t82) {
    } else {
        gm_t08olq97rscn3 t83 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l18) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t83);
        goto gm_fdone;
    }
    {
        gm_b16_8 t84 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t84);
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
__attribute__((aligned(4))) void gm_f_vec_lane_map_3r4ppcn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5) {
    struct gm_fr_vec_lane_map_3r4ppcn F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t9qkh0rsooc8d gm_l3; /* lop */
    gm_t88rcucg1b7uk gm_l4; /* xt */
    gm_b16_8 gm_l5; /* v */
    gm_b16_8 gm_l8; /* va */
    gm_b16_8 gm_l9; /* tv */
    gm_b16_8 gm_l10; /* fn_name */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    GM_STACK_CHECK(&F, 1189u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tismvprs8r13f gm_l17;
    gm_t5o0tpv5jka2l gm_l18;
    {
        void * t9 = F.l0;
        gm_t88rcucg1b7uk t10 = gm_l4;
        gm_tismvprs8r13f t11;
        gm_f_vec_parts_srl0rr9((void *)&t11, t9, GM_CONV(gm_csguankko4lmhd, t10));
        F.l6 = t11;
    }
    {
        void * t12 = F.l0;
        gm_t88rcucg1b7uk t13 = gm_l2;
        gm_f_vec_parts_srl0rr9((void *)&gm_l17, t12, GM_CONV(gm_csguankko4lmhd, t13));
    }
    gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l17) + 8));
    F.l7 = t14;
    {
        {
            gm_t9qkh0rsooc8d t15 = gm_l3;
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&t15) + 0));
            uint8_t t17 = (uint8_t)((t16 == ((uint8_t)0ULL)));
            if (!t17) {
                goto gm_lb2;
            }
            uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
            uint8_t t19 = (t18 <= ((uint64_t)16ULL));
            if (!t19) {
                goto gm_lb2;
            }
            {
                void * t20 = F.l0;
                void * t21 = GM_LD(void *, ((uint8_t *)t20));
                void * t22 = (void *)(((uint8_t *)t21) + 8);
                gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 8));
                gm_tlehlk3mrhb8h t24;
                gm_f_kind_ghvav22((void *)&t24, t22, GM_CONV(gm_csguankko4lmhd, t23));
                gm_tlehlk3mrhb8h t25;
                memset(&t25, 0, sizeof t25);
                GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)3ULL));
                GM_ST(uint16_t, ((uint8_t *)&t25 + 8), ((uint16_t)32ULL));
                gm_tlehlk3mrhb8h t26;
                memset(&t26, 0, sizeof t26);
                GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)3ULL));
                GM_ST(uint16_t, ((uint8_t *)&t26 + 8), ((uint16_t)64ULL));
                gm_tgepqu6jc57fg t27;
                GM_ST(gm_tlehlk3mrhb8h, ((uint8_t *)&t27 + 0), t25);
                GM_ST(gm_tlehlk3mrhb8h, ((uint8_t *)&t27 + 56), t26);
                uint8_t t28 = 0;
                if (gm_eqk8j2lmau4l(((uint8_t *)&t27) + 0, ((uint8_t *)&t24))) t28 = 1;
                if (gm_eqk8j2lmau4l(((uint8_t *)&t27) + 56, ((uint8_t *)&t24))) t28 = 1;
                uint8_t t29 = (uint8_t)(t28);
                if (!t29) {
                    goto gm_lb2;
                }
            }
            void * t30 = F.l0;
            gm_t88rcucg1b7uk t31 = gm_l4;
            gm_b16_8 t32 = gm_l5;
            gm_b16_8 t33 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t30, t31, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t33;
            void * t34 = F.l0;
            uint64_t t35 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
            gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 8));
            gm_tqs5p4n2tq19v t37;
            memset(&t37, 0, sizeof t37);
            gm_b16_8 t38 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t34, t35, t36, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t38;
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 16));
            uint8_t t40 = ((t39 == ((uint64_t)4ULL)));
            if (t40) {
                gm_b16_8 t41;
                GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s63o5blu3j46d));
                GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(15));
                gm_l10 = t41;
            } else {
                gm_b16_8 t42;
                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_s565fgm0tsngr));
                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(14));
                gm_l10 = t42;
            }
            {
                gm_trqfvmjtt4sij t43;
                gm_f_list_epvducg_sso7d0d((void *)&t43, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l11 = t43;
            }
            gm_l13 = ((uint64_t)0ULL);
            uint64_t t44 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
            gm_l12 = t44;
            {
                for (;;) {
                    uint64_t t46 = gm_l13;
                    uint64_t t47 = gm_l12;
                    uint8_t t48 = (t46 < t47);
                    if (!t48) {
                        goto gm_lb3;
                    }
                    {
                        {
                            {
                                uint64_t t49 = gm_l13;
                                gm_l14 = t49;
                                void * t50 = (void *)((uint8_t *)&F.l11);
                                gm_b16_8 t51 = gm_l10;
                                gm_b16_8 t52 = gm_l8;
                                uint64_t t53 = gm_l14;
                                gm_tftksr4op114e t54;
                                GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t51);
                                GM_ST(gm_b16_8, ((uint8_t *)&t54 + 16), t52);
                                GM_ST(uint64_t, ((uint8_t *)&t54 + 32), t53);
                                gm_b16_8 t55 = gm_f_format_onjutb3_sso7d0d((void *)NULL, cx, NULL, &t54);
                                if (gm_unw.kind) {
                                    goto gm_ll45;
                                }
                                gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                                gm_b0_1 t57 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t50, t56);
                                if (gm_unw.kind) {
                                    goto gm_ll45;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 478, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t58 = gm_l13;
                    uint64_t t59 = (uint64_t)((uint64_t)t58 + (uint64_t)((uint64_t)1ULL));
                    gm_l13 = t59;
                }
            }
            goto gm_ls60;
gm_ll45:;
            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb3; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb5; }
            }
            goto gm_lad;
gm_ls60:;
gm_lb3:;
            {
                void * t61 = F.l0;
                gm_t88rcucg1b7uk t62 = gm_l2;
                gm_b16_8 t63 = gm_l9;
                gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
                gm_b16_8 t66;
                GM_ST(void *, (uint8_t *)&t66, (void *)(gm_sg5gdnrith2i6));
                GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(2));
                gm_b16_8 t67 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t65, t66);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t68;
                GM_ST(gm_b16_8, ((uint8_t *)&t68 + 0), t63);
                GM_ST(gm_b16_8, ((uint8_t *)&t68 + 16), t67);
                gm_b16_8 t69 = gm_f_format_1pvcbbg_sso7d0d((void *)NULL, cx, NULL, &t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&t69));
                gm_b16_8 t71 = gm_f_vec_store_6d0dm94_sso7d0d((void *)NULL, cx, NULL, t61, t62, t70);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t71);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t72 = F.l0;
    gm_t88rcucg1b7uk t73 = gm_l4;
    gm_b16_8 t74 = gm_l5;
    gm_b16_8 t75 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t72, t73, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l15 = t75;
    gm_t9qkh0rsooc8d t76 = gm_l3;
    gm_t15hmfia7l7vj t77 = gm_f_lane_scalar_hgnqjfe(t76);
    F.l16 = t77;
    {
        void * t78 = F.l0;
        gm_t88rcucg1b7uk t79 = gm_l2;
        uint64_t t80 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
        gm_closure t81 = ((gm_closure){(void *)gm_f_fn_sn054ru, (void *)&F.h, cx});
        gm_f_vec_lane_loop_a3gvooh_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t78, t79, t80, t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t82 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
    if (t82) {
    } else {
        gm_t08olq97rscn3 t83 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l18) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t83);
        goto gm_fdone;
    }
    {
        gm_b16_8 t84 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t84);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_load_8m1nglt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_vec_load_8m1nglt F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    gm_tismvprs8r13f gm_l3; /* p */
    gm_b16_8 gm_l4; /* vt */
    gm_b16_8 gm_l5; /* pa */
    gm_b16_8 gm_l6; /* name */
    GM_STACK_CHECK(&F, 458u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l3, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
    gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l3) + 8));
    gm_tqs5p4n2tq19v t7;
    memset(&t7, 0, sizeof t7);
    gm_b16_8 t8 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t4, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t8;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_b16_8 t11 = gm_l2;
    gm_b16_8 t12 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t12;
    void * t13 = gm_l0;
    uint32_t t14 = gm_f_fresh_5kokjmg(t13);
    gm_t88rcucg1b7uk t15;
    GM_ST(uint32_t, ((uint8_t *)&t15 + 0), t14);
    gm_b16_8 t16 = gm_f_format_1mojd22((void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t16;
    {
        void * t17 = gm_l0;
        gm_b16_8 t18 = gm_l4;
        gm_b16_8 t19 = gm_l6;
        gm_b16_8 t20 = gm_l6;
        gm_b16_8 t21 = gm_l5;
        gm_b16_8 t22 = gm_l6;
        gm_tud7oovfvnf43 t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t18);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t19);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 32), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 48), t21);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 64), t22);
        gm_b0_1 t24 = gm_f_linef_5476lg2((void *)NULL, cx, NULL, t17, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t25 = gm_l6;
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
    F.ret = t26;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_load_8m1nglt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_vec_load_8m1nglt F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    gm_tismvprs8r13f gm_l3; /* p */
    gm_b16_8 gm_l4; /* vt */
    gm_b16_8 gm_l5; /* pa */
    gm_b16_8 gm_l6; /* name */
    GM_STACK_CHECK(&F, 458u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l3, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
    gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l3) + 8));
    gm_tqs5p4n2tq19v t7;
    memset(&t7, 0, sizeof t7);
    gm_b16_8 t8 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t4, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t8;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_b16_8 t11 = gm_l2;
    gm_b16_8 t12 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t12;
    void * t13 = gm_l0;
    uint32_t t14 = gm_f_fresh_5kokjmg(t13);
    gm_t88rcucg1b7uk t15;
    GM_ST(uint32_t, ((uint8_t *)&t15 + 0), t14);
    gm_b16_8 t16 = gm_f_format_1mojd22_sso7d0d((void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t16;
    {
        void * t17 = gm_l0;
        gm_b16_8 t18 = gm_l4;
        gm_b16_8 t19 = gm_l6;
        gm_b16_8 t20 = gm_l6;
        gm_b16_8 t21 = gm_l5;
        gm_b16_8 t22 = gm_l6;
        gm_tud7oovfvnf43 t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t18);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t19);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 32), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 48), t21);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 64), t22);
        gm_b0_1 t24 = gm_f_linef_5476lg2_sso7d0d((void *)NULL, cx, NULL, t17, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t25 = gm_l6;
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
    F.ret = t26;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_load_store_ng9gfpc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5) {
    struct gm_fr_vec_load_store_ng9gfpc F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t15hmfia7l7vj gm_l3; /* op */
    gm_b16_8 gm_l4; /* tys */
    gm_b16_8 gm_l5; /* vals */
    uint8_t gm_l6; /* is_load */
    gm_t88rcucg1b7uk gm_l7; /* vt */
    uint64_t gm_l8; /* k */
    gm_tismvprs8r13f gm_l9; /* vp */
    uint64_t gm_l10; /* n */
    gm_b16_8 gm_l11; /* loc */
    uint64_t gm_l12; /* size */
    gm_b16_8 gm_l13; /* sp */
    gm_b16_8 gm_l14; /* len */
    gm_b16_8 gm_l15; /* what */
    gm_b16_8 gm_l16; /* pv */
    gm_b16_8 gm_l17; /* res */
    gm_b16_8 gm_l18; /* ps */
    gm_b16_8 gm_l19; /* p */
    gm_b16_8 gm_l20; /* len */
    gm_b16_8 gm_l21; /* what */
    gm_b16_8 gm_l22; /* pv */
    gm_b16_8 gm_l23; /* res */
    GM_STACK_CHECK(&F, 2330u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t15hmfia7l7vj t2 = gm_l3;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)&t2) + 0));
    uint8_t t4 = (uint8_t)((t3 == ((uint8_t)62ULL)));
    gm_t15hmfia7l7vj t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)62ULL));
    gm_l6 = t4;
    uint8_t t6 = gm_l6;
    if (t6) {
        gm_t88rcucg1b7uk t7 = gm_l2;
        gm_l7 = t7;
    } else {
        void * t8 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t9, gm_src7hmnlrtmirgt, 547, 32);
        gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t8) + (uintptr_t)((uint64_t)0ULL) * 4));
        gm_l7 = t10;
    }
    uint8_t t11 = gm_l6;
    if (t11) {
        gm_l8 = ((uint64_t)0ULL);
    } else {
        gm_l8 = ((uint64_t)1ULL);
    }
    {
        void * t12 = gm_l0;
        gm_t88rcucg1b7uk t13 = gm_l7;
        gm_f_vec_parts_srl0rr9((void *)&gm_l9, t12, GM_CONV(gm_csguankko4lmhd, t13));
    }
    uint64_t t14 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
    gm_l10 = t14;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    gm_tl874t2atnlh3 t17 = gm_l1;
    gm_b16_8 t18 = gm_f_src_loc_lrhtj7i((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t18;
    uint64_t t19 = gm_l10;
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 16));
    uint64_t r21; bool o22 = __builtin_mul_overflow(t19, t20, &r21);
    if (o22) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 552, 13);
    uint64_t t23 = r21;
    gm_l12 = t23;
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t25) + 1240) + 2));
    if (t26) {
        void * t27 = gm_l0;
        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t30 = gm_l8;
        if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_src7hmnlrtmirgt, 554, 33);
        gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
        void * t32 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t34 = gm_l8;
        if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_src7hmnlrtmirgt, 554, 41);
        gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t32) + (uintptr_t)t34 * 16));
        gm_b16_8 t36 = gm_f_safe_slice_ptr_ts9m8if((void *)NULL, cx, NULL, t27, t31, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t36;
        void * t37 = gm_l0;
        void * t38 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t40 = gm_l8;
        if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_src7hmnlrtmirgt, 555, 34);
        gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t38) + (uintptr_t)t40 * 4));
        void * t42 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t44 = gm_l8;
        if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_src7hmnlrtmirgt, 555, 42);
        gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t42) + (uintptr_t)t44 * 16));
        gm_b16_8 t46 = gm_f_safe_slice_len_tr8o01v((void *)NULL, cx, NULL, t37, t41, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = t46;
        void * t47 = gm_l0;
        void * t48 = GM_LD(void *, ((uint8_t *)t47));
        uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)t48) + 1240));
        if (t49) {
            uint8_t t50 = gm_l6;
            if (t50) {
                gm_b16_8 t51;
                GM_ST(void *, (uint8_t *)&t51, (void *)(gm_sqfrv3g5v9m2n));
                GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(4));
                gm_l15 = t51;
            } else {
                gm_b16_8 t52;
                GM_ST(void *, (uint8_t *)&t52, (void *)(gm_s0ugop4l95o1j));
                GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(5));
                gm_l15 = t52;
            }
            void * t53 = gm_l0;
            gm_b16_8 t54 = gm_l14;
            uint64_t t55 = gm_l10;
            gm_b16_8 t56 = gm_l15;
            uint64_t t57 = gm_l10;
            gm_b16_8 t58 = gm_l14;
            gm_b16_8 t59 = gm_l11;
            gm_ttq7m9ctqad93 t60;
            GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t54);
            GM_ST(uint64_t, ((uint8_t *)&t60 + 16), t55);
            GM_ST(gm_b16_8, ((uint8_t *)&t60 + 24), t56);
            GM_ST(uint64_t, ((uint8_t *)&t60 + 40), t57);
            GM_ST(gm_b16_8, ((uint8_t *)&t60 + 48), t58);
            GM_ST(gm_b16_8, ((uint8_t *)&t60 + 64), t59);
            gm_b0_1 t61 = gm_f_linef_7e7j1ug((void *)NULL, cx, NULL, t53, &t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t62 = gm_l6;
        uint8_t t63 = (uint8_t)!t62;
        if (t63) {
            void * t64 = gm_l0;
            gm_t88rcucg1b7uk t65 = gm_l7;
            void * t66 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t67)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t67, gm_src7hmnlrtmirgt, 561, 34);
            gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)t66) + (uintptr_t)((uint64_t)0ULL) * 16));
            gm_b16_8 t69 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t64, t65, t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t69;
            {
                void * t70 = gm_l0;
                void * t71 = gm_l0;
                gm_b16_8 t72;
                GM_ST(void *, (uint8_t *)&t72, (void *)(gm_s8is4n14q2tho));
                GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(11));
                void * t73 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t75 = gm_l8;
                if ((uintptr_t)t75 >= (uintptr_t)(t74)) gm_trap_index((uintptr_t)t75, t74, gm_src7hmnlrtmirgt, 562, 96);
                gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)t73) + (uintptr_t)t75 * 16));
                gm_tnpifv20irnph t77;
                GM_ST(gm_b16_8, ((uint8_t *)&t77 + 0), t76);
                gm_b16_8 t78 = gm_f_format_hcca65h((void *)NULL, cx, NULL, t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
                gm_tftksr4op114e t80;
                gm_f_whole_adt2rgo((void *)&t80, t79);
                gm_b16_8 t81 = gm_f_safe_call_u5ruik1((void *)NULL, cx, NULL, t71, t72, &t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t82 = gm_l13;
                gm_b16_8 t83 = gm_l16;
                uint64_t t84 = gm_l12;
                gm_b16_8 t85 = gm_l11;
                gm_t89vrq05jgle5 t86;
                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 0), t81);
                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 16), t82);
                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 32), t83);
                GM_ST(uint64_t, ((uint8_t *)&t86 + 48), t84);
                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 56), t85);
                gm_b0_1 t87 = gm_f_linef_o569kms((void *)NULL, cx, NULL, t70, &t86);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t88 = gm_l0;
            gm_b16_8 t89 = gm_f_unit_8ekedsl((void *)NULL, cx, NULL, t88);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t89;
            goto gm_fret;
        }
        void * t90 = gm_l0;
        gm_t88rcucg1b7uk t91 = gm_l7;
        gm_b16_8 t92 = gm_f_tmp_uninit_jr39s5u((void *)NULL, cx, NULL, t90, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t92;
        {
            void * t93 = gm_l0;
            void * t94 = gm_l0;
            gm_b16_8 t95;
            GM_ST(void *, (uint8_t *)&t95, (void *)(gm_smumnu530ub6a));
            GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(10));
            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint64_t t98 = gm_l8;
            if ((uintptr_t)t98 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t98, t97, gm_src7hmnlrtmirgt, 566, 92);
            gm_b16_8 t99 = GM_LD(gm_b16_8, (((uint8_t *)t96) + (uintptr_t)t98 * 16));
            gm_tnpifv20irnph t100;
            GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t99);
            gm_b16_8 t101 = gm_f_format_hcca65h((void *)NULL, cx, NULL, t100);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
            gm_tftksr4op114e t103;
            gm_f_whole_adt2rgo((void *)&t103, t102);
            gm_b16_8 t104 = gm_f_safe_call_u5ruik1((void *)NULL, cx, NULL, t94, t95, &t103);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t105 = gm_l13;
            gm_b16_8 t106 = gm_l17;
            uint64_t t107 = gm_l12;
            gm_b16_8 t108 = gm_l11;
            gm_t89vrq05jgle5 t109;
            GM_ST(gm_b16_8, ((uint8_t *)&t109 + 0), t104);
            GM_ST(gm_b16_8, ((uint8_t *)&t109 + 16), t105);
            GM_ST(gm_b16_8, ((uint8_t *)&t109 + 32), t106);
            GM_ST(uint64_t, ((uint8_t *)&t109 + 48), t107);
            GM_ST(gm_b16_8, ((uint8_t *)&t109 + 56), t108);
            gm_b0_1 t110 = gm_f_linef_feiss5p((void *)NULL, cx, NULL, t93, &t109);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        gm_b16_8 t111 = gm_l17;
        F.ret = t111;
        goto gm_fret;
    }
    void * t112 = gm_l0;
    void * t113 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t115 = gm_l8;
    if ((uintptr_t)t115 >= (uintptr_t)(t114)) gm_trap_index((uintptr_t)t115, t114, gm_src7hmnlrtmirgt, 569, 22);
    gm_t88rcucg1b7uk t116 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t113) + (uintptr_t)t115 * 4));
    void * t117 = GM_LD(void *, ((uint8_t *)&gm_l5));
    uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t119 = gm_l8;
    if ((uintptr_t)t119 >= (uintptr_t)(t118)) gm_trap_index((uintptr_t)t119, t118, gm_src7hmnlrtmirgt, 569, 30);
    gm_b16_8 t120 = GM_LD(gm_b16_8, (((uint8_t *)t117) + (uintptr_t)t119 * 16));
    gm_b16_8 t121 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t112, t116, t120);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l18 = t121;
    gm_b16_8 t122 = gm_l18;
    gm_b16_8 t123 = gm_f_slice_ptr_hojfgr5((void *)NULL, cx, NULL, t122);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l19 = t123;
    void * t124 = gm_l0;
    gm_b16_8 t125 = gm_l18;
    gm_b16_8 t126 = gm_f_slice_len_a3383br((void *)NULL, cx, NULL, t124, t125);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l20 = t126;
    void * t127 = gm_l0;
    void * t128 = GM_LD(void *, ((uint8_t *)t127));
    uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)t128) + 1240));
    if (t129) {
        uint8_t t130 = gm_l6;
        if (t130) {
            gm_b16_8 t131;
            GM_ST(void *, (uint8_t *)&t131, (void *)(gm_sqfrv3g5v9m2n));
            GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(4));
            gm_l21 = t131;
        } else {
            gm_b16_8 t132;
            GM_ST(void *, (uint8_t *)&t132, (void *)(gm_s0ugop4l95o1j));
            GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(5));
            gm_l21 = t132;
        }
        void * t133 = gm_l0;
        gm_b16_8 t134 = gm_l20;
        uint64_t t135 = gm_l10;
        gm_b16_8 t136 = gm_l21;
        uint64_t t137 = gm_l10;
        gm_b16_8 t138 = gm_l20;
        gm_b16_8 t139 = gm_l11;
        gm_ttq7m9ctqad93 t140;
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 0), t134);
        GM_ST(uint64_t, ((uint8_t *)&t140 + 16), t135);
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 24), t136);
        GM_ST(uint64_t, ((uint8_t *)&t140 + 40), t137);
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 48), t138);
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 64), t139);
        gm_b0_1 t141 = gm_f_linef_7e7j1ug((void *)NULL, cx, NULL, t133, &t140);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t142 = gm_l6;
    uint8_t t143 = (uint8_t)!t142;
    if (t143) {
        void * t144 = gm_l0;
        gm_t88rcucg1b7uk t145 = gm_l7;
        void * t146 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t147, gm_src7hmnlrtmirgt, 577, 30);
        gm_b16_8 t148 = GM_LD(gm_b16_8, (((uint8_t *)t146) + (uintptr_t)((uint64_t)0ULL) * 16));
        gm_b16_8 t149 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t144, t145, t148);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t149;
        void * t150 = gm_l0;
        gm_b16_8 t151 = gm_l19;
        gm_b16_8 t152 = gm_l22;
        uint64_t t153 = gm_l12;
        gm_tftksr4op114e t154;
        GM_ST(gm_b16_8, ((uint8_t *)&t154 + 0), t151);
        GM_ST(gm_b16_8, ((uint8_t *)&t154 + 16), t152);
        GM_ST(uint64_t, ((uint8_t *)&t154 + 32), t153);
        gm_b0_1 t155 = gm_f_linef_4ht2lgi((void *)NULL, cx, NULL, t150, &t154);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t156 = gm_l0;
        gm_b16_8 t157 = gm_f_unit_8ekedsl((void *)NULL, cx, NULL, t156);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t157;
        goto gm_fret;
    }
    void * t158 = gm_l0;
    gm_t88rcucg1b7uk t159 = gm_l7;
    gm_b16_8 t160 = gm_f_tmp_uninit_jr39s5u((void *)NULL, cx, NULL, t158, t159);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l23 = t160;
    {
        void * t161 = gm_l0;
        gm_b16_8 t162 = gm_l23;
        gm_b16_8 t163 = gm_l19;
        uint64_t t164 = gm_l12;
        gm_tftksr4op114e t165;
        GM_ST(gm_b16_8, ((uint8_t *)&t165 + 0), t162);
        GM_ST(gm_b16_8, ((uint8_t *)&t165 + 16), t163);
        GM_ST(uint64_t, ((uint8_t *)&t165 + 32), t164);
        gm_b0_1 t166 = gm_f_linef_6cjbh5j((void *)NULL, cx, NULL, t161, &t165);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t167 = gm_l23;
    F.ret = t167;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_load_store_ng9gfpc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5) {
    struct gm_fr_vec_load_store_ng9gfpc F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t15hmfia7l7vj gm_l3; /* op */
    gm_b16_8 gm_l4; /* tys */
    gm_b16_8 gm_l5; /* vals */
    uint8_t gm_l6; /* is_load */
    gm_t88rcucg1b7uk gm_l7; /* vt */
    uint64_t gm_l8; /* k */
    gm_tismvprs8r13f gm_l9; /* vp */
    uint64_t gm_l10; /* n */
    gm_b16_8 gm_l11; /* loc */
    uint64_t gm_l12; /* size */
    gm_b16_8 gm_l13; /* sp */
    gm_b16_8 gm_l14; /* len */
    gm_b16_8 gm_l15; /* what */
    gm_b16_8 gm_l16; /* pv */
    gm_b16_8 gm_l17; /* res */
    gm_b16_8 gm_l18; /* ps */
    gm_b16_8 gm_l19; /* p */
    gm_b16_8 gm_l20; /* len */
    gm_b16_8 gm_l21; /* what */
    gm_b16_8 gm_l22; /* pv */
    gm_b16_8 gm_l23; /* res */
    GM_STACK_CHECK(&F, 2330u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t15hmfia7l7vj t2 = gm_l3;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)&t2) + 0));
    uint8_t t4 = (uint8_t)((t3 == ((uint8_t)62ULL)));
    gm_t15hmfia7l7vj t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)62ULL));
    gm_l6 = t4;
    uint8_t t6 = gm_l6;
    if (t6) {
        gm_t88rcucg1b7uk t7 = gm_l2;
        gm_l7 = t7;
    } else {
        void * t8 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t9, gm_src7hmnlrtmirgt, 547, 32);
        gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t8) + (uintptr_t)((uint64_t)0ULL) * 4));
        gm_l7 = t10;
    }
    uint8_t t11 = gm_l6;
    if (t11) {
        gm_l8 = ((uint64_t)0ULL);
    } else {
        gm_l8 = ((uint64_t)1ULL);
    }
    {
        void * t12 = gm_l0;
        gm_t88rcucg1b7uk t13 = gm_l7;
        gm_f_vec_parts_srl0rr9((void *)&gm_l9, t12, GM_CONV(gm_csguankko4lmhd, t13));
    }
    uint64_t t14 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
    gm_l10 = t14;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    gm_tl874t2atnlh3 t17 = gm_l1;
    gm_b16_8 t18 = gm_f_src_loc_lrhtj7i_sso7d0d((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t18;
    uint64_t t19 = gm_l10;
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 16));
    uint64_t r21; bool o22 = __builtin_mul_overflow(t19, t20, &r21);
    if (o22) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 552, 13);
    uint64_t t23 = r21;
    gm_l12 = t23;
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t25) + 1240) + 2));
    if (t26) {
        void * t27 = gm_l0;
        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t30 = gm_l8;
        if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_src7hmnlrtmirgt, 554, 33);
        gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
        void * t32 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t34 = gm_l8;
        if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_src7hmnlrtmirgt, 554, 41);
        gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t32) + (uintptr_t)t34 * 16));
        gm_b16_8 t36 = gm_f_safe_slice_ptr_ts9m8if_sso7d0d((void *)NULL, cx, NULL, t27, t31, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t36;
        void * t37 = gm_l0;
        void * t38 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t40 = gm_l8;
        if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_src7hmnlrtmirgt, 555, 34);
        gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t38) + (uintptr_t)t40 * 4));
        void * t42 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t44 = gm_l8;
        if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_src7hmnlrtmirgt, 555, 42);
        gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t42) + (uintptr_t)t44 * 16));
        gm_b16_8 t46 = gm_f_safe_slice_len_tr8o01v_sso7d0d((void *)NULL, cx, NULL, t37, t41, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = t46;
        void * t47 = gm_l0;
        void * t48 = GM_LD(void *, ((uint8_t *)t47));
        uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)t48) + 1240));
        if (t49) {
            uint8_t t50 = gm_l6;
            if (t50) {
                gm_b16_8 t51;
                GM_ST(void *, (uint8_t *)&t51, (void *)(gm_sqfrv3g5v9m2n));
                GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(4));
                gm_l15 = t51;
            } else {
                gm_b16_8 t52;
                GM_ST(void *, (uint8_t *)&t52, (void *)(gm_s0ugop4l95o1j));
                GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(5));
                gm_l15 = t52;
            }
            void * t53 = gm_l0;
            gm_b16_8 t54 = gm_l14;
            uint64_t t55 = gm_l10;
            gm_b16_8 t56 = gm_l15;
            uint64_t t57 = gm_l10;
            gm_b16_8 t58 = gm_l14;
            gm_b16_8 t59 = gm_l11;
            gm_ttq7m9ctqad93 t60;
            GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t54);
            GM_ST(uint64_t, ((uint8_t *)&t60 + 16), t55);
            GM_ST(gm_b16_8, ((uint8_t *)&t60 + 24), t56);
            GM_ST(uint64_t, ((uint8_t *)&t60 + 40), t57);
            GM_ST(gm_b16_8, ((uint8_t *)&t60 + 48), t58);
            GM_ST(gm_b16_8, ((uint8_t *)&t60 + 64), t59);
            gm_b0_1 t61 = gm_f_linef_7e7j1ug_sso7d0d((void *)NULL, cx, NULL, t53, &t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t62 = gm_l6;
        uint8_t t63 = (uint8_t)!t62;
        if (t63) {
            void * t64 = gm_l0;
            gm_t88rcucg1b7uk t65 = gm_l7;
            void * t66 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t67)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t67, gm_src7hmnlrtmirgt, 561, 34);
            gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)t66) + (uintptr_t)((uint64_t)0ULL) * 16));
            gm_b16_8 t69 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t64, t65, t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t69;
            {
                void * t70 = gm_l0;
                void * t71 = gm_l0;
                gm_b16_8 t72;
                GM_ST(void *, (uint8_t *)&t72, (void *)(gm_s8is4n14q2tho));
                GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(11));
                void * t73 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t75 = gm_l8;
                if ((uintptr_t)t75 >= (uintptr_t)(t74)) gm_trap_index((uintptr_t)t75, t74, gm_src7hmnlrtmirgt, 562, 96);
                gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)t73) + (uintptr_t)t75 * 16));
                gm_tnpifv20irnph t77;
                GM_ST(gm_b16_8, ((uint8_t *)&t77 + 0), t76);
                gm_b16_8 t78 = gm_f_format_hcca65h_sso7d0d((void *)NULL, cx, NULL, t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
                gm_tftksr4op114e t80;
                gm_f_whole_adt2rgo((void *)&t80, t79);
                gm_b16_8 t81 = gm_f_safe_call_u5ruik1_sso7d0d((void *)NULL, cx, NULL, t71, t72, &t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t82 = gm_l13;
                gm_b16_8 t83 = gm_l16;
                uint64_t t84 = gm_l12;
                gm_b16_8 t85 = gm_l11;
                gm_t89vrq05jgle5 t86;
                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 0), t81);
                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 16), t82);
                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 32), t83);
                GM_ST(uint64_t, ((uint8_t *)&t86 + 48), t84);
                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 56), t85);
                gm_b0_1 t87 = gm_f_linef_o569kms_sso7d0d((void *)NULL, cx, NULL, t70, &t86);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t88 = gm_l0;
            gm_b16_8 t89 = gm_f_unit_8ekedsl_sso7d0d((void *)NULL, cx, NULL, t88);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t89;
            goto gm_fret;
        }
        void * t90 = gm_l0;
        gm_t88rcucg1b7uk t91 = gm_l7;
        gm_b16_8 t92 = gm_f_tmp_uninit_jr39s5u_sso7d0d((void *)NULL, cx, NULL, t90, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t92;
        {
            void * t93 = gm_l0;
            void * t94 = gm_l0;
            gm_b16_8 t95;
            GM_ST(void *, (uint8_t *)&t95, (void *)(gm_smumnu530ub6a));
            GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(10));
            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint64_t t98 = gm_l8;
            if ((uintptr_t)t98 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t98, t97, gm_src7hmnlrtmirgt, 566, 92);
            gm_b16_8 t99 = GM_LD(gm_b16_8, (((uint8_t *)t96) + (uintptr_t)t98 * 16));
            gm_tnpifv20irnph t100;
            GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t99);
            gm_b16_8 t101 = gm_f_format_hcca65h_sso7d0d((void *)NULL, cx, NULL, t100);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
            gm_tftksr4op114e t103;
            gm_f_whole_adt2rgo((void *)&t103, t102);
            gm_b16_8 t104 = gm_f_safe_call_u5ruik1_sso7d0d((void *)NULL, cx, NULL, t94, t95, &t103);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t105 = gm_l13;
            gm_b16_8 t106 = gm_l17;
            uint64_t t107 = gm_l12;
            gm_b16_8 t108 = gm_l11;
            gm_t89vrq05jgle5 t109;
            GM_ST(gm_b16_8, ((uint8_t *)&t109 + 0), t104);
            GM_ST(gm_b16_8, ((uint8_t *)&t109 + 16), t105);
            GM_ST(gm_b16_8, ((uint8_t *)&t109 + 32), t106);
            GM_ST(uint64_t, ((uint8_t *)&t109 + 48), t107);
            GM_ST(gm_b16_8, ((uint8_t *)&t109 + 56), t108);
            gm_b0_1 t110 = gm_f_linef_feiss5p_sso7d0d((void *)NULL, cx, NULL, t93, &t109);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        gm_b16_8 t111 = gm_l17;
        F.ret = t111;
        goto gm_fret;
    }
    void * t112 = gm_l0;
    void * t113 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t115 = gm_l8;
    if ((uintptr_t)t115 >= (uintptr_t)(t114)) gm_trap_index((uintptr_t)t115, t114, gm_src7hmnlrtmirgt, 569, 22);
    gm_t88rcucg1b7uk t116 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t113) + (uintptr_t)t115 * 4));
    void * t117 = GM_LD(void *, ((uint8_t *)&gm_l5));
    uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t119 = gm_l8;
    if ((uintptr_t)t119 >= (uintptr_t)(t118)) gm_trap_index((uintptr_t)t119, t118, gm_src7hmnlrtmirgt, 569, 30);
    gm_b16_8 t120 = GM_LD(gm_b16_8, (((uint8_t *)t117) + (uintptr_t)t119 * 16));
    gm_b16_8 t121 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t112, t116, t120);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l18 = t121;
    gm_b16_8 t122 = gm_l18;
    gm_b16_8 t123 = gm_f_slice_ptr_hojfgr5_sso7d0d((void *)NULL, cx, NULL, t122);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l19 = t123;
    void * t124 = gm_l0;
    gm_b16_8 t125 = gm_l18;
    gm_b16_8 t126 = gm_f_slice_len_a3383br_sso7d0d((void *)NULL, cx, NULL, t124, t125);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l20 = t126;
    void * t127 = gm_l0;
    void * t128 = GM_LD(void *, ((uint8_t *)t127));
    uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)t128) + 1240));
    if (t129) {
        uint8_t t130 = gm_l6;
        if (t130) {
            gm_b16_8 t131;
            GM_ST(void *, (uint8_t *)&t131, (void *)(gm_sqfrv3g5v9m2n));
            GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(4));
            gm_l21 = t131;
        } else {
            gm_b16_8 t132;
            GM_ST(void *, (uint8_t *)&t132, (void *)(gm_s0ugop4l95o1j));
            GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(5));
            gm_l21 = t132;
        }
        void * t133 = gm_l0;
        gm_b16_8 t134 = gm_l20;
        uint64_t t135 = gm_l10;
        gm_b16_8 t136 = gm_l21;
        uint64_t t137 = gm_l10;
        gm_b16_8 t138 = gm_l20;
        gm_b16_8 t139 = gm_l11;
        gm_ttq7m9ctqad93 t140;
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 0), t134);
        GM_ST(uint64_t, ((uint8_t *)&t140 + 16), t135);
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 24), t136);
        GM_ST(uint64_t, ((uint8_t *)&t140 + 40), t137);
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 48), t138);
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 64), t139);
        gm_b0_1 t141 = gm_f_linef_7e7j1ug_sso7d0d((void *)NULL, cx, NULL, t133, &t140);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t142 = gm_l6;
    uint8_t t143 = (uint8_t)!t142;
    if (t143) {
        void * t144 = gm_l0;
        gm_t88rcucg1b7uk t145 = gm_l7;
        void * t146 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t147, gm_src7hmnlrtmirgt, 577, 30);
        gm_b16_8 t148 = GM_LD(gm_b16_8, (((uint8_t *)t146) + (uintptr_t)((uint64_t)0ULL) * 16));
        gm_b16_8 t149 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t144, t145, t148);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t149;
        void * t150 = gm_l0;
        gm_b16_8 t151 = gm_l19;
        gm_b16_8 t152 = gm_l22;
        uint64_t t153 = gm_l12;
        gm_tftksr4op114e t154;
        GM_ST(gm_b16_8, ((uint8_t *)&t154 + 0), t151);
        GM_ST(gm_b16_8, ((uint8_t *)&t154 + 16), t152);
        GM_ST(uint64_t, ((uint8_t *)&t154 + 32), t153);
        gm_b0_1 t155 = gm_f_linef_4ht2lgi_sso7d0d((void *)NULL, cx, NULL, t150, &t154);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t156 = gm_l0;
        gm_b16_8 t157 = gm_f_unit_8ekedsl_sso7d0d((void *)NULL, cx, NULL, t156);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t157;
        goto gm_fret;
    }
    void * t158 = gm_l0;
    gm_t88rcucg1b7uk t159 = gm_l7;
    gm_b16_8 t160 = gm_f_tmp_uninit_jr39s5u_sso7d0d((void *)NULL, cx, NULL, t158, t159);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l23 = t160;
    {
        void * t161 = gm_l0;
        gm_b16_8 t162 = gm_l23;
        gm_b16_8 t163 = gm_l19;
        uint64_t t164 = gm_l12;
        gm_tftksr4op114e t165;
        GM_ST(gm_b16_8, ((uint8_t *)&t165 + 0), t162);
        GM_ST(gm_b16_8, ((uint8_t *)&t165 + 16), t163);
        GM_ST(uint64_t, ((uint8_t *)&t165 + 32), t164);
        gm_b0_1 t166 = gm_f_linef_6cjbh5j_sso7d0d((void *)NULL, cx, NULL, t161, &t165);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t167 = gm_l23;
    F.ret = t167;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_mask_bits_bkr7u90(void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_b16_8 a1) {
    struct gm_fr_vec_mask_bits_bkr7u90 F;
    uint64_t gm_l0; /* n */
    gm_b16_8 gm_l1; /* p */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* k */
    GM_STACK_CHECK(&F, 409u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t7;
    gm_f_list_epvducg((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t7;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t8 = gm_l0;
    if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_src7hmnlrtmirgt, 362, 17);
    uint64_t t9 = (uint64_t)(t8 / ((uint64_t)16ULL));
    gm_l3 = t9;
    {
        for (;;) {
            uint64_t t10 = gm_l4;
            uint64_t t11 = gm_l3;
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t13 = gm_l4;
                        gm_l5 = t13;
                        void * t14 = (void *)((uint8_t *)&F.l2);
                        gm_b16_8 t15 = gm_l1;
                        uint64_t t16 = gm_l5;
                        uint64_t r17; bool o18 = __builtin_mul_overflow(t16, ((uint64_t)16ULL), &r17);
                        if (o18) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 363, 126);
                        uint64_t t19 = r17;
                        uint64_t t20 = gm_l5;
                        uint64_t r21; bool o22 = __builtin_mul_overflow(t20, ((uint64_t)16ULL), &r21);
                        if (o22) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 363, 134);
                        uint64_t t23 = r21;
                        gm_tgbgti82mf879 t24;
                        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t15);
                        GM_ST(uint64_t, ((uint8_t *)&t24 + 16), t19);
                        GM_ST(uint64_t, ((uint8_t *)&t24 + 24), t23);
                        gm_b16_8 t25 = gm_f_format_27m4ui1((void *)NULL, cx, NULL, &t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
                        gm_b0_1 t27 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t14, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 362, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l4;
            uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t29;
        }
    }
gm_lb1:;
    gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
    gm_b16_8 t32;
    GM_ST(void *, (uint8_t *)&t32, (void *)(gm_shde4bsckk9mt));
    GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(3));
    gm_b16_8 t33 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t34;
    GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t33);
    gm_b16_8 t35 = gm_f_format_0gv6kss((void *)NULL, cx, NULL, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_mask_bits_bkr7u90_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_b16_8 a1) {
    struct gm_fr_vec_mask_bits_bkr7u90 F;
    uint64_t gm_l0; /* n */
    gm_b16_8 gm_l1; /* p */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* k */
    GM_STACK_CHECK(&F, 409u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t7;
    gm_f_list_epvducg_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t7;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t8 = gm_l0;
    if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_src7hmnlrtmirgt, 362, 17);
    uint64_t t9 = (uint64_t)(t8 / ((uint64_t)16ULL));
    gm_l3 = t9;
    {
        for (;;) {
            uint64_t t10 = gm_l4;
            uint64_t t11 = gm_l3;
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t13 = gm_l4;
                        gm_l5 = t13;
                        void * t14 = (void *)((uint8_t *)&F.l2);
                        gm_b16_8 t15 = gm_l1;
                        uint64_t t16 = gm_l5;
                        uint64_t r17; bool o18 = __builtin_mul_overflow(t16, ((uint64_t)16ULL), &r17);
                        if (o18) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 363, 126);
                        uint64_t t19 = r17;
                        uint64_t t20 = gm_l5;
                        uint64_t r21; bool o22 = __builtin_mul_overflow(t20, ((uint64_t)16ULL), &r21);
                        if (o22) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 363, 134);
                        uint64_t t23 = r21;
                        gm_tgbgti82mf879 t24;
                        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t15);
                        GM_ST(uint64_t, ((uint8_t *)&t24 + 16), t19);
                        GM_ST(uint64_t, ((uint8_t *)&t24 + 24), t23);
                        gm_b16_8 t25 = gm_f_format_27m4ui1_sso7d0d((void *)NULL, cx, NULL, &t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
                        gm_b0_1 t27 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t14, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 362, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l4;
            uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t29;
        }
    }
gm_lb1:;
    gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
    gm_b16_8 t32;
    GM_ST(void *, (uint8_t *)&t32, (void *)(gm_shde4bsckk9mt));
    GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(3));
    gm_b16_8 t33 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t34;
    GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t33);
    gm_b16_8 t35 = gm_f_format_0gv6kss_sso7d0d((void *)NULL, cx, NULL, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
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
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_mask_first_8ffgm7f(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_vec_mask_first_8ffgm7f F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* xt */
    gm_b16_8 gm_l3; /* v */
    uint64_t gm_l4; /* n */
    gm_b16_8 gm_l5; /* p */
    uint64_t gm_l6; /* w */
    gm_b16_8 gm_l7; /* wt */
    gm_b16_8 gm_l8; /* at */
    gm_b16_8 gm_l9; /* b */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_b16_8 gm_l13; /* x */
    gm_b16_8 gm_l14; /* res */
    gm_b16_8 gm_l15; /* none */
    gm_b16_8 gm_l16; /* some */
    GM_STACK_CHECK(&F, 1660u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tismvprs8r13f gm_l17;
    {
        void * t7 = gm_l0;
        gm_t88rcucg1b7uk t8 = gm_l2;
        gm_f_vec_parts_srl0rr9((void *)&gm_l17, t7, GM_CONV(gm_csguankko4lmhd, t8));
    }
    uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
    gm_l4 = t9;
    void * t10 = gm_l0;
    gm_t88rcucg1b7uk t11 = gm_l2;
    gm_b16_8 t12 = gm_l3;
    gm_b16_8 t13 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t10, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t13;
    uint64_t t14 = gm_l4;
    uint8_t t15 = (t14 < ((uint64_t)8ULL));
    if (t15) {
        uint64_t t16 = gm_l4;
        gm_l6 = t16;
    } else {
        gm_l6 = ((uint64_t)8ULL);
    }
    uint64_t t17 = gm_l6;
    uint64_t r18; bool o19 = __builtin_mul_overflow(t17, ((uint64_t)8ULL), &r18);
    if (o19) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 375, 34);
    uint64_t t20 = r18;
    gm_t4ce0jd3tdro4 t21;
    GM_ST(uint64_t, ((uint8_t *)&t21 + 0), t20);
    gm_b16_8 t22 = gm_f_format_368205k((void *)NULL, cx, NULL, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t22;
    void * t23 = gm_l0;
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    void * t26 = (void *)(((uint8_t *)t25) + 8);
    gm_t88rcucg1b7uk t27 = gm_f_usize_ty_9mijhtc((void *)NULL, cx, NULL, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t28 = gm_l4;
    gm_t4ce0jd3tdro4 t29;
    GM_ST(uint64_t, ((uint8_t *)&t29 + 0), t28);
    gm_b16_8 t30 = gm_f_format_1amnh72((void *)NULL, cx, NULL, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
    gm_b16_8 t32 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t23, t27, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t32;
    uint64_t t33 = gm_l4;
    uint8_t t34 = (t33 >= ((uint64_t)16ULL));
    if (t34) {
        void * t35 = gm_l0;
        gm_b16_8 t36 = gm_f_fresh_tmp_6tadl69((void *)NULL, cx, NULL, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t36;
        void * t37 = gm_l0;
        gm_b16_8 t38;
        GM_ST(void *, (uint8_t *)&t38, (void *)(gm_sutp11vt0fr4e));
        GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(19));
        gm_b0_1 t39 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t40 = gm_l0;
            gm_b16_8 t41 = gm_l9;
            uint64_t t42 = gm_l4;
            gm_b16_8 t43 = gm_l5;
            gm_b16_8 t44 = gm_f_vec_mask_bits_bkr7u90((void *)NULL, cx, NULL, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t45;
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t41);
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 16), t44);
            gm_b0_1 t46 = gm_f_linef_dol7o96((void *)NULL, cx, NULL, t40, &t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t47 = gm_l0;
            gm_b16_8 t48 = gm_l9;
            gm_b16_8 t49 = gm_l8;
            gm_b16_8 t50 = gm_l9;
            gm_tfeab279c16rr t51;
            GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t48);
            GM_ST(gm_b16_8, ((uint8_t *)&t51 + 16), t49);
            GM_ST(gm_b16_8, ((uint8_t *)&t51 + 32), t50);
            gm_b0_1 t52 = gm_f_linef_rnj05jo((void *)NULL, cx, NULL, t47, &t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t53 = gm_l0;
        gm_b16_8 t54;
        GM_ST(void *, (uint8_t *)&t54, (void *)(gm_s0p6vt35dv9nv));
        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(5));
        gm_b0_1 t55 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t53, t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t56 = gm_l4;
    uint64_t t57 = gm_l6;
    if (t57 == 0) gm_trap("division by zero", gm_src7hmnlrtmirgt, 384, 17);
    uint64_t t58 = (uint64_t)(t56 / t57);
    gm_l10 = t58;
    {
        for (;;) {
            uint64_t t59 = gm_l11;
            uint64_t t60 = gm_l10;
            uint8_t t61 = (t59 < t60);
            if (!t61) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t62 = gm_l11;
                        gm_l12 = t62;
                        void * t63 = gm_l0;
                        gm_b16_8 t64 = gm_f_fresh_tmp_6tadl69((void *)NULL, cx, NULL, t63);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t64;
                        {
                            void * t65 = gm_l0;
                            gm_b16_8 t66 = gm_l7;
                            gm_b16_8 t67 = gm_l13;
                            gm_b16_8 t68 = gm_l7;
                            gm_b16_8 t69 = gm_l5;
                            uint64_t t70 = gm_l12;
                            uint64_t t71 = gm_l6;
                            uint64_t r72; bool o73 = __builtin_mul_overflow(t70, t71, &r72);
                            if (o73) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 386, 74);
                            uint64_t t74 = r72;
                            gm_t0j6181meiu4s t75;
                            GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t66);
                            GM_ST(gm_b16_8, ((uint8_t *)&t75 + 16), t67);
                            GM_ST(gm_b16_8, ((uint8_t *)&t75 + 32), t68);
                            GM_ST(gm_b16_8, ((uint8_t *)&t75 + 48), t69);
                            GM_ST(uint64_t, ((uint8_t *)&t75 + 64), t74);
                            gm_b0_1 t76 = gm_f_linef_objd1bd((void *)NULL, cx, NULL, t65, &t75);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t77 = gm_l0;
                            gm_b16_8 t78 = gm_l8;
                            uint64_t t79 = gm_l4;
                            gm_b16_8 t80 = gm_l13;
                            gm_b16_8 t81 = gm_l8;
                            uint64_t t82 = gm_l12;
                            uint64_t t83 = gm_l6;
                            uint64_t r84; bool o85 = __builtin_mul_overflow(t82, t83, &r84);
                            if (o85) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 388, 184);
                            uint64_t t86 = r84;
                            gm_b16_8 t87 = gm_l13;
                            gm_b16_8 t88 = gm_l13;
                            uint64_t t89 = gm_l6;
                            uint64_t r90; bool o91 = __builtin_mul_overflow(t89, ((uint64_t)8ULL), &r90);
                            if (o91) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 388, 202);
                            uint64_t t92 = r90;
                            uint64_t x95 = ((uint64_t)64ULL);
                            uint64_t r93 = (uint64_t)(x95 - t92); bool o94 = r93 > x95;
                            if (o94) gm_trap("integer overflow in `-`", gm_src7hmnlrtmirgt, 388, 197);
                            uint64_t t96 = r93;
                            gm_tluq8v6le4934 t97;
                            GM_ST(gm_b16_8, ((uint8_t *)&t97 + 0), t78);
                            GM_ST(uint64_t, ((uint8_t *)&t97 + 16), t79);
                            GM_ST(gm_b16_8, ((uint8_t *)&t97 + 24), t80);
                            GM_ST(gm_b16_8, ((uint8_t *)&t97 + 40), t81);
                            GM_ST(uint64_t, ((uint8_t *)&t97 + 56), t86);
                            GM_ST(gm_b16_8, ((uint8_t *)&t97 + 64), t87);
                            GM_ST(gm_b16_8, ((uint8_t *)&t97 + 80), t88);
                            GM_ST(uint64_t, ((uint8_t *)&t97 + 96), t96);
                            gm_b0_1 t98 = gm_f_linef_redb2sl((void *)NULL, cx, NULL, t77, &t97);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 384, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t99 = gm_l11;
            uint64_t t100 = (uint64_t)((uint64_t)t99 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t100;
        }
    }
gm_lb1:;
    uint64_t t101 = gm_l4;
    uint8_t t102 = (t101 >= ((uint64_t)16ULL));
    if (t102) {
        void * t103 = gm_l0;
        gm_b16_8 t104;
        GM_ST(void *, (uint8_t *)&t104, (void *)(gm_s9d990kf69gae));
        GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(6));
        gm_b0_1 t105 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t103, t104);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t106 = gm_l0;
    gm_t88rcucg1b7uk t107 = gm_l1;
    gm_b16_8 t108 = gm_f_tmp_uninit_jr39s5u((void *)NULL, cx, NULL, t106, t107);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t108;
    {
        void * t109 = gm_l0;
        gm_b16_8 t110 = gm_l8;
        uint64_t t111 = gm_l4;
        gm_t3877pk7lv748 t112;
        GM_ST(gm_b16_8, ((uint8_t *)&t112 + 0), t110);
        GM_ST(uint64_t, ((uint8_t *)&t112 + 16), t111);
        gm_b0_1 t113 = gm_f_linef_k9acvu1((void *)NULL, cx, NULL, t109, &t112);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t114 = gm_l0;
    gm_t88rcucg1b7uk t115 = gm_l1;
    gm_b16_8 t116 = gm_f_make_none_v2s8s0l((void *)NULL, cx, NULL, t114, t115);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t116;
    {
        void * t117 = gm_l0;
        gm_b16_8 t118 = gm_l14;
        gm_b16_8 t119 = gm_l15;
        gm_t6j6smj7qoctu t120;
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 0), t118);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 16), t119);
        gm_b0_1 t121 = gm_f_linef_bq6igl9((void *)NULL, cx, NULL, t117, &t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t122 = gm_l0;
    gm_b16_8 t123;
    GM_ST(void *, (uint8_t *)&t123, (void *)(gm_s02uuedsru1qu));
    GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(8));
    gm_b0_1 t124 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t122, t123);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t125 = gm_l0;
    gm_t88rcucg1b7uk t126 = gm_l1;
    gm_b16_8 t127 = gm_l8;
    gm_b16_8 t128 = gm_f_make_some_9aqq928((void *)NULL, cx, NULL, t125, t126, t127);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t128;
    {
        void * t129 = gm_l0;
        gm_b16_8 t130 = gm_l14;
        gm_b16_8 t131 = gm_l16;
        gm_t6j6smj7qoctu t132;
        GM_ST(gm_b16_8, ((uint8_t *)&t132 + 0), t130);
        GM_ST(gm_b16_8, ((uint8_t *)&t132 + 16), t131);
        gm_b0_1 t133 = gm_f_linef_bq6igl9((void *)NULL, cx, NULL, t129, &t132);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t134 = gm_l0;
    gm_b16_8 t135;
    GM_ST(void *, (uint8_t *)&t135, (void *)(gm_s2cuflhqkkuaq));
    GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(1));
    gm_b0_1 t136 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t134, t135);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t137 = gm_l14;
    F.ret = t137;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_mask_first_8ffgm7f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_vec_mask_first_8ffgm7f F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* xt */
    gm_b16_8 gm_l3; /* v */
    uint64_t gm_l4; /* n */
    gm_b16_8 gm_l5; /* p */
    uint64_t gm_l6; /* w */
    gm_b16_8 gm_l7; /* wt */
    gm_b16_8 gm_l8; /* at */
    gm_b16_8 gm_l9; /* b */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_b16_8 gm_l13; /* x */
    gm_b16_8 gm_l14; /* res */
    gm_b16_8 gm_l15; /* none */
    gm_b16_8 gm_l16; /* some */
    GM_STACK_CHECK(&F, 1660u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tismvprs8r13f gm_l17;
    {
        void * t7 = gm_l0;
        gm_t88rcucg1b7uk t8 = gm_l2;
        gm_f_vec_parts_srl0rr9((void *)&gm_l17, t7, GM_CONV(gm_csguankko4lmhd, t8));
    }
    uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
    gm_l4 = t9;
    void * t10 = gm_l0;
    gm_t88rcucg1b7uk t11 = gm_l2;
    gm_b16_8 t12 = gm_l3;
    gm_b16_8 t13 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t10, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t13;
    uint64_t t14 = gm_l4;
    uint8_t t15 = (t14 < ((uint64_t)8ULL));
    if (t15) {
        uint64_t t16 = gm_l4;
        gm_l6 = t16;
    } else {
        gm_l6 = ((uint64_t)8ULL);
    }
    uint64_t t17 = gm_l6;
    uint64_t r18; bool o19 = __builtin_mul_overflow(t17, ((uint64_t)8ULL), &r18);
    if (o19) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 375, 34);
    uint64_t t20 = r18;
    gm_t4ce0jd3tdro4 t21;
    GM_ST(uint64_t, ((uint8_t *)&t21 + 0), t20);
    gm_b16_8 t22 = gm_f_format_368205k_sso7d0d((void *)NULL, cx, NULL, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t22;
    void * t23 = gm_l0;
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    void * t26 = (void *)(((uint8_t *)t25) + 8);
    gm_t88rcucg1b7uk t27 = gm_f_usize_ty_9mijhtc_sso7d0d((void *)NULL, cx, NULL, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t28 = gm_l4;
    gm_t4ce0jd3tdro4 t29;
    GM_ST(uint64_t, ((uint8_t *)&t29 + 0), t28);
    gm_b16_8 t30 = gm_f_format_1amnh72_sso7d0d((void *)NULL, cx, NULL, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
    gm_b16_8 t32 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t23, t27, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t32;
    uint64_t t33 = gm_l4;
    uint8_t t34 = (t33 >= ((uint64_t)16ULL));
    if (t34) {
        void * t35 = gm_l0;
        gm_b16_8 t36 = gm_f_fresh_tmp_6tadl69_sso7d0d((void *)NULL, cx, NULL, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t36;
        void * t37 = gm_l0;
        gm_b16_8 t38;
        GM_ST(void *, (uint8_t *)&t38, (void *)(gm_sutp11vt0fr4e));
        GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(19));
        gm_b0_1 t39 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t40 = gm_l0;
            gm_b16_8 t41 = gm_l9;
            uint64_t t42 = gm_l4;
            gm_b16_8 t43 = gm_l5;
            gm_b16_8 t44 = gm_f_vec_mask_bits_bkr7u90_sso7d0d((void *)NULL, cx, NULL, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t45;
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t41);
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 16), t44);
            gm_b0_1 t46 = gm_f_linef_dol7o96_sso7d0d((void *)NULL, cx, NULL, t40, &t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t47 = gm_l0;
            gm_b16_8 t48 = gm_l9;
            gm_b16_8 t49 = gm_l8;
            gm_b16_8 t50 = gm_l9;
            gm_tfeab279c16rr t51;
            GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t48);
            GM_ST(gm_b16_8, ((uint8_t *)&t51 + 16), t49);
            GM_ST(gm_b16_8, ((uint8_t *)&t51 + 32), t50);
            gm_b0_1 t52 = gm_f_linef_rnj05jo_sso7d0d((void *)NULL, cx, NULL, t47, &t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t53 = gm_l0;
        gm_b16_8 t54;
        GM_ST(void *, (uint8_t *)&t54, (void *)(gm_s0p6vt35dv9nv));
        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(5));
        gm_b0_1 t55 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t53, t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t56 = gm_l4;
    uint64_t t57 = gm_l6;
    if (t57 == 0) gm_trap("division by zero", gm_src7hmnlrtmirgt, 384, 17);
    uint64_t t58 = (uint64_t)(t56 / t57);
    gm_l10 = t58;
    {
        for (;;) {
            uint64_t t59 = gm_l11;
            uint64_t t60 = gm_l10;
            uint8_t t61 = (t59 < t60);
            if (!t61) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t62 = gm_l11;
                        gm_l12 = t62;
                        void * t63 = gm_l0;
                        gm_b16_8 t64 = gm_f_fresh_tmp_6tadl69_sso7d0d((void *)NULL, cx, NULL, t63);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t64;
                        {
                            void * t65 = gm_l0;
                            gm_b16_8 t66 = gm_l7;
                            gm_b16_8 t67 = gm_l13;
                            gm_b16_8 t68 = gm_l7;
                            gm_b16_8 t69 = gm_l5;
                            uint64_t t70 = gm_l12;
                            uint64_t t71 = gm_l6;
                            uint64_t r72; bool o73 = __builtin_mul_overflow(t70, t71, &r72);
                            if (o73) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 386, 74);
                            uint64_t t74 = r72;
                            gm_t0j6181meiu4s t75;
                            GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t66);
                            GM_ST(gm_b16_8, ((uint8_t *)&t75 + 16), t67);
                            GM_ST(gm_b16_8, ((uint8_t *)&t75 + 32), t68);
                            GM_ST(gm_b16_8, ((uint8_t *)&t75 + 48), t69);
                            GM_ST(uint64_t, ((uint8_t *)&t75 + 64), t74);
                            gm_b0_1 t76 = gm_f_linef_objd1bd_sso7d0d((void *)NULL, cx, NULL, t65, &t75);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t77 = gm_l0;
                            gm_b16_8 t78 = gm_l8;
                            uint64_t t79 = gm_l4;
                            gm_b16_8 t80 = gm_l13;
                            gm_b16_8 t81 = gm_l8;
                            uint64_t t82 = gm_l12;
                            uint64_t t83 = gm_l6;
                            uint64_t r84; bool o85 = __builtin_mul_overflow(t82, t83, &r84);
                            if (o85) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 388, 184);
                            uint64_t t86 = r84;
                            gm_b16_8 t87 = gm_l13;
                            gm_b16_8 t88 = gm_l13;
                            uint64_t t89 = gm_l6;
                            uint64_t r90; bool o91 = __builtin_mul_overflow(t89, ((uint64_t)8ULL), &r90);
                            if (o91) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 388, 202);
                            uint64_t t92 = r90;
                            uint64_t x95 = ((uint64_t)64ULL);
                            uint64_t r93 = (uint64_t)(x95 - t92); bool o94 = r93 > x95;
                            if (o94) gm_trap("integer overflow in `-`", gm_src7hmnlrtmirgt, 388, 197);
                            uint64_t t96 = r93;
                            gm_tluq8v6le4934 t97;
                            GM_ST(gm_b16_8, ((uint8_t *)&t97 + 0), t78);
                            GM_ST(uint64_t, ((uint8_t *)&t97 + 16), t79);
                            GM_ST(gm_b16_8, ((uint8_t *)&t97 + 24), t80);
                            GM_ST(gm_b16_8, ((uint8_t *)&t97 + 40), t81);
                            GM_ST(uint64_t, ((uint8_t *)&t97 + 56), t86);
                            GM_ST(gm_b16_8, ((uint8_t *)&t97 + 64), t87);
                            GM_ST(gm_b16_8, ((uint8_t *)&t97 + 80), t88);
                            GM_ST(uint64_t, ((uint8_t *)&t97 + 96), t96);
                            gm_b0_1 t98 = gm_f_linef_redb2sl_sso7d0d((void *)NULL, cx, NULL, t77, &t97);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 384, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t99 = gm_l11;
            uint64_t t100 = (uint64_t)((uint64_t)t99 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t100;
        }
    }
gm_lb1:;
    uint64_t t101 = gm_l4;
    uint8_t t102 = (t101 >= ((uint64_t)16ULL));
    if (t102) {
        void * t103 = gm_l0;
        gm_b16_8 t104;
        GM_ST(void *, (uint8_t *)&t104, (void *)(gm_s9d990kf69gae));
        GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(6));
        gm_b0_1 t105 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t103, t104);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t106 = gm_l0;
    gm_t88rcucg1b7uk t107 = gm_l1;
    gm_b16_8 t108 = gm_f_tmp_uninit_jr39s5u_sso7d0d((void *)NULL, cx, NULL, t106, t107);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t108;
    {
        void * t109 = gm_l0;
        gm_b16_8 t110 = gm_l8;
        uint64_t t111 = gm_l4;
        gm_t3877pk7lv748 t112;
        GM_ST(gm_b16_8, ((uint8_t *)&t112 + 0), t110);
        GM_ST(uint64_t, ((uint8_t *)&t112 + 16), t111);
        gm_b0_1 t113 = gm_f_linef_k9acvu1_sso7d0d((void *)NULL, cx, NULL, t109, &t112);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t114 = gm_l0;
    gm_t88rcucg1b7uk t115 = gm_l1;
    gm_b16_8 t116 = gm_f_make_none_v2s8s0l_sso7d0d((void *)NULL, cx, NULL, t114, t115);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t116;
    {
        void * t117 = gm_l0;
        gm_b16_8 t118 = gm_l14;
        gm_b16_8 t119 = gm_l15;
        gm_t6j6smj7qoctu t120;
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 0), t118);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 16), t119);
        gm_b0_1 t121 = gm_f_linef_bq6igl9_sso7d0d((void *)NULL, cx, NULL, t117, &t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t122 = gm_l0;
    gm_b16_8 t123;
    GM_ST(void *, (uint8_t *)&t123, (void *)(gm_s02uuedsru1qu));
    GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(8));
    gm_b0_1 t124 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t122, t123);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t125 = gm_l0;
    gm_t88rcucg1b7uk t126 = gm_l1;
    gm_b16_8 t127 = gm_l8;
    gm_b16_8 t128 = gm_f_make_some_9aqq928_sso7d0d((void *)NULL, cx, NULL, t125, t126, t127);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t128;
    {
        void * t129 = gm_l0;
        gm_b16_8 t130 = gm_l14;
        gm_b16_8 t131 = gm_l16;
        gm_t6j6smj7qoctu t132;
        GM_ST(gm_b16_8, ((uint8_t *)&t132 + 0), t130);
        GM_ST(gm_b16_8, ((uint8_t *)&t132 + 16), t131);
        gm_b0_1 t133 = gm_f_linef_bq6igl9_sso7d0d((void *)NULL, cx, NULL, t129, &t132);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t134 = gm_l0;
    gm_b16_8 t135;
    GM_ST(void *, (uint8_t *)&t135, (void *)(gm_s2cuflhqkkuaq));
    GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(1));
    gm_b0_1 t136 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t134, t135);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t137 = gm_l14;
    F.ret = t137;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_mask_test_9mgimk6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4) {
    struct gm_fr_vec_mask_test_9mgimk6 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t15hmfia7l7vj gm_l2; /* op */
    gm_t88rcucg1b7uk gm_l3; /* xt */
    gm_b16_8 gm_l4; /* v */
    uint64_t gm_l5; /* n */
    gm_b16_8 gm_l6; /* p */
    uint64_t gm_l7; /* w */
    gm_b16_8 gm_l8; /* wt */
    uint64_t gm_l9; /* ones */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* k */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    gm_b16_8 gm_l19; /* x */
    gm_b16_8 gm_l20; /* r */
    gm_b16_8 gm_l21; /* res */
    gm_b16_8 gm_l22; /* bits */
    GM_STACK_CHECK(&F, 1842u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tismvprs8r13f gm_l23;
    uint64_t gm_l24;
    {
        void * t25 = gm_l0;
        gm_t88rcucg1b7uk t26 = gm_l3;
        gm_f_vec_parts_srl0rr9((void *)&gm_l23, t25, GM_CONV(gm_csguankko4lmhd, t26));
    }
    uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l23));
    gm_l5 = t27;
    void * t28 = gm_l0;
    gm_t88rcucg1b7uk t29 = gm_l3;
    gm_b16_8 t30 = gm_l4;
    gm_b16_8 t31 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t28, t29, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t31;
    uint64_t t32 = gm_l5;
    uint8_t t33 = (t32 < ((uint64_t)8ULL));
    if (t33) {
        uint64_t t34 = gm_l5;
        gm_l7 = t34;
    } else {
        gm_l7 = ((uint64_t)8ULL);
    }
    uint64_t t35 = gm_l7;
    uint64_t r36; bool o37 = __builtin_mul_overflow(t35, ((uint64_t)8ULL), &r36);
    if (o37) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 327, 34);
    uint64_t t38 = r36;
    gm_t4ce0jd3tdro4 t39;
    GM_ST(uint64_t, ((uint8_t *)&t39 + 0), t38);
    gm_b16_8 t40 = gm_f_format_368205k((void *)NULL, cx, NULL, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t40;
    gm_l9 = ((uint64_t)0ULL);
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t41 = gm_l7;
    gm_l10 = t41;
    {
        for (;;) {
            uint64_t t42 = gm_l11;
            uint64_t t43 = gm_l10;
            uint8_t t44 = (t42 < t43);
            if (!t44) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t45 = gm_l9;
                        unsigned __int128 n46 = (unsigned __int128)((uint64_t)8ULL);
                        if (n46 >= 64) gm_trap_shift((uint64_t)n46, "u64", gm_src7hmnlrtmirgt, 329, 28);
                        uint64_t r47 = (uint64_t)((uint64_t)t45 << (int)n46);
                        bool o48 = (uint64_t)(r47 >> (int)n46) != t45;
                        if (o48) gm_trap("integer overflow in `<<`", gm_src7hmnlrtmirgt, 329, 28);
                        uint64_t t49 = r47;
                        uint64_t t50 = (uint64_t)(t49 | ((uint64_t)1ULL));
                        gm_l9 = t50;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 329, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t51 = gm_l11;
            uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t52;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t53;
        gm_f_list_epvducg((void *)&t53, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t53;
    }
    gm_l14 = ((uint64_t)0ULL);
    uint64_t t54 = gm_l5;
    uint64_t t55 = gm_l7;
    if (t55 == 0) gm_trap("division by zero", gm_src7hmnlrtmirgt, 331, 17);
    uint64_t t56 = (uint64_t)(t54 / t55);
    gm_l13 = t56;
    {
        for (;;) {
            uint64_t t57 = gm_l14;
            uint64_t t58 = gm_l13;
            uint8_t t59 = (t57 < t58);
            if (!t59) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t60 = gm_l14;
                        gm_l15 = t60;
                        void * t61 = (void *)((uint8_t *)&F.l12);
                        gm_b16_8 t62 = gm_l8;
                        gm_b16_8 t63 = gm_l6;
                        uint64_t t64 = gm_l15;
                        uint64_t t65 = gm_l7;
                        uint64_t r66; bool o67 = __builtin_mul_overflow(t64, t65, &r66);
                        if (o67) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 331, 87);
                        uint64_t t68 = r66;
                        gm_tftksr4op114e t69;
                        GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t62);
                        GM_ST(gm_b16_8, ((uint8_t *)&t69 + 16), t63);
                        GM_ST(uint64_t, ((uint8_t *)&t69 + 32), t68);
                        gm_b16_8 t70 = gm_f_format_n752vgl((void *)NULL, cx, NULL, &t69);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
                        gm_b0_1 t72 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t61, t71);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 331, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t73 = gm_l14;
            uint64_t t74 = (uint64_t)((uint64_t)t73 + (uint64_t)((uint64_t)1ULL));
            gm_l14 = t74;
        }
    }
gm_lb6:;
    {
        {
            uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t76 = (uint8_t)(t75 == ((uint8_t)50ULL));
            if (!t76) {
                goto gm_lb12;
            }
            gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
            gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
            gm_b16_8 t79;
            GM_ST(void *, (uint8_t *)&t79, (void *)(gm_s9tdiht68h68o));
            GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(3));
            gm_b16_8 t80 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t78, t79);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t81 = gm_l8;
            uint64_t t82 = gm_l9;
            gm_tftksr4op114e t83;
            GM_ST(gm_b16_8, ((uint8_t *)&t83 + 0), t80);
            GM_ST(gm_b16_8, ((uint8_t *)&t83 + 16), t81);
            GM_ST(uint64_t, ((uint8_t *)&t83 + 32), t82);
            gm_b16_8 t84 = gm_f_format_eenp7hj((void *)NULL, cx, NULL, &t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
            gm_l20 = t85;
            goto gm_lb11;
        }
gm_lb12:;
        {
            uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t87 = (uint8_t)(t86 == ((uint8_t)51ULL));
            if (!t87) {
                goto gm_lb13;
            }
            gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
            gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
            gm_b16_8 t90;
            GM_ST(void *, (uint8_t *)&t90, (void *)(gm_shde4bsckk9mt));
            GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(3));
            gm_b16_8 t91 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t92;
            GM_ST(gm_b16_8, ((uint8_t *)&t92 + 0), t91);
            gm_b16_8 t93 = gm_f_format_mdl3qib((void *)NULL, cx, NULL, t92);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
            gm_l20 = t94;
            goto gm_lb11;
        }
gm_lb13:;
        {
            gm_trqfvmjtt4sij t95;
            gm_f_list_epvducg((void *)&t95, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l16 = t95;
            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
            gm_l17 = t96;
            gm_l18 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t97 = gm_l18;
                    uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint8_t t99 = (t97 < t98);
                    if (!t99) {
                        goto gm_lb15;
                    }
                    {
                        void * t100 = GM_LD(void *, ((uint8_t *)&gm_l17));
                        uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint64_t t102 = gm_l18;
                        {
                            {
                                gm_b16_8 t103 = GM_LD(gm_b16_8, (((uint8_t *)t100) + (uintptr_t)t102 * 16));
                                gm_l19 = t103;
                                void * t104 = (void *)((uint8_t *)&F.l16);
                                gm_b16_8 t105 = gm_l19;
                                gm_tnpifv20irnph t106;
                                GM_ST(gm_b16_8, ((uint8_t *)&t106 + 0), t105);
                                gm_b16_8 t107 = gm_f_format_lrf035r((void *)NULL, cx, NULL, t106);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
                                gm_b0_1 t109 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t104, t108);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb18;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 337, 13);
                        }
gm_lb18:;
                    }
gm_lb17:;
                    uint64_t t110 = gm_l18;
                    uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
                    gm_l18 = t111;
                }
            }
gm_lb15:;
            gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
            gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
            gm_b16_8 t114;
            GM_ST(void *, (uint8_t *)&t114, (void *)(gm_s0m0qaokk51g0));
            GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(3));
            gm_b16_8 t115 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t113, t114);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
            gm_l20 = t116;
            goto gm_lb11;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 332, 17);
    }
gm_lb11:;
    gm_b16_8 t117 = gm_l20;
    gm_l20 = t117;
    uint64_t t118 = gm_l5;
    uint8_t t119 = (t118 < ((uint64_t)16ULL));
    if (t119) {
        void * t120 = gm_l0;
        gm_t88rcucg1b7uk t121 = gm_l1;
        gm_b16_8 t122 = gm_l20;
        gm_b16_8 t123 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t120, t121, t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t123;
        goto gm_fret;
    }
    void * t124 = gm_l0;
    gm_t88rcucg1b7uk t125 = gm_l1;
    gm_b16_8 t126 = gm_f_tmp_uninit_jr39s5u((void *)NULL, cx, NULL, t124, t125);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l21 = t126;
    uint64_t t127 = gm_l5;
    gm_b16_8 t128 = gm_l6;
    gm_b16_8 t129 = gm_f_vec_mask_bits_bkr7u90((void *)NULL, cx, NULL, t127, t128);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l22 = t129;
    void * t130 = gm_l0;
    gm_b16_8 t131;
    GM_ST(void *, (uint8_t *)&t131, (void *)(gm_sutp11vt0fr4e));
    GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(19));
    gm_b0_1 t132 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t130, t131);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t134 = (uint8_t)(t133 == ((uint8_t)50ULL));
            if (!t134) {
                goto gm_lb21;
            }
            void * t135 = gm_l0;
            gm_b16_8 t136 = gm_l21;
            gm_b16_8 t137 = gm_l22;
            uint64_t t138 = gm_l5;
            uint8_t t139 = ((t138 == ((uint64_t)64ULL)));
            if (t139) {
                gm_l24 = ((uint64_t)18446744073709551615ULL);
            } else {
                uint64_t t140 = gm_l5;
                unsigned __int128 n141 = (unsigned __int128)t140;
                if (n141 >= 64) gm_trap_shift((uint64_t)n141, "u64", gm_src7hmnlrtmirgt, 346, 101);
                uint64_t r142 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n141);
                bool o143 = (uint64_t)(r142 >> (int)n141) != ((uint64_t)1ULL);
                if (o143) gm_trap("integer overflow in `<<`", gm_src7hmnlrtmirgt, 346, 101);
                uint64_t t144 = r142;
                uint64_t x147 = t144;
                uint64_t r145 = (uint64_t)(x147 - ((uint64_t)1ULL)); bool o146 = r145 > x147;
                if (o146) gm_trap("integer overflow in `-`", gm_src7hmnlrtmirgt, 346, 100);
                uint64_t t148 = r145;
                gm_l24 = t148;
            }
            uint64_t t149 = gm_l24;
            gm_tftksr4op114e t150;
            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 0), t136);
            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 16), t137);
            GM_ST(uint64_t, ((uint8_t *)&t150 + 32), t149);
            gm_b0_1 t151 = gm_f_linef_7852ibf((void *)NULL, cx, NULL, t135, &t150);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb20;
        }
gm_lb21:;
        {
            uint8_t t152 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t153 = (uint8_t)(t152 == ((uint8_t)51ULL));
            if (!t153) {
                goto gm_lb22;
            }
            void * t154 = gm_l0;
            gm_b16_8 t155 = gm_l21;
            gm_b16_8 t156 = gm_l22;
            gm_t6j6smj7qoctu t157;
            GM_ST(gm_b16_8, ((uint8_t *)&t157 + 0), t155);
            GM_ST(gm_b16_8, ((uint8_t *)&t157 + 16), t156);
            gm_b0_1 t158 = gm_f_linef_mcgh0ca((void *)NULL, cx, NULL, t154, &t157);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb20;
        }
gm_lb22:;
        {
            void * t159 = gm_l0;
            gm_b16_8 t160 = gm_l21;
            gm_b16_8 t161 = gm_l22;
            gm_t6j6smj7qoctu t162;
            GM_ST(gm_b16_8, ((uint8_t *)&t162 + 0), t160);
            GM_ST(gm_b16_8, ((uint8_t *)&t162 + 16), t161);
            gm_b0_1 t163 = gm_f_linef_i5pgj4l((void *)NULL, cx, NULL, t159, &t162);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb20;
        }
gm_lb23:;
        gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 345, 5);
    }
gm_lb20:;
    void * t164 = gm_l0;
    gm_b16_8 t165;
    GM_ST(void *, (uint8_t *)&t165, (void *)(gm_s0p6vt35dv9nv));
    GM_ST(uintptr_t, (uint8_t *)&t165 + 8, (uintptr_t)(5));
    gm_b0_1 t166 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t164, t165);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t167 = gm_l0;
        gm_b16_8 t168 = gm_l21;
        gm_b16_8 t169 = gm_l20;
        gm_t6j6smj7qoctu t170;
        GM_ST(gm_b16_8, ((uint8_t *)&t170 + 0), t168);
        GM_ST(gm_b16_8, ((uint8_t *)&t170 + 16), t169);
        gm_b0_1 t171 = gm_f_linef_uu8i6ue((void *)NULL, cx, NULL, t167, &t170);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t172 = gm_l0;
    gm_b16_8 t173;
    GM_ST(void *, (uint8_t *)&t173, (void *)(gm_s9d990kf69gae));
    GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(6));
    gm_b0_1 t174 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t172, t173);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t175 = gm_l21;
    F.ret = t175;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_mask_test_9mgimk6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4) {
    struct gm_fr_vec_mask_test_9mgimk6 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t15hmfia7l7vj gm_l2; /* op */
    gm_t88rcucg1b7uk gm_l3; /* xt */
    gm_b16_8 gm_l4; /* v */
    uint64_t gm_l5; /* n */
    gm_b16_8 gm_l6; /* p */
    uint64_t gm_l7; /* w */
    gm_b16_8 gm_l8; /* wt */
    uint64_t gm_l9; /* ones */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* k */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    gm_b16_8 gm_l19; /* x */
    gm_b16_8 gm_l20; /* r */
    gm_b16_8 gm_l21; /* res */
    gm_b16_8 gm_l22; /* bits */
    GM_STACK_CHECK(&F, 1842u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tismvprs8r13f gm_l23;
    uint64_t gm_l24;
    {
        void * t25 = gm_l0;
        gm_t88rcucg1b7uk t26 = gm_l3;
        gm_f_vec_parts_srl0rr9((void *)&gm_l23, t25, GM_CONV(gm_csguankko4lmhd, t26));
    }
    uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l23));
    gm_l5 = t27;
    void * t28 = gm_l0;
    gm_t88rcucg1b7uk t29 = gm_l3;
    gm_b16_8 t30 = gm_l4;
    gm_b16_8 t31 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t28, t29, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t31;
    uint64_t t32 = gm_l5;
    uint8_t t33 = (t32 < ((uint64_t)8ULL));
    if (t33) {
        uint64_t t34 = gm_l5;
        gm_l7 = t34;
    } else {
        gm_l7 = ((uint64_t)8ULL);
    }
    uint64_t t35 = gm_l7;
    uint64_t r36; bool o37 = __builtin_mul_overflow(t35, ((uint64_t)8ULL), &r36);
    if (o37) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 327, 34);
    uint64_t t38 = r36;
    gm_t4ce0jd3tdro4 t39;
    GM_ST(uint64_t, ((uint8_t *)&t39 + 0), t38);
    gm_b16_8 t40 = gm_f_format_368205k_sso7d0d((void *)NULL, cx, NULL, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t40;
    gm_l9 = ((uint64_t)0ULL);
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t41 = gm_l7;
    gm_l10 = t41;
    {
        for (;;) {
            uint64_t t42 = gm_l11;
            uint64_t t43 = gm_l10;
            uint8_t t44 = (t42 < t43);
            if (!t44) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t45 = gm_l9;
                        unsigned __int128 n46 = (unsigned __int128)((uint64_t)8ULL);
                        if (n46 >= 64) gm_trap_shift((uint64_t)n46, "u64", gm_src7hmnlrtmirgt, 329, 28);
                        uint64_t r47 = (uint64_t)((uint64_t)t45 << (int)n46);
                        bool o48 = (uint64_t)(r47 >> (int)n46) != t45;
                        if (o48) gm_trap("integer overflow in `<<`", gm_src7hmnlrtmirgt, 329, 28);
                        uint64_t t49 = r47;
                        uint64_t t50 = (uint64_t)(t49 | ((uint64_t)1ULL));
                        gm_l9 = t50;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 329, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t51 = gm_l11;
            uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t52;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t53;
        gm_f_list_epvducg_sso7d0d((void *)&t53, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t53;
    }
    gm_l14 = ((uint64_t)0ULL);
    uint64_t t54 = gm_l5;
    uint64_t t55 = gm_l7;
    if (t55 == 0) gm_trap("division by zero", gm_src7hmnlrtmirgt, 331, 17);
    uint64_t t56 = (uint64_t)(t54 / t55);
    gm_l13 = t56;
    {
        for (;;) {
            uint64_t t57 = gm_l14;
            uint64_t t58 = gm_l13;
            uint8_t t59 = (t57 < t58);
            if (!t59) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t60 = gm_l14;
                        gm_l15 = t60;
                        void * t61 = (void *)((uint8_t *)&F.l12);
                        gm_b16_8 t62 = gm_l8;
                        gm_b16_8 t63 = gm_l6;
                        uint64_t t64 = gm_l15;
                        uint64_t t65 = gm_l7;
                        uint64_t r66; bool o67 = __builtin_mul_overflow(t64, t65, &r66);
                        if (o67) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 331, 87);
                        uint64_t t68 = r66;
                        gm_tftksr4op114e t69;
                        GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t62);
                        GM_ST(gm_b16_8, ((uint8_t *)&t69 + 16), t63);
                        GM_ST(uint64_t, ((uint8_t *)&t69 + 32), t68);
                        gm_b16_8 t70 = gm_f_format_n752vgl_sso7d0d((void *)NULL, cx, NULL, &t69);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
                        gm_b0_1 t72 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t61, t71);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 331, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t73 = gm_l14;
            uint64_t t74 = (uint64_t)((uint64_t)t73 + (uint64_t)((uint64_t)1ULL));
            gm_l14 = t74;
        }
    }
gm_lb6:;
    {
        {
            uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t76 = (uint8_t)(t75 == ((uint8_t)50ULL));
            if (!t76) {
                goto gm_lb12;
            }
            gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
            gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
            gm_b16_8 t79;
            GM_ST(void *, (uint8_t *)&t79, (void *)(gm_s9tdiht68h68o));
            GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(3));
            gm_b16_8 t80 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t78, t79);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t81 = gm_l8;
            uint64_t t82 = gm_l9;
            gm_tftksr4op114e t83;
            GM_ST(gm_b16_8, ((uint8_t *)&t83 + 0), t80);
            GM_ST(gm_b16_8, ((uint8_t *)&t83 + 16), t81);
            GM_ST(uint64_t, ((uint8_t *)&t83 + 32), t82);
            gm_b16_8 t84 = gm_f_format_eenp7hj_sso7d0d((void *)NULL, cx, NULL, &t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
            gm_l20 = t85;
            goto gm_lb11;
        }
gm_lb12:;
        {
            uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t87 = (uint8_t)(t86 == ((uint8_t)51ULL));
            if (!t87) {
                goto gm_lb13;
            }
            gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
            gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
            gm_b16_8 t90;
            GM_ST(void *, (uint8_t *)&t90, (void *)(gm_shde4bsckk9mt));
            GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(3));
            gm_b16_8 t91 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t92;
            GM_ST(gm_b16_8, ((uint8_t *)&t92 + 0), t91);
            gm_b16_8 t93 = gm_f_format_mdl3qib_sso7d0d((void *)NULL, cx, NULL, t92);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
            gm_l20 = t94;
            goto gm_lb11;
        }
gm_lb13:;
        {
            gm_trqfvmjtt4sij t95;
            gm_f_list_epvducg_sso7d0d((void *)&t95, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l16 = t95;
            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
            gm_l17 = t96;
            gm_l18 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t97 = gm_l18;
                    uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint8_t t99 = (t97 < t98);
                    if (!t99) {
                        goto gm_lb15;
                    }
                    {
                        void * t100 = GM_LD(void *, ((uint8_t *)&gm_l17));
                        uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint64_t t102 = gm_l18;
                        {
                            {
                                gm_b16_8 t103 = GM_LD(gm_b16_8, (((uint8_t *)t100) + (uintptr_t)t102 * 16));
                                gm_l19 = t103;
                                void * t104 = (void *)((uint8_t *)&F.l16);
                                gm_b16_8 t105 = gm_l19;
                                gm_tnpifv20irnph t106;
                                GM_ST(gm_b16_8, ((uint8_t *)&t106 + 0), t105);
                                gm_b16_8 t107 = gm_f_format_lrf035r_sso7d0d((void *)NULL, cx, NULL, t106);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
                                gm_b0_1 t109 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t104, t108);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb18;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 337, 13);
                        }
gm_lb18:;
                    }
gm_lb17:;
                    uint64_t t110 = gm_l18;
                    uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
                    gm_l18 = t111;
                }
            }
gm_lb15:;
            gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
            gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
            gm_b16_8 t114;
            GM_ST(void *, (uint8_t *)&t114, (void *)(gm_s0m0qaokk51g0));
            GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(3));
            gm_b16_8 t115 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t113, t114);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
            gm_l20 = t116;
            goto gm_lb11;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 332, 17);
    }
gm_lb11:;
    gm_b16_8 t117 = gm_l20;
    gm_l20 = t117;
    uint64_t t118 = gm_l5;
    uint8_t t119 = (t118 < ((uint64_t)16ULL));
    if (t119) {
        void * t120 = gm_l0;
        gm_t88rcucg1b7uk t121 = gm_l1;
        gm_b16_8 t122 = gm_l20;
        gm_b16_8 t123 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t120, t121, t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t123;
        goto gm_fret;
    }
    void * t124 = gm_l0;
    gm_t88rcucg1b7uk t125 = gm_l1;
    gm_b16_8 t126 = gm_f_tmp_uninit_jr39s5u_sso7d0d((void *)NULL, cx, NULL, t124, t125);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l21 = t126;
    uint64_t t127 = gm_l5;
    gm_b16_8 t128 = gm_l6;
    gm_b16_8 t129 = gm_f_vec_mask_bits_bkr7u90_sso7d0d((void *)NULL, cx, NULL, t127, t128);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l22 = t129;
    void * t130 = gm_l0;
    gm_b16_8 t131;
    GM_ST(void *, (uint8_t *)&t131, (void *)(gm_sutp11vt0fr4e));
    GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(19));
    gm_b0_1 t132 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t130, t131);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t134 = (uint8_t)(t133 == ((uint8_t)50ULL));
            if (!t134) {
                goto gm_lb21;
            }
            void * t135 = gm_l0;
            gm_b16_8 t136 = gm_l21;
            gm_b16_8 t137 = gm_l22;
            uint64_t t138 = gm_l5;
            uint8_t t139 = ((t138 == ((uint64_t)64ULL)));
            if (t139) {
                gm_l24 = ((uint64_t)18446744073709551615ULL);
            } else {
                uint64_t t140 = gm_l5;
                unsigned __int128 n141 = (unsigned __int128)t140;
                if (n141 >= 64) gm_trap_shift((uint64_t)n141, "u64", gm_src7hmnlrtmirgt, 346, 101);
                uint64_t r142 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n141);
                bool o143 = (uint64_t)(r142 >> (int)n141) != ((uint64_t)1ULL);
                if (o143) gm_trap("integer overflow in `<<`", gm_src7hmnlrtmirgt, 346, 101);
                uint64_t t144 = r142;
                uint64_t x147 = t144;
                uint64_t r145 = (uint64_t)(x147 - ((uint64_t)1ULL)); bool o146 = r145 > x147;
                if (o146) gm_trap("integer overflow in `-`", gm_src7hmnlrtmirgt, 346, 100);
                uint64_t t148 = r145;
                gm_l24 = t148;
            }
            uint64_t t149 = gm_l24;
            gm_tftksr4op114e t150;
            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 0), t136);
            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 16), t137);
            GM_ST(uint64_t, ((uint8_t *)&t150 + 32), t149);
            gm_b0_1 t151 = gm_f_linef_7852ibf_sso7d0d((void *)NULL, cx, NULL, t135, &t150);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb20;
        }
gm_lb21:;
        {
            uint8_t t152 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t153 = (uint8_t)(t152 == ((uint8_t)51ULL));
            if (!t153) {
                goto gm_lb22;
            }
            void * t154 = gm_l0;
            gm_b16_8 t155 = gm_l21;
            gm_b16_8 t156 = gm_l22;
            gm_t6j6smj7qoctu t157;
            GM_ST(gm_b16_8, ((uint8_t *)&t157 + 0), t155);
            GM_ST(gm_b16_8, ((uint8_t *)&t157 + 16), t156);
            gm_b0_1 t158 = gm_f_linef_mcgh0ca_sso7d0d((void *)NULL, cx, NULL, t154, &t157);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb20;
        }
gm_lb22:;
        {
            void * t159 = gm_l0;
            gm_b16_8 t160 = gm_l21;
            gm_b16_8 t161 = gm_l22;
            gm_t6j6smj7qoctu t162;
            GM_ST(gm_b16_8, ((uint8_t *)&t162 + 0), t160);
            GM_ST(gm_b16_8, ((uint8_t *)&t162 + 16), t161);
            gm_b0_1 t163 = gm_f_linef_i5pgj4l_sso7d0d((void *)NULL, cx, NULL, t159, &t162);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb20;
        }
gm_lb23:;
        gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 345, 5);
    }
gm_lb20:;
    void * t164 = gm_l0;
    gm_b16_8 t165;
    GM_ST(void *, (uint8_t *)&t165, (void *)(gm_s0p6vt35dv9nv));
    GM_ST(uintptr_t, (uint8_t *)&t165 + 8, (uintptr_t)(5));
    gm_b0_1 t166 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t164, t165);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t167 = gm_l0;
        gm_b16_8 t168 = gm_l21;
        gm_b16_8 t169 = gm_l20;
        gm_t6j6smj7qoctu t170;
        GM_ST(gm_b16_8, ((uint8_t *)&t170 + 0), t168);
        GM_ST(gm_b16_8, ((uint8_t *)&t170 + 16), t169);
        gm_b0_1 t171 = gm_f_linef_uu8i6ue_sso7d0d((void *)NULL, cx, NULL, t167, &t170);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t172 = gm_l0;
    gm_b16_8 t173;
    GM_ST(void *, (uint8_t *)&t173, (void *)(gm_s9d990kf69gae));
    GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(6));
    gm_b0_1 t174 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t172, t173);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t175 = gm_l21;
    F.ret = t175;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_vec_minmax_abs_4le8bpj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4) {
    struct gm_fr_vec_minmax_abs_4le8bpj F;
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l4; /* vals */
    gm_tismvprs8r13f gm_l5; /* vp */
    uint64_t gm_l6; /* n */
    gm_b16_8 gm_l9; /* a */
    gm_th2lqbo77pvsc gm_l10; /* b */
    uint8_t gm_l11; /* is_abs */
    gm_b16_8 gm_l14; /* bv */
    gm_b16_8 gm_l16; /* va */
    gm_b16_8 gm_l17; /* u */
    gm_b16_8 gm_l18; /* s */
    gm_b16_8 gm_l19; /* r */
    gm_b16_8 gm_l20; /* mask */
    gm_b16_8 gm_l21; /* sh */
    gm_b16_8 gm_l22; /* vb */
    gm_b16_8 gm_l23; /* sym */
    gm_b16_8 gm_l24; /* w */
    gm_b16_8 gm_l25; /* c */
    GM_STACK_CHECK(&F, 2293u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint8_t gm_l29;
    gm_t5o0tpv5jka2l gm_l30;
    {
        void * t6 = F.l0;
        gm_t88rcucg1b7uk t7 = gm_l2;
        gm_f_vec_parts_srl0rr9((void *)&gm_l5, t6, GM_CONV(gm_csguankko4lmhd, t7));
    }
    uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_l6 = t8;
    gm_t88rcucg1b7uk t9 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    F.l7 = t9;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 16));
    F.l8 = t10;
    void * t11 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t12, gm_src7hmnlrtmirgt, 415, 10);
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t11) + (uintptr_t)((uint64_t)0ULL) * 16));
    gm_l9 = t13;
    {
        memset(&gm_l10, 0, sizeof gm_l10);
    }
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint8_t t15 = (t14 > ((uint64_t)1ULL));
    if (t15) {
        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t16) + (uintptr_t)((uint64_t)1ULL) * 16));
        GM_ST(uint8_t, (uint8_t *)&gm_l10 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l10 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l10 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l10), t18);
        ((uint8_t *)&gm_l10)[16] = 1;
    }
    gm_t15hmfia7l7vj t19 = F.l3;
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
    uint8_t t21 = (uint8_t)((t20 == ((uint8_t)57ULL)));
    gm_t15hmfia7l7vj t22;
    GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t22 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)57ULL));
    gm_l11 = t21;
    uint8_t t23 = gm_l11;
    uint8_t t24 = (uint8_t)!t23;
    if (t24) {
        void * t25 = F.l0;
        void * t26 = GM_LD(void *, ((uint8_t *)t25));
        void * t27 = (void *)(((uint8_t *)t26) + 8);
        gm_t88rcucg1b7uk t28 = F.l7;
        uint8_t t29 = gm_f_is_float_gthejtb(t27, GM_CONV(gm_csguankko4lmhd, t28));
        gm_l27 = t29;
    } else {
        gm_l27 = ((uint8_t)0);
    }
    uint8_t t30 = gm_l27;
    if (t30) {
        gm_l26 = ((uint8_t)1);
    } else {
        uint8_t t31 = gm_l11;
        if (t31) {
            void * t32 = F.l0;
            void * t33 = GM_LD(void *, ((uint8_t *)t32));
            void * t34 = (void *)(((uint8_t *)t33) + 8);
            gm_t88rcucg1b7uk t35 = F.l7;
            uint8_t t36 = gm_f_is_integer_eo6jkc5(t34, GM_CONV(gm_csguankko4lmhd, t35));
            gm_l29 = t36;
        } else {
            gm_l29 = ((uint8_t)0);
        }
        uint8_t t37 = gm_l29;
        if (t37) {
            void * t38 = F.l0;
            void * t39 = GM_LD(void *, ((uint8_t *)t38));
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t39) + 1240));
            gm_l28 = t40;
        } else {
            gm_l28 = ((uint8_t)0);
        }
        uint8_t t41 = gm_l28;
        gm_l26 = t41;
    }
    uint8_t t42 = gm_l26;
    if (t42) {
        void * t43 = F.l0;
        gm_t88rcucg1b7uk t44 = gm_l2;
        gm_b16_8 t45 = gm_l9;
        gm_b16_8 t46 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t43, t44, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t46;
        {
            gm_th2lqbo77pvsc t47;
            memset(&t47, 0, sizeof t47);
            F.l13 = t47;
        }
        {
            {
                uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                if (!t48) {
                    goto gm_lb2;
                }
                gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                gm_l14 = t49;
                void * t50 = F.l0;
                gm_t88rcucg1b7uk t51 = gm_l2;
                gm_b16_8 t52 = gm_l14;
                gm_b16_8 t53 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t50, t51, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_th2lqbo77pvsc t54;
                GM_ST(uint8_t, (uint8_t *)&t54 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t54 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t54 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t54), t53);
                ((uint8_t *)&t54)[16] = 1;
                F.l13 = t54;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t55 = F.l0;
        void * t56 = GM_LD(void *, ((uint8_t *)t55));
        gm_tl874t2atnlh3 t57 = gm_l1;
        gm_b16_8 t58 = gm_f_src_loc_lrhtj7i((void *)NULL, cx, NULL, t56, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t58;
        {
            void * t59 = F.l0;
            gm_t88rcucg1b7uk t60 = gm_l2;
            uint64_t t61 = gm_l6;
            gm_closure t62 = ((gm_closure){(void *)gm_f_fn_51u60jn, (void *)&F.h, cx});
            gm_f_vec_lane_loop_a3gvooh((void *)&gm_l30, (void *)NULL, cx, NULL, t59, t60, t61, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t63 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
        if (t63) {
        } else {
            gm_t08olq97rscn3 t64 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l30) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t64);
            goto gm_fdone;
        }
        {
            gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l30) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
            ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t65);
            goto gm_fdone;
        }
    }
    void * t66 = F.l0;
    gm_t88rcucg1b7uk t67 = gm_l2;
    gm_b16_8 t68 = gm_l9;
    gm_b16_8 t69 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t66, t67, t68);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t69;
    void * t70 = F.l0;
    uint64_t t71 = gm_l6;
    gm_t88rcucg1b7uk t72 = F.l7;
    gm_tqs5p4n2tq19v t73;
    GM_ST(uint8_t, ((uint8_t *)&t73), ((uint8_t)0));
    ((uint8_t *)&t73)[1] = 1;
    gm_b16_8 t74 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t70, t71, t72, t73);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l17 = t74;
    void * t75 = F.l0;
    uint64_t t76 = gm_l6;
    gm_t88rcucg1b7uk t77 = F.l7;
    gm_tqs5p4n2tq19v t78;
    memset(&t78, 0, sizeof t78);
    gm_b16_8 t79 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t75, t76, t77, t78);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l18 = t79;
    gm_b16_8 t80;
    GM_ST(void *, (uint8_t *)&t80, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(0));
    gm_l19 = t80;
    {
        {
            uint8_t t81 = gm_l11;
            if (!t81) {
                goto gm_lb4;
            }
            void * t82 = F.l0;
            void * t83 = GM_LD(void *, ((uint8_t *)t82));
            void * t84 = (void *)(((uint8_t *)t83) + 8);
            gm_t88rcucg1b7uk t85 = F.l7;
            uint8_t t86 = gm_f_is_float_gthejtb(t84, GM_CONV(gm_csguankko4lmhd, t85));
            if (!t86) {
                goto gm_lb4;
            }
            uint64_t t87 = F.l8;
            uint8_t t88 = ((t87 == ((uint64_t)4ULL)));
            if (t88) {
                gm_b16_8 t89;
                GM_ST(void *, (uint8_t *)&t89, (void *)(gm_snd30h4tliigb));
                GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(11));
                gm_l20 = t89;
            } else {
                gm_b16_8 t90;
                GM_ST(void *, (uint8_t *)&t90, (void *)(gm_svaet5ugb1fj3));
                GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(21));
                gm_l20 = t90;
            }
            gm_b16_8 t91 = gm_l18;
            gm_b16_8 t92 = gm_l17;
            gm_b16_8 t93 = gm_l16;
            gm_b16_8 t94 = gm_l20;
            gm_t0uuhaljsf410 t95;
            GM_ST(gm_b16_8, ((uint8_t *)&t95 + 0), t91);
            GM_ST(gm_b16_8, ((uint8_t *)&t95 + 16), t92);
            GM_ST(gm_b16_8, ((uint8_t *)&t95 + 32), t93);
            GM_ST(gm_b16_8, ((uint8_t *)&t95 + 48), t94);
            gm_b16_8 t96 = gm_f_format_l0pq86n((void *)NULL, cx, NULL, &t95);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&t96));
            gm_l19 = t97;
            goto gm_lb3;
        }
gm_lb4:;
        uint8_t t98 = gm_l11;
        if (t98) {
            void * t99 = F.l0;
            uint32_t t100 = gm_f_fresh_5kokjmg(t99);
            gm_t88rcucg1b7uk t101;
            GM_ST(uint32_t, ((uint8_t *)&t101 + 0), t100);
            gm_b16_8 t102 = gm_f_format_61d2klb((void *)NULL, cx, NULL, t101);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l21 = t102;
            {
                void * t103 = F.l0;
                gm_b16_8 t104 = gm_l18;
                gm_b16_8 t105 = gm_l21;
                gm_b16_8 t106 = gm_l16;
                uint64_t t107 = F.l8;
                uint64_t r108; bool o109 = __builtin_mul_overflow(t107, ((uint64_t)8ULL), &r108);
                if (o109) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 448, 50);
                uint64_t t110 = r108;
                uint64_t x113 = t110;
                uint64_t r111 = (uint64_t)(x113 - ((uint64_t)1ULL)); bool o112 = r111 > x113;
                if (o112) gm_trap("integer overflow in `-`", gm_src7hmnlrtmirgt, 448, 50);
                uint64_t t114 = r111;
                gm_tttl9nsdo1iu6 t115;
                GM_ST(gm_b16_8, ((uint8_t *)&t115 + 0), t104);
                GM_ST(gm_b16_8, ((uint8_t *)&t115 + 16), t105);
                GM_ST(gm_b16_8, ((uint8_t *)&t115 + 32), t106);
                GM_ST(uint64_t, ((uint8_t *)&t115 + 48), t114);
                gm_b0_1 t116 = gm_f_linef_7cnqmuh((void *)NULL, cx, NULL, t103, &t115);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t117 = gm_l18;
                gm_b16_8 t118 = gm_l17;
                gm_b16_8 t119 = gm_l16;
                gm_b16_8 t120 = gm_l21;
                gm_b16_8 t121 = gm_l17;
                gm_b16_8 t122 = gm_l21;
                gm_tif3elqk01bdl t123;
                GM_ST(gm_b16_8, ((uint8_t *)&t123 + 0), t117);
                GM_ST(gm_b16_8, ((uint8_t *)&t123 + 16), t118);
                GM_ST(gm_b16_8, ((uint8_t *)&t123 + 32), t119);
                GM_ST(gm_b16_8, ((uint8_t *)&t123 + 48), t120);
                GM_ST(gm_b16_8, ((uint8_t *)&t123 + 64), t121);
                GM_ST(gm_b16_8, ((uint8_t *)&t123 + 80), t122);
                gm_b16_8 t124 = gm_f_format_adcs7to((void *)NULL, cx, NULL, &t123);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&t124));
                gm_l19 = t125;
            }
        } else {
            void * t126 = F.l0;
            gm_t88rcucg1b7uk t127 = gm_l2;
            uint8_t t128 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
            if (!t128) gm_trap("unwrap of null", gm_src7hmnlrtmirgt, 451, 30);
            gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
            gm_b16_8 t130 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t126, t127, t129);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l22 = t130;
            gm_t15hmfia7l7vj t131 = F.l3;
            uint8_t t132 = GM_LD(uint8_t, (((uint8_t *)&t131) + 0));
            uint8_t t133 = (uint8_t)((t132 == ((uint8_t)55ULL)));
            gm_t15hmfia7l7vj t134;
            GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t134 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)55ULL));
            if (t133) {
                gm_b16_8 t135;
                GM_ST(void *, (uint8_t *)&t135, (void *)(gm_s1f440st4mnkp));
                GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(1));
                gm_l23 = t135;
            } else {
                gm_b16_8 t136;
                GM_ST(void *, (uint8_t *)&t136, (void *)(gm_sm5be4659ulci));
                GM_ST(uintptr_t, (uint8_t *)&t136 + 8, (uintptr_t)(1));
                gm_l23 = t136;
            }
            void * t137 = F.l0;
            uint64_t t138 = gm_l6;
            gm_t88rcucg1b7uk t139 = F.l7;
            gm_tqs5p4n2tq19v t140;
            GM_ST(uint8_t, ((uint8_t *)&t140), ((uint8_t)1));
            ((uint8_t *)&t140)[1] = 1;
            gm_b16_8 t141 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t137, t138, t139, t140);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l24 = t141;
            void * t142 = F.l0;
            uint32_t t143 = gm_f_fresh_5kokjmg(t142);
            gm_t88rcucg1b7uk t144;
            GM_ST(uint32_t, ((uint8_t *)&t144 + 0), t143);
            gm_b16_8 t145 = gm_f_format_3tnvb6a((void *)NULL, cx, NULL, t144);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l25 = t145;
            {
                void * t146 = F.l0;
                gm_b16_8 t147 = gm_l17;
                gm_b16_8 t148 = gm_l25;
                gm_b16_8 t149 = gm_l17;
                gm_b16_8 t150 = gm_l24;
                gm_b16_8 t151 = gm_l16;
                gm_b16_8 t152 = gm_l23;
                gm_b16_8 t153 = gm_l22;
                gm_th2d9c7aju8hp t154;
                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 0), t147);
                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 16), t148);
                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 32), t149);
                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 48), t150);
                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 64), t151);
                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 80), t152);
                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 96), t153);
                gm_b0_1 t155 = gm_f_linef_sk93pav((void *)NULL, cx, NULL, t146, &t154);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t156 = gm_l18;
                gm_b16_8 t157 = gm_l17;
                gm_b16_8 t158 = gm_l16;
                gm_b16_8 t159 = gm_l25;
                gm_b16_8 t160 = gm_l17;
                gm_b16_8 t161 = gm_l22;
                gm_b16_8 t162 = gm_l25;
                gm_th2d9c7aju8hp t163;
                GM_ST(gm_b16_8, ((uint8_t *)&t163 + 0), t156);
                GM_ST(gm_b16_8, ((uint8_t *)&t163 + 16), t157);
                GM_ST(gm_b16_8, ((uint8_t *)&t163 + 32), t158);
                GM_ST(gm_b16_8, ((uint8_t *)&t163 + 48), t159);
                GM_ST(gm_b16_8, ((uint8_t *)&t163 + 64), t160);
                GM_ST(gm_b16_8, ((uint8_t *)&t163 + 80), t161);
                GM_ST(gm_b16_8, ((uint8_t *)&t163 + 96), t162);
                gm_b16_8 t164 = gm_f_format_l9df9v3((void *)NULL, cx, NULL, &t163);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&t164));
                gm_l19 = t165;
            }
        }
    }
gm_lb3:;
    {
        void * t166 = F.l0;
        gm_t88rcucg1b7uk t167 = gm_l2;
        gm_b16_8 t168 = gm_l19;
        gm_b16_8 t169 = gm_f_vec_store_6d0dm94((void *)NULL, cx, NULL, t166, t167, t168);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t169);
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
__attribute__((aligned(4))) void gm_f_vec_minmax_abs_4le8bpj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4) {
    struct gm_fr_vec_minmax_abs_4le8bpj F;
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l4; /* vals */
    gm_tismvprs8r13f gm_l5; /* vp */
    uint64_t gm_l6; /* n */
    gm_b16_8 gm_l9; /* a */
    gm_th2lqbo77pvsc gm_l10; /* b */
    uint8_t gm_l11; /* is_abs */
    gm_b16_8 gm_l14; /* bv */
    gm_b16_8 gm_l16; /* va */
    gm_b16_8 gm_l17; /* u */
    gm_b16_8 gm_l18; /* s */
    gm_b16_8 gm_l19; /* r */
    gm_b16_8 gm_l20; /* mask */
    gm_b16_8 gm_l21; /* sh */
    gm_b16_8 gm_l22; /* vb */
    gm_b16_8 gm_l23; /* sym */
    gm_b16_8 gm_l24; /* w */
    gm_b16_8 gm_l25; /* c */
    GM_STACK_CHECK(&F, 2293u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint8_t gm_l29;
    gm_t5o0tpv5jka2l gm_l30;
    {
        void * t6 = F.l0;
        gm_t88rcucg1b7uk t7 = gm_l2;
        gm_f_vec_parts_srl0rr9((void *)&gm_l5, t6, GM_CONV(gm_csguankko4lmhd, t7));
    }
    uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_l6 = t8;
    gm_t88rcucg1b7uk t9 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    F.l7 = t9;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 16));
    F.l8 = t10;
    void * t11 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t12, gm_src7hmnlrtmirgt, 415, 10);
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t11) + (uintptr_t)((uint64_t)0ULL) * 16));
    gm_l9 = t13;
    {
        memset(&gm_l10, 0, sizeof gm_l10);
    }
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint8_t t15 = (t14 > ((uint64_t)1ULL));
    if (t15) {
        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t16) + (uintptr_t)((uint64_t)1ULL) * 16));
        GM_ST(uint8_t, (uint8_t *)&gm_l10 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l10 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l10 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l10), t18);
        ((uint8_t *)&gm_l10)[16] = 1;
    }
    gm_t15hmfia7l7vj t19 = F.l3;
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
    uint8_t t21 = (uint8_t)((t20 == ((uint8_t)57ULL)));
    gm_t15hmfia7l7vj t22;
    GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t22 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)57ULL));
    gm_l11 = t21;
    uint8_t t23 = gm_l11;
    uint8_t t24 = (uint8_t)!t23;
    if (t24) {
        void * t25 = F.l0;
        void * t26 = GM_LD(void *, ((uint8_t *)t25));
        void * t27 = (void *)(((uint8_t *)t26) + 8);
        gm_t88rcucg1b7uk t28 = F.l7;
        uint8_t t29 = gm_f_is_float_gthejtb(t27, GM_CONV(gm_csguankko4lmhd, t28));
        gm_l27 = t29;
    } else {
        gm_l27 = ((uint8_t)0);
    }
    uint8_t t30 = gm_l27;
    if (t30) {
        gm_l26 = ((uint8_t)1);
    } else {
        uint8_t t31 = gm_l11;
        if (t31) {
            void * t32 = F.l0;
            void * t33 = GM_LD(void *, ((uint8_t *)t32));
            void * t34 = (void *)(((uint8_t *)t33) + 8);
            gm_t88rcucg1b7uk t35 = F.l7;
            uint8_t t36 = gm_f_is_integer_eo6jkc5(t34, GM_CONV(gm_csguankko4lmhd, t35));
            gm_l29 = t36;
        } else {
            gm_l29 = ((uint8_t)0);
        }
        uint8_t t37 = gm_l29;
        if (t37) {
            void * t38 = F.l0;
            void * t39 = GM_LD(void *, ((uint8_t *)t38));
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t39) + 1240));
            gm_l28 = t40;
        } else {
            gm_l28 = ((uint8_t)0);
        }
        uint8_t t41 = gm_l28;
        gm_l26 = t41;
    }
    uint8_t t42 = gm_l26;
    if (t42) {
        void * t43 = F.l0;
        gm_t88rcucg1b7uk t44 = gm_l2;
        gm_b16_8 t45 = gm_l9;
        gm_b16_8 t46 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t43, t44, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t46;
        {
            gm_th2lqbo77pvsc t47;
            memset(&t47, 0, sizeof t47);
            F.l13 = t47;
        }
        {
            {
                uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                if (!t48) {
                    goto gm_lb2;
                }
                gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                gm_l14 = t49;
                void * t50 = F.l0;
                gm_t88rcucg1b7uk t51 = gm_l2;
                gm_b16_8 t52 = gm_l14;
                gm_b16_8 t53 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t50, t51, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_th2lqbo77pvsc t54;
                GM_ST(uint8_t, (uint8_t *)&t54 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t54 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t54 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t54), t53);
                ((uint8_t *)&t54)[16] = 1;
                F.l13 = t54;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t55 = F.l0;
        void * t56 = GM_LD(void *, ((uint8_t *)t55));
        gm_tl874t2atnlh3 t57 = gm_l1;
        gm_b16_8 t58 = gm_f_src_loc_lrhtj7i_sso7d0d((void *)NULL, cx, NULL, t56, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t58;
        {
            void * t59 = F.l0;
            gm_t88rcucg1b7uk t60 = gm_l2;
            uint64_t t61 = gm_l6;
            gm_closure t62 = ((gm_closure){(void *)gm_f_fn_51u60jn, (void *)&F.h, cx});
            gm_f_vec_lane_loop_a3gvooh_sso7d0d((void *)&gm_l30, (void *)NULL, cx, NULL, t59, t60, t61, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t63 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
        if (t63) {
        } else {
            gm_t08olq97rscn3 t64 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l30) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t64);
            goto gm_fdone;
        }
        {
            gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l30) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
            ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t65);
            goto gm_fdone;
        }
    }
    void * t66 = F.l0;
    gm_t88rcucg1b7uk t67 = gm_l2;
    gm_b16_8 t68 = gm_l9;
    gm_b16_8 t69 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t66, t67, t68);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t69;
    void * t70 = F.l0;
    uint64_t t71 = gm_l6;
    gm_t88rcucg1b7uk t72 = F.l7;
    gm_tqs5p4n2tq19v t73;
    GM_ST(uint8_t, ((uint8_t *)&t73), ((uint8_t)0));
    ((uint8_t *)&t73)[1] = 1;
    gm_b16_8 t74 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t70, t71, t72, t73);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l17 = t74;
    void * t75 = F.l0;
    uint64_t t76 = gm_l6;
    gm_t88rcucg1b7uk t77 = F.l7;
    gm_tqs5p4n2tq19v t78;
    memset(&t78, 0, sizeof t78);
    gm_b16_8 t79 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t75, t76, t77, t78);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l18 = t79;
    gm_b16_8 t80;
    GM_ST(void *, (uint8_t *)&t80, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(0));
    gm_l19 = t80;
    {
        {
            uint8_t t81 = gm_l11;
            if (!t81) {
                goto gm_lb4;
            }
            void * t82 = F.l0;
            void * t83 = GM_LD(void *, ((uint8_t *)t82));
            void * t84 = (void *)(((uint8_t *)t83) + 8);
            gm_t88rcucg1b7uk t85 = F.l7;
            uint8_t t86 = gm_f_is_float_gthejtb(t84, GM_CONV(gm_csguankko4lmhd, t85));
            if (!t86) {
                goto gm_lb4;
            }
            uint64_t t87 = F.l8;
            uint8_t t88 = ((t87 == ((uint64_t)4ULL)));
            if (t88) {
                gm_b16_8 t89;
                GM_ST(void *, (uint8_t *)&t89, (void *)(gm_snd30h4tliigb));
                GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(11));
                gm_l20 = t89;
            } else {
                gm_b16_8 t90;
                GM_ST(void *, (uint8_t *)&t90, (void *)(gm_svaet5ugb1fj3));
                GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(21));
                gm_l20 = t90;
            }
            gm_b16_8 t91 = gm_l18;
            gm_b16_8 t92 = gm_l17;
            gm_b16_8 t93 = gm_l16;
            gm_b16_8 t94 = gm_l20;
            gm_t0uuhaljsf410 t95;
            GM_ST(gm_b16_8, ((uint8_t *)&t95 + 0), t91);
            GM_ST(gm_b16_8, ((uint8_t *)&t95 + 16), t92);
            GM_ST(gm_b16_8, ((uint8_t *)&t95 + 32), t93);
            GM_ST(gm_b16_8, ((uint8_t *)&t95 + 48), t94);
            gm_b16_8 t96 = gm_f_format_l0pq86n_sso7d0d((void *)NULL, cx, NULL, &t95);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&t96));
            gm_l19 = t97;
            goto gm_lb3;
        }
gm_lb4:;
        uint8_t t98 = gm_l11;
        if (t98) {
            void * t99 = F.l0;
            uint32_t t100 = gm_f_fresh_5kokjmg(t99);
            gm_t88rcucg1b7uk t101;
            GM_ST(uint32_t, ((uint8_t *)&t101 + 0), t100);
            gm_b16_8 t102 = gm_f_format_61d2klb_sso7d0d((void *)NULL, cx, NULL, t101);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l21 = t102;
            {
                void * t103 = F.l0;
                gm_b16_8 t104 = gm_l18;
                gm_b16_8 t105 = gm_l21;
                gm_b16_8 t106 = gm_l16;
                uint64_t t107 = F.l8;
                uint64_t r108; bool o109 = __builtin_mul_overflow(t107, ((uint64_t)8ULL), &r108);
                if (o109) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 448, 50);
                uint64_t t110 = r108;
                uint64_t x113 = t110;
                uint64_t r111 = (uint64_t)(x113 - ((uint64_t)1ULL)); bool o112 = r111 > x113;
                if (o112) gm_trap("integer overflow in `-`", gm_src7hmnlrtmirgt, 448, 50);
                uint64_t t114 = r111;
                gm_tttl9nsdo1iu6 t115;
                GM_ST(gm_b16_8, ((uint8_t *)&t115 + 0), t104);
                GM_ST(gm_b16_8, ((uint8_t *)&t115 + 16), t105);
                GM_ST(gm_b16_8, ((uint8_t *)&t115 + 32), t106);
                GM_ST(uint64_t, ((uint8_t *)&t115 + 48), t114);
                gm_b0_1 t116 = gm_f_linef_7cnqmuh_sso7d0d((void *)NULL, cx, NULL, t103, &t115);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t117 = gm_l18;
                gm_b16_8 t118 = gm_l17;
                gm_b16_8 t119 = gm_l16;
                gm_b16_8 t120 = gm_l21;
                gm_b16_8 t121 = gm_l17;
                gm_b16_8 t122 = gm_l21;
                gm_tif3elqk01bdl t123;
                GM_ST(gm_b16_8, ((uint8_t *)&t123 + 0), t117);
                GM_ST(gm_b16_8, ((uint8_t *)&t123 + 16), t118);
                GM_ST(gm_b16_8, ((uint8_t *)&t123 + 32), t119);
                GM_ST(gm_b16_8, ((uint8_t *)&t123 + 48), t120);
                GM_ST(gm_b16_8, ((uint8_t *)&t123 + 64), t121);
                GM_ST(gm_b16_8, ((uint8_t *)&t123 + 80), t122);
                gm_b16_8 t124 = gm_f_format_adcs7to_sso7d0d((void *)NULL, cx, NULL, &t123);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&t124));
                gm_l19 = t125;
            }
        } else {
            void * t126 = F.l0;
            gm_t88rcucg1b7uk t127 = gm_l2;
            uint8_t t128 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
            if (!t128) gm_trap("unwrap of null", gm_src7hmnlrtmirgt, 451, 30);
            gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
            gm_b16_8 t130 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t126, t127, t129);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l22 = t130;
            gm_t15hmfia7l7vj t131 = F.l3;
            uint8_t t132 = GM_LD(uint8_t, (((uint8_t *)&t131) + 0));
            uint8_t t133 = (uint8_t)((t132 == ((uint8_t)55ULL)));
            gm_t15hmfia7l7vj t134;
            GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t134 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)55ULL));
            if (t133) {
                gm_b16_8 t135;
                GM_ST(void *, (uint8_t *)&t135, (void *)(gm_s1f440st4mnkp));
                GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(1));
                gm_l23 = t135;
            } else {
                gm_b16_8 t136;
                GM_ST(void *, (uint8_t *)&t136, (void *)(gm_sm5be4659ulci));
                GM_ST(uintptr_t, (uint8_t *)&t136 + 8, (uintptr_t)(1));
                gm_l23 = t136;
            }
            void * t137 = F.l0;
            uint64_t t138 = gm_l6;
            gm_t88rcucg1b7uk t139 = F.l7;
            gm_tqs5p4n2tq19v t140;
            GM_ST(uint8_t, ((uint8_t *)&t140), ((uint8_t)1));
            ((uint8_t *)&t140)[1] = 1;
            gm_b16_8 t141 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t137, t138, t139, t140);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l24 = t141;
            void * t142 = F.l0;
            uint32_t t143 = gm_f_fresh_5kokjmg(t142);
            gm_t88rcucg1b7uk t144;
            GM_ST(uint32_t, ((uint8_t *)&t144 + 0), t143);
            gm_b16_8 t145 = gm_f_format_3tnvb6a_sso7d0d((void *)NULL, cx, NULL, t144);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l25 = t145;
            {
                void * t146 = F.l0;
                gm_b16_8 t147 = gm_l17;
                gm_b16_8 t148 = gm_l25;
                gm_b16_8 t149 = gm_l17;
                gm_b16_8 t150 = gm_l24;
                gm_b16_8 t151 = gm_l16;
                gm_b16_8 t152 = gm_l23;
                gm_b16_8 t153 = gm_l22;
                gm_th2d9c7aju8hp t154;
                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 0), t147);
                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 16), t148);
                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 32), t149);
                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 48), t150);
                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 64), t151);
                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 80), t152);
                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 96), t153);
                gm_b0_1 t155 = gm_f_linef_sk93pav_sso7d0d((void *)NULL, cx, NULL, t146, &t154);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t156 = gm_l18;
                gm_b16_8 t157 = gm_l17;
                gm_b16_8 t158 = gm_l16;
                gm_b16_8 t159 = gm_l25;
                gm_b16_8 t160 = gm_l17;
                gm_b16_8 t161 = gm_l22;
                gm_b16_8 t162 = gm_l25;
                gm_th2d9c7aju8hp t163;
                GM_ST(gm_b16_8, ((uint8_t *)&t163 + 0), t156);
                GM_ST(gm_b16_8, ((uint8_t *)&t163 + 16), t157);
                GM_ST(gm_b16_8, ((uint8_t *)&t163 + 32), t158);
                GM_ST(gm_b16_8, ((uint8_t *)&t163 + 48), t159);
                GM_ST(gm_b16_8, ((uint8_t *)&t163 + 64), t160);
                GM_ST(gm_b16_8, ((uint8_t *)&t163 + 80), t161);
                GM_ST(gm_b16_8, ((uint8_t *)&t163 + 96), t162);
                gm_b16_8 t164 = gm_f_format_l9df9v3_sso7d0d((void *)NULL, cx, NULL, &t163);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&t164));
                gm_l19 = t165;
            }
        }
    }
gm_lb3:;
    {
        void * t166 = F.l0;
        gm_t88rcucg1b7uk t167 = gm_l2;
        gm_b16_8 t168 = gm_l19;
        gm_b16_8 t169 = gm_f_vec_store_6d0dm94_sso7d0d((void *)NULL, cx, NULL, t166, t167, t168);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t169);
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
inline __attribute__((aligned(4))) void gm_f_vec_parts_srl0rr9(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_vec_parts_srl0rr9 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tlcm4lvu3g1a8 gm_l2; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_tb7u19loo3j87 gm_l3;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
        void * t5 = (void *)(((uint8_t *)t4) + 8);
        gm_t88rcucg1b7uk t6 = gm_l1;
        gm_f_vector_parts_crrfopm((void *)&gm_l3, t5, GM_CONV(gm_csguankko4lmhd, t6));
    }
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
    if (!t7) gm_trap("unwrap of null", gm_src7hmnlrtmirgt, 29, 10);
    gm_tlcm4lvu3g1a8 t8 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l3));
    gm_l2 = t8;
    {
        uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
        gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l2) + 8));
        void * t11 = gm_l0;
        gm_t88rcucg1b7uk t12 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l2) + 8));
        uint64_t t13 = gm_f_vec_lane_bytes_c5pmsp6(t11, GM_CONV(gm_csguankko4lmhd, t12));
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tismvprs8r13f *)gm_out) + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_tismvprs8r13f *)gm_out) + 0), t9);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&(*(gm_tismvprs8r13f *)gm_out) + 8), t10);
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_tismvprs8r13f *)gm_out) + 16), t13);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_csa3m9feqhg846 gm_f_vec_parts_srl0rr9_c(void * a0, gm_csguankko4lmhd a1) { gm_tismvprs8r13f gm_r; gm_f_vec_parts_srl0rr9(&gm_r, a0, a1); return GM_CONV(gm_csa3m9feqhg846, gm_r); }
__attribute__((aligned(4))) void gm_f_vec_reduce_m5gdqn2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4) {
    struct gm_fr_vec_reduce_m5gdqn2 F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t15hmfia7l7vj gm_l2; /* op */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_b16_8 gm_l4; /* v */
    gm_tismvprs8r13f gm_l5; /* vp */
    gm_t88rcucg1b7uk gm_l6; /* lane */
    gm_b16_8 gm_l7; /* va */
    gm_b16_8 gm_l8; /* ce */
    gm_b16_8 gm_l9; /* expr */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_b16_8 gm_l13; /* ut */
    gm_b16_8 gm_l14; /* expr */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* k */
    gm_b16_8 gm_l18; /* p */
    gm_b16_8 gm_l19; /* acc */
    gm_b16_8 gm_l20; /* i */
    gm_b16_8 gm_l21; /* y */
    gm_b16_8 gm_l22; /* r */
    gm_b16_8 gm_l23; /* f */
    gm_b16_8 gm_l24; /* fr */
    gm_b16_8 gm_l25; /* gt */
    GM_STACK_CHECK(&F, 2663u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l26;
    gm_t5o0tpv5jka2l gm_l27;
    {
        void * t14 = gm_l0;
        gm_t88rcucg1b7uk t15 = gm_l3;
        gm_f_vec_parts_srl0rr9((void *)&gm_l5, t14, GM_CONV(gm_csguankko4lmhd, t15));
        gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
        gm_l6 = t16;
        {
            {
                gm_t15hmfia7l7vj t17 = gm_l2;
                uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&t17) + 0));
                uint8_t t19 = (uint8_t)((t18 == ((uint8_t)47ULL)));
                if (!t19) {
                    goto gm_lb2;
                }
                uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                uint8_t t21 = (t20 <= ((uint64_t)16ULL));
                if (!t21) {
                    goto gm_lb2;
                }
                void * t22 = gm_l0;
                void * t23 = GM_LD(void *, ((uint8_t *)t22));
                void * t24 = (void *)(((uint8_t *)t23) + 8);
                gm_t88rcucg1b7uk t25 = gm_l6;
                gm_t15hmfia7l7vj t26;
                GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t26 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t26 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)47ULL));
                uint8_t t27 = gm_f_is_float_gthejtb(t24, GM_CONV(gm_csguankko4lmhd, t25));
                if (t27) {
                    gm_l26 = ((uint8_t)1);
                } else {
                    void * t28 = gm_l0;
                    void * t29 = GM_LD(void *, ((uint8_t *)t28));
                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t29) + 1240));
                    uint8_t t31 = (uint8_t)!t30;
                    gm_l26 = t31;
                }
                uint8_t t32 = gm_l26;
                if (!t32) {
                    goto gm_lb2;
                }
                void * t33 = gm_l0;
                gm_t88rcucg1b7uk t34 = gm_l3;
                gm_b16_8 t35 = gm_l4;
                gm_b16_8 t36 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t33, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t36;
                void * t37 = gm_l0;
                void * t38 = GM_LD(void *, ((uint8_t *)t37));
                void * t39 = (void *)(((uint8_t *)t38) + 8);
                gm_t88rcucg1b7uk t40 = gm_l6;
                gm_b16_8 t41 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t39, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t41;
                void * t42 = gm_l0;
                void * t43 = GM_LD(void *, ((uint8_t *)t42));
                void * t44 = (void *)(((uint8_t *)t43) + 8);
                gm_t88rcucg1b7uk t45 = gm_l6;
                uint8_t t46 = gm_f_is_float_gthejtb(t44, GM_CONV(gm_csguankko4lmhd, t45));
                if (t46) {
                    gm_b16_8 t47 = gm_l7;
                    gm_tnpifv20irnph t48;
                    GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t47);
                    gm_b16_8 t49 = gm_f_format_a7sbp9c((void *)NULL, cx, NULL, t48);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l9 = t49;
                    gm_l11 = ((uint64_t)1ULL);
                    uint64_t t50 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                    gm_l10 = t50;
                    {
                        for (;;) {
                            uint64_t t51 = gm_l11;
                            uint64_t t52 = gm_l10;
                            uint8_t t53 = (t51 < t52);
                            if (!t53) {
                                goto gm_lb3;
                            }
                            {
                                {
                                    {
                                        uint64_t t54 = gm_l11;
                                        gm_l12 = t54;
                                        gm_b16_8 t55 = gm_l9;
                                        gm_b16_8 t56 = gm_l7;
                                        uint64_t t57 = gm_l12;
                                        gm_tftksr4op114e t58;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t55);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 16), t56);
                                        GM_ST(uint64_t, ((uint8_t *)&t58 + 32), t57);
                                        gm_b16_8 t59 = gm_f_format_bl6h49l((void *)NULL, cx, NULL, &t58);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l9 = t59;
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 284, 13);
                                }
gm_lb6:;
                            }
gm_lb5:;
                            uint64_t t60 = gm_l11;
                            uint64_t t61 = (uint64_t)((uint64_t)t60 + (uint64_t)((uint64_t)1ULL));
                            gm_l11 = t61;
                        }
                    }
gm_lb3:;
                    void * t62 = gm_l0;
                    gm_t88rcucg1b7uk t63 = gm_l6;
                    gm_b16_8 t64 = gm_l9;
                    gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
                    gm_b16_8 t66 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t62, t63, t65);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t66);
                    goto gm_fdone;
                }
                uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 16));
                uint64_t r68; bool o69 = __builtin_mul_overflow(t67, ((uint64_t)8ULL), &r68);
                if (o69) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 287, 38);
                uint64_t t70 = r68;
                gm_t4ce0jd3tdro4 t71;
                GM_ST(uint64_t, ((uint8_t *)&t71 + 0), t70);
                gm_b16_8 t72 = gm_f_format_368205k((void *)NULL, cx, NULL, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t72;
                {
                    gm_b16_8 t73 = gm_l13;
                    gm_b16_8 t74 = gm_l7;
                    gm_t6j6smj7qoctu t75;
                    GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t73);
                    GM_ST(gm_b16_8, ((uint8_t *)&t75 + 16), t74);
                    gm_b16_8 t76 = gm_f_format_l240hlh((void *)NULL, cx, NULL, &t75);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t76;
                }
                gm_l16 = ((uint64_t)1ULL);
                uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                gm_l15 = t77;
                {
                    for (;;) {
                        uint64_t t78 = gm_l16;
                        uint64_t t79 = gm_l15;
                        uint8_t t80 = (t78 < t79);
                        if (!t80) {
                            goto gm_lb8;
                        }
                        {
                            {
                                {
                                    uint64_t t81 = gm_l16;
                                    gm_l17 = t81;
                                    gm_b16_8 t82 = gm_l14;
                                    gm_b16_8 t83 = gm_l13;
                                    gm_b16_8 t84 = gm_l7;
                                    uint64_t t85 = gm_l17;
                                    gm_tttl9nsdo1iu6 t86;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t86 + 0), t82);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t86 + 16), t83);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t86 + 32), t84);
                                    GM_ST(uint64_t, ((uint8_t *)&t86 + 48), t85);
                                    gm_b16_8 t87 = gm_f_format_7b3i5pt((void *)NULL, cx, NULL, &t86);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l14 = t87;
                                    goto gm_lb11;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 289, 9);
                            }
gm_lb11:;
                        }
gm_lb10:;
                        uint64_t t88 = gm_l16;
                        uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
                        gm_l16 = t89;
                    }
                }
gm_lb8:;
                {
                    void * t90 = gm_l0;
                    gm_t88rcucg1b7uk t91 = gm_l6;
                    gm_b16_8 t92 = gm_l8;
                    gm_b16_8 t93 = gm_l14;
                    gm_t6j6smj7qoctu t94;
                    GM_ST(gm_b16_8, ((uint8_t *)&t94 + 0), t92);
                    GM_ST(gm_b16_8, ((uint8_t *)&t94 + 16), t93);
                    gm_b16_8 t95 = gm_f_format_pkrd613((void *)NULL, cx, NULL, &t94);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
                    gm_b16_8 t97 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t90, t91, t96);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t97);
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        void * t98 = gm_l0;
        gm_t88rcucg1b7uk t99 = gm_l3;
        gm_b16_8 t100 = gm_l4;
        gm_b16_8 t101 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t98, t99, t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t101;
        void * t102 = gm_l0;
        gm_t88rcucg1b7uk t103 = gm_l6;
        uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 16));
        gm_b16_8 t105 = gm_l18;
        gm_b16_8 t106;
        GM_ST(void *, (uint8_t *)&t106, (void *)(gm_sicgmpca63jln));
        GM_ST(uintptr_t, (uint8_t *)&t106 + 8, (uintptr_t)(1));
        gm_b16_8 t107 = gm_f_vec_lane_at_i7st991((void *)NULL, cx, NULL, t102, t103, t104, t105, t106);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l19 = t107;
        void * t108 = gm_l0;
        uint32_t t109 = gm_f_fresh_5kokjmg(t108);
        gm_t88rcucg1b7uk t110;
        GM_ST(uint32_t, ((uint8_t *)&t110 + 0), t109);
        gm_b16_8 t111 = gm_f_format_c0h6o29((void *)NULL, cx, NULL, t110);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l20 = t111;
        void * t112 = gm_l0;
        gm_b16_8 t113 = gm_l20;
        gm_b16_8 t114 = gm_l20;
        uint64_t t115 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        gm_b16_8 t116 = gm_l20;
        gm_tmr5oep1578tb t117;
        GM_ST(gm_b16_8, ((uint8_t *)&t117 + 0), t113);
        GM_ST(gm_b16_8, ((uint8_t *)&t117 + 16), t114);
        GM_ST(uint64_t, ((uint8_t *)&t117 + 32), t115);
        GM_ST(gm_b16_8, ((uint8_t *)&t117 + 40), t116);
        gm_b0_1 t118 = gm_f_linef_6mfrmej((void *)NULL, cx, NULL, t112, &t117);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t119 = gm_l0;
        void * t120 = gm_l0;
        uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 168));
        uint64_t r122; bool o123 = __builtin_add_overflow(t121, ((uint64_t)1ULL), &r122);
        if (o123) gm_trap("integer overflow in `+`", gm_src7hmnlrtmirgt, 296, 5);
        uint64_t t124 = r122;
        GM_ST(uint64_t, (((uint8_t *)t119) + 168), t124);
        void * t125 = gm_l0;
        gm_t88rcucg1b7uk t126 = gm_l6;
        uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 16));
        gm_b16_8 t128 = gm_l18;
        gm_b16_8 t129 = gm_l20;
        gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&t129));
        gm_b16_8 t131 = gm_f_vec_lane_at_i7st991((void *)NULL, cx, NULL, t125, t126, t127, t128, t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t131;
        gm_b16_8 t132;
        GM_ST(void *, (uint8_t *)&t132, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(0));
        gm_l22 = t132;
        gm_t15hmfia7l7vj t133 = gm_l2;
        uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)&t133) + 0));
        uint8_t t135 = (uint8_t)((t134 == ((uint8_t)47ULL)));
        gm_t15hmfia7l7vj t136;
        GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t136 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t136 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)47ULL));
        if (t135) {
            void * t137 = gm_l0;
            void * t138 = GM_LD(void *, ((uint8_t *)t137));
            void * t139 = (void *)(((uint8_t *)t138) + 8);
            gm_t88rcucg1b7uk t140 = gm_l6;
            uint8_t t141 = gm_f_is_float_gthejtb(t139, GM_CONV(gm_csguankko4lmhd, t140));
            if (t141) {
                void * t142 = gm_l0;
                gm_t88rcucg1b7uk t143 = gm_l6;
                gm_b16_8 t144 = gm_l19;
                gm_b16_8 t145 = gm_l21;
                gm_t6j6smj7qoctu t146;
                GM_ST(gm_b16_8, ((uint8_t *)&t146 + 0), t144);
                GM_ST(gm_b16_8, ((uint8_t *)&t146 + 16), t145);
                gm_b16_8 t147 = gm_f_format_s4jotpe((void *)NULL, cx, NULL, &t146);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t148 = GM_LD(gm_b16_8, ((uint8_t *)&t147));
                gm_b16_8 t149 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t142, t143, t148);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t149;
            } else {
                void * t150 = gm_l0;
                gm_tl874t2atnlh3 t151 = gm_l1;
                gm_t88rcucg1b7uk t152 = gm_l6;
                gm_t9qkh0rsooc8d t153;
                GM_ST(uint8_t, ((uint8_t *)&t153 + 0), ((uint8_t)0ULL));
                gm_t88rcucg1b7uk t154 = gm_l6;
                gm_b16_8 t155 = gm_l19;
                gm_b16_8 t156 = gm_l21;
                gm_ts6oqppjh0ba3 t157;
                GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)0ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t157 + 1), t153);
                gm_f_int_binary_kp3u7i8((void *)&gm_l27, (void *)NULL, cx, NULL, t150, t151, t152, t157, t154, t155, t156);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t158 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
                if (t158) {
                } else {
                    gm_t08olq97rscn3 t159 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l27) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t159);
                    goto gm_fdone;
                }
                gm_b16_8 t160 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l27) + 8));
                gm_l22 = t160;
            }
        } else {
            void * t161 = gm_l0;
            void * t162 = GM_LD(void *, ((uint8_t *)t161));
            void * t163 = (void *)(((uint8_t *)t162) + 8);
            gm_t88rcucg1b7uk t164 = gm_l6;
            uint8_t t165 = gm_f_is_float_gthejtb(t163, GM_CONV(gm_csguankko4lmhd, t164));
            if (t165) {
                gm_t15hmfia7l7vj t166 = gm_l2;
                uint8_t t167 = GM_LD(uint8_t, (((uint8_t *)&t166) + 0));
                uint8_t t168 = (uint8_t)((t167 == ((uint8_t)48ULL)));
                gm_t15hmfia7l7vj t169;
                GM_ST(uint8_t, (uint8_t *)&t169 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t169 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t169 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t169 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t169 + 0), ((uint8_t)48ULL));
                if (t168) {
                    gm_b16_8 t170;
                    GM_ST(void *, (uint8_t *)&t170, (void *)(gm_s12ng38ve3205));
                    GM_ST(uintptr_t, (uint8_t *)&t170 + 8, (uintptr_t)(7));
                    gm_l23 = t170;
                } else {
                    gm_b16_8 t171;
                    GM_ST(void *, (uint8_t *)&t171, (void *)(gm_sgjc0ebf56hf4));
                    GM_ST(uintptr_t, (uint8_t *)&t171 + 8, (uintptr_t)(7));
                    gm_l23 = t171;
                }
                void * t172 = gm_l0;
                gm_t88rcucg1b7uk t173 = gm_l6;
                gm_b16_8 t174 = gm_l23;
                gm_b16_8 t175 = gm_l19;
                gm_b16_8 t176 = gm_l21;
                gm_tfeab279c16rr t177;
                GM_ST(gm_b16_8, ((uint8_t *)&t177 + 0), t174);
                GM_ST(gm_b16_8, ((uint8_t *)&t177 + 16), t175);
                GM_ST(gm_b16_8, ((uint8_t *)&t177 + 32), t176);
                gm_b16_8 t178 = gm_f_format_lqnh3lt((void *)NULL, cx, NULL, &t177);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t179 = GM_LD(gm_b16_8, ((uint8_t *)&t178));
                gm_b16_8 t180 = gm_f_float_from_r6b8fu0((void *)NULL, cx, NULL, t172, t173, t179);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l24 = t180;
                void * t181 = gm_l0;
                gm_t88rcucg1b7uk t182 = gm_l6;
                gm_b16_8 t183 = gm_l24;
                gm_b16_8 t184 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t181, t182, t183);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t184;
            } else {
                gm_t15hmfia7l7vj t185 = gm_l2;
                uint8_t t186 = GM_LD(uint8_t, (((uint8_t *)&t185) + 0));
                uint8_t t187 = (uint8_t)((t186 == ((uint8_t)48ULL)));
                gm_t15hmfia7l7vj t188;
                GM_ST(uint8_t, (uint8_t *)&t188 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t188 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t188 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t188 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t188 + 0), ((uint8_t)48ULL));
                if (t187) {
                    gm_b16_8 t189;
                    GM_ST(void *, (uint8_t *)&t189, (void *)(gm_s1f440st4mnkp));
                    GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(1));
                    gm_l25 = t189;
                } else {
                    gm_b16_8 t190;
                    GM_ST(void *, (uint8_t *)&t190, (void *)(gm_sm5be4659ulci));
                    GM_ST(uintptr_t, (uint8_t *)&t190 + 8, (uintptr_t)(1));
                    gm_l25 = t190;
                }
                void * t191 = gm_l0;
                gm_t88rcucg1b7uk t192 = gm_l6;
                gm_b16_8 t193 = gm_l19;
                gm_b16_8 t194 = gm_l25;
                gm_b16_8 t195 = gm_l21;
                gm_b16_8 t196 = gm_l19;
                gm_b16_8 t197 = gm_l21;
                gm_tud7oovfvnf43 t198;
                GM_ST(gm_b16_8, ((uint8_t *)&t198 + 0), t193);
                GM_ST(gm_b16_8, ((uint8_t *)&t198 + 16), t194);
                GM_ST(gm_b16_8, ((uint8_t *)&t198 + 32), t195);
                GM_ST(gm_b16_8, ((uint8_t *)&t198 + 48), t196);
                GM_ST(gm_b16_8, ((uint8_t *)&t198 + 64), t197);
                gm_b16_8 t199 = gm_f_format_eqjcikj((void *)NULL, cx, NULL, &t198);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&t199));
                gm_b16_8 t201 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t191, t192, t200);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t201;
            }
        }
    }
    {
        void * t202 = gm_l0;
        gm_b16_8 t203 = gm_l19;
        gm_b16_8 t204 = gm_l22;
        gm_t6j6smj7qoctu t205;
        GM_ST(gm_b16_8, ((uint8_t *)&t205 + 0), t203);
        GM_ST(gm_b16_8, ((uint8_t *)&t205 + 16), t204);
        gm_b0_1 t206 = gm_f_linef_uu8i6ue((void *)NULL, cx, NULL, t202, &t205);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t207 = gm_l0;
        void * t208 = gm_l0;
        uint64_t t209 = GM_LD(uint64_t, (((uint8_t *)t208) + 168));
        uint64_t x212 = t209;
        uint64_t r210 = (uint64_t)(x212 - ((uint64_t)1ULL)); bool o211 = r210 > x212;
        if (o211) gm_trap("integer overflow in `-`", gm_src7hmnlrtmirgt, 314, 5);
        uint64_t t213 = r210;
        GM_ST(uint64_t, (((uint8_t *)t207) + 168), t213);
        void * t214 = gm_l0;
        gm_b16_8 t215;
        GM_ST(void *, (uint8_t *)&t215, (void *)(gm_s2cuflhqkkuaq));
        GM_ST(uintptr_t, (uint8_t *)&t215 + 8, (uintptr_t)(1));
        gm_b0_1 t216 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t214, t215);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t217 = gm_l19;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t217);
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
__attribute__((aligned(4))) void gm_f_vec_reduce_m5gdqn2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4) {
    struct gm_fr_vec_reduce_m5gdqn2 F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t15hmfia7l7vj gm_l2; /* op */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_b16_8 gm_l4; /* v */
    gm_tismvprs8r13f gm_l5; /* vp */
    gm_t88rcucg1b7uk gm_l6; /* lane */
    gm_b16_8 gm_l7; /* va */
    gm_b16_8 gm_l8; /* ce */
    gm_b16_8 gm_l9; /* expr */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_b16_8 gm_l13; /* ut */
    gm_b16_8 gm_l14; /* expr */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* k */
    gm_b16_8 gm_l18; /* p */
    gm_b16_8 gm_l19; /* acc */
    gm_b16_8 gm_l20; /* i */
    gm_b16_8 gm_l21; /* y */
    gm_b16_8 gm_l22; /* r */
    gm_b16_8 gm_l23; /* f */
    gm_b16_8 gm_l24; /* fr */
    gm_b16_8 gm_l25; /* gt */
    GM_STACK_CHECK(&F, 2663u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l26;
    gm_t5o0tpv5jka2l gm_l27;
    {
        void * t14 = gm_l0;
        gm_t88rcucg1b7uk t15 = gm_l3;
        gm_f_vec_parts_srl0rr9((void *)&gm_l5, t14, GM_CONV(gm_csguankko4lmhd, t15));
        gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
        gm_l6 = t16;
        {
            {
                gm_t15hmfia7l7vj t17 = gm_l2;
                uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&t17) + 0));
                uint8_t t19 = (uint8_t)((t18 == ((uint8_t)47ULL)));
                if (!t19) {
                    goto gm_lb2;
                }
                uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                uint8_t t21 = (t20 <= ((uint64_t)16ULL));
                if (!t21) {
                    goto gm_lb2;
                }
                void * t22 = gm_l0;
                void * t23 = GM_LD(void *, ((uint8_t *)t22));
                void * t24 = (void *)(((uint8_t *)t23) + 8);
                gm_t88rcucg1b7uk t25 = gm_l6;
                gm_t15hmfia7l7vj t26;
                GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t26 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t26 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)47ULL));
                uint8_t t27 = gm_f_is_float_gthejtb(t24, GM_CONV(gm_csguankko4lmhd, t25));
                if (t27) {
                    gm_l26 = ((uint8_t)1);
                } else {
                    void * t28 = gm_l0;
                    void * t29 = GM_LD(void *, ((uint8_t *)t28));
                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t29) + 1240));
                    uint8_t t31 = (uint8_t)!t30;
                    gm_l26 = t31;
                }
                uint8_t t32 = gm_l26;
                if (!t32) {
                    goto gm_lb2;
                }
                void * t33 = gm_l0;
                gm_t88rcucg1b7uk t34 = gm_l3;
                gm_b16_8 t35 = gm_l4;
                gm_b16_8 t36 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t33, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t36;
                void * t37 = gm_l0;
                void * t38 = GM_LD(void *, ((uint8_t *)t37));
                void * t39 = (void *)(((uint8_t *)t38) + 8);
                gm_t88rcucg1b7uk t40 = gm_l6;
                gm_b16_8 t41 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t39, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t41;
                void * t42 = gm_l0;
                void * t43 = GM_LD(void *, ((uint8_t *)t42));
                void * t44 = (void *)(((uint8_t *)t43) + 8);
                gm_t88rcucg1b7uk t45 = gm_l6;
                uint8_t t46 = gm_f_is_float_gthejtb(t44, GM_CONV(gm_csguankko4lmhd, t45));
                if (t46) {
                    gm_b16_8 t47 = gm_l7;
                    gm_tnpifv20irnph t48;
                    GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t47);
                    gm_b16_8 t49 = gm_f_format_a7sbp9c_sso7d0d((void *)NULL, cx, NULL, t48);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l9 = t49;
                    gm_l11 = ((uint64_t)1ULL);
                    uint64_t t50 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                    gm_l10 = t50;
                    {
                        for (;;) {
                            uint64_t t51 = gm_l11;
                            uint64_t t52 = gm_l10;
                            uint8_t t53 = (t51 < t52);
                            if (!t53) {
                                goto gm_lb3;
                            }
                            {
                                {
                                    {
                                        uint64_t t54 = gm_l11;
                                        gm_l12 = t54;
                                        gm_b16_8 t55 = gm_l9;
                                        gm_b16_8 t56 = gm_l7;
                                        uint64_t t57 = gm_l12;
                                        gm_tftksr4op114e t58;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t55);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 16), t56);
                                        GM_ST(uint64_t, ((uint8_t *)&t58 + 32), t57);
                                        gm_b16_8 t59 = gm_f_format_bl6h49l_sso7d0d((void *)NULL, cx, NULL, &t58);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l9 = t59;
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 284, 13);
                                }
gm_lb6:;
                            }
gm_lb5:;
                            uint64_t t60 = gm_l11;
                            uint64_t t61 = (uint64_t)((uint64_t)t60 + (uint64_t)((uint64_t)1ULL));
                            gm_l11 = t61;
                        }
                    }
gm_lb3:;
                    void * t62 = gm_l0;
                    gm_t88rcucg1b7uk t63 = gm_l6;
                    gm_b16_8 t64 = gm_l9;
                    gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
                    gm_b16_8 t66 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t62, t63, t65);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t66);
                    goto gm_fdone;
                }
                uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 16));
                uint64_t r68; bool o69 = __builtin_mul_overflow(t67, ((uint64_t)8ULL), &r68);
                if (o69) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 287, 38);
                uint64_t t70 = r68;
                gm_t4ce0jd3tdro4 t71;
                GM_ST(uint64_t, ((uint8_t *)&t71 + 0), t70);
                gm_b16_8 t72 = gm_f_format_368205k_sso7d0d((void *)NULL, cx, NULL, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t72;
                {
                    gm_b16_8 t73 = gm_l13;
                    gm_b16_8 t74 = gm_l7;
                    gm_t6j6smj7qoctu t75;
                    GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t73);
                    GM_ST(gm_b16_8, ((uint8_t *)&t75 + 16), t74);
                    gm_b16_8 t76 = gm_f_format_l240hlh_sso7d0d((void *)NULL, cx, NULL, &t75);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t76;
                }
                gm_l16 = ((uint64_t)1ULL);
                uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                gm_l15 = t77;
                {
                    for (;;) {
                        uint64_t t78 = gm_l16;
                        uint64_t t79 = gm_l15;
                        uint8_t t80 = (t78 < t79);
                        if (!t80) {
                            goto gm_lb8;
                        }
                        {
                            {
                                {
                                    uint64_t t81 = gm_l16;
                                    gm_l17 = t81;
                                    gm_b16_8 t82 = gm_l14;
                                    gm_b16_8 t83 = gm_l13;
                                    gm_b16_8 t84 = gm_l7;
                                    uint64_t t85 = gm_l17;
                                    gm_tttl9nsdo1iu6 t86;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t86 + 0), t82);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t86 + 16), t83);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t86 + 32), t84);
                                    GM_ST(uint64_t, ((uint8_t *)&t86 + 48), t85);
                                    gm_b16_8 t87 = gm_f_format_7b3i5pt_sso7d0d((void *)NULL, cx, NULL, &t86);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l14 = t87;
                                    goto gm_lb11;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 289, 9);
                            }
gm_lb11:;
                        }
gm_lb10:;
                        uint64_t t88 = gm_l16;
                        uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
                        gm_l16 = t89;
                    }
                }
gm_lb8:;
                {
                    void * t90 = gm_l0;
                    gm_t88rcucg1b7uk t91 = gm_l6;
                    gm_b16_8 t92 = gm_l8;
                    gm_b16_8 t93 = gm_l14;
                    gm_t6j6smj7qoctu t94;
                    GM_ST(gm_b16_8, ((uint8_t *)&t94 + 0), t92);
                    GM_ST(gm_b16_8, ((uint8_t *)&t94 + 16), t93);
                    gm_b16_8 t95 = gm_f_format_pkrd613_sso7d0d((void *)NULL, cx, NULL, &t94);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
                    gm_b16_8 t97 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t90, t91, t96);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t97);
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        void * t98 = gm_l0;
        gm_t88rcucg1b7uk t99 = gm_l3;
        gm_b16_8 t100 = gm_l4;
        gm_b16_8 t101 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t98, t99, t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t101;
        void * t102 = gm_l0;
        gm_t88rcucg1b7uk t103 = gm_l6;
        uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 16));
        gm_b16_8 t105 = gm_l18;
        gm_b16_8 t106;
        GM_ST(void *, (uint8_t *)&t106, (void *)(gm_sicgmpca63jln));
        GM_ST(uintptr_t, (uint8_t *)&t106 + 8, (uintptr_t)(1));
        gm_b16_8 t107 = gm_f_vec_lane_at_i7st991_sso7d0d((void *)NULL, cx, NULL, t102, t103, t104, t105, t106);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l19 = t107;
        void * t108 = gm_l0;
        uint32_t t109 = gm_f_fresh_5kokjmg(t108);
        gm_t88rcucg1b7uk t110;
        GM_ST(uint32_t, ((uint8_t *)&t110 + 0), t109);
        gm_b16_8 t111 = gm_f_format_c0h6o29_sso7d0d((void *)NULL, cx, NULL, t110);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l20 = t111;
        void * t112 = gm_l0;
        gm_b16_8 t113 = gm_l20;
        gm_b16_8 t114 = gm_l20;
        uint64_t t115 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        gm_b16_8 t116 = gm_l20;
        gm_tmr5oep1578tb t117;
        GM_ST(gm_b16_8, ((uint8_t *)&t117 + 0), t113);
        GM_ST(gm_b16_8, ((uint8_t *)&t117 + 16), t114);
        GM_ST(uint64_t, ((uint8_t *)&t117 + 32), t115);
        GM_ST(gm_b16_8, ((uint8_t *)&t117 + 40), t116);
        gm_b0_1 t118 = gm_f_linef_6mfrmej_sso7d0d((void *)NULL, cx, NULL, t112, &t117);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t119 = gm_l0;
        void * t120 = gm_l0;
        uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 168));
        uint64_t r122; bool o123 = __builtin_add_overflow(t121, ((uint64_t)1ULL), &r122);
        if (o123) gm_trap("integer overflow in `+`", gm_src7hmnlrtmirgt, 296, 5);
        uint64_t t124 = r122;
        GM_ST(uint64_t, (((uint8_t *)t119) + 168), t124);
        void * t125 = gm_l0;
        gm_t88rcucg1b7uk t126 = gm_l6;
        uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 16));
        gm_b16_8 t128 = gm_l18;
        gm_b16_8 t129 = gm_l20;
        gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&t129));
        gm_b16_8 t131 = gm_f_vec_lane_at_i7st991_sso7d0d((void *)NULL, cx, NULL, t125, t126, t127, t128, t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t131;
        gm_b16_8 t132;
        GM_ST(void *, (uint8_t *)&t132, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(0));
        gm_l22 = t132;
        gm_t15hmfia7l7vj t133 = gm_l2;
        uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)&t133) + 0));
        uint8_t t135 = (uint8_t)((t134 == ((uint8_t)47ULL)));
        gm_t15hmfia7l7vj t136;
        GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t136 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t136 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)47ULL));
        if (t135) {
            void * t137 = gm_l0;
            void * t138 = GM_LD(void *, ((uint8_t *)t137));
            void * t139 = (void *)(((uint8_t *)t138) + 8);
            gm_t88rcucg1b7uk t140 = gm_l6;
            uint8_t t141 = gm_f_is_float_gthejtb(t139, GM_CONV(gm_csguankko4lmhd, t140));
            if (t141) {
                void * t142 = gm_l0;
                gm_t88rcucg1b7uk t143 = gm_l6;
                gm_b16_8 t144 = gm_l19;
                gm_b16_8 t145 = gm_l21;
                gm_t6j6smj7qoctu t146;
                GM_ST(gm_b16_8, ((uint8_t *)&t146 + 0), t144);
                GM_ST(gm_b16_8, ((uint8_t *)&t146 + 16), t145);
                gm_b16_8 t147 = gm_f_format_s4jotpe_sso7d0d((void *)NULL, cx, NULL, &t146);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t148 = GM_LD(gm_b16_8, ((uint8_t *)&t147));
                gm_b16_8 t149 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t142, t143, t148);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t149;
            } else {
                void * t150 = gm_l0;
                gm_tl874t2atnlh3 t151 = gm_l1;
                gm_t88rcucg1b7uk t152 = gm_l6;
                gm_t9qkh0rsooc8d t153;
                GM_ST(uint8_t, ((uint8_t *)&t153 + 0), ((uint8_t)0ULL));
                gm_t88rcucg1b7uk t154 = gm_l6;
                gm_b16_8 t155 = gm_l19;
                gm_b16_8 t156 = gm_l21;
                gm_ts6oqppjh0ba3 t157;
                GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)0ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t157 + 1), t153);
                gm_f_int_binary_kp3u7i8_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t150, t151, t152, t157, t154, t155, t156);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t158 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
                if (t158) {
                } else {
                    gm_t08olq97rscn3 t159 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l27) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t159);
                    goto gm_fdone;
                }
                gm_b16_8 t160 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l27) + 8));
                gm_l22 = t160;
            }
        } else {
            void * t161 = gm_l0;
            void * t162 = GM_LD(void *, ((uint8_t *)t161));
            void * t163 = (void *)(((uint8_t *)t162) + 8);
            gm_t88rcucg1b7uk t164 = gm_l6;
            uint8_t t165 = gm_f_is_float_gthejtb(t163, GM_CONV(gm_csguankko4lmhd, t164));
            if (t165) {
                gm_t15hmfia7l7vj t166 = gm_l2;
                uint8_t t167 = GM_LD(uint8_t, (((uint8_t *)&t166) + 0));
                uint8_t t168 = (uint8_t)((t167 == ((uint8_t)48ULL)));
                gm_t15hmfia7l7vj t169;
                GM_ST(uint8_t, (uint8_t *)&t169 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t169 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t169 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t169 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t169 + 0), ((uint8_t)48ULL));
                if (t168) {
                    gm_b16_8 t170;
                    GM_ST(void *, (uint8_t *)&t170, (void *)(gm_s12ng38ve3205));
                    GM_ST(uintptr_t, (uint8_t *)&t170 + 8, (uintptr_t)(7));
                    gm_l23 = t170;
                } else {
                    gm_b16_8 t171;
                    GM_ST(void *, (uint8_t *)&t171, (void *)(gm_sgjc0ebf56hf4));
                    GM_ST(uintptr_t, (uint8_t *)&t171 + 8, (uintptr_t)(7));
                    gm_l23 = t171;
                }
                void * t172 = gm_l0;
                gm_t88rcucg1b7uk t173 = gm_l6;
                gm_b16_8 t174 = gm_l23;
                gm_b16_8 t175 = gm_l19;
                gm_b16_8 t176 = gm_l21;
                gm_tfeab279c16rr t177;
                GM_ST(gm_b16_8, ((uint8_t *)&t177 + 0), t174);
                GM_ST(gm_b16_8, ((uint8_t *)&t177 + 16), t175);
                GM_ST(gm_b16_8, ((uint8_t *)&t177 + 32), t176);
                gm_b16_8 t178 = gm_f_format_lqnh3lt_sso7d0d((void *)NULL, cx, NULL, &t177);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t179 = GM_LD(gm_b16_8, ((uint8_t *)&t178));
                gm_b16_8 t180 = gm_f_float_from_r6b8fu0_sso7d0d((void *)NULL, cx, NULL, t172, t173, t179);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l24 = t180;
                void * t181 = gm_l0;
                gm_t88rcucg1b7uk t182 = gm_l6;
                gm_b16_8 t183 = gm_l24;
                gm_b16_8 t184 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t181, t182, t183);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t184;
            } else {
                gm_t15hmfia7l7vj t185 = gm_l2;
                uint8_t t186 = GM_LD(uint8_t, (((uint8_t *)&t185) + 0));
                uint8_t t187 = (uint8_t)((t186 == ((uint8_t)48ULL)));
                gm_t15hmfia7l7vj t188;
                GM_ST(uint8_t, (uint8_t *)&t188 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t188 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t188 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t188 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t188 + 0), ((uint8_t)48ULL));
                if (t187) {
                    gm_b16_8 t189;
                    GM_ST(void *, (uint8_t *)&t189, (void *)(gm_s1f440st4mnkp));
                    GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(1));
                    gm_l25 = t189;
                } else {
                    gm_b16_8 t190;
                    GM_ST(void *, (uint8_t *)&t190, (void *)(gm_sm5be4659ulci));
                    GM_ST(uintptr_t, (uint8_t *)&t190 + 8, (uintptr_t)(1));
                    gm_l25 = t190;
                }
                void * t191 = gm_l0;
                gm_t88rcucg1b7uk t192 = gm_l6;
                gm_b16_8 t193 = gm_l19;
                gm_b16_8 t194 = gm_l25;
                gm_b16_8 t195 = gm_l21;
                gm_b16_8 t196 = gm_l19;
                gm_b16_8 t197 = gm_l21;
                gm_tud7oovfvnf43 t198;
                GM_ST(gm_b16_8, ((uint8_t *)&t198 + 0), t193);
                GM_ST(gm_b16_8, ((uint8_t *)&t198 + 16), t194);
                GM_ST(gm_b16_8, ((uint8_t *)&t198 + 32), t195);
                GM_ST(gm_b16_8, ((uint8_t *)&t198 + 48), t196);
                GM_ST(gm_b16_8, ((uint8_t *)&t198 + 64), t197);
                gm_b16_8 t199 = gm_f_format_eqjcikj_sso7d0d((void *)NULL, cx, NULL, &t198);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&t199));
                gm_b16_8 t201 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t191, t192, t200);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t201;
            }
        }
    }
    {
        void * t202 = gm_l0;
        gm_b16_8 t203 = gm_l19;
        gm_b16_8 t204 = gm_l22;
        gm_t6j6smj7qoctu t205;
        GM_ST(gm_b16_8, ((uint8_t *)&t205 + 0), t203);
        GM_ST(gm_b16_8, ((uint8_t *)&t205 + 16), t204);
        gm_b0_1 t206 = gm_f_linef_uu8i6ue_sso7d0d((void *)NULL, cx, NULL, t202, &t205);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t207 = gm_l0;
        void * t208 = gm_l0;
        uint64_t t209 = GM_LD(uint64_t, (((uint8_t *)t208) + 168));
        uint64_t x212 = t209;
        uint64_t r210 = (uint64_t)(x212 - ((uint64_t)1ULL)); bool o211 = r210 > x212;
        if (o211) gm_trap("integer overflow in `-`", gm_src7hmnlrtmirgt, 314, 5);
        uint64_t t213 = r210;
        GM_ST(uint64_t, (((uint8_t *)t207) + 168), t213);
        void * t214 = gm_l0;
        gm_b16_8 t215;
        GM_ST(void *, (uint8_t *)&t215, (void *)(gm_s2cuflhqkkuaq));
        GM_ST(uintptr_t, (uint8_t *)&t215 + 8, (uintptr_t)(1));
        gm_b0_1 t216 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t214, t215);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t217 = gm_l19;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t217);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_select_3f37tvf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_b16_8 a5) {
    struct gm_fr_vec_select_3f37tvf F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* mt */
    gm_b16_8 gm_l3; /* m */
    gm_b16_8 gm_l4; /* a */
    gm_b16_8 gm_l5; /* b */
    gm_b16_8 gm_l6; /* vm */
    gm_b16_8 gm_l7; /* va */
    gm_b16_8 gm_l8; /* vb */
    gm_b16_8 gm_l9; /* r */
    GM_STACK_CHECK(&F, 412u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    gm_b16_8 t4 = gm_l3;
    gm_b16_8 t5 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t5;
    void * t6 = gm_l0;
    gm_t88rcucg1b7uk t7 = gm_l1;
    gm_b16_8 t8 = gm_l4;
    gm_b16_8 t9 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t9;
    void * t10 = gm_l0;
    gm_t88rcucg1b7uk t11 = gm_l1;
    gm_b16_8 t12 = gm_l5;
    gm_b16_8 t13 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t10, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t13;
    void * t14 = gm_l0;
    gm_t88rcucg1b7uk t15 = gm_l1;
    gm_b16_8 t16 = gm_l6;
    gm_b16_8 t17 = gm_l7;
    gm_b16_8 t18 = gm_l8;
    gm_b16_8 t19 = gm_f_vec_blend_2oerv54((void *)NULL, cx, NULL, t14, t15, t16, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t19;
    void * t20 = gm_l0;
    gm_t88rcucg1b7uk t21 = gm_l1;
    gm_b16_8 t22 = gm_l9;
    gm_b16_8 t23 = gm_f_vec_store_6d0dm94((void *)NULL, cx, NULL, t20, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t23;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_select_3f37tvf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_b16_8 a5) {
    struct gm_fr_vec_select_3f37tvf F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* mt */
    gm_b16_8 gm_l3; /* m */
    gm_b16_8 gm_l4; /* a */
    gm_b16_8 gm_l5; /* b */
    gm_b16_8 gm_l6; /* vm */
    gm_b16_8 gm_l7; /* va */
    gm_b16_8 gm_l8; /* vb */
    gm_b16_8 gm_l9; /* r */
    GM_STACK_CHECK(&F, 412u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    gm_b16_8 t4 = gm_l3;
    gm_b16_8 t5 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t5;
    void * t6 = gm_l0;
    gm_t88rcucg1b7uk t7 = gm_l1;
    gm_b16_8 t8 = gm_l4;
    gm_b16_8 t9 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t9;
    void * t10 = gm_l0;
    gm_t88rcucg1b7uk t11 = gm_l1;
    gm_b16_8 t12 = gm_l5;
    gm_b16_8 t13 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t10, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t13;
    void * t14 = gm_l0;
    gm_t88rcucg1b7uk t15 = gm_l1;
    gm_b16_8 t16 = gm_l6;
    gm_b16_8 t17 = gm_l7;
    gm_b16_8 t18 = gm_l8;
    gm_b16_8 t19 = gm_f_vec_blend_2oerv54_sso7d0d((void *)NULL, cx, NULL, t14, t15, t16, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t19;
    void * t20 = gm_l0;
    gm_t88rcucg1b7uk t21 = gm_l1;
    gm_b16_8 t22 = gm_l9;
    gm_b16_8 t23 = gm_f_vec_store_6d0dm94_sso7d0d((void *)NULL, cx, NULL, t20, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t23;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_shuffle_j6jmffl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_vec_shuffle_j6jmffl F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* xt */
    gm_b16_8 gm_l3; /* vals */
    gm_b16_8 gm_l4; /* lanes */
    gm_tismvprs8r13f gm_l5; /* vp */
    gm_t88rcucg1b7uk gm_l6; /* lane */
    uint64_t gm_l7; /* bytes */
    uint64_t gm_l8; /* m */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_b16_8 gm_l13; /* va */
    gm_b16_8 gm_l14; /* vb */
    gm_b16_8 gm_l15; /* tv */
    gm_b16_8 gm_l16; /* res */
    gm_b16_8 gm_l17; /* r */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* j */
    uint64_t gm_l21; /* k */
    gm_b16_8 gm_l22; /* src */
    GM_STACK_CHECK(&F, 1550u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tismvprs8r13f gm_l23;
    gm_t2lqu8jsj511d gm_l24;
    {
        void * t12 = gm_l0;
        gm_t88rcucg1b7uk t13 = gm_l2;
        gm_f_vec_parts_srl0rr9((void *)&gm_l5, t12, GM_CONV(gm_csguankko4lmhd, t13));
    }
    gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    gm_l6 = t14;
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 16));
    gm_l7 = t15;
    {
        void * t16 = gm_l0;
        gm_t88rcucg1b7uk t17 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l23, t16, GM_CONV(gm_csguankko4lmhd, t17));
    }
    uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&gm_l23));
    gm_l8 = t18;
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_epvducg((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t19;
    }
    gm_b16_8 t20 = gm_l4;
    gm_l10 = t20;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t21 = gm_l11;
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t23 = (t21 < t22);
            if (!t23) {
                goto gm_lb1;
            }
            {
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t26 = gm_l11;
                {
                    {
                        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)t24) + (uintptr_t)t26 * 8));
                        gm_l12 = t27;
                        void * t28 = (void *)((uint8_t *)&F.l9);
                        uint64_t t29 = gm_l12;
                        gm_t4ce0jd3tdro4 t30;
                        GM_ST(uint64_t, ((uint8_t *)&t30 + 0), t29);
                        gm_b16_8 t31 = gm_f_format_1amnh72((void *)NULL, cx, NULL, t30);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
                        gm_b0_1 t33 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t28, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 495, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t34 = gm_l11;
            uint64_t t35 = (uint64_t)((uint64_t)t34 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t35;
        }
    }
gm_lb1:;
    void * t36 = gm_l0;
    gm_t88rcucg1b7uk t37 = gm_l2;
    void * t38 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t39, gm_src7hmnlrtmirgt, 496, 27);
    gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)t38) + (uintptr_t)((uint64_t)0ULL) * 16));
    gm_b16_8 t41 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t36, t37, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t41;
    uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t43 = (t42 > ((uint64_t)1ULL));
    if (t43) {
        void * t44 = gm_l0;
        gm_t88rcucg1b7uk t45 = gm_l2;
        void * t46 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)t46) + (uintptr_t)((uint64_t)1ULL) * 16));
        gm_b16_8 t49 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t44, t45, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = t49;
    } else {
        gm_b16_8 t50 = gm_l13;
        gm_l14 = t50;
    }
    void * t51 = gm_l0;
    uint64_t t52 = gm_l8;
    gm_t88rcucg1b7uk t53 = gm_l6;
    gm_tqs5p4n2tq19v t54;
    memset(&t54, 0, sizeof t54);
    gm_b16_8 t55 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t51, t52, t53, t54);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t55;
    void * t56 = gm_l0;
    gm_t88rcucg1b7uk t57 = gm_l1;
    gm_b16_8 t58 = gm_f_tmp_uninit_jr39s5u((void *)NULL, cx, NULL, t56, t57);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t58;
    void * t59 = gm_l0;
    uint32_t t60 = gm_f_fresh_5kokjmg(t59);
    gm_t88rcucg1b7uk t61;
    GM_ST(uint32_t, ((uint8_t *)&t61 + 0), t60);
    gm_b16_8 t62 = gm_f_format_1mojd22((void *)NULL, cx, NULL, t61);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l17 = t62;
    void * t63 = gm_l0;
    gm_b16_8 t64;
    GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sb22ajpcscr7v));
    GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(40));
    gm_b0_1 t65 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t63, t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t66 = gm_l0;
        gm_b16_8 t67 = gm_l15;
        gm_b16_8 t68 = gm_l17;
        gm_b16_8 t69 = gm_l13;
        gm_b16_8 t70 = gm_l14;
        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
        gm_b16_8 t73;
        GM_ST(void *, (uint8_t *)&t73, (void *)(gm_sg5gdnrith2i6));
        GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(2));
        gm_b16_8 t74 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t72, t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tud7oovfvnf43 t75;
        GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t67);
        GM_ST(gm_b16_8, ((uint8_t *)&t75 + 16), t68);
        GM_ST(gm_b16_8, ((uint8_t *)&t75 + 32), t69);
        GM_ST(gm_b16_8, ((uint8_t *)&t75 + 48), t70);
        GM_ST(gm_b16_8, ((uint8_t *)&t75 + 64), t74);
        gm_b0_1 t76 = gm_f_linef_ssnaj62((void *)NULL, cx, NULL, t66, &t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t77 = gm_l0;
        gm_b16_8 t78 = gm_l16;
        gm_b16_8 t79 = gm_l17;
        gm_b16_8 t80 = gm_l16;
        gm_tfeab279c16rr t81;
        GM_ST(gm_b16_8, ((uint8_t *)&t81 + 0), t78);
        GM_ST(gm_b16_8, ((uint8_t *)&t81 + 16), t79);
        GM_ST(gm_b16_8, ((uint8_t *)&t81 + 32), t80);
        gm_b0_1 t82 = gm_f_linef_ar0alse((void *)NULL, cx, NULL, t77, &t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t83 = gm_l0;
    gm_b16_8 t84;
    GM_ST(void *, (uint8_t *)&t84, (void *)(gm_s0p6vt35dv9nv));
    GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(5));
    gm_b0_1 t85 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t83, t84);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t86 = gm_l4;
    gm_l18 = t86;
    gm_l19 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t87 = gm_l19;
            uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
            uint8_t t89 = (t87 < t88);
            if (!t89) {
                goto gm_lb6;
            }
            {
                uint64_t t90 = gm_l19;
                void * t91 = GM_LD(void *, ((uint8_t *)&gm_l18));
                uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint64_t t93 = gm_l19;
                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)t91) + (uintptr_t)t93 * 8));
                gm_t2lqu8jsj511d t95;
                GM_ST(uint64_t, ((uint8_t *)&t95 + 0), t90);
                GM_ST(uint64_t, ((uint8_t *)&t95 + 8), t94);
                gm_l24 = t95;
                {
                    {
                        uint64_t t96 = GM_LD(uint64_t, ((uint8_t *)&gm_l24));
                        gm_l20 = t96;
                        uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                        gm_l21 = t97;
                        uint64_t t98 = gm_l21;
                        uint64_t t99 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                        uint8_t t100 = (t98 >= t99);
                        if (t100) {
                            gm_b16_8 t101 = gm_l14;
                            gm_l22 = t101;
                        } else {
                            gm_b16_8 t102 = gm_l13;
                            gm_l22 = t102;
                        }
                        void * t103 = gm_l0;
                        gm_b16_8 t104 = gm_l16;
                        uint64_t t105 = gm_l20;
                        uint64_t t106 = (uint64_t)t105;
                        uint64_t t107 = gm_l7;
                        uint64_t r108; bool o109 = __builtin_mul_overflow(t106, t107, &r108);
                        if (o109) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 507, 85);
                        uint64_t t110 = r108;
                        gm_b16_8 t111 = gm_l22;
                        uint64_t t112 = gm_l21;
                        uint64_t t113 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                        if (t113 == 0) gm_trap("division by zero", gm_src7hmnlrtmirgt, 507, 106);
                        uint64_t t114 = (uint64_t)(t112 % t113);
                        uint64_t t115 = gm_l7;
                        uint64_t t116 = gm_l7;
                        gm_tojgkug7b9arn t117;
                        GM_ST(gm_b16_8, ((uint8_t *)&t117 + 0), t104);
                        GM_ST(uint64_t, ((uint8_t *)&t117 + 16), t110);
                        GM_ST(gm_b16_8, ((uint8_t *)&t117 + 24), t111);
                        GM_ST(uint64_t, ((uint8_t *)&t117 + 40), t114);
                        GM_ST(uint64_t, ((uint8_t *)&t117 + 48), t115);
                        GM_ST(uint64_t, ((uint8_t *)&t117 + 56), t116);
                        gm_b0_1 t118 = gm_f_linef_bav9cte((void *)NULL, cx, NULL, t103, &t117);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 505, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t119 = gm_l19;
            uint64_t t120 = (uint64_t)((uint64_t)t119 + (uint64_t)((uint64_t)1ULL));
            gm_l19 = t120;
        }
    }
gm_lb6:;
    void * t121 = gm_l0;
    gm_b16_8 t122;
    GM_ST(void *, (uint8_t *)&t122, (void *)(gm_s9d990kf69gae));
    GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(6));
    gm_b0_1 t123 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t121, t122);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t124 = gm_l16;
    F.ret = t124;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_shuffle_j6jmffl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_vec_shuffle_j6jmffl F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* xt */
    gm_b16_8 gm_l3; /* vals */
    gm_b16_8 gm_l4; /* lanes */
    gm_tismvprs8r13f gm_l5; /* vp */
    gm_t88rcucg1b7uk gm_l6; /* lane */
    uint64_t gm_l7; /* bytes */
    uint64_t gm_l8; /* m */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_b16_8 gm_l13; /* va */
    gm_b16_8 gm_l14; /* vb */
    gm_b16_8 gm_l15; /* tv */
    gm_b16_8 gm_l16; /* res */
    gm_b16_8 gm_l17; /* r */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* j */
    uint64_t gm_l21; /* k */
    gm_b16_8 gm_l22; /* src */
    GM_STACK_CHECK(&F, 1550u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tismvprs8r13f gm_l23;
    gm_t2lqu8jsj511d gm_l24;
    {
        void * t12 = gm_l0;
        gm_t88rcucg1b7uk t13 = gm_l2;
        gm_f_vec_parts_srl0rr9((void *)&gm_l5, t12, GM_CONV(gm_csguankko4lmhd, t13));
    }
    gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    gm_l6 = t14;
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 16));
    gm_l7 = t15;
    {
        void * t16 = gm_l0;
        gm_t88rcucg1b7uk t17 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l23, t16, GM_CONV(gm_csguankko4lmhd, t17));
    }
    uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&gm_l23));
    gm_l8 = t18;
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_epvducg_sso7d0d((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t19;
    }
    gm_b16_8 t20 = gm_l4;
    gm_l10 = t20;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t21 = gm_l11;
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t23 = (t21 < t22);
            if (!t23) {
                goto gm_lb1;
            }
            {
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t26 = gm_l11;
                {
                    {
                        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)t24) + (uintptr_t)t26 * 8));
                        gm_l12 = t27;
                        void * t28 = (void *)((uint8_t *)&F.l9);
                        uint64_t t29 = gm_l12;
                        gm_t4ce0jd3tdro4 t30;
                        GM_ST(uint64_t, ((uint8_t *)&t30 + 0), t29);
                        gm_b16_8 t31 = gm_f_format_1amnh72_sso7d0d((void *)NULL, cx, NULL, t30);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
                        gm_b0_1 t33 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t28, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 495, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t34 = gm_l11;
            uint64_t t35 = (uint64_t)((uint64_t)t34 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t35;
        }
    }
gm_lb1:;
    void * t36 = gm_l0;
    gm_t88rcucg1b7uk t37 = gm_l2;
    void * t38 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t39, gm_src7hmnlrtmirgt, 496, 27);
    gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)t38) + (uintptr_t)((uint64_t)0ULL) * 16));
    gm_b16_8 t41 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t36, t37, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t41;
    uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t43 = (t42 > ((uint64_t)1ULL));
    if (t43) {
        void * t44 = gm_l0;
        gm_t88rcucg1b7uk t45 = gm_l2;
        void * t46 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)t46) + (uintptr_t)((uint64_t)1ULL) * 16));
        gm_b16_8 t49 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t44, t45, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = t49;
    } else {
        gm_b16_8 t50 = gm_l13;
        gm_l14 = t50;
    }
    void * t51 = gm_l0;
    uint64_t t52 = gm_l8;
    gm_t88rcucg1b7uk t53 = gm_l6;
    gm_tqs5p4n2tq19v t54;
    memset(&t54, 0, sizeof t54);
    gm_b16_8 t55 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t51, t52, t53, t54);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t55;
    void * t56 = gm_l0;
    gm_t88rcucg1b7uk t57 = gm_l1;
    gm_b16_8 t58 = gm_f_tmp_uninit_jr39s5u_sso7d0d((void *)NULL, cx, NULL, t56, t57);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t58;
    void * t59 = gm_l0;
    uint32_t t60 = gm_f_fresh_5kokjmg(t59);
    gm_t88rcucg1b7uk t61;
    GM_ST(uint32_t, ((uint8_t *)&t61 + 0), t60);
    gm_b16_8 t62 = gm_f_format_1mojd22_sso7d0d((void *)NULL, cx, NULL, t61);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l17 = t62;
    void * t63 = gm_l0;
    gm_b16_8 t64;
    GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sb22ajpcscr7v));
    GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(40));
    gm_b0_1 t65 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t63, t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t66 = gm_l0;
        gm_b16_8 t67 = gm_l15;
        gm_b16_8 t68 = gm_l17;
        gm_b16_8 t69 = gm_l13;
        gm_b16_8 t70 = gm_l14;
        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
        gm_b16_8 t73;
        GM_ST(void *, (uint8_t *)&t73, (void *)(gm_sg5gdnrith2i6));
        GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(2));
        gm_b16_8 t74 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t72, t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tud7oovfvnf43 t75;
        GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t67);
        GM_ST(gm_b16_8, ((uint8_t *)&t75 + 16), t68);
        GM_ST(gm_b16_8, ((uint8_t *)&t75 + 32), t69);
        GM_ST(gm_b16_8, ((uint8_t *)&t75 + 48), t70);
        GM_ST(gm_b16_8, ((uint8_t *)&t75 + 64), t74);
        gm_b0_1 t76 = gm_f_linef_ssnaj62_sso7d0d((void *)NULL, cx, NULL, t66, &t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t77 = gm_l0;
        gm_b16_8 t78 = gm_l16;
        gm_b16_8 t79 = gm_l17;
        gm_b16_8 t80 = gm_l16;
        gm_tfeab279c16rr t81;
        GM_ST(gm_b16_8, ((uint8_t *)&t81 + 0), t78);
        GM_ST(gm_b16_8, ((uint8_t *)&t81 + 16), t79);
        GM_ST(gm_b16_8, ((uint8_t *)&t81 + 32), t80);
        gm_b0_1 t82 = gm_f_linef_ar0alse_sso7d0d((void *)NULL, cx, NULL, t77, &t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t83 = gm_l0;
    gm_b16_8 t84;
    GM_ST(void *, (uint8_t *)&t84, (void *)(gm_s0p6vt35dv9nv));
    GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(5));
    gm_b0_1 t85 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t83, t84);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t86 = gm_l4;
    gm_l18 = t86;
    gm_l19 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t87 = gm_l19;
            uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
            uint8_t t89 = (t87 < t88);
            if (!t89) {
                goto gm_lb6;
            }
            {
                uint64_t t90 = gm_l19;
                void * t91 = GM_LD(void *, ((uint8_t *)&gm_l18));
                uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint64_t t93 = gm_l19;
                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)t91) + (uintptr_t)t93 * 8));
                gm_t2lqu8jsj511d t95;
                GM_ST(uint64_t, ((uint8_t *)&t95 + 0), t90);
                GM_ST(uint64_t, ((uint8_t *)&t95 + 8), t94);
                gm_l24 = t95;
                {
                    {
                        uint64_t t96 = GM_LD(uint64_t, ((uint8_t *)&gm_l24));
                        gm_l20 = t96;
                        uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                        gm_l21 = t97;
                        uint64_t t98 = gm_l21;
                        uint64_t t99 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                        uint8_t t100 = (t98 >= t99);
                        if (t100) {
                            gm_b16_8 t101 = gm_l14;
                            gm_l22 = t101;
                        } else {
                            gm_b16_8 t102 = gm_l13;
                            gm_l22 = t102;
                        }
                        void * t103 = gm_l0;
                        gm_b16_8 t104 = gm_l16;
                        uint64_t t105 = gm_l20;
                        uint64_t t106 = (uint64_t)t105;
                        uint64_t t107 = gm_l7;
                        uint64_t r108; bool o109 = __builtin_mul_overflow(t106, t107, &r108);
                        if (o109) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 507, 85);
                        uint64_t t110 = r108;
                        gm_b16_8 t111 = gm_l22;
                        uint64_t t112 = gm_l21;
                        uint64_t t113 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                        if (t113 == 0) gm_trap("division by zero", gm_src7hmnlrtmirgt, 507, 106);
                        uint64_t t114 = (uint64_t)(t112 % t113);
                        uint64_t t115 = gm_l7;
                        uint64_t t116 = gm_l7;
                        gm_tojgkug7b9arn t117;
                        GM_ST(gm_b16_8, ((uint8_t *)&t117 + 0), t104);
                        GM_ST(uint64_t, ((uint8_t *)&t117 + 16), t110);
                        GM_ST(gm_b16_8, ((uint8_t *)&t117 + 24), t111);
                        GM_ST(uint64_t, ((uint8_t *)&t117 + 40), t114);
                        GM_ST(uint64_t, ((uint8_t *)&t117 + 48), t115);
                        GM_ST(uint64_t, ((uint8_t *)&t117 + 56), t116);
                        gm_b0_1 t118 = gm_f_linef_bav9cte_sso7d0d((void *)NULL, cx, NULL, t103, &t117);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 505, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t119 = gm_l19;
            uint64_t t120 = (uint64_t)((uint64_t)t119 + (uint64_t)((uint64_t)1ULL));
            gm_l19 = t120;
        }
    }
gm_lb6:;
    void * t121 = gm_l0;
    gm_b16_8 t122;
    GM_ST(void *, (uint8_t *)&t122, (void *)(gm_s9d990kf69gae));
    GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(6));
    gm_b0_1 t123 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t121, t122);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t124 = gm_l16;
    F.ret = t124;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_store_6d0dm94(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_vec_store_6d0dm94 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* x */
    gm_b16_8 gm_l3; /* res */
    gm_b16_8 gm_l4; /* n */
    GM_STACK_CHECK(&F, 368u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4 = gm_f_tmp_uninit_jr39s5u((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t4;
    void * t5 = gm_l0;
    uint32_t t6 = gm_f_fresh_5kokjmg(t5);
    gm_t88rcucg1b7uk t7;
    GM_ST(uint32_t, ((uint8_t *)&t7 + 0), t6);
    gm_b16_8 t8 = gm_f_format_1mojd22((void *)NULL, cx, NULL, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t8;
    void * t9 = gm_l0;
    gm_b16_8 t10 = gm_l2;
    gm_b16_8 t11 = gm_l4;
    gm_b16_8 t12 = gm_l2;
    gm_b16_8 t13 = gm_l3;
    gm_b16_8 t14 = gm_l4;
    gm_b16_8 t15 = gm_l3;
    gm_tif3elqk01bdl t16;
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t10);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 16), t11);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 32), t12);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 48), t13);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 64), t14);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 80), t15);
    gm_b0_1 t17 = gm_f_linef_4bjepb3((void *)NULL, cx, NULL, t9, &t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t18 = gm_l3;
    F.ret = t18;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vec_store_6d0dm94_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_vec_store_6d0dm94 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* x */
    gm_b16_8 gm_l3; /* res */
    gm_b16_8 gm_l4; /* n */
    GM_STACK_CHECK(&F, 368u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4 = gm_f_tmp_uninit_jr39s5u_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t4;
    void * t5 = gm_l0;
    uint32_t t6 = gm_f_fresh_5kokjmg(t5);
    gm_t88rcucg1b7uk t7;
    GM_ST(uint32_t, ((uint8_t *)&t7 + 0), t6);
    gm_b16_8 t8 = gm_f_format_1mojd22_sso7d0d((void *)NULL, cx, NULL, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t8;
    void * t9 = gm_l0;
    gm_b16_8 t10 = gm_l2;
    gm_b16_8 t11 = gm_l4;
    gm_b16_8 t12 = gm_l2;
    gm_b16_8 t13 = gm_l3;
    gm_b16_8 t14 = gm_l4;
    gm_b16_8 t15 = gm_l3;
    gm_tif3elqk01bdl t16;
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t10);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 16), t11);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 32), t12);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 48), t13);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 64), t14);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 80), t15);
    gm_b0_1 t17 = gm_f_linef_4bjepb3_sso7d0d((void *)NULL, cx, NULL, t9, &t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t18 = gm_l3;
    F.ret = t18;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_swizzle_i6k84he(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_vec_swizzle_i6k84he F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* it */
    gm_b16_8 gm_l3; /* v */
    gm_b16_8 gm_l4; /* idx */
    uint64_t gm_l5; /* n */
    gm_b16_8 gm_l6; /* va */
    gm_b16_8 gm_l7; /* vi */
    gm_b16_8 gm_l8; /* res */
    gm_b16_8 gm_l9; /* b */
    gm_b16_8 gm_l10; /* i */
    GM_STACK_CHECK(&F, 1642u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tismvprs8r13f gm_l11;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l11, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
    gm_l5 = t4;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_b16_8 t7 = gm_l3;
    gm_b16_8 t8 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t8;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l2;
    gm_b16_8 t11 = gm_l4;
    gm_b16_8 t12 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t12;
    void * t13 = gm_l0;
    gm_t88rcucg1b7uk t14 = gm_l1;
    gm_b16_8 t15 = gm_f_tmp_uninit_jr39s5u((void *)NULL, cx, NULL, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t15;
    uint64_t t16 = gm_l5;
    uint8_t t17 = ((t16 == ((uint64_t)16ULL)));
    if (t17) {
        void * t18 = gm_l0;
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sda3e1h0cqfji));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(22));
        gm_b0_1 t20 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t21 = gm_l0;
        uint32_t t22 = gm_f_fresh_5kokjmg(t21);
        gm_t88rcucg1b7uk t23;
        GM_ST(uint32_t, ((uint8_t *)&t23 + 0), t22);
        gm_b16_8 t24 = gm_f_format_12uv53h((void *)NULL, cx, NULL, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t24;
        void * t25 = gm_l0;
        gm_b16_8 t26 = gm_l9;
        gm_tnpifv20irnph t27;
        GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t26);
        gm_b0_1 t28 = gm_f_linef_09tg3dl((void *)NULL, cx, NULL, t25, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t29 = gm_l0;
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s3jd29q0jj31m));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(70));
        gm_b0_1 t31 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t29, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t32 = gm_l0;
            gm_b16_8 t33 = gm_l9;
            gm_b16_8 t34 = gm_l9;
            gm_b16_8 t35 = gm_l7;
            gm_tfeab279c16rr t36;
            GM_ST(gm_b16_8, ((uint8_t *)&t36 + 0), t33);
            GM_ST(gm_b16_8, ((uint8_t *)&t36 + 16), t34);
            GM_ST(gm_b16_8, ((uint8_t *)&t36 + 32), t35);
            gm_b0_1 t37 = gm_f_linef_ki2goma((void *)NULL, cx, NULL, t32, &t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t38 = gm_l0;
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_s4blsi4bpb05j));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(23));
        gm_b0_1 t40 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t38, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t41 = gm_l0;
            gm_b16_8 t42 = gm_l9;
            gm_b16_8 t43 = gm_l9;
            gm_b16_8 t44 = gm_l7;
            gm_b16_8 t45 = gm_l9;
            gm_t0uuhaljsf410 t46;
            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t42);
            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 16), t43);
            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 32), t44);
            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 48), t45);
            gm_b0_1 t47 = gm_f_linef_hs6cbi8((void *)NULL, cx, NULL, t41, &t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t48 = gm_l0;
        gm_b16_8 t49;
        GM_ST(void *, (uint8_t *)&t49, (void *)(gm_s0p6vt35dv9nv));
        GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(5));
        gm_b0_1 t50 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t48, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t51 = gm_l0;
            gm_b16_8 t52 = gm_l9;
            gm_b16_8 t53 = gm_l9;
            gm_b16_8 t54 = gm_l7;
            gm_b16_8 t55 = gm_l9;
            gm_b16_8 t56 = gm_l7;
            gm_tud7oovfvnf43 t57;
            GM_ST(gm_b16_8, ((uint8_t *)&t57 + 0), t52);
            GM_ST(gm_b16_8, ((uint8_t *)&t57 + 16), t53);
            GM_ST(gm_b16_8, ((uint8_t *)&t57 + 32), t54);
            GM_ST(gm_b16_8, ((uint8_t *)&t57 + 48), t55);
            GM_ST(gm_b16_8, ((uint8_t *)&t57 + 64), t56);
            gm_b0_1 t58 = gm_f_linef_6qtppba((void *)NULL, cx, NULL, t51, &t57);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t59 = gm_l0;
        gm_b16_8 t60;
        GM_ST(void *, (uint8_t *)&t60, (void *)(gm_s9d990kf69gae));
        GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(6));
        gm_b0_1 t61 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t62 = gm_l0;
            gm_b16_8 t63 = gm_l9;
            gm_b16_8 t64 = gm_l9;
            gm_b16_8 t65 = gm_l6;
            gm_b16_8 t66 = gm_l8;
            gm_t0uuhaljsf410 t67;
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t63);
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 16), t64);
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 32), t65);
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 48), t66);
            gm_b0_1 t68 = gm_f_linef_9cio9p4((void *)NULL, cx, NULL, t62, &t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t69 = gm_l0;
        gm_b16_8 t70;
        GM_ST(void *, (uint8_t *)&t70, (void *)(gm_s0p6vt35dv9nv));
        GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(5));
        gm_b0_1 t71 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t69, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t72 = gm_l0;
    uint32_t t73 = gm_f_fresh_5kokjmg(t72);
    gm_t88rcucg1b7uk t74;
    GM_ST(uint32_t, ((uint8_t *)&t74 + 0), t73);
    gm_b16_8 t75 = gm_f_format_c0h6o29((void *)NULL, cx, NULL, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t75;
    {
        void * t76 = gm_l0;
        uint64_t t77 = gm_l5;
        uint64_t t78 = gm_l5;
        uint64_t t79 = gm_l5;
        gm_b16_8 t80 = gm_l6;
        uint64_t t81 = gm_l5;
        gm_b16_8 t82 = gm_l7;
        uint64_t t83 = gm_l5;
        gm_tihdgvqlhqk2h t84;
        GM_ST(uint64_t, ((uint8_t *)&t84 + 0), t77);
        GM_ST(uint64_t, ((uint8_t *)&t84 + 8), t78);
        GM_ST(uint64_t, ((uint8_t *)&t84 + 16), t79);
        GM_ST(gm_b16_8, ((uint8_t *)&t84 + 24), t80);
        GM_ST(uint64_t, ((uint8_t *)&t84 + 40), t81);
        GM_ST(gm_b16_8, ((uint8_t *)&t84 + 48), t82);
        GM_ST(uint64_t, ((uint8_t *)&t84 + 64), t83);
        gm_b0_1 t85 = gm_f_linef_6mvte4k((void *)NULL, cx, NULL, t76, &t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t86 = gm_l0;
        gm_b16_8 t87 = gm_l10;
        gm_b16_8 t88 = gm_l10;
        uint64_t t89 = gm_l5;
        gm_b16_8 t90 = gm_l10;
        gm_b16_8 t91 = gm_l10;
        gm_b16_8 t92 = gm_l10;
        uint64_t t93 = gm_l5;
        gm_b16_8 t94 = gm_l10;
        uint64_t t95 = gm_l5;
        uint64_t x98 = t95;
        uint64_t r96 = (uint64_t)(x98 - ((uint64_t)1ULL)); bool o97 = r96 > x98;
        if (o97) gm_trap("integer overflow in `-`", gm_src7hmnlrtmirgt, 539, 116);
        uint64_t t99 = r96;
        gm_tl909o4qcusmv t100;
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t87);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 16), t88);
        GM_ST(uint64_t, ((uint8_t *)&t100 + 32), t89);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 40), t90);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 56), t91);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 72), t92);
        GM_ST(uint64_t, ((uint8_t *)&t100 + 88), t93);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 96), t94);
        GM_ST(uint64_t, ((uint8_t *)&t100 + 112), t99);
        gm_b0_1 t101 = gm_f_linef_cm3knm8((void *)NULL, cx, NULL, t86, &t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t102 = gm_l0;
        gm_b16_8 t103 = gm_l8;
        uint64_t t104 = gm_l5;
        gm_t3877pk7lv748 t105;
        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t103);
        GM_ST(uint64_t, ((uint8_t *)&t105 + 16), t104);
        gm_b0_1 t106 = gm_f_linef_4sil7dp((void *)NULL, cx, NULL, t102, &t105);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t107 = gm_l5;
    uint8_t t108 = ((t107 == ((uint64_t)16ULL)));
    if (t108) {
        void * t109 = gm_l0;
        gm_b16_8 t110;
        GM_ST(void *, (uint8_t *)&t110, (void *)(gm_s9d990kf69gae));
        GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(6));
        gm_b0_1 t111 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t109, t110);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t112 = gm_l8;
    F.ret = t112;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_swizzle_i6k84he_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_vec_swizzle_i6k84he F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* it */
    gm_b16_8 gm_l3; /* v */
    gm_b16_8 gm_l4; /* idx */
    uint64_t gm_l5; /* n */
    gm_b16_8 gm_l6; /* va */
    gm_b16_8 gm_l7; /* vi */
    gm_b16_8 gm_l8; /* res */
    gm_b16_8 gm_l9; /* b */
    gm_b16_8 gm_l10; /* i */
    GM_STACK_CHECK(&F, 1642u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tismvprs8r13f gm_l11;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_f_vec_parts_srl0rr9((void *)&gm_l11, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
    gm_l5 = t4;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_b16_8 t7 = gm_l3;
    gm_b16_8 t8 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t8;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l2;
    gm_b16_8 t11 = gm_l4;
    gm_b16_8 t12 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t12;
    void * t13 = gm_l0;
    gm_t88rcucg1b7uk t14 = gm_l1;
    gm_b16_8 t15 = gm_f_tmp_uninit_jr39s5u_sso7d0d((void *)NULL, cx, NULL, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t15;
    uint64_t t16 = gm_l5;
    uint8_t t17 = ((t16 == ((uint64_t)16ULL)));
    if (t17) {
        void * t18 = gm_l0;
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sda3e1h0cqfji));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(22));
        gm_b0_1 t20 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t21 = gm_l0;
        uint32_t t22 = gm_f_fresh_5kokjmg(t21);
        gm_t88rcucg1b7uk t23;
        GM_ST(uint32_t, ((uint8_t *)&t23 + 0), t22);
        gm_b16_8 t24 = gm_f_format_12uv53h_sso7d0d((void *)NULL, cx, NULL, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t24;
        void * t25 = gm_l0;
        gm_b16_8 t26 = gm_l9;
        gm_tnpifv20irnph t27;
        GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t26);
        gm_b0_1 t28 = gm_f_linef_09tg3dl_sso7d0d((void *)NULL, cx, NULL, t25, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t29 = gm_l0;
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s3jd29q0jj31m));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(70));
        gm_b0_1 t31 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t29, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t32 = gm_l0;
            gm_b16_8 t33 = gm_l9;
            gm_b16_8 t34 = gm_l9;
            gm_b16_8 t35 = gm_l7;
            gm_tfeab279c16rr t36;
            GM_ST(gm_b16_8, ((uint8_t *)&t36 + 0), t33);
            GM_ST(gm_b16_8, ((uint8_t *)&t36 + 16), t34);
            GM_ST(gm_b16_8, ((uint8_t *)&t36 + 32), t35);
            gm_b0_1 t37 = gm_f_linef_ki2goma_sso7d0d((void *)NULL, cx, NULL, t32, &t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t38 = gm_l0;
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_s4blsi4bpb05j));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(23));
        gm_b0_1 t40 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t38, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t41 = gm_l0;
            gm_b16_8 t42 = gm_l9;
            gm_b16_8 t43 = gm_l9;
            gm_b16_8 t44 = gm_l7;
            gm_b16_8 t45 = gm_l9;
            gm_t0uuhaljsf410 t46;
            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t42);
            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 16), t43);
            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 32), t44);
            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 48), t45);
            gm_b0_1 t47 = gm_f_linef_hs6cbi8_sso7d0d((void *)NULL, cx, NULL, t41, &t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t48 = gm_l0;
        gm_b16_8 t49;
        GM_ST(void *, (uint8_t *)&t49, (void *)(gm_s0p6vt35dv9nv));
        GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(5));
        gm_b0_1 t50 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t48, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t51 = gm_l0;
            gm_b16_8 t52 = gm_l9;
            gm_b16_8 t53 = gm_l9;
            gm_b16_8 t54 = gm_l7;
            gm_b16_8 t55 = gm_l9;
            gm_b16_8 t56 = gm_l7;
            gm_tud7oovfvnf43 t57;
            GM_ST(gm_b16_8, ((uint8_t *)&t57 + 0), t52);
            GM_ST(gm_b16_8, ((uint8_t *)&t57 + 16), t53);
            GM_ST(gm_b16_8, ((uint8_t *)&t57 + 32), t54);
            GM_ST(gm_b16_8, ((uint8_t *)&t57 + 48), t55);
            GM_ST(gm_b16_8, ((uint8_t *)&t57 + 64), t56);
            gm_b0_1 t58 = gm_f_linef_6qtppba_sso7d0d((void *)NULL, cx, NULL, t51, &t57);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t59 = gm_l0;
        gm_b16_8 t60;
        GM_ST(void *, (uint8_t *)&t60, (void *)(gm_s9d990kf69gae));
        GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(6));
        gm_b0_1 t61 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t62 = gm_l0;
            gm_b16_8 t63 = gm_l9;
            gm_b16_8 t64 = gm_l9;
            gm_b16_8 t65 = gm_l6;
            gm_b16_8 t66 = gm_l8;
            gm_t0uuhaljsf410 t67;
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t63);
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 16), t64);
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 32), t65);
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 48), t66);
            gm_b0_1 t68 = gm_f_linef_9cio9p4_sso7d0d((void *)NULL, cx, NULL, t62, &t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t69 = gm_l0;
        gm_b16_8 t70;
        GM_ST(void *, (uint8_t *)&t70, (void *)(gm_s0p6vt35dv9nv));
        GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(5));
        gm_b0_1 t71 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t69, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t72 = gm_l0;
    uint32_t t73 = gm_f_fresh_5kokjmg(t72);
    gm_t88rcucg1b7uk t74;
    GM_ST(uint32_t, ((uint8_t *)&t74 + 0), t73);
    gm_b16_8 t75 = gm_f_format_c0h6o29_sso7d0d((void *)NULL, cx, NULL, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t75;
    {
        void * t76 = gm_l0;
        uint64_t t77 = gm_l5;
        uint64_t t78 = gm_l5;
        uint64_t t79 = gm_l5;
        gm_b16_8 t80 = gm_l6;
        uint64_t t81 = gm_l5;
        gm_b16_8 t82 = gm_l7;
        uint64_t t83 = gm_l5;
        gm_tihdgvqlhqk2h t84;
        GM_ST(uint64_t, ((uint8_t *)&t84 + 0), t77);
        GM_ST(uint64_t, ((uint8_t *)&t84 + 8), t78);
        GM_ST(uint64_t, ((uint8_t *)&t84 + 16), t79);
        GM_ST(gm_b16_8, ((uint8_t *)&t84 + 24), t80);
        GM_ST(uint64_t, ((uint8_t *)&t84 + 40), t81);
        GM_ST(gm_b16_8, ((uint8_t *)&t84 + 48), t82);
        GM_ST(uint64_t, ((uint8_t *)&t84 + 64), t83);
        gm_b0_1 t85 = gm_f_linef_6mvte4k_sso7d0d((void *)NULL, cx, NULL, t76, &t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t86 = gm_l0;
        gm_b16_8 t87 = gm_l10;
        gm_b16_8 t88 = gm_l10;
        uint64_t t89 = gm_l5;
        gm_b16_8 t90 = gm_l10;
        gm_b16_8 t91 = gm_l10;
        gm_b16_8 t92 = gm_l10;
        uint64_t t93 = gm_l5;
        gm_b16_8 t94 = gm_l10;
        uint64_t t95 = gm_l5;
        uint64_t x98 = t95;
        uint64_t r96 = (uint64_t)(x98 - ((uint64_t)1ULL)); bool o97 = r96 > x98;
        if (o97) gm_trap("integer overflow in `-`", gm_src7hmnlrtmirgt, 539, 116);
        uint64_t t99 = r96;
        gm_tl909o4qcusmv t100;
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t87);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 16), t88);
        GM_ST(uint64_t, ((uint8_t *)&t100 + 32), t89);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 40), t90);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 56), t91);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 72), t92);
        GM_ST(uint64_t, ((uint8_t *)&t100 + 88), t93);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 96), t94);
        GM_ST(uint64_t, ((uint8_t *)&t100 + 112), t99);
        gm_b0_1 t101 = gm_f_linef_cm3knm8_sso7d0d((void *)NULL, cx, NULL, t86, &t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t102 = gm_l0;
        gm_b16_8 t103 = gm_l8;
        uint64_t t104 = gm_l5;
        gm_t3877pk7lv748 t105;
        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t103);
        GM_ST(uint64_t, ((uint8_t *)&t105 + 16), t104);
        gm_b0_1 t106 = gm_f_linef_4sil7dp_sso7d0d((void *)NULL, cx, NULL, t102, &t105);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t107 = gm_l5;
    uint8_t t108 = ((t107 == ((uint64_t)16ULL)));
    if (t108) {
        void * t109 = gm_l0;
        gm_b16_8 t110;
        GM_ST(void *, (uint8_t *)&t110, (void *)(gm_s9d990kf69gae));
        GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(6));
        gm_b0_1 t111 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t109, t110);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t112 = gm_l8;
    F.ret = t112;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_ty_adod8ur(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2, gm_tqs5p4n2tq19v a3) {
    struct gm_fr_vec_ty_adod8ur F;
    void * gm_l0; /* fg */
    uint64_t gm_l1; /* n */
    gm_t88rcucg1b7uk gm_l2; /* lane */
    gm_tqs5p4n2tq19v gm_l3; /* twin */
    uint64_t gm_l4; /* bytes */
    gm_b16_8 gm_l5; /* c */
    gm_b16_8 gm_l6; /* tag */
    uint8_t gm_l7; /* signed */
    uint64_t gm_l8; /* bits */
    uint16_t gm_l9; /* bits */
    uint8_t gm_l10; /* signed */
    uint16_t gm_l11; /* bits */
    GM_STACK_CHECK(&F, 901u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tlehlk3mrhb8h gm_l12;
    gm_b16_8 gm_l13;
    gm_b16_8 gm_l14;
    gm_b16_8 gm_l15;
    void * t8 = gm_l0;
    gm_t88rcucg1b7uk t9 = gm_l2;
    uint64_t t10 = gm_f_vec_lane_bytes_c5pmsp6(t8, GM_CONV(gm_csguankko4lmhd, t9));
    gm_l4 = t10;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_s9grtrvtmi962));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(7));
    gm_l5 = t11;
    gm_b16_8 t12;
    GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sjmccqdb90fnl));
    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(2));
    gm_l6 = t12;
    {
        {
            uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l3))[1] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            uint8_t t14 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
            gm_l7 = t14;
            uint64_t t15 = gm_l4;
            uint64_t r16; bool o17 = __builtin_mul_overflow(t15, ((uint64_t)8ULL), &r16);
            if (o17) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 40, 17);
            uint64_t t18 = r16;
            gm_l8 = t18;
            uint8_t t19 = gm_l7;
            if (t19) {
                uint64_t t20 = gm_l8;
                gm_t4ce0jd3tdro4 t21;
                GM_ST(uint64_t, ((uint8_t *)&t21 + 0), t20);
                gm_b16_8 t22 = gm_f_format_48m8fhm((void *)NULL, cx, NULL, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
                gm_l5 = t23;
                uint64_t t24 = gm_l8;
                gm_t4ce0jd3tdro4 t25;
                GM_ST(uint64_t, ((uint8_t *)&t25 + 0), t24);
                gm_b16_8 t26 = gm_f_format_27c89bp((void *)NULL, cx, NULL, t25);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
                gm_l6 = t27;
            } else {
                uint64_t t28 = gm_l8;
                gm_t4ce0jd3tdro4 t29;
                GM_ST(uint64_t, ((uint8_t *)&t29 + 0), t28);
                gm_b16_8 t30 = gm_f_format_368205k((void *)NULL, cx, NULL, t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
                gm_l5 = t31;
                uint64_t t32 = gm_l8;
                gm_t4ce0jd3tdro4 t33;
                GM_ST(uint64_t, ((uint8_t *)&t33 + 0), t32);
                gm_b16_8 t34 = gm_f_format_4f5imdp((void *)NULL, cx, NULL, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
                gm_l6 = t35;
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t36 = gm_l0;
        void * t37 = GM_LD(void *, ((uint8_t *)t36));
        void * t38 = (void *)(((uint8_t *)t37) + 8);
        gm_t88rcucg1b7uk t39 = gm_l2;
        gm_f_kind_ghvav22((void *)&gm_l12, t38, GM_CONV(gm_csguankko4lmhd, t39));
        {
            {
                uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                uint8_t t41 = (uint8_t)(t40 == ((uint8_t)3ULL));
                if (!t41) {
                    goto gm_lb4;
                }
                uint16_t t42 = GM_LD(uint16_t, (((uint8_t *)&gm_l12) + 8));
                gm_l9 = t42;
                uint16_t t43 = gm_l9;
                uint8_t t44 = ((t43 == ((uint16_t)32ULL)));
                if (t44) {
                    gm_b16_8 t45;
                    GM_ST(void *, (uint8_t *)&t45, (void *)(gm_s4cess8gum6i7));
                    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(5));
                    gm_l13 = t45;
                } else {
                    gm_b16_8 t46;
                    GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s866ofni9sb8u));
                    GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(6));
                    gm_l13 = t46;
                }
                gm_b16_8 t47 = gm_l13;
                gm_l5 = t47;
                uint16_t t48 = gm_l9;
                gm_tu0pangbbaeec t49;
                GM_ST(uint16_t, ((uint8_t *)&t49 + 0), t48);
                gm_b16_8 t50 = gm_f_format_h9otq43((void *)NULL, cx, NULL, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
                gm_l6 = t51;
                goto gm_lb3;
            }
gm_lb4:;
            {
                uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                uint8_t t53 = (uint8_t)(t52 == ((uint8_t)0ULL));
                if (!t53) {
                    goto gm_lb5;
                }
                uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 8));
                gm_l10 = t54;
                uint16_t t55 = GM_LD(uint16_t, ((((uint8_t *)&gm_l12) + 8) + 2));
                gm_l11 = t55;
                uint8_t t56 = gm_l10;
                if (t56) {
                    gm_b16_8 t57;
                    GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sr4qbrk6tlgaa));
                    GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(0));
                    gm_l14 = t57;
                } else {
                    gm_b16_8 t58;
                    GM_ST(void *, (uint8_t *)&t58, (void *)(gm_s0m9d22aen6f8));
                    GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(1));
                    gm_l14 = t58;
                }
                {
                    gm_b16_8 t59 = gm_l14;
                    uint16_t t60 = gm_l11;
                    gm_tvaas22dl64e0 t61;
                    GM_ST(uint16_t, (uint8_t *)&t61 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&t61 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t59);
                    GM_ST(uint16_t, ((uint8_t *)&t61 + 16), t60);
                    gm_b16_8 t62 = gm_f_format_hjgrmth((void *)NULL, cx, NULL, &t61);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                    gm_l5 = t63;
                }
                uint8_t t64 = gm_l10;
                if (t64) {
                    gm_b16_8 t65;
                    GM_ST(void *, (uint8_t *)&t65, (void *)(gm_sitlbs33jqqal));
                    GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(1));
                    gm_l15 = t65;
                } else {
                    gm_b16_8 t66;
                    GM_ST(void *, (uint8_t *)&t66, (void *)(gm_s0m9d22aen6f8));
                    GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(1));
                    gm_l15 = t66;
                }
                {
                    gm_b16_8 t67 = gm_l15;
                    uint16_t t68 = gm_l11;
                    gm_tvaas22dl64e0 t69;
                    GM_ST(uint16_t, (uint8_t *)&t69 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&t69 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t67);
                    GM_ST(uint16_t, ((uint8_t *)&t69 + 16), t68);
                    gm_b16_8 t70 = gm_f_format_sojmgl9((void *)NULL, cx, NULL, &t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
                    gm_l6 = t71;
                }
                goto gm_lb3;
            }
gm_lb5:;
            {
                goto gm_lb3;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 49, 9);
        }
gm_lb3:;
    }
gm_lb1:;
    void * t72 = gm_l0;
    void * t73 = GM_LD(void *, ((uint8_t *)t72));
    void * t74 = (void *)(((uint8_t *)t73) + 8);
    gm_b16_8 t75 = gm_l5;
    gm_b16_8 t76 = gm_l6;
    uint64_t t77 = gm_l1;
    uint64_t t78 = gm_l4;
    gm_b16_8 t79 = gm_f_vector_typedef_vpgf6u8((void *)NULL, cx, NULL, t74, t75, t76, t77, t78);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t79;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_vec_ty_adod8ur_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2, gm_tqs5p4n2tq19v a3) {
    struct gm_fr_vec_ty_adod8ur F;
    void * gm_l0; /* fg */
    uint64_t gm_l1; /* n */
    gm_t88rcucg1b7uk gm_l2; /* lane */
    gm_tqs5p4n2tq19v gm_l3; /* twin */
    uint64_t gm_l4; /* bytes */
    gm_b16_8 gm_l5; /* c */
    gm_b16_8 gm_l6; /* tag */
    uint8_t gm_l7; /* signed */
    uint64_t gm_l8; /* bits */
    uint16_t gm_l9; /* bits */
    uint8_t gm_l10; /* signed */
    uint16_t gm_l11; /* bits */
    GM_STACK_CHECK(&F, 901u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tlehlk3mrhb8h gm_l12;
    gm_b16_8 gm_l13;
    gm_b16_8 gm_l14;
    gm_b16_8 gm_l15;
    void * t8 = gm_l0;
    gm_t88rcucg1b7uk t9 = gm_l2;
    uint64_t t10 = gm_f_vec_lane_bytes_c5pmsp6(t8, GM_CONV(gm_csguankko4lmhd, t9));
    gm_l4 = t10;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_s9grtrvtmi962));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(7));
    gm_l5 = t11;
    gm_b16_8 t12;
    GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sjmccqdb90fnl));
    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(2));
    gm_l6 = t12;
    {
        {
            uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l3))[1] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            uint8_t t14 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
            gm_l7 = t14;
            uint64_t t15 = gm_l4;
            uint64_t r16; bool o17 = __builtin_mul_overflow(t15, ((uint64_t)8ULL), &r16);
            if (o17) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 40, 17);
            uint64_t t18 = r16;
            gm_l8 = t18;
            uint8_t t19 = gm_l7;
            if (t19) {
                uint64_t t20 = gm_l8;
                gm_t4ce0jd3tdro4 t21;
                GM_ST(uint64_t, ((uint8_t *)&t21 + 0), t20);
                gm_b16_8 t22 = gm_f_format_48m8fhm_sso7d0d((void *)NULL, cx, NULL, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
                gm_l5 = t23;
                uint64_t t24 = gm_l8;
                gm_t4ce0jd3tdro4 t25;
                GM_ST(uint64_t, ((uint8_t *)&t25 + 0), t24);
                gm_b16_8 t26 = gm_f_format_27c89bp_sso7d0d((void *)NULL, cx, NULL, t25);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
                gm_l6 = t27;
            } else {
                uint64_t t28 = gm_l8;
                gm_t4ce0jd3tdro4 t29;
                GM_ST(uint64_t, ((uint8_t *)&t29 + 0), t28);
                gm_b16_8 t30 = gm_f_format_368205k_sso7d0d((void *)NULL, cx, NULL, t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
                gm_l5 = t31;
                uint64_t t32 = gm_l8;
                gm_t4ce0jd3tdro4 t33;
                GM_ST(uint64_t, ((uint8_t *)&t33 + 0), t32);
                gm_b16_8 t34 = gm_f_format_4f5imdp_sso7d0d((void *)NULL, cx, NULL, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
                gm_l6 = t35;
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t36 = gm_l0;
        void * t37 = GM_LD(void *, ((uint8_t *)t36));
        void * t38 = (void *)(((uint8_t *)t37) + 8);
        gm_t88rcucg1b7uk t39 = gm_l2;
        gm_f_kind_ghvav22((void *)&gm_l12, t38, GM_CONV(gm_csguankko4lmhd, t39));
        {
            {
                uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                uint8_t t41 = (uint8_t)(t40 == ((uint8_t)3ULL));
                if (!t41) {
                    goto gm_lb4;
                }
                uint16_t t42 = GM_LD(uint16_t, (((uint8_t *)&gm_l12) + 8));
                gm_l9 = t42;
                uint16_t t43 = gm_l9;
                uint8_t t44 = ((t43 == ((uint16_t)32ULL)));
                if (t44) {
                    gm_b16_8 t45;
                    GM_ST(void *, (uint8_t *)&t45, (void *)(gm_s4cess8gum6i7));
                    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(5));
                    gm_l13 = t45;
                } else {
                    gm_b16_8 t46;
                    GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s866ofni9sb8u));
                    GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(6));
                    gm_l13 = t46;
                }
                gm_b16_8 t47 = gm_l13;
                gm_l5 = t47;
                uint16_t t48 = gm_l9;
                gm_tu0pangbbaeec t49;
                GM_ST(uint16_t, ((uint8_t *)&t49 + 0), t48);
                gm_b16_8 t50 = gm_f_format_h9otq43_sso7d0d((void *)NULL, cx, NULL, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
                gm_l6 = t51;
                goto gm_lb3;
            }
gm_lb4:;
            {
                uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                uint8_t t53 = (uint8_t)(t52 == ((uint8_t)0ULL));
                if (!t53) {
                    goto gm_lb5;
                }
                uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 8));
                gm_l10 = t54;
                uint16_t t55 = GM_LD(uint16_t, ((((uint8_t *)&gm_l12) + 8) + 2));
                gm_l11 = t55;
                uint8_t t56 = gm_l10;
                if (t56) {
                    gm_b16_8 t57;
                    GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sr4qbrk6tlgaa));
                    GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(0));
                    gm_l14 = t57;
                } else {
                    gm_b16_8 t58;
                    GM_ST(void *, (uint8_t *)&t58, (void *)(gm_s0m9d22aen6f8));
                    GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(1));
                    gm_l14 = t58;
                }
                {
                    gm_b16_8 t59 = gm_l14;
                    uint16_t t60 = gm_l11;
                    gm_tvaas22dl64e0 t61;
                    GM_ST(uint16_t, (uint8_t *)&t61 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&t61 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t59);
                    GM_ST(uint16_t, ((uint8_t *)&t61 + 16), t60);
                    gm_b16_8 t62 = gm_f_format_hjgrmth_sso7d0d((void *)NULL, cx, NULL, &t61);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                    gm_l5 = t63;
                }
                uint8_t t64 = gm_l10;
                if (t64) {
                    gm_b16_8 t65;
                    GM_ST(void *, (uint8_t *)&t65, (void *)(gm_sitlbs33jqqal));
                    GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(1));
                    gm_l15 = t65;
                } else {
                    gm_b16_8 t66;
                    GM_ST(void *, (uint8_t *)&t66, (void *)(gm_s0m9d22aen6f8));
                    GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(1));
                    gm_l15 = t66;
                }
                {
                    gm_b16_8 t67 = gm_l15;
                    uint16_t t68 = gm_l11;
                    gm_tvaas22dl64e0 t69;
                    GM_ST(uint16_t, (uint8_t *)&t69 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&t69 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t67);
                    GM_ST(uint16_t, ((uint8_t *)&t69 + 16), t68);
                    gm_b16_8 t70 = gm_f_format_sojmgl9_sso7d0d((void *)NULL, cx, NULL, &t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
                    gm_l6 = t71;
                }
                goto gm_lb3;
            }
gm_lb5:;
            {
                goto gm_lb3;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 49, 9);
        }
gm_lb3:;
    }
gm_lb1:;
    void * t72 = gm_l0;
    void * t73 = GM_LD(void *, ((uint8_t *)t72));
    void * t74 = (void *)(((uint8_t *)t73) + 8);
    gm_b16_8 t75 = gm_l5;
    gm_b16_8 t76 = gm_l6;
    uint64_t t77 = gm_l1;
    uint64_t t78 = gm_l4;
    gm_b16_8 t79 = gm_f_vector_typedef_vpgf6u8_sso7d0d((void *)NULL, cx, NULL, t74, t75, t76, t77, t78);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t79;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_vector_binary_value_u702bne(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_b16_8 a4, gm_b16_8 a5) {
    struct gm_fr_vector_binary_value_u702bne F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l4; /* a */
    gm_tismvprs8r13f gm_l6; /* vp */
    uint64_t gm_l7; /* n */
    uint8_t gm_l10; /* checks */
    gm_t9qkh0rsooc8d gm_l11; /* f */
    gm_t9qkh0rsooc8d gm_l12; /* f */
    gm_t9qkh0rsooc8d gm_l13; /* f */
    uint8_t gm_l14; /* checked */
    gm_b16_8 gm_l18; /* va */
    gm_b16_8 gm_l19; /* sym */
    uint64_t gm_l20; /* mask */
    gm_b16_8 gm_l21; /* x */
    gm_b16_8 gm_l22; /* u */
    gm_b16_8 gm_l23; /* s */
    gm_b16_8 gm_l24; /* vb */
    gm_b16_8 gm_l25; /* sym */
    gm_b16_8 gm_l26; /* x */
    gm_b16_8 gm_l27; /* u */
    gm_b16_8 gm_l28; /* s */
    GM_STACK_CHECK(&F, 2004u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    F.l5 = a5;
    uint8_t gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    gm_t5o0tpv5jka2l gm_l33;
    gm_t5o0tpv5jka2l gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    {
        void * t36 = F.l0;
        gm_t88rcucg1b7uk t37 = gm_l2;
        gm_f_vec_parts_srl0rr9((void *)&gm_l6, t36, GM_CONV(gm_csguankko4lmhd, t37));
        uint64_t t38 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l7 = t38;
        gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
        F.l8 = t39;
        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 16));
        F.l9 = t40;
        void * t41 = F.l0;
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)t42) + 1240));
        gm_l10 = t43;
        {
            {
                {
                    {
                        uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t45 = (uint8_t)(t44 == ((uint8_t)0ULL));
                        if (!t45) {
                            goto gm_lb4;
                        }
                        gm_t9qkh0rsooc8d t46 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 1));
                        gm_l11 = t46;
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t48 = (uint8_t)(t47 == ((uint8_t)1ULL));
                        if (!t48) {
                            goto gm_lb5;
                        }
                        gm_t9qkh0rsooc8d t49 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 1));
                        gm_l11 = t49;
                        goto gm_lb3;
                    }
gm_lb5:;
                    {
                        uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t51 = (uint8_t)(t50 == ((uint8_t)2ULL));
                        if (!t51) {
                            goto gm_lb6;
                        }
                        gm_t9qkh0rsooc8d t52 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 1));
                        gm_l11 = t52;
                        goto gm_lb3;
                    }
gm_lb6:;
                    goto gm_lb2;
                }
gm_lb3:;
                gm_t9qkh0rsooc8d t53 = gm_l11;
                uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&t53) + 0));
                uint8_t t55 = (uint8_t)((t54 == ((uint8_t)2ULL)));
                gm_t9qkh0rsooc8d t56;
                GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)2ULL));
                if (t55) {
                    gm_l29 = ((uint8_t)1);
                } else {
                    gm_t9qkh0rsooc8d t57 = gm_l11;
                    uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&t57) + 0));
                    uint8_t t59 = (uint8_t)((t58 == ((uint8_t)0ULL)));
                    gm_t9qkh0rsooc8d t60;
                    GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)0ULL));
                    if (t59) {
                        void * t61 = F.l0;
                        void * t62 = GM_LD(void *, ((uint8_t *)t61));
                        void * t63 = (void *)(((uint8_t *)t62) + 8);
                        gm_t88rcucg1b7uk t64 = F.l8;
                        uint8_t t65 = gm_f_is_integer_eo6jkc5(t63, GM_CONV(gm_csguankko4lmhd, t64));
                        gm_l31 = t65;
                    } else {
                        gm_l31 = ((uint8_t)0);
                    }
                    uint8_t t66 = gm_l31;
                    if (t66) {
                        uint8_t t67 = gm_l10;
                        gm_l30 = t67;
                    } else {
                        gm_l30 = ((uint8_t)0);
                    }
                    uint8_t t68 = gm_l30;
                    gm_l29 = t68;
                }
                uint8_t t69 = gm_l29;
                gm_l14 = t69;
                goto gm_lb1;
            }
gm_lb2:;
            {
                {
                    {
                        uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t71 = (uint8_t)(t70 == ((uint8_t)3ULL));
                        if (!t71) {
                            goto gm_lb9;
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    {
                        uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t73 = (uint8_t)(t72 == ((uint8_t)6ULL));
                        if (!t73) {
                            goto gm_lb10;
                        }
                        goto gm_lb8;
                    }
gm_lb10:;
                    goto gm_lb7;
                }
gm_lb8:;
                uint8_t t74 = gm_l10;
                gm_l14 = t74;
                goto gm_lb1;
            }
gm_lb7:;
            {
                gm_l14 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb11:;
            gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 154, 21);
        }
gm_lb1:;
    }
    {
        uint8_t t75 = gm_l14;
        if (t75) {
            {
                {
                    uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t77 = (uint8_t)(t76 == ((uint8_t)3ULL));
                    if (!t77) {
                        goto gm_lb13;
                    }
                    gm_l32 = ((uint8_t)1);
                    goto gm_lb12;
                }
gm_lb13:;
                {
                    uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t79 = (uint8_t)(t78 == ((uint8_t)6ULL));
                    if (!t79) {
                        goto gm_lb14;
                    }
                    gm_l32 = ((uint8_t)1);
                    goto gm_lb12;
                }
gm_lb14:;
                {
                    gm_l32 = ((uint8_t)0);
                    goto gm_lb12;
                }
gm_lb15:;
                gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 160, 12);
            }
gm_lb12:;
            uint8_t t80 = gm_l32;
            if (t80) {
                void * t81 = F.l0;
                gm_t88rcucg1b7uk t82 = gm_l2;
                gm_b16_8 t83 = gm_l4;
                gm_b16_8 t84 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t81, t82, t83);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l15 = t84;
                {
                    void * t85 = F.l0;
                    gm_t88rcucg1b7uk t86 = gm_l2;
                    uint64_t t87 = gm_l7;
                    gm_closure t88 = ((gm_closure){(void *)gm_f_fn_aoinssl, (void *)&F.h, cx});
                    gm_f_vec_lane_loop_a3gvooh((void *)&gm_l33, (void *)NULL, cx, NULL, t85, t86, t87, t88);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t89 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
                if (t89) {
                } else {
                    gm_t08olq97rscn3 t90 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l33) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t90);
                    goto gm_fdone;
                }
                {
                    gm_b16_8 t91 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l33) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t91);
                    goto gm_fdone;
                }
            }
            void * t92 = F.l0;
            gm_t88rcucg1b7uk t93 = gm_l2;
            gm_b16_8 t94 = gm_l4;
            gm_b16_8 t95 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t92, t93, t94);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l16 = t95;
            void * t96 = F.l0;
            gm_t88rcucg1b7uk t97 = gm_l2;
            gm_b16_8 t98 = F.l5;
            gm_b16_8 t99 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t96, t97, t98);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l17 = t99;
            {
                void * t100 = F.l0;
                gm_t88rcucg1b7uk t101 = gm_l2;
                uint64_t t102 = gm_l7;
                gm_closure t103 = ((gm_closure){(void *)gm_f_fn_1cph3fd, (void *)&F.h, cx});
                gm_f_vec_lane_loop_a3gvooh((void *)&gm_l34, (void *)NULL, cx, NULL, t100, t101, t102, t103);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t104 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
            if (t104) {
            } else {
                gm_t08olq97rscn3 t105 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l34) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t105);
                goto gm_fdone;
            }
            {
                gm_b16_8 t106 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l34) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t106);
                goto gm_fdone;
            }
        }
        void * t107 = F.l0;
        gm_t88rcucg1b7uk t108 = gm_l2;
        gm_b16_8 t109 = gm_l4;
        gm_b16_8 t110 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t107, t108, t109);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t110;
    }
    {
        {
            {
                uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t112 = (uint8_t)(t111 == ((uint8_t)3ULL));
                if (!t112) {
                    goto gm_lb17;
                }
                gm_l35 = ((uint8_t)1);
                goto gm_lb16;
            }
gm_lb17:;
            {
                uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t114 = (uint8_t)(t113 == ((uint8_t)6ULL));
                if (!t114) {
                    goto gm_lb18;
                }
                gm_l35 = ((uint8_t)1);
                goto gm_lb16;
            }
gm_lb18:;
            {
                gm_l35 = ((uint8_t)0);
                goto gm_lb16;
            }
gm_lb19:;
            gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 177, 8);
        }
gm_lb16:;
        uint8_t t115 = gm_l35;
        if (t115) {
            gm_ts6oqppjh0ba3 t116 = F.l3;
            uint8_t t117 = GM_LD(uint8_t, (((uint8_t *)&t116) + 0));
            uint8_t t118 = (uint8_t)((t117 == ((uint8_t)6ULL)));
            gm_ts6oqppjh0ba3 t119;
            GM_ST(uint8_t, (uint8_t *)&t119 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)6ULL));
            if (t118) {
                gm_b16_8 t120;
                GM_ST(void *, (uint8_t *)&t120, (void *)(gm_s9hi985r6f61m));
                GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(2));
                gm_l19 = t120;
            } else {
                gm_b16_8 t121;
                GM_ST(void *, (uint8_t *)&t121, (void *)(gm_si62ejtp0vbct));
                GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(2));
                gm_l19 = t121;
            }
            uint64_t t122 = F.l9;
            uint64_t r123; bool o124 = __builtin_mul_overflow(t122, ((uint64_t)8ULL), &r123);
            if (o124) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 181, 17);
            uint64_t t125 = r123;
            uint64_t x128 = t125;
            uint64_t r126 = (uint64_t)(x128 - ((uint64_t)1ULL)); bool o127 = r126 > x128;
            if (o127) gm_trap("integer overflow in `-`", gm_src7hmnlrtmirgt, 181, 17);
            uint64_t t129 = r126;
            gm_l20 = t129;
            gm_b16_8 t130;
            GM_ST(void *, (uint8_t *)&t130, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(0));
            gm_l21 = t130;
            gm_ts6oqppjh0ba3 t131 = F.l3;
            uint8_t t132 = GM_LD(uint8_t, (((uint8_t *)&t131) + 0));
            uint8_t t133 = (uint8_t)((t132 == ((uint8_t)6ULL)));
            gm_ts6oqppjh0ba3 t134;
            GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)6ULL));
            if (t133) {
                gm_b16_8 t135 = gm_l18;
                gm_b16_8 t136 = F.l5;
                uint64_t t137 = gm_l20;
                gm_tftksr4op114e t138;
                GM_ST(gm_b16_8, ((uint8_t *)&t138 + 0), t135);
                GM_ST(gm_b16_8, ((uint8_t *)&t138 + 16), t136);
                GM_ST(uint64_t, ((uint8_t *)&t138 + 32), t137);
                gm_b16_8 t139 = gm_f_format_t4gbkjg((void *)NULL, cx, NULL, &t138);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&t139));
                gm_l21 = t140;
            } else {
                void * t141 = F.l0;
                uint64_t t142 = gm_l7;
                gm_t88rcucg1b7uk t143 = F.l8;
                gm_tqs5p4n2tq19v t144;
                GM_ST(uint8_t, ((uint8_t *)&t144), ((uint8_t)0));
                ((uint8_t *)&t144)[1] = 1;
                gm_b16_8 t145 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t141, t142, t143, t144);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t145;
                void * t146 = F.l0;
                uint64_t t147 = gm_l7;
                gm_t88rcucg1b7uk t148 = F.l8;
                gm_tqs5p4n2tq19v t149;
                memset(&t149, 0, sizeof t149);
                gm_b16_8 t150 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t146, t147, t148, t149);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l23 = t150;
                gm_b16_8 t151 = gm_l23;
                gm_b16_8 t152 = gm_l22;
                gm_b16_8 t153 = gm_l18;
                gm_b16_8 t154 = gm_l19;
                gm_b16_8 t155 = F.l5;
                uint64_t t156 = gm_l20;
                gm_tjftu5su6fh8e t157;
                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 0), t151);
                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 16), t152);
                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 32), t153);
                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 48), t154);
                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 64), t155);
                GM_ST(uint64_t, ((uint8_t *)&t157 + 80), t156);
                gm_b16_8 t158 = gm_f_format_cjnp8ds((void *)NULL, cx, NULL, &t157);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t159 = GM_LD(gm_b16_8, ((uint8_t *)&t158));
                gm_l21 = t159;
            }
            void * t160 = F.l0;
            gm_t88rcucg1b7uk t161 = gm_l2;
            gm_b16_8 t162 = gm_l21;
            gm_b16_8 t163 = gm_f_vec_store_6d0dm94((void *)NULL, cx, NULL, t160, t161, t162);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
            ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t163);
            goto gm_fdone;
        }
    }
    {
        void * t164 = F.l0;
        gm_t88rcucg1b7uk t165 = gm_l2;
        gm_b16_8 t166 = F.l5;
        gm_b16_8 t167 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t164, t165, t166);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l24 = t167;
        {
            {
                uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t169 = (uint8_t)(t168 == ((uint8_t)0ULL));
                if (!t169) {
                    goto gm_lb21;
                }
                gm_b16_8 t170;
                GM_ST(void *, (uint8_t *)&t170, (void *)(gm_sajhum9b4nr96));
                GM_ST(uintptr_t, (uint8_t *)&t170 + 8, (uintptr_t)(1));
                gm_l25 = t170;
                goto gm_lb20;
            }
gm_lb21:;
            {
                uint8_t t171 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t172 = (uint8_t)(t171 == ((uint8_t)1ULL));
                if (!t172) {
                    goto gm_lb22;
                }
                gm_b16_8 t173;
                GM_ST(void *, (uint8_t *)&t173, (void *)(gm_skolmnfc0ccbd));
                GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(1));
                gm_l25 = t173;
                goto gm_lb20;
            }
gm_lb22:;
            {
                uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t175 = (uint8_t)(t174 == ((uint8_t)2ULL));
                if (!t175) {
                    goto gm_lb23;
                }
                gm_b16_8 t176;
                GM_ST(void *, (uint8_t *)&t176, (void *)(gm_s6s96daqmhcs9));
                GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(1));
                gm_l25 = t176;
                goto gm_lb20;
            }
gm_lb23:;
            {
                uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t178 = (uint8_t)(t177 == ((uint8_t)4ULL));
                if (!t178) {
                    goto gm_lb24;
                }
                gm_b16_8 t179;
                GM_ST(void *, (uint8_t *)&t179, (void *)(gm_st3ja0nqi37bv));
                GM_ST(uintptr_t, (uint8_t *)&t179 + 8, (uintptr_t)(1));
                gm_l25 = t179;
                goto gm_lb20;
            }
gm_lb24:;
            {
                uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t181 = (uint8_t)(t180 == ((uint8_t)7ULL));
                if (!t181) {
                    goto gm_lb25;
                }
                gm_b16_8 t182;
                GM_ST(void *, (uint8_t *)&t182, (void *)(gm_smerqm8g793l6));
                GM_ST(uintptr_t, (uint8_t *)&t182 + 8, (uintptr_t)(1));
                gm_l25 = t182;
                goto gm_lb20;
            }
gm_lb25:;
            {
                uint8_t t183 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t184 = (uint8_t)(t183 == ((uint8_t)8ULL));
                if (!t184) {
                    goto gm_lb26;
                }
                gm_b16_8 t185;
                GM_ST(void *, (uint8_t *)&t185, (void *)(gm_s2u5posfkbgnq));
                GM_ST(uintptr_t, (uint8_t *)&t185 + 8, (uintptr_t)(1));
                gm_l25 = t185;
                goto gm_lb20;
            }
gm_lb26:;
            {
                gm_b16_8 t186;
                GM_ST(void *, (uint8_t *)&t186, (void *)(gm_srs1vrn2uaams));
                GM_ST(uintptr_t, (uint8_t *)&t186 + 8, (uintptr_t)(1));
                gm_l25 = t186;
                goto gm_lb20;
            }
gm_lb27:;
            gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 193, 19);
        }
gm_lb20:;
        gm_b16_8 t187;
        GM_ST(void *, (uint8_t *)&t187, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(0));
        gm_l26 = t187;
        {
            {
                void * t188 = F.l0;
                void * t189 = GM_LD(void *, ((uint8_t *)t188));
                void * t190 = (void *)(((uint8_t *)t189) + 8);
                gm_t88rcucg1b7uk t191 = F.l8;
                uint8_t t192 = gm_f_is_integer_eo6jkc5(t190, GM_CONV(gm_csguankko4lmhd, t191));
                if (!t192) {
                    goto gm_lb29;
                }
                {
                    {
                        uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t194 = (uint8_t)(t193 == ((uint8_t)0ULL));
                        if (!t194) {
                            goto gm_lb31;
                        }
                        gm_l36 = ((uint8_t)1);
                        goto gm_lb30;
                    }
gm_lb31:;
                    {
                        uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t196 = (uint8_t)(t195 == ((uint8_t)1ULL));
                        if (!t196) {
                            goto gm_lb32;
                        }
                        gm_l36 = ((uint8_t)1);
                        goto gm_lb30;
                    }
gm_lb32:;
                    {
                        uint8_t t197 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t198 = (uint8_t)(t197 == ((uint8_t)2ULL));
                        if (!t198) {
                            goto gm_lb33;
                        }
                        gm_l36 = ((uint8_t)1);
                        goto gm_lb30;
                    }
gm_lb33:;
                    {
                        gm_l36 = ((uint8_t)0);
                        goto gm_lb30;
                    }
gm_lb34:;
                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 203, 37);
                }
gm_lb30:;
                uint8_t t199 = gm_l36;
                if (!t199) {
                    goto gm_lb29;
                }
                void * t200 = F.l0;
                uint64_t t201 = gm_l7;
                gm_t88rcucg1b7uk t202 = F.l8;
                gm_tqs5p4n2tq19v t203;
                GM_ST(uint8_t, ((uint8_t *)&t203), ((uint8_t)0));
                ((uint8_t *)&t203)[1] = 1;
                gm_b16_8 t204 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t200, t201, t202, t203);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l27 = t204;
                void * t205 = F.l0;
                uint64_t t206 = gm_l7;
                gm_t88rcucg1b7uk t207 = F.l8;
                gm_tqs5p4n2tq19v t208;
                memset(&t208, 0, sizeof t208);
                gm_b16_8 t209 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t205, t206, t207, t208);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l28 = t209;
                gm_b16_8 t210 = gm_l28;
                gm_b16_8 t211 = gm_l27;
                gm_b16_8 t212 = gm_l18;
                gm_b16_8 t213 = gm_l25;
                gm_b16_8 t214 = gm_l27;
                gm_b16_8 t215 = gm_l24;
                gm_tif3elqk01bdl t216;
                GM_ST(gm_b16_8, ((uint8_t *)&t216 + 0), t210);
                GM_ST(gm_b16_8, ((uint8_t *)&t216 + 16), t211);
                GM_ST(gm_b16_8, ((uint8_t *)&t216 + 32), t212);
                GM_ST(gm_b16_8, ((uint8_t *)&t216 + 48), t213);
                GM_ST(gm_b16_8, ((uint8_t *)&t216 + 64), t214);
                GM_ST(gm_b16_8, ((uint8_t *)&t216 + 80), t215);
                gm_b16_8 t217 = gm_f_format_21ahlbb((void *)NULL, cx, NULL, &t216);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t218 = GM_LD(gm_b16_8, ((uint8_t *)&t217));
                gm_l26 = t218;
                goto gm_lb28;
            }
gm_lb29:;
            gm_b16_8 t219 = gm_l18;
            gm_b16_8 t220 = gm_l25;
            gm_b16_8 t221 = gm_l24;
            gm_tfeab279c16rr t222;
            GM_ST(gm_b16_8, ((uint8_t *)&t222 + 0), t219);
            GM_ST(gm_b16_8, ((uint8_t *)&t222 + 16), t220);
            GM_ST(gm_b16_8, ((uint8_t *)&t222 + 32), t221);
            gm_b16_8 t223 = gm_f_format_mdlbfc1((void *)NULL, cx, NULL, &t222);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t224 = GM_LD(gm_b16_8, ((uint8_t *)&t223));
            gm_l26 = t224;
        }
gm_lb28:;
    }
    {
        void * t225 = F.l0;
        gm_t88rcucg1b7uk t226 = gm_l2;
        gm_b16_8 t227 = gm_l26;
        gm_b16_8 t228 = gm_f_vec_store_6d0dm94((void *)NULL, cx, NULL, t225, t226, t227);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t228);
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
__attribute__((aligned(4))) void gm_f_vector_binary_value_u702bne_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_b16_8 a4, gm_b16_8 a5) {
    struct gm_fr_vector_binary_value_u702bne F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l4; /* a */
    gm_tismvprs8r13f gm_l6; /* vp */
    uint64_t gm_l7; /* n */
    uint8_t gm_l10; /* checks */
    gm_t9qkh0rsooc8d gm_l11; /* f */
    gm_t9qkh0rsooc8d gm_l12; /* f */
    gm_t9qkh0rsooc8d gm_l13; /* f */
    uint8_t gm_l14; /* checked */
    gm_b16_8 gm_l18; /* va */
    gm_b16_8 gm_l19; /* sym */
    uint64_t gm_l20; /* mask */
    gm_b16_8 gm_l21; /* x */
    gm_b16_8 gm_l22; /* u */
    gm_b16_8 gm_l23; /* s */
    gm_b16_8 gm_l24; /* vb */
    gm_b16_8 gm_l25; /* sym */
    gm_b16_8 gm_l26; /* x */
    gm_b16_8 gm_l27; /* u */
    gm_b16_8 gm_l28; /* s */
    GM_STACK_CHECK(&F, 2004u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_l4 = a4;
    F.l5 = a5;
    uint8_t gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    gm_t5o0tpv5jka2l gm_l33;
    gm_t5o0tpv5jka2l gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    {
        void * t36 = F.l0;
        gm_t88rcucg1b7uk t37 = gm_l2;
        gm_f_vec_parts_srl0rr9((void *)&gm_l6, t36, GM_CONV(gm_csguankko4lmhd, t37));
        uint64_t t38 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l7 = t38;
        gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
        F.l8 = t39;
        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 16));
        F.l9 = t40;
        void * t41 = F.l0;
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)t42) + 1240));
        gm_l10 = t43;
        {
            {
                {
                    {
                        uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t45 = (uint8_t)(t44 == ((uint8_t)0ULL));
                        if (!t45) {
                            goto gm_lb4;
                        }
                        gm_t9qkh0rsooc8d t46 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 1));
                        gm_l11 = t46;
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t48 = (uint8_t)(t47 == ((uint8_t)1ULL));
                        if (!t48) {
                            goto gm_lb5;
                        }
                        gm_t9qkh0rsooc8d t49 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 1));
                        gm_l11 = t49;
                        goto gm_lb3;
                    }
gm_lb5:;
                    {
                        uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t51 = (uint8_t)(t50 == ((uint8_t)2ULL));
                        if (!t51) {
                            goto gm_lb6;
                        }
                        gm_t9qkh0rsooc8d t52 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 1));
                        gm_l11 = t52;
                        goto gm_lb3;
                    }
gm_lb6:;
                    goto gm_lb2;
                }
gm_lb3:;
                gm_t9qkh0rsooc8d t53 = gm_l11;
                uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&t53) + 0));
                uint8_t t55 = (uint8_t)((t54 == ((uint8_t)2ULL)));
                gm_t9qkh0rsooc8d t56;
                GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)2ULL));
                if (t55) {
                    gm_l29 = ((uint8_t)1);
                } else {
                    gm_t9qkh0rsooc8d t57 = gm_l11;
                    uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&t57) + 0));
                    uint8_t t59 = (uint8_t)((t58 == ((uint8_t)0ULL)));
                    gm_t9qkh0rsooc8d t60;
                    GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)0ULL));
                    if (t59) {
                        void * t61 = F.l0;
                        void * t62 = GM_LD(void *, ((uint8_t *)t61));
                        void * t63 = (void *)(((uint8_t *)t62) + 8);
                        gm_t88rcucg1b7uk t64 = F.l8;
                        uint8_t t65 = gm_f_is_integer_eo6jkc5(t63, GM_CONV(gm_csguankko4lmhd, t64));
                        gm_l31 = t65;
                    } else {
                        gm_l31 = ((uint8_t)0);
                    }
                    uint8_t t66 = gm_l31;
                    if (t66) {
                        uint8_t t67 = gm_l10;
                        gm_l30 = t67;
                    } else {
                        gm_l30 = ((uint8_t)0);
                    }
                    uint8_t t68 = gm_l30;
                    gm_l29 = t68;
                }
                uint8_t t69 = gm_l29;
                gm_l14 = t69;
                goto gm_lb1;
            }
gm_lb2:;
            {
                {
                    {
                        uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t71 = (uint8_t)(t70 == ((uint8_t)3ULL));
                        if (!t71) {
                            goto gm_lb9;
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    {
                        uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t73 = (uint8_t)(t72 == ((uint8_t)6ULL));
                        if (!t73) {
                            goto gm_lb10;
                        }
                        goto gm_lb8;
                    }
gm_lb10:;
                    goto gm_lb7;
                }
gm_lb8:;
                uint8_t t74 = gm_l10;
                gm_l14 = t74;
                goto gm_lb1;
            }
gm_lb7:;
            {
                gm_l14 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb11:;
            gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 154, 21);
        }
gm_lb1:;
    }
    {
        uint8_t t75 = gm_l14;
        if (t75) {
            {
                {
                    uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t77 = (uint8_t)(t76 == ((uint8_t)3ULL));
                    if (!t77) {
                        goto gm_lb13;
                    }
                    gm_l32 = ((uint8_t)1);
                    goto gm_lb12;
                }
gm_lb13:;
                {
                    uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t79 = (uint8_t)(t78 == ((uint8_t)6ULL));
                    if (!t79) {
                        goto gm_lb14;
                    }
                    gm_l32 = ((uint8_t)1);
                    goto gm_lb12;
                }
gm_lb14:;
                {
                    gm_l32 = ((uint8_t)0);
                    goto gm_lb12;
                }
gm_lb15:;
                gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 160, 12);
            }
gm_lb12:;
            uint8_t t80 = gm_l32;
            if (t80) {
                void * t81 = F.l0;
                gm_t88rcucg1b7uk t82 = gm_l2;
                gm_b16_8 t83 = gm_l4;
                gm_b16_8 t84 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t81, t82, t83);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l15 = t84;
                {
                    void * t85 = F.l0;
                    gm_t88rcucg1b7uk t86 = gm_l2;
                    uint64_t t87 = gm_l7;
                    gm_closure t88 = ((gm_closure){(void *)gm_f_fn_aoinssl, (void *)&F.h, cx});
                    gm_f_vec_lane_loop_a3gvooh_sso7d0d((void *)&gm_l33, (void *)NULL, cx, NULL, t85, t86, t87, t88);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t89 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
                if (t89) {
                } else {
                    gm_t08olq97rscn3 t90 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l33) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t90);
                    goto gm_fdone;
                }
                {
                    gm_b16_8 t91 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l33) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t91);
                    goto gm_fdone;
                }
            }
            void * t92 = F.l0;
            gm_t88rcucg1b7uk t93 = gm_l2;
            gm_b16_8 t94 = gm_l4;
            gm_b16_8 t95 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t92, t93, t94);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l16 = t95;
            void * t96 = F.l0;
            gm_t88rcucg1b7uk t97 = gm_l2;
            gm_b16_8 t98 = F.l5;
            gm_b16_8 t99 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t96, t97, t98);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l17 = t99;
            {
                void * t100 = F.l0;
                gm_t88rcucg1b7uk t101 = gm_l2;
                uint64_t t102 = gm_l7;
                gm_closure t103 = ((gm_closure){(void *)gm_f_fn_1cph3fd, (void *)&F.h, cx});
                gm_f_vec_lane_loop_a3gvooh_sso7d0d((void *)&gm_l34, (void *)NULL, cx, NULL, t100, t101, t102, t103);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t104 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
            if (t104) {
            } else {
                gm_t08olq97rscn3 t105 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l34) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t105);
                goto gm_fdone;
            }
            {
                gm_b16_8 t106 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l34) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t106);
                goto gm_fdone;
            }
        }
        void * t107 = F.l0;
        gm_t88rcucg1b7uk t108 = gm_l2;
        gm_b16_8 t109 = gm_l4;
        gm_b16_8 t110 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t107, t108, t109);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t110;
    }
    {
        {
            {
                uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t112 = (uint8_t)(t111 == ((uint8_t)3ULL));
                if (!t112) {
                    goto gm_lb17;
                }
                gm_l35 = ((uint8_t)1);
                goto gm_lb16;
            }
gm_lb17:;
            {
                uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t114 = (uint8_t)(t113 == ((uint8_t)6ULL));
                if (!t114) {
                    goto gm_lb18;
                }
                gm_l35 = ((uint8_t)1);
                goto gm_lb16;
            }
gm_lb18:;
            {
                gm_l35 = ((uint8_t)0);
                goto gm_lb16;
            }
gm_lb19:;
            gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 177, 8);
        }
gm_lb16:;
        uint8_t t115 = gm_l35;
        if (t115) {
            gm_ts6oqppjh0ba3 t116 = F.l3;
            uint8_t t117 = GM_LD(uint8_t, (((uint8_t *)&t116) + 0));
            uint8_t t118 = (uint8_t)((t117 == ((uint8_t)6ULL)));
            gm_ts6oqppjh0ba3 t119;
            GM_ST(uint8_t, (uint8_t *)&t119 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)6ULL));
            if (t118) {
                gm_b16_8 t120;
                GM_ST(void *, (uint8_t *)&t120, (void *)(gm_s9hi985r6f61m));
                GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(2));
                gm_l19 = t120;
            } else {
                gm_b16_8 t121;
                GM_ST(void *, (uint8_t *)&t121, (void *)(gm_si62ejtp0vbct));
                GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(2));
                gm_l19 = t121;
            }
            uint64_t t122 = F.l9;
            uint64_t r123; bool o124 = __builtin_mul_overflow(t122, ((uint64_t)8ULL), &r123);
            if (o124) gm_trap("integer overflow in `*`", gm_src7hmnlrtmirgt, 181, 17);
            uint64_t t125 = r123;
            uint64_t x128 = t125;
            uint64_t r126 = (uint64_t)(x128 - ((uint64_t)1ULL)); bool o127 = r126 > x128;
            if (o127) gm_trap("integer overflow in `-`", gm_src7hmnlrtmirgt, 181, 17);
            uint64_t t129 = r126;
            gm_l20 = t129;
            gm_b16_8 t130;
            GM_ST(void *, (uint8_t *)&t130, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(0));
            gm_l21 = t130;
            gm_ts6oqppjh0ba3 t131 = F.l3;
            uint8_t t132 = GM_LD(uint8_t, (((uint8_t *)&t131) + 0));
            uint8_t t133 = (uint8_t)((t132 == ((uint8_t)6ULL)));
            gm_ts6oqppjh0ba3 t134;
            GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)6ULL));
            if (t133) {
                gm_b16_8 t135 = gm_l18;
                gm_b16_8 t136 = F.l5;
                uint64_t t137 = gm_l20;
                gm_tftksr4op114e t138;
                GM_ST(gm_b16_8, ((uint8_t *)&t138 + 0), t135);
                GM_ST(gm_b16_8, ((uint8_t *)&t138 + 16), t136);
                GM_ST(uint64_t, ((uint8_t *)&t138 + 32), t137);
                gm_b16_8 t139 = gm_f_format_t4gbkjg_sso7d0d((void *)NULL, cx, NULL, &t138);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&t139));
                gm_l21 = t140;
            } else {
                void * t141 = F.l0;
                uint64_t t142 = gm_l7;
                gm_t88rcucg1b7uk t143 = F.l8;
                gm_tqs5p4n2tq19v t144;
                GM_ST(uint8_t, ((uint8_t *)&t144), ((uint8_t)0));
                ((uint8_t *)&t144)[1] = 1;
                gm_b16_8 t145 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t141, t142, t143, t144);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t145;
                void * t146 = F.l0;
                uint64_t t147 = gm_l7;
                gm_t88rcucg1b7uk t148 = F.l8;
                gm_tqs5p4n2tq19v t149;
                memset(&t149, 0, sizeof t149);
                gm_b16_8 t150 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t146, t147, t148, t149);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l23 = t150;
                gm_b16_8 t151 = gm_l23;
                gm_b16_8 t152 = gm_l22;
                gm_b16_8 t153 = gm_l18;
                gm_b16_8 t154 = gm_l19;
                gm_b16_8 t155 = F.l5;
                uint64_t t156 = gm_l20;
                gm_tjftu5su6fh8e t157;
                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 0), t151);
                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 16), t152);
                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 32), t153);
                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 48), t154);
                GM_ST(gm_b16_8, ((uint8_t *)&t157 + 64), t155);
                GM_ST(uint64_t, ((uint8_t *)&t157 + 80), t156);
                gm_b16_8 t158 = gm_f_format_cjnp8ds_sso7d0d((void *)NULL, cx, NULL, &t157);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t159 = GM_LD(gm_b16_8, ((uint8_t *)&t158));
                gm_l21 = t159;
            }
            void * t160 = F.l0;
            gm_t88rcucg1b7uk t161 = gm_l2;
            gm_b16_8 t162 = gm_l21;
            gm_b16_8 t163 = gm_f_vec_store_6d0dm94_sso7d0d((void *)NULL, cx, NULL, t160, t161, t162);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
            ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t163);
            goto gm_fdone;
        }
    }
    {
        void * t164 = F.l0;
        gm_t88rcucg1b7uk t165 = gm_l2;
        gm_b16_8 t166 = F.l5;
        gm_b16_8 t167 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t164, t165, t166);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l24 = t167;
        {
            {
                uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t169 = (uint8_t)(t168 == ((uint8_t)0ULL));
                if (!t169) {
                    goto gm_lb21;
                }
                gm_b16_8 t170;
                GM_ST(void *, (uint8_t *)&t170, (void *)(gm_sajhum9b4nr96));
                GM_ST(uintptr_t, (uint8_t *)&t170 + 8, (uintptr_t)(1));
                gm_l25 = t170;
                goto gm_lb20;
            }
gm_lb21:;
            {
                uint8_t t171 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t172 = (uint8_t)(t171 == ((uint8_t)1ULL));
                if (!t172) {
                    goto gm_lb22;
                }
                gm_b16_8 t173;
                GM_ST(void *, (uint8_t *)&t173, (void *)(gm_skolmnfc0ccbd));
                GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(1));
                gm_l25 = t173;
                goto gm_lb20;
            }
gm_lb22:;
            {
                uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t175 = (uint8_t)(t174 == ((uint8_t)2ULL));
                if (!t175) {
                    goto gm_lb23;
                }
                gm_b16_8 t176;
                GM_ST(void *, (uint8_t *)&t176, (void *)(gm_s6s96daqmhcs9));
                GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(1));
                gm_l25 = t176;
                goto gm_lb20;
            }
gm_lb23:;
            {
                uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t178 = (uint8_t)(t177 == ((uint8_t)4ULL));
                if (!t178) {
                    goto gm_lb24;
                }
                gm_b16_8 t179;
                GM_ST(void *, (uint8_t *)&t179, (void *)(gm_st3ja0nqi37bv));
                GM_ST(uintptr_t, (uint8_t *)&t179 + 8, (uintptr_t)(1));
                gm_l25 = t179;
                goto gm_lb20;
            }
gm_lb24:;
            {
                uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t181 = (uint8_t)(t180 == ((uint8_t)7ULL));
                if (!t181) {
                    goto gm_lb25;
                }
                gm_b16_8 t182;
                GM_ST(void *, (uint8_t *)&t182, (void *)(gm_smerqm8g793l6));
                GM_ST(uintptr_t, (uint8_t *)&t182 + 8, (uintptr_t)(1));
                gm_l25 = t182;
                goto gm_lb20;
            }
gm_lb25:;
            {
                uint8_t t183 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t184 = (uint8_t)(t183 == ((uint8_t)8ULL));
                if (!t184) {
                    goto gm_lb26;
                }
                gm_b16_8 t185;
                GM_ST(void *, (uint8_t *)&t185, (void *)(gm_s2u5posfkbgnq));
                GM_ST(uintptr_t, (uint8_t *)&t185 + 8, (uintptr_t)(1));
                gm_l25 = t185;
                goto gm_lb20;
            }
gm_lb26:;
            {
                gm_b16_8 t186;
                GM_ST(void *, (uint8_t *)&t186, (void *)(gm_srs1vrn2uaams));
                GM_ST(uintptr_t, (uint8_t *)&t186 + 8, (uintptr_t)(1));
                gm_l25 = t186;
                goto gm_lb20;
            }
gm_lb27:;
            gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 193, 19);
        }
gm_lb20:;
        gm_b16_8 t187;
        GM_ST(void *, (uint8_t *)&t187, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(0));
        gm_l26 = t187;
        {
            {
                void * t188 = F.l0;
                void * t189 = GM_LD(void *, ((uint8_t *)t188));
                void * t190 = (void *)(((uint8_t *)t189) + 8);
                gm_t88rcucg1b7uk t191 = F.l8;
                uint8_t t192 = gm_f_is_integer_eo6jkc5(t190, GM_CONV(gm_csguankko4lmhd, t191));
                if (!t192) {
                    goto gm_lb29;
                }
                {
                    {
                        uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t194 = (uint8_t)(t193 == ((uint8_t)0ULL));
                        if (!t194) {
                            goto gm_lb31;
                        }
                        gm_l36 = ((uint8_t)1);
                        goto gm_lb30;
                    }
gm_lb31:;
                    {
                        uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t196 = (uint8_t)(t195 == ((uint8_t)1ULL));
                        if (!t196) {
                            goto gm_lb32;
                        }
                        gm_l36 = ((uint8_t)1);
                        goto gm_lb30;
                    }
gm_lb32:;
                    {
                        uint8_t t197 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                        uint8_t t198 = (uint8_t)(t197 == ((uint8_t)2ULL));
                        if (!t198) {
                            goto gm_lb33;
                        }
                        gm_l36 = ((uint8_t)1);
                        goto gm_lb30;
                    }
gm_lb33:;
                    {
                        gm_l36 = ((uint8_t)0);
                        goto gm_lb30;
                    }
gm_lb34:;
                    gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 203, 37);
                }
gm_lb30:;
                uint8_t t199 = gm_l36;
                if (!t199) {
                    goto gm_lb29;
                }
                void * t200 = F.l0;
                uint64_t t201 = gm_l7;
                gm_t88rcucg1b7uk t202 = F.l8;
                gm_tqs5p4n2tq19v t203;
                GM_ST(uint8_t, ((uint8_t *)&t203), ((uint8_t)0));
                ((uint8_t *)&t203)[1] = 1;
                gm_b16_8 t204 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t200, t201, t202, t203);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l27 = t204;
                void * t205 = F.l0;
                uint64_t t206 = gm_l7;
                gm_t88rcucg1b7uk t207 = F.l8;
                gm_tqs5p4n2tq19v t208;
                memset(&t208, 0, sizeof t208);
                gm_b16_8 t209 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t205, t206, t207, t208);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l28 = t209;
                gm_b16_8 t210 = gm_l28;
                gm_b16_8 t211 = gm_l27;
                gm_b16_8 t212 = gm_l18;
                gm_b16_8 t213 = gm_l25;
                gm_b16_8 t214 = gm_l27;
                gm_b16_8 t215 = gm_l24;
                gm_tif3elqk01bdl t216;
                GM_ST(gm_b16_8, ((uint8_t *)&t216 + 0), t210);
                GM_ST(gm_b16_8, ((uint8_t *)&t216 + 16), t211);
                GM_ST(gm_b16_8, ((uint8_t *)&t216 + 32), t212);
                GM_ST(gm_b16_8, ((uint8_t *)&t216 + 48), t213);
                GM_ST(gm_b16_8, ((uint8_t *)&t216 + 64), t214);
                GM_ST(gm_b16_8, ((uint8_t *)&t216 + 80), t215);
                gm_b16_8 t217 = gm_f_format_21ahlbb_sso7d0d((void *)NULL, cx, NULL, &t216);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t218 = GM_LD(gm_b16_8, ((uint8_t *)&t217));
                gm_l26 = t218;
                goto gm_lb28;
            }
gm_lb29:;
            gm_b16_8 t219 = gm_l18;
            gm_b16_8 t220 = gm_l25;
            gm_b16_8 t221 = gm_l24;
            gm_tfeab279c16rr t222;
            GM_ST(gm_b16_8, ((uint8_t *)&t222 + 0), t219);
            GM_ST(gm_b16_8, ((uint8_t *)&t222 + 16), t220);
            GM_ST(gm_b16_8, ((uint8_t *)&t222 + 32), t221);
            gm_b16_8 t223 = gm_f_format_mdlbfc1_sso7d0d((void *)NULL, cx, NULL, &t222);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t224 = GM_LD(gm_b16_8, ((uint8_t *)&t223));
            gm_l26 = t224;
        }
gm_lb28:;
    }
    {
        void * t225 = F.l0;
        gm_t88rcucg1b7uk t226 = gm_l2;
        gm_b16_8 t227 = gm_l26;
        gm_b16_8 t228 = gm_f_vec_store_6d0dm94_sso7d0d((void *)NULL, cx, NULL, t225, t226, t227);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t228);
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
__attribute__((aligned(4))) void gm_f_vector_builtin_values_cm12ee6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5, gm_b16_8 a6) {
    struct gm_fr_vector_builtin_values_cm12ee6 F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t15hmfia7l7vj gm_l3; /* op */
    gm_b16_8 gm_l4; /* tys */
    gm_b16_8 gm_l5; /* vals */
    gm_b16_8 gm_l6; /* lanes */
    gm_t9qkh0rsooc8d gm_l7; /* lop */
    GM_STACK_CHECK(&F, 1440u);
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
    gm_t5o0tpv5jka2l gm_l8;
    gm_t5o0tpv5jka2l gm_l9;
    gm_t5o0tpv5jka2l gm_l10;
    gm_t5o0tpv5jka2l gm_l11;
    {
        {
            {
                {
                    {
                        {
                            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)41ULL));
                            if (!t34) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)42ULL));
                            if (!t36) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)43ULL));
                            if (!t38) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        {
                            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)44ULL));
                            if (!t40) {
                                goto gm_lb7;
                            }
                            goto gm_lb3;
                        }
gm_lb7:;
                        {
                            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)45ULL));
                            if (!t42) {
                                goto gm_lb8;
                            }
                            goto gm_lb3;
                        }
gm_lb8:;
                        {
                            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)46ULL));
                            if (!t44) {
                                goto gm_lb9;
                            }
                            goto gm_lb3;
                        }
gm_lb9:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t45 = gm_l0;
                    gm_t15hmfia7l7vj t46 = gm_l3;
                    void * t47 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t48)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t48, gm_src7hmnlrtmirgt, 249, 90);
                    gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t47) + (uintptr_t)((uint64_t)0ULL) * 4));
                    void * t50 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t51, gm_src7hmnlrtmirgt, 249, 98);
                    gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)t50) + (uintptr_t)((uint64_t)0ULL) * 16));
                    void * t53 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t54, gm_src7hmnlrtmirgt, 249, 107);
                    gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)t53) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t56 = gm_f_vec_compare_vrcged3((void *)NULL, cx, NULL, t45, t46, t49, t52, t55);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t56);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    {
                        {
                            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)47ULL));
                            if (!t58) {
                                goto gm_lb12;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        {
                            uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)48ULL));
                            if (!t60) {
                                goto gm_lb13;
                            }
                            goto gm_lb11;
                        }
gm_lb13:;
                        {
                            uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t62 = (uint8_t)(t61 == ((uint8_t)49ULL));
                            if (!t62) {
                                goto gm_lb14;
                            }
                            goto gm_lb11;
                        }
gm_lb14:;
                        goto gm_lb10;
                    }
gm_lb11:;
                    {
                        void * t63 = gm_l0;
                        gm_tl874t2atnlh3 t64 = gm_l1;
                        gm_t15hmfia7l7vj t65 = gm_l3;
                        void * t66 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t67)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t67, gm_src7hmnlrtmirgt, 250, 75);
                        gm_t88rcucg1b7uk t68 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t66) + (uintptr_t)((uint64_t)0ULL) * 4));
                        void * t69 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t70, gm_src7hmnlrtmirgt, 250, 83);
                        gm_b16_8 t71 = GM_LD(gm_b16_8, (((uint8_t *)t69) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_f_vec_reduce_m5gdqn2((void *)&gm_l9, (void *)NULL, cx, NULL, t63, t64, t65, t68, t71);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t72 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                    if (t72) {
                    } else {
                        gm_t08olq97rscn3 t73 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l9) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t73);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t74 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                        GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                        ((uint8_t *)&gm_l8)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t74);
                    }
                    goto gm_lb1;
                }
gm_lb10:;
            }
            {
                {
                    {
                        {
                            uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t76 = (uint8_t)(t75 == ((uint8_t)50ULL));
                            if (!t76) {
                                goto gm_lb17;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)51ULL));
                            if (!t78) {
                                goto gm_lb18;
                            }
                            goto gm_lb16;
                        }
gm_lb18:;
                        {
                            uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t80 = (uint8_t)(t79 == ((uint8_t)52ULL));
                            if (!t80) {
                                goto gm_lb19;
                            }
                            goto gm_lb16;
                        }
gm_lb19:;
                        goto gm_lb15;
                    }
gm_lb16:;
                    void * t81 = gm_l0;
                    gm_t88rcucg1b7uk t82 = gm_l2;
                    gm_t15hmfia7l7vj t83 = gm_l3;
                    void * t84 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t85, gm_src7hmnlrtmirgt, 251, 67);
                    gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t84) + (uintptr_t)((uint64_t)0ULL) * 4));
                    void * t87 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t88, gm_src7hmnlrtmirgt, 251, 75);
                    gm_b16_8 t89 = GM_LD(gm_b16_8, (((uint8_t *)t87) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t90 = gm_f_vec_mask_test_9mgimk6((void *)NULL, cx, NULL, t81, t82, t83, t86, t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t90);
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)53ULL));
                    if (!t92) {
                        goto gm_lb20;
                    }
                    void * t93 = gm_l0;
                    gm_t88rcucg1b7uk t94 = gm_l2;
                    void * t95 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t96)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t96, gm_src7hmnlrtmirgt, 252, 40);
                    gm_t88rcucg1b7uk t97 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t95) + (uintptr_t)((uint64_t)0ULL) * 4));
                    void * t98 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t99, gm_src7hmnlrtmirgt, 252, 48);
                    gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)t98) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t101 = gm_f_vec_mask_first_8ffgm7f((void *)NULL, cx, NULL, t93, t94, t97, t100);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t101);
                    goto gm_lb1;
                }
gm_lb20:;
                {
                    uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t103 = (uint8_t)(t102 == ((uint8_t)54ULL));
                    if (!t103) {
                        goto gm_lb21;
                    }
                    void * t104 = gm_l0;
                    gm_t88rcucg1b7uk t105 = gm_l2;
                    void * t106 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t107)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t107, gm_src7hmnlrtmirgt, 253, 33);
                    gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t106) + (uintptr_t)((uint64_t)0ULL) * 4));
                    void * t109 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t110)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t110, gm_src7hmnlrtmirgt, 253, 41);
                    gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)t109) + (uintptr_t)((uint64_t)0ULL) * 16));
                    void * t112 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t113)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t113, gm_src7hmnlrtmirgt, 253, 50);
                    gm_b16_8 t114 = GM_LD(gm_b16_8, (((uint8_t *)t112) + (uintptr_t)((uint64_t)1ULL) * 16));
                    void * t115 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t116, gm_src7hmnlrtmirgt, 253, 59);
                    gm_b16_8 t117 = GM_LD(gm_b16_8, (((uint8_t *)t115) + (uintptr_t)((uint64_t)2ULL) * 16));
                    gm_b16_8 t118 = gm_f_vec_select_3f37tvf((void *)NULL, cx, NULL, t104, t105, t108, t111, t114, t117);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t118);
                    goto gm_lb1;
                }
gm_lb21:;
            }
            {
                {
                    {
                        {
                            uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t120 = (uint8_t)(t119 == ((uint8_t)55ULL));
                            if (!t120) {
                                goto gm_lb24;
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t122 = (uint8_t)(t121 == ((uint8_t)56ULL));
                            if (!t122) {
                                goto gm_lb25;
                            }
                            goto gm_lb23;
                        }
gm_lb25:;
                        {
                            uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t124 = (uint8_t)(t123 == ((uint8_t)57ULL));
                            if (!t124) {
                                goto gm_lb26;
                            }
                            goto gm_lb23;
                        }
gm_lb26:;
                        goto gm_lb22;
                    }
gm_lb23:;
                    {
                        void * t125 = gm_l0;
                        gm_tl874t2atnlh3 t126 = gm_l1;
                        gm_t88rcucg1b7uk t127 = gm_l2;
                        gm_t15hmfia7l7vj t128 = gm_l3;
                        gm_b16_8 t129 = gm_l5;
                        gm_f_vec_minmax_abs_4le8bpj((void *)&gm_l10, (void *)NULL, cx, NULL, t125, t126, t127, t128, t129);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t130 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                    if (t130) {
                    } else {
                        gm_t08olq97rscn3 t131 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l10) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t131);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t132 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
                        GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                        ((uint8_t *)&gm_l8)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t132);
                    }
                    goto gm_lb1;
                }
gm_lb22:;
                {
                    uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t134 = (uint8_t)(t133 == ((uint8_t)58ULL));
                    if (!t134) {
                        goto gm_lb27;
                    }
                    void * t135 = gm_l0;
                    gm_t88rcucg1b7uk t136 = gm_l2;
                    void * t137 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t138, gm_src7hmnlrtmirgt, 255, 39);
                    gm_t88rcucg1b7uk t139 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t137) + (uintptr_t)((uint64_t)0ULL) * 4));
                    void * t140 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t141, gm_src7hmnlrtmirgt, 255, 47);
                    gm_b16_8 t142 = GM_LD(gm_b16_8, (((uint8_t *)t140) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t143 = gm_f_vec_convert_94b6r5u((void *)NULL, cx, NULL, t135, t136, t139, t142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t143);
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    uint8_t t144 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t145 = (uint8_t)(t144 == ((uint8_t)59ULL));
                    if (!t145) {
                        goto gm_lb28;
                    }
                    gm_t9qkh0rsooc8d t146 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 4));
                    gm_l7 = t146;
                    {
                        void * t147 = gm_l0;
                        gm_tl874t2atnlh3 t148 = gm_l1;
                        gm_t88rcucg1b7uk t149 = gm_l2;
                        gm_t9qkh0rsooc8d t150 = gm_l7;
                        void * t151 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t152)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t152, gm_src7hmnlrtmirgt, 256, 56);
                        gm_t88rcucg1b7uk t153 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t151) + (uintptr_t)((uint64_t)0ULL) * 4));
                        void * t154 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t155)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t155, gm_src7hmnlrtmirgt, 256, 64);
                        gm_b16_8 t156 = GM_LD(gm_b16_8, (((uint8_t *)t154) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_f_vec_lane_map_3r4ppcn((void *)&gm_l11, (void *)NULL, cx, NULL, t147, t148, t149, t150, t153, t156);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t157 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
                    if (t157) {
                    } else {
                        gm_t08olq97rscn3 t158 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l11) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t158);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t159 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
                        GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                        ((uint8_t *)&gm_l8)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t159);
                    }
                    goto gm_lb1;
                }
gm_lb28:;
            }
            {
                {
                    uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t161 = (uint8_t)(t160 == ((uint8_t)60ULL));
                    if (!t161) {
                        goto gm_lb29;
                    }
                    void * t162 = gm_l0;
                    gm_t88rcucg1b7uk t163 = gm_l2;
                    void * t164 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t165)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t165, gm_src7hmnlrtmirgt, 257, 38);
                    gm_t88rcucg1b7uk t166 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t164) + (uintptr_t)((uint64_t)0ULL) * 4));
                    gm_b16_8 t167 = gm_l5;
                    gm_b16_8 t168 = gm_l6;
                    gm_b16_8 t169 = gm_f_vec_shuffle_j6jmffl((void *)NULL, cx, NULL, t162, t163, t166, t167, t168);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t169);
                    goto gm_lb1;
                }
gm_lb29:;
                {
                    uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t171 = (uint8_t)(t170 == ((uint8_t)61ULL));
                    if (!t171) {
                        goto gm_lb30;
                    }
                    void * t172 = gm_l0;
                    gm_t88rcucg1b7uk t173 = gm_l2;
                    void * t174 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t175, gm_src7hmnlrtmirgt, 258, 35);
                    gm_t88rcucg1b7uk t176 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t174) + (uintptr_t)((uint64_t)1ULL) * 4));
                    void * t177 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t178)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t178, gm_src7hmnlrtmirgt, 258, 43);
                    gm_b16_8 t179 = GM_LD(gm_b16_8, (((uint8_t *)t177) + (uintptr_t)((uint64_t)0ULL) * 16));
                    void * t180 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t181)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t181, gm_src7hmnlrtmirgt, 258, 52);
                    gm_b16_8 t182 = GM_LD(gm_b16_8, (((uint8_t *)t180) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t183 = gm_f_vec_swizzle_i6k84he((void *)NULL, cx, NULL, t172, t173, t176, t179, t182);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t183);
                    goto gm_lb1;
                }
gm_lb30:;
                {
                    void * t184 = gm_l0;
                    gm_tl874t2atnlh3 t185 = gm_l1;
                    gm_t88rcucg1b7uk t186 = gm_l2;
                    gm_t15hmfia7l7vj t187 = gm_l3;
                    gm_b16_8 t188 = gm_l4;
                    gm_b16_8 t189 = gm_l5;
                    gm_b16_8 t190 = gm_f_vec_load_store_ng9gfpc((void *)NULL, cx, NULL, t184, t185, t186, t187, t188, t189);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t190);
                    goto gm_lb1;
                }
gm_lb31:;
                gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 248, 178);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l8), 40);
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
__attribute__((aligned(4))) void gm_f_vector_builtin_values_cm12ee6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3, gm_b16_8 a4, gm_b16_8 a5, gm_b16_8 a6) {
    struct gm_fr_vector_builtin_values_cm12ee6 F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t15hmfia7l7vj gm_l3; /* op */
    gm_b16_8 gm_l4; /* tys */
    gm_b16_8 gm_l5; /* vals */
    gm_b16_8 gm_l6; /* lanes */
    gm_t9qkh0rsooc8d gm_l7; /* lop */
    GM_STACK_CHECK(&F, 1440u);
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
    gm_t5o0tpv5jka2l gm_l8;
    gm_t5o0tpv5jka2l gm_l9;
    gm_t5o0tpv5jka2l gm_l10;
    gm_t5o0tpv5jka2l gm_l11;
    {
        {
            {
                {
                    {
                        {
                            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)41ULL));
                            if (!t34) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)42ULL));
                            if (!t36) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)43ULL));
                            if (!t38) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        {
                            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)44ULL));
                            if (!t40) {
                                goto gm_lb7;
                            }
                            goto gm_lb3;
                        }
gm_lb7:;
                        {
                            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)45ULL));
                            if (!t42) {
                                goto gm_lb8;
                            }
                            goto gm_lb3;
                        }
gm_lb8:;
                        {
                            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)46ULL));
                            if (!t44) {
                                goto gm_lb9;
                            }
                            goto gm_lb3;
                        }
gm_lb9:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t45 = gm_l0;
                    gm_t15hmfia7l7vj t46 = gm_l3;
                    void * t47 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t48)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t48, gm_src7hmnlrtmirgt, 249, 90);
                    gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t47) + (uintptr_t)((uint64_t)0ULL) * 4));
                    void * t50 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t51, gm_src7hmnlrtmirgt, 249, 98);
                    gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)t50) + (uintptr_t)((uint64_t)0ULL) * 16));
                    void * t53 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t54, gm_src7hmnlrtmirgt, 249, 107);
                    gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)t53) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t56 = gm_f_vec_compare_vrcged3_sso7d0d((void *)NULL, cx, NULL, t45, t46, t49, t52, t55);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t56);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    {
                        {
                            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)47ULL));
                            if (!t58) {
                                goto gm_lb12;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        {
                            uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)48ULL));
                            if (!t60) {
                                goto gm_lb13;
                            }
                            goto gm_lb11;
                        }
gm_lb13:;
                        {
                            uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t62 = (uint8_t)(t61 == ((uint8_t)49ULL));
                            if (!t62) {
                                goto gm_lb14;
                            }
                            goto gm_lb11;
                        }
gm_lb14:;
                        goto gm_lb10;
                    }
gm_lb11:;
                    {
                        void * t63 = gm_l0;
                        gm_tl874t2atnlh3 t64 = gm_l1;
                        gm_t15hmfia7l7vj t65 = gm_l3;
                        void * t66 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t67)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t67, gm_src7hmnlrtmirgt, 250, 75);
                        gm_t88rcucg1b7uk t68 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t66) + (uintptr_t)((uint64_t)0ULL) * 4));
                        void * t69 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t70, gm_src7hmnlrtmirgt, 250, 83);
                        gm_b16_8 t71 = GM_LD(gm_b16_8, (((uint8_t *)t69) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_f_vec_reduce_m5gdqn2_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t63, t64, t65, t68, t71);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t72 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                    if (t72) {
                    } else {
                        gm_t08olq97rscn3 t73 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l9) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t73);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t74 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                        GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                        ((uint8_t *)&gm_l8)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t74);
                    }
                    goto gm_lb1;
                }
gm_lb10:;
            }
            {
                {
                    {
                        {
                            uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t76 = (uint8_t)(t75 == ((uint8_t)50ULL));
                            if (!t76) {
                                goto gm_lb17;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)51ULL));
                            if (!t78) {
                                goto gm_lb18;
                            }
                            goto gm_lb16;
                        }
gm_lb18:;
                        {
                            uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t80 = (uint8_t)(t79 == ((uint8_t)52ULL));
                            if (!t80) {
                                goto gm_lb19;
                            }
                            goto gm_lb16;
                        }
gm_lb19:;
                        goto gm_lb15;
                    }
gm_lb16:;
                    void * t81 = gm_l0;
                    gm_t88rcucg1b7uk t82 = gm_l2;
                    gm_t15hmfia7l7vj t83 = gm_l3;
                    void * t84 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t85, gm_src7hmnlrtmirgt, 251, 67);
                    gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t84) + (uintptr_t)((uint64_t)0ULL) * 4));
                    void * t87 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t88, gm_src7hmnlrtmirgt, 251, 75);
                    gm_b16_8 t89 = GM_LD(gm_b16_8, (((uint8_t *)t87) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t90 = gm_f_vec_mask_test_9mgimk6_sso7d0d((void *)NULL, cx, NULL, t81, t82, t83, t86, t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t90);
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)53ULL));
                    if (!t92) {
                        goto gm_lb20;
                    }
                    void * t93 = gm_l0;
                    gm_t88rcucg1b7uk t94 = gm_l2;
                    void * t95 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t96)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t96, gm_src7hmnlrtmirgt, 252, 40);
                    gm_t88rcucg1b7uk t97 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t95) + (uintptr_t)((uint64_t)0ULL) * 4));
                    void * t98 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t99, gm_src7hmnlrtmirgt, 252, 48);
                    gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)t98) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t101 = gm_f_vec_mask_first_8ffgm7f_sso7d0d((void *)NULL, cx, NULL, t93, t94, t97, t100);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t101);
                    goto gm_lb1;
                }
gm_lb20:;
                {
                    uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t103 = (uint8_t)(t102 == ((uint8_t)54ULL));
                    if (!t103) {
                        goto gm_lb21;
                    }
                    void * t104 = gm_l0;
                    gm_t88rcucg1b7uk t105 = gm_l2;
                    void * t106 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t107)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t107, gm_src7hmnlrtmirgt, 253, 33);
                    gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t106) + (uintptr_t)((uint64_t)0ULL) * 4));
                    void * t109 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t110)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t110, gm_src7hmnlrtmirgt, 253, 41);
                    gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)t109) + (uintptr_t)((uint64_t)0ULL) * 16));
                    void * t112 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t113)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t113, gm_src7hmnlrtmirgt, 253, 50);
                    gm_b16_8 t114 = GM_LD(gm_b16_8, (((uint8_t *)t112) + (uintptr_t)((uint64_t)1ULL) * 16));
                    void * t115 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t116, gm_src7hmnlrtmirgt, 253, 59);
                    gm_b16_8 t117 = GM_LD(gm_b16_8, (((uint8_t *)t115) + (uintptr_t)((uint64_t)2ULL) * 16));
                    gm_b16_8 t118 = gm_f_vec_select_3f37tvf_sso7d0d((void *)NULL, cx, NULL, t104, t105, t108, t111, t114, t117);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t118);
                    goto gm_lb1;
                }
gm_lb21:;
            }
            {
                {
                    {
                        {
                            uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t120 = (uint8_t)(t119 == ((uint8_t)55ULL));
                            if (!t120) {
                                goto gm_lb24;
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t122 = (uint8_t)(t121 == ((uint8_t)56ULL));
                            if (!t122) {
                                goto gm_lb25;
                            }
                            goto gm_lb23;
                        }
gm_lb25:;
                        {
                            uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t124 = (uint8_t)(t123 == ((uint8_t)57ULL));
                            if (!t124) {
                                goto gm_lb26;
                            }
                            goto gm_lb23;
                        }
gm_lb26:;
                        goto gm_lb22;
                    }
gm_lb23:;
                    {
                        void * t125 = gm_l0;
                        gm_tl874t2atnlh3 t126 = gm_l1;
                        gm_t88rcucg1b7uk t127 = gm_l2;
                        gm_t15hmfia7l7vj t128 = gm_l3;
                        gm_b16_8 t129 = gm_l5;
                        gm_f_vec_minmax_abs_4le8bpj_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t125, t126, t127, t128, t129);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t130 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                    if (t130) {
                    } else {
                        gm_t08olq97rscn3 t131 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l10) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t131);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t132 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
                        GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                        ((uint8_t *)&gm_l8)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t132);
                    }
                    goto gm_lb1;
                }
gm_lb22:;
                {
                    uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t134 = (uint8_t)(t133 == ((uint8_t)58ULL));
                    if (!t134) {
                        goto gm_lb27;
                    }
                    void * t135 = gm_l0;
                    gm_t88rcucg1b7uk t136 = gm_l2;
                    void * t137 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t138, gm_src7hmnlrtmirgt, 255, 39);
                    gm_t88rcucg1b7uk t139 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t137) + (uintptr_t)((uint64_t)0ULL) * 4));
                    void * t140 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t141, gm_src7hmnlrtmirgt, 255, 47);
                    gm_b16_8 t142 = GM_LD(gm_b16_8, (((uint8_t *)t140) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t143 = gm_f_vec_convert_94b6r5u_sso7d0d((void *)NULL, cx, NULL, t135, t136, t139, t142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t143);
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    uint8_t t144 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t145 = (uint8_t)(t144 == ((uint8_t)59ULL));
                    if (!t145) {
                        goto gm_lb28;
                    }
                    gm_t9qkh0rsooc8d t146 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 4));
                    gm_l7 = t146;
                    {
                        void * t147 = gm_l0;
                        gm_tl874t2atnlh3 t148 = gm_l1;
                        gm_t88rcucg1b7uk t149 = gm_l2;
                        gm_t9qkh0rsooc8d t150 = gm_l7;
                        void * t151 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t152)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t152, gm_src7hmnlrtmirgt, 256, 56);
                        gm_t88rcucg1b7uk t153 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t151) + (uintptr_t)((uint64_t)0ULL) * 4));
                        void * t154 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t155)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t155, gm_src7hmnlrtmirgt, 256, 64);
                        gm_b16_8 t156 = GM_LD(gm_b16_8, (((uint8_t *)t154) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_f_vec_lane_map_3r4ppcn_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t147, t148, t149, t150, t153, t156);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t157 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
                    if (t157) {
                    } else {
                        gm_t08olq97rscn3 t158 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l11) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t158);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t159 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
                        GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                        ((uint8_t *)&gm_l8)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t159);
                    }
                    goto gm_lb1;
                }
gm_lb28:;
            }
            {
                {
                    uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t161 = (uint8_t)(t160 == ((uint8_t)60ULL));
                    if (!t161) {
                        goto gm_lb29;
                    }
                    void * t162 = gm_l0;
                    gm_t88rcucg1b7uk t163 = gm_l2;
                    void * t164 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t165)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t165, gm_src7hmnlrtmirgt, 257, 38);
                    gm_t88rcucg1b7uk t166 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t164) + (uintptr_t)((uint64_t)0ULL) * 4));
                    gm_b16_8 t167 = gm_l5;
                    gm_b16_8 t168 = gm_l6;
                    gm_b16_8 t169 = gm_f_vec_shuffle_j6jmffl_sso7d0d((void *)NULL, cx, NULL, t162, t163, t166, t167, t168);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t169);
                    goto gm_lb1;
                }
gm_lb29:;
                {
                    uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t171 = (uint8_t)(t170 == ((uint8_t)61ULL));
                    if (!t171) {
                        goto gm_lb30;
                    }
                    void * t172 = gm_l0;
                    gm_t88rcucg1b7uk t173 = gm_l2;
                    void * t174 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t175, gm_src7hmnlrtmirgt, 258, 35);
                    gm_t88rcucg1b7uk t176 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t174) + (uintptr_t)((uint64_t)1ULL) * 4));
                    void * t177 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t178)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t178, gm_src7hmnlrtmirgt, 258, 43);
                    gm_b16_8 t179 = GM_LD(gm_b16_8, (((uint8_t *)t177) + (uintptr_t)((uint64_t)0ULL) * 16));
                    void * t180 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t181)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t181, gm_src7hmnlrtmirgt, 258, 52);
                    gm_b16_8 t182 = GM_LD(gm_b16_8, (((uint8_t *)t180) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t183 = gm_f_vec_swizzle_i6k84he_sso7d0d((void *)NULL, cx, NULL, t172, t173, t176, t179, t182);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t183);
                    goto gm_lb1;
                }
gm_lb30:;
                {
                    void * t184 = gm_l0;
                    gm_tl874t2atnlh3 t185 = gm_l1;
                    gm_t88rcucg1b7uk t186 = gm_l2;
                    gm_t15hmfia7l7vj t187 = gm_l3;
                    gm_b16_8 t188 = gm_l4;
                    gm_b16_8 t189 = gm_l5;
                    gm_b16_8 t190 = gm_f_vec_load_store_ng9gfpc_sso7d0d((void *)NULL, cx, NULL, t184, t185, t186, t187, t188, t189);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 32, 0);
                    ((uint8_t *)&gm_l8)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l8 + 8), t190);
                    goto gm_lb1;
                }
gm_lb31:;
                gm_trap("no match arm matched the scrutinee", gm_src7hmnlrtmirgt, 248, 178);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l8), 40);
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
__attribute__((aligned(4))) void gm_f_vector_unary_value_o07noaa(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_b16_8 a4) {
    struct gm_fr_vector_unary_value_o07noaa F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t9qkh0rsooc8d gm_l3; /* op */
    gm_b16_8 gm_l4; /* v */
    gm_tismvprs8r13f gm_l5; /* vp */
    uint64_t gm_l6; /* n */
    gm_b16_8 gm_l10; /* a */
    gm_b16_8 gm_l11; /* r */
    gm_b16_8 gm_l12; /* u */
    gm_b16_8 gm_l13; /* s */
    GM_STACK_CHECK(&F, 1083u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t5o0tpv5jka2l gm_l14;
    {
        void * t4 = F.l0;
        gm_t88rcucg1b7uk t5 = gm_l2;
        gm_f_vec_parts_srl0rr9((void *)&gm_l5, t4, GM_CONV(gm_csguankko4lmhd, t5));
    }
    uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_l6 = t6;
    gm_t88rcucg1b7uk t7 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    F.l7 = t7;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 16));
    F.l8 = t8;
    {
        {
            gm_t9qkh0rsooc8d t9 = gm_l3;
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&t9) + 0));
            uint8_t t11 = (uint8_t)((t10 == ((uint8_t)0ULL)));
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = F.l0;
            void * t13 = GM_LD(void *, ((uint8_t *)t12));
            void * t14 = (void *)(((uint8_t *)t13) + 8);
            gm_t88rcucg1b7uk t15 = F.l7;
            gm_t9qkh0rsooc8d t16;
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
            uint8_t t17 = gm_f_is_integer_eo6jkc5(t14, GM_CONV(gm_csguankko4lmhd, t15));
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = F.l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t19) + 1240));
            if (!t20) {
                goto gm_lb2;
            }
            void * t21 = F.l0;
            gm_t88rcucg1b7uk t22 = gm_l2;
            gm_b16_8 t23 = gm_l4;
            gm_b16_8 t24 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t21, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l9 = t24;
            {
                void * t25 = F.l0;
                gm_t88rcucg1b7uk t26 = gm_l2;
                uint64_t t27 = gm_l6;
                gm_closure t28 = ((gm_closure){(void *)gm_f_fn_7mvr54f, (void *)&F.h, cx});
                gm_f_vec_lane_loop_a3gvooh((void *)&gm_l14, (void *)NULL, cx, NULL, t25, t26, t27, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
            if (t29) {
            } else {
                gm_t08olq97rscn3 t30 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l14) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t30);
                goto gm_fdone;
            }
            {
                gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t31);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t32 = F.l0;
    gm_t88rcucg1b7uk t33 = gm_l2;
    gm_b16_8 t34 = gm_l4;
    gm_b16_8 t35 = gm_f_vec_load_8m1nglt((void *)NULL, cx, NULL, t32, t33, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t35;
    gm_b16_8 t36;
    GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(0));
    gm_l11 = t36;
    gm_t9qkh0rsooc8d t37 = gm_l3;
    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&t37) + 0));
    uint8_t t39 = (uint8_t)((t38 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t40;
    GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)0ULL));
    if (t39) {
        void * t41 = F.l0;
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        void * t43 = (void *)(((uint8_t *)t42) + 8);
        gm_t88rcucg1b7uk t44 = F.l7;
        uint8_t t45 = gm_f_is_float_gthejtb(t43, GM_CONV(gm_csguankko4lmhd, t44));
        if (t45) {
            gm_b16_8 t46 = gm_l10;
            gm_tnpifv20irnph t47;
            GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t46);
            gm_b16_8 t48 = gm_f_format_dlemvkb((void *)NULL, cx, NULL, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&t48));
            gm_l11 = t49;
        } else {
            void * t50 = F.l0;
            uint64_t t51 = gm_l6;
            gm_t88rcucg1b7uk t52 = F.l7;
            gm_tqs5p4n2tq19v t53;
            GM_ST(uint8_t, ((uint8_t *)&t53), ((uint8_t)0));
            ((uint8_t *)&t53)[1] = 1;
            gm_b16_8 t54 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t50, t51, t52, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l12 = t54;
            void * t55 = F.l0;
            uint64_t t56 = gm_l6;
            gm_t88rcucg1b7uk t57 = F.l7;
            gm_tqs5p4n2tq19v t58;
            memset(&t58, 0, sizeof t58);
            gm_b16_8 t59 = gm_f_vec_ty_adod8ur((void *)NULL, cx, NULL, t55, t56, t57, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t59;
            gm_b16_8 t60 = gm_l13;
            gm_b16_8 t61 = gm_l12;
            gm_b16_8 t62 = gm_l12;
            gm_b16_8 t63 = gm_l10;
            gm_t0uuhaljsf410 t64;
            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t60);
            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 16), t61);
            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 32), t62);
            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 48), t63);
            gm_b16_8 t65 = gm_f_format_jo1gjr5((void *)NULL, cx, NULL, &t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
            gm_l11 = t66;
        }
    } else {
        void * t67 = F.l0;
        void * t68 = GM_LD(void *, ((uint8_t *)t67));
        void * t69 = (void *)(((uint8_t *)t68) + 8);
        gm_t88rcucg1b7uk t70 = F.l7;
        gm_tlehlk3mrhb8h t71;
        gm_f_kind_ghvav22((void *)&t71, t69, GM_CONV(gm_csguankko4lmhd, t70));
        uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&t71) + 0));
        uint8_t t73 = (uint8_t)((t72 == ((uint8_t)4ULL)));
        gm_tlehlk3mrhb8h t74;
        memset(&t74, 0, sizeof t74);
        GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)4ULL));
        if (t73) {
            gm_b16_8 t75 = gm_l10;
            gm_tnpifv20irnph t76;
            GM_ST(gm_b16_8, ((uint8_t *)&t76 + 0), t75);
            gm_b16_8 t77 = gm_f_format_njau13r((void *)NULL, cx, NULL, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
            gm_l11 = t78;
        } else {
            gm_b16_8 t79 = gm_l10;
            gm_tnpifv20irnph t80;
            GM_ST(gm_b16_8, ((uint8_t *)&t80 + 0), t79);
            gm_b16_8 t81 = gm_f_format_nhrpa25((void *)NULL, cx, NULL, t80);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
            gm_l11 = t82;
        }
    }
    {
        void * t83 = F.l0;
        gm_t88rcucg1b7uk t84 = gm_l2;
        gm_b16_8 t85 = gm_l11;
        gm_b16_8 t86 = gm_f_vec_store_6d0dm94((void *)NULL, cx, NULL, t83, t84, t85);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t86);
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
__attribute__((aligned(4))) void gm_f_vector_unary_value_o07noaa_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_b16_8 a4) {
    struct gm_fr_vector_unary_value_o07noaa F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t9qkh0rsooc8d gm_l3; /* op */
    gm_b16_8 gm_l4; /* v */
    gm_tismvprs8r13f gm_l5; /* vp */
    uint64_t gm_l6; /* n */
    gm_b16_8 gm_l10; /* a */
    gm_b16_8 gm_l11; /* r */
    gm_b16_8 gm_l12; /* u */
    gm_b16_8 gm_l13; /* s */
    GM_STACK_CHECK(&F, 1083u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t5o0tpv5jka2l gm_l14;
    {
        void * t4 = F.l0;
        gm_t88rcucg1b7uk t5 = gm_l2;
        gm_f_vec_parts_srl0rr9((void *)&gm_l5, t4, GM_CONV(gm_csguankko4lmhd, t5));
    }
    uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_l6 = t6;
    gm_t88rcucg1b7uk t7 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    F.l7 = t7;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 16));
    F.l8 = t8;
    {
        {
            gm_t9qkh0rsooc8d t9 = gm_l3;
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&t9) + 0));
            uint8_t t11 = (uint8_t)((t10 == ((uint8_t)0ULL)));
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = F.l0;
            void * t13 = GM_LD(void *, ((uint8_t *)t12));
            void * t14 = (void *)(((uint8_t *)t13) + 8);
            gm_t88rcucg1b7uk t15 = F.l7;
            gm_t9qkh0rsooc8d t16;
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
            uint8_t t17 = gm_f_is_integer_eo6jkc5(t14, GM_CONV(gm_csguankko4lmhd, t15));
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = F.l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t19) + 1240));
            if (!t20) {
                goto gm_lb2;
            }
            void * t21 = F.l0;
            gm_t88rcucg1b7uk t22 = gm_l2;
            gm_b16_8 t23 = gm_l4;
            gm_b16_8 t24 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t21, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l9 = t24;
            {
                void * t25 = F.l0;
                gm_t88rcucg1b7uk t26 = gm_l2;
                uint64_t t27 = gm_l6;
                gm_closure t28 = ((gm_closure){(void *)gm_f_fn_7mvr54f, (void *)&F.h, cx});
                gm_f_vec_lane_loop_a3gvooh_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t25, t26, t27, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
            if (t29) {
            } else {
                gm_t08olq97rscn3 t30 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l14) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t30);
                goto gm_fdone;
            }
            {
                gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t31);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t32 = F.l0;
    gm_t88rcucg1b7uk t33 = gm_l2;
    gm_b16_8 t34 = gm_l4;
    gm_b16_8 t35 = gm_f_vec_load_8m1nglt_sso7d0d((void *)NULL, cx, NULL, t32, t33, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t35;
    gm_b16_8 t36;
    GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(0));
    gm_l11 = t36;
    gm_t9qkh0rsooc8d t37 = gm_l3;
    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&t37) + 0));
    uint8_t t39 = (uint8_t)((t38 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t40;
    GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)0ULL));
    if (t39) {
        void * t41 = F.l0;
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        void * t43 = (void *)(((uint8_t *)t42) + 8);
        gm_t88rcucg1b7uk t44 = F.l7;
        uint8_t t45 = gm_f_is_float_gthejtb(t43, GM_CONV(gm_csguankko4lmhd, t44));
        if (t45) {
            gm_b16_8 t46 = gm_l10;
            gm_tnpifv20irnph t47;
            GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t46);
            gm_b16_8 t48 = gm_f_format_dlemvkb_sso7d0d((void *)NULL, cx, NULL, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&t48));
            gm_l11 = t49;
        } else {
            void * t50 = F.l0;
            uint64_t t51 = gm_l6;
            gm_t88rcucg1b7uk t52 = F.l7;
            gm_tqs5p4n2tq19v t53;
            GM_ST(uint8_t, ((uint8_t *)&t53), ((uint8_t)0));
            ((uint8_t *)&t53)[1] = 1;
            gm_b16_8 t54 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t50, t51, t52, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l12 = t54;
            void * t55 = F.l0;
            uint64_t t56 = gm_l6;
            gm_t88rcucg1b7uk t57 = F.l7;
            gm_tqs5p4n2tq19v t58;
            memset(&t58, 0, sizeof t58);
            gm_b16_8 t59 = gm_f_vec_ty_adod8ur_sso7d0d((void *)NULL, cx, NULL, t55, t56, t57, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t59;
            gm_b16_8 t60 = gm_l13;
            gm_b16_8 t61 = gm_l12;
            gm_b16_8 t62 = gm_l12;
            gm_b16_8 t63 = gm_l10;
            gm_t0uuhaljsf410 t64;
            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t60);
            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 16), t61);
            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 32), t62);
            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 48), t63);
            gm_b16_8 t65 = gm_f_format_jo1gjr5_sso7d0d((void *)NULL, cx, NULL, &t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
            gm_l11 = t66;
        }
    } else {
        void * t67 = F.l0;
        void * t68 = GM_LD(void *, ((uint8_t *)t67));
        void * t69 = (void *)(((uint8_t *)t68) + 8);
        gm_t88rcucg1b7uk t70 = F.l7;
        gm_tlehlk3mrhb8h t71;
        gm_f_kind_ghvav22((void *)&t71, t69, GM_CONV(gm_csguankko4lmhd, t70));
        uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&t71) + 0));
        uint8_t t73 = (uint8_t)((t72 == ((uint8_t)4ULL)));
        gm_tlehlk3mrhb8h t74;
        memset(&t74, 0, sizeof t74);
        GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)4ULL));
        if (t73) {
            gm_b16_8 t75 = gm_l10;
            gm_tnpifv20irnph t76;
            GM_ST(gm_b16_8, ((uint8_t *)&t76 + 0), t75);
            gm_b16_8 t77 = gm_f_format_njau13r_sso7d0d((void *)NULL, cx, NULL, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
            gm_l11 = t78;
        } else {
            gm_b16_8 t79 = gm_l10;
            gm_tnpifv20irnph t80;
            GM_ST(gm_b16_8, ((uint8_t *)&t80 + 0), t79);
            gm_b16_8 t81 = gm_f_format_nhrpa25_sso7d0d((void *)NULL, cx, NULL, t80);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
            gm_l11 = t82;
        }
    }
    {
        void * t83 = F.l0;
        gm_t88rcucg1b7uk t84 = gm_l2;
        gm_b16_8 t85 = gm_l11;
        gm_b16_8 t86 = gm_f_vec_store_6d0dm94_sso7d0d((void *)NULL, cx, NULL, t83, t84, t85);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t86);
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
