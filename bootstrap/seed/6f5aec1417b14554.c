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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k2n0cj5ifch_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k7a8icolhat_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kiiubtvdrqu_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kojtndgobcj_t;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint8_t p5[4]; void * f5; } gm_t04llc5uen0qo;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint64_t f4; uint32_t f5; uint32_t f6; void * f7; } gm_t1lvkimu9u0hv;
typedef struct { uint32_t f0; uint32_t f1; uint64_t f2; } gm_t4h1llua034m2;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t f3; uint8_t p4[3]; void * f4; } gm_t6cngq8lhim84;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint8_t f5; uint8_t f6; uint8_t p7[2]; uint64_t f7; void * f8; } gm_td7fbab3thbb2;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; uint64_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_tdi0t3ilv4peg;
typedef struct { uint32_t f0; uint32_t f1; uint64_t f2; uint32_t f3; uint32_t f4; uint32_t f5; uint8_t p6[4]; void * f6; } gm_tdqpbd1b4j0lu;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t p3[1]; uint32_t f3; uint32_t f4; uint32_t f5; uint32_t f6; uint8_t p7[4]; void * f7; } gm_te4o1hd8337m3;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; uint64_t f3; uint32_t f4; uint32_t f5; uint32_t f6; uint8_t p7[4]; void * f7; } gm_thbsr19fadfjo;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t p3[1]; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_ti4ei62u4i1d9;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_tn3qmqcq7vsk9;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
_Static_assert(sizeof(gm_t04llc5uen0qo) == 32 && _Alignof(gm_t04llc5uen0qo) == 8 && offsetof(gm_t04llc5uen0qo, f0) == 0 && offsetof(gm_t04llc5uen0qo, f1) == 4 && offsetof(gm_t04llc5uen0qo, f2) == 8 && offsetof(gm_t04llc5uen0qo, f3) == 12 && offsetof(gm_t04llc5uen0qo, f4) == 16 && offsetof(gm_t04llc5uen0qo, f5) == 24, "layout of `(base: u32, off: u32, size: u32, align: u32, v: u32, n: ^Node)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t1lvkimu9u0hv) == 40 && _Alignof(gm_t1lvkimu9u0hv) == 8 && offsetof(gm_t1lvkimu9u0hv, f0) == 0 && offsetof(gm_t1lvkimu9u0hv, f1) == 4 && offsetof(gm_t1lvkimu9u0hv, f2) == 8 && offsetof(gm_t1lvkimu9u0hv, f3) == 12 && offsetof(gm_t1lvkimu9u0hv, f4) == 16 && offsetof(gm_t1lvkimu9u0hv, f5) == 24 && offsetof(gm_t1lvkimu9u0hv, f6) == 28 && offsetof(gm_t1lvkimu9u0hv, f7) == 32, "layout of `(r: u32, p: u32, len: u32, i: u32, esz: u64, size: u32, align: u32, n: ^Node)`");
_Static_assert(sizeof(gm_t4h1llua034m2) == 16 && _Alignof(gm_t4h1llua034m2) == 8 && offsetof(gm_t4h1llua034m2, f0) == 0 && offsetof(gm_t4h1llua034m2, f1) == 4 && offsetof(gm_t4h1llua034m2, f2) == 8, "layout of `(u32, u32, usize)`");
typedef struct { gm_ttovhfee8mf28 f0; uint32_t f1; uint32_t f2; } gm_t4t5k7ie8q2ib;
_Static_assert(sizeof(gm_t6cngq8lhim84) == 24 && _Alignof(gm_t6cngq8lhim84) == 8 && offsetof(gm_t6cngq8lhim84, f0) == 0 && offsetof(gm_t6cngq8lhim84, f1) == 4 && offsetof(gm_t6cngq8lhim84, f2) == 8 && offsetof(gm_t6cngq8lhim84, f3) == 12 && offsetof(gm_t6cngq8lhim84, f4) == 16, "layout of `(lo: u32, hi: u32, len: u32, inclusive: bool, n: ^Node)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; uint16_t f2; uint32_t f3; uint32_t f4; uint32_t f5; } gm_tb1f35qilrmun;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
_Static_assert(sizeof(gm_td7fbab3thbb2) == 40 && _Alignof(gm_td7fbab3thbb2) == 8 && offsetof(gm_td7fbab3thbb2, f0) == 0 && offsetof(gm_td7fbab3thbb2, f1) == 4 && offsetof(gm_td7fbab3thbb2, f2) == 8 && offsetof(gm_td7fbab3thbb2, f3) == 12 && offsetof(gm_td7fbab3thbb2, f4) == 16 && offsetof(gm_td7fbab3thbb2, f5) == 20 && offsetof(gm_td7fbab3thbb2, f6) == 21 && offsetof(gm_td7fbab3thbb2, f7) == 24 && offsetof(gm_td7fbab3thbb2, f8) == 32, "layout of `(at: u32, p: u32, len: u32, lo: u32, hi: u32, has_len: bool, inclusive: bool, esz: u64, n: ^Node)`");
_Static_assert(sizeof(gm_tdi0t3ilv4peg) == 40 && _Alignof(gm_tdi0t3ilv4peg) == 8 && offsetof(gm_tdi0t3ilv4peg, f0) == 0 && offsetof(gm_tdi0t3ilv4peg, f1) == 4 && offsetof(gm_tdi0t3ilv4peg, f2) == 8 && offsetof(gm_tdi0t3ilv4peg, f3) == 16 && offsetof(gm_tdi0t3ilv4peg, f4) == 24 && offsetof(gm_tdi0t3ilv4peg, f5) == 28 && offsetof(gm_tdi0t3ilv4peg, f6) == 32, "layout of `(r: u32, p: u32, i: u32, esz: u64, size: u32, align: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tdqpbd1b4j0lu) == 40 && _Alignof(gm_tdqpbd1b4j0lu) == 8 && offsetof(gm_tdqpbd1b4j0lu, f0) == 0 && offsetof(gm_tdqpbd1b4j0lu, f1) == 4 && offsetof(gm_tdqpbd1b4j0lu, f2) == 8 && offsetof(gm_tdqpbd1b4j0lu, f3) == 16 && offsetof(gm_tdqpbd1b4j0lu, f4) == 20 && offsetof(gm_tdqpbd1b4j0lu, f5) == 24 && offsetof(gm_tdqpbd1b4j0lu, f6) == 32, "layout of `(p: u32, i: u32, esz: u64, size: u32, align: u32, v: u32, n: ^Node)`");
_Static_assert(sizeof(gm_te4o1hd8337m3) == 32 && _Alignof(gm_te4o1hd8337m3) == 8 && offsetof(gm_te4o1hd8337m3, f0) == 0 && offsetof(gm_te4o1hd8337m3, f1) == 1 && offsetof(gm_te4o1hd8337m3, f2) == 2 && offsetof(gm_te4o1hd8337m3, f3) == 4 && offsetof(gm_te4o1hd8337m3, f4) == 8 && offsetof(gm_te4o1hd8337m3, f5) == 12 && offsetof(gm_te4o1hd8337m3, f6) == 16 && offsetof(gm_te4o1hd8337m3, f7) == 24, "layout of `(op: u8, signed: bool, wrap: bool, bits: u32, r: u32, a: u32, b: u32, n: ^Node)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
_Static_assert(sizeof(gm_thbsr19fadfjo) == 48 && _Alignof(gm_thbsr19fadfjo) == 8 && offsetof(gm_thbsr19fadfjo, f0) == 0 && offsetof(gm_thbsr19fadfjo, f1) == 4 && offsetof(gm_thbsr19fadfjo, f2) == 8 && offsetof(gm_thbsr19fadfjo, f3) == 16 && offsetof(gm_thbsr19fadfjo, f4) == 24 && offsetof(gm_thbsr19fadfjo, f5) == 28 && offsetof(gm_thbsr19fadfjo, f6) == 32 && offsetof(gm_thbsr19fadfjo, f7) == 40, "layout of `(p: u32, len: u32, i: u32, esz: u64, size: u32, align: u32, v: u32, n: ^Node)`");
typedef struct { gm_ttovhfee8mf28 f0; gm_ttovhfee8mf28 f1; uint8_t f2; uint8_t p3[3]; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_thji9nptko1bl;
_Static_assert(sizeof(gm_ti4ei62u4i1d9) == 24 && _Alignof(gm_ti4ei62u4i1d9) == 8 && offsetof(gm_ti4ei62u4i1d9, f0) == 0 && offsetof(gm_ti4ei62u4i1d9, f1) == 1 && offsetof(gm_ti4ei62u4i1d9, f2) == 2 && offsetof(gm_ti4ei62u4i1d9, f3) == 4 && offsetof(gm_ti4ei62u4i1d9, f4) == 8 && offsetof(gm_ti4ei62u4i1d9, f5) == 12 && offsetof(gm_ti4ei62u4i1d9, f6) == 16, "layout of `(op: u8, signed: bool, wrap: bool, r: u32, a: u32, b: u32, n: ^Node)`");
typedef struct { gm_ttovhfee8mf28 f0; gm_ttovhfee8mf28 f1; uint32_t f2; uint32_t f3; uint32_t f4; uint8_t p5[4]; void * f5; } gm_tiag95i83438g;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn3qmqcq7vsk9) == 32 && _Alignof(gm_tn3qmqcq7vsk9) == 8 && offsetof(gm_tn3qmqcq7vsk9, f0) == 0 && offsetof(gm_tn3qmqcq7vsk9, f1) == 4 && offsetof(gm_tn3qmqcq7vsk9, f2) == 8 && offsetof(gm_tn3qmqcq7vsk9, f3) == 12 && offsetof(gm_tn3qmqcq7vsk9, f4) == 16 && offsetof(gm_tn3qmqcq7vsk9, f5) == 20 && offsetof(gm_tn3qmqcq7vsk9, f6) == 24, "layout of `(r: u32, levels: u32, local: u32, rel: u32, size: u32, align: u32, n: ^Node)`");
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(u8, u32)`");
typedef struct { gm_tmn7n0n9raou5 f0; uint8_t f1; uint8_t p2[3]; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tufm7evi61pnh;
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[2]; gm_ttovhfee8mf28 f1; gm_ttovhfee8mf28 f2; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_t06kd2nmcgb3u;
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t4t5k7ie8q2ib) == 16 && _Alignof(gm_t4t5k7ie8q2ib) == 4 && offsetof(gm_t4t5k7ie8q2ib, f0) == 0 && offsetof(gm_t4t5k7ie8q2ib, f1) == 8 && offsetof(gm_t4t5k7ie8q2ib, f2) == 12, "layout of `(from: IntW, r: u32, a: u32)`");
typedef struct { uint8_t f0; uint8_t f1; uint8_t p2[2]; uint32_t f2; uint32_t f3; uint32_t f4; uint32_t f5; uint8_t p6[4]; void * f6; uint64_t f7; uint64_t f8; gm_b16_8 f9; uint32_t f10; uint8_t p11[4]; uint64_t f11; void * f12; uint32_t f13; uint8_t p14[4]; gm_th2lqbo77pvsc f14; uint32_t f15; uint8_t p16[4]; void * f16; } gm_t52pnii5v1hm0;
_Static_assert(sizeof(gm_tb1f35qilrmun) == 16 && _Alignof(gm_tb1f35qilrmun) == 4 && offsetof(gm_tb1f35qilrmun, f0) == 0 && offsetof(gm_tb1f35qilrmun, f1) == 1 && offsetof(gm_tb1f35qilrmun, f2) == 2 && offsetof(gm_tb1f35qilrmun, f3) == 4 && offsetof(gm_tb1f35qilrmun, f4) == 8 && offsetof(gm_tb1f35qilrmun, f5) == 12, "layout of `Bc`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t f1; uint8_t p2[1]; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tfd1kqjeh4les;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thji9nptko1bl) == 40 && _Alignof(gm_thji9nptko1bl) == 8 && offsetof(gm_thji9nptko1bl, f0) == 0 && offsetof(gm_thji9nptko1bl, f1) == 8 && offsetof(gm_thji9nptko1bl, f2) == 16 && offsetof(gm_thji9nptko1bl, f3) == 20 && offsetof(gm_thji9nptko1bl, f4) == 24 && offsetof(gm_thji9nptko1bl, f5) == 28 && offsetof(gm_thji9nptko1bl, f6) == 32, "layout of `(t: IntW, shift: IntW, wrap: bool, r: u32, a: u32, b: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tiag95i83438g) == 40 && _Alignof(gm_tiag95i83438g) == 8 && offsetof(gm_tiag95i83438g, f0) == 0 && offsetof(gm_tiag95i83438g, f1) == 8 && offsetof(gm_tiag95i83438g, f2) == 16 && offsetof(gm_tiag95i83438g, f3) == 20 && offsetof(gm_tiag95i83438g, f4) == 24 && offsetof(gm_tiag95i83438g, f5) == 32, "layout of `(t: IntW, shift: IntW, r: u32, a: u32, b: u32, n: ^Node)`");
typedef struct { gm_t15hmfia7l7vj f0; gm_ttovhfee8mf28 f1; gm_ttovhfee8mf28 f2; uint32_t f3; uint32_t f4; } gm_tknqtkodnrrqf;
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[2]; gm_tmn7n0n9raou5 f1; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tnkql1rjn1vbj;
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tufm7evi61pnh) == 24 && _Alignof(gm_tufm7evi61pnh) == 4 && offsetof(gm_tufm7evi61pnh, f0) == 0 && offsetof(gm_tufm7evi61pnh, f1) == 8 && offsetof(gm_tufm7evi61pnh, f2) == 12 && offsetof(gm_tufm7evi61pnh, f3) == 16 && offsetof(gm_tufm7evi61pnh, f4) == 20, "layout of `(how: WordCmp, negated: bool, r: u32, a: u32, b: u32)`");
_Static_assert(sizeof(gm_t06kd2nmcgb3u) == 40 && _Alignof(gm_t06kd2nmcgb3u) == 8 && offsetof(gm_t06kd2nmcgb3u, f0) == 0 && offsetof(gm_t06kd2nmcgb3u, f1) == 4 && offsetof(gm_t06kd2nmcgb3u, f2) == 12 && offsetof(gm_t06kd2nmcgb3u, f3) == 20 && offsetof(gm_t06kd2nmcgb3u, f4) == 24 && offsetof(gm_t06kd2nmcgb3u, f5) == 28 && offsetof(gm_t06kd2nmcgb3u, f6) == 32, "layout of `(op: BinOp, t: IntW, shift: IntW, r: u32, a: u32, b: u32, n: ^Node)`");
_Static_assert(sizeof(gm_t52pnii5v1hm0) == 136 && _Alignof(gm_t52pnii5v1hm0) == 8 && offsetof(gm_t52pnii5v1hm0, f0) == 0 && offsetof(gm_t52pnii5v1hm0, f1) == 1 && offsetof(gm_t52pnii5v1hm0, f2) == 4 && offsetof(gm_t52pnii5v1hm0, f3) == 8 && offsetof(gm_t52pnii5v1hm0, f4) == 12 && offsetof(gm_t52pnii5v1hm0, f5) == 16 && offsetof(gm_t52pnii5v1hm0, f6) == 24 && offsetof(gm_t52pnii5v1hm0, f7) == 32 && offsetof(gm_t52pnii5v1hm0, f8) == 40 && offsetof(gm_t52pnii5v1hm0, f9) == 48 && offsetof(gm_t52pnii5v1hm0, f10) == 64 && offsetof(gm_t52pnii5v1hm0, f11) == 72 && offsetof(gm_t52pnii5v1hm0, f12) == 80 && offsetof(gm_t52pnii5v1hm0, f13) == 88 && offsetof(gm_t52pnii5v1hm0, f14) == 96 && offsetof(gm_t52pnii5v1hm0, f15) == 120 && offsetof(gm_t52pnii5v1hm0, f16) == 128, "layout of `CallSite`");
_Static_assert(sizeof(gm_tfd1kqjeh4les) == 16 && _Alignof(gm_tfd1kqjeh4les) == 4 && offsetof(gm_tfd1kqjeh4les, f0) == 0 && offsetof(gm_tfd1kqjeh4les, f1) == 2 && offsetof(gm_tfd1kqjeh4les, f2) == 4 && offsetof(gm_tfd1kqjeh4les, f3) == 8 && offsetof(gm_tfd1kqjeh4les, f4) == 12, "layout of `(op: BinOp, wide: bool, r: u32, a: u32, b: u32)`");
_Static_assert(sizeof(gm_tknqtkodnrrqf) == 36 && _Alignof(gm_tknqtkodnrrqf) == 4 && offsetof(gm_tknqtkodnrrqf, f0) == 0 && offsetof(gm_tknqtkodnrrqf, f1) == 12 && offsetof(gm_tknqtkodnrrqf, f2) == 20 && offsetof(gm_tknqtkodnrrqf, f3) == 28 && offsetof(gm_tknqtkodnrrqf, f4) == 32, "layout of `(op: Builtin, from: IntW, to: IntW, r: u32, a: u32)`");
_Static_assert(sizeof(gm_tnkql1rjn1vbj) == 24 && _Alignof(gm_tnkql1rjn1vbj) == 4 && offsetof(gm_tnkql1rjn1vbj, f0) == 0 && offsetof(gm_tnkql1rjn1vbj, f1) == 4 && offsetof(gm_tnkql1rjn1vbj, f2) == 12 && offsetof(gm_tnkql1rjn1vbj, f3) == 16 && offsetof(gm_tnkql1rjn1vbj, f4) == 20, "layout of `(op: BinOp, how: WordCmp, r: u32, a: u32, b: u32)`");
struct gm_fr_bc3_m9eakek {
    gm_frame h;
    gm_tb1f35qilrmun ret;
};
struct gm_fr_bc_align_6s4vol1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_bc_at_91tc4br {
    gm_frame h;
    void * ret;
};
struct gm_fr_bc_cmp_hcolbhq {
    gm_frame h;
    gm_tb1f35qilrmun ret;
};
struct gm_fr_bc_free_v10vouf {
    gm_frame h;
    gm_tb1f35qilrmun ret;
};
struct gm_fr_bc_of_ga25123 {
    gm_frame h;
    gm_tknqtkodnrrqf l20; /* x */
    gm_t1lvkimu9u0hv l56; /* x */
    gm_thbsr19fadfjo l57; /* x */
    gm_tdi0t3ilv4peg l58; /* x */
    gm_tdqpbd1b4j0lu l59; /* x */
    gm_tiag95i83438g l61; /* x */
    gm_thji9nptko1bl l62; /* x */
    gm_t06kd2nmcgb3u l63; /* x */
    gm_td7fbab3thbb2 l64; /* x */
    gm_tb1f35qilrmun ret;
};
struct gm_fr_bc_pc_vubo137 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_empty_slice_thu1fog_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fits16_1bnmjva {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fits32_a5qt6pu {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_in_memory_t2cr4s3 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_ld1_adb1ani {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ld2_gce8h7a {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ld4_lj8nmpt {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ld8_ecs41ho {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ldn_94iknnm {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_log2_acbegp6 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_pick_kkl1a7m {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_reads_upvars_gvd5s94 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_st1_aqrj474 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_st2_lkdmkcq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_st4_38u38jn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_st8_6aops52 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_stn_cbrtno6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_view_qalkbv1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_vm_assemble_k5irtcr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_vm_view_fo2var1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_word_size_mu6ni08 {
    gm_frame h;
    uint8_t ret;
};
inline __attribute__((aligned(4))) gm_tb1f35qilrmun gm_f_bc3_m9eakek(gm_t9qkh0rsooc8d a0, uint32_t a1, uint32_t a2, uint32_t a3);
inline __attribute__((aligned(4))) uint8_t gm_f_bc_align_6s4vol1(uint32_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_bc_at_91tc4br(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_tb1f35qilrmun gm_f_bc_cmp_hcolbhq(gm_ts6oqppjh0ba3 a0, gm_t9qkh0rsooc8d a1, gm_t9qkh0rsooc8d a2, uint8_t a3, uint32_t a4, uint32_t a5, uint32_t a6, uint16_t a7);
inline __attribute__((aligned(4))) gm_tb1f35qilrmun gm_f_bc_free_v10vouf(void);
__attribute__((aligned(4))) gm_tb1f35qilrmun gm_f_bc_of_ga25123(void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_bc_pc_vubo137(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_thu1fog_2(void);
inline __attribute__((aligned(4))) uint8_t gm_f_fits16_1bnmjva(uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_fits32_a5qt6pu(uint64_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_5tbvv4o(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_in_memory_t2cr4s3(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld1_adb1ani(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld2_gce8h7a(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld4_lj8nmpt(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld8_ecs41ho(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ldn_94iknnm(void * a0, uint8_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_log2_acbegp6(uint32_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_0sgj1dq(void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_tb1f35qilrmun a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_kjs404n(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1, const void * a2);
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_pick_kkl1a7m(uint8_t a0, gm_t9qkh0rsooc8d a1, gm_t9qkh0rsooc8d a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) uint8_t gm_f_reads_upvars_gvd5s94(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st1_aqrj474(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st2_lkdmkcq(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st4_38u38jn(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st8_6aops52(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_stn_cbrtno6(void * a0, uint8_t a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_vm_assemble_k5irtcr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_vm_view_fo2var1(void * a0, uint64_t a1, uint64_t a2, uint64_t a3, uint8_t a4);
inline __attribute__((aligned(4))) uint8_t gm_f_word_size_mu6ni08(uint64_t a0);
extern const gm_k2n0cj5ifch_t gm_k2n0cj5ifch[1] __attribute__((aligned(8)));
extern const gm_k7a8icolhat_t gm_k7a8icolhat[1] __attribute__((aligned(8)));
extern const gm_kiiubtvdrqu_t gm_kiiubtvdrqu[1] __attribute__((aligned(8)));
extern const gm_kojtndgobcj_t gm_kojtndgobcj[1] __attribute__((aligned(8)));
extern const char gm_src6unagr666v56[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcq7ohh8h77bn7[];
inline __attribute__((aligned(4))) gm_tb1f35qilrmun gm_f_bc3_m9eakek(gm_t9qkh0rsooc8d a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bc3_m9eakek F;
    gm_t9qkh0rsooc8d gm_l0; /* op */
    uint32_t gm_l1; /* a */
    uint32_t gm_l2; /* b */
    uint32_t gm_l3; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 74u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    uint32_t t5 = gm_l3;
    gm_tb1f35qilrmun t6;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t6 + 0), t2);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 1), ((uint8_t)0ULL));
    GM_ST(uint16_t, ((uint8_t *)&t6 + 2), ((uint16_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t6 + 4), t3);
    GM_ST(uint32_t, ((uint8_t *)&t6 + 8), t4);
    GM_ST(uint32_t, ((uint8_t *)&t6 + 12), t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_bc_align_6s4vol1(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bc_align_6s4vol1 F;
    uint32_t gm_l0; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 37u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    uint32_t t2 = gm_l0;
    uint8_t t3 = (t2 > ((uint32_t)0ULL));
    if (t3) {
        uint32_t t4 = gm_l0;
        uint8_t t5 = (t4 <= ((uint32_t)32768ULL));
        gm_l2 = t5;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t6 = gm_l2;
    if (t6) {
        uint32_t t7 = gm_l0;
        uint32_t t8 = gm_l0;
        uint32_t x11 = t8;
        uint32_t r9 = (uint32_t)(x11 - ((uint32_t)1ULL)); bool o10 = r9 > x11;
        if (o10) gm_trap("integer overflow in `-`", gm_src6unagr666v56, 347, 66);
        uint32_t t12 = r9;
        uint32_t t13 = (uint32_t)(t7 & t12);
        uint8_t t14 = ((t13 == ((uint32_t)0ULL)));
        gm_l1 = t14;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t15 = gm_l1;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_bc_at_91tc4br(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bc_at_91tc4br F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* k */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    void * t4 = (void *)(((uint8_t *)t2) + (uintptr_t)t3 * 16);
    void * t5 = t4;
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tb1f35qilrmun gm_f_bc_free_v10vouf(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bc_free_v10vouf F;
    GM_STACK_CHECK_SHALLOW(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9qkh0rsooc8d t2;
    GM_ST(uint8_t, ((uint8_t *)&t2 + 0), ((uint8_t)0ULL));
    gm_tb1f35qilrmun t3;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t3 + 0), t2);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 1), ((uint8_t)0ULL));
    GM_ST(uint16_t, ((uint8_t *)&t3 + 2), ((uint16_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t3 + 4), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t3 + 8), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t3 + 12), ((uint32_t)0ULL));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_bc_pc_vubo137(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bc_pc_vubo137 F;
    void * gm_l0; /* start */
    void * gm_l1; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l1;
    uint64_t t3 = (uintptr_t)t2;
    void * t4 = gm_l0;
    uint64_t t5 = (uintptr_t)t4;
    uint64_t x8 = t3;
    uint64_t r6 = (uint64_t)(x8 - t5); bool o7 = r6 > x8;
    if (o7) gm_trap("integer overflow in `-`", gm_src6unagr666v56, 603, 50);
    uint64_t t9 = r6;
    if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_src6unagr666v56, 603, 49);
    uint64_t t10 = (uint64_t)(t9 / ((uint64_t)16ULL));
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_thu1fog_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_thu1fog_2 F;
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
inline __attribute__((aligned(4))) uint8_t gm_f_fits16_1bnmjva(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fits16_1bnmjva F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 19u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    uint8_t t3 = (t2 <= ((uint64_t)65535ULL));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fits32_a5qt6pu(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fits32_a5qt6pu F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 19u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    uint8_t t3 = (t2 <= ((uint64_t)4294967295ULL));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld1_adb1ani(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ld1_adb1ani F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint64_t t4 = (uint64_t)t3;
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld2_gce8h7a(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ld2_gce8h7a F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint64_t t4 = (uint64_t)t3;
    void * t5 = gm_l0;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1));
    uint64_t t7 = (uint64_t)t6;
    unsigned __int128 n8 = (unsigned __int128)((uint64_t)8ULL);
    if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_src6unagr666v56, 270, 50);
    uint64_t r9 = (uint64_t)((uint64_t)t7 << (int)n8);
    bool o10 = (uint64_t)(r9 >> (int)n8) != t7;
    if (o10) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 270, 50);
    uint64_t t11 = r9;
    uint64_t t12 = (uint64_t)(t4 | t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld4_lj8nmpt(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ld4_lj8nmpt F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint64_t t4 = (uint64_t)t3;
    void * t5 = gm_l0;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1));
    uint64_t t7 = (uint64_t)t6;
    unsigned __int128 n8 = (unsigned __int128)((uint64_t)8ULL);
    if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_src6unagr666v56, 273, 50);
    uint64_t r9 = (uint64_t)((uint64_t)t7 << (int)n8);
    bool o10 = (uint64_t)(r9 >> (int)n8) != t7;
    if (o10) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 273, 50);
    uint64_t t11 = r9;
    uint64_t t12 = (uint64_t)(t4 | t11);
    void * t13 = gm_l0;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)((uint64_t)2ULL) * 1));
    uint64_t t15 = (uint64_t)t14;
    unsigned __int128 n16 = (unsigned __int128)((uint64_t)16ULL);
    if (n16 >= 64) gm_trap_shift((uint64_t)n16, "u64", gm_src6unagr666v56, 273, 69);
    uint64_t r17 = (uint64_t)((uint64_t)t15 << (int)n16);
    bool o18 = (uint64_t)(r17 >> (int)n16) != t15;
    if (o18) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 273, 69);
    uint64_t t19 = r17;
    uint64_t t20 = (uint64_t)(t12 | t19);
    void * t21 = gm_l0;
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)((uint64_t)3ULL) * 1));
    uint64_t t23 = (uint64_t)t22;
    unsigned __int128 n24 = (unsigned __int128)((uint64_t)24ULL);
    if (n24 >= 64) gm_trap_shift((uint64_t)n24, "u64", gm_src6unagr666v56, 273, 89);
    uint64_t r25 = (uint64_t)((uint64_t)t23 << (int)n24);
    bool o26 = (uint64_t)(r25 >> (int)n24) != t23;
    if (o26) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 273, 89);
    uint64_t t27 = r25;
    uint64_t t28 = (uint64_t)(t20 | t27);
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld8_ecs41ho(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ld8_ecs41ho F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint64_t t4 = (uint64_t)t3;
    void * t5 = gm_l0;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1));
    uint64_t t7 = (uint64_t)t6;
    unsigned __int128 n8 = (unsigned __int128)((uint64_t)8ULL);
    if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_src6unagr666v56, 276, 50);
    uint64_t r9 = (uint64_t)((uint64_t)t7 << (int)n8);
    bool o10 = (uint64_t)(r9 >> (int)n8) != t7;
    if (o10) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 50);
    uint64_t t11 = r9;
    uint64_t t12 = (uint64_t)(t4 | t11);
    void * t13 = gm_l0;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)((uint64_t)2ULL) * 1));
    uint64_t t15 = (uint64_t)t14;
    unsigned __int128 n16 = (unsigned __int128)((uint64_t)16ULL);
    if (n16 >= 64) gm_trap_shift((uint64_t)n16, "u64", gm_src6unagr666v56, 276, 69);
    uint64_t r17 = (uint64_t)((uint64_t)t15 << (int)n16);
    bool o18 = (uint64_t)(r17 >> (int)n16) != t15;
    if (o18) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 69);
    uint64_t t19 = r17;
    uint64_t t20 = (uint64_t)(t12 | t19);
    void * t21 = gm_l0;
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)((uint64_t)3ULL) * 1));
    uint64_t t23 = (uint64_t)t22;
    unsigned __int128 n24 = (unsigned __int128)((uint64_t)24ULL);
    if (n24 >= 64) gm_trap_shift((uint64_t)n24, "u64", gm_src6unagr666v56, 276, 89);
    uint64_t r25 = (uint64_t)((uint64_t)t23 << (int)n24);
    bool o26 = (uint64_t)(r25 >> (int)n24) != t23;
    if (o26) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 89);
    uint64_t t27 = r25;
    uint64_t t28 = (uint64_t)(t20 | t27);
    void * t29 = gm_l0;
    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t29) + (uintptr_t)((uint64_t)4ULL) * 1));
    uint64_t t31 = (uint64_t)t30;
    unsigned __int128 n32 = (unsigned __int128)((uint64_t)32ULL);
    if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_src6unagr666v56, 276, 109);
    uint64_t r33 = (uint64_t)((uint64_t)t31 << (int)n32);
    bool o34 = (uint64_t)(r33 >> (int)n32) != t31;
    if (o34) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 109);
    uint64_t t35 = r33;
    uint64_t t36 = (uint64_t)(t28 | t35);
    void * t37 = gm_l0;
    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)t37) + (uintptr_t)((uint64_t)5ULL) * 1));
    uint64_t t39 = (uint64_t)t38;
    unsigned __int128 n40 = (unsigned __int128)((uint64_t)40ULL);
    if (n40 >= 64) gm_trap_shift((uint64_t)n40, "u64", gm_src6unagr666v56, 276, 129);
    uint64_t r41 = (uint64_t)((uint64_t)t39 << (int)n40);
    bool o42 = (uint64_t)(r41 >> (int)n40) != t39;
    if (o42) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 129);
    uint64_t t43 = r41;
    uint64_t t44 = (uint64_t)(t36 | t43);
    void * t45 = gm_l0;
    uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)t45) + (uintptr_t)((uint64_t)6ULL) * 1));
    uint64_t t47 = (uint64_t)t46;
    unsigned __int128 n48 = (unsigned __int128)((uint64_t)48ULL);
    if (n48 >= 64) gm_trap_shift((uint64_t)n48, "u64", gm_src6unagr666v56, 276, 149);
    uint64_t r49 = (uint64_t)((uint64_t)t47 << (int)n48);
    bool o50 = (uint64_t)(r49 >> (int)n48) != t47;
    if (o50) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 149);
    uint64_t t51 = r49;
    uint64_t t52 = (uint64_t)(t44 | t51);
    void * t53 = gm_l0;
    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)t53) + (uintptr_t)((uint64_t)7ULL) * 1));
    uint64_t t55 = (uint64_t)t54;
    unsigned __int128 n56 = (unsigned __int128)((uint64_t)56ULL);
    if (n56 >= 64) gm_trap_shift((uint64_t)n56, "u64", gm_src6unagr666v56, 276, 169);
    uint64_t r57 = (uint64_t)((uint64_t)t55 << (int)n56);
    bool o58 = (uint64_t)(r57 >> (int)n56) != t55;
    if (o58) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 169);
    uint64_t t59 = r57;
    uint64_t t60 = (uint64_t)(t52 | t59);
    F.ret = t60;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ldn_94iknnm(void * a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ldn_94iknnm F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* size */
    GM_STACK_CHECK_SHALLOW(&F, 143u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    uint64_t gm_l3;
    uint64_t gm_l4;
    uint8_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint8_t)8ULL)));
    if (t3) {
        void * t4 = gm_l0;
        uint64_t t5 = gm_f_ld8_ecs41ho(t4);
        gm_l2 = t5;
    } else {
        uint8_t t6 = gm_l1;
        uint8_t t7 = ((t6 == ((uint8_t)4ULL)));
        if (t7) {
            void * t8 = gm_l0;
            uint64_t t9 = gm_f_ld4_lj8nmpt(t8);
            gm_l3 = t9;
        } else {
            uint8_t t10 = gm_l1;
            uint8_t t11 = ((t10 == ((uint8_t)1ULL)));
            if (t11) {
                void * t12 = gm_l0;
                uint64_t t13 = gm_f_ld1_adb1ani(t12);
                gm_l4 = t13;
            } else {
                void * t14 = gm_l0;
                uint64_t t15 = gm_f_ld2_gce8h7a(t14);
                gm_l4 = t15;
            }
            uint64_t t16 = gm_l4;
            gm_l3 = t16;
        }
        uint64_t t17 = gm_l3;
        gm_l2 = t17;
    }
    uint64_t t18 = gm_l2;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_log2_acbegp6(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_log2_acbegp6 F;
    uint32_t gm_l0; /* v */
    uint8_t gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint8_t)0ULL);
    {
        for (;;) {
            uint8_t t5 = gm_l1;
            uint32_t t6 = (uint32_t)t5;
            unsigned __int128 n7 = (unsigned __int128)t6;
            if (n7 >= 32) gm_trap_shift((uint64_t)n7, "u32", gm_src6unagr666v56, 328, 12);
            uint32_t r8 = (uint32_t)((uint32_t)((uint32_t)1ULL) << (int)n7);
            bool o9 = (uint32_t)(r8 >> (int)n7) != ((uint32_t)1ULL);
            if (o9) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 328, 12);
            uint32_t t10 = r8;
            uint32_t t11 = gm_l0;
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint8_t t13 = gm_l1;
                uint8_t r14; bool o15 = __builtin_add_overflow(t13, ((uint8_t)1ULL), &r14);
                if (o15) gm_trap("integer overflow in `+`", gm_src6unagr666v56, 328, 36);
                uint8_t t16 = r14;
                gm_l1 = t16;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t17 = gm_l1;
    F.ret = t17;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_pick_kkl1a7m(uint8_t a0, gm_t9qkh0rsooc8d a1, gm_t9qkh0rsooc8d a2, gm_t9qkh0rsooc8d a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pick_kkl1a7m F;
    uint8_t gm_l0; /* op */
    gm_t9qkh0rsooc8d gm_l1; /* add */
    gm_t9qkh0rsooc8d gm_l2; /* sub */
    gm_t9qkh0rsooc8d gm_l3; /* mul */
    GM_STACK_CHECK_SHALLOW(&F, 17u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9qkh0rsooc8d gm_l4;
    gm_t9qkh0rsooc8d gm_l5;
    uint8_t t2 = gm_l0;
    uint8_t t3 = ((t2 == ((uint8_t)0ULL)));
    if (t3) {
        gm_t9qkh0rsooc8d t4 = gm_l1;
        gm_l4 = t4;
    } else {
        uint8_t t5 = gm_l0;
        uint8_t t6 = ((t5 == ((uint8_t)1ULL)));
        if (t6) {
            gm_t9qkh0rsooc8d t7 = gm_l2;
            gm_l5 = t7;
        } else {
            gm_t9qkh0rsooc8d t8 = gm_l3;
            gm_l5 = t8;
        }
        gm_t9qkh0rsooc8d t9 = gm_l5;
        gm_l4 = t9;
    }
    gm_t9qkh0rsooc8d t10 = gm_l4;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st1_aqrj474(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st1_aqrj474 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    if (!((uint64_t)(t3) <= 255ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 279, 38);
    uint8_t t4 = (uint8_t)t3;
    GM_ST(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1), t4);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st2_lkdmkcq(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st2_lkdmkcq F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint8_t t4 = (uint8_t)t3;
    GM_ST(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1), t4);
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    unsigned __int128 n7 = (unsigned __int128)((uint64_t)8ULL);
    if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_src6unagr666v56, 284, 13);
    uint64_t t8 = (uint64_t)(t6 >> (int)n7);
    uint8_t t9 = (uint8_t)t8;
    GM_ST(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st4_38u38jn(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st4_38u38jn F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint8_t t4 = (uint8_t)t3;
    GM_ST(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1), t4);
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    unsigned __int128 n7 = (unsigned __int128)((uint64_t)8ULL);
    if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_src6unagr666v56, 290, 13);
    uint64_t t8 = (uint64_t)(t6 >> (int)n7);
    uint8_t t9 = (uint8_t)t8;
    GM_ST(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1), t9);
    void * t10 = gm_l0;
    uint64_t t11 = gm_l1;
    unsigned __int128 n12 = (unsigned __int128)((uint64_t)16ULL);
    if (n12 >= 64) gm_trap_shift((uint64_t)n12, "u64", gm_src6unagr666v56, 291, 13);
    uint64_t t13 = (uint64_t)(t11 >> (int)n12);
    uint8_t t14 = (uint8_t)t13;
    GM_ST(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)2ULL) * 1), t14);
    void * t15 = gm_l0;
    uint64_t t16 = gm_l1;
    unsigned __int128 n17 = (unsigned __int128)((uint64_t)24ULL);
    if (n17 >= 64) gm_trap_shift((uint64_t)n17, "u64", gm_src6unagr666v56, 292, 13);
    uint64_t t18 = (uint64_t)(t16 >> (int)n17);
    uint8_t t19 = (uint8_t)t18;
    GM_ST(uint8_t, (((uint8_t *)t15) + (uintptr_t)((uint64_t)3ULL) * 1), t19);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st8_6aops52(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st8_6aops52 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint8_t t4 = (uint8_t)t3;
    GM_ST(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1), t4);
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    unsigned __int128 n7 = (unsigned __int128)((uint64_t)8ULL);
    if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_src6unagr666v56, 298, 13);
    uint64_t t8 = (uint64_t)(t6 >> (int)n7);
    uint8_t t9 = (uint8_t)t8;
    GM_ST(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1), t9);
    void * t10 = gm_l0;
    uint64_t t11 = gm_l1;
    unsigned __int128 n12 = (unsigned __int128)((uint64_t)16ULL);
    if (n12 >= 64) gm_trap_shift((uint64_t)n12, "u64", gm_src6unagr666v56, 299, 13);
    uint64_t t13 = (uint64_t)(t11 >> (int)n12);
    uint8_t t14 = (uint8_t)t13;
    GM_ST(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)2ULL) * 1), t14);
    void * t15 = gm_l0;
    uint64_t t16 = gm_l1;
    unsigned __int128 n17 = (unsigned __int128)((uint64_t)24ULL);
    if (n17 >= 64) gm_trap_shift((uint64_t)n17, "u64", gm_src6unagr666v56, 300, 13);
    uint64_t t18 = (uint64_t)(t16 >> (int)n17);
    uint8_t t19 = (uint8_t)t18;
    GM_ST(uint8_t, (((uint8_t *)t15) + (uintptr_t)((uint64_t)3ULL) * 1), t19);
    void * t20 = gm_l0;
    uint64_t t21 = gm_l1;
    unsigned __int128 n22 = (unsigned __int128)((uint64_t)32ULL);
    if (n22 >= 64) gm_trap_shift((uint64_t)n22, "u64", gm_src6unagr666v56, 301, 13);
    uint64_t t23 = (uint64_t)(t21 >> (int)n22);
    uint8_t t24 = (uint8_t)t23;
    GM_ST(uint8_t, (((uint8_t *)t20) + (uintptr_t)((uint64_t)4ULL) * 1), t24);
    void * t25 = gm_l0;
    uint64_t t26 = gm_l1;
    unsigned __int128 n27 = (unsigned __int128)((uint64_t)40ULL);
    if (n27 >= 64) gm_trap_shift((uint64_t)n27, "u64", gm_src6unagr666v56, 302, 13);
    uint64_t t28 = (uint64_t)(t26 >> (int)n27);
    uint8_t t29 = (uint8_t)t28;
    GM_ST(uint8_t, (((uint8_t *)t25) + (uintptr_t)((uint64_t)5ULL) * 1), t29);
    void * t30 = gm_l0;
    uint64_t t31 = gm_l1;
    unsigned __int128 n32 = (unsigned __int128)((uint64_t)48ULL);
    if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_src6unagr666v56, 303, 13);
    uint64_t t33 = (uint64_t)(t31 >> (int)n32);
    uint8_t t34 = (uint8_t)t33;
    GM_ST(uint8_t, (((uint8_t *)t30) + (uintptr_t)((uint64_t)6ULL) * 1), t34);
    void * t35 = gm_l0;
    uint64_t t36 = gm_l1;
    unsigned __int128 n37 = (unsigned __int128)((uint64_t)56ULL);
    if (n37 >= 64) gm_trap_shift((uint64_t)n37, "u64", gm_src6unagr666v56, 304, 13);
    uint64_t t38 = (uint64_t)(t36 >> (int)n37);
    uint8_t t39 = (uint8_t)t38;
    GM_ST(uint8_t, (((uint8_t *)t35) + (uintptr_t)((uint64_t)7ULL) * 1), t39);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_stn_cbrtno6(void * a0, uint8_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stn_cbrtno6 F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* size */
    uint64_t gm_l2; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 87u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint8_t)8ULL)));
    if (t3) {
        void * t4 = gm_l0;
        uint64_t t5 = gm_l2;
        gm_f_st8_6aops52(t4, t5);
    } else {
        uint8_t t6 = gm_l1;
        uint8_t t7 = ((t6 == ((uint8_t)4ULL)));
        if (t7) {
            void * t8 = gm_l0;
            uint64_t t9 = gm_l2;
            gm_f_st4_38u38jn(t8, t9);
        } else {
            uint8_t t10 = gm_l1;
            uint8_t t11 = ((t10 == ((uint8_t)1ULL)));
            if (t11) {
                void * t12 = gm_l0;
                uint64_t t13 = gm_l2;
                gm_f_st1_aqrj474(t12, t13);
            } else {
                void * t14 = gm_l0;
                uint64_t t15 = gm_l2;
                gm_f_st2_lkdmkcq(t14, t15);
            }
        }
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_view_qalkbv1 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint8_t gm_l3; /* write */
    uint64_t gm_l4; /* p */
    void * gm_l5; /* pg */
    void * gm_l6; /* ss */
    uint64_t gm_l7; /* rel */
    uint64_t gm_l8; /* i */
    void * gm_l9; /* s */
    uint64_t gm_l10; /* off */
    GM_STACK_CHECK_SHALLOW(&F, 514u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 40));
    uint64_t t5 = (uint64_t)((uint64_t)t2 - (uint64_t)t4);
    unsigned __int128 n6 = (unsigned __int128)((uint64_t)12ULL);
    if (n6 >= 64) gm_trap_shift((uint64_t)n6, "u64", gm_srcq7ohh8h77bn7, 209, 10);
    uint64_t t7 = (uint64_t)(t5 >> (int)n6);
    gm_l4 = t7;
    uint64_t t8 = gm_l4;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
    uint64_t t11 = (uint64_t)t10;
    uint8_t t12 = (t8 >= t11);
    if (t12) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    uint64_t t15 = gm_l4;
    uint64_t t16 = gm_f_us_cuv01fp(t15);
    void * t17 = (void *)(((uint8_t *)t14) + (uintptr_t)t16 * 32);
    gm_l5 = t17;
    void * t18 = gm_l5;
    uint8_t t19 = (uint8_t)(GM_LD(void *, ((uint8_t *)t18)) != 0);
    if (t19) {
        void * t20 = GM_LD(void *, ((uint8_t *)t18));
        gm_l6 = t20;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    void * t22 = gm_l5;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 8));
    uint64_t x26 = t21;
    uint64_t r24 = (uint64_t)(x26 - t23); bool o25 = r24 > x26;
    if (o25) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 213, 12);
    uint64_t t27 = r24;
    gm_l7 = t27;
    uint64_t t28 = gm_l7;
    void * t29 = gm_l5;
    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 16));
    unsigned __int128 n31 = (unsigned __int128)t30;
    if (n31 >= 64) gm_trap_shift((uint64_t)n31, "u64", gm_srcq7ohh8h77bn7, 214, 10);
    uint64_t t32 = (uint64_t)(t28 >> (int)n31);
    gm_l8 = t32;
    void * t33 = gm_l6;
    uint64_t t34 = gm_l8;
    uint64_t t35 = gm_f_us_cuv01fp(t34);
    void * t36 = (void *)(((uint8_t *)t33) + (uintptr_t)t35 * 24);
    gm_l9 = t36;
    uint64_t t37 = gm_l7;
    uint64_t t38 = gm_l8;
    void * t39 = gm_l5;
    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
    unsigned __int128 n41 = (unsigned __int128)t40;
    if (n41 >= 64) gm_trap_shift((uint64_t)n41, "u64", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t r42 = (uint64_t)((uint64_t)t38 << (int)n41);
    bool o43 = (uint64_t)(r42 >> (int)n41) != t38;
    if (o43) gm_trap("integer overflow in `<<`", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t t44 = r42;
    uint64_t x47 = t37;
    uint64_t r45 = (uint64_t)(x47 - t44); bool o46 = r45 > x47;
    if (o46) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 216, 12);
    uint64_t t48 = r45;
    gm_l10 = t48;
    void * t49 = gm_l9;
    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t49) + 17));
    uint8_t t51 = (uint8_t)!t50;
    if (t51) {
        gm_l13 = ((uint8_t)1);
    } else {
        uint64_t t52 = gm_l2;
        void * t53 = gm_l9;
        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 8));
        uint8_t t55 = (t52 > t54);
        gm_l13 = t55;
    }
    uint8_t t56 = gm_l13;
    if (t56) {
        gm_l12 = ((uint8_t)1);
    } else {
        uint64_t t57 = gm_l10;
        void * t58 = gm_l9;
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t58) + 8));
        uint64_t t60 = gm_l2;
        uint64_t x63 = t59;
        uint64_t r61 = (uint64_t)(x63 - t60); bool o62 = r61 > x63;
        if (o62) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 217, 44);
        uint64_t t64 = r61;
        uint8_t t65 = (t57 > t64);
        gm_l12 = t65;
    }
    uint8_t t66 = gm_l12;
    if (t66) {
        gm_l11 = ((uint8_t)1);
    } else {
        uint8_t t67 = gm_l3;
        if (t67) {
            void * t68 = gm_l9;
            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t68) + 18));
            uint8_t t70 = (uint8_t)!t69;
            gm_l14 = t70;
        } else {
            gm_l14 = ((uint8_t)0);
        }
        uint8_t t71 = gm_l14;
        gm_l11 = t71;
    }
    uint8_t t72 = gm_l11;
    if (t72) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t73 = gm_l9;
    void * t74 = GM_LD(void *, ((uint8_t *)t73));
    uint64_t t75 = gm_l10;
    uint64_t t76 = gm_f_us_cuv01fp(t75);
    void * t77 = (void *)(((uint8_t *)t74) + (uintptr_t)t76 * 1);
    void * t78 = t77;
    F.ret = t78;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_vm_view_fo2var1(void * a0, uint64_t a1, uint64_t a2, uint64_t a3, uint8_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_vm_view_fo2var1 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* size */
    uint64_t gm_l3; /* align */
    uint8_t gm_l4; /* write */
    GM_STACK_CHECK_SHALLOW(&F, 123u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l3;
    uint64_t x6 = t3;
    uint64_t r4 = (uint64_t)(x6 - ((uint64_t)1ULL)); bool o5 = r4 > x6;
    if (o5) gm_trap("integer overflow in `-`", gm_src6unagr666v56, 321, 16);
    uint64_t t7 = r4;
    uint64_t t8 = (uint64_t)(t2 & t7);
    uint8_t t9 = (!(t8 == ((uint64_t)0ULL)));
    if (t9) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t10 = gm_l0;
    void * t11 = (void *)(((uint8_t *)t10) + 112);
    uint64_t t12 = gm_l1;
    uint64_t t13 = gm_l2;
    uint8_t t14 = gm_l4;
    void * t15 = gm_f_view_qalkbv1(t11, t12, t13, t14);
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_word_size_mu6ni08(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_word_size_mu6ni08 F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint64_t t2 = gm_l0;
    uint8_t t3 = ((t2 == ((uint64_t)1ULL)));
    if (t3) {
        gm_l3 = ((uint8_t)1);
    } else {
        uint64_t t4 = gm_l0;
        uint8_t t5 = ((t4 == ((uint64_t)2ULL)));
        gm_l3 = t5;
    }
    uint8_t t6 = gm_l3;
    if (t6) {
        gm_l2 = ((uint8_t)1);
    } else {
        uint64_t t7 = gm_l0;
        uint8_t t8 = ((t7 == ((uint64_t)4ULL)));
        gm_l2 = t8;
    }
    uint8_t t9 = gm_l2;
    if (t9) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint64_t t10 = gm_l0;
        uint8_t t11 = ((t10 == ((uint64_t)8ULL)));
        gm_l1 = t11;
    }
    uint8_t t12 = gm_l1;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_tb1f35qilrmun gm_f_bc3_m9eakek(gm_t9qkh0rsooc8d a0, uint32_t a1, uint32_t a2, uint32_t a3);
extern __attribute__((aligned(4))) uint8_t gm_f_bc_align_6s4vol1(uint32_t a0);
extern __attribute__((aligned(4))) void * gm_f_bc_at_91tc4br(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_tb1f35qilrmun gm_f_bc_cmp_hcolbhq(gm_ts6oqppjh0ba3 a0, gm_t9qkh0rsooc8d a1, gm_t9qkh0rsooc8d a2, uint8_t a3, uint32_t a4, uint32_t a5, uint32_t a6, uint16_t a7) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bc_cmp_hcolbhq F;
    gm_ts6oqppjh0ba3 gm_l0; /* op */
    gm_t9qkh0rsooc8d gm_l1; /* lt */
    gm_t9qkh0rsooc8d gm_l2; /* le */
    uint8_t gm_l3; /* jump */
    uint32_t gm_l4; /* a */
    uint32_t gm_l5; /* b */
    uint32_t gm_l6; /* r */
    uint16_t gm_l7; /* w */
    uint8_t gm_l8; /* swap */
    gm_t9qkh0rsooc8d gm_l9; /* which */
    uint32_t gm_l10; /* x */
    uint32_t gm_l11; /* y */
    GM_STACK_CHECK_SHALLOW(&F, 172u);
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
    uint8_t gm_l12;
    uint8_t gm_l13;
    gm_ts6oqppjh0ba3 t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)&t2) + 0));
    uint8_t t4 = (uint8_t)((t3 == ((uint8_t)12ULL)));
    gm_ts6oqppjh0ba3 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)12ULL));
    if (t4) {
        gm_l12 = ((uint8_t)1);
    } else {
        gm_ts6oqppjh0ba3 t6 = gm_l0;
        uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
        uint8_t t8 = (uint8_t)((t7 == ((uint8_t)13ULL)));
        gm_ts6oqppjh0ba3 t9;
        GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)13ULL));
        gm_l12 = t8;
    }
    uint8_t t10 = gm_l12;
    gm_l8 = t10;
    gm_ts6oqppjh0ba3 t11 = gm_l0;
    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
    uint8_t t13 = (uint8_t)((t12 == ((uint8_t)10ULL)));
    gm_ts6oqppjh0ba3 t14;
    GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)10ULL));
    if (t13) {
        gm_l13 = ((uint8_t)1);
    } else {
        gm_ts6oqppjh0ba3 t15 = gm_l0;
        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&t15) + 0));
        uint8_t t17 = (uint8_t)((t16 == ((uint8_t)12ULL)));
        gm_ts6oqppjh0ba3 t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)12ULL));
        gm_l13 = t17;
    }
    uint8_t t19 = gm_l13;
    if (t19) {
        gm_t9qkh0rsooc8d t20 = gm_l1;
        gm_l9 = t20;
    } else {
        gm_t9qkh0rsooc8d t21 = gm_l2;
        gm_l9 = t21;
    }
    uint8_t t22 = gm_l8;
    if (t22) {
        uint32_t t23 = gm_l5;
        gm_l10 = t23;
    } else {
        uint32_t t24 = gm_l4;
        gm_l10 = t24;
    }
    uint8_t t25 = gm_l8;
    if (t25) {
        uint32_t t26 = gm_l4;
        gm_l11 = t26;
    } else {
        uint32_t t27 = gm_l5;
        gm_l11 = t27;
    }
    uint8_t t28 = gm_l3;
    if (t28) {
        gm_t9qkh0rsooc8d t29 = gm_l9;
        uint16_t t30 = gm_l7;
        uint32_t t31 = gm_l10;
        uint32_t t32 = gm_l11;
        uint32_t t33 = gm_l6;
        gm_tb1f35qilrmun t34;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 0), t29);
        GM_ST(uint8_t, ((uint8_t *)&t34 + 1), ((uint8_t)0ULL));
        GM_ST(uint16_t, ((uint8_t *)&t34 + 2), t30);
        GM_ST(uint32_t, ((uint8_t *)&t34 + 4), t31);
        GM_ST(uint32_t, ((uint8_t *)&t34 + 8), t32);
        GM_ST(uint32_t, ((uint8_t *)&t34 + 12), t33);
        F.ret = t34;
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t35 = gm_l9;
    uint16_t t36 = gm_l7;
    uint32_t t37 = gm_l6;
    uint32_t t38 = gm_l10;
    uint32_t t39 = gm_l11;
    gm_tb1f35qilrmun t40;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 0), t35);
    GM_ST(uint8_t, ((uint8_t *)&t40 + 1), ((uint8_t)0ULL));
    GM_ST(uint16_t, ((uint8_t *)&t40 + 2), t36);
    GM_ST(uint32_t, ((uint8_t *)&t40 + 4), t37);
    GM_ST(uint32_t, ((uint8_t *)&t40 + 8), t38);
    GM_ST(uint32_t, ((uint8_t *)&t40 + 12), t39);
    F.ret = t40;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_tb1f35qilrmun gm_f_bc_free_v10vouf(void);
