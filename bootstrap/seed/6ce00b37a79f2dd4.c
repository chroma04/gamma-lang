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
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[12]; unsigned __int128 f1; } gm_tl5jbgvjjt15g;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; } gm_tpfol4ocdvoij;
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tfbnciphf3261 v1; gm_tl5jbgvjjt15g v2; gm_t88rcucg1b7uk v3; gm_t88rcucg1b7uk v4; } f1; } gm_t7b7esi3n9r90;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tl5jbgvjjt15g) == 32 && _Alignof(gm_tl5jbgvjjt15g) == 16 && offsetof(gm_tl5jbgvjjt15g, f0) == 0 && offsetof(gm_tl5jbgvjjt15g, f1) == 16, "layout of `(ty: Ty, bits: u128)`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpfol4ocdvoij) == 32 && _Alignof(gm_tpfol4ocdvoij) == 8 && offsetof(gm_tpfol4ocdvoij, f0) == 0 && offsetof(gm_tpfol4ocdvoij, f1) == 16 && offsetof(gm_tpfol4ocdvoij, f2) == 28, "layout of `(name: string, span: Span, ty: Ty)`");
typedef struct { uint64_t f0; gm_b16_8 f1; gm_t88rcucg1b7uk f2; uint8_t p3[4]; uint64_t f3; void * f4; uint8_t f5; uint8_t p6[7]; gm_th2lqbo77pvsc f6; gm_tf5srh4mp4b3i f7; void * f8; } gm_tq7qjpkmqmc5s;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; uint64_t v2; gm_tpfol4ocdvoij v3; uint32_t v4; } f1; } gm_tu78tssgij60g;
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { gm_t7b7esi3n9r90 f0; uint64_t f1; uint8_t pe[8]; } gm_t592joge1j4uv;
_Static_assert(sizeof(gm_t7b7esi3n9r90) == 48 && _Alignof(gm_t7b7esi3n9r90) == 16 && offsetof(gm_t7b7esi3n9r90, f0) == 0 && offsetof(gm_t7b7esi3n9r90, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t419mo45g7j0a v0; gm_t7b7esi3n9r90 v1; } f1; } gm_t9i04n6j2d1gi;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; } gm_tf4lk4crue8vt;
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t pe[15]; } gm_tf8kfhcnval78;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
typedef struct { gm_tu78tssgij60g f0; gm_b16_8 f1; } gm_tlg23kb3oj23s;
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_t7b7esi3n9r90 v1; gm_t419mo45g7j0a v2; } f1; } gm_tllthq21h2f0k;
typedef struct { gm_b16_8 f0; gm_t7b7esi3n9r90 f1; } gm_tmvmieab1acso;
_Static_assert(sizeof(gm_tq7qjpkmqmc5s) == 104 && _Alignof(gm_tq7qjpkmqmc5s) == 8 && offsetof(gm_tq7qjpkmqmc5s, f0) == 0 && offsetof(gm_tq7qjpkmqmc5s, f1) == 8 && offsetof(gm_tq7qjpkmqmc5s, f2) == 24 && offsetof(gm_tq7qjpkmqmc5s, f3) == 32 && offsetof(gm_tq7qjpkmqmc5s, f4) == 40 && offsetof(gm_tq7qjpkmqmc5s, f5) == 48 && offsetof(gm_tq7qjpkmqmc5s, f6) == 56 && offsetof(gm_tq7qjpkmqmc5s, f7) == 80 && offsetof(gm_tq7qjpkmqmc5s, f8) == 96, "layout of `GlobalInfo`");
typedef struct { gm_t7b7esi3n9r90 f0; gm_t7b7esi3n9r90 f1; } gm_tthvfhsvm2g0s;
_Static_assert(sizeof(gm_tu78tssgij60g) == 40 && _Alignof(gm_tu78tssgij60g) == 8 && offsetof(gm_tu78tssgij60g, f0) == 0 && offsetof(gm_tu78tssgij60g, f1) == 8, "layout of `Base`");
_Static_assert(sizeof(gm_t592joge1j4uv) == 64 && _Alignof(gm_t592joge1j4uv) == 16 && offsetof(gm_t592joge1j4uv, f0) == 0 && offsetof(gm_t592joge1j4uv, f1) == 48, "layout of `(index: Value, size: u64)`");
typedef struct { gm_t7b7esi3n9r90 f0; gm_tlg23kb3oj23s f1; uint8_t f2; uint8_t pe[7]; } gm_t6j9ipvj0d6k5;
_Static_assert(sizeof(gm_t9i04n6j2d1gi) == 64 && _Alignof(gm_t9i04n6j2d1gi) == 16 && offsetof(gm_t9i04n6j2d1gi, f0) == 0 && offsetof(gm_t9i04n6j2d1gi, f1) == 16, "layout of `Sink`");
_Static_assert(sizeof(gm_tf4lk4crue8vt) == 64 && _Alignof(gm_tf4lk4crue8vt) == 16 && offsetof(gm_tf4lk4crue8vt, f0) == 0 && offsetof(gm_tf4lk4crue8vt, f1) == 16, "layout of `(dst: u32, v: Value)`");
_Static_assert(sizeof(gm_tf8kfhcnval78) == 64 && _Alignof(gm_tf8kfhcnval78) == 16 && offsetof(gm_tf8kfhcnval78, f0) == 0 && offsetof(gm_tf8kfhcnval78, f1) == 48, "layout of `?Value`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tb31k5l794t7p v0; gm_t592joge1j4uv v1; gm_t592joge1j4uv v2; gm_tlcm4lvu3g1a8 v3; } f1; } gm_tfqmtuprvunod;
typedef struct { gm_t7b7esi3n9r90 f0; gm_t7b7esi3n9r90 f1; gm_tf8kfhcnval78 f2; uint8_t f3; uint8_t pe[15]; } gm_thvv7nb91atip;
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tf4lk4crue8vt v1; gm_tmvmieab1acso v2; } f1; } gm_tkgci6o4gktbf;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tlg23kb3oj23s) == 56 && _Alignof(gm_tlg23kb3oj23s) == 8 && offsetof(gm_tlg23kb3oj23s, f0) == 0 && offsetof(gm_tlg23kb3oj23s, f1) == 40, "layout of `Place`");
_Static_assert(sizeof(gm_tllthq21h2f0k) == 64 && _Alignof(gm_tllthq21h2f0k) == 16 && offsetof(gm_tllthq21h2f0k, f0) == 0 && offsetof(gm_tllthq21h2f0k, f1) == 16, "layout of `Callee`");
_Static_assert(sizeof(gm_tmvmieab1acso) == 64 && _Alignof(gm_tmvmieab1acso) == 16 && offsetof(gm_tmvmieab1acso, f0) == 0 && offsetof(gm_tmvmieab1acso, f1) == 16, "layout of `(decls: []u32, v: Value)`");
_Static_assert(sizeof(gm_tthvfhsvm2g0s) == 96 && _Alignof(gm_tthvfhsvm2g0s) == 16 && offsetof(gm_tthvfhsvm2g0s, f0) == 0 && offsetof(gm_tthvfhsvm2g0s, f1) == 48, "layout of `(index: Value, len: Value)`");
_Static_assert(sizeof(gm_t6j9ipvj0d6k5) == 112 && _Alignof(gm_t6j9ipvj0d6k5) == 16 && offsetof(gm_t6j9ipvj0d6k5, f0) == 0 && offsetof(gm_t6j9ipvj0d6k5, f1) == 48 && offsetof(gm_t6j9ipvj0d6k5, f2) == 104, "layout of `(present: Value, place: Place, result: bool)`");
_Static_assert(sizeof(gm_tfqmtuprvunod) == 80 && _Alignof(gm_tfqmtuprvunod) == 16 && offsetof(gm_tfqmtuprvunod, f0) == 0 && offsetof(gm_tfqmtuprvunod, f1) == 16, "layout of `Proj`");
_Static_assert(sizeof(gm_thvv7nb91atip) == 176 && _Alignof(gm_thvv7nb91atip) == 16 && offsetof(gm_thvv7nb91atip, f0) == 0 && offsetof(gm_thvv7nb91atip, f1) == 48 && offsetof(gm_thvv7nb91atip, f2) == 96 && offsetof(gm_thvv7nb91atip, f3) == 160, "layout of `(lo: Value, hi: Value, len: ?Value, inclusive: bool)`");
_Static_assert(sizeof(gm_tkgci6o4gktbf) == 80 && _Alignof(gm_tkgci6o4gktbf) == 16 && offsetof(gm_tkgci6o4gktbf, f0) == 0 && offsetof(gm_tkgci6o4gktbf, f1) == 16, "layout of `Handler`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tthvfhsvm2g0s v0; gm_thvv7nb91atip v1; gm_t6j9ipvj0d6k5 v2; } f1; } gm_tkj0hg83g38nr;
_Static_assert(sizeof(gm_tkj0hg83g38nr) == 192 && _Alignof(gm_tkj0hg83g38nr) == 16 && offsetof(gm_tkj0hg83g38nr, f0) == 0 && offsetof(gm_tkj0hg83g38nr, f1) == 16, "layout of `Check`");
struct gm_fr_ancestor_o28bfm6 {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_dst_of_c0rv8d0 {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_field_type_ph14klv {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_for_each_place_ufnhgjt {
    gm_frame h;
    gm_tlg23kb3oj23s l2; /* p */
    gm_tlg23kb3oj23s l3; /* p */
    gm_tlg23kb3oj23s l4; /* p */
    gm_tlg23kb3oj23s l5; /* p */
    gm_tlg23kb3oj23s l6; /* p */
    gm_tkj0hg83g38nr l7; /* c */
    gm_tlg23kb3oj23s l8; /* p */
    gm_b0_1 ret;
};
struct gm_fr_for_each_value_j9v56m8 {
    gm_frame h;
    gm_closure l1; /* f */
    gm_t7b7esi3n9r90 l3; /* v */
    gm_t7b7esi3n9r90 l4; /* v */
    gm_t7b7esi3n9r90 l5; /* v */
    gm_t7b7esi3n9r90 l6; /* v */
    gm_t7b7esi3n9r90 l7; /* v */
    gm_t7b7esi3n9r90 l8; /* v */
    gm_t7b7esi3n9r90 l9; /* v */
    gm_tlg23kb3oj23s l10; /* p */
    gm_tlg23kb3oj23s l11; /* p */
    gm_tlg23kb3oj23s l12; /* p */
    gm_tlg23kb3oj23s l13; /* p */
    gm_tlg23kb3oj23s l14; /* p */
    gm_t7b7esi3n9r90 l15; /* v */
    gm_t7b7esi3n9r90 l16; /* a */
    gm_t7b7esi3n9r90 l17; /* b */
    gm_t7b7esi3n9r90 l18; /* a */
    gm_t7b7esi3n9r90 l19; /* b */
    gm_t7b7esi3n9r90 l20; /* a */
    gm_t7b7esi3n9r90 l21; /* b */
    gm_t7b7esi3n9r90 l22; /* a */
    gm_t7b7esi3n9r90 l23; /* b */
    gm_t7b7esi3n9r90 l24; /* a */
    gm_t7b7esi3n9r90 l25; /* b */
    gm_t7b7esi3n9r90 l30; /* v */
    gm_tllthq21h2f0k l31; /* c */
    gm_t7b7esi3n9r90 l33; /* v */
    gm_t7b7esi3n9r90 l36; /* v */
    gm_tf8kfhcnval78 l37; /* v */
    gm_tf8kfhcnval78 l38; /* v */
    gm_tf8kfhcnval78 l39; /* v */
    gm_tf8kfhcnval78 l40; /* v */
    gm_t7b7esi3n9r90 l41; /* x */
    gm_tkj0hg83g38nr l42; /* c */
    gm_t7b7esi3n9r90 l43; /* a */
    gm_t7b7esi3n9r90 l44; /* b */
    gm_t7b7esi3n9r90 l45; /* lo */
    gm_t7b7esi3n9r90 l46; /* hi */
    gm_tf8kfhcnval78 l47; /* len */
    gm_t7b7esi3n9r90 l48; /* x */
    gm_t7b7esi3n9r90 l49; /* v */
    gm_tlg23kb3oj23s l50; /* p */
    gm_t7b7esi3n9r90 l51; /* a */
    gm_t7b7esi3n9r90 l52; /* b */
    gm_t7b7esi3n9r90 l53; /* c */
    gm_t9i04n6j2d1gi l54; /* sink */
    gm_tf8kfhcnval78 l56; /* table */
    gm_t7b7esi3n9r90 l57; /* v */
    gm_t7b7esi3n9r90 l60; /* v */
    gm_t7b7esi3n9r90 l61; /* x */
    gm_t7b7esi3n9r90 l62; /* c */
    gm_t7b7esi3n9r90 l63; /* c */
    gm_tf8kfhcnval78 l64; /* v */
    gm_t7b7esi3n9r90 l65; /* x */
    gm_tf8kfhcnval78 l66; /* on */
    gm_t7b7esi3n9r90 l67; /* x */
    gm_tkgci6o4gktbf l68; /* h */
    gm_t7b7esi3n9r90 l69; /* v */
    gm_t7b7esi3n9r90 l70; /* v */
    gm_b0_1 ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_place_ao9jtnb {
    gm_frame h;
    gm_tfqmtuprvunod l3; /* x */
    gm_t7b7esi3n9r90 l4; /* i */
    gm_t7b7esi3n9r90 l5; /* i */
    gm_b0_1 ret;
};
struct gm_fr_place_type_5jm3hnm {
    gm_frame h;
    gm_tq7qjpkmqmc5s l12; /* g */
    gm_tfqmtuprvunod l18; /* x */
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_pointee_5ui0dk7 {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_value_type_p69quvj {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* v */
    gm_t88rcucg1b7uk ret;
};
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_ancestor_o28bfm6(void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_c_union_fields_btdvc8b(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_dst_of_c0rv8d0(void * a0);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_field_type_ph14klv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_field_type_ph14klv_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_field_type_ph14klv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_for_each_place_ufnhgjt(void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_for_each_value_j9v56m8(void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_place_ao9jtnb(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_place_type_5jm3hnm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_place_type_5jm3hnm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_place_type_5jm3hnm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_pointee_5ui0dk7(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_struct_fields_chqu3it(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_value_type_p69quvj(void * a0, const void * a1);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_value_type_p69quvj_c(void * a0, gm_t7b7esi3n9r90 a1);
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srch081ittgol24[];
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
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
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl_s8bq5vr((void *)NULL, cx, NULL, t2, &t3);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_ancestor_o28bfm6(void * a0, uint32_t a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ancestor_o28bfm6 F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    uint32_t gm_l2; /* levels */
    uint32_t gm_l3; /* at */
    uint32_t gm_l4; /* <tmp> */
    uint32_t gm_l5; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 167u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l6;
    uint32_t t7 = gm_l1;
    gm_l3 = t7;
    gm_l5 = ((uint32_t)0ULL);
    uint32_t t8 = gm_l2;
    gm_l4 = t8;
    {
        for (;;) {
            uint32_t t9 = gm_l5;
            uint32_t t10 = gm_l4;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint32_t t12 = gm_l3;
                        uint64_t t13 = (uint64_t)t12;
                        void * t14 = gm_l0;
                        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t14) + 496) + 8));
                        uint8_t t16 = (t13 >= t15);
                        if (t16) {
                            gm_t9805qtonbsag t17;
                            memset(&t17, 0, sizeof t17);
                            F.ret = t17;
                            goto gm_fret;
                        }
                        void * t18 = gm_l0;
                        void * t19 = GM_LD(void *, (((uint8_t *)t18) + 496));
                        uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t18) + 496) + 8));
                        uint32_t t21 = gm_l3;
                        if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srch081ittgol24, 450, 14);
                        uint8_t t22 = (uint8_t)((((((uint8_t *)t19) + (uintptr_t)t21 * 64) + 48))[4] != 0);
                        if (t22) {
                            uint32_t t23 = GM_LD(uint32_t, ((((uint8_t *)t19) + (uintptr_t)t21 * 64) + 48));
                            gm_l6 = t23;
                        } else {
                            gm_t9805qtonbsag t24;
                            memset(&t24, 0, sizeof t24);
                            F.ret = t24;
                            goto gm_fret;
                        }
                        uint32_t t25 = gm_l6;
                        gm_l3 = t25;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 448, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint32_t t26 = gm_l5;
            uint32_t t27 = (uint32_t)((uint32_t)t26 + (uint32_t)((uint32_t)1ULL));
            gm_l5 = t27;
        }
    }
gm_lb1:;
    uint32_t t28 = gm_l3;
    gm_t9805qtonbsag t29;
    GM_ST(uint8_t, (uint8_t *)&t29 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t29 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t29), t28);
    ((uint8_t *)&t29)[4] = 1;
    F.ret = t29;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_dst_of_c0rv8d0(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dst_of_c0rv8d0 F;
    void * gm_l0; /* op */
    uint32_t gm_l1; /* d */
    uint32_t gm_l2; /* d */
    uint32_t gm_l3; /* d */
    uint32_t gm_l4; /* d */
    uint32_t gm_l5; /* d */
    uint32_t gm_l6; /* d */
    uint32_t gm_l7; /* d */
    uint32_t gm_l8; /* d */
    uint32_t gm_l9; /* d */
    uint32_t gm_l10; /* d */
    uint32_t gm_l11; /* d */
    uint32_t gm_l12; /* d */
    uint32_t gm_l13; /* d */
    uint32_t gm_l14; /* d */
    uint32_t gm_l15; /* d */
    uint32_t gm_l16; /* d */
    uint32_t gm_l17; /* d */
    uint32_t gm_l18; /* d */
    uint32_t gm_l19; /* d */
    uint32_t gm_l20; /* d */
    uint32_t gm_l21; /* d */
    uint32_t gm_l22; /* d */
    gm_t9805qtonbsag gm_l23; /* d */
    gm_t9805qtonbsag gm_l24; /* d */
    gm_t9805qtonbsag gm_l25; /* d */
    GM_STACK_CHECK_SHALLOW(&F, 398u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9805qtonbsag gm_l26;
    void * t41 = gm_l0;
    {
        {
            {
                {
                    uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)0ULL));
                    if (!t43) {
                        goto gm_lb4;
                    }
                    uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l1 = t44;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t46 = (uint8_t)(t45 == ((uint8_t)1ULL));
                    if (!t46) {
                        goto gm_lb5;
                    }
                    uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l1 = t47;
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t49 = (uint8_t)(t48 == ((uint8_t)2ULL));
                    if (!t49) {
                        goto gm_lb6;
                    }
                    uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l1 = t50;
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)3ULL));
                    if (!t52) {
                        goto gm_lb7;
                    }
                    uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l1 = t53;
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t55 = (uint8_t)(t54 == ((uint8_t)4ULL));
                    if (!t55) {
                        goto gm_lb8;
                    }
                    uint32_t t56 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l1 = t56;
                    goto gm_lb3;
                }
gm_lb8:;
                {
                    uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t58 = (uint8_t)(t57 == ((uint8_t)5ULL));
                    if (!t58) {
                        goto gm_lb9;
                    }
                    uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l1 = t59;
                    goto gm_lb3;
                }
gm_lb9:;
                goto gm_lb2;
            }
gm_lb3:;
            uint32_t t60 = gm_l1;
            gm_t9805qtonbsag t61;
            GM_ST(uint8_t, (uint8_t *)&t61 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t61 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t61), t60);
            ((uint8_t *)&t61)[4] = 1;
            gm_l26 = t61;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t63 = (uint8_t)(t62 == ((uint8_t)6ULL));
                    if (!t63) {
                        goto gm_lb12;
                    }
                    uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l7 = t64;
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t66 = (uint8_t)(t65 == ((uint8_t)9ULL));
                    if (!t66) {
                        goto gm_lb13;
                    }
                    uint32_t t67 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l7 = t67;
                    goto gm_lb11;
                }
gm_lb13:;
                {
                    uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)14ULL));
                    if (!t69) {
                        goto gm_lb14;
                    }
                    uint32_t t70 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l7 = t70;
                    goto gm_lb11;
                }