__attribute__((aligned(4))) gm_tb1f35qilrmun gm_f_bc_of_ga25123(void * a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bc_of_ga25123 F;
    void * gm_l0; /* i */
    uint8_t gm_l1; /* words */
    uint32_t gm_l2; /* r */
    uint64_t gm_l3; /* v */
    uint32_t gm_l4; /* r */
    uint32_t gm_l5; /* x */
    gm_ti4ei62u4i1d9 gm_l6; /* x */
    gm_t9qkh0rsooc8d gm_l7; /* op */
    gm_te4o1hd8337m3 gm_l8; /* x */
    gm_t9qkh0rsooc8d gm_l9; /* op */
    gm_tfd1kqjeh4les gm_l10; /* x */
    gm_t9qkh0rsooc8d gm_l11; /* op */
    uint8_t gm_l12; /* op */
    uint32_t gm_l13; /* r */
    uint32_t gm_l14; /* a */
    uint32_t gm_l15; /* b */
    uint32_t gm_l16; /* r */
    uint64_t gm_l17; /* k */
    uint32_t gm_l18; /* r */
    uint32_t gm_l19; /* x */
    gm_t4t5k7ie8q2ib gm_l21; /* x */
    gm_tnkql1rjn1vbj gm_l22; /* x */
    uint32_t gm_l23; /* bits */
    gm_tnkql1rjn1vbj gm_l24; /* x */
    uint32_t gm_l25; /* bits */
    gm_tufm7evi61pnh gm_l26; /* x */
    gm_tufm7evi61pnh gm_l27; /* x */
    uint32_t gm_l28; /* to */
    uint32_t gm_l29; /* r */
    uint32_t gm_l30; /* to */
    uint32_t gm_l31; /* r */
    uint32_t gm_l32; /* to */
    uint32_t gm_l33; /* to */
    uint32_t gm_l34; /* r */
    uint32_t gm_l35; /* at */
    uint32_t gm_l36; /* size */
    uint32_t gm_l37; /* r */
    uint32_t gm_l38; /* at */
    uint32_t gm_l39; /* size */
    uint32_t gm_l40; /* at */
    uint32_t gm_l41; /* size */
    uint32_t gm_l42; /* v */
    uint32_t gm_l43; /* at */
    uint32_t gm_l44; /* size */
    uint32_t gm_l45; /* r */
    uint32_t gm_l46; /* r */
    uint32_t gm_l47; /* at */
    uint32_t gm_l48; /* d */
    uint32_t gm_l49; /* size */
    uint32_t gm_l50; /* at */
    uint32_t gm_l51; /* d */
    uint32_t gm_l52; /* size */
    uint32_t gm_l53; /* v */
    gm_t04llc5uen0qo gm_l54; /* x */
    gm_t04llc5uen0qo gm_l55; /* x */
    gm_t4h1llua034m2 gm_l60; /* x */
    uint8_t gm_l65; /* flags */
    uint32_t gm_l66; /* ri */
    uint32_t gm_l67; /* len */
    gm_t6cngq8lhim84 gm_l68; /* x */
    uint32_t gm_l69; /* r */
    uint64_t gm_l70; /* align */
    gm_t04llc5uen0qo gm_l71; /* x */
    gm_t04llc5uen0qo gm_l72; /* x */
    uint32_t gm_l73; /* d */
    uint32_t gm_l74; /* src */
    uint32_t gm_l75; /* size */
    uint32_t gm_l76; /* at */
    uint32_t gm_l77; /* size */
    gm_tn3qmqcq7vsk9 gm_l78; /* x */
    gm_tn3qmqcq7vsk9 gm_l79; /* x */
    uint32_t gm_l80; /* r */
    uint32_t gm_l81; /* at */
    uint32_t gm_l82; /* size */
    GM_STACK_CHECK_SHALLOW(&F, 4447u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tb1f35qilrmun gm_l83;
    gm_t9qkh0rsooc8d gm_l84;
    gm_t9qkh0rsooc8d gm_l85;
    gm_t9qkh0rsooc8d gm_l86;
    gm_t9qkh0rsooc8d gm_l87;
    uint16_t gm_l88;
    gm_tb1f35qilrmun gm_l89;
    gm_tb1f35qilrmun gm_l90;
    gm_tb1f35qilrmun gm_l91;
    gm_t9qkh0rsooc8d gm_l92;
    gm_tb1f35qilrmun gm_l93;
    gm_t9qkh0rsooc8d gm_l94;
    uint8_t gm_l95;
    gm_t9qkh0rsooc8d gm_l96;
    gm_t9qkh0rsooc8d gm_l97;
    gm_t9qkh0rsooc8d gm_l98;
    uint8_t gm_l99;
    gm_t9qkh0rsooc8d gm_l100;
    gm_t9qkh0rsooc8d gm_l101;
    gm_t9qkh0rsooc8d gm_l102;
    uint8_t gm_l103;
    gm_t9qkh0rsooc8d gm_l104;
    gm_t9qkh0rsooc8d gm_l105;
    gm_t9qkh0rsooc8d gm_l106;
    uint8_t gm_l107;
    gm_t9qkh0rsooc8d gm_l108;
    gm_t9qkh0rsooc8d gm_l109;
    gm_t9qkh0rsooc8d gm_l110;
    uint8_t gm_l111;
    uint8_t gm_l112;
    uint8_t gm_l113;
    uint8_t gm_l114;
    gm_t9qkh0rsooc8d gm_l115;
    gm_t9qkh0rsooc8d gm_l116;
    gm_t9qkh0rsooc8d gm_l117;
    uint8_t gm_l118;
    uint8_t gm_l119;
    gm_t9qkh0rsooc8d gm_l120;
    gm_t9qkh0rsooc8d gm_l121;
    gm_t9qkh0rsooc8d gm_l122;
    uint8_t gm_l123;
    uint8_t gm_l124;
    uint8_t gm_l125;
    uint8_t gm_l126;
    uint8_t gm_l127;
    uint8_t gm_l128;
    uint8_t gm_l129;
    uint8_t gm_l130;
    uint8_t gm_l131;
    uint8_t gm_l132;
    uint8_t gm_l133;
    uint8_t gm_l134;
    uint8_t gm_l135;
    uint8_t gm_l136;
    gm_t9qkh0rsooc8d gm_l137;
    gm_t9qkh0rsooc8d gm_l138;
    gm_t9qkh0rsooc8d gm_l139;
    gm_t9qkh0rsooc8d gm_l140;
    uint8_t gm_l141;
    uint8_t gm_l142;
    uint8_t gm_l143;
    uint8_t gm_l144;
    uint8_t gm_l145;
    uint8_t gm_l146;
    uint8_t gm_l147;
    uint8_t gm_l148;
    uint8_t gm_l149;
    uint32_t gm_l150;
    uint8_t gm_l151;
    uint8_t gm_l152;
    uint8_t gm_l153;
    uint8_t gm_l154;
    uint8_t gm_l155;
    uint8_t gm_l156;
    uint8_t gm_l157;
    uint8_t gm_l158;
    {
        void * t101 = gm_l0;
        {
            {
                {
                    uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t103 = (uint8_t)(t102 == ((uint8_t)0ULL));
                    if (!t103) {
                        goto gm_lb2;
                    }
                    uint32_t t104 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l2 = t104;
                    uint64_t t105 = GM_LD(uint64_t, ((((uint8_t *)t101) + 8) + 8));
                    gm_l3 = t105;
                    uint32_t t106 = gm_l2;
                    uint64_t t107 = gm_l3;
                    uint64_t t108 = (uint64_t)(t107 & ((uint64_t)4294967295ULL));
                    gm_t9qkh0rsooc8d t109;
                    GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)3ULL));
                    uint32_t t110 = (uint32_t)t108;
                    uint64_t t111 = gm_l3;
                    unsigned __int128 n112 = (unsigned __int128)((uint64_t)32ULL);
                    if (n112 >= 64) gm_trap_shift((uint64_t)n112, "u64", gm_src6unagr666v56, 364, 62);
                    uint64_t t113 = (uint64_t)(t111 >> (int)n112);
                    uint32_t t114 = (uint32_t)t113;
                    gm_tb1f35qilrmun t115 = gm_f_bc3_m9eakek(t109, t106, t110, t114);
                    gm_l83 = t115;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t117 = (uint8_t)(t116 == ((uint8_t)67ULL));
                    if (!t117) {
                        goto gm_lb3;
                    }
                    uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l4 = t118;
                    uint32_t t119 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l5 = t119;
                    uint32_t t120 = gm_l4;
                    uint32_t t121 = gm_l5;
                    gm_t9qkh0rsooc8d t122;
                    GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)2ULL));
                    gm_tb1f35qilrmun t123 = gm_f_bc3_m9eakek(t122, t120, t121, ((uint32_t)0ULL));
                    gm_l83 = t123;
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)21ULL));
                    if (!t125) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&gm_l6), (((uint8_t *)t101) + 8), 24);
                    uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 2));
                    if (t126) {
                        uint8_t t127 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
                        gm_t9qkh0rsooc8d t128;
                        GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)10ULL));
                        gm_t9qkh0rsooc8d t129;
                        GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)11ULL));
                        gm_t9qkh0rsooc8d t130;
                        GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)12ULL));
                        gm_t9qkh0rsooc8d t131 = gm_f_pick_kkl1a7m(t127, t128, t129, t130);
                        gm_l7 = t131;
                    } else {
                        uint8_t t132 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 1));
                        if (t132) {
                            uint8_t t133 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
                            gm_t9qkh0rsooc8d t134;
                            GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)4ULL));
                            gm_t9qkh0rsooc8d t135;
                            GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)5ULL));
                            gm_t9qkh0rsooc8d t136;
                            GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)6ULL));
                            gm_t9qkh0rsooc8d t137 = gm_f_pick_kkl1a7m(t133, t134, t135, t136);
                            gm_l84 = t137;
                        } else {
                            uint8_t t138 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
                            gm_t9qkh0rsooc8d t139;
                            GM_ST(uint8_t, ((uint8_t *)&t139 + 0), ((uint8_t)7ULL));
                            gm_t9qkh0rsooc8d t140;
                            GM_ST(uint8_t, ((uint8_t *)&t140 + 0), ((uint8_t)8ULL));
                            gm_t9qkh0rsooc8d t141;
                            GM_ST(uint8_t, ((uint8_t *)&t141 + 0), ((uint8_t)9ULL));
                            gm_t9qkh0rsooc8d t142 = gm_f_pick_kkl1a7m(t138, t139, t140, t141);
                            gm_l84 = t142;
                        }
                        gm_t9qkh0rsooc8d t143 = gm_l84;
                        gm_l7 = t143;
                    }
                    gm_t9qkh0rsooc8d t144 = gm_l7;
                    uint32_t t145 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 4));
                    uint32_t t146 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
                    uint32_t t147 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 12));
                    gm_tb1f35qilrmun t148 = gm_f_bc3_m9eakek(t144, t145, t146, t147);
                    gm_l83 = t148;
                    goto gm_lb1;
                }
gm_lb4:;
            }
            {
                {
                    uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t150 = (uint8_t)(t149 == ((uint8_t)22ULL));
                    if (!t150) {
                        goto gm_lb5;
                    }
                    memmove(((uint8_t *)&gm_l8), (((uint8_t *)t101) + 8), 32);
                    uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 2));
                    if (t151) {
                        uint8_t t152 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
                        gm_t9qkh0rsooc8d t153;
                        GM_ST(uint8_t, ((uint8_t *)&t153 + 0), ((uint8_t)19ULL));
                        gm_t9qkh0rsooc8d t154;
                        GM_ST(uint8_t, ((uint8_t *)&t154 + 0), ((uint8_t)20ULL));
                        gm_t9qkh0rsooc8d t155;
                        GM_ST(uint8_t, ((uint8_t *)&t155 + 0), ((uint8_t)21ULL));
                        gm_t9qkh0rsooc8d t156 = gm_f_pick_kkl1a7m(t152, t153, t154, t155);
                        gm_l9 = t156;
                    } else {
                        uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 1));
                        if (t157) {
                            uint8_t t158 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
                            gm_t9qkh0rsooc8d t159;
                            GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)13ULL));
                            gm_t9qkh0rsooc8d t160;
                            GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)14ULL));
                            gm_t9qkh0rsooc8d t161;
                            GM_ST(uint8_t, ((uint8_t *)&t161 + 0), ((uint8_t)15ULL));
                            gm_t9qkh0rsooc8d t162 = gm_f_pick_kkl1a7m(t158, t159, t160, t161);
                            gm_l85 = t162;
                        } else {
                            uint8_t t163 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
                            gm_t9qkh0rsooc8d t164;
                            GM_ST(uint8_t, ((uint8_t *)&t164 + 0), ((uint8_t)16ULL));
                            gm_t9qkh0rsooc8d t165;
                            GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)17ULL));
                            gm_t9qkh0rsooc8d t166;
                            GM_ST(uint8_t, ((uint8_t *)&t166 + 0), ((uint8_t)18ULL));
                            gm_t9qkh0rsooc8d t167 = gm_f_pick_kkl1a7m(t163, t164, t165, t166);
                            gm_l85 = t167;
                        }
                        gm_t9qkh0rsooc8d t168 = gm_l85;
                        gm_l9 = t168;
                    }
                    gm_t9qkh0rsooc8d t169 = gm_l9;
                    uint32_t t170 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
                    if (!((uint64_t)(t170) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 372, 29);
                    uint16_t t171 = (uint16_t)t170;
                    uint32_t t172 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
                    uint32_t t173 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
                    uint32_t t174 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 16));
                    gm_tb1f35qilrmun t175;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t175 + 0), t169);
                    GM_ST(uint8_t, ((uint8_t *)&t175 + 1), ((uint8_t)0ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t175 + 2), t171);
                    GM_ST(uint32_t, ((uint8_t *)&t175 + 4), t172);
                    GM_ST(uint32_t, ((uint8_t *)&t175 + 8), t173);
                    GM_ST(uint32_t, ((uint8_t *)&t175 + 12), t174);
                    gm_l83 = t175;
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t176 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t177 = (uint8_t)(t176 == ((uint8_t)33ULL));
                    if (!t177) {
                        goto gm_lb6;
                    }
                    gm_tfd1kqjeh4les t178 = GM_LD(gm_tfd1kqjeh4les, (((uint8_t *)t101) + 8));
                    gm_l10 = t178;
                    uint8_t t179 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 2));
                    uint8_t t180 = (uint8_t)!t179;
                    if (t180) {
                        gm_tb1f35qilrmun t181 = gm_f_bc_free_v10vouf();
                        F.ret = t181;
                        goto gm_fret;
                    }
                    {
                        {
                            uint8_t t182 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                            uint8_t t183 = (uint8_t)(t182 == ((uint8_t)0ULL));
                            if (!t183) {
                                goto gm_lb8;
                            }
                            gm_t9qkh0rsooc8d t184;
                            GM_ST(uint8_t, ((uint8_t *)&t184 + 0), ((uint8_t)22ULL));
                            gm_l11 = t184;
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            uint8_t t185 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                            uint8_t t186 = (uint8_t)(t185 == ((uint8_t)1ULL));
                            if (!t186) {
                                goto gm_lb9;
                            }
                            gm_t9qkh0rsooc8d t187;
                            GM_ST(uint8_t, ((uint8_t *)&t187 + 0), ((uint8_t)23ULL));
                            gm_l11 = t187;
                            goto gm_lb7;
                        }
gm_lb9:;
                        {
                            uint8_t t188 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                            uint8_t t189 = (uint8_t)(t188 == ((uint8_t)2ULL));
                            if (!t189) {
                                goto gm_lb10;
                            }
                            gm_t9qkh0rsooc8d t190;
                            GM_ST(uint8_t, ((uint8_t *)&t190 + 0), ((uint8_t)24ULL));
                            gm_l11 = t190;
                            goto gm_lb7;
                        }
gm_lb10:;
                        {
                            gm_t9qkh0rsooc8d t191;
                            GM_ST(uint8_t, ((uint8_t *)&t191 + 0), ((uint8_t)25ULL));
                            gm_l11 = t191;
                            goto gm_lb7;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 376, 20);
                    }
gm_lb7:;
                    gm_t9qkh0rsooc8d t192 = gm_l11;
                    uint32_t t193 = GM_LD(uint32_t, (((uint8_t *)&gm_l10) + 4));
                    uint32_t t194 = GM_LD(uint32_t, (((uint8_t *)&gm_l10) + 8));
                    uint32_t t195 = GM_LD(uint32_t, (((uint8_t *)&gm_l10) + 12));
                    gm_tb1f35qilrmun t196 = gm_f_bc3_m9eakek(t192, t193, t194, t195);
                    gm_l83 = t196;
                    goto gm_lb1;
                }
gm_lb6:;
            }
            {
                {
                    uint8_t t197 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t198 = (uint8_t)(t197 == ((uint8_t)8ULL));
                    if (!t198) {
                        goto gm_lb12;
                    }
                    uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)t101) + 8));
                    gm_l12 = t199;
                    uint32_t t200 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l13 = t200;
                    uint32_t t201 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 8));
                    gm_l14 = t201;
                    uint32_t t202 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 12));
                    gm_l15 = t202;
                    uint8_t t203 = gm_l12;
                    uint8_t t204 = ((t203 == ((uint8_t)0ULL)));
                    if (t204) {
                        gm_t9qkh0rsooc8d t205;
                        GM_ST(uint8_t, ((uint8_t *)&t205 + 0), ((uint8_t)26ULL));
                        gm_l86 = t205;
                    } else {
                        uint8_t t206 = gm_l12;
                        uint8_t t207 = ((t206 == ((uint8_t)1ULL)));
                        if (t207) {
                            gm_t9qkh0rsooc8d t208;
                            GM_ST(uint8_t, ((uint8_t *)&t208 + 0), ((uint8_t)27ULL));
                            gm_l87 = t208;
                        } else {
                            gm_t9qkh0rsooc8d t209;
                            GM_ST(uint8_t, ((uint8_t *)&t209 + 0), ((uint8_t)28ULL));
                            gm_l87 = t209;
                        }
                        gm_t9qkh0rsooc8d t210 = gm_l87;
                        gm_l86 = t210;
                    }
                    gm_t9qkh0rsooc8d t211 = gm_l86;
                    uint32_t t212 = gm_l13;
                    uint32_t t213 = gm_l14;
                    uint32_t t214 = gm_l15;
                    gm_tb1f35qilrmun t215 = gm_f_bc3_m9eakek(t211, t212, t213, t214);
                    gm_l83 = t215;
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    uint8_t t216 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t217 = (uint8_t)(t216 == ((uint8_t)19ULL));
                    if (!t217) {
                        goto gm_lb13;
                    }
                    uint32_t t218 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l16 = t218;
                    uint64_t t219 = GM_LD(uint64_t, ((((uint8_t *)t101) + 8) + 8));
                    gm_l17 = t219;
                    uint32_t t220 = gm_l16;
                    uint64_t t221 = gm_l17;
                    uint64_t t222 = (uint64_t)(t221 & ((uint64_t)4294967295ULL));
                    gm_t9qkh0rsooc8d t223;
                    GM_ST(uint8_t, ((uint8_t *)&t223 + 0), ((uint8_t)29ULL));
                    uint32_t t224 = (uint32_t)t222;
                    uint64_t t225 = gm_l17;
                    unsigned __int128 n226 = (unsigned __int128)((uint64_t)32ULL);
                    if (n226 >= 64) gm_trap_shift((uint64_t)n226, "u64", gm_src6unagr666v56, 385, 64);
                    uint64_t t227 = (uint64_t)(t225 >> (int)n226);
                    uint32_t t228 = (uint32_t)t227;
                    gm_tb1f35qilrmun t229 = gm_f_bc3_m9eakek(t223, t220, t224, t228);
                    gm_l83 = t229;
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t231 = (uint8_t)(t230 == ((uint8_t)28ULL));
                    if (!t231) {
                        goto gm_lb14;
                    }
                    uint32_t t232 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l18 = t232;
                    uint32_t t233 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l19 = t233;
                    uint32_t t234 = gm_l18;
                    uint32_t t235 = gm_l19;
                    gm_t9qkh0rsooc8d t236;
                    GM_ST(uint8_t, ((uint8_t *)&t236 + 0), ((uint8_t)30ULL));
                    gm_tb1f35qilrmun t237 = gm_f_bc3_m9eakek(t236, t234, t235, ((uint32_t)0ULL));
                    gm_l83 = t237;
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t238 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t239 = (uint8_t)(t238 == ((uint8_t)30ULL));
                    if (!t239) {
                        goto gm_lb15;
                    }
                    memmove(((uint8_t *)&F.l20), (((uint8_t *)t101) + 8), 36);
                    gm_t15hmfia7l7vj t240 = GM_LD(gm_t15hmfia7l7vj, ((uint8_t *)&F.l20));
                    uint8_t t241 = GM_LD(uint8_t, (((uint8_t *)&t240) + 0));
                    uint8_t t242 = (uint8_t)((t241 == ((uint8_t)7ULL)));
                    gm_t15hmfia7l7vj t243;
                    GM_ST(uint8_t, (uint8_t *)&t243 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t243 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t243 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t243 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t243 + 0), ((uint8_t)7ULL));
                    if (t242) {
                        gm_tb1f35qilrmun t244 = gm_f_bc_free_v10vouf();
                        F.ret = t244;
                        goto gm_fret;
                    }
                    uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)&F.l20) + 12));
                    if (t245) {
                        uint32_t t246 = GM_LD(uint32_t, ((((uint8_t *)&F.l20) + 12) + 4));
                        gm_t9qkh0rsooc8d t247;
                        GM_ST(uint8_t, ((uint8_t *)&t247 + 0), ((uint8_t)33ULL));
                        if (!((uint64_t)(t246) <= 255ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 389, 52);
                        uint8_t t248 = (uint8_t)t246;
                        uint32_t t249 = GM_LD(uint32_t, ((((uint8_t *)&F.l20) + 20) + 4));
                        if (!((uint64_t)(t249) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 389, 75);
                        uint16_t t250 = (uint16_t)t249;
                        uint32_t t251 = GM_LD(uint32_t, (((uint8_t *)&F.l20) + 28));
                        uint32_t t252 = GM_LD(uint32_t, (((uint8_t *)&F.l20) + 32));
                        gm_tb1f35qilrmun t253;
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t253 + 0), t247);
                        GM_ST(uint8_t, ((uint8_t *)&t253 + 1), t248);
                        GM_ST(uint16_t, ((uint8_t *)&t253 + 2), t250);
                        GM_ST(uint32_t, ((uint8_t *)&t253 + 4), t251);
                        GM_ST(uint32_t, ((uint8_t *)&t253 + 8), t252);
                        GM_ST(uint32_t, ((uint8_t *)&t253 + 12), ((uint32_t)0ULL));
                        F.ret = t253;
                        goto gm_fret;
                    }
                    uint32_t t254 = GM_LD(uint32_t, ((((uint8_t *)&F.l20) + 20) + 4));
                    gm_t9qkh0rsooc8d t255;
                    GM_ST(uint8_t, ((uint8_t *)&t255 + 0), ((uint8_t)32ULL));
                    if (!((uint64_t)(t254) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 390, 32);
                    uint16_t t256 = (uint16_t)t254;
                    uint32_t t257 = GM_LD(uint32_t, (((uint8_t *)&F.l20) + 28));
                    uint32_t t258 = GM_LD(uint32_t, (((uint8_t *)&F.l20) + 32));
                    gm_tb1f35qilrmun t259;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t259 + 0), t255);
                    GM_ST(uint8_t, ((uint8_t *)&t259 + 1), ((uint8_t)0ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t259 + 2), t256);
                    GM_ST(uint32_t, ((uint8_t *)&t259 + 4), t257);
                    GM_ST(uint32_t, ((uint8_t *)&t259 + 8), t258);
                    GM_ST(uint32_t, ((uint8_t *)&t259 + 12), ((uint32_t)0ULL));
                    gm_l83 = t259;
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t260 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t261 = (uint8_t)(t260 == ((uint8_t)31ULL));
                    if (!t261) {
                        goto gm_lb16;
                    }
                    gm_t4t5k7ie8q2ib t262 = GM_LD(gm_t4t5k7ie8q2ib, (((uint8_t *)t101) + 8));
                    gm_l21 = t262;
                    uint32_t t263 = GM_LD(uint32_t, (((uint8_t *)&gm_l21) + 4));
                    gm_t9qkh0rsooc8d t264;
                    GM_ST(uint8_t, ((uint8_t *)&t264 + 0), ((uint8_t)31ULL));
                    if (!((uint64_t)(t263) <= 255ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 392, 37);
                    uint8_t t265 = (uint8_t)t263;
                    uint8_t t266 = GM_LD(uint8_t, ((uint8_t *)&gm_l21));
                    if (t266) {
                        gm_l88 = ((uint16_t)1ULL);
                    } else {
                        gm_l88 = ((uint16_t)0ULL);
                    }
                    uint16_t t267 = gm_l88;
                    uint32_t t268 = GM_LD(uint32_t, (((uint8_t *)&gm_l21) + 8));
                    uint32_t t269 = GM_LD(uint32_t, (((uint8_t *)&gm_l21) + 12));
                    gm_tb1f35qilrmun t270;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t270 + 0), t264);
                    GM_ST(uint8_t, ((uint8_t *)&t270 + 1), t265);
                    GM_ST(uint16_t, ((uint8_t *)&t270 + 2), t267);
                    GM_ST(uint32_t, ((uint8_t *)&t270 + 4), t268);
                    GM_ST(uint32_t, ((uint8_t *)&t270 + 8), t269);
                    GM_ST(uint32_t, ((uint8_t *)&t270 + 12), ((uint32_t)0ULL));
                    gm_l83 = t270;
                    goto gm_lb1;
                }