gm_lb14:;
                {
                    uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t72 = (uint8_t)(t71 == ((uint8_t)15ULL));
                    if (!t72) {
                        goto gm_lb15;
                    }
                    uint32_t t73 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l7 = t73;
                    goto gm_lb11;
                }
gm_lb15:;
                goto gm_lb10;
            }
gm_lb11:;
            uint32_t t74 = gm_l7;
            gm_t9805qtonbsag t75;
            GM_ST(uint8_t, (uint8_t *)&t75 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t75 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t75), t74);
            ((uint8_t *)&t75)[4] = 1;
            gm_l26 = t75;
            goto gm_lb1;
        }
gm_lb10:;
        {
            {
                {
                    uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t77 = (uint8_t)(t76 == ((uint8_t)10ULL));
                    if (!t77) {
                        goto gm_lb18;
                    }
                    uint32_t t78 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l11 = t78;
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)11ULL));
                    if (!t80) {
                        goto gm_lb19;
                    }
                    uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l11 = t81;
                    goto gm_lb17;
                }
gm_lb19:;
                {
                    uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)12ULL));
                    if (!t83) {
                        goto gm_lb20;
                    }
                    uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l11 = t84;
                    goto gm_lb17;
                }
gm_lb20:;
                goto gm_lb16;
            }
gm_lb17:;
            uint32_t t85 = gm_l11;
            gm_t9805qtonbsag t86;
            GM_ST(uint8_t, (uint8_t *)&t86 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t86), t85);
            ((uint8_t *)&t86)[4] = 1;
            gm_l26 = t86;
            goto gm_lb1;
        }
gm_lb16:;
        {
            {
                {
                    uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t88 = (uint8_t)(t87 == ((uint8_t)16ULL));
                    if (!t88) {
                        goto gm_lb23;
                    }
                    uint32_t t89 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l14 = t89;
                    goto gm_lb22;
                }
gm_lb23:;
                {
                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t91 = (uint8_t)(t90 == ((uint8_t)17ULL));
                    if (!t91) {
                        goto gm_lb24;
                    }
                    uint32_t t92 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l14 = t92;
                    goto gm_lb22;
                }
gm_lb24:;
                {
                    uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t94 = (uint8_t)(t93 == ((uint8_t)18ULL));
                    if (!t94) {
                        goto gm_lb25;
                    }
                    uint32_t t95 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l14 = t95;
                    goto gm_lb22;
                }
gm_lb25:;
                {
                    uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t97 = (uint8_t)(t96 == ((uint8_t)23ULL));
                    if (!t97) {
                        goto gm_lb26;
                    }
                    uint32_t t98 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l14 = t98;
                    goto gm_lb22;
                }
gm_lb26:;
                {
                    uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t100 = (uint8_t)(t99 == ((uint8_t)24ULL));
                    if (!t100) {
                        goto gm_lb27;
                    }
                    uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l14 = t101;
                    goto gm_lb22;
                }
gm_lb27:;
                goto gm_lb21;
            }
gm_lb22:;
            uint32_t t102 = gm_l14;
            gm_t9805qtonbsag t103;
            GM_ST(uint8_t, (uint8_t *)&t103 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t103 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t103), t102);
            ((uint8_t *)&t103)[4] = 1;
            gm_l26 = t103;
            goto gm_lb1;
        }
gm_lb21:;
        {
            {
                {
                    uint8_t t104 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t105 = (uint8_t)(t104 == ((uint8_t)19ULL));
                    if (!t105) {
                        goto gm_lb30;
                    }
                    uint32_t t106 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l19 = t106;
                    goto gm_lb29;
                }
gm_lb30:;
                {
                    uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t108 = (uint8_t)(t107 == ((uint8_t)20ULL));
                    if (!t108) {
                        goto gm_lb31;
                    }
                    uint32_t t109 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l19 = t109;
                    goto gm_lb29;
                }
gm_lb31:;
                {
                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)21ULL));
                    if (!t111) {
                        goto gm_lb32;
                    }
                    uint32_t t112 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l19 = t112;
                    goto gm_lb29;
                }
gm_lb32:;
                {
                    uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t114 = (uint8_t)(t113 == ((uint8_t)22ULL));
                    if (!t114) {
                        goto gm_lb33;
                    }
                    uint32_t t115 = GM_LD(uint32_t, (((uint8_t *)t41) + 16));
                    gm_l19 = t115;
                    goto gm_lb29;
                }
gm_lb33:;
                goto gm_lb28;
            }
gm_lb29:;
            uint32_t t116 = gm_l19;
            gm_t9805qtonbsag t117;
            GM_ST(uint8_t, (uint8_t *)&t117 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t117 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t117), t116);
            ((uint8_t *)&t117)[4] = 1;
            gm_l26 = t117;
            goto gm_lb1;
        }
gm_lb28:;
        {
            {
                {
                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t119 = (uint8_t)(t118 == ((uint8_t)7ULL));
                    if (!t119) {
                        goto gm_lb36;
                    }
                    gm_t9805qtonbsag t120 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t41) + 16));
                    gm_l23 = t120;
                    goto gm_lb35;
                }
gm_lb36:;
                {
                    uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t122 = (uint8_t)(t121 == ((uint8_t)8ULL));
                    if (!t122) {
                        goto gm_lb37;
                    }
                    gm_t9805qtonbsag t123 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t41) + 16));
                    gm_l23 = t123;
                    goto gm_lb35;
                }
gm_lb37:;
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)t41) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)45ULL));
                    if (!t125) {
                        goto gm_lb38;
                    }
                    gm_t9805qtonbsag t126 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t41) + 16));
                    gm_l23 = t126;
                    goto gm_lb35;
                }
gm_lb38:;
                goto gm_lb34;
            }
gm_lb35:;
            gm_t9805qtonbsag t127 = gm_l23;
            gm_l26 = t127;
            goto gm_lb1;
        }
gm_lb34:;
        {
            gm_t9805qtonbsag t128;
            memset(&t128, 0, sizeof t128);
            gm_l26 = t128;
            goto gm_lb1;
        }
gm_lb39:;
        gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 314, 44);
    }
gm_lb1:;
    gm_t9805qtonbsag t129 = gm_l26;
    F.ret = t129;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_field_type_ph14klv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2) {
    struct gm_fr_field_type_ph14klv F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* i */
    gm_b16_8 gm_l3; /* elems */
    uint8_t gm_l4; /* is_const */
    gm_t88rcucg1b7uk gm_l5; /* elem */
    gm_b16_8 gm_l6; /* fields */
    GM_STACK_CHECK(&F, 592u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l7;
    gm_tkn42u7na3t81 gm_l8;
    gm_tkn42u7na3t81 gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    gm_th2lqbo77pvsc gm_l11;
    gm_th2lqbo77pvsc gm_l12;
    gm_tkn42u7na3t81 gm_l13;
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 8);
        gm_t88rcucg1b7uk t8 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l7, t7, GM_CONV(gm_csguankko4lmhd, t8));
    }
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)12ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
            gm_l3 = t11;
            uint32_t t12 = gm_l2;
            uint64_t t13 = (uint64_t)t12;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t15 = (t13 < t14);
            if (t15) {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint32_t t18 = gm_l2;
                if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srch081ittgol24, 465, 63);
                gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
                gm_tkn42u7na3t81 t20;
                GM_ST(uint8_t, (uint8_t *)&t20 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t20 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t20), t19);
                ((uint8_t *)&t20)[4] = 1;
                gm_l8 = t20;
            } else {
                gm_tkn42u7na3t81 t21;
                memset(&t21, 0, sizeof t21);
                gm_l8 = t21;
            }
            gm_tkn42u7na3t81 t22 = gm_l8;
            F.ret = t22;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)10ULL));
            if (!t24) {
                goto gm_lb3;
            }
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 8));
            gm_l4 = t25;
            gm_t88rcucg1b7uk t26 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l7) + 8) + 4));
            gm_l5 = t26;
            uint32_t t27 = gm_l2;
            uint8_t t28 = ((t27 == ((uint32_t)0ULL)));
            if (t28) {
                void * t29 = gm_l0;
                void * t30 = (void *)(((uint8_t *)t29) + 8);
                uint8_t t31 = gm_l4;
                gm_t88rcucg1b7uk t32 = gm_l5;
                gm_tbngattl1fo51 t33;
                GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t33 + 0), t31);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t33 + 4), t32);
                gm_tlehlk3mrhb8h t34;
                memset(&t34, 0, sizeof t34);
                GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)9ULL));
                GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t34 + 8), t33);
                gm_t88rcucg1b7uk t35 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t30, &t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tkn42u7na3t81 t36;
                GM_ST(uint8_t, (uint8_t *)&t36 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t36 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t36), t35);
                ((uint8_t *)&t36)[4] = 1;
                gm_l9 = t36;
            } else {
                void * t37 = gm_l0;
                void * t38 = (void *)(((uint8_t *)t37) + 8);
                gm_t88rcucg1b7uk t39 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tkn42u7na3t81 t40;
                GM_ST(uint8_t, (uint8_t *)&t40 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t40 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t40), t39);
                ((uint8_t *)&t40)[4] = 1;
                gm_l9 = t40;
            }
            gm_tkn42u7na3t81 t41 = gm_l9;
            F.ret = t41;
            goto gm_fret;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 464, 5);
    }