gm_lb16:;
                {
                    uint8_t t271 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t272 = (uint8_t)(t271 == ((uint8_t)26ULL));
                    if (!t272) {
                        goto gm_lb17;
                    }
                    memmove(((uint8_t *)&gm_l22), (((uint8_t *)t101) + 8), 24);
                    {
                        {
                            uint8_t t273 = GM_LD(uint8_t, ((((uint8_t *)&gm_l22) + 4) + 0));
                            uint8_t t274 = (uint8_t)(t273 == ((uint8_t)0ULL));
                            if (!t274) {
                                goto gm_lb19;
                            }
                            gm_ts6oqppjh0ba3 t275 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l22));
                            uint32_t t276 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 16));
                            uint32_t t277 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 20));
                            uint32_t t278 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 12));
                            gm_t9qkh0rsooc8d t279;
                            GM_ST(uint8_t, ((uint8_t *)&t279 + 0), ((uint8_t)34ULL));
                            gm_t9qkh0rsooc8d t280;
                            GM_ST(uint8_t, ((uint8_t *)&t280 + 0), ((uint8_t)35ULL));
                            gm_tb1f35qilrmun t281 = gm_f_bc_cmp_hcolbhq(t275, t279, t280, ((uint8_t)0), t276, t277, t278, ((uint16_t)0ULL));
                            gm_l89 = t281;
                            goto gm_lb18;
                        }
gm_lb19:;
                        {
                            uint8_t t282 = GM_LD(uint8_t, ((((uint8_t *)&gm_l22) + 4) + 0));
                            uint8_t t283 = (uint8_t)(t282 == ((uint8_t)1ULL));
                            if (!t283) {
                                goto gm_lb20;
                            }
                            uint32_t t284 = GM_LD(uint32_t, ((((uint8_t *)&gm_l22) + 4) + 4));
                            gm_l23 = t284;
                            uint32_t t285 = gm_l23;
                            uint8_t t286 = ((t285 == ((uint32_t)64ULL)));
                            if (t286) {
                                gm_ts6oqppjh0ba3 t287 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l22));
                                uint32_t t288 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 16));
                                uint32_t t289 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 20));
                                uint32_t t290 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 12));
                                gm_t9qkh0rsooc8d t291;
                                GM_ST(uint8_t, ((uint8_t *)&t291 + 0), ((uint8_t)36ULL));
                                gm_t9qkh0rsooc8d t292;
                                GM_ST(uint8_t, ((uint8_t *)&t292 + 0), ((uint8_t)37ULL));
                                gm_tb1f35qilrmun t293 = gm_f_bc_cmp_hcolbhq(t287, t291, t292, ((uint8_t)0), t288, t289, t290, ((uint16_t)0ULL));
                                F.ret = t293;
                                goto gm_fret;
                            }
                            gm_ts6oqppjh0ba3 t294 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l22));
                            uint32_t t295 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 16));
                            uint32_t t296 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 20));
                            uint32_t t297 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 12));
                            uint32_t t298 = gm_l23;
                            gm_t9qkh0rsooc8d t299;
                            GM_ST(uint8_t, ((uint8_t *)&t299 + 0), ((uint8_t)38ULL));
                            gm_t9qkh0rsooc8d t300;
                            GM_ST(uint8_t, ((uint8_t *)&t300 + 0), ((uint8_t)39ULL));
                            if (!((uint64_t)(t298) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 397, 60);
                            uint16_t t301 = (uint16_t)t298;
                            gm_tb1f35qilrmun t302 = gm_f_bc_cmp_hcolbhq(t294, t299, t300, ((uint8_t)0), t295, t296, t297, t301);
                            gm_l89 = t302;
                            goto gm_lb18;
                        }
gm_lb20:;
                        {
                            uint8_t t303 = GM_LD(uint8_t, ((((uint8_t *)&gm_l22) + 4) + 0));
                            uint8_t t304 = (uint8_t)(t303 == ((uint8_t)3ULL));
                            if (!t304) {
                                goto gm_lb21;
                            }
                            gm_ts6oqppjh0ba3 t305 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l22));
                            uint32_t t306 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 16));
                            uint32_t t307 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 20));
                            uint32_t t308 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 12));
                            gm_t9qkh0rsooc8d t309;
                            GM_ST(uint8_t, ((uint8_t *)&t309 + 0), ((uint8_t)40ULL));
                            gm_t9qkh0rsooc8d t310;
                            GM_ST(uint8_t, ((uint8_t *)&t310 + 0), ((uint8_t)41ULL));
                            gm_tb1f35qilrmun t311 = gm_f_bc_cmp_hcolbhq(t305, t309, t310, ((uint8_t)0), t306, t307, t308, ((uint16_t)0ULL));
                            gm_l89 = t311;
                            goto gm_lb18;
                        }
gm_lb21:;
                        {
                            gm_tb1f35qilrmun t312 = gm_f_bc_free_v10vouf();
                            gm_l89 = t312;
                            goto gm_lb18;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 393, 16);
                    }
gm_lb18:;
                    gm_tb1f35qilrmun t313 = gm_l89;
                    gm_l83 = t313;
                    goto gm_lb1;
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t314 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t315 = (uint8_t)(t314 == ((uint8_t)24ULL));
                    if (!t315) {
                        goto gm_lb23;
                    }
                    memmove(((uint8_t *)&gm_l24), (((uint8_t *)t101) + 8), 24);
                    {
                        {
                            uint8_t t316 = GM_LD(uint8_t, ((((uint8_t *)&gm_l24) + 4) + 0));
                            uint8_t t317 = (uint8_t)(t316 == ((uint8_t)0ULL));
                            if (!t317) {
                                goto gm_lb25;
                            }
                            gm_ts6oqppjh0ba3 t318 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l24));
                            uint32_t t319 = GM_LD(uint32_t, (((uint8_t *)&gm_l24) + 12));
                            uint32_t t320 = GM_LD(uint32_t, (((uint8_t *)&gm_l24) + 16));
                            uint32_t t321 = GM_LD(uint32_t, (((uint8_t *)&gm_l24) + 20));
                            gm_t9qkh0rsooc8d t322;
                            GM_ST(uint8_t, ((uint8_t *)&t322 + 0), ((uint8_t)44ULL));
                            gm_t9qkh0rsooc8d t323;
                            GM_ST(uint8_t, ((uint8_t *)&t323 + 0), ((uint8_t)45ULL));
                            gm_tb1f35qilrmun t324 = gm_f_bc_cmp_hcolbhq(t318, t322, t323, ((uint8_t)1), t319, t320, t321, ((uint16_t)0ULL));
                            gm_l90 = t324;
                            goto gm_lb24;
                        }
gm_lb25:;
                        {
                            uint8_t t325 = GM_LD(uint8_t, ((((uint8_t *)&gm_l24) + 4) + 0));
                            uint8_t t326 = (uint8_t)(t325 == ((uint8_t)1ULL));
                            if (!t326) {
                                goto gm_lb26;
                            }
                            uint32_t t327 = GM_LD(uint32_t, ((((uint8_t *)&gm_l24) + 4) + 4));
                            gm_l25 = t327;
                            uint32_t t328 = gm_l25;
                            uint8_t t329 = ((t328 == ((uint32_t)64ULL)));
                            if (t329) {
                                gm_ts6oqppjh0ba3 t330 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l24));
                                uint32_t t331 = GM_LD(uint32_t, (((uint8_t *)&gm_l24) + 12));
                                uint32_t t332 = GM_LD(uint32_t, (((uint8_t *)&gm_l24) + 16));
                                uint32_t t333 = GM_LD(uint32_t, (((uint8_t *)&gm_l24) + 20));
                                gm_t9qkh0rsooc8d t334;
                                GM_ST(uint8_t, ((uint8_t *)&t334 + 0), ((uint8_t)46ULL));
                                gm_t9qkh0rsooc8d t335;
                                GM_ST(uint8_t, ((uint8_t *)&t335 + 0), ((uint8_t)47ULL));
                                gm_tb1f35qilrmun t336 = gm_f_bc_cmp_hcolbhq(t330, t334, t335, ((uint8_t)1), t331, t332, t333, ((uint16_t)0ULL));
                                F.ret = t336;
                                goto gm_fret;
                            }
                            gm_ts6oqppjh0ba3 t337 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l24));
                            uint32_t t338 = GM_LD(uint32_t, (((uint8_t *)&gm_l24) + 12));
                            uint32_t t339 = GM_LD(uint32_t, (((uint8_t *)&gm_l24) + 16));
                            uint32_t t340 = GM_LD(uint32_t, (((uint8_t *)&gm_l24) + 20));
                            uint32_t t341 = gm_l25;
                            gm_t9qkh0rsooc8d t342;
                            GM_ST(uint8_t, ((uint8_t *)&t342 + 0), ((uint8_t)48ULL));
                            gm_t9qkh0rsooc8d t343;
                            GM_ST(uint8_t, ((uint8_t *)&t343 + 0), ((uint8_t)49ULL));
                            if (!((uint64_t)(t341) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 406, 62);
                            uint16_t t344 = (uint16_t)t341;
                            gm_tb1f35qilrmun t345 = gm_f_bc_cmp_hcolbhq(t337, t342, t343, ((uint8_t)1), t338, t339, t340, t344);
                            gm_l90 = t345;
                            goto gm_lb24;
                        }
gm_lb26:;
                        {
                            uint8_t t346 = GM_LD(uint8_t, ((((uint8_t *)&gm_l24) + 4) + 0));
                            uint8_t t347 = (uint8_t)(t346 == ((uint8_t)3ULL));
                            if (!t347) {
                                goto gm_lb27;
                            }
                            gm_ts6oqppjh0ba3 t348 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l24));
                            uint32_t t349 = GM_LD(uint32_t, (((uint8_t *)&gm_l24) + 12));
                            uint32_t t350 = GM_LD(uint32_t, (((uint8_t *)&gm_l24) + 16));
                            uint32_t t351 = GM_LD(uint32_t, (((uint8_t *)&gm_l24) + 20));
                            gm_t9qkh0rsooc8d t352;
                            GM_ST(uint8_t, ((uint8_t *)&t352 + 0), ((uint8_t)50ULL));
                            gm_t9qkh0rsooc8d t353;
                            GM_ST(uint8_t, ((uint8_t *)&t353 + 0), ((uint8_t)51ULL));
                            gm_tb1f35qilrmun t354 = gm_f_bc_cmp_hcolbhq(t348, t352, t353, ((uint8_t)1), t349, t350, t351, ((uint16_t)0ULL));
                            gm_l90 = t354;
                            goto gm_lb24;
                        }
gm_lb27:;
                        {
                            gm_tb1f35qilrmun t355 = gm_f_bc_free_v10vouf();
                            gm_l90 = t355;
                            goto gm_lb24;
                        }
gm_lb28:;
                        gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 402, 17);
                    }
gm_lb24:;
                    gm_tb1f35qilrmun t356 = gm_l90;
                    gm_l83 = t356;
                    goto gm_lb1;
                }
gm_lb23:;
            }
            {
                {
                    uint8_t t357 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t358 = (uint8_t)(t357 == ((uint8_t)27ULL));
                    if (!t358) {
                        goto gm_lb29;
                    }
                    memmove(((uint8_t *)&gm_l26), (((uint8_t *)t101) + 8), 24);
                    {
                        {
                            {
                                {
                                    uint8_t t359 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                    uint8_t t360 = (uint8_t)(t359 == ((uint8_t)0ULL));
                                    if (!t360) {
                                        goto gm_lb33;
                                    }
                                    goto gm_lb32;
                                }
gm_lb33:;
                                {
                                    uint8_t t361 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                    uint8_t t362 = (uint8_t)(t361 == ((uint8_t)1ULL));
                                    if (!t362) {
                                        goto gm_lb34;
                                    }
                                    goto gm_lb32;
                                }
gm_lb34:;
                                goto gm_lb31;
                            }
gm_lb32:;
                            uint8_t t363 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 8));
                            if (t363) {
                                gm_t9qkh0rsooc8d t364;
                                GM_ST(uint8_t, ((uint8_t *)&t364 + 0), ((uint8_t)43ULL));
                                gm_l92 = t364;
                            } else {
                                gm_t9qkh0rsooc8d t365;
                                GM_ST(uint8_t, ((uint8_t *)&t365 + 0), ((uint8_t)42ULL));
                                gm_l92 = t365;
                            }
                            gm_t9qkh0rsooc8d t366 = gm_l92;
                            uint32_t t367 = GM_LD(uint32_t, (((uint8_t *)&gm_l26) + 12));
                            uint32_t t368 = GM_LD(uint32_t, (((uint8_t *)&gm_l26) + 16));
                            uint32_t t369 = GM_LD(uint32_t, (((uint8_t *)&gm_l26) + 20));
                            gm_tb1f35qilrmun t370 = gm_f_bc3_m9eakek(t366, t367, t368, t369);
                            gm_l91 = t370;
                            goto gm_lb30;
                        }
gm_lb31:;
                        {
                            gm_tb1f35qilrmun t371 = gm_f_bc_free_v10vouf();
                            gm_l91 = t371;
                            goto gm_lb30;
                        }
gm_lb35:;
                        gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 411, 16);
                    }
gm_lb30:;
                    gm_tb1f35qilrmun t372 = gm_l91;
                    gm_l83 = t372;
                    goto gm_lb1;
                }
gm_lb29:;
                {
                    uint8_t t373 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t374 = (uint8_t)(t373 == ((uint8_t)25ULL));
                    if (!t374) {
                        goto gm_lb36;
                    }
                    memmove(((uint8_t *)&gm_l27), (((uint8_t *)t101) + 8), 24);
                    {
                        {
                            {
                                {
                                    uint8_t t375 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                                    uint8_t t376 = (uint8_t)(t375 == ((uint8_t)0ULL));
                                    if (!t376) {
                                        goto gm_lb40;
                                    }
                                    goto gm_lb39;
                                }
gm_lb40:;
                                {
                                    uint8_t t377 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                                    uint8_t t378 = (uint8_t)(t377 == ((uint8_t)1ULL));
                                    if (!t378) {
                                        goto gm_lb41;
                                    }
                                    goto gm_lb39;
                                }
gm_lb41:;
                                goto gm_lb38;
                            }
gm_lb39:;
                            uint8_t t379 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 8));
                            if (t379) {
                                gm_t9qkh0rsooc8d t380;
                                GM_ST(uint8_t, ((uint8_t *)&t380 + 0), ((uint8_t)52ULL));
                                gm_l94 = t380;
                            } else {
                                gm_t9qkh0rsooc8d t381;
                                GM_ST(uint8_t, ((uint8_t *)&t381 + 0), ((uint8_t)53ULL));
                                gm_l94 = t381;
                            }
                            gm_t9qkh0rsooc8d t382 = gm_l94;
                            uint32_t t383 = GM_LD(uint32_t, (((uint8_t *)&gm_l27) + 12));
                            uint32_t t384 = GM_LD(uint32_t, (((uint8_t *)&gm_l27) + 16));
                            uint32_t t385 = GM_LD(uint32_t, (((uint8_t *)&gm_l27) + 20));
                            gm_tb1f35qilrmun t386 = gm_f_bc3_m9eakek(t382, t383, t384, t385);
                            gm_l93 = t386;
                            goto gm_lb37;
                        }
gm_lb38:;
                        {
                            gm_tb1f35qilrmun t387 = gm_f_bc_free_v10vouf();
                            gm_l93 = t387;
                            goto gm_lb37;
                        }
gm_lb42:;
                        gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 416, 16);
                    }
gm_lb37:;
                    gm_tb1f35qilrmun t388 = gm_l93;
                    gm_l83 = t388;
                    goto gm_lb1;
                }
gm_lb36:;
            }
            {
                {
                    uint8_t t389 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t390 = (uint8_t)(t389 == ((uint8_t)34ULL));
                    if (!t390) {
                        goto gm_lb43;
                    }
                    uint32_t t391 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l28 = t391;
                    uint32_t t392 = gm_l28;
                    gm_t9qkh0rsooc8d t393;
                    GM_ST(uint8_t, ((uint8_t *)&t393 + 0), ((uint8_t)54ULL));
                    gm_tb1f35qilrmun t394 = gm_f_bc3_m9eakek(t393, t392, ((uint32_t)0ULL), ((uint32_t)0ULL));
                    gm_l83 = t394;
                    goto gm_lb1;
                }
gm_lb43:;
                {
                    uint8_t t395 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t396 = (uint8_t)(t395 == ((uint8_t)35ULL));
                    if (!t396) {
                        goto gm_lb44;
                    }
                    uint32_t t397 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l29 = t397;
                    uint32_t t398 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l30 = t398;
                    uint32_t t399 = gm_l29;
                    uint32_t t400 = gm_l30;
                    gm_t9qkh0rsooc8d t401;
                    GM_ST(uint8_t, ((uint8_t *)&t401 + 0), ((uint8_t)55ULL));
                    gm_tb1f35qilrmun t402 = gm_f_bc3_m9eakek(t401, t399, ((uint32_t)0ULL), t400);
                    gm_l83 = t402;
                    goto gm_lb1;
                }
gm_lb44:;
                {
                    uint8_t t403 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t404 = (uint8_t)(t403 == ((uint8_t)36ULL));
                    if (!t404) {
                        goto gm_lb45;
                    }
                    uint32_t t405 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l31 = t405;
                    uint32_t t406 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l32 = t406;
                    uint32_t t407 = gm_l31;
                    uint32_t t408 = gm_l32;
                    gm_t9qkh0rsooc8d t409;
                    GM_ST(uint8_t, ((uint8_t *)&t409 + 0), ((uint8_t)56ULL));
                    gm_tb1f35qilrmun t410 = gm_f_bc3_m9eakek(t409, t407, ((uint32_t)0ULL), t408);
                    gm_l83 = t410;
                    goto gm_lb1;
                }
gm_lb45:;
                {
                    uint8_t t411 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t412 = (uint8_t)(t411 == ((uint8_t)74ULL));
                    if (!t412) {
                        goto gm_lb46;
                    }
                    uint32_t t413 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l33 = t413;
                    uint32_t t414 = gm_l33;
                    gm_t9qkh0rsooc8d t415;
                    GM_ST(uint8_t, ((uint8_t *)&t415 + 0), ((uint8_t)57ULL));
                    gm_tb1f35qilrmun t416 = gm_f_bc3_m9eakek(t415, t414, ((uint32_t)0ULL), ((uint32_t)0ULL));
                    gm_l83 = t416;
                    goto gm_lb1;
                }
gm_lb46:;
                {
                    uint8_t t417 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t418 = (uint8_t)(t417 == ((uint8_t)3ULL));
                    if (!t418) {
                        goto gm_lb47;
                    }
                    uint32_t t419 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l34 = t419;
                    uint32_t t420 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l35 = t420;
                    uint32_t t421 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 8));
                    gm_l36 = t421;
                    uint8_t t422 = gm_l1;
                    uint8_t t423 = (uint8_t)!t422;
                    if (t423) {
                        gm_l95 = ((uint8_t)1);
                    } else {
                        uint32_t t424 = gm_l36;
                        uint64_t t425 = (uint64_t)t424;
                        uint8_t t426 = gm_f_word_size_mu6ni08(t425);
                        uint8_t t427 = (uint8_t)!t426;
                        gm_l95 = t427;
                    }
                    uint8_t t428 = gm_l95;
                    if (t428) {
                        gm_tb1f35qilrmun t429 = gm_f_bc_free_v10vouf();
                        F.ret = t429;
                        goto gm_fret;
                    }
                    uint32_t t430 = gm_l36;
                    uint8_t t431 = ((t430 == ((uint32_t)8ULL)));
                    if (t431) {
                        gm_t9qkh0rsooc8d t432;
                        GM_ST(uint8_t, ((uint8_t *)&t432 + 0), ((uint8_t)61ULL));
                        gm_l96 = t432;
                    } else {
                        uint32_t t433 = gm_l36;
                        uint8_t t434 = ((t433 == ((uint32_t)4ULL)));
                        if (t434) {
                            gm_t9qkh0rsooc8d t435;
                            GM_ST(uint8_t, ((uint8_t *)&t435 + 0), ((uint8_t)60ULL));
                            gm_l97 = t435;
                        } else {
                            uint32_t t436 = gm_l36;
                            uint8_t t437 = ((t436 == ((uint32_t)1ULL)));
                            if (t437) {
                                gm_t9qkh0rsooc8d t438;
                                GM_ST(uint8_t, ((uint8_t *)&t438 + 0), ((uint8_t)58ULL));
                                gm_l98 = t438;
                            } else {
                                gm_t9qkh0rsooc8d t439;
                                GM_ST(uint8_t, ((uint8_t *)&t439 + 0), ((uint8_t)59ULL));
                                gm_l98 = t439;
                            }
                            gm_t9qkh0rsooc8d t440 = gm_l98;
                            gm_l97 = t440;
                        }
                        gm_t9qkh0rsooc8d t441 = gm_l97;
                        gm_l96 = t441;
                    }
                    gm_t9qkh0rsooc8d t442 = gm_l96;
                    uint32_t t443 = gm_l34;
                    uint32_t t444 = gm_l35;
                    gm_tb1f35qilrmun t445 = gm_f_bc3_m9eakek(t442, t443, t444, ((uint32_t)0ULL));
                    gm_l83 = t445;
                    goto gm_lb1;
                }
gm_lb47:;
            }
            {
                {
                    uint8_t t446 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t447 = (uint8_t)(t446 == ((uint8_t)61ULL));
                    if (!t447) {
                        goto gm_lb48;
                    }
                    uint32_t t448 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l37 = t448;
                    uint32_t t449 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l38 = t449;
                    uint32_t t450 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 8));
                    gm_l39 = t450;
                    uint8_t t451 = gm_l1;
                    uint8_t t452 = (uint8_t)!t451;
                    if (t452) {
                        gm_l99 = ((uint8_t)1);
                    } else {
                        uint32_t t453 = gm_l39;
                        uint64_t t454 = (uint64_t)t453;
                        uint8_t t455 = gm_f_word_size_mu6ni08(t454);
                        uint8_t t456 = (uint8_t)!t455;
                        gm_l99 = t456;
                    }
                    uint8_t t457 = gm_l99;
                    if (t457) {
                        gm_tb1f35qilrmun t458 = gm_f_bc_free_v10vouf();
                        F.ret = t458;
                        goto gm_fret;
                    }
                    uint32_t t459 = gm_l39;
                    uint8_t t460 = ((t459 == ((uint32_t)8ULL)));
                    if (t460) {
                        gm_t9qkh0rsooc8d t461;
                        GM_ST(uint8_t, ((uint8_t *)&t461 + 0), ((uint8_t)61ULL));
                        gm_l100 = t461;
                    } else {
                        uint32_t t462 = gm_l39;
                        uint8_t t463 = ((t462 == ((uint32_t)4ULL)));
                        if (t463) {
                            gm_t9qkh0rsooc8d t464;
                            GM_ST(uint8_t, ((uint8_t *)&t464 + 0), ((uint8_t)60ULL));
                            gm_l101 = t464;
                        } else {
                            uint32_t t465 = gm_l39;
                            uint8_t t466 = ((t465 == ((uint32_t)1ULL)));
                            if (t466) {
                                gm_t9qkh0rsooc8d t467;
                                GM_ST(uint8_t, ((uint8_t *)&t467 + 0), ((uint8_t)58ULL));
                                gm_l102 = t467;
                            } else {
                                gm_t9qkh0rsooc8d t468;
                                GM_ST(uint8_t, ((uint8_t *)&t468 + 0), ((uint8_t)59ULL));
                                gm_l102 = t468;
                            }
                            gm_t9qkh0rsooc8d t469 = gm_l102;
                            gm_l101 = t469;
                        }
                        gm_t9qkh0rsooc8d t470 = gm_l101;
                        gm_l100 = t470;
                    }
                    gm_t9qkh0rsooc8d t471 = gm_l100;
                    uint32_t t472 = gm_l37;
                    uint32_t t473 = gm_l38;
                    gm_tb1f35qilrmun t474 = gm_f_bc3_m9eakek(t471, t472, t473, ((uint32_t)0ULL));
                    gm_l83 = t474;
                    goto gm_lb1;
                }
gm_lb48:;
                {
                    uint8_t t475 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t476 = (uint8_t)(t475 == ((uint8_t)4ULL));
                    if (!t476) {
                        goto gm_lb49;
                    }
                    uint32_t t477 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l40 = t477;
                    uint32_t t478 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l41 = t478;
                    uint32_t t479 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 8));
                    gm_l42 = t479;
                    uint8_t t480 = gm_l1;
                    uint8_t t481 = (uint8_t)!t480;
                    if (t481) {
                        gm_l103 = ((uint8_t)1);
                    } else {
                        uint32_t t482 = gm_l41;
                        uint64_t t483 = (uint64_t)t482;
                        uint8_t t484 = gm_f_word_size_mu6ni08(t483);
                        uint8_t t485 = (uint8_t)!t484;
                        gm_l103 = t485;
                    }
                    uint8_t t486 = gm_l103;
                    if (t486) {
                        gm_tb1f35qilrmun t487 = gm_f_bc_free_v10vouf();
                        F.ret = t487;
                        goto gm_fret;
                    }
                    uint32_t t488 = gm_l41;
                    uint8_t t489 = ((t488 == ((uint32_t)8ULL)));
                    if (t489) {
                        gm_t9qkh0rsooc8d t490;
                        GM_ST(uint8_t, ((uint8_t *)&t490 + 0), ((uint8_t)65ULL));
                        gm_l104 = t490;
                    } else {
                        uint32_t t491 = gm_l41;
                        uint8_t t492 = ((t491 == ((uint32_t)4ULL)));
                        if (t492) {
                            gm_t9qkh0rsooc8d t493;
                            GM_ST(uint8_t, ((uint8_t *)&t493 + 0), ((uint8_t)64ULL));
                            gm_l105 = t493;
                        } else {
                            uint32_t t494 = gm_l41;
                            uint8_t t495 = ((t494 == ((uint32_t)1ULL)));
                            if (t495) {
                                gm_t9qkh0rsooc8d t496;
                                GM_ST(uint8_t, ((uint8_t *)&t496 + 0), ((uint8_t)62ULL));
                                gm_l106 = t496;
                            } else {
                                gm_t9qkh0rsooc8d t497;
                                GM_ST(uint8_t, ((uint8_t *)&t497 + 0), ((uint8_t)63ULL));
                                gm_l106 = t497;
                            }
                            gm_t9qkh0rsooc8d t498 = gm_l106;
                            gm_l105 = t498;
                        }
                        gm_t9qkh0rsooc8d t499 = gm_l105;
                        gm_l104 = t499;
                    }
                    gm_t9qkh0rsooc8d t500 = gm_l104;
                    uint32_t t501 = gm_l40;
                    uint32_t t502 = gm_l42;
                    gm_tb1f35qilrmun t503 = gm_f_bc3_m9eakek(t500, t501, t502, ((uint32_t)0ULL));
                    gm_l83 = t503;
                    goto gm_lb1;
                }
gm_lb49:;
            }
            {
                {
                    uint8_t t504 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t505 = (uint8_t)(t504 == ((uint8_t)62ULL));
                    if (!t505) {
                        goto gm_lb50;
                    }
                    uint32_t t506 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l43 = t506;
                    uint32_t t507 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l44 = t507;
                    uint32_t t508 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 8));
                    gm_l45 = t508;
                    uint8_t t509 = gm_l1;
                    uint8_t t510 = (uint8_t)!t509;
                    if (t510) {
                        gm_l107 = ((uint8_t)1);
                    } else {
                        uint32_t t511 = gm_l44;
                        uint64_t t512 = (uint64_t)t511;
                        uint8_t t513 = gm_f_word_size_mu6ni08(t512);
                        uint8_t t514 = (uint8_t)!t513;
                        gm_l107 = t514;
                    }
                    uint8_t t515 = gm_l107;
                    if (t515) {
                        gm_tb1f35qilrmun t516 = gm_f_bc_free_v10vouf();
                        F.ret = t516;
                        goto gm_fret;
                    }
                    uint32_t t517 = gm_l44;
                    uint8_t t518 = ((t517 == ((uint32_t)8ULL)));
                    if (t518) {
                        gm_t9qkh0rsooc8d t519;
                        GM_ST(uint8_t, ((uint8_t *)&t519 + 0), ((uint8_t)65ULL));
                        gm_l108 = t519;
                    } else {
                        uint32_t t520 = gm_l44;
                        uint8_t t521 = ((t520 == ((uint32_t)4ULL)));
                        if (t521) {
                            gm_t9qkh0rsooc8d t522;
                            GM_ST(uint8_t, ((uint8_t *)&t522 + 0), ((uint8_t)64ULL));
                            gm_l109 = t522;
                        } else {
                            uint32_t t523 = gm_l44;
                            uint8_t t524 = ((t523 == ((uint32_t)1ULL)));
                            if (t524) {
                                gm_t9qkh0rsooc8d t525;
                                GM_ST(uint8_t, ((uint8_t *)&t525 + 0), ((uint8_t)62ULL));
                                gm_l110 = t525;
                            } else {
                                gm_t9qkh0rsooc8d t526;
                                GM_ST(uint8_t, ((uint8_t *)&t526 + 0), ((uint8_t)63ULL));
                                gm_l110 = t526;
                            }
                            gm_t9qkh0rsooc8d t527 = gm_l110;
                            gm_l109 = t527;
                        }
                        gm_t9qkh0rsooc8d t528 = gm_l109;
                        gm_l108 = t528;
                    }
                    gm_t9qkh0rsooc8d t529 = gm_l108;
                    uint32_t t530 = gm_l43;
                    uint32_t t531 = gm_l45;
                    gm_tb1f35qilrmun t532 = gm_f_bc3_m9eakek(t529, t530, t531, ((uint32_t)0ULL));
                    gm_l83 = t532;
                    goto gm_lb1;
                }
gm_lb50:;
                {
                    uint8_t t533 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t534 = (uint8_t)(t533 == ((uint8_t)6ULL));
                    if (!t534) {
                        goto gm_lb51;
                    }
                    uint32_t t535 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l46 = t535;
                    uint32_t t536 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l47 = t536;
                    uint32_t t537 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 8));
                    gm_l48 = t537;
                    uint32_t t538 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 12));
                    gm_l49 = t538;
                    uint8_t t539 = gm_l1;
                    uint8_t t540 = (uint8_t)!t539;
                    if (t540) {
                        gm_l111 = ((uint8_t)1);
                    } else {
                        uint32_t t541 = gm_l49;
                        uint64_t t542 = (uint64_t)t541;
                        uint8_t t543 = gm_f_word_size_mu6ni08(t542);
                        uint8_t t544 = (uint8_t)!t543;
                        gm_l111 = t544;
                    }
                    uint8_t t545 = gm_l111;
                    if (t545) {
                        gm_tb1f35qilrmun t546 = gm_f_bc_free_v10vouf();
                        F.ret = t546;
                        goto gm_fret;
                    }
                    uint32_t t547 = gm_l49;
                    gm_t9qkh0rsooc8d t548;
                    GM_ST(uint8_t, ((uint8_t *)&t548 + 0), ((uint8_t)66ULL));
                    if (!((uint64_t)(t547) <= 255ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 442, 25);
                    uint8_t t549 = (uint8_t)t547;
                    uint32_t t550 = gm_l46;
                    uint32_t t551 = gm_l47;
                    uint32_t t552 = gm_l48;
                    gm_tb1f35qilrmun t553;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t553 + 0), t548);
                    GM_ST(uint8_t, ((uint8_t *)&t553 + 1), t549);
                    GM_ST(uint16_t, ((uint8_t *)&t553 + 2), ((uint16_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t553 + 4), t550);
                    GM_ST(uint32_t, ((uint8_t *)&t553 + 8), t551);
                    GM_ST(uint32_t, ((uint8_t *)&t553 + 12), t552);
                    gm_l83 = t553;
                    goto gm_lb1;
                }
gm_lb51:;
            }
            {
                {
                    uint8_t t554 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t555 = (uint8_t)(t554 == ((uint8_t)7ULL));
                    if (!t555) {
                        goto gm_lb52;
                    }
                    uint32_t t556 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l50 = t556;
                    uint32_t t557 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l51 = t557;
                    uint32_t t558 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 8));
                    gm_l52 = t558;
                    uint32_t t559 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 12));
                    gm_l53 = t559;
                    uint8_t t560 = gm_l1;
                    uint8_t t561 = (uint8_t)!t560;
                    if (t561) {
                        gm_l112 = ((uint8_t)1);
                    } else {
                        uint32_t t562 = gm_l52;
                        uint64_t t563 = (uint64_t)t562;
                        uint8_t t564 = gm_f_word_size_mu6ni08(t563);
                        uint8_t t565 = (uint8_t)!t564;
                        gm_l112 = t565;
                    }
                    uint8_t t566 = gm_l112;
                    if (t566) {
                        gm_tb1f35qilrmun t567 = gm_f_bc_free_v10vouf();
                        F.ret = t567;
                        goto gm_fret;
                    }
                    uint32_t t568 = gm_l52;
                    gm_t9qkh0rsooc8d t569;
                    GM_ST(uint8_t, ((uint8_t *)&t569 + 0), ((uint8_t)67ULL));
                    if (!((uint64_t)(t568) <= 255ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 446, 28);
                    uint8_t t570 = (uint8_t)t568;
                    uint32_t t571 = gm_l50;
                    uint32_t t572 = gm_l51;
                    uint32_t t573 = gm_l53;
                    gm_tb1f35qilrmun t574;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t574 + 0), t569);
                    GM_ST(uint8_t, ((uint8_t *)&t574 + 1), t570);
                    GM_ST(uint16_t, ((uint8_t *)&t574 + 2), ((uint16_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t574 + 4), t571);
                    GM_ST(uint32_t, ((uint8_t *)&t574 + 8), t572);
                    GM_ST(uint32_t, ((uint8_t *)&t574 + 12), t573);
                    gm_l83 = t574;
                    goto gm_lb1;
                }
gm_lb52:;
                {
                    uint8_t t575 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t576 = (uint8_t)(t575 == ((uint8_t)12ULL));
                    if (!t576) {
                        goto gm_lb53;
                    }
                    memmove(((uint8_t *)&gm_l54), (((uint8_t *)t101) + 8), 32);
                    uint8_t t577 = gm_l1;
                    uint8_t t578 = (uint8_t)!t577;
                    if (t578) {
                        gm_l114 = ((uint8_t)1);
                    } else {
                        uint32_t t579 = GM_LD(uint32_t, (((uint8_t *)&gm_l54) + 12));
                        uint64_t t580 = (uint64_t)t579;
                        uint8_t t581 = gm_f_word_size_mu6ni08(t580);
                        uint8_t t582 = (uint8_t)!t581;
                        gm_l114 = t582;
                    }
                    uint8_t t583 = gm_l114;
                    if (t583) {
                        gm_l113 = ((uint8_t)1);
                    } else {
                        uint32_t t584 = GM_LD(uint32_t, (((uint8_t *)&gm_l54) + 16));
                        uint8_t t585 = gm_f_bc_align_6s4vol1(t584);
                        uint8_t t586 = (uint8_t)!t585;
                        gm_l113 = t586;
                    }
                    uint8_t t587 = gm_l113;
                    if (t587) {
                        gm_tb1f35qilrmun t588 = gm_f_bc_free_v10vouf();
                        F.ret = t588;
                        goto gm_fret;
                    }
                    uint32_t t589 = GM_LD(uint32_t, (((uint8_t *)&gm_l54) + 12));
                    uint8_t t590 = ((t589 == ((uint32_t)8ULL)));
                    if (t590) {
                        gm_t9qkh0rsooc8d t591;
                        GM_ST(uint8_t, ((uint8_t *)&t591 + 0), ((uint8_t)71ULL));
                        gm_l115 = t591;
                    } else {
                        uint32_t t592 = GM_LD(uint32_t, (((uint8_t *)&gm_l54) + 12));
                        uint8_t t593 = ((t592 == ((uint32_t)4ULL)));
                        if (t593) {
                            gm_t9qkh0rsooc8d t594;
                            GM_ST(uint8_t, ((uint8_t *)&t594 + 0), ((uint8_t)70ULL));
                            gm_l116 = t594;
                        } else {
                            uint32_t t595 = GM_LD(uint32_t, (((uint8_t *)&gm_l54) + 12));
                            uint8_t t596 = ((t595 == ((uint32_t)1ULL)));
                            if (t596) {
                                gm_t9qkh0rsooc8d t597;
                                GM_ST(uint8_t, ((uint8_t *)&t597 + 0), ((uint8_t)68ULL));
                                gm_l117 = t597;
                            } else {
                                gm_t9qkh0rsooc8d t598;
                                GM_ST(uint8_t, ((uint8_t *)&t598 + 0), ((uint8_t)69ULL));
                                gm_l117 = t598;
                            }
                            gm_t9qkh0rsooc8d t599 = gm_l117;
                            gm_l116 = t599;
                        }
                        gm_t9qkh0rsooc8d t600 = gm_l116;
                        gm_l115 = t600;
                    }
                    gm_t9qkh0rsooc8d t601 = gm_l115;
                    uint32_t t602 = GM_LD(uint32_t, (((uint8_t *)&gm_l54) + 16));
                    if (!((uint64_t)(t602) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 450, 119);
                    uint16_t t603 = (uint16_t)t602;
                    uint32_t t604 = GM_LD(uint32_t, ((uint8_t *)&gm_l54));
                    uint32_t t605 = GM_LD(uint32_t, (((uint8_t *)&gm_l54) + 4));
                    uint32_t t606 = GM_LD(uint32_t, (((uint8_t *)&gm_l54) + 8));
                    gm_tb1f35qilrmun t607;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t607 + 0), t601);
                    GM_ST(uint8_t, ((uint8_t *)&t607 + 1), ((uint8_t)0ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t607 + 2), t603);
                    GM_ST(uint32_t, ((uint8_t *)&t607 + 4), t604);
                    GM_ST(uint32_t, ((uint8_t *)&t607 + 8), t605);
                    GM_ST(uint32_t, ((uint8_t *)&t607 + 12), t606);
                    gm_l83 = t607;
                    goto gm_lb1;
                }
gm_lb53:;
            }
            {
                {
                    uint8_t t608 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t609 = (uint8_t)(t608 == ((uint8_t)13ULL));
                    if (!t609) {
                        goto gm_lb54;
                    }
                    memmove(((uint8_t *)&gm_l55), (((uint8_t *)t101) + 8), 32);
                    uint8_t t610 = gm_l1;
                    uint8_t t611 = (uint8_t)!t610;
                    if (t611) {
                        gm_l119 = ((uint8_t)1);
                    } else {
                        uint32_t t612 = GM_LD(uint32_t, (((uint8_t *)&gm_l55) + 8));
                        uint64_t t613 = (uint64_t)t612;
                        uint8_t t614 = gm_f_word_size_mu6ni08(t613);
                        uint8_t t615 = (uint8_t)!t614;
                        gm_l119 = t615;
                    }
                    uint8_t t616 = gm_l119;
                    if (t616) {
                        gm_l118 = ((uint8_t)1);
                    } else {
                        uint32_t t617 = GM_LD(uint32_t, (((uint8_t *)&gm_l55) + 12));
                        uint8_t t618 = gm_f_bc_align_6s4vol1(t617);
                        uint8_t t619 = (uint8_t)!t618;
                        gm_l118 = t619;
                    }
                    uint8_t t620 = gm_l118;
                    if (t620) {
                        gm_tb1f35qilrmun t621 = gm_f_bc_free_v10vouf();
                        F.ret = t621;
                        goto gm_fret;
                    }
                    uint32_t t622 = GM_LD(uint32_t, (((uint8_t *)&gm_l55) + 8));
                    uint8_t t623 = ((t622 == ((uint32_t)8ULL)));
                    if (t623) {
                        gm_t9qkh0rsooc8d t624;
                        GM_ST(uint8_t, ((uint8_t *)&t624 + 0), ((uint8_t)75ULL));
                        gm_l120 = t624;
                    } else {
                        uint32_t t625 = GM_LD(uint32_t, (((uint8_t *)&gm_l55) + 8));
                        uint8_t t626 = ((t625 == ((uint32_t)4ULL)));
                        if (t626) {
                            gm_t9qkh0rsooc8d t627;
                            GM_ST(uint8_t, ((uint8_t *)&t627 + 0), ((uint8_t)74ULL));
                            gm_l121 = t627;
                        } else {
                            uint32_t t628 = GM_LD(uint32_t, (((uint8_t *)&gm_l55) + 8));
                            uint8_t t629 = ((t628 == ((uint32_t)1ULL)));
                            if (t629) {
                                gm_t9qkh0rsooc8d t630;
                                GM_ST(uint8_t, ((uint8_t *)&t630 + 0), ((uint8_t)72ULL));
                                gm_l122 = t630;
                            } else {
                                gm_t9qkh0rsooc8d t631;
                                GM_ST(uint8_t, ((uint8_t *)&t631 + 0), ((uint8_t)73ULL));
                                gm_l122 = t631;
                            }
                            gm_t9qkh0rsooc8d t632 = gm_l122;
                            gm_l121 = t632;
                        }
                        gm_t9qkh0rsooc8d t633 = gm_l121;
                        gm_l120 = t633;
                    }
                    gm_t9qkh0rsooc8d t634 = gm_l120;
                    uint32_t t635 = GM_LD(uint32_t, (((uint8_t *)&gm_l55) + 12));
                    if (!((uint64_t)(t635) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 454, 119);
                    uint16_t t636 = (uint16_t)t635;
                    uint32_t t637 = GM_LD(uint32_t, ((uint8_t *)&gm_l55));
                    uint32_t t638 = GM_LD(uint32_t, (((uint8_t *)&gm_l55) + 16));
                    uint32_t t639 = GM_LD(uint32_t, (((uint8_t *)&gm_l55) + 4));
                    gm_tb1f35qilrmun t640;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t640 + 0), t634);
                    GM_ST(uint8_t, ((uint8_t *)&t640 + 1), ((uint8_t)0ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t640 + 2), t636);
                    GM_ST(uint32_t, ((uint8_t *)&t640 + 4), t637);
                    GM_ST(uint32_t, ((uint8_t *)&t640 + 8), t638);
                    GM_ST(uint32_t, ((uint8_t *)&t640 + 12), t639);
                    gm_l83 = t640;
                    goto gm_lb1;
                }
gm_lb54:;
                {
                    uint8_t t641 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t642 = (uint8_t)(t641 == ((uint8_t)14ULL));
                    if (!t642) {
                        goto gm_lb55;
                    }
                    memmove(((uint8_t *)&F.l56), (((uint8_t *)t101) + 8), 40);
                    uint8_t t643 = gm_l1;
                    uint8_t t644 = (uint8_t)!t643;
                    if (t644) {
                        gm_l126 = ((uint8_t)1);
                    } else {
                        uint32_t t645 = GM_LD(uint32_t, (((uint8_t *)&F.l56) + 24));
                        uint64_t t646 = (uint64_t)t645;
                        uint8_t t647 = gm_f_word_size_mu6ni08(t646);
                        uint8_t t648 = (uint8_t)!t647;
                        gm_l126 = t648;
                    }
                    uint8_t t649 = gm_l126;
                    if (t649) {
                        gm_l125 = ((uint8_t)1);
                    } else {
                        uint32_t t650 = GM_LD(uint32_t, (((uint8_t *)&F.l56) + 28));
                        uint32_t t651 = GM_LD(uint32_t, (((uint8_t *)&F.l56) + 24));
                        uint8_t t652 = (!(t650 == t651));
                        gm_l125 = t652;
                    }
                    uint8_t t653 = gm_l125;
                    if (t653) {
                        gm_l124 = ((uint8_t)1);
                    } else {
                        uint32_t t654 = GM_LD(uint32_t, (((uint8_t *)&F.l56) + 8));
                        uint32_t t655 = GM_LD(uint32_t, (((uint8_t *)&F.l56) + 4));
                        uint32_t r656; bool o657 = __builtin_add_overflow(t655, ((uint32_t)1ULL), &r656);
                        if (o657) gm_trap("integer overflow in `+`", gm_src6unagr666v56, 457, 93);
                        uint32_t t658 = r656;
                        uint8_t t659 = (!(t654 == t658));
                        gm_l124 = t659;
                    }
                    uint8_t t660 = gm_l124;
                    if (t660) {
                        gm_l123 = ((uint8_t)1);
                    } else {
                        uint64_t t661 = GM_LD(uint64_t, (((uint8_t *)&F.l56) + 16));
                        uint8_t t662 = gm_f_fits16_1bnmjva(t661);
                        uint8_t t663 = (uint8_t)!t662;
                        gm_l123 = t663;
                    }
                    uint8_t t664 = gm_l123;
                    if (t664) {
                        gm_tb1f35qilrmun t665 = gm_f_bc_free_v10vouf();
                        F.ret = t665;
                        goto gm_fret;
                    }
                    uint32_t t666 = GM_LD(uint32_t, (((uint8_t *)&F.l56) + 24));
                    gm_t9qkh0rsooc8d t667;
                    GM_ST(uint8_t, ((uint8_t *)&t667 + 0), ((uint8_t)76ULL));
                    if (!((uint64_t)(t666) <= 255ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 458, 29);
                    uint8_t t668 = (uint8_t)t666;
                    uint64_t t669 = GM_LD(uint64_t, (((uint8_t *)&F.l56) + 16));
                    if (!((uint64_t)(t669) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 458, 47);
                    uint16_t t670 = (uint16_t)t669;
                    uint32_t t671 = GM_LD(uint32_t, ((uint8_t *)&F.l56));
                    uint32_t t672 = GM_LD(uint32_t, (((uint8_t *)&F.l56) + 4));
                    uint32_t t673 = GM_LD(uint32_t, (((uint8_t *)&F.l56) + 12));
                    gm_tb1f35qilrmun t674;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t674 + 0), t667);
                    GM_ST(uint8_t, ((uint8_t *)&t674 + 1), t668);
                    GM_ST(uint16_t, ((uint8_t *)&t674 + 2), t670);
                    GM_ST(uint32_t, ((uint8_t *)&t674 + 4), t671);
                    GM_ST(uint32_t, ((uint8_t *)&t674 + 8), t672);
                    GM_ST(uint32_t, ((uint8_t *)&t674 + 12), t673);
                    gm_l83 = t674;
                    goto gm_lb1;
                }