gm_lb1:;
    {
        void * t42 = gm_l0;
        gm_t88rcucg1b7uk t43 = gm_l1;
        gm_f_struct_fields_chqu3it((void *)&gm_l11, t42, GM_CONV(gm_csguankko4lmhd, t43));
    }
    uint8_t t44 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
    if (t44) {
        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l11), 24);
    } else {
        void * t45 = gm_l0;
        gm_t88rcucg1b7uk t46 = gm_l1;
        gm_f_c_union_fields_btdvc8b((void *)&gm_l10, t45, GM_CONV(gm_csguankko4lmhd, t46));
    }
    {
        memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l10), 24);
    }
    uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
    if (t47) {
        gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
        gm_l6 = t48;
    } else {
        gm_tkn42u7na3t81 t49;
        memset(&t49, 0, sizeof t49);
        F.ret = t49;
        goto gm_fret;
    }
    uint32_t t50 = gm_l2;
    uint64_t t51 = (uint64_t)t50;
    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint8_t t53 = (t51 < t52);
    if (t53) {
        void * t54 = GM_LD(void *, ((uint8_t *)&gm_l6));
        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint32_t t56 = gm_l2;
        if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_srch081ittgol24, 470, 33);
        gm_t88rcucg1b7uk t57 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t54) + (uintptr_t)t56 * 40) + 16));
        gm_tkn42u7na3t81 t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t58), t57);
        ((uint8_t *)&t58)[4] = 1;
        gm_l13 = t58;
    } else {
        gm_tkn42u7na3t81 t59;
        memset(&t59, 0, sizeof t59);
        gm_l13 = t59;
    }
    gm_tkn42u7na3t81 t60 = gm_l13;
    F.ret = t60;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_field_type_ph14klv_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2) {
    struct gm_fr_field_type_ph14klv F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* i */
    gm_b16_8 gm_l3; /* elems */
    uint8_t gm_l4; /* is_const */
    gm_t88rcucg1b7uk gm_l5; /* elem */
    gm_b16_8 gm_l6; /* fields */
    GM_STACK_CHECK(&F, 592u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l7;
    gm_tkn42u7na3t81 gm_l8;
    gm_tkn42u7na3t81 gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    gm_th2lqbo77pvsc gm_l11;
    gm_th2lqbo77pvsc gm_l12;
    gm_tkn42u7na3t81 gm_l13;
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 8);
        gm_t88rcucg1b7uk t8 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l7, t7, GM_CONV(gm_csguankko4lmhd, t8));
    }
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)12ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
            gm_l3 = t11;
            uint32_t t12 = gm_l2;
            uint64_t t13 = (uint64_t)t12;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t15 = (t13 < t14);
            if (t15) {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint32_t t18 = gm_l2;
                if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srch081ittgol24, 465, 63);
                gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
                gm_tkn42u7na3t81 t20;
                GM_ST(uint8_t, (uint8_t *)&t20 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t20 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t20), t19);
                ((uint8_t *)&t20)[4] = 1;
                gm_l8 = t20;
            } else {
                gm_tkn42u7na3t81 t21;
                memset(&t21, 0, sizeof t21);
                gm_l8 = t21;
            }
            gm_tkn42u7na3t81 t22 = gm_l8;
            F.ret = t22;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)10ULL));
            if (!t24) {
                goto gm_lb3;
            }
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 8));
            gm_l4 = t25;
            gm_t88rcucg1b7uk t26 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l7) + 8) + 4));
            gm_l5 = t26;
            uint32_t t27 = gm_l2;
            uint8_t t28 = ((t27 == ((uint32_t)0ULL)));
            if (t28) {
                void * t29 = gm_l0;
                void * t30 = (void *)(((uint8_t *)t29) + 8);
                uint8_t t31 = gm_l4;
                gm_t88rcucg1b7uk t32 = gm_l5;
                gm_tbngattl1fo51 t33;
                GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t33 + 0), t31);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t33 + 4), t32);
                gm_tlehlk3mrhb8h t34;
                memset(&t34, 0, sizeof t34);
                GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)9ULL));
                GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t34 + 8), t33);
                gm_t88rcucg1b7uk t35 = gm_f_intern_ia19mhl_s8bq5vr((void *)NULL, cx, NULL, t30, &t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tkn42u7na3t81 t36;
                GM_ST(uint8_t, (uint8_t *)&t36 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t36 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t36), t35);
                ((uint8_t *)&t36)[4] = 1;
                gm_l9 = t36;
            } else {
                void * t37 = gm_l0;
                void * t38 = (void *)(((uint8_t *)t37) + 8);
                gm_t88rcucg1b7uk t39 = gm_f_usize_ty_qnrd30f_s8bq5vr((void *)NULL, cx, NULL, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tkn42u7na3t81 t40;
                GM_ST(uint8_t, (uint8_t *)&t40 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t40 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t40), t39);
                ((uint8_t *)&t40)[4] = 1;
                gm_l9 = t40;
            }
            gm_tkn42u7na3t81 t41 = gm_l9;
            F.ret = t41;
            goto gm_fret;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 464, 5);
    }
gm_lb1:;
    {
        void * t42 = gm_l0;
        gm_t88rcucg1b7uk t43 = gm_l1;
        gm_f_struct_fields_chqu3it((void *)&gm_l11, t42, GM_CONV(gm_csguankko4lmhd, t43));
    }
    uint8_t t44 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
    if (t44) {
        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l11), 24);
    } else {
        void * t45 = gm_l0;
        gm_t88rcucg1b7uk t46 = gm_l1;
        gm_f_c_union_fields_btdvc8b((void *)&gm_l10, t45, GM_CONV(gm_csguankko4lmhd, t46));
    }
    {
        memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l10), 24);
    }
    uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
    if (t47) {
        gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
        gm_l6 = t48;
    } else {
        gm_tkn42u7na3t81 t49;
        memset(&t49, 0, sizeof t49);
        F.ret = t49;
        goto gm_fret;
    }
    uint32_t t50 = gm_l2;
    uint64_t t51 = (uint64_t)t50;
    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint8_t t53 = (t51 < t52);
    if (t53) {
        void * t54 = GM_LD(void *, ((uint8_t *)&gm_l6));
        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint32_t t56 = gm_l2;
        if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_srch081ittgol24, 470, 33);
        gm_t88rcucg1b7uk t57 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t54) + (uintptr_t)t56 * 40) + 16));
        gm_tkn42u7na3t81 t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t58), t57);
        ((uint8_t *)&t58)[4] = 1;
        gm_l13 = t58;
    } else {
        gm_tkn42u7na3t81 t59;
        memset(&t59, 0, sizeof t59);
        gm_l13 = t59;
    }
    gm_tkn42u7na3t81 t60 = gm_l13;
    F.ret = t60;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_field_type_ph14klv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2) {
    struct gm_fr_field_type_ph14klv F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* i */
    gm_b16_8 gm_l3; /* elems */
    uint8_t gm_l4; /* is_const */
    gm_t88rcucg1b7uk gm_l5; /* elem */
    gm_b16_8 gm_l6; /* fields */
    GM_STACK_CHECK(&F, 592u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l7;
    gm_tkn42u7na3t81 gm_l8;
    gm_tkn42u7na3t81 gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    gm_th2lqbo77pvsc gm_l11;
    gm_th2lqbo77pvsc gm_l12;
    gm_tkn42u7na3t81 gm_l13;
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 8);
        gm_t88rcucg1b7uk t8 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l7, t7, GM_CONV(gm_csguankko4lmhd, t8));
    }
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)12ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
            gm_l3 = t11;
            uint32_t t12 = gm_l2;
            uint64_t t13 = (uint64_t)t12;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t15 = (t13 < t14);
            if (t15) {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint32_t t18 = gm_l2;
                if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srch081ittgol24, 465, 63);
                gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
                gm_tkn42u7na3t81 t20;
                GM_ST(uint8_t, (uint8_t *)&t20 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t20 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t20), t19);
                ((uint8_t *)&t20)[4] = 1;
                gm_l8 = t20;
            } else {
                gm_tkn42u7na3t81 t21;
                memset(&t21, 0, sizeof t21);
                gm_l8 = t21;
            }
            gm_tkn42u7na3t81 t22 = gm_l8;
            F.ret = t22;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)10ULL));
            if (!t24) {
                goto gm_lb3;
            }
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 8));
            gm_l4 = t25;
            gm_t88rcucg1b7uk t26 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l7) + 8) + 4));
            gm_l5 = t26;
            uint32_t t27 = gm_l2;
            uint8_t t28 = ((t27 == ((uint32_t)0ULL)));
            if (t28) {
                void * t29 = gm_l0;
                void * t30 = (void *)(((uint8_t *)t29) + 8);
                uint8_t t31 = gm_l4;
                gm_t88rcucg1b7uk t32 = gm_l5;
                gm_tbngattl1fo51 t33;
                GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t33 + 0), t31);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t33 + 4), t32);
                gm_tlehlk3mrhb8h t34;
                memset(&t34, 0, sizeof t34);
                GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)9ULL));
                GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t34 + 8), t33);
                gm_t88rcucg1b7uk t35 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t30, &t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tkn42u7na3t81 t36;
                GM_ST(uint8_t, (uint8_t *)&t36 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t36 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t36), t35);
                ((uint8_t *)&t36)[4] = 1;
                gm_l9 = t36;
            } else {
                void * t37 = gm_l0;
                void * t38 = (void *)(((uint8_t *)t37) + 8);
                gm_t88rcucg1b7uk t39 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tkn42u7na3t81 t40;
                GM_ST(uint8_t, (uint8_t *)&t40 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t40 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t40), t39);
                ((uint8_t *)&t40)[4] = 1;
                gm_l9 = t40;
            }
            gm_tkn42u7na3t81 t41 = gm_l9;
            F.ret = t41;
            goto gm_fret;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 464, 5);
    }
gm_lb1:;
    {
        void * t42 = gm_l0;
        gm_t88rcucg1b7uk t43 = gm_l1;
        gm_f_struct_fields_chqu3it((void *)&gm_l11, t42, GM_CONV(gm_csguankko4lmhd, t43));
    }
    uint8_t t44 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
    if (t44) {
        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l11), 24);
    } else {
        void * t45 = gm_l0;
        gm_t88rcucg1b7uk t46 = gm_l1;
        gm_f_c_union_fields_btdvc8b((void *)&gm_l10, t45, GM_CONV(gm_csguankko4lmhd, t46));
    }
    {
        memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l10), 24);
    }
    uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
    if (t47) {
        gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
        gm_l6 = t48;
    } else {
        gm_tkn42u7na3t81 t49;
        memset(&t49, 0, sizeof t49);
        F.ret = t49;
        goto gm_fret;
    }
    uint32_t t50 = gm_l2;
    uint64_t t51 = (uint64_t)t50;
    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint8_t t53 = (t51 < t52);
    if (t53) {
        void * t54 = GM_LD(void *, ((uint8_t *)&gm_l6));
        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint32_t t56 = gm_l2;
        if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_srch081ittgol24, 470, 33);
        gm_t88rcucg1b7uk t57 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t54) + (uintptr_t)t56 * 40) + 16));
        gm_tkn42u7na3t81 t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t58), t57);
        ((uint8_t *)&t58)[4] = 1;
        gm_l13 = t58;
    } else {
        gm_tkn42u7na3t81 t59;
        memset(&t59, 0, sizeof t59);
        gm_l13 = t59;
    }
    gm_tkn42u7na3t81 t60 = gm_l13;
    F.ret = t60;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_for_each_place_ufnhgjt(void * a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_for_each_place_ufnhgjt F;
    void * gm_l0; /* op */
    gm_closure gm_l1; /* f */
    GM_STACK_CHECK(&F, 182u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t14 = gm_l0;
    {
        {
            {
                {
                    uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t14) + 0));
                    uint8_t t16 = (uint8_t)(t15 == ((uint8_t)1ULL));
                    if (!t16) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&F.l2), ((((uint8_t *)t14) + 16) + 8), 56);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + 0));
                    uint8_t t18 = (uint8_t)(t17 == ((uint8_t)2ULL));
                    if (!t18) {
                        goto gm_lb5;
                    }
                    memmove(((uint8_t *)&F.l2), ((((uint8_t *)t14) + 16) + 8), 56);
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t14) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)23ULL));
                    if (!t20) {
                        goto gm_lb6;
                    }
                    memmove(((uint8_t *)&F.l2), ((((uint8_t *)t14) + 16) + 8), 56);
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t14) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)24ULL));
                    if (!t22) {
                        goto gm_lb7;
                    }
                    memmove(((uint8_t *)&F.l2), ((((uint8_t *)t14) + 16) + 8), 56);
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t14) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)25ULL));
                    if (!t24) {
                        goto gm_lb8;
                    }
                    memmove(((uint8_t *)&F.l2), (((uint8_t *)t14) + 16), 56);
                    goto gm_lb3;
                }
gm_lb8:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_closure t25 = gm_l1;
            void * t26 = (void *)((uint8_t *)&F.l2);
            gm_closure t27 = t25;
            gm_node *ccx28 = t27.cx;
            void * t29 = t27.code;
            gm_b0_1 t30;
            if (GM_PTR_TAGGED(t29)) {
                ((void (*)(void *))GM_PTR_UNTAG(t29))(t26);
            } else {
                t30 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t29)(t27.env, ccx28, NULL, t26);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)t14) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)26ULL));
            if (!t32) {
                goto gm_lb9;
            }
            memmove(((uint8_t *)&F.l7), (((uint8_t *)t14) + 16), 192);
            {
                {
                    uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                    uint8_t t34 = (uint8_t)(t33 == ((uint8_t)2ULL));
                    if (!t34) {
                        goto gm_lb11;
                    }
                    memmove(((uint8_t *)&F.l8), ((((uint8_t *)&F.l7) + 16) + 48), 56);
                    gm_closure t35 = gm_l1;
                    void * t36 = (void *)((uint8_t *)&F.l8);
                    gm_closure t37 = t35;
                    gm_node *ccx38 = t37.cx;
                    void * t39 = t37.code;
                    gm_b0_1 t40;
                    if (GM_PTR_TAGGED(t39)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t39))(t36);
                    } else {
                        t40 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t39)(t37.env, ccx38, NULL, t36);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb10;
                }
gm_lb11:;
            }
gm_lb10:;
            goto gm_lb1;
        }
gm_lb9:;
        {
            goto gm_lb1;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 392, 5);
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
__attribute__((aligned(4))) void gm_f_for_each_value_j9v56m8(void * a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_for_each_value_j9v56m8 F;
    void * gm_l0; /* op */
    gm_closure gm_l2; /* place */
    gm_b16_8 gm_l26; /* args */
    gm_b16_8 gm_l27; /* args */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    gm_b16_8 gm_l32; /* args */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    gm_b16_8 gm_l55; /* args */
    gm_b16_8 gm_l58; /* <tmp> */
    uint64_t gm_l59; /* <tmp> */
    GM_STACK_CHECK(&F, 2104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    {
        gm_closure t87 = ((gm_closure){(void *)gm_f_place_ao9jtnb, (void *)&F.h, cx});
        gm_l2 = t87;
        void * t88 = gm_l0;
        {
            {
                {
                    {
                        {
                            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)0ULL));
                            if (!t90) {
                                goto gm_lb4;
                            }
                            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t88) + 16) + 16), 48);
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t92 = (uint8_t)(t91 == ((uint8_t)4ULL));
                            if (!t92) {
                                goto gm_lb5;
                            }
                            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t88) + 16) + 16), 48);
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t94 = (uint8_t)(t93 == ((uint8_t)6ULL));
                            if (!t94) {
                                goto gm_lb6;
                            }
                            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t88) + 16) + 16), 48);
                            goto gm_lb3;
                        }
gm_lb6:;
                        {
                            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)11ULL));
                            if (!t96) {
                                goto gm_lb7;
                            }
                            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t88) + 16) + 16), 48);
                            goto gm_lb3;
                        }
gm_lb7:;
                        {
                            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t98 = (uint8_t)(t97 == ((uint8_t)34ULL));
                            if (!t98) {
                                goto gm_lb8;
                            }
                            memmove(((uint8_t *)&F.l3), (((uint8_t *)t88) + 16), 48);
                            goto gm_lb3;
                        }
gm_lb8:;
                        {
                            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t100 = (uint8_t)(t99 == ((uint8_t)21ULL));
                            if (!t100) {
                                goto gm_lb9;
                            }
                            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t88) + 16) + 16), 48);
                            goto gm_lb3;
                        }
gm_lb9:;
                        {
                            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)41ULL));
                            if (!t102) {
                                goto gm_lb10;
                            }
                            memmove(((uint8_t *)&F.l3), (((uint8_t *)t88) + 16), 48);
                            goto gm_lb3;
                        }
gm_lb10:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    gm_closure t103 = F.l1;
                    gm_closure t104 = t103;
                    gm_node *ccx105 = t104.cx;
                    void * t106 = t104.code;
                    gm_b0_1 t107;
                    if (GM_PTR_TAGGED(t106)) {
                        ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t106))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)));
                    } else {
                        t107 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t106)(t104.env, ccx105, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)));
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    {
                        {
                            uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t109 = (uint8_t)(t108 == ((uint8_t)1ULL));
                            if (!t109) {
                                goto gm_lb13;
                            }
                            memmove(((uint8_t *)&F.l10), ((((uint8_t *)t88) + 16) + 8), 56);
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t111 = (uint8_t)(t110 == ((uint8_t)2ULL));
                            if (!t111) {
                                goto gm_lb14;
                            }
                            memmove(((uint8_t *)&F.l10), ((((uint8_t *)t88) + 16) + 8), 56);
                            goto gm_lb12;
                        }
gm_lb14:;
                        {
                            uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)23ULL));
                            if (!t113) {
                                goto gm_lb15;
                            }
                            memmove(((uint8_t *)&F.l10), ((((uint8_t *)t88) + 16) + 8), 56);
                            goto gm_lb12;
                        }
gm_lb15:;
                        {
                            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)24ULL));
                            if (!t115) {
                                goto gm_lb16;
                            }
                            memmove(((uint8_t *)&F.l10), ((((uint8_t *)t88) + 16) + 8), 56);
                            goto gm_lb12;
                        }
gm_lb16:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_closure t116 = gm_l2;
                    void * t117 = (void *)((uint8_t *)&F.l10);
                    gm_closure t118 = t116;
                    gm_node *ccx119 = t118.cx;
                    void * t120 = t118.code;
                    gm_b0_1 t121;
                    if (GM_PTR_TAGGED(t120)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t120))(t117);
                    } else {
                        t121 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t120)(t118.env, ccx119, NULL, t117);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb11:;
            }
            {
                {
                    uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                    uint8_t t123 = (uint8_t)(t122 == ((uint8_t)25ULL));
                    if (!t123) {
                        goto gm_lb17;
                    }
                    {
                        memmove(((uint8_t *)&F.l14), (((uint8_t *)t88) + 16), 56);
                    }
                    {
                        memmove(((uint8_t *)&F.l15), ((((uint8_t *)t88) + 16) + 64), 48);
                    }
                    gm_closure t124 = gm_l2;
                    void * t125 = (void *)((uint8_t *)&F.l14);
                    gm_closure t126 = t124;
                    gm_node *ccx127 = t126.cx;
                    void * t128 = t126.code;
                    gm_b0_1 t129;
                    if (GM_PTR_TAGGED(t128)) {
                        ((void (*)(void *))GM_PTR_UNTAG(t128))(t125);
                    } else {
                        t129 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t128)(t126.env, ccx127, NULL, t125);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        gm_closure t130 = F.l1;
                        gm_closure t131 = t130;
                        gm_node *ccx132 = t131.cx;
                        void * t133 = t131.code;
                        gm_b0_1 t134;
                        if (GM_PTR_TAGGED(t133)) {
                            ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t133))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l15)));
                        } else {
                            t134 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t133)(t131.env, ccx132, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l15)));
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb17:;
                {
                    {
                        {
                            uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t136 = (uint8_t)(t135 == ((uint8_t)3ULL));
                            if (!t136) {
                                goto gm_lb20;
                            }
                            {
                                memmove(((uint8_t *)&F.l16), ((((uint8_t *)t88) + 16) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l17), ((((uint8_t *)t88) + 16) + 64), 48);
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        {
                            uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t138 = (uint8_t)(t137 == ((uint8_t)5ULL));
                            if (!t138) {
                                goto gm_lb21;
                            }
                            {
                                memmove(((uint8_t *)&F.l16), ((((uint8_t *)t88) + 16) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l17), ((((uint8_t *)t88) + 16) + 64), 48);
                            }
                            goto gm_lb19;
                        }
gm_lb21:;
                        {
                            uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t140 = (uint8_t)(t139 == ((uint8_t)20ULL));
                            if (!t140) {
                                goto gm_lb22;
                            }
                            {
                                memmove(((uint8_t *)&F.l16), ((((uint8_t *)t88) + 16) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l17), ((((uint8_t *)t88) + 16) + 64), 48);
                            }
                            goto gm_lb19;
                        }
gm_lb22:;
                        {
                            uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t142 = (uint8_t)(t141 == ((uint8_t)22ULL));
                            if (!t142) {
                                goto gm_lb23;
                            }
                            {
                                memmove(((uint8_t *)&F.l16), ((((uint8_t *)t88) + 16) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l17), ((((uint8_t *)t88) + 16) + 80), 48);
                            }
                            goto gm_lb19;
                        }
gm_lb23:;
                        {
                            uint8_t t143 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t144 = (uint8_t)(t143 == ((uint8_t)40ULL));
                            if (!t144) {
                                goto gm_lb24;
                            }
                            {
                                memmove(((uint8_t *)&F.l16), (((uint8_t *)t88) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l17), ((((uint8_t *)t88) + 16) + 48), 48);
                            }
                            goto gm_lb19;
                        }
gm_lb24:;
                        goto gm_lb18;
                    }
gm_lb19:;
                    {
                        gm_closure t145 = F.l1;
                        gm_closure t146 = t145;
                        gm_node *ccx147 = t146.cx;
                        void * t148 = t146.code;
                        gm_b0_1 t149;
                        if (GM_PTR_TAGGED(t148)) {
                            ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t148))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l16)));
                        } else {
                            t149 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t148)(t146.env, ccx147, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l16)));
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_closure t150 = F.l1;
                        gm_closure t151 = t150;
                        gm_node *ccx152 = t151.cx;
                        void * t153 = t151.code;
                        gm_b0_1 t154;
                        if (GM_PTR_TAGGED(t153)) {
                            ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t153))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l17)));
                        } else {
                            t154 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t153)(t151.env, ccx152, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l17)));
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb18:;
            }
            {
                {
                    {
                        {
                            uint8_t t155 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t156 = (uint8_t)(t155 == ((uint8_t)7ULL));
                            if (!t156) {
                                goto gm_lb27;
                            }
                            gm_b16_8 t157 = GM_LD(gm_b16_8, ((((uint8_t *)t88) + 16) + 24));
                            gm_l26 = t157;
                            goto gm_lb26;
                        }
gm_lb27:;
                        {
                            uint8_t t158 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t159 = (uint8_t)(t158 == ((uint8_t)9ULL));
                            if (!t159) {
                                goto gm_lb28;
                            }
                            gm_b16_8 t160 = GM_LD(gm_b16_8, ((((uint8_t *)t88) + 16) + 8));
                            gm_l26 = t160;
                            goto gm_lb26;
                        }
gm_lb28:;
                        goto gm_lb25;
                    }
gm_lb26:;
                    gm_b16_8 t161 = gm_l26;
                    gm_l28 = t161;
                    gm_l29 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t163 = gm_l29;
                            uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                            uint8_t t165 = (t163 < t164);
                            if (!t165) {
                                goto gm_lb29;
                            }
                            {
                                void * t166 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                uint64_t t168 = gm_l29;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l30), (((uint8_t *)t166) + (uintptr_t)t168 * 48), 48);
                                        }
                                        {
                                            gm_closure t169 = F.l1;
                                            gm_closure t170 = t169;
                                            gm_node *ccx171 = t170.cx;
                                            void * t172 = t170.code;
                                            gm_b0_1 t173;
                                            if (GM_PTR_TAGGED(t172)) {
                                                ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t172))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l30)));
                                            } else {
                                                t173 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t172)(t170.env, ccx171, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l30)));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll162;
                                            }
                                        }
                                        goto gm_lb32;
                                    }
gm_lb33:;
                                    gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 347, 56);
                                }
gm_lb32:;
                            }
gm_lb31:;
                            uint64_t t174 = gm_l29;
                            uint64_t t175 = (uint64_t)((uint64_t)t174 + (uint64_t)((uint64_t)1ULL));
                            gm_l29 = t175;
                        }
                    }
                    goto gm_ls176;
gm_ll162:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb29; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb31; }
                    }
                    goto gm_lad;
gm_ls176:;
gm_lb29:;
                    goto gm_lb1;
                }
gm_lb25:;
                {
                    uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                    uint8_t t178 = (uint8_t)(t177 == ((uint8_t)8ULL));
                    if (!t178) {
                        goto gm_lb34;
                    }
                    memmove(((uint8_t *)&F.l31), ((((uint8_t *)t88) + 16) + 16), 64);
                    gm_b16_8 t179 = GM_LD(gm_b16_8, ((((uint8_t *)t88) + 16) + 80));
                    gm_l32 = t179;
                    {
                        {
                            uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)&F.l31) + 0));
                            uint8_t t181 = (uint8_t)(t180 == ((uint8_t)1ULL));
                            if (!t181) {
                                goto gm_lb36;
                            }
                            {
                                memmove(((uint8_t *)&F.l33), (((uint8_t *)&F.l31) + 16), 48);
                            }
                            {
                                gm_closure t182 = F.l1;
                                gm_closure t183 = t182;
                                gm_node *ccx184 = t183.cx;
                                void * t185 = t183.code;
                                gm_b0_1 t186;
                                if (GM_PTR_TAGGED(t185)) {
                                    ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t185))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l33)));
                                } else {
                                    t186 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t185)(t183.env, ccx184, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l33)));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb35;
                        }
gm_lb36:;
                    }
gm_lb35:;
                    gm_b16_8 t187 = gm_l32;
                    gm_l34 = t187;
                    gm_l35 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t189 = gm_l35;
                            uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                            uint8_t t191 = (t189 < t190);
                            if (!t191) {
                                goto gm_lb37;
                            }
                            {
                                void * t192 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                uint64_t t194 = gm_l35;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l36), (((uint8_t *)t192) + (uintptr_t)t194 * 48), 48);
                                        }
                                        {
                                            gm_closure t195 = F.l1;
                                            gm_closure t196 = t195;
                                            gm_node *ccx197 = t196.cx;
                                            void * t198 = t196.code;
                                            gm_b0_1 t199;
                                            if (GM_PTR_TAGGED(t198)) {
                                                ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t198))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l36)));
                                            } else {
                                                t199 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t198)(t196.env, ccx197, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l36)));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll188;
                                            }
                                        }
                                        goto gm_lb40;
                                    }
gm_lb41:;
                                    gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 350, 13);
                                }
gm_lb40:;
                            }
gm_lb39:;
                            uint64_t t200 = gm_l35;
                            uint64_t t201 = (uint64_t)((uint64_t)t200 + (uint64_t)((uint64_t)1ULL));
                            gm_l35 = t201;
                        }
                    }
                    goto gm_ls202;
gm_ll188:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb37; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb39; }
                    }
                    goto gm_lad;
gm_ls202:;
gm_lb37:;
                    goto gm_lb1;
                }
gm_lb34:;
            }
            {
                {
                    {
                        {
                            uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t204 = (uint8_t)(t203 == ((uint8_t)14ULL));
                            if (!t204) {
                                goto gm_lb44;
                            }
                            memmove(((uint8_t *)&F.l37), ((((uint8_t *)t88) + 16) + 16), 64);
                            goto gm_lb43;
                        }
gm_lb44:;
                        {
                            uint8_t t205 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t206 = (uint8_t)(t205 == ((uint8_t)15ULL));
                            if (!t206) {
                                goto gm_lb45;
                            }
                            memmove(((uint8_t *)&F.l37), ((((uint8_t *)t88) + 16) + 16), 64);
                            goto gm_lb43;
                        }
gm_lb45:;
                        {
                            uint8_t t207 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t208 = (uint8_t)(t207 == ((uint8_t)35ULL));
                            if (!t208) {
                                goto gm_lb46;
                            }
                            memmove(((uint8_t *)&F.l37), (((uint8_t *)t88) + 16), 64);
                            goto gm_lb43;
                        }
gm_lb46:;
                        {
                            uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t210 = (uint8_t)(t209 == ((uint8_t)39ULL));
                            if (!t210) {
                                goto gm_lb47;
                            }
                            memmove(((uint8_t *)&F.l37), ((((uint8_t *)t88) + 16) + 16), 64);
                            goto gm_lb43;
                        }
gm_lb47:;
                        goto gm_lb42;
                    }
gm_lb43:;
                    {
                        {
                            uint8_t t211 = (uint8_t)((((uint8_t *)&F.l37))[48] != 0);
                            if (!t211) {
                                goto gm_lb49;
                            }
                            {
                                memmove(((uint8_t *)&F.l41), ((uint8_t *)&F.l37), 48);
                            }
                            {
                                gm_closure t212 = F.l1;
                                gm_closure t213 = t212;
                                gm_node *ccx214 = t213.cx;
                                void * t215 = t213.code;
                                gm_b0_1 t216;
                                if (GM_PTR_TAGGED(t215)) {
                                    ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t215))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l41)));
                                } else {
                                    t216 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t215)(t213.env, ccx214, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l41)));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb48;
                        }
gm_lb49:;
                    }
gm_lb48:;
                    goto gm_lb1;
                }
gm_lb42:;
                {
                    uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)26ULL));
                    if (!t218) {
                        goto gm_lb50;
                    }
                    memmove(((uint8_t *)&F.l42), (((uint8_t *)t88) + 16), 192);
                    {
                        {
                            uint8_t t219 = GM_LD(uint8_t, (((uint8_t *)&F.l42) + 0));
                            uint8_t t220 = (uint8_t)(t219 == ((uint8_t)0ULL));
                            if (!t220) {
                                goto gm_lb52;
                            }
                            {
                                memmove(((uint8_t *)&F.l43), (((uint8_t *)&F.l42) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l44), ((((uint8_t *)&F.l42) + 16) + 48), 48);
                            }
                            {
                                gm_closure t221 = F.l1;
                                gm_closure t222 = t221;
                                gm_node *ccx223 = t222.cx;
                                void * t224 = t222.code;
                                gm_b0_1 t225;
                                if (GM_PTR_TAGGED(t224)) {
                                    ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t224))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l43)));
                                } else {
                                    t225 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t224)(t222.env, ccx223, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l43)));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                gm_closure t226 = F.l1;
                                gm_closure t227 = t226;
                                gm_node *ccx228 = t227.cx;
                                void * t229 = t227.code;
                                gm_b0_1 t230;
                                if (GM_PTR_TAGGED(t229)) {
                                    ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t229))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l44)));
                                } else {
                                    t230 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t229)(t227.env, ccx228, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l44)));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb51;
                        }