gm_lb55:;
            }
            {
                {
                    uint8_t t675 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t676 = (uint8_t)(t675 == ((uint8_t)15ULL));
                    if (!t676) {
                        goto gm_lb56;
                    }
                    memmove(((uint8_t *)&F.l57), (((uint8_t *)t101) + 8), 48);
                    uint8_t t677 = gm_l1;
                    uint8_t t678 = (uint8_t)!t677;
                    if (t678) {
                        gm_l130 = ((uint8_t)1);
                    } else {
                        uint32_t t679 = GM_LD(uint32_t, (((uint8_t *)&F.l57) + 24));
                        uint64_t t680 = (uint64_t)t679;
                        uint8_t t681 = gm_f_word_size_mu6ni08(t680);
                        uint8_t t682 = (uint8_t)!t681;
                        gm_l130 = t682;
                    }
                    uint8_t t683 = gm_l130;
                    if (t683) {
                        gm_l129 = ((uint8_t)1);
                    } else {
                        uint32_t t684 = GM_LD(uint32_t, (((uint8_t *)&F.l57) + 28));
                        uint32_t t685 = GM_LD(uint32_t, (((uint8_t *)&F.l57) + 24));
                        uint8_t t686 = (!(t684 == t685));
                        gm_l129 = t686;
                    }
                    uint8_t t687 = gm_l129;
                    if (t687) {
                        gm_l128 = ((uint8_t)1);
                    } else {
                        uint32_t t688 = GM_LD(uint32_t, (((uint8_t *)&F.l57) + 4));
                        uint32_t t689 = GM_LD(uint32_t, ((uint8_t *)&F.l57));
                        uint32_t r690; bool o691 = __builtin_add_overflow(t689, ((uint32_t)1ULL), &r690);
                        if (o691) gm_trap("integer overflow in `+`", gm_src6unagr666v56, 461, 93);
                        uint32_t t692 = r690;
                        uint8_t t693 = (!(t688 == t692));
                        gm_l128 = t693;
                    }
                    uint8_t t694 = gm_l128;
                    if (t694) {
                        gm_l127 = ((uint8_t)1);
                    } else {
                        uint64_t t695 = GM_LD(uint64_t, (((uint8_t *)&F.l57) + 16));
                        uint8_t t696 = gm_f_fits16_1bnmjva(t695);
                        uint8_t t697 = (uint8_t)!t696;
                        gm_l127 = t697;
                    }
                    uint8_t t698 = gm_l127;
                    if (t698) {
                        gm_tb1f35qilrmun t699 = gm_f_bc_free_v10vouf();
                        F.ret = t699;
                        goto gm_fret;
                    }
                    uint32_t t700 = GM_LD(uint32_t, (((uint8_t *)&F.l57) + 24));
                    gm_t9qkh0rsooc8d t701;
                    GM_ST(uint8_t, ((uint8_t *)&t701 + 0), ((uint8_t)77ULL));
                    if (!((uint64_t)(t700) <= 255ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 462, 29);
                    uint8_t t702 = (uint8_t)t700;
                    uint64_t t703 = GM_LD(uint64_t, (((uint8_t *)&F.l57) + 16));
                    if (!((uint64_t)(t703) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 462, 47);
                    uint16_t t704 = (uint16_t)t703;
                    uint32_t t705 = GM_LD(uint32_t, ((uint8_t *)&F.l57));
                    uint32_t t706 = GM_LD(uint32_t, (((uint8_t *)&F.l57) + 32));
                    uint32_t t707 = GM_LD(uint32_t, (((uint8_t *)&F.l57) + 8));
                    gm_tb1f35qilrmun t708;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t708 + 0), t701);
                    GM_ST(uint8_t, ((uint8_t *)&t708 + 1), t702);
                    GM_ST(uint16_t, ((uint8_t *)&t708 + 2), t704);
                    GM_ST(uint32_t, ((uint8_t *)&t708 + 4), t705);
                    GM_ST(uint32_t, ((uint8_t *)&t708 + 8), t706);
                    GM_ST(uint32_t, ((uint8_t *)&t708 + 12), t707);
                    gm_l83 = t708;
                    goto gm_lb1;
                }
gm_lb56:;
                {
                    uint8_t t709 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t710 = (uint8_t)(t709 == ((uint8_t)16ULL));
                    if (!t710) {
                        goto gm_lb57;
                    }
                    memmove(((uint8_t *)&F.l58), (((uint8_t *)t101) + 8), 40);
                    uint8_t t711 = gm_l1;
                    uint8_t t712 = (uint8_t)!t711;
                    if (t712) {
                        gm_l133 = ((uint8_t)1);
                    } else {
                        uint32_t t713 = GM_LD(uint32_t, (((uint8_t *)&F.l58) + 24));
                        uint64_t t714 = (uint64_t)t713;
                        uint8_t t715 = gm_f_word_size_mu6ni08(t714);
                        uint8_t t716 = (uint8_t)!t715;
                        gm_l133 = t716;
                    }
                    uint8_t t717 = gm_l133;
                    if (t717) {
                        gm_l132 = ((uint8_t)1);
                    } else {
                        uint32_t t718 = GM_LD(uint32_t, (((uint8_t *)&F.l58) + 28));
                        uint32_t t719 = GM_LD(uint32_t, (((uint8_t *)&F.l58) + 24));
                        uint8_t t720 = (!(t718 == t719));
                        gm_l132 = t720;
                    }
                    uint8_t t721 = gm_l132;
                    if (t721) {
                        gm_l131 = ((uint8_t)1);
                    } else {
                        uint64_t t722 = GM_LD(uint64_t, (((uint8_t *)&F.l58) + 16));
                        uint8_t t723 = gm_f_fits16_1bnmjva(t722);
                        uint8_t t724 = (uint8_t)!t723;
                        gm_l131 = t724;
                    }
                    uint8_t t725 = gm_l131;
                    if (t725) {
                        gm_tb1f35qilrmun t726 = gm_f_bc_free_v10vouf();
                        F.ret = t726;
                        goto gm_fret;
                    }
                    uint32_t t727 = GM_LD(uint32_t, (((uint8_t *)&F.l58) + 24));
                    gm_t9qkh0rsooc8d t728;
                    GM_ST(uint8_t, ((uint8_t *)&t728 + 0), ((uint8_t)78ULL));
                    if (!((uint64_t)(t727) <= 255ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 466, 28);
                    uint8_t t729 = (uint8_t)t727;
                    uint64_t t730 = GM_LD(uint64_t, (((uint8_t *)&F.l58) + 16));
                    if (!((uint64_t)(t730) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 466, 46);
                    uint16_t t731 = (uint16_t)t730;
                    uint32_t t732 = GM_LD(uint32_t, ((uint8_t *)&F.l58));
                    uint32_t t733 = GM_LD(uint32_t, (((uint8_t *)&F.l58) + 4));
                    uint32_t t734 = GM_LD(uint32_t, (((uint8_t *)&F.l58) + 8));
                    gm_tb1f35qilrmun t735;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t735 + 0), t728);
                    GM_ST(uint8_t, ((uint8_t *)&t735 + 1), t729);
                    GM_ST(uint16_t, ((uint8_t *)&t735 + 2), t731);
                    GM_ST(uint32_t, ((uint8_t *)&t735 + 4), t732);
                    GM_ST(uint32_t, ((uint8_t *)&t735 + 8), t733);
                    GM_ST(uint32_t, ((uint8_t *)&t735 + 12), t734);
                    gm_l83 = t735;
                    goto gm_lb1;
                }
gm_lb57:;
            }
            {
                {
                    uint8_t t736 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t737 = (uint8_t)(t736 == ((uint8_t)17ULL));
                    if (!t737) {
                        goto gm_lb58;
                    }
                    memmove(((uint8_t *)&F.l59), (((uint8_t *)t101) + 8), 40);
                    uint8_t t738 = gm_l1;
                    uint8_t t739 = (uint8_t)!t738;
                    if (t739) {
                        gm_l136 = ((uint8_t)1);
                    } else {
                        uint32_t t740 = GM_LD(uint32_t, (((uint8_t *)&F.l59) + 16));
                        uint64_t t741 = (uint64_t)t740;
                        uint8_t t742 = gm_f_word_size_mu6ni08(t741);
                        uint8_t t743 = (uint8_t)!t742;
                        gm_l136 = t743;
                    }
                    uint8_t t744 = gm_l136;
                    if (t744) {
                        gm_l135 = ((uint8_t)1);
                    } else {
                        uint32_t t745 = GM_LD(uint32_t, (((uint8_t *)&F.l59) + 20));
                        uint32_t t746 = GM_LD(uint32_t, (((uint8_t *)&F.l59) + 16));
                        uint8_t t747 = (!(t745 == t746));
                        gm_l135 = t747;
                    }
                    uint8_t t748 = gm_l135;
                    if (t748) {
                        gm_l134 = ((uint8_t)1);
                    } else {
                        uint64_t t749 = GM_LD(uint64_t, (((uint8_t *)&F.l59) + 8));
                        uint8_t t750 = gm_f_fits16_1bnmjva(t749);
                        uint8_t t751 = (uint8_t)!t750;
                        gm_l134 = t751;
                    }
                    uint8_t t752 = gm_l134;
                    if (t752) {
                        gm_tb1f35qilrmun t753 = gm_f_bc_free_v10vouf();
                        F.ret = t753;
                        goto gm_fret;
                    }
                    uint32_t t754 = GM_LD(uint32_t, (((uint8_t *)&F.l59) + 16));
                    gm_t9qkh0rsooc8d t755;
                    GM_ST(uint8_t, ((uint8_t *)&t755 + 0), ((uint8_t)79ULL));
                    if (!((uint64_t)(t754) <= 255ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 470, 28);
                    uint8_t t756 = (uint8_t)t754;
                    uint64_t t757 = GM_LD(uint64_t, (((uint8_t *)&F.l59) + 8));
                    if (!((uint64_t)(t757) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 470, 46);
                    uint16_t t758 = (uint16_t)t757;
                    uint32_t t759 = GM_LD(uint32_t, ((uint8_t *)&F.l59));
                    uint32_t t760 = GM_LD(uint32_t, (((uint8_t *)&F.l59) + 24));
                    uint32_t t761 = GM_LD(uint32_t, (((uint8_t *)&F.l59) + 4));
                    gm_tb1f35qilrmun t762;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t762 + 0), t755);
                    GM_ST(uint8_t, ((uint8_t *)&t762 + 1), t756);
                    GM_ST(uint16_t, ((uint8_t *)&t762 + 2), t758);
                    GM_ST(uint32_t, ((uint8_t *)&t762 + 4), t759);
                    GM_ST(uint32_t, ((uint8_t *)&t762 + 8), t760);
                    GM_ST(uint32_t, ((uint8_t *)&t762 + 12), t761);
                    gm_l83 = t762;
                    goto gm_lb1;
                }
gm_lb58:;
                {
                    uint8_t t763 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t764 = (uint8_t)(t763 == ((uint8_t)18ULL));
                    if (!t764) {
                        goto gm_lb59;
                    }
                    gm_t4h1llua034m2 t765 = GM_LD(gm_t4h1llua034m2, (((uint8_t *)t101) + 8));
                    gm_l60 = t765;
                    uint64_t t766 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                    uint8_t t767 = gm_f_fits32_a5qt6pu(t766);
                    uint8_t t768 = (uint8_t)!t767;
                    if (t768) {
                        gm_tb1f35qilrmun t769 = gm_f_bc_free_v10vouf();
                        F.ret = t769;
                        goto gm_fret;
                    }
                    uint32_t t770 = GM_LD(uint32_t, ((uint8_t *)&gm_l60));
                    uint32_t t771 = GM_LD(uint32_t, (((uint8_t *)&gm_l60) + 4));
                    uint64_t t772 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                    gm_t9qkh0rsooc8d t773;
                    GM_ST(uint8_t, ((uint8_t *)&t773 + 0), ((uint8_t)80ULL));
                    if (!((uint64_t)(t772) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 474, 32);
                    uint32_t t774 = (uint32_t)t772;
                    gm_tb1f35qilrmun t775 = gm_f_bc3_m9eakek(t773, t770, t771, t774);
                    gm_l83 = t775;
                    goto gm_lb1;
                }
gm_lb59:;
                {
                    uint8_t t776 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t777 = (uint8_t)(t776 == ((uint8_t)9ULL));
                    if (!t777) {
                        goto gm_lb60;
                    }
                    memmove(((uint8_t *)&F.l61), (((uint8_t *)t101) + 8), 40);
                    uint8_t t778 = GM_LD(uint8_t, ((uint8_t *)&F.l61));
                    if (t778) {
                        gm_t9qkh0rsooc8d t779;
                        GM_ST(uint8_t, ((uint8_t *)&t779 + 0), ((uint8_t)82ULL));
                        gm_l137 = t779;
                    } else {
                        gm_t9qkh0rsooc8d t780;
                        GM_ST(uint8_t, ((uint8_t *)&t780 + 0), ((uint8_t)81ULL));
                        gm_l137 = t780;
                    }
                    gm_t9qkh0rsooc8d t781 = gm_l137;
                    uint32_t t782 = GM_LD(uint32_t, (((uint8_t *)&F.l61) + 4));
                    if (!((uint64_t)(t782) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 476, 71);
                    uint16_t t783 = (uint16_t)t782;
                    uint32_t t784 = GM_LD(uint32_t, (((uint8_t *)&F.l61) + 16));
                    uint32_t t785 = GM_LD(uint32_t, (((uint8_t *)&F.l61) + 20));
                    uint32_t t786 = GM_LD(uint32_t, (((uint8_t *)&F.l61) + 24));
                    gm_tb1f35qilrmun t787;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t787 + 0), t781);
                    GM_ST(uint8_t, ((uint8_t *)&t787 + 1), ((uint8_t)0ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t787 + 2), t783);
                    GM_ST(uint32_t, ((uint8_t *)&t787 + 4), t784);
                    GM_ST(uint32_t, ((uint8_t *)&t787 + 8), t785);
                    GM_ST(uint32_t, ((uint8_t *)&t787 + 12), t786);
                    gm_l83 = t787;
                    goto gm_lb1;
                }
gm_lb60:;
            }
            {
                {
                    uint8_t t788 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t789 = (uint8_t)(t788 == ((uint8_t)10ULL));
                    if (!t789) {
                        goto gm_lb61;
                    }
                    memmove(((uint8_t *)&F.l62), (((uint8_t *)t101) + 8), 40);
                    {
                        {
                            uint8_t t790 = GM_LD(uint8_t, (((uint8_t *)&F.l62) + 16));
                            uint8_t t791 = (uint8_t)!t790;
                            if (!t791) {
                                goto gm_lb63;
                            }
                            uint8_t t792 = GM_LD(uint8_t, ((uint8_t *)&F.l62));
                            if (!t792) {
                                goto gm_lb63;
                            }
                            gm_tb1f35qilrmun t793 = gm_f_bc_free_v10vouf();
                            F.ret = t793;
                            goto gm_fret;
                        }
gm_lb63:;
                    }
gm_lb62:;
                    uint8_t t794 = GM_LD(uint8_t, (((uint8_t *)&F.l62) + 16));
                    if (t794) {
                        gm_t9qkh0rsooc8d t795;
                        GM_ST(uint8_t, ((uint8_t *)&t795 + 0), ((uint8_t)83ULL));
                        gm_l138 = t795;
                    } else {
                        gm_t9qkh0rsooc8d t796;
                        GM_ST(uint8_t, ((uint8_t *)&t796 + 0), ((uint8_t)84ULL));
                        gm_l138 = t796;
                    }
                    gm_t9qkh0rsooc8d t797 = gm_l138;
                    uint32_t t798 = GM_LD(uint32_t, (((uint8_t *)&F.l62) + 4));
                    if (!((uint64_t)(t798) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 479, 60);
                    uint16_t t799 = (uint16_t)t798;
                    uint32_t t800 = GM_LD(uint32_t, (((uint8_t *)&F.l62) + 20));
                    uint32_t t801 = GM_LD(uint32_t, (((uint8_t *)&F.l62) + 24));
                    uint32_t t802 = GM_LD(uint32_t, (((uint8_t *)&F.l62) + 28));
                    gm_tb1f35qilrmun t803;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t803 + 0), t797);
                    GM_ST(uint8_t, ((uint8_t *)&t803 + 1), ((uint8_t)0ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t803 + 2), t799);
                    GM_ST(uint32_t, ((uint8_t *)&t803 + 4), t800);
                    GM_ST(uint32_t, ((uint8_t *)&t803 + 8), t801);
                    GM_ST(uint32_t, ((uint8_t *)&t803 + 12), t802);
                    gm_l83 = t803;
                    goto gm_lb1;
                }
gm_lb61:;
                {
                    uint8_t t804 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t805 = (uint8_t)(t804 == ((uint8_t)20ULL));
                    if (!t805) {
                        goto gm_lb64;
                    }
                    memmove(((uint8_t *)&F.l63), (((uint8_t *)t101) + 8), 40);
                    gm_ts6oqppjh0ba3 t806 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&F.l63));
                    uint8_t t807 = GM_LD(uint8_t, (((uint8_t *)&t806) + 0));
                    uint8_t t808 = (uint8_t)((t807 == ((uint8_t)4ULL)));
                    gm_ts6oqppjh0ba3 t809;
                    GM_ST(uint8_t, (uint8_t *)&t809 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t809 + 0), ((uint8_t)4ULL));
                    if (t808) {
                        uint8_t t810 = GM_LD(uint8_t, (((uint8_t *)&F.l63) + 4));
                        if (t810) {
                            gm_t9qkh0rsooc8d t811;
                            GM_ST(uint8_t, ((uint8_t *)&t811 + 0), ((uint8_t)87ULL));
                            gm_l139 = t811;
                        } else {
                            gm_t9qkh0rsooc8d t812;
                            GM_ST(uint8_t, ((uint8_t *)&t812 + 0), ((uint8_t)85ULL));
                            gm_l139 = t812;
                        }
                        gm_t9qkh0rsooc8d t813 = gm_l139;
                        uint32_t t814 = GM_LD(uint32_t, ((((uint8_t *)&F.l63) + 4) + 4));
                        if (!((uint64_t)(t814) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 482, 89);
                        uint16_t t815 = (uint16_t)t814;
                        uint32_t t816 = GM_LD(uint32_t, (((uint8_t *)&F.l63) + 20));
                        uint32_t t817 = GM_LD(uint32_t, (((uint8_t *)&F.l63) + 24));
                        uint32_t t818 = GM_LD(uint32_t, (((uint8_t *)&F.l63) + 28));
                        gm_tb1f35qilrmun t819;
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t819 + 0), t813);
                        GM_ST(uint8_t, ((uint8_t *)&t819 + 1), ((uint8_t)0ULL));
                        GM_ST(uint16_t, ((uint8_t *)&t819 + 2), t815);
                        GM_ST(uint32_t, ((uint8_t *)&t819 + 4), t816);
                        GM_ST(uint32_t, ((uint8_t *)&t819 + 8), t817);
                        GM_ST(uint32_t, ((uint8_t *)&t819 + 12), t818);
                        F.ret = t819;
                        goto gm_fret;
                    }
                    gm_ts6oqppjh0ba3 t820 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&F.l63));
                    uint8_t t821 = GM_LD(uint8_t, (((uint8_t *)&t820) + 0));
                    uint8_t t822 = (uint8_t)((t821 == ((uint8_t)5ULL)));
                    gm_ts6oqppjh0ba3 t823;
                    GM_ST(uint8_t, (uint8_t *)&t823 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t823 + 0), ((uint8_t)5ULL));
                    if (t822) {
                        uint8_t t824 = GM_LD(uint8_t, (((uint8_t *)&F.l63) + 4));
                        if (t824) {
                            gm_t9qkh0rsooc8d t825;
                            GM_ST(uint8_t, ((uint8_t *)&t825 + 0), ((uint8_t)88ULL));
                            gm_l140 = t825;
                        } else {
                            gm_t9qkh0rsooc8d t826;
                            GM_ST(uint8_t, ((uint8_t *)&t826 + 0), ((uint8_t)86ULL));
                            gm_l140 = t826;
                        }
                        gm_t9qkh0rsooc8d t827 = gm_l140;
                        uint32_t t828 = GM_LD(uint32_t, ((((uint8_t *)&F.l63) + 4) + 4));
                        if (!((uint64_t)(t828) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 483, 89);
                        uint16_t t829 = (uint16_t)t828;
                        uint32_t t830 = GM_LD(uint32_t, (((uint8_t *)&F.l63) + 20));
                        uint32_t t831 = GM_LD(uint32_t, (((uint8_t *)&F.l63) + 24));
                        uint32_t t832 = GM_LD(uint32_t, (((uint8_t *)&F.l63) + 28));
                        gm_tb1f35qilrmun t833;
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t833 + 0), t827);
                        GM_ST(uint8_t, ((uint8_t *)&t833 + 1), ((uint8_t)0ULL));
                        GM_ST(uint16_t, ((uint8_t *)&t833 + 2), t829);
                        GM_ST(uint32_t, ((uint8_t *)&t833 + 4), t830);
                        GM_ST(uint32_t, ((uint8_t *)&t833 + 8), t831);
                        GM_ST(uint32_t, ((uint8_t *)&t833 + 12), t832);
                        F.ret = t833;
                        goto gm_fret;
                    }
                    gm_tb1f35qilrmun t834 = gm_f_bc_free_v10vouf();
                    gm_l83 = t834;
                    goto gm_lb1;
                }
gm_lb64:;
            }
            {
                {
                    uint8_t t835 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t836 = (uint8_t)(t835 == ((uint8_t)65ULL));
                    if (!t836) {
                        goto gm_lb65;
                    }
                    memmove(((uint8_t *)&F.l64), (((uint8_t *)t101) + 8), 40);
                    uint8_t t837 = gm_l1;
                    uint8_t t838 = (uint8_t)!t837;
                    if (t838) {
                        gm_l144 = ((uint8_t)1);
                    } else {
                        uint32_t t839 = GM_LD(uint32_t, (((uint8_t *)&F.l64) + 12));
                        uint64_t t840 = (uint64_t)t839;
                        uint8_t t841 = gm_f_fits16_1bnmjva(t840);
                        uint8_t t842 = (uint8_t)!t841;
                        gm_l144 = t842;
                    }
                    uint8_t t843 = gm_l144;
                    if (t843) {
                        gm_l143 = ((uint8_t)1);
                    } else {
                        uint32_t t844 = GM_LD(uint32_t, (((uint8_t *)&F.l64) + 16));
                        uint64_t t845 = (uint64_t)t844;
                        uint8_t t846 = gm_f_fits16_1bnmjva(t845);
                        uint8_t t847 = (uint8_t)!t846;
                        gm_l143 = t847;
                    }
                    uint8_t t848 = gm_l143;
                    if (t848) {
                        gm_l142 = ((uint8_t)1);
                    } else {
                        uint64_t t849 = GM_LD(uint64_t, (((uint8_t *)&F.l64) + 24));
                        uint8_t t850 = gm_f_fits16_1bnmjva(t849);
                        uint8_t t851 = (uint8_t)!t850;
                        gm_l142 = t851;
                    }
                    uint8_t t852 = gm_l142;
                    if (t852) {
                        gm_l141 = ((uint8_t)1);
                    } else {
                        uint8_t t853 = GM_LD(uint8_t, (((uint8_t *)&F.l64) + 20));
                        if (t853) {
                            uint32_t t854 = GM_LD(uint32_t, (((uint8_t *)&F.l64) + 8));
                            uint32_t t855 = GM_LD(uint32_t, (((uint8_t *)&F.l64) + 4));
                            uint32_t r856; bool o857 = __builtin_add_overflow(t855, ((uint32_t)1ULL), &r856);
                            if (o857) gm_trap("integer overflow in `+`", gm_src6unagr666v56, 487, 124);
                            uint32_t t858 = r856;
                            uint8_t t859 = (!(t854 == t858));
                            gm_l145 = t859;
                        } else {
                            gm_l145 = ((uint8_t)0);
                        }
                        uint8_t t860 = gm_l145;
                        gm_l141 = t860;
                    }
                    uint8_t t861 = gm_l141;
                    if (t861) {
                        gm_tb1f35qilrmun t862 = gm_f_bc_free_v10vouf();
                        F.ret = t862;
                        goto gm_fret;
                    }
                    uint8_t t863 = GM_LD(uint8_t, (((uint8_t *)&F.l64) + 20));
                    if (t863) {
                        gm_l146 = ((uint8_t)1ULL);
                    } else {
                        gm_l146 = ((uint8_t)0ULL);
                    }
                    uint8_t t864 = gm_l146;
                    uint8_t t865 = GM_LD(uint8_t, (((uint8_t *)&F.l64) + 21));
                    if (t865) {
                        gm_l147 = ((uint8_t)2ULL);
                    } else {
                        gm_l147 = ((uint8_t)0ULL);
                    }
                    uint8_t t866 = gm_l147;
                    uint8_t t867 = (uint8_t)(t864 | t866);
                    gm_l65 = t867;
                    uint8_t t868 = gm_l65;
                    uint64_t t869 = GM_LD(uint64_t, (((uint8_t *)&F.l64) + 24));
                    gm_t9qkh0rsooc8d t870;
                    GM_ST(uint8_t, ((uint8_t *)&t870 + 0), ((uint8_t)92ULL));
                    uint16_t t871 = (uint16_t)t869;
                    uint32_t t872 = GM_LD(uint32_t, ((uint8_t *)&F.l64));
                    uint32_t t873 = GM_LD(uint32_t, (((uint8_t *)&F.l64) + 4));
                    uint32_t t874 = GM_LD(uint32_t, (((uint8_t *)&F.l64) + 12));
                    uint32_t t875 = GM_LD(uint32_t, (((uint8_t *)&F.l64) + 16));
                    unsigned __int128 n876 = (unsigned __int128)((uint64_t)16ULL);
                    if (n876 >= 32) gm_trap_shift((uint64_t)n876, "u32", gm_src6unagr666v56, 489, 86);
                    uint32_t r877 = (uint32_t)((uint32_t)t875 << (int)n876);
                    bool o878 = (uint32_t)(r877 >> (int)n876) != t875;
                    if (o878) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 489, 86);
                    uint32_t t879 = r877;
                    uint32_t t880 = (uint32_t)(t874 | t879);
                    gm_tb1f35qilrmun t881;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t881 + 0), t870);
                    GM_ST(uint8_t, ((uint8_t *)&t881 + 1), t868);
                    GM_ST(uint16_t, ((uint8_t *)&t881 + 2), t871);
                    GM_ST(uint32_t, ((uint8_t *)&t881 + 4), t872);
                    GM_ST(uint32_t, ((uint8_t *)&t881 + 8), t873);
                    GM_ST(uint32_t, ((uint8_t *)&t881 + 12), t880);
                    gm_l83 = t881;
                    goto gm_lb1;
                }
gm_lb65:;
            }
            {
                {
                    uint8_t t882 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t883 = (uint8_t)(t882 == ((uint8_t)23ULL));
                    if (!t883) {
                        goto gm_lb66;
                    }
                    uint32_t t884 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l66 = t884;
                    uint32_t t885 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l67 = t885;
                    uint32_t t886 = gm_l66;
                    uint32_t t887 = gm_l67;
                    gm_t9qkh0rsooc8d t888;
                    GM_ST(uint8_t, ((uint8_t *)&t888 + 0), ((uint8_t)94ULL));
                    gm_tb1f35qilrmun t889 = gm_f_bc3_m9eakek(t888, t886, t887, ((uint32_t)0ULL));
                    gm_l83 = t889;
                    goto gm_lb1;
                }
gm_lb66:;
                {
                    uint8_t t890 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t891 = (uint8_t)(t890 == ((uint8_t)50ULL));
                    if (!t891) {
                        goto gm_lb67;
                    }
                    memmove(((uint8_t *)&gm_l68), (((uint8_t *)t101) + 8), 24);
                    uint32_t t892 = GM_LD(uint32_t, (((uint8_t *)&gm_l68) + 8));
                    uint8_t t893 = (!(t892 == ((uint32_t)4294967295ULL)));
                    gm_t9qkh0rsooc8d t894;
                    GM_ST(uint8_t, ((uint8_t *)&t894 + 0), ((uint8_t)95ULL));
                    if (t893) {
                        gm_l148 = ((uint8_t)1ULL);
                    } else {
                        gm_l148 = ((uint8_t)0ULL);
                    }
                    uint8_t t895 = gm_l148;
                    uint8_t t896 = GM_LD(uint8_t, (((uint8_t *)&gm_l68) + 12));
                    if (t896) {
                        gm_l149 = ((uint8_t)2ULL);
                    } else {
                        gm_l149 = ((uint8_t)0ULL);
                    }
                    uint8_t t897 = gm_l149;
                    uint8_t t898 = (uint8_t)(t895 | t897);
                    uint32_t t899 = GM_LD(uint32_t, ((uint8_t *)&gm_l68));
                    uint32_t t900 = GM_LD(uint32_t, (((uint8_t *)&gm_l68) + 4));
                    uint32_t t901 = GM_LD(uint32_t, (((uint8_t *)&gm_l68) + 8));
                    uint8_t t902 = ((t901 == ((uint32_t)4294967295ULL)));
                    if (t902) {
                        gm_l150 = ((uint32_t)0ULL);
                    } else {
                        uint32_t t903 = GM_LD(uint32_t, (((uint8_t *)&gm_l68) + 8));
                        gm_l150 = t903;
                    }
                    uint32_t t904 = gm_l150;
                    gm_tb1f35qilrmun t905;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t905 + 0), t894);
                    GM_ST(uint8_t, ((uint8_t *)&t905 + 1), t898);
                    GM_ST(uint16_t, ((uint8_t *)&t905 + 2), ((uint16_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t905 + 4), t899);
                    GM_ST(uint32_t, ((uint8_t *)&t905 + 8), t900);
                    GM_ST(uint32_t, ((uint8_t *)&t905 + 12), t904);
                    gm_l83 = t905;
                    goto gm_lb1;
                }