gm_lb52:;
                        {
                            uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)&F.l42) + 0));
                            uint8_t t232 = (uint8_t)(t231 == ((uint8_t)1ULL));
                            if (!t232) {
                                goto gm_lb53;
                            }
                            {
                                memmove(((uint8_t *)&F.l45), (((uint8_t *)&F.l42) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l46), ((((uint8_t *)&F.l42) + 16) + 48), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l47), ((((uint8_t *)&F.l42) + 16) + 96), 64);
                            }
                            {
                                gm_closure t233 = F.l1;
                                gm_closure t234 = t233;
                                gm_node *ccx235 = t234.cx;
                                void * t236 = t234.code;
                                gm_b0_1 t237;
                                if (GM_PTR_TAGGED(t236)) {
                                    ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t236))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l45)));
                                } else {
                                    t237 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t236)(t234.env, ccx235, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l45)));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                gm_closure t238 = F.l1;
                                gm_closure t239 = t238;
                                gm_node *ccx240 = t239.cx;
                                void * t241 = t239.code;
                                gm_b0_1 t242;
                                if (GM_PTR_TAGGED(t241)) {
                                    ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t241))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l46)));
                                } else {
                                    t242 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t241)(t239.env, ccx240, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l46)));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                {
                                    uint8_t t243 = (uint8_t)((((uint8_t *)&F.l47))[48] != 0);
                                    if (!t243) {
                                        goto gm_lb55;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l48), ((uint8_t *)&F.l47), 48);
                                    }
                                    {
                                        gm_closure t244 = F.l1;
                                        gm_closure t245 = t244;
                                        gm_node *ccx246 = t245.cx;
                                        void * t247 = t245.code;
                                        gm_b0_1 t248;
                                        if (GM_PTR_TAGGED(t247)) {
                                            ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t247))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l48)));
                                        } else {
                                            t248 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t247)(t245.env, ccx246, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l48)));
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb54;
                                }
gm_lb55:;
                            }
gm_lb54:;
                            goto gm_lb51;
                        }
gm_lb53:;
                        {
                            uint8_t t249 = GM_LD(uint8_t, (((uint8_t *)&F.l42) + 0));
                            uint8_t t250 = (uint8_t)(t249 == ((uint8_t)2ULL));
                            if (!t250) {
                                goto gm_lb56;
                            }
                            {
                                memmove(((uint8_t *)&F.l49), (((uint8_t *)&F.l42) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l50), ((((uint8_t *)&F.l42) + 16) + 48), 56);
                            }
                            {
                                gm_closure t251 = F.l1;
                                gm_closure t252 = t251;
                                gm_node *ccx253 = t252.cx;
                                void * t254 = t252.code;
                                gm_b0_1 t255;
                                if (GM_PTR_TAGGED(t254)) {
                                    ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t254))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l49)));
                                } else {
                                    t255 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t254)(t252.env, ccx253, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l49)));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            gm_closure t256 = gm_l2;
                            void * t257 = (void *)((uint8_t *)&F.l50);
                            gm_closure t258 = t256;
                            gm_node *ccx259 = t258.cx;
                            void * t260 = t258.code;
                            gm_b0_1 t261;
                            if (GM_PTR_TAGGED(t260)) {
                                ((void (*)(void *))GM_PTR_UNTAG(t260))(t257);
                            } else {
                                t261 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t260)(t258.env, ccx259, NULL, t257);
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb51;
                        }
gm_lb56:;
                        gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 353, 22);
                    }
gm_lb51:;
                    goto gm_lb1;
                }
gm_lb50:;
            }
            {
                {
                    uint8_t t262 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                    uint8_t t263 = (uint8_t)(t262 == ((uint8_t)12ULL));
                    if (!t263) {
                        goto gm_lb57;
                    }
                    {
                        memmove(((uint8_t *)&F.l51), ((((uint8_t *)t88) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l52), ((((uint8_t *)t88) + 16) + 64), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l53), ((((uint8_t *)t88) + 16) + 112), 48);
                    }
                    {
                        gm_closure t264 = F.l1;
                        gm_closure t265 = t264;
                        gm_node *ccx266 = t265.cx;
                        void * t267 = t265.code;
                        gm_b0_1 t268;
                        if (GM_PTR_TAGGED(t267)) {
                            ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t267))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l51)));
                        } else {
                            t268 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t267)(t265.env, ccx266, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l51)));
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_closure t269 = F.l1;
                        gm_closure t270 = t269;
                        gm_node *ccx271 = t270.cx;
                        void * t272 = t270.code;
                        gm_b0_1 t273;
                        if (GM_PTR_TAGGED(t272)) {
                            ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t272))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l52)));
                        } else {
                            t273 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t272)(t270.env, ccx271, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l52)));
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_closure t274 = F.l1;
                        gm_closure t275 = t274;
                        gm_node *ccx276 = t275.cx;
                        void * t277 = t275.code;
                        gm_b0_1 t278;
                        if (GM_PTR_TAGGED(t277)) {
                            ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t277))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l53)));
                        } else {
                            t278 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t277)(t275.env, ccx276, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l53)));
                        }
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb57:;
                {
                    uint8_t t279 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                    uint8_t t280 = (uint8_t)(t279 == ((uint8_t)13ULL));
                    if (!t280) {
                        goto gm_lb58;
                    }
                    {
                        memmove(((uint8_t *)&F.l54), (((uint8_t *)t88) + 16), 64);
                    }
                    gm_b16_8 t281 = GM_LD(gm_b16_8, ((((uint8_t *)t88) + 16) + 96));
                    gm_l55 = t281;
                    {
                        memmove(((uint8_t *)&F.l56), ((((uint8_t *)t88) + 16) + 112), 64);
                    }
                    {
                        {
                            uint8_t t282 = GM_LD(uint8_t, (((uint8_t *)&F.l54) + 0));
                            uint8_t t283 = (uint8_t)(t282 == ((uint8_t)1ULL));
                            if (!t283) {
                                goto gm_lb60;
                            }
                            {
                                memmove(((uint8_t *)&F.l57), (((uint8_t *)&F.l54) + 16), 48);
                            }
                            {
                                gm_closure t284 = F.l1;
                                gm_closure t285 = t284;
                                gm_node *ccx286 = t285.cx;
                                void * t287 = t285.code;
                                gm_b0_1 t288;
                                if (GM_PTR_TAGGED(t287)) {
                                    ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t287))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l57)));
                                } else {
                                    t288 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t287)(t285.env, ccx286, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l57)));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb59;
                        }
gm_lb60:;
                    }
gm_lb59:;
                    gm_b16_8 t289 = gm_l55;
                    gm_l58 = t289;
                    gm_l59 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t291 = gm_l59;
                            uint64_t t292 = GM_LD(uint64_t, (((uint8_t *)&gm_l58) + 8));
                            uint8_t t293 = (t291 < t292);
                            if (!t293) {
                                goto gm_lb61;
                            }
                            {
                                void * t294 = GM_LD(void *, ((uint8_t *)&gm_l58));
                                uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&gm_l58) + 8));
                                uint64_t t296 = gm_l59;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l60), (((uint8_t *)t294) + (uintptr_t)t296 * 48), 48);
                                        }
                                        {
                                            gm_closure t297 = F.l1;
                                            gm_closure t298 = t297;
                                            gm_node *ccx299 = t298.cx;
                                            void * t300 = t298.code;
                                            gm_b0_1 t301;
                                            if (GM_PTR_TAGGED(t300)) {
                                                ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t300))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l60)));
                                            } else {
                                                t301 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t300)(t298.env, ccx299, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l60)));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll290;
                                            }
                                        }
                                        goto gm_lb64;
                                    }
gm_lb65:;
                                    gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 375, 13);
                                }
gm_lb64:;
                            }
gm_lb63:;
                            uint64_t t302 = gm_l59;
                            uint64_t t303 = (uint64_t)((uint64_t)t302 + (uint64_t)((uint64_t)1ULL));
                            gm_l59 = t303;
                        }
                    }
                    goto gm_ls304;
gm_ll290:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb61; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb63; }
                    }
                    goto gm_lad;
gm_ls304:;
gm_lb61:;
                    {
                        {
                            uint8_t t305 = (uint8_t)((((uint8_t *)&F.l56))[48] != 0);
                            if (!t305) {
                                goto gm_lb67;
                            }
                            {
                                memmove(((uint8_t *)&F.l61), ((uint8_t *)&F.l56), 48);
                            }
                            {
                                gm_closure t306 = F.l1;
                                gm_closure t307 = t306;
                                gm_node *ccx308 = t307.cx;
                                void * t309 = t307.code;
                                gm_b0_1 t310;
                                if (GM_PTR_TAGGED(t309)) {
                                    ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t309))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l61)));
                                } else {
                                    t310 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t309)(t307.env, ccx308, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l61)));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb66;
                        }
gm_lb67:;
                    }
gm_lb66:;
                    goto gm_lb1;
                }
gm_lb58:;
            }
            {
                {
                    {
                        {
                            uint8_t t311 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t312 = (uint8_t)(t311 == ((uint8_t)29ULL));
                            if (!t312) {
                                goto gm_lb70;
                            }
                            memmove(((uint8_t *)&F.l62), (((uint8_t *)t88) + 16), 48);
                            goto gm_lb69;
                        }
gm_lb70:;
                        {
                            uint8_t t313 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                            uint8_t t314 = (uint8_t)(t313 == ((uint8_t)31ULL));
                            if (!t314) {
                                goto gm_lb71;
                            }
                            memmove(((uint8_t *)&F.l62), (((uint8_t *)t88) + 16), 48);
                            goto gm_lb69;
                        }
gm_lb71:;
                        goto gm_lb68;
                    }
gm_lb69:;
                    gm_closure t315 = F.l1;
                    gm_closure t316 = t315;
                    gm_node *ccx317 = t316.cx;
                    void * t318 = t316.code;
                    gm_b0_1 t319;
                    if (GM_PTR_TAGGED(t318)) {
                        ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t318))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l62)));
                    } else {
                        t319 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t318)(t316.env, ccx317, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l62)));
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb68:;
                {
                    uint8_t t320 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                    uint8_t t321 = (uint8_t)(t320 == ((uint8_t)32ULL));
                    if (!t321) {
                        goto gm_lb72;
                    }
                    memmove(((uint8_t *)&F.l64), (((uint8_t *)t88) + 16), 64);
                    {
                        {
                            uint8_t t322 = (uint8_t)((((uint8_t *)&F.l64))[48] != 0);
                            if (!t322) {
                                goto gm_lb74;
                            }
                            {
                                memmove(((uint8_t *)&F.l65), ((uint8_t *)&F.l64), 48);
                            }
                            {
                                gm_closure t323 = F.l1;
                                gm_closure t324 = t323;
                                gm_node *ccx325 = t324.cx;
                                void * t326 = t324.code;
                                gm_b0_1 t327;
                                if (GM_PTR_TAGGED(t326)) {
                                    ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t326))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l65)));
                                } else {
                                    t327 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t326)(t324.env, ccx325, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l65)));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb73;
                        }
gm_lb74:;
                    }
gm_lb73:;
                    goto gm_lb1;
                }
gm_lb72:;
                {
                    uint8_t t328 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                    uint8_t t329 = (uint8_t)(t328 == ((uint8_t)37ULL));
                    if (!t329) {
                        goto gm_lb75;
                    }
                    memmove(((uint8_t *)&F.l66), ((((uint8_t *)t88) + 16) + 32), 64);
                    {
                        {
                            uint8_t t330 = (uint8_t)((((uint8_t *)&F.l66))[48] != 0);
                            if (!t330) {
                                goto gm_lb77;
                            }
                            {
                                memmove(((uint8_t *)&F.l67), ((uint8_t *)&F.l66), 48);
                            }
                            {
                                gm_closure t331 = F.l1;
                                gm_closure t332 = t331;
                                gm_node *ccx333 = t332.cx;
                                void * t334 = t332.code;
                                gm_b0_1 t335;
                                if (GM_PTR_TAGGED(t334)) {
                                    ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t334))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l67)));
                                } else {
                                    t335 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t334)(t332.env, ccx333, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l67)));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb76;
                        }
gm_lb77:;
                    }
gm_lb76:;
                    goto gm_lb1;
                }
gm_lb75:;
                {
                    uint8_t t336 = GM_LD(uint8_t, (((uint8_t *)t88) + 0));
                    uint8_t t337 = (uint8_t)(t336 == ((uint8_t)38ULL));
                    if (!t337) {
                        goto gm_lb78;
                    }
                    memmove(((uint8_t *)&F.l68), (((uint8_t *)t88) + 16), 80);
                    {
                        {
                            {
                                {
                                    uint8_t t338 = GM_LD(uint8_t, (((uint8_t *)&F.l68) + 0));
                                    uint8_t t339 = (uint8_t)(t338 == ((uint8_t)1ULL));
                                    if (!t339) {
                                        goto gm_lb82;
                                    }
                                    memmove(((uint8_t *)&F.l69), ((((uint8_t *)&F.l68) + 16) + 16), 48);
                                    goto gm_lb81;
                                }
gm_lb82:;
                                {
                                    uint8_t t340 = GM_LD(uint8_t, (((uint8_t *)&F.l68) + 0));
                                    uint8_t t341 = (uint8_t)(t340 == ((uint8_t)2ULL));
                                    if (!t341) {
                                        goto gm_lb83;
                                    }
                                    memmove(((uint8_t *)&F.l69), ((((uint8_t *)&F.l68) + 16) + 16), 48);
                                    goto gm_lb81;
                                }
gm_lb83:;
                                goto gm_lb80;
                            }
gm_lb81:;
                            gm_closure t342 = F.l1;
                            gm_closure t343 = t342;
                            gm_node *ccx344 = t343.cx;
                            void * t345 = t343.code;
                            gm_b0_1 t346;
                            if (GM_PTR_TAGGED(t345)) {
                                ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t345))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l69)));
                            } else {
                                t346 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t345)(t343.env, ccx344, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l69)));
                            }
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb79;
                        }
gm_lb80:;
                        {
                            uint8_t t347 = GM_LD(uint8_t, (((uint8_t *)&F.l68) + 0));
                            uint8_t t348 = (uint8_t)(t347 == ((uint8_t)0ULL));
                            if (!t348) {
                                goto gm_lb84;
                            }
                            goto gm_lb79;
                        }
gm_lb84:;
                        gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 381, 24);
                    }
gm_lb79:;
                    goto gm_lb1;
                }
gm_lb78:;
            }
            {
                {
                    goto gm_lb1;
                }
gm_lb85:;
                gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 336, 5);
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
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_place_ao9jtnb(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_place_ao9jtnb F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    GM_STACK_CHECK(&F, 173u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t13 = gm_l0;
    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t13) + 40));
    gm_l1 = t14;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l2;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t20 = gm_l2;
                {
                    {
                        memmove(((uint8_t *)&F.l3), (((uint8_t *)t18) + (uintptr_t)t20 * 80), 80);
                        {
                            {
                                {
                                    {
                                        uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                        uint8_t t22 = (uint8_t)(t21 == ((uint8_t)1ULL));
                                        if (!t22) {
                                            goto gm_lb9;
                                        }
                                        memmove(((uint8_t *)&F.l4), (((uint8_t *)&F.l3) + 16), 48);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                        uint8_t t24 = (uint8_t)(t23 == ((uint8_t)2ULL));
                                        if (!t24) {
                                            goto gm_lb10;
                                        }
                                        memmove(((uint8_t *)&F.l4), (((uint8_t *)&F.l3) + 16), 48);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_closure t25 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_for_each_value_j9v56m8 *)((&F.h)->up))->l1));
                                gm_closure t26 = t25;
                                gm_node *ccx27 = t26.cx;
                                void * t28 = t26.code;
                                gm_b0_1 t29;
                                if (GM_PTR_TAGGED(t28)) {
                                    ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t28))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l4)));
                                } else {
                                    t29 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t28)(t26.env, ccx27, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l4)));
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                goto gm_lb6;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 330, 13);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 329, 9);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l2;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t31;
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
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_place_type_5jm3hnm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_place_type_5jm3hnm F;
    void * gm_l0; /* s */
    void * gm_l1; /* f */
    void * gm_l2; /* p */
    uint32_t gm_l3; /* l */
    uint32_t gm_l4; /* levels */
    uint32_t gm_l5; /* l */
    uint32_t gm_l6; /* outer */
    gm_b16_8 gm_l7; /* locals */
    uint64_t gm_l8; /* decl */
    gm_tkn42u7na3t81 gm_l9; /* found */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t88rcucg1b7uk gm_l13; /* ct */
    uint32_t gm_l14; /* tmp */
    gm_t88rcucg1b7uk gm_l15; /* t */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint32_t gm_l19; /* i */
    gm_t88rcucg1b7uk gm_l20; /* elem */
    gm_t88rcucg1b7uk gm_l21; /* pt */
    GM_STACK_CHECK(&F, 1017u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l22;
    gm_t88rcucg1b7uk gm_l23;
    gm_t88rcucg1b7uk gm_l24;
    gm_tkn42u7na3t81 gm_l25;
    gm_t88rcucg1b7uk gm_l26;
    gm_t88rcucg1b7uk gm_l27;
    gm_tkn42u7na3t81 gm_l28;
    gm_t88rcucg1b7uk gm_l29;
    gm_tlehlk3mrhb8h gm_l30;
    gm_t88rcucg1b7uk gm_l31;
    gm_tkn42u7na3t81 gm_l32;
    void * t26 = gm_l2;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
            if (!t28) {
                goto gm_lb2;
            }
            uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)t26) + 8));
            gm_l3 = t29;
            uint32_t t30 = gm_l3;
            uint64_t t31 = (uint64_t)t30;
            void * t32 = gm_l1;
            uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t32) + 8) + 8));
            uint8_t t34 = (t31 >= t33);
            if (t34) {
                gm_tkn42u7na3t81 t35;
                memset(&t35, 0, sizeof t35);
                F.ret = t35;
                goto gm_fret;
            }
            void * t36 = gm_l1;
            void * t37 = GM_LD(void *, (((uint8_t *)t36) + 8));
            uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t36) + 8) + 8));
            uint32_t t39 = gm_l3;
            if ((uintptr_t)t39 >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)t39, t38, gm_srch081ittgol24, 405, 13);
            gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t37) + (uintptr_t)t39 * 32));
            gm_l15 = t40;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)1ULL));
            if (!t42) {
                goto gm_lb3;
            }
            uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)t26) + 8));
            gm_l4 = t43;
            uint32_t t44 = GM_LD(uint32_t, ((((uint8_t *)t26) + 8) + 4));
            gm_l5 = t44;
            void * t45 = gm_l0;
            void * t46 = gm_l1;
            uint32_t t47 = GM_LD(uint32_t, ((uint8_t *)t46));
            uint32_t t48 = gm_l4;
            gm_t9805qtonbsag t49 = gm_f_ancestor_o28bfm6(t45, t47, t48);
            gm_l22 = t49;
            uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l22))[4] != 0);
            if (t50) {
                uint32_t t51 = GM_LD(uint32_t, ((uint8_t *)&gm_l22));
                gm_l6 = t51;
            } else {
                gm_tkn42u7na3t81 t52;
                memset(&t52, 0, sizeof t52);
                F.ret = t52;
                goto gm_fret;
            }
            void * t53 = gm_l0;
            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 496));
            uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 496) + 8));
            uint32_t t56 = gm_l6;
            if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_srch081ittgol24, 409, 23);
            gm_b16_8 t57 = GM_LD(gm_b16_8, ((((uint8_t *)t54) + (uintptr_t)t56 * 64) + 24));
            gm_l7 = t57;
            uint32_t t58 = gm_l5;
            uint64_t t59 = (uint64_t)t58;
            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t61 = (t59 >= t60);
            if (t61) {
                gm_tkn42u7na3t81 t62;
                memset(&t62, 0, sizeof t62);
                F.ret = t62;
                goto gm_fret;
            }
            void * t63 = GM_LD(void *, ((uint8_t *)&gm_l7));
            uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint32_t t65 = gm_l5;
            if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_srch081ittgol24, 411, 13);
            gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t63) + (uintptr_t)t65 * 40) + 16));
            gm_l15 = t66;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)2ULL));
            if (!t68) {
                goto gm_lb4;
            }
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)t26) + 8));
            gm_l8 = t69;
            gm_tkn42u7na3t81 t70;
            memset(&t70, 0, sizeof t70);
            gm_l9 = t70;
            void * t71 = gm_l0;
            gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)t71) + 1752));
            gm_l10 = t72;
            gm_l11 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t73 = gm_l11;
                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t75 = (t73 < t74);
                    if (!t75) {
                        goto gm_lb5;
                    }
                    {
                        void * t76 = GM_LD(void *, ((uint8_t *)&gm_l10));
                        uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                        uint64_t t78 = gm_l11;
                        {
                            {
                                memmove(((uint8_t *)&F.l12), (((uint8_t *)t76) + (uintptr_t)t78 * 104), 104);
                                uint64_t t79 = GM_LD(uint64_t, ((uint8_t *)&F.l12));
                                uint64_t t80 = gm_l8;
                                uint8_t t81 = ((t79 == t80));
                                if (t81) {
                                    gm_t88rcucg1b7uk t82 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l12) + 24));
                                    gm_tkn42u7na3t81 t83;
                                    GM_ST(uint8_t, (uint8_t *)&t83 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t83 + 6, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t83), t82);
                                    ((uint8_t *)&t83)[4] = 1;
                                    gm_l9 = t83;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 415, 13);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t84 = gm_l11;
                    uint64_t t85 = (uint64_t)((uint64_t)t84 + (uint64_t)((uint64_t)1ULL));
                    gm_l11 = t85;
                }
            }
gm_lb5:;
            uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
            if (t86) {
                gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l9));
                gm_l23 = t87;
            } else {
                gm_tkn42u7na3t81 t88;
                memset(&t88, 0, sizeof t88);
                F.ret = t88;
                goto gm_fret;
            }
            gm_t88rcucg1b7uk t89 = gm_l23;
            gm_l15 = t89;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t91 = (uint8_t)(t90 == ((uint8_t)3ULL));
            if (!t91) {
                goto gm_lb10;
            }
            gm_t88rcucg1b7uk t92 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t26) + 8) + 28));
            gm_l13 = t92;
            gm_t88rcucg1b7uk t93 = gm_l13;
            gm_l15 = t93;
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t95 = (uint8_t)(t94 == ((uint8_t)4ULL));
            if (!t95) {
                goto gm_lb11;
            }
            uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)t26) + 8));
            gm_l14 = t96;
            uint32_t t97 = gm_l14;
            uint64_t t98 = (uint64_t)t97;
            void * t99 = gm_l1;
            uint64_t t100 = GM_LD(uint64_t, ((((uint8_t *)t99) + 24) + 8));
            uint8_t t101 = (t98 >= t100);
            if (t101) {
                gm_tkn42u7na3t81 t102;
                memset(&t102, 0, sizeof t102);
                F.ret = t102;
                goto gm_fret;
            }
            void * t103 = gm_l0;
            void * t104 = gm_l1;
            void * t105 = GM_LD(void *, (((uint8_t *)t104) + 24));
            uint64_t t106 = GM_LD(uint64_t, ((((uint8_t *)t104) + 24) + 8));
            uint32_t t107 = gm_l14;
            if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_srch081ittgol24, 423, 24);
            gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t105) + (uintptr_t)t107 * 4));
            gm_tkn42u7na3t81 t109 = gm_f_pointee_5ui0dk7(t103, GM_CONV(gm_csguankko4lmhd, t108));
            gm_l25 = t109;
            uint8_t t110 = (uint8_t)((((uint8_t *)&gm_l25))[4] != 0);
            if (t110) {
                gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l25));
                gm_l24 = t111;
            } else {
                gm_tkn42u7na3t81 t112;
                memset(&t112, 0, sizeof t112);
                F.ret = t112;
                goto gm_fret;
            }
            gm_t88rcucg1b7uk t113 = gm_l24;
            gm_l15 = t113;
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 402, 13);
    }
gm_lb1:;
    gm_t88rcucg1b7uk t114 = gm_l15;
    gm_l15 = t114;
    void * t115 = gm_l2;
    gm_b16_8 t116 = GM_LD(gm_b16_8, (((uint8_t *)t115) + 40));
    gm_l16 = t116;
    gm_l17 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t117 = gm_l17;
            uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
            uint8_t t119 = (t117 < t118);
            if (!t119) {
                goto gm_lb12;
            }
            {
                void * t120 = GM_LD(void *, ((uint8_t *)&gm_l16));
                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                uint64_t t122 = gm_l17;
                {
                    {
                        memmove(((uint8_t *)&F.l18), (((uint8_t *)t120) + (uintptr_t)t122 * 80), 80);
                        {
                            {
                                uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t124 = (uint8_t)(t123 == ((uint8_t)0ULL));
                                if (!t124) {
                                    goto gm_lb18;
                                }
                                uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&F.l18) + 16));
                                gm_l19 = t125;
                                void * t126 = gm_l0;
                                gm_t88rcucg1b7uk t127 = gm_l15;
                                uint32_t t128 = gm_l19;
                                gm_tkn42u7na3t81 t129 = gm_f_field_type_ph14klv((void *)NULL, cx, NULL, t126, t127, t128);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l28 = t129;
                                uint8_t t130 = (uint8_t)((((uint8_t *)&gm_l28))[4] != 0);
                                if (t130) {
                                    gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l28));
                                    gm_l27 = t131;
                                } else {
                                    gm_tkn42u7na3t81 t132;
                                    memset(&t132, 0, sizeof t132);
                                    F.ret = t132;
                                    goto gm_fret;
                                }
                                gm_t88rcucg1b7uk t133 = gm_l27;
                                gm_l26 = t133;
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t135 = (uint8_t)(t134 == ((uint8_t)1ULL));
                                if (!t135) {
                                    goto gm_lb19;
                                }
                                {
                                    {
                                        void * t136 = gm_l0;
                                        void * t137 = (void *)(((uint8_t *)t136) + 8);
                                        gm_t88rcucg1b7uk t138 = gm_l15;
                                        gm_f_kind_jcnt4hm((void *)&gm_l30, t137, GM_CONV(gm_csguankko4lmhd, t138));
                                        uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                                        uint8_t t140 = (uint8_t)(t139 == ((uint8_t)11ULL));
                                        if (!t140) {
                                            goto gm_lb21;
                                        }
                                        gm_t88rcucg1b7uk t141 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l30) + 8) + 8));
                                        gm_l20 = t141;
                                        gm_t88rcucg1b7uk t142 = gm_l20;
                                        gm_l29 = t142;
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    gm_tkn42u7na3t81 t143;
                                    memset(&t143, 0, sizeof t143);
                                    F.ret = t143;
                                    goto gm_fret;
                                    gm_l29 = GM_ZERO(gm_t88rcucg1b7uk);
                                }
gm_lb20:;
                                gm_t88rcucg1b7uk t144 = gm_l29;
                                gm_l26 = t144;
                                goto gm_lb17;
                            }
gm_lb19:;
                            {
                                uint8_t t145 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t146 = (uint8_t)(t145 == ((uint8_t)2ULL));
                                if (!t146) {
                                    goto gm_lb22;
                                }
                                gm_t88rcucg1b7uk t147 = gm_l15;
                                gm_l26 = t147;
                                goto gm_lb17;
                            }
gm_lb22:;
                            {
                                uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t149 = (uint8_t)(t148 == ((uint8_t)3ULL));
                                if (!t149) {
                                    goto gm_lb23;
                                }
                                void * t150 = gm_l0;
                                gm_t88rcucg1b7uk t151 = gm_l15;
                                gm_tkn42u7na3t81 t152 = gm_f_pointee_5ui0dk7(t150, GM_CONV(gm_csguankko4lmhd, t151));
                                gm_l32 = t152;
                                uint8_t t153 = (uint8_t)((((uint8_t *)&gm_l32))[4] != 0);
                                if (t153) {
                                    gm_t88rcucg1b7uk t154 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l32));
                                    gm_l31 = t154;
                                } else {
                                    gm_tkn42u7na3t81 t155;
                                    memset(&t155, 0, sizeof t155);
                                    F.ret = t155;
                                    goto gm_fret;
                                }
                                gm_t88rcucg1b7uk t156 = gm_l31;
                                gm_l26 = t156;
                                goto gm_lb17;
                            }
gm_lb23:;
                            {
                                uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t158 = (uint8_t)(t157 == ((uint8_t)4ULL));
                                if (!t158) {
                                    goto gm_lb24;
                                }
                                gm_t88rcucg1b7uk t159 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l18) + 16) + 8));
                                gm_l21 = t159;
                                gm_t88rcucg1b7uk t160 = gm_l21;
                                gm_l26 = t160;
                                goto gm_lb17;
                            }
gm_lb24:;
                            gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 427, 13);
                        }
gm_lb17:;
                        gm_t88rcucg1b7uk t161 = gm_l26;
                        gm_l15 = t161;
                        goto gm_lb15;
                    }
gm_lb16:;
                    gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 426, 5);
                }
gm_lb15:;
            }
gm_lb14:;
            uint64_t t162 = gm_l17;
            uint64_t t163 = (uint64_t)((uint64_t)t162 + (uint64_t)((uint64_t)1ULL));
            gm_l17 = t163;
        }
    }