gm_lb67:;
                {
                    uint8_t t906 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t907 = (uint8_t)(t906 == ((uint8_t)39ULL));
                    if (!t907) {
                        goto gm_lb68;
                    }
                    uint32_t t908 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l69 = t908;
                    uint64_t t909 = GM_LD(uint64_t, ((((uint8_t *)t101) + 8) + 8));
                    gm_l70 = t909;
                    uint64_t t910 = gm_l70;
                    uint8_t t911 = ((t910 == ((uint64_t)0ULL)));
                    if (t911) {
                        gm_l152 = ((uint8_t)1);
                    } else {
                        uint64_t t912 = gm_l70;
                        uint64_t t913 = gm_l70;
                        uint64_t x916 = t913;
                        uint64_t r914 = (uint64_t)(x916 - ((uint64_t)1ULL)); bool o915 = r914 > x916;
                        if (o915) gm_trap("integer overflow in `-`", gm_src6unagr666v56, 494, 35);
                        uint64_t t917 = r914;
                        uint64_t t918 = (uint64_t)(t912 & t917);
                        uint8_t t919 = (!(t918 == ((uint64_t)0ULL)));
                        gm_l152 = t919;
                    }
                    uint8_t t920 = gm_l152;
                    if (t920) {
                        gm_l151 = ((uint8_t)1);
                    } else {
                        uint64_t t921 = gm_l70;
                        uint8_t t922 = gm_f_fits32_a5qt6pu(t921);
                        uint8_t t923 = (uint8_t)!t922;
                        gm_l151 = t923;
                    }
                    uint8_t t924 = gm_l151;
                    if (t924) {
                        gm_tb1f35qilrmun t925 = gm_f_bc_free_v10vouf();
                        F.ret = t925;
                        goto gm_fret;
                    }
                    uint32_t t926 = gm_l69;
                    uint64_t t927 = gm_l70;
                    uint64_t x930 = t927;
                    uint64_t r928 = (uint64_t)(x930 - ((uint64_t)1ULL)); bool o929 = r928 > x930;
                    if (o929) gm_trap("integer overflow in `-`", gm_src6unagr666v56, 495, 28);
                    uint64_t t931 = r928;
                    gm_t9qkh0rsooc8d t932;
                    GM_ST(uint8_t, ((uint8_t *)&t932 + 0), ((uint8_t)93ULL));
                    if (!((uint64_t)(t931) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 495, 27);
                    uint32_t t933 = (uint32_t)t931;
                    gm_tb1f35qilrmun t934 = gm_f_bc3_m9eakek(t932, t926, t933, ((uint32_t)0ULL));
                    gm_l83 = t934;
                    goto gm_lb1;
                }
gm_lb68:;
            }
            {
                {
                    uint8_t t935 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t936 = (uint8_t)(t935 == ((uint8_t)37ULL));
                    if (!t936) {
                        goto gm_lb69;
                    }
                    memmove(((uint8_t *)&gm_l71), (((uint8_t *)t101) + 8), 32);
                    uint32_t t937 = GM_LD(uint32_t, (((uint8_t *)&gm_l71) + 12));
                    uint64_t t938 = (uint64_t)t937;
                    uint8_t t939 = gm_f_fits16_1bnmjva(t938);
                    uint8_t t940 = (uint8_t)!t939;
                    if (t940) {
                        gm_l153 = ((uint8_t)1);
                    } else {
                        uint32_t t941 = GM_LD(uint32_t, (((uint8_t *)&gm_l71) + 16));
                        uint8_t t942 = gm_f_bc_align_6s4vol1(t941);
                        uint8_t t943 = (uint8_t)!t942;
                        gm_l153 = t943;
                    }
                    uint8_t t944 = gm_l153;
                    if (t944) {
                        gm_tb1f35qilrmun t945 = gm_f_bc_free_v10vouf();
                        F.ret = t945;
                        goto gm_fret;
                    }
                    uint32_t t946 = GM_LD(uint32_t, (((uint8_t *)&gm_l71) + 16));
                    gm_t9qkh0rsooc8d t947;
                    GM_ST(uint8_t, ((uint8_t *)&t947 + 0), ((uint8_t)96ULL));
                    uint8_t t948 = gm_f_log2_acbegp6(t946);
                    uint32_t t949 = GM_LD(uint32_t, (((uint8_t *)&gm_l71) + 12));
                    if (!((uint64_t)(t949) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 499, 46);
                    uint16_t t950 = (uint16_t)t949;
                    uint32_t t951 = GM_LD(uint32_t, ((uint8_t *)&gm_l71));
                    uint32_t t952 = GM_LD(uint32_t, (((uint8_t *)&gm_l71) + 4));
                    uint32_t t953 = GM_LD(uint32_t, (((uint8_t *)&gm_l71) + 8));
                    gm_tb1f35qilrmun t954;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t954 + 0), t947);
                    GM_ST(uint8_t, ((uint8_t *)&t954 + 1), t948);
                    GM_ST(uint16_t, ((uint8_t *)&t954 + 2), t950);
                    GM_ST(uint32_t, ((uint8_t *)&t954 + 4), t951);
                    GM_ST(uint32_t, ((uint8_t *)&t954 + 8), t952);
                    GM_ST(uint32_t, ((uint8_t *)&t954 + 12), t953);
                    gm_l83 = t954;
                    goto gm_lb1;
                }
gm_lb69:;
                {
                    uint8_t t955 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t956 = (uint8_t)(t955 == ((uint8_t)38ULL));
                    if (!t956) {
                        goto gm_lb70;
                    }
                    memmove(((uint8_t *)&gm_l72), (((uint8_t *)t101) + 8), 32);
                    uint32_t t957 = GM_LD(uint32_t, (((uint8_t *)&gm_l72) + 12));
                    uint64_t t958 = (uint64_t)t957;
                    uint8_t t959 = gm_f_fits16_1bnmjva(t958);
                    uint8_t t960 = (uint8_t)!t959;
                    if (t960) {
                        gm_l154 = ((uint8_t)1);
                    } else {
                        uint32_t t961 = GM_LD(uint32_t, (((uint8_t *)&gm_l72) + 16));
                        uint8_t t962 = gm_f_bc_align_6s4vol1(t961);
                        uint8_t t963 = (uint8_t)!t962;
                        gm_l154 = t963;
                    }
                    uint8_t t964 = gm_l154;
                    if (t964) {
                        gm_tb1f35qilrmun t965 = gm_f_bc_free_v10vouf();
                        F.ret = t965;
                        goto gm_fret;
                    }
                    uint32_t t966 = GM_LD(uint32_t, (((uint8_t *)&gm_l72) + 16));
                    gm_t9qkh0rsooc8d t967;
                    GM_ST(uint8_t, ((uint8_t *)&t967 + 0), ((uint8_t)97ULL));
                    uint8_t t968 = gm_f_log2_acbegp6(t966);
                    uint32_t t969 = GM_LD(uint32_t, (((uint8_t *)&gm_l72) + 12));
                    if (!((uint64_t)(t969) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 503, 46);
                    uint16_t t970 = (uint16_t)t969;
                    uint32_t t971 = GM_LD(uint32_t, ((uint8_t *)&gm_l72));
                    uint32_t t972 = GM_LD(uint32_t, (((uint8_t *)&gm_l72) + 8));
                    uint32_t t973 = GM_LD(uint32_t, (((uint8_t *)&gm_l72) + 4));
                    gm_tb1f35qilrmun t974;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t974 + 0), t967);
                    GM_ST(uint8_t, ((uint8_t *)&t974 + 1), t968);
                    GM_ST(uint16_t, ((uint8_t *)&t974 + 2), t970);
                    GM_ST(uint32_t, ((uint8_t *)&t974 + 4), t971);
                    GM_ST(uint32_t, ((uint8_t *)&t974 + 8), t972);
                    GM_ST(uint32_t, ((uint8_t *)&t974 + 12), t973);
                    gm_l83 = t974;
                    goto gm_lb1;
                }
gm_lb70:;
                {
                    uint8_t t975 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t976 = (uint8_t)(t975 == ((uint8_t)60ULL));
                    if (!t976) {
                        goto gm_lb71;
                    }
                    uint32_t t977 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l73 = t977;
                    uint32_t t978 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l74 = t978;
                    uint32_t t979 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 8));
                    gm_l75 = t979;
                    uint32_t t980 = gm_l73;
                    uint32_t t981 = gm_l74;
                    uint32_t t982 = gm_l75;
                    gm_t9qkh0rsooc8d t983;
                    GM_ST(uint8_t, ((uint8_t *)&t983 + 0), ((uint8_t)98ULL));
                    gm_tb1f35qilrmun t984 = gm_f_bc3_m9eakek(t983, t980, t981, t982);
                    gm_l83 = t984;
                    goto gm_lb1;
                }
gm_lb71:;
            }
            {
                {
                    uint8_t t985 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t986 = (uint8_t)(t985 == ((uint8_t)64ULL));
                    if (!t986) {
                        goto gm_lb72;
                    }
                    uint32_t t987 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l76 = t987;
                    uint32_t t988 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l77 = t988;
                    uint32_t t989 = gm_l76;
                    uint32_t t990 = gm_l77;
                    gm_t9qkh0rsooc8d t991;
                    GM_ST(uint8_t, ((uint8_t *)&t991 + 0), ((uint8_t)99ULL));
                    gm_tb1f35qilrmun t992 = gm_f_bc3_m9eakek(t991, t989, t990, ((uint32_t)0ULL));
                    gm_l83 = t992;
                    goto gm_lb1;
                }
gm_lb72:;
                {
                    {
                        {
                            uint8_t t993 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t994 = (uint8_t)(t993 == ((uint8_t)56ULL));
                            if (!t994) {
                                goto gm_lb75;
                            }
                            goto gm_lb74;
                        }
gm_lb75:;
                        {
                            uint8_t t995 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t996 = (uint8_t)(t995 == ((uint8_t)59ULL));
                            if (!t996) {
                                goto gm_lb76;
                            }
                            goto gm_lb74;
                        }
gm_lb76:;
                        {
                            uint8_t t997 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t998 = (uint8_t)(t997 == ((uint8_t)57ULL));
                            if (!t998) {
                                goto gm_lb77;
                            }
                            goto gm_lb74;
                        }
gm_lb77:;
                        goto gm_lb73;
                    }
gm_lb74:;
                    gm_t9qkh0rsooc8d t999;
                    GM_ST(uint8_t, ((uint8_t *)&t999 + 0), ((uint8_t)100ULL));
                    gm_tb1f35qilrmun t1000 = gm_f_bc3_m9eakek(t999, ((uint32_t)4294967295ULL), ((uint32_t)0ULL), ((uint32_t)0ULL));
                    gm_l83 = t1000;
                    goto gm_lb1;
                }
gm_lb73:;
                {
                    uint8_t t1001 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t1002 = (uint8_t)(t1001 == ((uint8_t)5ULL));
                    if (!t1002) {
                        goto gm_lb78;
                    }
                    memmove(((uint8_t *)&gm_l78), (((uint8_t *)t101) + 8), 32);
                    uint8_t t1003 = gm_l1;
                    uint8_t t1004 = (uint8_t)!t1003;
                    if (t1004) {
                        gm_l156 = ((uint8_t)1);
                    } else {
                        uint32_t t1005 = GM_LD(uint32_t, (((uint8_t *)&gm_l78) + 4));
                        uint8_t t1006 = (!(t1005 == ((uint32_t)1ULL)));
                        gm_l156 = t1006;
                    }
                    uint8_t t1007 = gm_l156;
                    if (t1007) {
                        gm_l155 = ((uint8_t)1);
                    } else {
                        uint32_t t1008 = GM_LD(uint32_t, (((uint8_t *)&gm_l78) + 16));
                        uint64_t t1009 = (uint64_t)t1008;
                        uint8_t t1010 = gm_f_word_size_mu6ni08(t1009);
                        uint8_t t1011 = (uint8_t)!t1010;
                        gm_l155 = t1011;
                    }
                    uint8_t t1012 = gm_l155;
                    if (t1012) {
                        gm_tb1f35qilrmun t1013 = gm_f_bc_free_v10vouf();
                        F.ret = t1013;
                        goto gm_fret;
                    }
                    uint32_t t1014 = GM_LD(uint32_t, (((uint8_t *)&gm_l78) + 16));
                    gm_t9qkh0rsooc8d t1015;
                    GM_ST(uint8_t, ((uint8_t *)&t1015 + 0), ((uint8_t)89ULL));
                    if (!((uint64_t)(t1014) <= 255ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 510, 24);
                    uint8_t t1016 = (uint8_t)t1014;
                    uint32_t t1017 = GM_LD(uint32_t, ((uint8_t *)&gm_l78));
                    uint32_t t1018 = GM_LD(uint32_t, (((uint8_t *)&gm_l78) + 8));
                    uint32_t t1019 = GM_LD(uint32_t, (((uint8_t *)&gm_l78) + 12));
                    gm_tb1f35qilrmun t1020;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t1020 + 0), t1015);
                    GM_ST(uint8_t, ((uint8_t *)&t1020 + 1), t1016);
                    GM_ST(uint16_t, ((uint8_t *)&t1020 + 2), ((uint16_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t1020 + 4), t1017);
                    GM_ST(uint32_t, ((uint8_t *)&t1020 + 8), t1018);
                    GM_ST(uint32_t, ((uint8_t *)&t1020 + 12), t1019);
                    gm_l83 = t1020;
                    goto gm_lb1;
                }
gm_lb78:;
            }
            {
                {
                    uint8_t t1021 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t1022 = (uint8_t)(t1021 == ((uint8_t)11ULL));
                    if (!t1022) {
                        goto gm_lb79;
                    }
                    memmove(((uint8_t *)&gm_l79), (((uint8_t *)t101) + 8), 32);
                    uint8_t t1023 = gm_l1;
                    uint8_t t1024 = (uint8_t)!t1023;
                    if (t1024) {
                        gm_l158 = ((uint8_t)1);
                    } else {
                        uint32_t t1025 = GM_LD(uint32_t, ((uint8_t *)&gm_l79));
                        uint8_t t1026 = (!(t1025 == ((uint32_t)1ULL)));
                        gm_l158 = t1026;
                    }
                    uint8_t t1027 = gm_l158;
                    if (t1027) {
                        gm_l157 = ((uint8_t)1);
                    } else {
                        uint32_t t1028 = GM_LD(uint32_t, (((uint8_t *)&gm_l79) + 12));
                        uint64_t t1029 = (uint64_t)t1028;
                        uint8_t t1030 = gm_f_word_size_mu6ni08(t1029);
                        uint8_t t1031 = (uint8_t)!t1030;
                        gm_l157 = t1031;
                    }
                    uint8_t t1032 = gm_l157;
                    if (t1032) {
                        gm_tb1f35qilrmun t1033 = gm_f_bc_free_v10vouf();
                        F.ret = t1033;
                        goto gm_fret;
                    }
                    uint32_t t1034 = GM_LD(uint32_t, (((uint8_t *)&gm_l79) + 12));
                    gm_t9qkh0rsooc8d t1035;
                    GM_ST(uint8_t, ((uint8_t *)&t1035 + 0), ((uint8_t)90ULL));
                    if (!((uint64_t)(t1034) <= 255ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 514, 27);
                    uint8_t t1036 = (uint8_t)t1034;
                    uint32_t t1037 = GM_LD(uint32_t, (((uint8_t *)&gm_l79) + 4));
                    uint32_t t1038 = GM_LD(uint32_t, (((uint8_t *)&gm_l79) + 20));
                    uint32_t t1039 = GM_LD(uint32_t, (((uint8_t *)&gm_l79) + 8));
                    gm_tb1f35qilrmun t1040;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t1040 + 0), t1035);
                    GM_ST(uint8_t, ((uint8_t *)&t1040 + 1), t1036);
                    GM_ST(uint16_t, ((uint8_t *)&t1040 + 2), ((uint16_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t1040 + 4), t1037);
                    GM_ST(uint32_t, ((uint8_t *)&t1040 + 8), t1038);
                    GM_ST(uint32_t, ((uint8_t *)&t1040 + 12), t1039);
                    gm_l83 = t1040;
                    goto gm_lb1;
                }
gm_lb79:;
                {
                    uint8_t t1041 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t1042 = (uint8_t)(t1041 == ((uint8_t)71ULL));
                    if (!t1042) {
                        goto gm_lb80;
                    }
                    uint32_t t1043 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l80 = t1043;
                    uint32_t t1044 = gm_l80;
                    gm_t9qkh0rsooc8d t1045;
                    GM_ST(uint8_t, ((uint8_t *)&t1045 + 0), ((uint8_t)101ULL));
                    gm_tb1f35qilrmun t1046 = gm_f_bc3_m9eakek(t1045, t1044, ((uint32_t)0ULL), ((uint32_t)0ULL));
                    gm_l83 = t1046;
                    goto gm_lb1;
                }
gm_lb80:;
                {
                    uint8_t t1047 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t1048 = (uint8_t)(t1047 == ((uint8_t)73ULL));
                    if (!t1048) {
                        goto gm_lb81;
                    }
                    gm_t9qkh0rsooc8d t1049;
                    GM_ST(uint8_t, ((uint8_t *)&t1049 + 0), ((uint8_t)102ULL));
                    gm_tb1f35qilrmun t1050 = gm_f_bc3_m9eakek(t1049, ((uint32_t)0ULL), ((uint32_t)0ULL), ((uint32_t)0ULL));
                    gm_l83 = t1050;
                    goto gm_lb1;
                }
gm_lb81:;
                {
                    uint8_t t1051 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t1052 = (uint8_t)(t1051 == ((uint8_t)72ULL));
                    if (!t1052) {
                        goto gm_lb82;
                    }
                    uint32_t t1053 = GM_LD(uint32_t, (((uint8_t *)t101) + 8));
                    gm_l81 = t1053;
                    uint32_t t1054 = GM_LD(uint32_t, ((((uint8_t *)t101) + 8) + 4));
                    gm_l82 = t1054;
                    uint32_t t1055 = gm_l81;
                    uint32_t t1056 = gm_l82;
                    gm_t9qkh0rsooc8d t1057;
                    GM_ST(uint8_t, ((uint8_t *)&t1057 + 0), ((uint8_t)103ULL));
                    gm_tb1f35qilrmun t1058 = gm_f_bc3_m9eakek(t1057, t1055, t1056, ((uint32_t)0ULL));
                    gm_l83 = t1058;
                    goto gm_lb1;
                }
gm_lb82:;
                {
                    {
                        {
                            uint8_t t1059 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t1060 = (uint8_t)(t1059 == ((uint8_t)1ULL));
                            if (!t1060) {
                                goto gm_lb85;
                            }
                            goto gm_lb84;
                        }
gm_lb85:;
                        {
                            uint8_t t1061 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t1062 = (uint8_t)(t1061 == ((uint8_t)2ULL));
                            if (!t1062) {
                                goto gm_lb86;
                            }
                            goto gm_lb84;
                        }
gm_lb86:;
                        {
                            uint8_t t1063 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t1064 = (uint8_t)(t1063 == ((uint8_t)66ULL));
                            if (!t1064) {
                                goto gm_lb87;
                            }
                            goto gm_lb84;
                        }
gm_lb87:;
                        {
                            uint8_t t1065 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t1066 = (uint8_t)(t1065 == ((uint8_t)68ULL));
                            if (!t1066) {
                                goto gm_lb88;
                            }
                            goto gm_lb84;
                        }
gm_lb88:;
                        {
                            uint8_t t1067 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t1068 = (uint8_t)(t1067 == ((uint8_t)69ULL));
                            if (!t1068) {
                                goto gm_lb89;
                            }
                            goto gm_lb84;
                        }
gm_lb89:;
                        {
                            uint8_t t1069 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t1070 = (uint8_t)(t1069 == ((uint8_t)75ULL));
                            if (!t1070) {
                                goto gm_lb90;
                            }
                            goto gm_lb84;
                        }
gm_lb90:;
                        {
                            uint8_t t1071 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t1072 = (uint8_t)(t1071 == ((uint8_t)76ULL));
                            if (!t1072) {
                                goto gm_lb91;
                            }
                            goto gm_lb84;
                        }
gm_lb91:;
                        {
                            uint8_t t1073 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t1074 = (uint8_t)(t1073 == ((uint8_t)77ULL));
                            if (!t1074) {
                                goto gm_lb92;
                            }
                            goto gm_lb84;
                        }
gm_lb92:;
                        {
                            uint8_t t1075 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t1076 = (uint8_t)(t1075 == ((uint8_t)78ULL));
                            if (!t1076) {
                                goto gm_lb93;
                            }
                            goto gm_lb84;
                        }
gm_lb93:;
                        {
                            uint8_t t1077 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t1078 = (uint8_t)(t1077 == ((uint8_t)79ULL));
                            if (!t1078) {
                                goto gm_lb94;
                            }
                            goto gm_lb84;
                        }
gm_lb94:;
                        {
                            uint8_t t1079 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t1080 = (uint8_t)(t1079 == ((uint8_t)41ULL));
                            if (!t1080) {
                                goto gm_lb95;
                            }
                            goto gm_lb84;
                        }
gm_lb95:;
                        {
                            uint8_t t1081 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t1082 = (uint8_t)(t1081 == ((uint8_t)42ULL));
                            if (!t1082) {
                                goto gm_lb96;
                            }
                            goto gm_lb84;
                        }
gm_lb96:;
                        {
                            uint8_t t1083 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t1084 = (uint8_t)(t1083 == ((uint8_t)43ULL));
                            if (!t1084) {
                                goto gm_lb97;
                            }
                            goto gm_lb84;
                        }
gm_lb97:;
                        {
                            uint8_t t1085 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                            uint8_t t1086 = (uint8_t)(t1085 == ((uint8_t)44ULL));
                            if (!t1086) {
                                goto gm_lb98;
                            }
                            goto gm_lb84;
                        }
gm_lb98:;
                        goto gm_lb83;
                    }
gm_lb84:;
                    gm_t9qkh0rsooc8d t1087;
                    GM_ST(uint8_t, ((uint8_t *)&t1087 + 0), ((uint8_t)1ULL));
                    gm_tb1f35qilrmun t1088;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t1088 + 0), t1087);
                    GM_ST(uint8_t, ((uint8_t *)&t1088 + 1), ((uint8_t)0ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t1088 + 2), ((uint16_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t1088 + 4), ((uint32_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t1088 + 8), ((uint32_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t1088 + 12), ((uint32_t)0ULL));
                    gm_l83 = t1088;
                    goto gm_lb1;
                }
gm_lb83:;
            }
            {
                {
                    gm_tb1f35qilrmun t1089 = gm_f_bc_free_v10vouf();
                    gm_l83 = t1089;
                    goto gm_lb1;
                }
gm_lb99:;
                gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 363, 50);
            }
        }
gm_lb1:;
    }
    {
        gm_tb1f35qilrmun t1090 = gm_l83;
        F.ret = t1090;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint64_t gm_f_bc_pc_vubo137(void * a0, void * a1);
extern __attribute__((aligned(4))) uint8_t gm_f_fits16_1bnmjva(uint64_t a0);
extern __attribute__((aligned(4))) uint8_t gm_f_fits32_a5qt6pu(uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_in_memory_t2cr4s3(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_in_memory_t2cr4s3 F;
    void * gm_l0; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 26u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    void * t9 = gm_l0;
    {
        {
            {
                {
                    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t9) + 0));
                    uint8_t t11 = (uint8_t)(t10 == ((uint8_t)1ULL));
                    if (!t11) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t9) + 0));
                    uint8_t t13 = (uint8_t)(t12 == ((uint8_t)2ULL));
                    if (!t13) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t9) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)66ULL));
                    if (!t15) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l1 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l1 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 540, 43);
    }
gm_lb1:;
    uint8_t t16 = gm_l1;
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint64_t gm_f_ld1_adb1ani(void * a0);
extern __attribute__((aligned(4))) uint64_t gm_f_ld2_gce8h7a(void * a0);
extern __attribute__((aligned(4))) uint64_t gm_f_ld4_lj8nmpt(void * a0);
extern __attribute__((aligned(4))) uint64_t gm_f_ld8_ecs41ho(void * a0);
extern __attribute__((aligned(4))) uint64_t gm_f_ldn_94iknnm(void * a0, uint8_t a1);
extern __attribute__((aligned(4))) uint8_t gm_f_log2_acbegp6(uint32_t a0);
extern __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_pick_kkl1a7m(uint8_t a0, gm_t9qkh0rsooc8d a1, gm_t9qkh0rsooc8d a2, gm_t9qkh0rsooc8d a3);
inline __attribute__((aligned(4))) uint8_t gm_f_reads_upvars_gvd5s94(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_reads_upvars_gvd5s94 F;
    void * gm_l0; /* code */
    uint64_t gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* k */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 263u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = ((uint64_t)0ULL);
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 8));
    gm_l1 = t22;
    {
        for (;;) {
            uint64_t t23 = gm_l2;
            uint64_t t24 = gm_l1;
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t26 = gm_l2;
                        gm_l3 = t26;
                        void * t27 = gm_l0;
                        void * t28 = GM_LD(void *, ((uint8_t *)t27));
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t27) + 8));
                        uint64_t t30 = gm_l3;
                        if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_src6unagr666v56, 528, 15);
                        {
                            {
                                {
                                    {
                                        uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t28) + (uintptr_t)t30 * 56) + 0));
                                        uint8_t t32 = (uint8_t)(t31 == ((uint8_t)5ULL));
                                        if (!t32) {
                                            goto gm_lb9;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t28) + (uintptr_t)t30 * 56) + 0));
                                        uint8_t t34 = (uint8_t)(t33 == ((uint8_t)11ULL));
                                        if (!t34) {
                                            goto gm_lb10;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    {
                                        uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t28) + (uintptr_t)t30 * 56) + 0));
                                        uint8_t t36 = (uint8_t)(t35 == ((uint8_t)47ULL));
                                        if (!t36) {
                                            goto gm_lb11;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb11:;
                                    {
                                        uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)t28) + (uintptr_t)t30 * 56) + 0));
                                        uint8_t t38 = (uint8_t)(t37 == ((uint8_t)48ULL));
                                        if (!t38) {
                                            goto gm_lb12;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb12:;
                                    {
                                        uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)t28) + (uintptr_t)t30 * 56) + 0));
                                        uint8_t t40 = (uint8_t)(t39 == ((uint8_t)49ULL));
                                        if (!t40) {
                                            goto gm_lb13;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb13:;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
gm_lb7:;
                            {
                                goto gm_lb6;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 528, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 527, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t41 = gm_l2;
            uint64_t t42 = (uint64_t)((uint64_t)t41 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t42;
        }
    }
gm_lb1:;
    void * t43 = gm_l0;
    gm_b16_8 t44 = GM_LD(gm_b16_8, (((uint8_t *)t43) + 144));
    gm_l4 = t44;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t45 = gm_l5;
            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t47 = (t45 < t46);
            if (!t47) {
                goto gm_lb15;
            }
            {
                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t50 = gm_l5;
                {
                    {
                        void * t51 = GM_LD(void *, (((uint8_t *)t48) + (uintptr_t)t50 * 8));
                        gm_l6 = t51;
                        void * t52 = gm_l6;
                        uint8_t t53 = gm_f_reads_upvars_gvd5s94(t52);
                        if (t53) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb18;
                    }
gm_lb19:;
                    gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 533, 5);
                }
gm_lb18:;
            }
gm_lb17:;
            uint64_t t54 = gm_l5;
            uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t55;
        }
    }
gm_lb15:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_st1_aqrj474(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) void gm_f_st2_lkdmkcq(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) void gm_f_st4_38u38jn(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) void gm_f_st8_6aops52(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) void gm_f_stn_cbrtno6(void * a0, uint8_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_vm_assemble_k5irtcr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_vm_assemble_k5irtcr F;
    void * gm_l0; /* m */
    void * gm_l1; /* info */
    void * gm_l2; /* code */
    gm_b16_8 gm_l3; /* out */
    uint8_t gm_l4; /* frameless */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    uint32_t gm_l8; /* nsites */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* k */
    gm_b16_8 gm_l12; /* hidden */
    uint64_t gm_l13; /* n */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* l */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* k */
    uint32_t gm_l20; /* r */
    uint32_t gm_l21; /* local */
    GM_STACK_CHECK(&F, 1763u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    {
        void * t47 = gm_l2;
        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t47) + 8));
        gm_tb1f35qilrmun t49 = gm_f_bc_free_v10vouf();
        gm_b16_8 t50 = gm_f_make_fill_0sgj1dq((void *)NULL, cx, NULL, t48, t49, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k2n0cj5ifch)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t50;
        gm_l4 = ((uint8_t)1);
        gm_l6 = ((uint64_t)0ULL);
        void * t51 = gm_l2;
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)t51) + 8));
        gm_l5 = t52;
        {
            {
                uint64_t t53 = gm_l6;
                uint64_t t54 = gm_l5;
                uint8_t t55 = (t53 < t54);
                if (!t55) {
                    goto gm_lb39;
                }
                uint64_t t56 = (uint64_t)((uint64_t)t54 - (uint64_t)((uint64_t)1ULL));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t58 = (t56 < t57);
                if (!t58) {
                    goto gm_lb39;
                }
                for (;;) {
                    uint64_t t59 = gm_l6;
                    uint64_t t60 = gm_l5;
                    uint8_t t61 = (t59 < t60);
                    if (!t61) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                uint64_t t62 = gm_l6;
                                gm_l7 = t62;
                                void * t63 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t65 = gm_l7;
                                void * t66 = gm_l2;
                                void * t67 = GM_LD(void *, ((uint8_t *)t66));
                                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t66) + 8));
                                uint64_t t69 = gm_l7;
                                if ((uintptr_t)t69 >= (uintptr_t)(t68)) gm_trap_index((uintptr_t)t69, t68, gm_src6unagr666v56, 553, 25);
                                void * t70 = (void *)(((uint8_t *)t67) + (uintptr_t)t69 * 56);
                                void * t71 = gm_l0;
                                uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)t71) + 18));
                                gm_tb1f35qilrmun t73 = gm_f_bc_of_ga25123(t70, t72);
                                GM_ST(gm_tb1f35qilrmun, (((uint8_t *)t63) + (uintptr_t)t65 * 16), t73);
                                {
                                    {
                                        void * t74 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint64_t t76 = gm_l7;
                                        gm_t9qkh0rsooc8d t77 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t74) + (uintptr_t)t76 * 16));
                                        uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&t77) + 0));
                                        uint8_t t79 = (uint8_t)((t78 == ((uint8_t)1ULL)));
                                        if (!t79) {
                                            goto gm_lb44;
                                        }
                                        void * t80 = gm_l2;
                                        void * t81 = GM_LD(void *, ((uint8_t *)t80));
                                        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)t80) + 8));
                                        uint64_t t83 = gm_l7;
                                        if ((uintptr_t)t83 >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)t83, t82, gm_src6unagr666v56, 554, 52);
                                        void * t84 = (void *)(((uint8_t *)t81) + (uintptr_t)t83 * 56);
                                        gm_t9qkh0rsooc8d t85;
                                        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)1ULL));
                                        uint8_t t86 = gm_f_in_memory_t2cr4s3(t84);
                                        uint8_t t87 = (uint8_t)!t86;
                                        if (!t87) {
                                            goto gm_lb44;
                                        }
                                        gm_l4 = ((uint8_t)0);
                                        goto gm_lb43;
                                    }
gm_lb44:;
                                }
gm_lb43:;
                                goto gm_lb41;
                            }
gm_lb42:;
                            gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 552, 5);
                        }
gm_lb41:;
                    }
gm_lb40:;
                    uint64_t t88 = gm_l6;
                    uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t89;
                }
            }
gm_lb39:;
            for (;;) {
                uint64_t t90 = gm_l6;
                uint64_t t91 = gm_l5;
                uint8_t t92 = (t90 < t91);
                if (!t92) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t93 = gm_l6;
                            gm_l7 = t93;
                            void * t94 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t96 = gm_l7;
                            if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_src6unagr666v56, 553, 9);
                            void * t97 = gm_l2;
                            void * t98 = GM_LD(void *, ((uint8_t *)t97));
                            uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)t97) + 8));
                            uint64_t t100 = gm_l7;
                            if ((uintptr_t)t100 >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)t100, t99, gm_src6unagr666v56, 553, 25);
                            void * t101 = (void *)(((uint8_t *)t98) + (uintptr_t)t100 * 56);
                            void * t102 = gm_l0;
                            uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)t102) + 18));
                            gm_tb1f35qilrmun t104 = gm_f_bc_of_ga25123(t101, t103);
                            GM_ST(gm_tb1f35qilrmun, (((uint8_t *)t94) + (uintptr_t)t96 * 16), t104);
                            {
                                {
                                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint64_t t107 = gm_l7;
                                    if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_src6unagr666v56, 554, 12);
                                    gm_t9qkh0rsooc8d t108 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t105) + (uintptr_t)t107 * 16));
                                    uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&t108) + 0));
                                    uint8_t t110 = (uint8_t)((t109 == ((uint8_t)1ULL)));
                                    if (!t110) {
                                        goto gm_lb7;
                                    }
                                    void * t111 = gm_l2;
                                    void * t112 = GM_LD(void *, ((uint8_t *)t111));
                                    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)t111) + 8));
                                    uint64_t t114 = gm_l7;
                                    if ((uintptr_t)t114 >= (uintptr_t)(t113)) gm_trap_index((uintptr_t)t114, t113, gm_src6unagr666v56, 554, 52);
                                    void * t115 = (void *)(((uint8_t *)t112) + (uintptr_t)t114 * 56);
                                    gm_t9qkh0rsooc8d t116;
                                    GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)1ULL));
                                    uint8_t t117 = gm_f_in_memory_t2cr4s3(t115);
                                    uint8_t t118 = (uint8_t)!t117;
                                    if (!t118) {
                                        goto gm_lb7;
                                    }
                                    gm_l4 = ((uint8_t)0);
                                    goto gm_lb6;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 552, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t119 = gm_l6;
                uint64_t t120 = (uint64_t)((uint64_t)t119 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t120;
            }
        }
gm_lb1:;
    }
    {
        gm_l8 = ((uint32_t)0ULL);
        gm_l10 = ((uint64_t)0ULL);
        void * t121 = gm_l2;
        uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)t121) + 8));
        gm_l9 = t122;
        {
            for (;;) {
                uint64_t t123 = gm_l10;
                uint64_t t124 = gm_l9;
                uint8_t t125 = (t123 < t124);
                if (!t125) {
                    goto gm_lb8;
                }
                {
                    {
                        {
                            uint64_t t126 = gm_l10;
                            gm_l11 = t126;
                            void * t127 = gm_l2;
                            void * t128 = GM_LD(void *, ((uint8_t *)t127));
                            uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t127) + 8));
                            uint64_t t130 = gm_l11;
                            if ((uintptr_t)t130 >= (uintptr_t)(t129)) gm_trap_index((uintptr_t)t130, t129, gm_src6unagr666v56, 559, 12);
                            {
                                {
                                    uint8_t t131 = GM_LD(uint8_t, ((((uint8_t *)t128) + (uintptr_t)t130 * 56) + 0));
                                    uint8_t t132 = (uint8_t)(t131 == ((uint8_t)56ULL));
                                    if (!t132) {
                                        goto gm_lb14;
                                    }
                                    gm_l24 = ((uint8_t)1);
                                    goto gm_lb13;
                                }
gm_lb14:;
                                {
                                    gm_l24 = ((uint8_t)0);
                                    goto gm_lb13;
                                }
gm_lb15:;
                                gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 559, 12);
                            }
gm_lb13:;
                            uint8_t t133 = gm_l24;
                            if (t133) {
                                gm_l23 = ((uint8_t)1);
                            } else {
                                void * t134 = gm_l2;
                                void * t135 = GM_LD(void *, ((uint8_t *)t134));
                                uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)t134) + 8));
                                uint64_t t137 = gm_l11;
                                if ((uintptr_t)t137 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t137, t136, gm_src6unagr666v56, 559, 39);
                                {
                                    {
                                        uint8_t t138 = GM_LD(uint8_t, ((((uint8_t *)t135) + (uintptr_t)t137 * 56) + 0));
                                        uint8_t t139 = (uint8_t)(t138 == ((uint8_t)59ULL));
                                        if (!t139) {
                                            goto gm_lb17;
                                        }
                                        gm_l25 = ((uint8_t)1);
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    {
                                        gm_l25 = ((uint8_t)0);
                                        goto gm_lb16;
                                    }
gm_lb18:;
                                    gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 559, 39);
                                }
gm_lb16:;
                                uint8_t t140 = gm_l25;
                                gm_l23 = t140;
                            }
                            uint8_t t141 = gm_l23;
                            if (t141) {
                                gm_l22 = ((uint8_t)1);
                            } else {
                                void * t142 = gm_l2;
                                void * t143 = GM_LD(void *, ((uint8_t *)t142));
                                uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)t142) + 8));
                                uint64_t t145 = gm_l11;
                                if ((uintptr_t)t145 >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)t145, t144, gm_src6unagr666v56, 559, 69);
                                {
                                    {
                                        uint8_t t146 = GM_LD(uint8_t, ((((uint8_t *)t143) + (uintptr_t)t145 * 56) + 0));
                                        uint8_t t147 = (uint8_t)(t146 == ((uint8_t)57ULL));
                                        if (!t147) {
                                            goto gm_lb20;
                                        }
                                        gm_l26 = ((uint8_t)1);
                                        goto gm_lb19;
                                    }
gm_lb20:;
                                    {
                                        gm_l26 = ((uint8_t)0);
                                        goto gm_lb19;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 559, 69);
                                }
gm_lb19:;
                                uint8_t t148 = gm_l26;
                                gm_l22 = t148;
                            }
                            uint8_t t149 = gm_l22;
                            if (t149) {
                                void * t150 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t152 = gm_l11;
                                if ((uintptr_t)t152 >= (uintptr_t)(t151)) gm_trap_index((uintptr_t)t152, t151, gm_src6unagr666v56, 560, 13);
                                uint32_t t153 = gm_l8;
                                GM_ST(uint32_t, ((((uint8_t *)t150) + (uintptr_t)t152 * 16) + 4), t153);
                                uint32_t t154 = gm_l8;
                                uint32_t r155; bool o156 = __builtin_add_overflow(t154, ((uint32_t)1ULL), &r155);
                                if (o156) gm_trap("integer overflow in `+`", gm_src6unagr666v56, 561, 13);
                                uint32_t t157 = r155;
                                gm_l8 = t157;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 558, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t158 = gm_l10;
                uint64_t t159 = (uint64_t)((uint64_t)t158 + (uint64_t)((uint64_t)1ULL));
                gm_l10 = t159;
            }
        }
gm_lb8:;
    }
    {
        void * t160 = gm_l2;
        uint32_t t161 = gm_l8;
        uint64_t t162 = (uint64_t)t161;
        gm_b16_8 t163 = gm_f_empty_slice_thu1fog_2();
        gm_th2lqbo77pvsc t164;
        memset(&t164, 0, sizeof t164);
        gm_t52pnii5v1hm0 t165;
        GM_ST(uint16_t, (uint8_t *)&t165 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t165 + 20, 0);
        GM_ST(uint32_t, (uint8_t *)&t165 + 68, 0);
        GM_ST(uint32_t, (uint8_t *)&t165 + 92, 0);
        GM_ST(uint32_t, (uint8_t *)&t165 + 124, 0);
        GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t165 + 1), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t165 + 4), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t165 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t165 + 12), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t165 + 16), ((uint32_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t165 + 24), ((void *)0));
        GM_ST(uint64_t, ((uint8_t *)&t165 + 32), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t165 + 40), ((uint64_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t165 + 48), t163);
        GM_ST(uint32_t, ((uint8_t *)&t165 + 64), ((uint32_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t165 + 72), ((uint64_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t165 + 80), ((void *)0));
        GM_ST(uint32_t, ((uint8_t *)&t165 + 88), ((uint32_t)0ULL));
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t165 + 96), t164);
        GM_ST(uint32_t, ((uint8_t *)&t165 + 120), ((uint32_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t165 + 128), ((void *)0));
        gm_b16_8 t166 = gm_f_make_fill_kjs404n((void *)NULL, cx, NULL, t162, &t165, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k7a8icolhat)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_b16_8, (((uint8_t *)t160) + 72), t166);
        void * t167 = gm_l2;
        gm_b16_8 t168 = gm_l3;
        GM_ST(gm_b16_8, (((uint8_t *)t167) + 16), t168);
        void * t169 = gm_l2;
        uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)t169) + 160));
        if (t170) {
            gm_l27 = ((uint8_t)1);
        } else {
            void * t171 = gm_l2;
            uint64_t t172 = GM_LD(uint64_t, ((((uint8_t *)t171) + 144) + 8));
            uint8_t t173 = (t172 > ((uint64_t)0ULL));
            gm_l27 = t173;
        }
        uint8_t t174 = gm_l27;
        if (t174) {
            gm_l4 = ((uint8_t)0);
        }
        void * t175 = gm_l2;
        uint8_t t176 = gm_l4;
        GM_ST(uint8_t, (((uint8_t *)t175) + 32), t176);
        void * t177 = gm_l2;
        uint8_t t178 = gm_f_reads_upvars_gvd5s94(t177);
        if (t178) {
            void * t179 = gm_l2;
            void * t180 = gm_l2;
            uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)t180) + 104));
            if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_src6unagr666v56, 570, 25);
            uint64_t t182 = (uint64_t)(t181 / ((uint64_t)8ULL));
            if (!((uint64_t)(t182) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 570, 24);
            uint32_t t183 = (uint32_t)t182;
            GM_ST(uint32_t, (((uint8_t *)t179) + 88), t183);
            void * t184 = gm_l2;
            void * t185 = gm_l2;
            uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)t185) + 104));
            uint64_t r187; bool o188 = __builtin_add_overflow(t186, ((uint64_t)8ULL), &r187);
            if (o188) gm_trap("integer overflow in `+`", gm_src6unagr666v56, 571, 9);
            uint64_t t189 = r187;
            GM_ST(uint64_t, (((uint8_t *)t184) + 104), t189);
        }
        uint8_t t190 = gm_l4;
        uint8_t t191 = (uint8_t)!t190;
        if (t191) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t192 = gm_l1;
        uint64_t t193 = GM_LD(uint64_t, ((((uint8_t *)t192) + 112) + 8));
        gm_b16_8 t194 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t193, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kiiubtvdrqu)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l12 = t194;
        gm_l13 = ((uint64_t)0ULL);
        gm_l15 = ((uint64_t)0ULL);
        void * t195 = gm_l1;
        uint64_t t196 = GM_LD(uint64_t, ((((uint8_t *)t195) + 112) + 8));
        gm_l14 = t196;
        {
            for (;;) {
                uint64_t t197 = gm_l15;
                uint64_t t198 = gm_l14;
                uint8_t t199 = (t197 < t198);
                if (!t199) {
                    goto gm_lb22;
                }
                {
                    {
                        {
                            uint64_t t200 = gm_l15;
                            gm_l16 = t200;
                            void * t201 = gm_l1;
                            void * t202 = GM_LD(void *, (((uint8_t *)t201) + 112));
                            uint64_t t203 = GM_LD(uint64_t, ((((uint8_t *)t201) + 112) + 8));
                            uint64_t t204 = gm_l16;
                            if ((uintptr_t)t204 >= (uintptr_t)(t203)) gm_trap_index((uintptr_t)t204, t203, gm_src6unagr666v56, 577, 12);
                            uint8_t t205 = GM_LD(uint8_t, (((uint8_t *)t202) + (uintptr_t)t204 * 1));
                            if (t205) {
                                void * t206 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                uint64_t t207 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint64_t t208 = gm_l16;
                                if ((uintptr_t)t208 >= (uintptr_t)(t207)) gm_trap_index((uintptr_t)t208, t207, gm_src6unagr666v56, 578, 13);
                                void * t209 = gm_l2;
                                uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)t209) + 104));
                                if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_src6unagr666v56, 578, 26);
                                uint64_t t211 = (uint64_t)(t210 / ((uint64_t)8ULL));
                                uint64_t t212 = gm_l13;
                                uint64_t r213; bool o214 = __builtin_add_overflow(t211, t212, &r213);
                                if (o214) gm_trap("integer overflow in `+`", gm_src6unagr666v56, 578, 26);
                                uint64_t t215 = r213;
                                if (!((uint64_t)(t215) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 578, 25);
                                uint32_t t216 = (uint32_t)t215;
                                GM_ST(uint32_t, (((uint8_t *)t206) + (uintptr_t)t208 * 4), t216);
                                uint64_t t217 = gm_l13;
                                uint64_t r218; bool o219 = __builtin_add_overflow(t217, ((uint64_t)1ULL), &r218);
                                if (o219) gm_trap("integer overflow in `+`", gm_src6unagr666v56, 579, 13);
                                uint64_t t220 = r218;
                                gm_l13 = t220;
                            }
                            goto gm_lb25;
                        }
gm_lb26:;
                        gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 576, 5);
                    }
gm_lb25:;
                }
gm_lb24:;
                uint64_t t221 = gm_l15;
                uint64_t t222 = (uint64_t)((uint64_t)t221 + (uint64_t)((uint64_t)1ULL));
                gm_l15 = t222;
            }
        }
gm_lb22:;
    }
    {
        uint64_t t223 = gm_l13;
        uint8_t t224 = ((t223 == ((uint64_t)0ULL)));
        if (t224) {
            gm_b16_8 t225 = gm_l12;
            gm_b16_8 t226 = GM_LD(gm_b16_8, ((uint8_t *)&t225));
            gm_b0_1 t227 = gm_f_free_5tbvv4o((void *)NULL, cx, NULL, t226, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kojtndgobcj)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t228 = gm_l2;
        gm_b16_8 t229 = gm_l12;
        GM_ST(gm_b16_8, (((uint8_t *)t228) + 48), t229);
        void * t230 = gm_l2;
        void * t231 = gm_l2;
        uint64_t t232 = GM_LD(uint64_t, (((uint8_t *)t231) + 104));
        uint64_t t233 = gm_l13;
        uint64_t r234; bool o235 = __builtin_mul_overflow(((uint64_t)8ULL), t233, &r234);
        if (o235) gm_trap("integer overflow in `*`", gm_src6unagr666v56, 587, 18);
        uint64_t t236 = r234;
        uint64_t r237; bool o238 = __builtin_add_overflow(t232, t236, &r237);
        if (o238) gm_trap("integer overflow in `+`", gm_src6unagr666v56, 587, 5);
        uint64_t t239 = r237;
        GM_ST(uint64_t, (((uint8_t *)t230) + 104), t239);
        gm_l18 = ((uint64_t)0ULL);
        void * t240 = gm_l2;
        uint64_t t241 = GM_LD(uint64_t, (((uint8_t *)t240) + 8));
        gm_l17 = t241;
        {
            for (;;) {
                uint64_t t242 = gm_l18;
                uint64_t t243 = gm_l17;
                uint8_t t244 = (t242 < t243);
                if (!t244) {
                    goto gm_lb27;
                }
                {
                    {
                        {
                            uint64_t t245 = gm_l18;
                            gm_l19 = t245;
                            void * t246 = gm_l2;
                            void * t247 = GM_LD(void *, ((uint8_t *)t246));
                            uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)t246) + 8));
                            uint64_t t249 = gm_l19;
                            if ((uintptr_t)t249 >= (uintptr_t)(t248)) gm_trap_index((uintptr_t)t249, t248, gm_src6unagr666v56, 589, 15);
                            {
                                {
                                    uint8_t t250 = GM_LD(uint8_t, ((((uint8_t *)t247) + (uintptr_t)t249 * 56) + 0));
                                    uint8_t t251 = (uint8_t)(t250 == ((uint8_t)66ULL));
                                    if (!t251) {
                                        goto gm_lb33;
                                    }
                                    uint32_t t252 = GM_LD(uint32_t, ((((uint8_t *)t247) + (uintptr_t)t249 * 56) + 8));
                                    gm_l20 = t252;
                                    uint32_t t253 = GM_LD(uint32_t, (((((uint8_t *)t247) + (uintptr_t)t249 * 56) + 8) + 4));
                                    gm_l21 = t253;
                                    void * t254 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                    uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint64_t t256 = gm_l19;
                                    if ((uintptr_t)t256 >= (uintptr_t)(t255)) gm_trap_index((uintptr_t)t256, t255, gm_src6unagr666v56, 590, 42);
                                    uint32_t t257 = gm_l20;
                                    uint32_t t258 = gm_l21;
                                    void * t259 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                    uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint32_t t261 = gm_l21;
                                    if ((uintptr_t)t261 >= (uintptr_t)(t260)) gm_trap_index((uintptr_t)t261, t260, gm_src6unagr666v56, 590, 78);
                                    uint32_t t262 = GM_LD(uint32_t, (((uint8_t *)t259) + (uintptr_t)t261 * 4));
                                    gm_t9qkh0rsooc8d t263;
                                    GM_ST(uint8_t, ((uint8_t *)&t263 + 0), ((uint8_t)91ULL));
                                    gm_tb1f35qilrmun t264 = gm_f_bc3_m9eakek(t263, t257, t258, t262);
                                    GM_ST(gm_tb1f35qilrmun, (((uint8_t *)t254) + (uintptr_t)t256 * 16), t264);
                                    goto gm_lb32;
                                }
gm_lb33:;
                                {
                                    {
                                        {
                                            uint8_t t265 = GM_LD(uint8_t, ((((uint8_t *)t247) + (uintptr_t)t249 * 56) + 0));
                                            uint8_t t266 = (uint8_t)(t265 == ((uint8_t)1ULL));
                                            if (!t266) {
                                                goto gm_lb36;
                                            }
                                            goto gm_lb35;
                                        }
gm_lb36:;
                                        {
                                            uint8_t t267 = GM_LD(uint8_t, ((((uint8_t *)t247) + (uintptr_t)t249 * 56) + 0));
                                            uint8_t t268 = (uint8_t)(t267 == ((uint8_t)2ULL));
                                            if (!t268) {
                                                goto gm_lb37;
                                            }
                                            goto gm_lb35;
                                        }
gm_lb37:;
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    void * t269 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                    uint64_t t270 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint64_t t271 = gm_l19;
                                    if ((uintptr_t)t271 >= (uintptr_t)(t270)) gm_trap_index((uintptr_t)t271, t270, gm_src6unagr666v56, 591, 44);
                                    gm_tb1f35qilrmun t272 = gm_f_bc_free_v10vouf();
                                    GM_ST(gm_tb1f35qilrmun, (((uint8_t *)t269) + (uintptr_t)t271 * 16), t272);
                                    goto gm_lb32;
                                }
gm_lb34:;
                                {
                                    goto gm_lb32;
                                }
gm_lb38:;
                                gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 589, 9);
                            }
gm_lb32:;
                            goto gm_lb30;
                        }
gm_lb31:;
                        gm_trap("no match arm matched the scrutinee", gm_src6unagr666v56, 588, 5);
                    }
gm_lb30:;
                }
gm_lb29:;
                uint64_t t273 = gm_l18;
                uint64_t t274 = (uint64_t)((uint64_t)t273 + (uint64_t)((uint64_t)1ULL));
                gm_l18 = t274;
            }
        }
gm_lb27:;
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
extern __attribute__((aligned(4))) void * gm_f_vm_view_fo2var1(void * a0, uint64_t a1, uint64_t a2, uint64_t a3, uint8_t a4);
extern __attribute__((aligned(4))) uint8_t gm_f_word_size_mu6ni08(uint64_t a0);