gm_lb12:;
    gm_t88rcucg1b7uk t164 = gm_l15;
    gm_tkn42u7na3t81 t165;
    GM_ST(uint8_t, (uint8_t *)&t165 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t165 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t165), t164);
    ((uint8_t *)&t165)[4] = 1;
    F.ret = t165;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_place_type_5jm3hnm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_place_type_5jm3hnm F;
    void * gm_l0; /* s */
    void * gm_l1; /* f */
    void * gm_l2; /* p */
    uint32_t gm_l3; /* l */
    uint32_t gm_l4; /* levels */
    uint32_t gm_l5; /* l */
    uint32_t gm_l6; /* outer */
    gm_b16_8 gm_l7; /* locals */
    uint64_t gm_l8; /* decl */
    gm_tkn42u7na3t81 gm_l9; /* found */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t88rcucg1b7uk gm_l13; /* ct */
    uint32_t gm_l14; /* tmp */
    gm_t88rcucg1b7uk gm_l15; /* t */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint32_t gm_l19; /* i */
    gm_t88rcucg1b7uk gm_l20; /* elem */
    gm_t88rcucg1b7uk gm_l21; /* pt */
    GM_STACK_CHECK(&F, 1017u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l22;
    gm_t88rcucg1b7uk gm_l23;
    gm_t88rcucg1b7uk gm_l24;
    gm_tkn42u7na3t81 gm_l25;
    gm_t88rcucg1b7uk gm_l26;
    gm_t88rcucg1b7uk gm_l27;
    gm_tkn42u7na3t81 gm_l28;
    gm_t88rcucg1b7uk gm_l29;
    gm_tlehlk3mrhb8h gm_l30;
    gm_t88rcucg1b7uk gm_l31;
    gm_tkn42u7na3t81 gm_l32;
    void * t26 = gm_l2;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
            if (!t28) {
                goto gm_lb2;
            }
            uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)t26) + 8));
            gm_l3 = t29;
            uint32_t t30 = gm_l3;
            uint64_t t31 = (uint64_t)t30;
            void * t32 = gm_l1;
            uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t32) + 8) + 8));
            uint8_t t34 = (t31 >= t33);
            if (t34) {
                gm_tkn42u7na3t81 t35;
                memset(&t35, 0, sizeof t35);
                F.ret = t35;
                goto gm_fret;
            }
            void * t36 = gm_l1;
            void * t37 = GM_LD(void *, (((uint8_t *)t36) + 8));
            uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t36) + 8) + 8));
            uint32_t t39 = gm_l3;
            if ((uintptr_t)t39 >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)t39, t38, gm_srch081ittgol24, 405, 13);
            gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t37) + (uintptr_t)t39 * 32));
            gm_l15 = t40;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)1ULL));
            if (!t42) {
                goto gm_lb3;
            }
            uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)t26) + 8));
            gm_l4 = t43;
            uint32_t t44 = GM_LD(uint32_t, ((((uint8_t *)t26) + 8) + 4));
            gm_l5 = t44;
            void * t45 = gm_l0;
            void * t46 = gm_l1;
            uint32_t t47 = GM_LD(uint32_t, ((uint8_t *)t46));
            uint32_t t48 = gm_l4;
            gm_t9805qtonbsag t49 = gm_f_ancestor_o28bfm6(t45, t47, t48);
            gm_l22 = t49;
            uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l22))[4] != 0);
            if (t50) {
                uint32_t t51 = GM_LD(uint32_t, ((uint8_t *)&gm_l22));
                gm_l6 = t51;
            } else {
                gm_tkn42u7na3t81 t52;
                memset(&t52, 0, sizeof t52);
                F.ret = t52;
                goto gm_fret;
            }
            void * t53 = gm_l0;
            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 496));
            uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 496) + 8));
            uint32_t t56 = gm_l6;
            if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_srch081ittgol24, 409, 23);
            gm_b16_8 t57 = GM_LD(gm_b16_8, ((((uint8_t *)t54) + (uintptr_t)t56 * 64) + 24));
            gm_l7 = t57;
            uint32_t t58 = gm_l5;
            uint64_t t59 = (uint64_t)t58;
            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t61 = (t59 >= t60);
            if (t61) {
                gm_tkn42u7na3t81 t62;
                memset(&t62, 0, sizeof t62);
                F.ret = t62;
                goto gm_fret;
            }
            void * t63 = GM_LD(void *, ((uint8_t *)&gm_l7));
            uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint32_t t65 = gm_l5;
            if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_srch081ittgol24, 411, 13);
            gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t63) + (uintptr_t)t65 * 40) + 16));
            gm_l15 = t66;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)2ULL));
            if (!t68) {
                goto gm_lb4;
            }
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)t26) + 8));
            gm_l8 = t69;
            gm_tkn42u7na3t81 t70;
            memset(&t70, 0, sizeof t70);
            gm_l9 = t70;
            void * t71 = gm_l0;
            gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)t71) + 1752));
            gm_l10 = t72;
            gm_l11 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t73 = gm_l11;
                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t75 = (t73 < t74);
                    if (!t75) {
                        goto gm_lb5;
                    }
                    {
                        void * t76 = GM_LD(void *, ((uint8_t *)&gm_l10));
                        uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                        uint64_t t78 = gm_l11;
                        {
                            {
                                memmove(((uint8_t *)&F.l12), (((uint8_t *)t76) + (uintptr_t)t78 * 104), 104);
                                uint64_t t79 = GM_LD(uint64_t, ((uint8_t *)&F.l12));
                                uint64_t t80 = gm_l8;
                                uint8_t t81 = ((t79 == t80));
                                if (t81) {
                                    gm_t88rcucg1b7uk t82 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l12) + 24));
                                    gm_tkn42u7na3t81 t83;
                                    GM_ST(uint8_t, (uint8_t *)&t83 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t83 + 6, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t83), t82);
                                    ((uint8_t *)&t83)[4] = 1;
                                    gm_l9 = t83;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 415, 13);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t84 = gm_l11;
                    uint64_t t85 = (uint64_t)((uint64_t)t84 + (uint64_t)((uint64_t)1ULL));
                    gm_l11 = t85;
                }
            }
gm_lb5:;
            uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
            if (t86) {
                gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l9));
                gm_l23 = t87;
            } else {
                gm_tkn42u7na3t81 t88;
                memset(&t88, 0, sizeof t88);
                F.ret = t88;
                goto gm_fret;
            }
            gm_t88rcucg1b7uk t89 = gm_l23;
            gm_l15 = t89;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t91 = (uint8_t)(t90 == ((uint8_t)3ULL));
            if (!t91) {
                goto gm_lb10;
            }
            gm_t88rcucg1b7uk t92 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t26) + 8) + 28));
            gm_l13 = t92;
            gm_t88rcucg1b7uk t93 = gm_l13;
            gm_l15 = t93;
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t95 = (uint8_t)(t94 == ((uint8_t)4ULL));
            if (!t95) {
                goto gm_lb11;
            }
            uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)t26) + 8));
            gm_l14 = t96;
            uint32_t t97 = gm_l14;
            uint64_t t98 = (uint64_t)t97;
            void * t99 = gm_l1;
            uint64_t t100 = GM_LD(uint64_t, ((((uint8_t *)t99) + 24) + 8));
            uint8_t t101 = (t98 >= t100);
            if (t101) {
                gm_tkn42u7na3t81 t102;
                memset(&t102, 0, sizeof t102);
                F.ret = t102;
                goto gm_fret;
            }
            void * t103 = gm_l0;
            void * t104 = gm_l1;
            void * t105 = GM_LD(void *, (((uint8_t *)t104) + 24));
            uint64_t t106 = GM_LD(uint64_t, ((((uint8_t *)t104) + 24) + 8));
            uint32_t t107 = gm_l14;
            if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_srch081ittgol24, 423, 24);
            gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t105) + (uintptr_t)t107 * 4));
            gm_tkn42u7na3t81 t109 = gm_f_pointee_5ui0dk7(t103, GM_CONV(gm_csguankko4lmhd, t108));
            gm_l25 = t109;
            uint8_t t110 = (uint8_t)((((uint8_t *)&gm_l25))[4] != 0);
            if (t110) {
                gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l25));
                gm_l24 = t111;
            } else {
                gm_tkn42u7na3t81 t112;
                memset(&t112, 0, sizeof t112);
                F.ret = t112;
                goto gm_fret;
            }
            gm_t88rcucg1b7uk t113 = gm_l24;
            gm_l15 = t113;
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 402, 13);
    }
gm_lb1:;
    gm_t88rcucg1b7uk t114 = gm_l15;
    gm_l15 = t114;
    void * t115 = gm_l2;
    gm_b16_8 t116 = GM_LD(gm_b16_8, (((uint8_t *)t115) + 40));
    gm_l16 = t116;
    gm_l17 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t117 = gm_l17;
            uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
            uint8_t t119 = (t117 < t118);
            if (!t119) {
                goto gm_lb12;
            }
            {
                void * t120 = GM_LD(void *, ((uint8_t *)&gm_l16));
                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                uint64_t t122 = gm_l17;
                {
                    {
                        memmove(((uint8_t *)&F.l18), (((uint8_t *)t120) + (uintptr_t)t122 * 80), 80);
                        {
                            {
                                uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t124 = (uint8_t)(t123 == ((uint8_t)0ULL));
                                if (!t124) {
                                    goto gm_lb18;
                                }
                                uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&F.l18) + 16));
                                gm_l19 = t125;
                                void * t126 = gm_l0;
                                gm_t88rcucg1b7uk t127 = gm_l15;
                                uint32_t t128 = gm_l19;
                                gm_tkn42u7na3t81 t129 = gm_f_field_type_ph14klv_s8bq5vr((void *)NULL, cx, NULL, t126, t127, t128);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l28 = t129;
                                uint8_t t130 = (uint8_t)((((uint8_t *)&gm_l28))[4] != 0);
                                if (t130) {
                                    gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l28));
                                    gm_l27 = t131;
                                } else {
                                    gm_tkn42u7na3t81 t132;
                                    memset(&t132, 0, sizeof t132);
                                    F.ret = t132;
                                    goto gm_fret;
                                }
                                gm_t88rcucg1b7uk t133 = gm_l27;
                                gm_l26 = t133;
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t135 = (uint8_t)(t134 == ((uint8_t)1ULL));
                                if (!t135) {
                                    goto gm_lb19;
                                }
                                {
                                    {
                                        void * t136 = gm_l0;
                                        void * t137 = (void *)(((uint8_t *)t136) + 8);
                                        gm_t88rcucg1b7uk t138 = gm_l15;
                                        gm_f_kind_jcnt4hm((void *)&gm_l30, t137, GM_CONV(gm_csguankko4lmhd, t138));
                                        uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                                        uint8_t t140 = (uint8_t)(t139 == ((uint8_t)11ULL));
                                        if (!t140) {
                                            goto gm_lb21;
                                        }
                                        gm_t88rcucg1b7uk t141 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l30) + 8) + 8));
                                        gm_l20 = t141;
                                        gm_t88rcucg1b7uk t142 = gm_l20;
                                        gm_l29 = t142;
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    gm_tkn42u7na3t81 t143;
                                    memset(&t143, 0, sizeof t143);
                                    F.ret = t143;
                                    goto gm_fret;
                                    gm_l29 = GM_ZERO(gm_t88rcucg1b7uk);
                                }
gm_lb20:;
                                gm_t88rcucg1b7uk t144 = gm_l29;
                                gm_l26 = t144;
                                goto gm_lb17;
                            }
gm_lb19:;
                            {
                                uint8_t t145 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t146 = (uint8_t)(t145 == ((uint8_t)2ULL));
                                if (!t146) {
                                    goto gm_lb22;
                                }
                                gm_t88rcucg1b7uk t147 = gm_l15;
                                gm_l26 = t147;
                                goto gm_lb17;
                            }
gm_lb22:;
                            {
                                uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t149 = (uint8_t)(t148 == ((uint8_t)3ULL));
                                if (!t149) {
                                    goto gm_lb23;
                                }
                                void * t150 = gm_l0;
                                gm_t88rcucg1b7uk t151 = gm_l15;
                                gm_tkn42u7na3t81 t152 = gm_f_pointee_5ui0dk7(t150, GM_CONV(gm_csguankko4lmhd, t151));
                                gm_l32 = t152;
                                uint8_t t153 = (uint8_t)((((uint8_t *)&gm_l32))[4] != 0);
                                if (t153) {
                                    gm_t88rcucg1b7uk t154 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l32));
                                    gm_l31 = t154;
                                } else {
                                    gm_tkn42u7na3t81 t155;
                                    memset(&t155, 0, sizeof t155);
                                    F.ret = t155;
                                    goto gm_fret;
                                }
                                gm_t88rcucg1b7uk t156 = gm_l31;
                                gm_l26 = t156;
                                goto gm_lb17;
                            }
gm_lb23:;
                            {
                                uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t158 = (uint8_t)(t157 == ((uint8_t)4ULL));
                                if (!t158) {
                                    goto gm_lb24;
                                }
                                gm_t88rcucg1b7uk t159 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l18) + 16) + 8));
                                gm_l21 = t159;
                                gm_t88rcucg1b7uk t160 = gm_l21;
                                gm_l26 = t160;
                                goto gm_lb17;
                            }
gm_lb24:;
                            gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 427, 13);
                        }
gm_lb17:;
                        gm_t88rcucg1b7uk t161 = gm_l26;
                        gm_l15 = t161;
                        goto gm_lb15;
                    }
gm_lb16:;
                    gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 426, 5);
                }
gm_lb15:;
            }
gm_lb14:;
            uint64_t t162 = gm_l17;
            uint64_t t163 = (uint64_t)((uint64_t)t162 + (uint64_t)((uint64_t)1ULL));
            gm_l17 = t163;
        }
    }
gm_lb12:;
    gm_t88rcucg1b7uk t164 = gm_l15;
    gm_tkn42u7na3t81 t165;
    GM_ST(uint8_t, (uint8_t *)&t165 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t165 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t165), t164);
    ((uint8_t *)&t165)[4] = 1;
    F.ret = t165;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_place_type_5jm3hnm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_place_type_5jm3hnm F;
    void * gm_l0; /* s */
    void * gm_l1; /* f */
    void * gm_l2; /* p */
    uint32_t gm_l3; /* l */
    uint32_t gm_l4; /* levels */
    uint32_t gm_l5; /* l */
    uint32_t gm_l6; /* outer */
    gm_b16_8 gm_l7; /* locals */
    uint64_t gm_l8; /* decl */
    gm_tkn42u7na3t81 gm_l9; /* found */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t88rcucg1b7uk gm_l13; /* ct */
    uint32_t gm_l14; /* tmp */
    gm_t88rcucg1b7uk gm_l15; /* t */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint32_t gm_l19; /* i */
    gm_t88rcucg1b7uk gm_l20; /* elem */
    gm_t88rcucg1b7uk gm_l21; /* pt */
    GM_STACK_CHECK(&F, 1017u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l22;
    gm_t88rcucg1b7uk gm_l23;
    gm_t88rcucg1b7uk gm_l24;
    gm_tkn42u7na3t81 gm_l25;
    gm_t88rcucg1b7uk gm_l26;
    gm_t88rcucg1b7uk gm_l27;
    gm_tkn42u7na3t81 gm_l28;
    gm_t88rcucg1b7uk gm_l29;
    gm_tlehlk3mrhb8h gm_l30;
    gm_t88rcucg1b7uk gm_l31;
    gm_tkn42u7na3t81 gm_l32;
    void * t26 = gm_l2;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
            if (!t28) {
                goto gm_lb2;
            }
            uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)t26) + 8));
            gm_l3 = t29;
            uint32_t t30 = gm_l3;
            uint64_t t31 = (uint64_t)t30;
            void * t32 = gm_l1;
            uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t32) + 8) + 8));
            uint8_t t34 = (t31 >= t33);
            if (t34) {
                gm_tkn42u7na3t81 t35;
                memset(&t35, 0, sizeof t35);
                F.ret = t35;
                goto gm_fret;
            }
            void * t36 = gm_l1;
            void * t37 = GM_LD(void *, (((uint8_t *)t36) + 8));
            uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t36) + 8) + 8));
            uint32_t t39 = gm_l3;
            if ((uintptr_t)t39 >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)t39, t38, gm_srch081ittgol24, 405, 13);
            gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t37) + (uintptr_t)t39 * 32));
            gm_l15 = t40;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)1ULL));
            if (!t42) {
                goto gm_lb3;
            }
            uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)t26) + 8));
            gm_l4 = t43;
            uint32_t t44 = GM_LD(uint32_t, ((((uint8_t *)t26) + 8) + 4));
            gm_l5 = t44;
            void * t45 = gm_l0;
            void * t46 = gm_l1;
            uint32_t t47 = GM_LD(uint32_t, ((uint8_t *)t46));
            uint32_t t48 = gm_l4;
            gm_t9805qtonbsag t49 = gm_f_ancestor_o28bfm6(t45, t47, t48);
            gm_l22 = t49;
            uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l22))[4] != 0);
            if (t50) {
                uint32_t t51 = GM_LD(uint32_t, ((uint8_t *)&gm_l22));
                gm_l6 = t51;
            } else {
                gm_tkn42u7na3t81 t52;
                memset(&t52, 0, sizeof t52);
                F.ret = t52;
                goto gm_fret;
            }
            void * t53 = gm_l0;
            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 496));
            uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 496) + 8));
            uint32_t t56 = gm_l6;
            if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_srch081ittgol24, 409, 23);
            gm_b16_8 t57 = GM_LD(gm_b16_8, ((((uint8_t *)t54) + (uintptr_t)t56 * 64) + 24));
            gm_l7 = t57;
            uint32_t t58 = gm_l5;
            uint64_t t59 = (uint64_t)t58;
            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t61 = (t59 >= t60);
            if (t61) {
                gm_tkn42u7na3t81 t62;
                memset(&t62, 0, sizeof t62);
                F.ret = t62;
                goto gm_fret;
            }
            void * t63 = GM_LD(void *, ((uint8_t *)&gm_l7));
            uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint32_t t65 = gm_l5;
            if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_srch081ittgol24, 411, 13);
            gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t63) + (uintptr_t)t65 * 40) + 16));
            gm_l15 = t66;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)2ULL));
            if (!t68) {
                goto gm_lb4;
            }
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)t26) + 8));
            gm_l8 = t69;
            gm_tkn42u7na3t81 t70;
            memset(&t70, 0, sizeof t70);
            gm_l9 = t70;
            void * t71 = gm_l0;
            gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)t71) + 1752));
            gm_l10 = t72;
            gm_l11 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t73 = gm_l11;
                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t75 = (t73 < t74);
                    if (!t75) {
                        goto gm_lb5;
                    }
                    {
                        void * t76 = GM_LD(void *, ((uint8_t *)&gm_l10));
                        uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                        uint64_t t78 = gm_l11;
                        {
                            {
                                memmove(((uint8_t *)&F.l12), (((uint8_t *)t76) + (uintptr_t)t78 * 104), 104);
                                uint64_t t79 = GM_LD(uint64_t, ((uint8_t *)&F.l12));
                                uint64_t t80 = gm_l8;
                                uint8_t t81 = ((t79 == t80));
                                if (t81) {
                                    gm_t88rcucg1b7uk t82 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l12) + 24));
                                    gm_tkn42u7na3t81 t83;
                                    GM_ST(uint8_t, (uint8_t *)&t83 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t83 + 6, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t83), t82);
                                    ((uint8_t *)&t83)[4] = 1;
                                    gm_l9 = t83;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 415, 13);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t84 = gm_l11;
                    uint64_t t85 = (uint64_t)((uint64_t)t84 + (uint64_t)((uint64_t)1ULL));
                    gm_l11 = t85;
                }
            }
gm_lb5:;
            uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
            if (t86) {
                gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l9));
                gm_l23 = t87;
            } else {
                gm_tkn42u7na3t81 t88;
                memset(&t88, 0, sizeof t88);
                F.ret = t88;
                goto gm_fret;
            }
            gm_t88rcucg1b7uk t89 = gm_l23;
            gm_l15 = t89;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t91 = (uint8_t)(t90 == ((uint8_t)3ULL));
            if (!t91) {
                goto gm_lb10;
            }
            gm_t88rcucg1b7uk t92 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t26) + 8) + 28));
            gm_l13 = t92;
            gm_t88rcucg1b7uk t93 = gm_l13;
            gm_l15 = t93;
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)t26) + 0));
            uint8_t t95 = (uint8_t)(t94 == ((uint8_t)4ULL));
            if (!t95) {
                goto gm_lb11;
            }
            uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)t26) + 8));
            gm_l14 = t96;
            uint32_t t97 = gm_l14;
            uint64_t t98 = (uint64_t)t97;
            void * t99 = gm_l1;
            uint64_t t100 = GM_LD(uint64_t, ((((uint8_t *)t99) + 24) + 8));
            uint8_t t101 = (t98 >= t100);
            if (t101) {
                gm_tkn42u7na3t81 t102;
                memset(&t102, 0, sizeof t102);
                F.ret = t102;
                goto gm_fret;
            }
            void * t103 = gm_l0;
            void * t104 = gm_l1;
            void * t105 = GM_LD(void *, (((uint8_t *)t104) + 24));
            uint64_t t106 = GM_LD(uint64_t, ((((uint8_t *)t104) + 24) + 8));
            uint32_t t107 = gm_l14;
            if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_srch081ittgol24, 423, 24);
            gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t105) + (uintptr_t)t107 * 4));
            gm_tkn42u7na3t81 t109 = gm_f_pointee_5ui0dk7(t103, GM_CONV(gm_csguankko4lmhd, t108));
            gm_l25 = t109;
            uint8_t t110 = (uint8_t)((((uint8_t *)&gm_l25))[4] != 0);
            if (t110) {
                gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l25));
                gm_l24 = t111;
            } else {
                gm_tkn42u7na3t81 t112;
                memset(&t112, 0, sizeof t112);
                F.ret = t112;
                goto gm_fret;
            }
            gm_t88rcucg1b7uk t113 = gm_l24;
            gm_l15 = t113;
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 402, 13);
    }
gm_lb1:;
    gm_t88rcucg1b7uk t114 = gm_l15;
    gm_l15 = t114;
    void * t115 = gm_l2;
    gm_b16_8 t116 = GM_LD(gm_b16_8, (((uint8_t *)t115) + 40));
    gm_l16 = t116;
    gm_l17 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t117 = gm_l17;
            uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
            uint8_t t119 = (t117 < t118);
            if (!t119) {
                goto gm_lb12;
            }
            {
                void * t120 = GM_LD(void *, ((uint8_t *)&gm_l16));
                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                uint64_t t122 = gm_l17;
                {
                    {
                        memmove(((uint8_t *)&F.l18), (((uint8_t *)t120) + (uintptr_t)t122 * 80), 80);
                        {
                            {
                                uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t124 = (uint8_t)(t123 == ((uint8_t)0ULL));
                                if (!t124) {
                                    goto gm_lb18;
                                }
                                uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&F.l18) + 16));
                                gm_l19 = t125;
                                void * t126 = gm_l0;
                                gm_t88rcucg1b7uk t127 = gm_l15;
                                uint32_t t128 = gm_l19;
                                gm_tkn42u7na3t81 t129 = gm_f_field_type_ph14klv_sso7d0d((void *)NULL, cx, NULL, t126, t127, t128);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l28 = t129;
                                uint8_t t130 = (uint8_t)((((uint8_t *)&gm_l28))[4] != 0);
                                if (t130) {
                                    gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l28));
                                    gm_l27 = t131;
                                } else {
                                    gm_tkn42u7na3t81 t132;
                                    memset(&t132, 0, sizeof t132);
                                    F.ret = t132;
                                    goto gm_fret;
                                }
                                gm_t88rcucg1b7uk t133 = gm_l27;
                                gm_l26 = t133;
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t135 = (uint8_t)(t134 == ((uint8_t)1ULL));
                                if (!t135) {
                                    goto gm_lb19;
                                }
                                {
                                    {
                                        void * t136 = gm_l0;
                                        void * t137 = (void *)(((uint8_t *)t136) + 8);
                                        gm_t88rcucg1b7uk t138 = gm_l15;
                                        gm_f_kind_jcnt4hm((void *)&gm_l30, t137, GM_CONV(gm_csguankko4lmhd, t138));
                                        uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                                        uint8_t t140 = (uint8_t)(t139 == ((uint8_t)11ULL));
                                        if (!t140) {
                                            goto gm_lb21;
                                        }
                                        gm_t88rcucg1b7uk t141 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l30) + 8) + 8));
                                        gm_l20 = t141;
                                        gm_t88rcucg1b7uk t142 = gm_l20;
                                        gm_l29 = t142;
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    gm_tkn42u7na3t81 t143;
                                    memset(&t143, 0, sizeof t143);
                                    F.ret = t143;
                                    goto gm_fret;
                                    gm_l29 = GM_ZERO(gm_t88rcucg1b7uk);
                                }
gm_lb20:;
                                gm_t88rcucg1b7uk t144 = gm_l29;
                                gm_l26 = t144;
                                goto gm_lb17;
                            }
gm_lb19:;
                            {
                                uint8_t t145 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t146 = (uint8_t)(t145 == ((uint8_t)2ULL));
                                if (!t146) {
                                    goto gm_lb22;
                                }
                                gm_t88rcucg1b7uk t147 = gm_l15;
                                gm_l26 = t147;
                                goto gm_lb17;
                            }
gm_lb22:;
                            {
                                uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t149 = (uint8_t)(t148 == ((uint8_t)3ULL));
                                if (!t149) {
                                    goto gm_lb23;
                                }
                                void * t150 = gm_l0;
                                gm_t88rcucg1b7uk t151 = gm_l15;
                                gm_tkn42u7na3t81 t152 = gm_f_pointee_5ui0dk7(t150, GM_CONV(gm_csguankko4lmhd, t151));
                                gm_l32 = t152;
                                uint8_t t153 = (uint8_t)((((uint8_t *)&gm_l32))[4] != 0);
                                if (t153) {
                                    gm_t88rcucg1b7uk t154 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l32));
                                    gm_l31 = t154;
                                } else {
                                    gm_tkn42u7na3t81 t155;
                                    memset(&t155, 0, sizeof t155);
                                    F.ret = t155;
                                    goto gm_fret;
                                }
                                gm_t88rcucg1b7uk t156 = gm_l31;
                                gm_l26 = t156;
                                goto gm_lb17;
                            }
gm_lb23:;
                            {
                                uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                uint8_t t158 = (uint8_t)(t157 == ((uint8_t)4ULL));
                                if (!t158) {
                                    goto gm_lb24;
                                }
                                gm_t88rcucg1b7uk t159 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l18) + 16) + 8));
                                gm_l21 = t159;
                                gm_t88rcucg1b7uk t160 = gm_l21;
                                gm_l26 = t160;
                                goto gm_lb17;
                            }
gm_lb24:;
                            gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 427, 13);
                        }
gm_lb17:;
                        gm_t88rcucg1b7uk t161 = gm_l26;
                        gm_l15 = t161;
                        goto gm_lb15;
                    }
gm_lb16:;
                    gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 426, 5);
                }
gm_lb15:;
            }
gm_lb14:;
            uint64_t t162 = gm_l17;
            uint64_t t163 = (uint64_t)((uint64_t)t162 + (uint64_t)((uint64_t)1ULL));
            gm_l17 = t163;
        }
    }
gm_lb12:;
    gm_t88rcucg1b7uk t164 = gm_l15;
    gm_tkn42u7na3t81 t165;
    GM_ST(uint8_t, (uint8_t *)&t165 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t165 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t165), t164);
    ((uint8_t *)&t165)[4] = 1;
    F.ret = t165;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_pointee_5ui0dk7(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pointee_5ui0dk7 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* x */
    gm_t88rcucg1b7uk gm_l3; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 172u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_tkn42u7na3t81 gm_l4;
    gm_tlehlk3mrhb8h gm_l5;
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l5, t7, GM_CONV(gm_csguankko4lmhd, t8));
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)8ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l5) + 8) + 4));
            gm_l2 = t11;
            gm_t88rcucg1b7uk t12 = gm_l2;
            gm_tkn42u7na3t81 t13;
            GM_ST(uint8_t, (uint8_t *)&t13 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t13 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t13), t12);
            ((uint8_t *)&t13)[4] = 1;
            gm_l4 = t13;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)9ULL));
            if (!t15) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l5) + 8) + 4));
            gm_l3 = t16;
            gm_t88rcucg1b7uk t17 = gm_l3;
            gm_tkn42u7na3t81 t18;
            GM_ST(uint8_t, (uint8_t *)&t18 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t18 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t18), t17);
            ((uint8_t *)&t18)[4] = 1;
            gm_l4 = t18;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_tkn42u7na3t81 t19;
            memset(&t19, 0, sizeof t19);
            gm_l4 = t19;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 456, 52);
    }
gm_lb1:;
    gm_tkn42u7na3t81 t20 = gm_l4;
    F.ret = t20;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_value_type_p69quvj(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_value_type_p69quvj F;
    void * gm_l0; /* f */
    uint32_t gm_l2; /* t */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    gm_t88rcucg1b7uk gm_l4; /* ty */
    gm_t88rcucg1b7uk gm_l5; /* ty */
    gm_t88rcucg1b7uk gm_l6; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 110u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk gm_l7;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l2 = t12;
            void * t13 = gm_l0;
            void * t14 = GM_LD(void *, (((uint8_t *)t13) + 24));
            uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 24) + 8));
            uint32_t t16 = gm_l2;
            if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srch081ittgol24, 441, 17);
            gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t14) + (uintptr_t)t16 * 4));
            gm_l7 = t17;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t19 = (uint8_t)(t18 == ((uint8_t)1ULL));
                    if (!t19) {
                        goto gm_lb5;
                    }
                    gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 16));
                    gm_l3 = t20;
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)2ULL));
                    if (!t22) {
                        goto gm_lb6;
                    }
                    gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 16));
                    gm_l3 = t23;
                    goto gm_lb4;
                }
gm_lb6:;
                {
                    uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)3ULL));
                    if (!t25) {
                        goto gm_lb7;
                    }
                    gm_t88rcucg1b7uk t26 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 16));
                    gm_l3 = t26;
                    goto gm_lb4;
                }
gm_lb7:;
                {
                    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)4ULL));
                    if (!t28) {
                        goto gm_lb8;
                    }
                    gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 16));
                    gm_l3 = t29;
                    goto gm_lb4;
                }
gm_lb8:;
                goto gm_lb3;
            }
gm_lb4:;
            gm_t88rcucg1b7uk t30 = gm_l3;
            gm_l7 = t30;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srch081ittgol24, 440, 57);
    }
gm_lb1:;
    gm_t88rcucg1b7uk t31 = gm_l7;
    F.ret = t31;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
gm_fprop:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
}
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_value_type_p69quvj_c(void * a0, gm_t7b7esi3n9r90 a1) { return gm_f_value_type_p69quvj(a0, &a1); }
