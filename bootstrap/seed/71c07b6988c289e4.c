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
typedef struct gm_csc7lc6jlkqkuq { uint64_t f0; uint64_t f1; } gm_csc7lc6jlkqkuq;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k13ckco556s_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k2r99k1gv6d_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k6c4fuabn3n_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kadkjrg8p54_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kb0phgshpcr_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kh32t1gv3ed_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjmh68k3rds_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km7q0ie45th_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_koqb0ll1q6c_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kp338cjivec_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kpcg405k59t_t;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { gm_tqs5p4n2tq19v f0; gm_tqs5p4n2tq19v f1; gm_tqs5p4n2tq19v f2; gm_tqs5p4n2tq19v f3; gm_tqs5p4n2tq19v f4; gm_tqs5p4n2tq19v f5; gm_tqs5p4n2tq19v f6; } gm_t6s1lqopkm7fs;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
typedef struct { uint8_t f0; gm_t9qkh0rsooc8d f1; uint8_t f2; uint8_t f3; uint8_t f4; uint8_t p5[3]; uint32_t f5; gm_t9805qtonbsag f6; gm_t9qkh0rsooc8d f7; uint8_t pe[3]; } gm_t7g88i52rrtm5;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { gm_b16_8 f0; gm_tf5srh4mp4b3i f1; } gm_tj64ui6kruni6;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tf5srh4mp4b3i f1; uint8_t f2; uint8_t pe[7]; } gm_tjpqvfd72o62u;
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { gm_t9805qtonbsag f0; uint64_t f1; uint8_t f2; uint8_t pe[7]; } gm_tmnrj1ud20adj;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; } gm_tq3m5qgvkpje8;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ts78ca2amthgu;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tfeab279c16rr v0; gm_tj64ui6kruni6 v1; } f1; } gm_t1jll27j7ae34;
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t6s1lqopkm7fs) == 14 && _Alignof(gm_t6s1lqopkm7fs) == 1 && offsetof(gm_t6s1lqopkm7fs, f0) == 0 && offsetof(gm_t6s1lqopkm7fs, f1) == 2 && offsetof(gm_t6s1lqopkm7fs, f2) == 4 && offsetof(gm_t6s1lqopkm7fs, f3) == 6 && offsetof(gm_t6s1lqopkm7fs, f4) == 8 && offsetof(gm_t6s1lqopkm7fs, f5) == 10 && offsetof(gm_t6s1lqopkm7fs, f6) == 12, "layout of `(?u8, ?u8, ?u8, ?u8, ?u8, ?u8, ?u8)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t7g88i52rrtm5) == 24 && _Alignof(gm_t7g88i52rrtm5) == 4 && offsetof(gm_t7g88i52rrtm5, f0) == 0 && offsetof(gm_t7g88i52rrtm5, f1) == 1 && offsetof(gm_t7g88i52rrtm5, f2) == 2 && offsetof(gm_t7g88i52rrtm5, f3) == 3 && offsetof(gm_t7g88i52rrtm5, f4) == 4 && offsetof(gm_t7g88i52rrtm5, f5) == 8 && offsetof(gm_t7g88i52rrtm5, f6) == 12 && offsetof(gm_t7g88i52rrtm5, f7) == 20, "layout of `FmtSpec`");
typedef struct { gm_tjpqvfd72o62u f0; uint8_t f1; uint8_t pe[7]; } gm_t8cc1mtbrhlpt;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_t0uuhaljsf410 f0; uint8_t f1; uint8_t pe[7]; } gm_ti6pdj2sunpe4;
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
_Static_assert(sizeof(gm_tj64ui6kruni6) == 32 && _Alignof(gm_tj64ui6kruni6) == 8 && offsetof(gm_tj64ui6kruni6, f0) == 0 && offsetof(gm_tj64ui6kruni6, f1) == 16, "layout of `(string, ?usize)`");
_Static_assert(sizeof(gm_tjpqvfd72o62u) == 32 && _Alignof(gm_tjpqvfd72o62u) == 8 && offsetof(gm_tjpqvfd72o62u, f0) == 0 && offsetof(gm_tjpqvfd72o62u, f1) == 8 && offsetof(gm_tjpqvfd72o62u, f2) == 24, "layout of `SoaInfo`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tmnrj1ud20adj) == 24 && _Alignof(gm_tmnrj1ud20adj) == 8 && offsetof(gm_tmnrj1ud20adj, f0) == 0 && offsetof(gm_tmnrj1ud20adj, f1) == 8 && offsetof(gm_tmnrj1ud20adj, f2) == 16, "layout of `Number`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t7g88i52rrtm5 v0; gm_b16_8 v1; } f1; } gm_tpu7cfmd3m0cd;
_Static_assert(sizeof(gm_tq3m5qgvkpje8) == 40 && _Alignof(gm_tq3m5qgvkpje8) == 8 && offsetof(gm_tq3m5qgvkpje8, f0) == 0 && offsetof(gm_tq3m5qgvkpje8, f1) == 16 && offsetof(gm_tq3m5qgvkpje8, f2) == 24, "layout of `(string, usize, string)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ts78ca2amthgu) == 40 && _Alignof(gm_ts78ca2amthgu) == 8 && offsetof(gm_ts78ca2amthgu, f0) == 0 && offsetof(gm_ts78ca2amthgu, f1) == 8 && offsetof(gm_ts78ca2amthgu, f2) == 24, "layout of `(ty: Ty, name: string, span: Span)`");
typedef struct { uint32_t f0; gm_tkn42u7na3t81 f1; } gm_tuo61a5rdrbtf;
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
_Static_assert(sizeof(gm_t1jll27j7ae34) == 56 && _Alignof(gm_t1jll27j7ae34) == 8 && offsetof(gm_t1jll27j7ae34, f0) == 0 && offsetof(gm_t1jll27j7ae34, f1) == 8, "layout of `Parsed`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t8cc1mtbrhlpt) == 40 && _Alignof(gm_t8cc1mtbrhlpt) == 8 && offsetof(gm_t8cc1mtbrhlpt, f0) == 0 && offsetof(gm_t8cc1mtbrhlpt, f1) == 32, "layout of `?SoaInfo`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t419mo45g7j0a v0; void * v1; } f1; } gm_th1g69d7vpipg;
_Static_assert(sizeof(gm_ti6pdj2sunpe4) == 72 && _Alignof(gm_ti6pdj2sunpe4) == 8 && offsetof(gm_ti6pdj2sunpe4, f0) == 0 && offsetof(gm_ti6pdj2sunpe4, f1) == 64, "layout of `?TemplateArgs`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tpu7cfmd3m0cd) == 32 && _Alignof(gm_tpu7cfmd3m0cd) == 8 && offsetof(gm_tpu7cfmd3m0cd, f0) == 0 && offsetof(gm_tpu7cfmd3m0cd, f1) == 8, "layout of `SpecResult`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_tuo61a5rdrbtf) == 12 && _Alignof(gm_tuo61a5rdrbtf) == 4 && offsetof(gm_tuo61a5rdrbtf, f0) == 0 && offsetof(gm_tuo61a5rdrbtf, f1) == 4, "layout of `(param: u32, args: ?Ty)`");
typedef struct { gm_th1g69d7vpipg f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; void * f4; } gm_t150deeftog49;
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
typedef struct { gm_th1g69d7vpipg f0; void * f1; void * f2; uint32_t f3; uint8_t pe[4]; } gm_t9i38ih07bojq;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_th1g69d7vpipg) == 40 && _Alignof(gm_th1g69d7vpipg) == 8 && offsetof(gm_th1g69d7vpipg, f0) == 0 && offsetof(gm_th1g69d7vpipg, f1) == 8, "layout of `WriteSink`");
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_t150deeftog49) == 96 && _Alignof(gm_t150deeftog49) == 8 && offsetof(gm_t150deeftog49, f0) == 0 && offsetof(gm_t150deeftog49, f1) == 40 && offsetof(gm_t150deeftog49, f2) == 56 && offsetof(gm_t150deeftog49, f3) == 72 && offsetof(gm_t150deeftog49, f4) == 88, "layout of `WriteExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
_Static_assert(sizeof(gm_t9i38ih07bojq) == 64 && _Alignof(gm_t9i38ih07bojq) == 8 && offsetof(gm_t9i38ih07bojq, f0) == 0 && offsetof(gm_t9i38ih07bojq, f1) == 40 && offsetof(gm_t9i38ih07bojq, f2) == 48 && offsetof(gm_t9i38ih07bojq, f3) == 56, "layout of `WriteDeferredExpr`");
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; gm_t5sshbe29di0m v1; uint8_t v2; } f1; } gm_thpk8dcp27dtj;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; uint32_t v1; uint32_t v2; uint32_t v3; gm_tiilmfd16v3fc v4; gm_tnpifv20irnph v5; uint32_t v6; gm_tcc1rq4n1avb2 v7; gm_t88rcucg1b7uk v8; gm_thpk8dcp27dtj v9; uint64_t v10; gm_t88rcucg1b7uk v11; } f1; } gm_t6c63nqn0p47o;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_thpk8dcp27dtj v1; uint32_t v2; gm_ts78ca2amthgu v3; gm_t88rcucg1b7uk v4; } f1; } gm_tcjjkn504rre8;
_Static_assert(sizeof(gm_thpk8dcp27dtj) == 104 && _Alignof(gm_thpk8dcp27dtj) == 8 && offsetof(gm_thpk8dcp27dtj, f0) == 0 && offsetof(gm_thpk8dcp27dtj, f1) == 8, "layout of `Untyped`");
typedef struct { gm_t08olq97rscn3 f0; gm_t5si4verbkncp f1; } gm_tjtk8h3nu7tan;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
_Static_assert(sizeof(gm_t6c63nqn0p47o) == 112 && _Alignof(gm_t6c63nqn0p47o) == 8 && offsetof(gm_t6c63nqn0p47o, f0) == 0 && offsetof(gm_t6c63nqn0p47o, f1) == 8, "layout of `DeclValue`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v0; gm_tjtk8h3nu7tan v1; gm_t5si4verbkncp v2; } f1; } gm_t7gks08e82ne4;
_Static_assert(sizeof(gm_tcjjkn504rre8) == 112 && _Alignof(gm_tcjjkn504rre8) == 8 && offsetof(gm_tcjjkn504rre8, f0) == 0 && offsetof(gm_tcjjkn504rre8, f1) == 8, "layout of `LocalBinding`");
typedef struct { gm_tcjjkn504rre8 f0; uint8_t f1; uint8_t pe[7]; } gm_tj1k2redtkk85;
_Static_assert(sizeof(gm_tjtk8h3nu7tan) == 128 && _Alignof(gm_tjtk8h3nu7tan) == 8 && offsetof(gm_tjtk8h3nu7tan, f0) == 0 && offsetof(gm_tjtk8h3nu7tan, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_t7gks08e82ne4) == 136 && _Alignof(gm_t7gks08e82ne4) == 8 && offsetof(gm_t7gks08e82ne4, f0) == 0 && offsetof(gm_t7gks08e82ne4, f1) == 8, "layout of `ArgKind`");
typedef struct { gm_t7gks08e82ne4 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tghiimnea794m;
_Static_assert(sizeof(gm_tj1k2redtkk85) == 120 && _Alignof(gm_tj1k2redtkk85) == 8 && offsetof(gm_tj1k2redtkk85, f0) == 0 && offsetof(gm_tj1k2redtkk85, f1) == 112, "layout of `?LocalBinding`");
_Static_assert(sizeof(gm_tghiimnea794m) == 152 && _Alignof(gm_tghiimnea794m) == 8 && offsetof(gm_tghiimnea794m, f0) == 0 && offsetof(gm_tghiimnea794m, f1) == 136, "layout of `Arg`");
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_align_of_mks0ipd {
    gm_frame h;
    gm_taari1s0m51a7 ret;
};
struct gm_fr_block_of_2gjl2i1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_block_typed_e7svg7n {
    gm_frame h;
    void * ret;
};
struct gm_fr_build_write_k6dcf8r {
    gm_frame h;
    gm_th1g69d7vpipg l1; /* sink */
    gm_t0uuhaljsf410 l11; /* ta */
    gm_trqfvmjtt4sij l20; /* stmts */
    void * ret;
};
struct gm_fr_check_spec_4vp7jhg {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_check_template_brtb8t0 {
    gm_frame h;
    gm_tfeab279c16rr l2; /* parsed */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_const_template_5dvtt1m {
    gm_frame h;
    gm_tv2uf4leil5hq l10; /* b */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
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
struct gm_fr_empty_slice_73v4ttb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb {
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
struct gm_fr_empty_slice_moftl2f {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_n936iee {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj_2 {
    gm_frame h;
    gm_b16_8 ret;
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
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
};
struct gm_fr_fn_name_at_5o2j1h9 {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_fn_written_qtvia9n {
    gm_frame h;
    gm_t4gut2c9fj1kt l2; /* d */
    gm_t4gut2c9fj1kt l4; /* d */
    gm_b0_1 ret;
};
struct gm_fr_format_0t8rkc3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_2h4f9a5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_2rf8n5r {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4duro1p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_68lf2sm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9r6mq5d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_cnhv2id {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_cub3u7l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_f2fgi8v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h02tha7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_j79pp86 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jvf1ma2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_k6j7893 {
    gm_frame h;
    gm_tq3m5qgvkpje8 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_ksi8bsm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_les73rv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mlqiori {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_oq31u8d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_td6patj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_has_param_u9t0efs {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_5dhgg4i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ir0h3tc_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_qtk22f3 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mark_vedqs3l {
    gm_frame h;
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_number_at_esf7qkk {
    gm_frame h;
    gm_tmnrj1ud20adj ret;
};
struct gm_fr_numbered_error_07hll20 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* t */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_parse_spec_iod83cp {
    gm_frame h;
    gm_tpu7cfmd3m0cd ret;
};
struct gm_fr_parse_template_rlpl2k8 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* pieces */
    gm_trqfvmjtt4sij l2; /* specs */
    gm_trqfvmjtt4sij l3; /* cur */
    gm_trqfvmjtt4sij l4; /* indices */
    gm_t1jll27j7ae34 ret;
};
struct gm_fr_placeholders_text_rtvia6b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_0p2fb2b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d6c76ud_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp {
    gm_frame h;
    gm_t5si4verbkncp l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_tu9od693vb52r l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_nbmosph {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_ucgmlo2 {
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
struct gm_fr_regrow_61fb705 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_a6uf79v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_thihbkv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_resolve_write_e97fjom {
    gm_frame h;
    gm_tfeab279c16rr l12; /* t */
    gm_tfeab279c16rr l14; /* parsed */
    gm_trqfvmjtt4sij l20; /* stmts */
    gm_trqfvmjtt4sij l21; /* fields */
    gm_b0_1 ret;
};
struct gm_fr_show_8uijkbs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_fsnl6fa {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_slice_5dt9121 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_source_offset_of_vlcjdq6 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_span_text_sv6qv18 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_string_ty_j74ff0o {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_temp_ilbvj8q {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_template_args_vf1gdn1 {
    gm_frame h;
    gm_tfeab279c16rr l6; /* t */
    gm_t4gut2c9fj1kt l8; /* d */
    gm_tfeab279c16rr l13; /* parsed */
    gm_trqfvmjtt4sij l16; /* stmts */
    gm_trqfvmjtt4sij l17; /* values */
    gm_t5si4verbkncp l18; /* a */
    gm_trqfvmjtt4sij l31; /* vals */
    gm_tghiimnea794m l34; /* a */
    gm_t5si4verbkncp l35; /* e */
    gm_trqfvmjtt4sij l37; /* reads */
    gm_ti6pdj2sunpe4 ret;
};
struct gm_fr_u8_ty_afkvj25 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_write_deferred_kbicf34 {
    gm_frame h;
    gm_th1g69d7vpipg l1; /* sink */
    gm_t5si4verbkncp l7; /* e */
    gm_trqfvmjtt4sij l10; /* elems */
    gm_tghiimnea794m l13; /* a */
    gm_t5si4verbkncp l14; /* e */
    gm_trqfvmjtt4sij l15; /* ts */
    gm_tu9od693vb52r l18; /* x */
    void * ret;
};
struct gm_fr_write_table_5n1kjkn {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* stmts */
    gm_trqfvmjtt4sij l6; /* fields */
    gm_b0_1 ret;
};
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq5307j5k9ms(const uint8_t *a, const uint8_t *b);
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb44cb3cf1n(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b);
inline bool gm_equ1rt9sffme(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_align_of_mks0ipd(uint8_t a0);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_build_write_k6dcf8r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_build_write_k6dcf8r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_check_spec_4vp7jhg(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_check_spec_4vp7jhg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_check_template_brtb8t0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2, gm_tkn42u7na3t81 a3);
__attribute__((aligned(4))) void gm_f_check_template_brtb8t0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2, gm_tkn42u7na3t81 a3);
__attribute__((aligned(4))) void gm_f_const_string_jdjj62s(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_const_string_jdjj62s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_const_template_5dvtt1m(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint32_t a3);
__attribute__((aligned(4))) void gm_f_const_template_5dvtt1m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint32_t a3);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void gm_f_default_spec_9ntjq2s(void *gm_out);
__attribute__((aligned(4))) void * gm_f_elements_tuple_gdm5n6q(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_elements_tuple_gdm5n6q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_moftl2f(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n936iee(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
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
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_fn_name_at_5o2j1h9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) void gm_f_fn_name_at_5o2j1h9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_written_qtvia9n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_written_qtvia9n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0t8rkc3(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0t8rkc3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2h4f9a5(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2h4f9a5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2rf8n5r(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2rf8n5r_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4duro1p(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4duro1p_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_68lf2sm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_68lf2sm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9r6mq5d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9r6mq5d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_b73b468(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_b73b468_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cnhv2id(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cnhv2id_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cub3u7l(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cub3u7l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f2fgi8v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f2fgi8v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h02tha7(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h02tha7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j79pp86(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j79pp86_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jvf1ma2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jvf1ma2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k6j7893(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k6j7893_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ksi8bsm(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ksi8bsm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_les73rv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_les73rv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mlqiori(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mlqiori_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_oq31u8d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_oq31u8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rkil4k4(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rkil4k4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_td6patj(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_td6patj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_default_spec_cdd8jng(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_kind_k6vulah(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_qtk22f3(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_qtk22f3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_lookup_local_6f38t7p(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_module_name_cukfp7t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_module_name_cukfp7t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_csc7lc6jlkqkuq gm_f_mark_vedqs3l(void * a0);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_new_2pnaa87(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_2pnaa87_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_dsbahke_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ges19gd(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ges19gd_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_number_at_esf7qkk(void *gm_out, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_tmnrj1ud20adj gm_f_number_at_esf7qkk_c(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_numbered_error_07hll20(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_numbered_error_07hll20_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_parse_spec_iod83cp(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_spec_iod83cp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_template_rlpl2k8(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_template_rlpl2k8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_placeholders_text_rtvia6b(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_placeholders_text_rtvia6b_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0p2fb2b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tuo61a5rdrbtf a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0p2fb2b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tuo61a5rdrbtf a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nbmosph(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nbmosph_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a6uf79v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a6uf79v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_thihbkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_thihbkv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_resolve_write_e97fjom(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_resolve_write_e97fjom_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_h9ikvs5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_h9ikvs5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_soa_columns_tuple_ns477md(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_soa_columns_tuple_ns477md_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_soa_of_jufdcj2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_soa_of_jufdcj2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_source_offset_of_vlcjdq6(gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_span_text_sv6qv18(void * a0, gm_cseahvg8v7p0vs a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void gm_f_template_args_vf1gdn1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_template_args_vf1gdn1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_var_kind_1sl5sig(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_var_kind_1sl5sig_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_write_deferred_kbicf34(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_write_deferred_kbicf34_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_table_5n1kjkn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_table_5n1kjkn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
extern const gm_k13ckco556s_t gm_k13ckco556s[1] __attribute__((aligned(8)));
extern const gm_k2r99k1gv6d_t gm_k2r99k1gv6d[1] __attribute__((aligned(8)));
extern const gm_k6c4fuabn3n_t gm_k6c4fuabn3n[1] __attribute__((aligned(8)));
extern const gm_kadkjrg8p54_t gm_kadkjrg8p54[1] __attribute__((aligned(8)));
extern const gm_kb0phgshpcr_t gm_kb0phgshpcr[1] __attribute__((aligned(8)));
extern const gm_kh32t1gv3ed_t gm_kh32t1gv3ed[1] __attribute__((aligned(8)));
extern const gm_kjmh68k3rds_t gm_kjmh68k3rds[1] __attribute__((aligned(8)));
extern const gm_km7q0ie45th_t gm_km7q0ie45th[1] __attribute__((aligned(8)));
extern const gm_koqb0ll1q6c_t gm_koqb0ll1q6c[1] __attribute__((aligned(8)));
extern const gm_kp338cjivec_t gm_kp338cjivec[1] __attribute__((aligned(8)));
extern const gm_kpcg405k59t_t gm_kpcg405k59t[1] __attribute__((aligned(8)));
extern const uint8_t gm_s23qsffuqlc1v[25];
extern const uint8_t gm_s378kfmdl5enf[17];
extern const uint8_t gm_s3on77ql0ndko[17];
extern const uint8_t gm_s4087kcl9bpus[29];
extern const uint8_t gm_s40jlud5pi248[16];
extern const uint8_t gm_s4k55k154s62m[120];
extern const uint8_t gm_s4kt3mhlp0or9[11];
extern const uint8_t gm_s584medjf11u9[20];
extern const uint8_t gm_s5q33up034m64[37];
extern const uint8_t gm_s6of1cedjphs7[3];
extern const uint8_t gm_s721l5hj93rdl[50];
extern const uint8_t gm_s7an5gtrdgen2[14];
extern const uint8_t gm_s8f0u3tjempi4[53];
extern const uint8_t gm_s92lujmr0a2c3[35];
extern const uint8_t gm_s93i7ga7kbfpu[34];
extern const uint8_t gm_sacrl98mg5g43[121];
extern const uint8_t gm_sc4vvo9i5cgel[86];
extern const uint8_t gm_scak4selic6pl[21];
extern const uint8_t gm_scne9acm49p4h[11];
extern const uint8_t gm_sf1qb0mllbs1p[34];
extern const uint8_t gm_sfl0j5tlur0e6[55];
extern const uint8_t gm_sfl0m0vifcu3m[82];
extern const uint8_t gm_sfu0in59pituf[62];
extern const uint8_t gm_sggmh06s4b0cs[23];
extern const uint8_t gm_sghh3jr7dlapd[66];
extern const uint8_t gm_shv1k5m05egbe[6];
extern const uint8_t gm_sjil3d717dq6h[63];
extern const uint8_t gm_sl9bj93djc5da[38];
extern const uint8_t gm_sm35km518bh68[52];
extern const uint8_t gm_smhli04hme60d[30];
extern const uint8_t gm_smjth8dldg6d0[59];
extern const uint8_t gm_smom6v4b4s28c[52];
extern const uint8_t gm_smvgcg1j21t6v[27];
extern const uint8_t gm_sn916351kmsu6[36];
extern const uint8_t gm_snf4l98ljss2u[89];
extern const uint8_t gm_snuinkttlbd28[14];
extern const uint8_t gm_soreld657hea2[25];
extern const uint8_t gm_sp920qd66qq8t[20];
extern const uint8_t gm_sppcm1qavsp1k[80];
extern const uint8_t gm_sqcvjnsub5bfs[53];
extern const uint8_t gm_sqqi4njr3i0t4[46];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr5s632lvio16[62];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src6d57grm686e3[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcrorgjlg51brd[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_srundlmqvm06p[60];
extern const uint8_t gm_sruq3cf9ro3q2[66];
extern const uint8_t gm_st4gqcsm35nph[90];
extern const uint8_t gm_suo9n1e1rnjb6[20];
extern const uint8_t gm_sutmkmalrac6l[45];
extern const uint8_t gm_sves946fckobv[104];
extern const uint8_t gm_svgiumrfk8vkf[73];
extern const gm_tmpl gm_tpl1nqa0en23gvp;
extern const gm_tmpl gm_tpl7ilj5n9objtq;
extern const gm_tmpl gm_tpl7m3t7r6fqpf7;
extern const gm_tmpl gm_tpl8nvimfep33sn;
extern const gm_tmpl gm_tpl9va1ubk8bean;
extern const gm_tmpl gm_tplbnt4jnaihcvu;
extern const gm_tmpl gm_tple0332mlih7si;
extern const gm_tmpl gm_tplg91jq41nbbkt;
extern const gm_tmpl gm_tplhciekfbsqng7;
extern const gm_tmpl gm_tpllf7nufk7lvkm;
extern const gm_tmpl gm_tpllihoeldkkkhv;
extern const gm_tmpl gm_tplm8s7gnb70j1j;
extern const gm_tmpl gm_tplm9t4pej720h2;
extern const gm_tmpl gm_tplnlqa25lecq48;
extern const gm_tmpl gm_tplnrt3ito76b2v;
extern const gm_tmpl gm_tploj8vgi84m11i;
extern const gm_tmpl gm_tplsnmu9a7htqov;
extern const gm_tmpl gm_tplu3gnb6pu4f3h;
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq5307j5k9ms(const uint8_t *a, const uint8_t *b) {
    if (a[1] != b[1]) return false;
    return !a[1] || gm_equ1rt9sffme(a, b);
}
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b) {
    return (a[0] != 0) == (b[0] != 0);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint16_t, a) == GM_LD(uint16_t, b);
}
inline bool gm_eqb44cb3cf1n(const uint8_t *a, const uint8_t *b) {
    if (a[1] != b[1]) return false;
    return !a[1] || gm_eqjmccqdb90f(a, b);
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq929lennfd3(a + 0, b + 0)) return false;
    if (!gm_eq9oqmmiu8qc(a + 2, b + 2)) return false;
    return true;
}
inline bool gm_equ1rt9sffme(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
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
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_block_of_2gjl2i1 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* stmts */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_l1;
    gm_tl874t2atnlh3 t6 = gm_l2;
    void * t7 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t4, t5, ((void *)0), t6);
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
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_block_of_2gjl2i1 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* stmts */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_l1;
    gm_tl874t2atnlh3 t6 = gm_l2;
    void * t7 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t4, t5, ((void *)0), t6);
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
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_block_typed_e7svg7n F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_b16_8 gm_l1; /* stmts */
    void * gm_l2; /* tail */
    gm_tl874t2atnlh3 gm_l3; /* span */
    GM_STACK_CHECK(&F, 228u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_tl874t2atnlh3 t5 = gm_l3;
    gm_tgabaikr08mjg t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 36, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(void *, ((uint8_t *)&t6 + 16), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 24), t5);
    void * t7 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kh32t1gv3ed)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t8 = gm_l3;
    gm_t2utdmquh0c0o t9;
    memset(&t9, 0, sizeof t9);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)47ULL));
    GM_ST(void *, ((uint8_t *)&t9 + 8), t7);
    void * t10 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t9, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_73v4ttb F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_g3tddrb F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 96)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_moftl2f(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_moftl2f F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n936iee(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_n936iee F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vj3ckdj_2 F;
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
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_file_o15fqku F;
    void * gm_l0; /* sm */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcv1nri2247d2r, 115, 75);
    void * t6 = (void *)(((uint8_t *)t3) + (uintptr_t)t5 * 80);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0t8rkc3(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0t8rkc3 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sn916351kmsu6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9va1ubk8bean), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0t8rkc3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0t8rkc3 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sn916351kmsu6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9va1ubk8bean), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2h4f9a5(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2h4f9a5 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sf1qb0mllbs1p));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplg91jq41nbbkt), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2h4f9a5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2h4f9a5 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sf1qb0mllbs1p));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplg91jq41nbbkt), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2rf8n5r(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2rf8n5r F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sghh3jr7dlapd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl8nvimfep33sn), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2rf8n5r_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2rf8n5r F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sghh3jr7dlapd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl8nvimfep33sn), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4duro1p(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_4duro1p F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smjth8dldg6d0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbnt4jnaihcvu), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4duro1p_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_4duro1p F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smjth8dldg6d0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbnt4jnaihcvu), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_68lf2sm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_68lf2sm F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scak4selic6pl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllihoeldkkkhv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_68lf2sm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_68lf2sm F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scak4selic6pl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllihoeldkkkhv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9r6mq5d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_9r6mq5d F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s40jlud5pi248));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnrt3ito76b2v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9r6mq5d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_9r6mq5d F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s40jlud5pi248));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnrt3ito76b2v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cnhv2id(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_cnhv2id F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svgiumrfk8vkf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(72));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllf7nufk7lvkm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cnhv2id_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_cnhv2id F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svgiumrfk8vkf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(72));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllf7nufk7lvkm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cub3u7l(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_cub3u7l F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr5s632lvio16));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhciekfbsqng7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cub3u7l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_cub3u7l F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr5s632lvio16));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhciekfbsqng7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f2fgi8v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_f2fgi8v F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_st4gqcsm35nph));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(89));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsnmu9a7htqov), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f2fgi8v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_f2fgi8v F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_st4gqcsm35nph));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(89));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsnmu9a7htqov), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h02tha7(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_h02tha7 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_suo9n1e1rnjb6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tple0332mlih7si), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h02tha7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_h02tha7 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_suo9n1e1rnjb6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tple0332mlih7si), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j79pp86(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_j79pp86 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sacrl98mg5g43));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(120));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplu3gnb6pu4f3h), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j79pp86_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_j79pp86 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sacrl98mg5g43));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(120));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplu3gnb6pu4f3h), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jvf1ma2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jvf1ma2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqcvjnsub5bfs));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tploj8vgi84m11i), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jvf1ma2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jvf1ma2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqcvjnsub5bfs));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tploj8vgi84m11i), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k6j7893(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_k6j7893 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sruq3cf9ro3q2));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_b73b468((void *)NULL, cx, NULL, &(*(gm_tq3m5qgvkpje8 *)((uint8_t *)a0)), ((void *)&gm_tplm9t4pej720h2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k6j7893_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_k6j7893 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sruq3cf9ro3q2));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_b73b468_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tq3m5qgvkpje8 *)((uint8_t *)a0)), ((void *)&gm_tplm9t4pej720h2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ksi8bsm(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ksi8bsm F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5q33up034m64));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_rkil4k4((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplnlqa25lecq48), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ksi8bsm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ksi8bsm F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5q33up034m64));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_rkil4k4_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplnlqa25lecq48), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_les73rv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_les73rv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfl0m0vifcu3m));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(81));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1nqa0en23gvp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_les73rv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_les73rv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfl0m0vifcu3m));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(81));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1nqa0en23gvp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mlqiori(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mlqiori F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s92lujmr0a2c3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(34));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7ilj5n9objtq), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mlqiori_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mlqiori F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s92lujmr0a2c3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(34));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7ilj5n9objtq), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_oq31u8d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_oq31u8d F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smhli04hme60d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplm8s7gnb70j1j), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_oq31u8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_oq31u8d F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smhli04hme60d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplm8s7gnb70j1j), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_td6patj(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_td6patj F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snuinkttlbd28));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7m3t7r6fqpf7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_td6patj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_td6patj F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snuinkttlbd28));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7m3t7r6fqpf7), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_param_u9t0efs F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 45u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 40));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 40) + 8));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 317, 57);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)1ULL));
    uint8_t t8 = (!(t7 == ((uint8_t)0ULL)));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2) {
    struct gm_fr_int_ci6airg F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* signed */
    uint16_t gm_l2; /* bits */
    GM_STACK_CHECK(&F, 94u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    uint16_t t4 = gm_l2;
    gm_tjcj4j2gbh6c8 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(uint16_t, ((uint8_t *)&t5 + 2), t4);
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
    GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t6 + 8), t5);
    gm_t88rcucg1b7uk t7 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t6);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2) {
    struct gm_fr_int_ci6airg F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* signed */
    uint16_t gm_l2; /* bits */
    GM_STACK_CHECK(&F, 94u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    uint16_t t4 = gm_l2;
    gm_tjcj4j2gbh6c8 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(uint16_t, ((uint8_t *)&t5 + 2), t4);
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
    GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t6 + 8), t5);
    gm_t88rcucg1b7uk t7 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t6);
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
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5dhgg4i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_73v4ttb();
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
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5dhgg4i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_73v4ttb();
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
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj_2();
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
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj_2();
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
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nof7vfj F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rcd2jln();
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
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nof7vfj F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rcd2jln();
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
inline __attribute__((aligned(4))) void gm_f_list_qtk22f3(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_qtk22f3 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_moftl2f();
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
inline __attribute__((aligned(4))) void gm_f_list_qtk22f3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_qtk22f3 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_moftl2f();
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb();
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb_2();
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb_2();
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb();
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
inline __attribute__((aligned(4))) gm_csc7lc6jlkqkuq gm_f_mark_vedqs3l(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mark_vedqs3l F;
    void * gm_l0; /* ds */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 48));
    gm_t2lqu8jsj511d t6;
    GM_ST(uint64_t, ((uint8_t *)&t6 + 0), t3);
    GM_ST(uint64_t, ((uint8_t *)&t6 + 8), t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
gm_fprop:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_placeholders_text_rtvia6b(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_placeholders_text_rtvia6b F;
    uint64_t gm_l0; /* n */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    uint64_t t2 = gm_l0;
    uint8_t t3 = ((t2 == ((uint64_t)1ULL)));
    if (t3) {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s7an5gtrdgen2));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(13));
        gm_l1 = t4;
    } else {
        uint64_t t5 = gm_l0;
        gm_t4ce0jd3tdro4 t6;
        GM_ST(uint64_t, ((uint8_t *)&t6 + 0), t5);
        gm_b16_8 t7 = gm_f_format_9r6mq5d((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
        gm_l1 = t8;
    }
    gm_b16_8 t9 = gm_l1;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_placeholders_text_rtvia6b_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_placeholders_text_rtvia6b F;
    uint64_t gm_l0; /* n */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    uint64_t t2 = gm_l0;
    uint8_t t3 = ((t2 == ((uint64_t)1ULL)));
    if (t3) {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s7an5gtrdgen2));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(13));
        gm_l1 = t4;
    } else {
        uint64_t t5 = gm_l0;
        gm_t4ce0jd3tdro4 t6;
        GM_ST(uint64_t, ((uint8_t *)&t6 + 0), t5);
        gm_b16_8 t7 = gm_f_format_9r6mq5d_sso7d0d((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
        gm_l1 = t8;
    }
    gm_b16_8 t9 = gm_l1;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0p2fb2b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tuo61a5rdrbtf a1) {
    struct gm_fr_push_0p2fb2b F;
    void * gm_l0; /* l */
    gm_tuo61a5rdrbtf gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_n936iee();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_thihbkv((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tuo61a5rdrbtf t15 = gm_l1;
    GM_ST(gm_tuo61a5rdrbtf, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0p2fb2b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tuo61a5rdrbtf a1) {
    struct gm_fr_push_0p2fb2b F;
    void * gm_l0; /* l */
    gm_tuo61a5rdrbtf gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_n936iee();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_thihbkv_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tuo61a5rdrbtf t15 = gm_l1;
    GM_ST(gm_tuo61a5rdrbtf, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud_2 F;
    void * gm_l0; /* l */
    gm_trcmmd12cefb1 gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)&gm_l1), 32);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud_2 F;
    void * gm_l0; /* l */
    gm_trcmmd12cefb1 gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)&gm_l1), 32);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 96), ((uint8_t *)&F.l1), 96);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 96)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 88), ((uint8_t *)&F.l1), 88);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 88), ((uint8_t *)&F.l1), 88);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 96), ((uint8_t *)&F.l1), 96);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 96)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_push_k3l9nic F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j4iu2lk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = gm_l1;
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_push_k3l9nic F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j4iu2lk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = gm_l1;
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nbmosph(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_nbmosph F;
    void * gm_l0; /* l */
    gm_t7g88i52rrtm5 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_moftl2f();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_a6uf79v((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)a1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nbmosph_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_nbmosph F;
    void * gm_l0; /* l */
    gm_t7g88i52rrtm5 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_moftl2f();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_a6uf79v_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)a1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)96ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)96ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a6uf79v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_a6uf79v F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a6uf79v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_a6uf79v F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j4iu2lk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j4iu2lk F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_thihbkv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_thihbkv F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_thihbkv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_thihbkv F;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_slice_5dt9121 F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* is_const */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    GM_STACK_CHECK(&F, 102u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_tbngattl1fo51 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 4), t4);
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)10ULL));
    GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t6 + 8), t5);
    gm_t88rcucg1b7uk t7 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t6);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_slice_5dt9121 F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* is_const */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    GM_STACK_CHECK(&F, 102u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_tbngattl1fo51 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 4), t4);
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)10ULL));
    GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t6 + 8), t5);
    gm_t88rcucg1b7uk t7 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t6);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_span_text_sv6qv18(void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_text_sv6qv18 F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK_SHALLOW(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t7 = gm_f_file_o15fqku(t5, t6);
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 16));
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 16) + 8));
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t12 = (uintptr_t)t10;
    uint64_t t13 = (uintptr_t)t11;
    if (t12 > t13 || t13 > (uintptr_t)t9) gm_trap_slice(t12, t13, t9, gm_srcrorgjlg51brd, 753, 60);
    uint64_t t14 = ((uintptr_t)t11) - (uintptr_t)t10;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(((uint8_t *)t8 + (uintptr_t)t10 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(t14));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_string_ty_j74ff0o F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_f_u8_ty_afkvj25((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t5 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t2, ((uint8_t)1), t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_string_ty_j74ff0o F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_f_u8_ty_afkvj25_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t5 = gm_f_slice_5dt9121_sso7d0d((void *)NULL, cx, NULL, t2, ((uint8_t)1), t4);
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
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_temp_ilbvj8q F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shv1k5m05egbe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tl874t2atnlh3 t5 = gm_l2;
    uint32_t t6 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1), t5);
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
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_temp_ilbvj8q F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shv1k5m05egbe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tl874t2atnlh3 t5 = gm_l2;
    uint32_t t6 = gm_f_new_local_003h9es_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1), t5);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_u8_ty_afkvj25 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t2, ((uint8_t)0), ((uint16_t)8ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_u8_ty_afkvj25 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_f_int_ci6airg_sso7d0d((void *)NULL, cx, NULL, t2, ((uint8_t)0), ((uint16_t)8ULL));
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
inline __attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_align_of_mks0ipd(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_align_of_mks0ipd F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 26u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_taari1s0m51a7 gm_l1;
    {
        {
            uint8_t t7 = gm_l0;
            uint8_t t8 = ((t7 == ((uint8_t)60ULL)));
            if (!t8) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t9;
            GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)1ULL));
            gm_taari1s0m51a7 t10;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t10), t9);
            ((uint8_t *)&t10)[1] = 1;
            gm_l1 = t10;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t11 = gm_l0;
            uint8_t t12 = ((t11 == ((uint8_t)62ULL)));
            if (!t12) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t13;
            GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)2ULL));
            gm_taari1s0m51a7 t14;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14), t13);
            ((uint8_t *)&t14)[1] = 1;
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t15 = gm_l0;
            uint8_t t16 = ((t15 == ((uint8_t)94ULL)));
            if (!t16) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t17;
            GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)3ULL));
            gm_taari1s0m51a7 t18;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18), t17);
            ((uint8_t *)&t18)[1] = 1;
            gm_l1 = t18;
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_taari1s0m51a7 t19;
            memset(&t19, 0, sizeof t19);
            gm_l1 = t19;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 113, 43);
    }
gm_lb1:;
    gm_taari1s0m51a7 t20 = gm_l1;
    F.ret = t20;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_build_write_k6dcf8r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_build_write_k6dcf8r F;
    void * gm_l0; /* cx */
    void * gm_l2; /* template */
    gm_b16_8 gm_l3; /* rest */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* t */
    gm_b16_8 gm_l6; /* bytes */
    gm_t2lqu8jsj511d gm_l7; /* m */
    gm_tibupt4dmcqai gm_l8; /* lit */
    gm_b16_8 gm_l9; /* b */
    gm_b16_8 gm_l10; /* b */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* k */
    void * gm_l18; /* value */
    void * gm_l19; /* write */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    gm_trcmmd12cefb1 gm_l23; /* st */
    GM_STACK_CHECK(&F, 1905u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l24;
    uint8_t gm_l25;
    gm_th2lqbo77pvsc gm_l26;
    gm_th2lqbo77pvsc gm_l27;
    gm_ti6pdj2sunpe4 gm_l28;
    uint8_t gm_l29;
    gm_t8cc1mtbrhlpt gm_l30;
    {
        void * t32 = gm_l2;
        {
            {
                uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
                uint8_t t34 = (uint8_t)(t33 == ((uint8_t)6ULL));
                if (!t34) {
                    goto gm_lb2;
                }
                gm_l24 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l24 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 295, 8);
        }
gm_lb1:;
        uint8_t t35 = gm_l24;
        if (t35) {
            void * t36 = gm_l0;
            void * t37 = gm_l2;
            void * t38 = gm_l0;
            void * t39 = GM_LD(void *, (((uint8_t *)t38) + 384));
            void * t40 = (void *)(((uint8_t *)t39) + 8);
            gm_t88rcucg1b7uk t41 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tkn42u7na3t81 t42;
            GM_ST(uint8_t, (uint8_t *)&t42 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t42 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t42), t41);
            ((uint8_t *)&t42)[4] = 1;
            void * t43 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t36, t37, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t43;
            void * t44 = gm_l5;
            {
                {
                    uint8_t t45 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t46 = (uint8_t)(t45 == ((uint8_t)8ULL));
                    if (!t46) {
                        goto gm_lb5;
                    }
                    gm_l25 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l25 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 297, 12);
            }
gm_lb4:;
            uint8_t t47 = gm_l25;
            if (t47) {
                void * t48 = gm_l0;
                void * t49 = gm_l5;
                gm_b16_8 t50 = gm_l3;
                gm_tl874t2atnlh3 t51 = gm_l4;
                void * t52 = gm_f_write_deferred_kbicf34((void *)NULL, cx, NULL, t48, &(*(gm_th1g69d7vpipg *)((uint8_t *)&F.l1)), t49, t50, t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t52;
                goto gm_fret;
            }
        }
        gm_b16_8 t53 = gm_f_empty_slice_ijtp9lo();
        gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
        gm_l6 = t54;
        void * t55 = gm_l0;
        void * t56 = GM_LD(void *, (((uint8_t *)t55) + 384));
        void * t57 = GM_LD(void *, ((uint8_t *)t56));
        void * t58 = GM_LD(void *, (((uint8_t *)t57) + 8));
        gm_t2lqu8jsj511d t59 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_vedqs3l(t58));
        gm_l7 = t59;
        {
            {
                void * t60 = gm_l2;
                uint8_t t61 = GM_LD(uint8_t, ((((uint8_t *)t60) + 8) + 0));
                uint8_t t62 = (uint8_t)(t61 == ((uint8_t)2ULL));
                if (!t62) {
                    goto gm_lb8;
                }
                memmove(((uint8_t *)&gm_l8), ((((uint8_t *)t60) + 8) + 8), 24);
                gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
                gm_l6 = t64;
                goto gm_lb7;
            }
gm_lb8:;
            {
                {
                    void * t65 = gm_l0;
                    void * t66 = gm_l2;
                    void * t67 = gm_l0;
                    uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 392));
                    gm_f_const_template_5dvtt1m((void *)&gm_l26, (void *)NULL, cx, NULL, t65, t66, t68, ((uint32_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t69 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
                    if (!t69) {
                        goto gm_lb10;
                    }
                    gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l26));
                    gm_l9 = t70;
                    gm_b16_8 t71 = gm_l9;
                    gm_l6 = t71;
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    {
                        void * t72 = gm_l0;
                        void * t73 = GM_LD(void *, (((uint8_t *)t72) + 384));
                        void * t74 = gm_l0;
                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t74) + 392));
                        void * t76 = gm_l2;
                        gm_f_const_string_jdjj62s((void *)&gm_l27, (void *)NULL, cx, NULL, t73, t75, t76);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t77 = (uint8_t)((((uint8_t *)&gm_l27))[16] != 0);
                        if (!t77) {
                            goto gm_lb12;
                        }
                        gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                        gm_l10 = t78;
                        gm_b16_8 t79 = gm_l10;
                        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                        gm_l6 = t80;
                        goto gm_lb11;
                    }
gm_lb12:;
                    void * t81 = gm_l0;
                    void * t82 = GM_LD(void *, (((uint8_t *)t81) + 384));
                    void * t83 = GM_LD(void *, ((uint8_t *)t82));
                    void * t84 = GM_LD(void *, (((uint8_t *)t83) + 8));
                    uint64_t t85 = gm_f_error_count_omtt6qd(t84);
                    uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint8_t t87 = ((t85 == t86));
                    if (t87) {
                        void * t88 = gm_l0;
                        void * t89 = gm_l2;
                        gm_tl874t2atnlh3 t90 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t89) + 80));
                        gm_b16_8 t91;
                        GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sves946fckobv));
                        GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(103));
                        gm_b0_1 t92 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t88, t90, t91);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t93 = gm_l0;
                    void * t94 = GM_LD(void *, (((uint8_t *)t93) + 384));
                    gm_tl874t2atnlh3 t95 = gm_l4;
                    void * t96 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t94, t95);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t96;
                    goto gm_fret;
                }
gm_lb11:;
            }
gm_lb9:;
        }
gm_lb7:;
    }
    {
        void * t97 = gm_l0;
        gm_b16_8 t98 = gm_l6;
        void * t99 = gm_l2;
        gm_tl874t2atnlh3 t100 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t99) + 80));
        gm_b16_8 t101 = gm_l3;
        gm_tl874t2atnlh3 t102 = gm_l4;
        gm_f_template_args_vf1gdn1((void *)&gm_l28, (void *)NULL, cx, NULL, t97, t98, t100, t101, t102);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t103 = (uint8_t)((((uint8_t *)&gm_l28))[64] != 0);
        if (t103) {
            memmove(((uint8_t *)&F.l11), ((uint8_t *)&gm_l28), 64);
        } else {
            void * t104 = gm_l0;
            void * t105 = GM_LD(void *, (((uint8_t *)t104) + 384));
            gm_tl874t2atnlh3 t106 = gm_l4;
            void * t107 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t105, t106);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t107;
            goto gm_fret;
        }
        gm_l13 = ((uint64_t)0ULL);
        uint64_t t108 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 32) + 8));
        gm_l12 = t108;
        {
            for (;;) {
                uint64_t t109 = gm_l13;
                uint64_t t110 = gm_l12;
                uint8_t t111 = (t109 < t110);
                if (!t111) {
                    goto gm_lb13;
                }
                {
                    {
                        {
                            uint64_t t112 = gm_l13;
                            gm_l14 = t112;
                            void * t113 = gm_l0;
                            void * t114 = GM_LD(void *, (((uint8_t *)&F.l11) + 32));
                            uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 32) + 8));
                            uint64_t t116 = gm_l14;
                            void * t117 = (void *)(((uint8_t *)t114) + (uintptr_t)t116 * 88);
                            gm_b0_1 t118 = gm_f_fn_written_qtvia9n((void *)NULL, cx, NULL, t113, t117);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 315, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t119 = gm_l13;
                uint64_t t120 = (uint64_t)((uint64_t)t119 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t120;
            }
        }
gm_lb13:;
        gm_l16 = ((uint64_t)0ULL);
        uint64_t t121 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 32) + 8));
        gm_l15 = t121;
        {
            for (;;) {
                uint64_t t122 = gm_l16;
                uint64_t t123 = gm_l15;
                uint8_t t124 = (t122 < t123);
                if (!t124) {
                    goto gm_lb18;
                }
                {
                    {
                        {
                            uint64_t t125 = gm_l16;
                            gm_l17 = t125;
                            void * t126 = gm_l0;
                            void * t127 = GM_LD(void *, (((uint8_t *)&F.l11) + 32));
                            uint64_t t128 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 32) + 8));
                            uint64_t t129 = gm_l17;
                            void * t130 = (void *)(((uint8_t *)t127) + (uintptr_t)t129 * 88);
                            gm_f_soa_of_jufdcj2((void *)&gm_l30, (void *)NULL, cx, NULL, t126, t130);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                {
                                    uint8_t t131 = (uint8_t)((((uint8_t *)&gm_l30))[32] != 0);
                                    if (t131) {
                                        goto gm_lb24;
                                    }
                                    gm_l29 = ((uint8_t)0);
                                    goto gm_lb23;
                                }
gm_lb24:;
                                {
                                    gm_l29 = ((uint8_t)1);
                                    goto gm_lb23;
                                }
gm_lb25:;
                                gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 318, 12);
                            }
gm_lb23:;
                            uint8_t t132 = gm_l29;
                            if (t132) {
                                {
                                    void * t133 = GM_LD(void *, (((uint8_t *)&F.l11) + 32));
                                    uint64_t t134 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 32) + 8));
                                    uint64_t t135 = gm_l17;
                                    void * t136 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &(*(gm_tu9od693vb52r *)(((uint8_t *)t133) + (uintptr_t)t135 * 88)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kjmh68k3rds)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l18 = t136;
                                }
                                {
                                    void * t137 = GM_LD(void *, (((uint8_t *)&F.l11) + 32));
                                    uint64_t t138 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 32) + 8));
                                    uint64_t t139 = gm_l17;
                                    void * t140 = gm_l0;
                                    void * t141 = gm_l18;
                                    gm_b16_8 t142;
                                    GM_ST(void *, (uint8_t *)&t142, (void *)(gm_s4kt3mhlp0or9));
                                    GM_ST(uintptr_t, (uint8_t *)&t142 + 8, (uintptr_t)(10));
                                    void * t143 = gm_f_soa_columns_tuple_ns477md((void *)NULL, cx, NULL, t140, t141, t142);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    memmove((((uint8_t *)t137) + (uintptr_t)t139 * 88), ((uint8_t *)t143), 88);
                                }
                            }
                            goto gm_lb21;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 317, 5);
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t144 = gm_l16;
                uint64_t t145 = (uint64_t)((uint64_t)t144 + (uint64_t)((uint64_t)1ULL));
                gm_l16 = t145;
            }
        }
gm_lb18:;
    }
    {
        void * t146 = gm_l0;
        void * t147 = GM_LD(void *, (((uint8_t *)t146) + 384));
        void * t148 = (void *)(((uint8_t *)t147) + 8);
        gm_t88rcucg1b7uk t149 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t148);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_b16_8 t151 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 16));
        gm_b16_8 t152 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 32));
        gm_th1g69d7vpipg t153 = GM_LD(gm_th1g69d7vpipg, ((uint8_t *)&F.l1));
        gm_t150deeftog49 t154;
        GM_ST(gm_th1g69d7vpipg, ((uint8_t *)&t154 + 0), t153);
        GM_ST(gm_b16_8, ((uint8_t *)&t154 + 40), t150);
        GM_ST(gm_b16_8, ((uint8_t *)&t154 + 56), t151);
        GM_ST(gm_b16_8, ((uint8_t *)&t154 + 72), t152);
        GM_ST(void *, ((uint8_t *)&t154 + 88), ((void *)0));
        void * t155 = gm_f_new_2pnaa87((void *)NULL, cx, NULL, &t154, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k2r99k1gv6d)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t156 = gm_l4;
        gm_t2utdmquh0c0o t157;
        memset(&t157, 0, sizeof t157);
        GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)56ULL));
        GM_ST(void *, ((uint8_t *)&t157 + 8), t155);
        void * t158 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t149, &t157, t156);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l19 = t158;
        uint64_t t159 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 48) + 8));
        uint8_t t160 = ((t159 == ((uint64_t)0ULL)));
        if (t160) {
            void * t161 = gm_l19;
            F.ret = t161;
            goto gm_fret;
        }
        gm_trqfvmjtt4sij t162;
        gm_f_list_ir0h3tc_2((void *)&t162, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l20 = t162;
        gm_b16_8 t163 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 48));
        gm_l21 = t163;
        gm_l22 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t164 = gm_l22;
                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                uint8_t t166 = (t164 < t165);
                if (!t166) {
                    goto gm_lb26;
                }
                {
                    void * t167 = GM_LD(void *, ((uint8_t *)&gm_l21));
                    uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                    uint64_t t169 = gm_l22;
                    {
                        {
                            {
                                memmove(((uint8_t *)&gm_l23), (((uint8_t *)t167) + (uintptr_t)t169 * 32), 32);
                            }
                            {
                                void * t170 = (void *)((uint8_t *)&F.l20);
                                gm_b0_1 t171 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t170, &(*(gm_trcmmd12cefb1 *)((uint8_t *)&gm_l23)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 326, 5);
                    }
gm_lb29:;
                }
gm_lb28:;
                uint64_t t172 = gm_l22;
                uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                gm_l22 = t173;
            }
        }
gm_lb26:;
        void * t174 = (void *)((uint8_t *)&F.l20);
        void * t175 = gm_l19;
        gm_trcmmd12cefb1 t176;
        GM_ST(uint8_t, (uint8_t *)&t176 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t176 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t176 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t176 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t176 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t176 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t176 + 8), t175);
        gm_b0_1 t177 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t174, &t176);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t178 = gm_l0;
        void * t179 = GM_LD(void *, (((uint8_t *)t178) + 384));
        gm_b16_8 t180 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
        gm_tl874t2atnlh3 t181 = gm_l4;
        void * t182 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t179, t180, t181);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t182;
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
__attribute__((aligned(4))) void * gm_f_build_write_k6dcf8r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_build_write_k6dcf8r F;
    void * gm_l0; /* cx */
    void * gm_l2; /* template */
    gm_b16_8 gm_l3; /* rest */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* t */
    gm_b16_8 gm_l6; /* bytes */
    gm_t2lqu8jsj511d gm_l7; /* m */
    gm_tibupt4dmcqai gm_l8; /* lit */
    gm_b16_8 gm_l9; /* b */
    gm_b16_8 gm_l10; /* b */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* k */
    void * gm_l18; /* value */
    void * gm_l19; /* write */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    gm_trcmmd12cefb1 gm_l23; /* st */
    GM_STACK_CHECK(&F, 1905u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l24;
    uint8_t gm_l25;
    gm_th2lqbo77pvsc gm_l26;
    gm_th2lqbo77pvsc gm_l27;
    gm_ti6pdj2sunpe4 gm_l28;
    uint8_t gm_l29;
    gm_t8cc1mtbrhlpt gm_l30;
    {
        void * t32 = gm_l2;
        {
            {
                uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
                uint8_t t34 = (uint8_t)(t33 == ((uint8_t)6ULL));
                if (!t34) {
                    goto gm_lb2;
                }
                gm_l24 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l24 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 295, 8);
        }
gm_lb1:;
        uint8_t t35 = gm_l24;
        if (t35) {
            void * t36 = gm_l0;
            void * t37 = gm_l2;
            void * t38 = gm_l0;
            void * t39 = GM_LD(void *, (((uint8_t *)t38) + 384));
            void * t40 = (void *)(((uint8_t *)t39) + 8);
            gm_t88rcucg1b7uk t41 = gm_f_string_ty_j74ff0o_sso7d0d((void *)NULL, cx, NULL, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tkn42u7na3t81 t42;
            GM_ST(uint8_t, (uint8_t *)&t42 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t42 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t42), t41);
            ((uint8_t *)&t42)[4] = 1;
            void * t43 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t36, t37, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t43;
            void * t44 = gm_l5;
            {
                {
                    uint8_t t45 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t46 = (uint8_t)(t45 == ((uint8_t)8ULL));
                    if (!t46) {
                        goto gm_lb5;
                    }
                    gm_l25 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l25 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 297, 12);
            }
gm_lb4:;
            uint8_t t47 = gm_l25;
            if (t47) {
                void * t48 = gm_l0;
                void * t49 = gm_l5;
                gm_b16_8 t50 = gm_l3;
                gm_tl874t2atnlh3 t51 = gm_l4;
                void * t52 = gm_f_write_deferred_kbicf34_sso7d0d((void *)NULL, cx, NULL, t48, &(*(gm_th1g69d7vpipg *)((uint8_t *)&F.l1)), t49, t50, t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t52;
                goto gm_fret;
            }
        }
        gm_b16_8 t53 = gm_f_empty_slice_ijtp9lo();
        gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
        gm_l6 = t54;
        void * t55 = gm_l0;
        void * t56 = GM_LD(void *, (((uint8_t *)t55) + 384));
        void * t57 = GM_LD(void *, ((uint8_t *)t56));
        void * t58 = GM_LD(void *, (((uint8_t *)t57) + 8));
        gm_t2lqu8jsj511d t59 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_vedqs3l(t58));
        gm_l7 = t59;
        {
            {
                void * t60 = gm_l2;
                uint8_t t61 = GM_LD(uint8_t, ((((uint8_t *)t60) + 8) + 0));
                uint8_t t62 = (uint8_t)(t61 == ((uint8_t)2ULL));
                if (!t62) {
                    goto gm_lb8;
                }
                memmove(((uint8_t *)&gm_l8), ((((uint8_t *)t60) + 8) + 8), 24);
                gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
                gm_l6 = t64;
                goto gm_lb7;
            }
gm_lb8:;
            {
                {
                    void * t65 = gm_l0;
                    void * t66 = gm_l2;
                    void * t67 = gm_l0;
                    uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 392));
                    gm_f_const_template_5dvtt1m_sso7d0d((void *)&gm_l26, (void *)NULL, cx, NULL, t65, t66, t68, ((uint32_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t69 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
                    if (!t69) {
                        goto gm_lb10;
                    }
                    gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l26));
                    gm_l9 = t70;
                    gm_b16_8 t71 = gm_l9;
                    gm_l6 = t71;
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    {
                        void * t72 = gm_l0;
                        void * t73 = GM_LD(void *, (((uint8_t *)t72) + 384));
                        void * t74 = gm_l0;
                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t74) + 392));
                        void * t76 = gm_l2;
                        gm_f_const_string_jdjj62s_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t73, t75, t76);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t77 = (uint8_t)((((uint8_t *)&gm_l27))[16] != 0);
                        if (!t77) {
                            goto gm_lb12;
                        }
                        gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                        gm_l10 = t78;
                        gm_b16_8 t79 = gm_l10;
                        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                        gm_l6 = t80;
                        goto gm_lb11;
                    }
gm_lb12:;
                    void * t81 = gm_l0;
                    void * t82 = GM_LD(void *, (((uint8_t *)t81) + 384));
                    void * t83 = GM_LD(void *, ((uint8_t *)t82));
                    void * t84 = GM_LD(void *, (((uint8_t *)t83) + 8));
                    uint64_t t85 = gm_f_error_count_omtt6qd(t84);
                    uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint8_t t87 = ((t85 == t86));
                    if (t87) {
                        void * t88 = gm_l0;
                        void * t89 = gm_l2;
                        gm_tl874t2atnlh3 t90 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t89) + 80));
                        gm_b16_8 t91;
                        GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sves946fckobv));
                        GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(103));
                        gm_b0_1 t92 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t88, t90, t91);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t93 = gm_l0;
                    void * t94 = GM_LD(void *, (((uint8_t *)t93) + 384));
                    gm_tl874t2atnlh3 t95 = gm_l4;
                    void * t96 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t94, t95);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t96;
                    goto gm_fret;
                }
gm_lb11:;
            }
gm_lb9:;
        }
gm_lb7:;
    }
    {
        void * t97 = gm_l0;
        gm_b16_8 t98 = gm_l6;
        void * t99 = gm_l2;
        gm_tl874t2atnlh3 t100 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t99) + 80));
        gm_b16_8 t101 = gm_l3;
        gm_tl874t2atnlh3 t102 = gm_l4;
        gm_f_template_args_vf1gdn1_sso7d0d((void *)&gm_l28, (void *)NULL, cx, NULL, t97, t98, t100, t101, t102);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t103 = (uint8_t)((((uint8_t *)&gm_l28))[64] != 0);
        if (t103) {
            memmove(((uint8_t *)&F.l11), ((uint8_t *)&gm_l28), 64);
        } else {
            void * t104 = gm_l0;
            void * t105 = GM_LD(void *, (((uint8_t *)t104) + 384));
            gm_tl874t2atnlh3 t106 = gm_l4;
            void * t107 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t105, t106);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t107;
            goto gm_fret;
        }
        gm_l13 = ((uint64_t)0ULL);
        uint64_t t108 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 32) + 8));
        gm_l12 = t108;
        {
            for (;;) {
                uint64_t t109 = gm_l13;
                uint64_t t110 = gm_l12;
                uint8_t t111 = (t109 < t110);
                if (!t111) {
                    goto gm_lb13;
                }
                {
                    {
                        {
                            uint64_t t112 = gm_l13;
                            gm_l14 = t112;
                            void * t113 = gm_l0;
                            void * t114 = GM_LD(void *, (((uint8_t *)&F.l11) + 32));
                            uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 32) + 8));
                            uint64_t t116 = gm_l14;
                            void * t117 = (void *)(((uint8_t *)t114) + (uintptr_t)t116 * 88);
                            gm_b0_1 t118 = gm_f_fn_written_qtvia9n_sso7d0d((void *)NULL, cx, NULL, t113, t117);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 315, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t119 = gm_l13;
                uint64_t t120 = (uint64_t)((uint64_t)t119 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t120;
            }
        }
gm_lb13:;
        gm_l16 = ((uint64_t)0ULL);
        uint64_t t121 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 32) + 8));
        gm_l15 = t121;
        {
            for (;;) {
                uint64_t t122 = gm_l16;
                uint64_t t123 = gm_l15;
                uint8_t t124 = (t122 < t123);
                if (!t124) {
                    goto gm_lb18;
                }
                {
                    {
                        {
                            uint64_t t125 = gm_l16;
                            gm_l17 = t125;
                            void * t126 = gm_l0;
                            void * t127 = GM_LD(void *, (((uint8_t *)&F.l11) + 32));
                            uint64_t t128 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 32) + 8));
                            uint64_t t129 = gm_l17;
                            void * t130 = (void *)(((uint8_t *)t127) + (uintptr_t)t129 * 88);
                            gm_f_soa_of_jufdcj2_sso7d0d((void *)&gm_l30, (void *)NULL, cx, NULL, t126, t130);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                {
                                    uint8_t t131 = (uint8_t)((((uint8_t *)&gm_l30))[32] != 0);
                                    if (t131) {
                                        goto gm_lb24;
                                    }
                                    gm_l29 = ((uint8_t)0);
                                    goto gm_lb23;
                                }
gm_lb24:;
                                {
                                    gm_l29 = ((uint8_t)1);
                                    goto gm_lb23;
                                }
gm_lb25:;
                                gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 318, 12);
                            }
gm_lb23:;
                            uint8_t t132 = gm_l29;
                            if (t132) {
                                {
                                    void * t133 = GM_LD(void *, (((uint8_t *)&F.l11) + 32));
                                    uint64_t t134 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 32) + 8));
                                    uint64_t t135 = gm_l17;
                                    void * t136 = gm_f_new_ve8bb01_2_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tu9od693vb52r *)(((uint8_t *)t133) + (uintptr_t)t135 * 88)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kjmh68k3rds)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l18 = t136;
                                }
                                {
                                    void * t137 = GM_LD(void *, (((uint8_t *)&F.l11) + 32));
                                    uint64_t t138 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 32) + 8));
                                    uint64_t t139 = gm_l17;
                                    void * t140 = gm_l0;
                                    void * t141 = gm_l18;
                                    gm_b16_8 t142;
                                    GM_ST(void *, (uint8_t *)&t142, (void *)(gm_s4kt3mhlp0or9));
                                    GM_ST(uintptr_t, (uint8_t *)&t142 + 8, (uintptr_t)(10));
                                    void * t143 = gm_f_soa_columns_tuple_ns477md_sso7d0d((void *)NULL, cx, NULL, t140, t141, t142);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    memmove((((uint8_t *)t137) + (uintptr_t)t139 * 88), ((uint8_t *)t143), 88);
                                }
                            }
                            goto gm_lb21;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 317, 5);
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t144 = gm_l16;
                uint64_t t145 = (uint64_t)((uint64_t)t144 + (uint64_t)((uint64_t)1ULL));
                gm_l16 = t145;
            }
        }
gm_lb18:;
    }
    {
        void * t146 = gm_l0;
        void * t147 = GM_LD(void *, (((uint8_t *)t146) + 384));
        void * t148 = (void *)(((uint8_t *)t147) + 8);
        gm_t88rcucg1b7uk t149 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t148);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_b16_8 t151 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 16));
        gm_b16_8 t152 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 32));
        gm_th1g69d7vpipg t153 = GM_LD(gm_th1g69d7vpipg, ((uint8_t *)&F.l1));
        gm_t150deeftog49 t154;
        GM_ST(gm_th1g69d7vpipg, ((uint8_t *)&t154 + 0), t153);
        GM_ST(gm_b16_8, ((uint8_t *)&t154 + 40), t150);
        GM_ST(gm_b16_8, ((uint8_t *)&t154 + 56), t151);
        GM_ST(gm_b16_8, ((uint8_t *)&t154 + 72), t152);
        GM_ST(void *, ((uint8_t *)&t154 + 88), ((void *)0));
        void * t155 = gm_f_new_2pnaa87_sso7d0d((void *)NULL, cx, NULL, &t154, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k2r99k1gv6d)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t156 = gm_l4;
        gm_t2utdmquh0c0o t157;
        memset(&t157, 0, sizeof t157);
        GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)56ULL));
        GM_ST(void *, ((uint8_t *)&t157 + 8), t155);
        void * t158 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t149, &t157, t156);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l19 = t158;
        uint64_t t159 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 48) + 8));
        uint8_t t160 = ((t159 == ((uint64_t)0ULL)));
        if (t160) {
            void * t161 = gm_l19;
            F.ret = t161;
            goto gm_fret;
        }
        gm_trqfvmjtt4sij t162;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t162, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l20 = t162;
        gm_b16_8 t163 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 48));
        gm_l21 = t163;
        gm_l22 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t164 = gm_l22;
                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                uint8_t t166 = (t164 < t165);
                if (!t166) {
                    goto gm_lb26;
                }
                {
                    void * t167 = GM_LD(void *, ((uint8_t *)&gm_l21));
                    uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                    uint64_t t169 = gm_l22;
                    {
                        {
                            {
                                memmove(((uint8_t *)&gm_l23), (((uint8_t *)t167) + (uintptr_t)t169 * 32), 32);
                            }
                            {
                                void * t170 = (void *)((uint8_t *)&F.l20);
                                gm_b0_1 t171 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t170, &(*(gm_trcmmd12cefb1 *)((uint8_t *)&gm_l23)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 326, 5);
                    }
gm_lb29:;
                }
gm_lb28:;
                uint64_t t172 = gm_l22;
                uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                gm_l22 = t173;
            }
        }
gm_lb26:;
        void * t174 = (void *)((uint8_t *)&F.l20);
        void * t175 = gm_l19;
        gm_trcmmd12cefb1 t176;
        GM_ST(uint8_t, (uint8_t *)&t176 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t176 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t176 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t176 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t176 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t176 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t176 + 8), t175);
        gm_b0_1 t177 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t174, &t176);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t178 = gm_l0;
        void * t179 = GM_LD(void *, (((uint8_t *)t178) + 384));
        gm_b16_8 t180 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
        gm_tl874t2atnlh3 t181 = gm_l4;
        void * t182 = gm_f_block_of_2gjl2i1_sso7d0d((void *)NULL, cx, NULL, t179, t180, t181);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t182;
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
__attribute__((aligned(4))) void gm_f_check_spec_4vp7jhg(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_check_spec_4vp7jhg F;
    void * gm_l0; /* s */
    void * gm_l1; /* spec */
    gm_t88rcucg1b7uk gm_l2; /* t */
    void * gm_l3; /* tys */
    gm_t88rcucg1b7uk gm_l4; /* e */
    gm_t88rcucg1b7uk gm_l5; /* e */
    uint8_t gm_l6; /* int */
    uint8_t gm_l7; /* float */
    uint8_t gm_l8; /* based */
    uint8_t gm_l9; /* bytes */
    gm_t88rcucg1b7uk gm_l10; /* elem */
    gm_th2lqbo77pvsc gm_l11; /* want */
    gm_b16_8 gm_l12; /* w */
    GM_STACK_CHECK(&F, 886u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l13;
    gm_tlehlk3mrhb8h gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    void * t28 = gm_l0;
    void * t29 = (void *)(((uint8_t *)t28) + 8);
    gm_l3 = t29;
    void * t30 = gm_l1;
    gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t30) + 20));
    uint8_t t32 = gm_f_is_integer_kind_k6vulah(t31);
    if (t32) {
        void * t33 = gm_l3;
        gm_t88rcucg1b7uk t34 = gm_l2;
        gm_f_kind_jcnt4hm((void *)&gm_l13, t33, GM_CONV(gm_csguankko4lmhd, t34));
        {
            {
                {
                    {
                        uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                        uint8_t t36 = (uint8_t)(t35 == ((uint8_t)11ULL));
                        if (!t36) {
                            goto gm_lb4;
                        }
                        gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l13) + 8) + 8));
                        gm_l4 = t37;
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                        uint8_t t39 = (uint8_t)(t38 == ((uint8_t)10ULL));
                        if (!t39) {
                            goto gm_lb5;
                        }
                        gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l13) + 8) + 4));
                        gm_l4 = t40;
                        goto gm_lb3;
                    }
gm_lb5:;
                    goto gm_lb2;
                }
gm_lb3:;
                void * t41 = gm_l3;
                gm_t88rcucg1b7uk t42 = gm_l4;
                uint8_t t43 = gm_f_is_integer_8d4f9ek(t41, GM_CONV(gm_csguankko4lmhd, t42));
                if (t43) {
                    void * t44 = gm_l0;
                    void * t45 = gm_l1;
                    gm_t88rcucg1b7uk t46 = gm_l4;
                    gm_f_check_spec_4vp7jhg((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t44, t45, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
                goto gm_lb1;
            }
gm_lb2:;
            {
                goto gm_lb1;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 218, 9);
        }
gm_lb1:;
    }
    void * t47 = gm_l3;
    gm_t88rcucg1b7uk t48 = gm_l2;
    uint8_t t49 = gm_f_is_integer_8d4f9ek(t47, GM_CONV(gm_csguankko4lmhd, t48));
    gm_l6 = t49;
    {
        void * t50 = gm_l3;
        gm_t88rcucg1b7uk t51 = gm_l2;
        gm_f_kind_jcnt4hm((void *)&gm_l14, t50, GM_CONV(gm_csguankko4lmhd, t51));
    }
    {
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)3ULL));
            if (!t53) {
                goto gm_lb8;
            }
            gm_l7 = ((uint8_t)1);
            goto gm_lb7;
        }
gm_lb8:;
        {
            gm_l7 = ((uint8_t)0);
            goto gm_lb7;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 224, 14);
    }
gm_lb7:;
    void * t54 = gm_l1;
    gm_t9qkh0rsooc8d t55 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t54) + 20));
    uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&t55) + 0));
    uint8_t t57 = (uint8_t)((t56 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t58;
    GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)1ULL));
    if (t57) {
        gm_l17 = ((uint8_t)1);
    } else {
        void * t59 = gm_l1;
        gm_t9qkh0rsooc8d t60 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t59) + 20));
        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&t60) + 0));
        uint8_t t62 = (uint8_t)((t61 == ((uint8_t)2ULL)));
        gm_t9qkh0rsooc8d t63;
        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)2ULL));
        gm_l17 = t62;
    }
    uint8_t t64 = gm_l17;
    if (t64) {
        gm_l16 = ((uint8_t)1);
    } else {
        void * t65 = gm_l1;
        gm_t9qkh0rsooc8d t66 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t65) + 20));
        uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&t66) + 0));
        uint8_t t68 = (uint8_t)((t67 == ((uint8_t)3ULL)));
        gm_t9qkh0rsooc8d t69;
        GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)3ULL));
        gm_l16 = t68;
    }
    uint8_t t70 = gm_l16;
    if (t70) {
        gm_l15 = ((uint8_t)1);
    } else {
        void * t71 = gm_l1;
        gm_t9qkh0rsooc8d t72 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t71) + 20));
        uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&t72) + 0));
        uint8_t t74 = (uint8_t)((t73 == ((uint8_t)4ULL)));
        gm_t9qkh0rsooc8d t75;
        GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)4ULL));
        gm_l15 = t74;
    }
    uint8_t t76 = gm_l15;
    gm_l8 = t76;
    gm_l9 = ((uint8_t)0);
    {
        {
            {
                void * t77 = gm_l3;
                gm_t88rcucg1b7uk t78 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l18, t77, GM_CONV(gm_csguankko4lmhd, t78));
            }
            uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
            uint8_t t80 = (uint8_t)(t79 == ((uint8_t)10ULL));
            if (!t80) {
                goto gm_lb11;
            }
            gm_t88rcucg1b7uk t81 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l18) + 8) + 4));
            gm_l10 = t81;
            {
                void * t82 = gm_l3;
                gm_t88rcucg1b7uk t83 = gm_l10;
                gm_tlehlk3mrhb8h t84;
                gm_f_kind_jcnt4hm((void *)&t84, t82, GM_CONV(gm_csguankko4lmhd, t83));
                gm_tjcj4j2gbh6c8 t85;
                GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)0));
                GM_ST(uint16_t, ((uint8_t *)&t85 + 2), ((uint16_t)8ULL));
                uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&t84) + 0));
                uint8_t t87 = (uint8_t)(t86 == ((uint8_t)0ULL));
                if (t87) {
                    gm_tjcj4j2gbh6c8 t88 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t84) + 8));
                    t87 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t88), ((uint8_t *)&t85));
                }
                uint8_t t89 = (uint8_t)(t87);
                gm_tlehlk3mrhb8h t90;
                memset(&t90, 0, sizeof t90);
                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t90 + 8), t85);
                gm_l9 = t89;
            }
            goto gm_lb10;
        }
gm_lb11:;
    }
gm_lb10:;
    {
        memset(&gm_l11, 0, sizeof gm_l11);
    }
    {
        {
            void * t91 = gm_l1;
            gm_t9qkh0rsooc8d t92 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t91) + 20));
            uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&t92) + 0));
            uint8_t t94 = (uint8_t)((t93 == ((uint8_t)6ULL)));
            if (!t94) {
                goto gm_lb13;
            }
            uint8_t t95 = gm_l9;
            uint8_t t96 = (uint8_t)!t95;
            if (!t96) {
                goto gm_lb13;
            }
            gm_b16_8 t97;
            GM_ST(void *, (uint8_t *)&t97, (void *)(gm_s93i7ga7kbfpu));
            GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(33));
            gm_t9qkh0rsooc8d t98;
            GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)6ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t97);
            ((uint8_t *)&gm_l11)[16] = 1;
            goto gm_lb12;
        }
gm_lb13:;
        {
            {
                uint8_t t99 = gm_l8;
                if (!t99) {
                    goto gm_lb15;
                }
                uint8_t t100 = gm_l6;
                uint8_t t101 = (uint8_t)!t100;
                if (!t101) {
                    goto gm_lb15;
                }
                gm_b16_8 t102;
                GM_ST(void *, (uint8_t *)&t102, (void *)(gm_sggmh06s4b0cs));
                GM_ST(uintptr_t, (uint8_t *)&t102 + 8, (uintptr_t)(22));
                GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t102);
                ((uint8_t *)&gm_l11)[16] = 1;
                goto gm_lb14;
            }
gm_lb15:;
            {
                {
                    void * t103 = gm_l1;
                    gm_t9qkh0rsooc8d t104 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t103) + 20));
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&t104) + 0));
                    uint8_t t106 = (uint8_t)((t105 == ((uint8_t)7ULL)));
                    if (!t106) {
                        goto gm_lb17;
                    }
                    uint8_t t107 = gm_l6;
                    uint8_t t108 = (uint8_t)!t107;
                    if (!t108) {
                        goto gm_lb17;
                    }
                    gm_b16_8 t109;
                    GM_ST(void *, (uint8_t *)&t109, (void *)(gm_s584medjf11u9));
                    GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(19));
                    gm_t9qkh0rsooc8d t110;
                    GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)7ULL));
                    GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t109);
                    ((uint8_t *)&gm_l11)[16] = 1;
                    goto gm_lb16;
                }
gm_lb17:;
                {
                    {
                        void * t111 = gm_l1;
                        gm_t9qkh0rsooc8d t112 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t111) + 20));
                        uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&t112) + 0));
                        uint8_t t114 = (uint8_t)((t113 == ((uint8_t)5ULL)));
                        if (!t114) {
                            goto gm_lb19;
                        }
                        uint8_t t115 = gm_l7;
                        uint8_t t116 = (uint8_t)!t115;
                        if (!t116) {
                            goto gm_lb19;
                        }
                        gm_b16_8 t117;
                        GM_ST(void *, (uint8_t *)&t117, (void *)(gm_s3on77ql0ndko));
                        GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(16));
                        gm_t9qkh0rsooc8d t118;
                        GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)5ULL));
                        GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t117);
                        ((uint8_t *)&gm_l11)[16] = 1;
                        goto gm_lb18;
                    }
gm_lb19:;
                    {
                        {
                            void * t119 = gm_l1;
                            {
                                {
                                    uint8_t t120 = (uint8_t)(((((uint8_t *)t119) + 12))[4] != 0);
                                    if (t120) {
                                        goto gm_lb23;
                                    }
                                    gm_l19 = ((uint8_t)0);
                                    goto gm_lb22;
                                }
gm_lb23:;
                                {
                                    gm_l19 = ((uint8_t)1);
                                    goto gm_lb22;
                                }
gm_lb24:;
                                gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 237, 15);
                            }
gm_lb22:;
                            uint8_t t121 = gm_l19;
                            if (!t121) {
                                goto gm_lb21;
                            }
                            uint8_t t122 = gm_l7;
                            uint8_t t123 = (uint8_t)!t122;
                            if (!t123) {
                                goto gm_lb21;
                            }
                            gm_b16_8 t124;
                            GM_ST(void *, (uint8_t *)&t124, (void *)(gm_s23qsffuqlc1v));
                            GM_ST(uintptr_t, (uint8_t *)&t124 + 8, (uintptr_t)(24));
                            GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t124);
                            ((uint8_t *)&gm_l11)[16] = 1;
                            goto gm_lb20;
                        }
gm_lb21:;
                        {
                            {
                                void * t125 = gm_l1;
                                uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)t125) + 2));
                                if (t126) {
                                    gm_l20 = ((uint8_t)1);
                                } else {
                                    void * t127 = gm_l1;
                                    uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)t127) + 4));
                                    gm_l20 = t128;
                                }
                                uint8_t t129 = gm_l20;
                                if (!t129) {
                                    goto gm_lb26;
                                }
                                uint8_t t130 = gm_l6;
                                if (t130) {
                                    gm_l21 = ((uint8_t)1);
                                } else {
                                    uint8_t t131 = gm_l7;
                                    gm_l21 = t131;
                                }
                                uint8_t t132 = gm_l21;
                                uint8_t t133 = (uint8_t)!t132;
                                if (!t133) {
                                    goto gm_lb26;
                                }
                                gm_b16_8 t134;
                                GM_ST(void *, (uint8_t *)&t134, (void *)(gm_soreld657hea2));
                                GM_ST(uintptr_t, (uint8_t *)&t134 + 8, (uintptr_t)(24));
                                GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t134);
                                ((uint8_t *)&gm_l11)[16] = 1;
                                goto gm_lb25;
                            }
gm_lb26:;
                        }
gm_lb25:;
                    }
gm_lb20:;
                }
gm_lb18:;
            }
gm_lb16:;
        }
gm_lb14:;
    }
gm_lb12:;
    uint8_t t135 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
    if (t135) {
        gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
        gm_l12 = t136;
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t137 = gm_l3;
    gm_t88rcucg1b7uk t138 = gm_l2;
    uint8_t t139 = gm_f_is_error_8k27gd1(t137, GM_CONV(gm_csguankko4lmhd, t138));
    if (t139) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_b16_8 t140 = gm_l12;
        void * t141 = gm_l0;
        gm_t88rcucg1b7uk t142 = gm_l2;
        gm_b16_8 t143 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t141, t142);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t144;
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 0), t140);
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 16), t143);
        gm_b16_8 t145 = gm_f_format_0t8rkc3((void *)NULL, cx, NULL, &t144);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&t145));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t146);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
__attribute__((aligned(4))) void gm_f_check_spec_4vp7jhg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_check_spec_4vp7jhg F;
    void * gm_l0; /* s */
    void * gm_l1; /* spec */
    gm_t88rcucg1b7uk gm_l2; /* t */
    void * gm_l3; /* tys */
    gm_t88rcucg1b7uk gm_l4; /* e */
    gm_t88rcucg1b7uk gm_l5; /* e */
    uint8_t gm_l6; /* int */
    uint8_t gm_l7; /* float */
    uint8_t gm_l8; /* based */
    uint8_t gm_l9; /* bytes */
    gm_t88rcucg1b7uk gm_l10; /* elem */
    gm_th2lqbo77pvsc gm_l11; /* want */
    gm_b16_8 gm_l12; /* w */
    GM_STACK_CHECK(&F, 886u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l13;
    gm_tlehlk3mrhb8h gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    void * t28 = gm_l0;
    void * t29 = (void *)(((uint8_t *)t28) + 8);
    gm_l3 = t29;
    void * t30 = gm_l1;
    gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t30) + 20));
    uint8_t t32 = gm_f_is_integer_kind_k6vulah(t31);
    if (t32) {
        void * t33 = gm_l3;
        gm_t88rcucg1b7uk t34 = gm_l2;
        gm_f_kind_jcnt4hm((void *)&gm_l13, t33, GM_CONV(gm_csguankko4lmhd, t34));
        {
            {
                {
                    {
                        uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                        uint8_t t36 = (uint8_t)(t35 == ((uint8_t)11ULL));
                        if (!t36) {
                            goto gm_lb4;
                        }
                        gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l13) + 8) + 8));
                        gm_l4 = t37;
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                        uint8_t t39 = (uint8_t)(t38 == ((uint8_t)10ULL));
                        if (!t39) {
                            goto gm_lb5;
                        }
                        gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l13) + 8) + 4));
                        gm_l4 = t40;
                        goto gm_lb3;
                    }
gm_lb5:;
                    goto gm_lb2;
                }
gm_lb3:;
                void * t41 = gm_l3;
                gm_t88rcucg1b7uk t42 = gm_l4;
                uint8_t t43 = gm_f_is_integer_8d4f9ek(t41, GM_CONV(gm_csguankko4lmhd, t42));
                if (t43) {
                    void * t44 = gm_l0;
                    void * t45 = gm_l1;
                    gm_t88rcucg1b7uk t46 = gm_l4;
                    gm_f_check_spec_4vp7jhg_sso7d0d((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t44, t45, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
                goto gm_lb1;
            }
gm_lb2:;
            {
                goto gm_lb1;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 218, 9);
        }
gm_lb1:;
    }
    void * t47 = gm_l3;
    gm_t88rcucg1b7uk t48 = gm_l2;
    uint8_t t49 = gm_f_is_integer_8d4f9ek(t47, GM_CONV(gm_csguankko4lmhd, t48));
    gm_l6 = t49;
    {
        void * t50 = gm_l3;
        gm_t88rcucg1b7uk t51 = gm_l2;
        gm_f_kind_jcnt4hm((void *)&gm_l14, t50, GM_CONV(gm_csguankko4lmhd, t51));
    }
    {
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)3ULL));
            if (!t53) {
                goto gm_lb8;
            }
            gm_l7 = ((uint8_t)1);
            goto gm_lb7;
        }
gm_lb8:;
        {
            gm_l7 = ((uint8_t)0);
            goto gm_lb7;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 224, 14);
    }
gm_lb7:;
    void * t54 = gm_l1;
    gm_t9qkh0rsooc8d t55 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t54) + 20));
    uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&t55) + 0));
    uint8_t t57 = (uint8_t)((t56 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t58;
    GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)1ULL));
    if (t57) {
        gm_l17 = ((uint8_t)1);
    } else {
        void * t59 = gm_l1;
        gm_t9qkh0rsooc8d t60 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t59) + 20));
        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&t60) + 0));
        uint8_t t62 = (uint8_t)((t61 == ((uint8_t)2ULL)));
        gm_t9qkh0rsooc8d t63;
        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)2ULL));
        gm_l17 = t62;
    }
    uint8_t t64 = gm_l17;
    if (t64) {
        gm_l16 = ((uint8_t)1);
    } else {
        void * t65 = gm_l1;
        gm_t9qkh0rsooc8d t66 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t65) + 20));
        uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&t66) + 0));
        uint8_t t68 = (uint8_t)((t67 == ((uint8_t)3ULL)));
        gm_t9qkh0rsooc8d t69;
        GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)3ULL));
        gm_l16 = t68;
    }
    uint8_t t70 = gm_l16;
    if (t70) {
        gm_l15 = ((uint8_t)1);
    } else {
        void * t71 = gm_l1;
        gm_t9qkh0rsooc8d t72 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t71) + 20));
        uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&t72) + 0));
        uint8_t t74 = (uint8_t)((t73 == ((uint8_t)4ULL)));
        gm_t9qkh0rsooc8d t75;
        GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)4ULL));
        gm_l15 = t74;
    }
    uint8_t t76 = gm_l15;
    gm_l8 = t76;
    gm_l9 = ((uint8_t)0);
    {
        {
            {
                void * t77 = gm_l3;
                gm_t88rcucg1b7uk t78 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l18, t77, GM_CONV(gm_csguankko4lmhd, t78));
            }
            uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
            uint8_t t80 = (uint8_t)(t79 == ((uint8_t)10ULL));
            if (!t80) {
                goto gm_lb11;
            }
            gm_t88rcucg1b7uk t81 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l18) + 8) + 4));
            gm_l10 = t81;
            {
                void * t82 = gm_l3;
                gm_t88rcucg1b7uk t83 = gm_l10;
                gm_tlehlk3mrhb8h t84;
                gm_f_kind_jcnt4hm((void *)&t84, t82, GM_CONV(gm_csguankko4lmhd, t83));
                gm_tjcj4j2gbh6c8 t85;
                GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)0));
                GM_ST(uint16_t, ((uint8_t *)&t85 + 2), ((uint16_t)8ULL));
                uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&t84) + 0));
                uint8_t t87 = (uint8_t)(t86 == ((uint8_t)0ULL));
                if (t87) {
                    gm_tjcj4j2gbh6c8 t88 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t84) + 8));
                    t87 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t88), ((uint8_t *)&t85));
                }
                uint8_t t89 = (uint8_t)(t87);
                gm_tlehlk3mrhb8h t90;
                memset(&t90, 0, sizeof t90);
                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t90 + 8), t85);
                gm_l9 = t89;
            }
            goto gm_lb10;
        }
gm_lb11:;
    }
gm_lb10:;
    {
        memset(&gm_l11, 0, sizeof gm_l11);
    }
    {
        {
            void * t91 = gm_l1;
            gm_t9qkh0rsooc8d t92 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t91) + 20));
            uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&t92) + 0));
            uint8_t t94 = (uint8_t)((t93 == ((uint8_t)6ULL)));
            if (!t94) {
                goto gm_lb13;
            }
            uint8_t t95 = gm_l9;
            uint8_t t96 = (uint8_t)!t95;
            if (!t96) {
                goto gm_lb13;
            }
            gm_b16_8 t97;
            GM_ST(void *, (uint8_t *)&t97, (void *)(gm_s93i7ga7kbfpu));
            GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(33));
            gm_t9qkh0rsooc8d t98;
            GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)6ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t97);
            ((uint8_t *)&gm_l11)[16] = 1;
            goto gm_lb12;
        }
gm_lb13:;
        {
            {
                uint8_t t99 = gm_l8;
                if (!t99) {
                    goto gm_lb15;
                }
                uint8_t t100 = gm_l6;
                uint8_t t101 = (uint8_t)!t100;
                if (!t101) {
                    goto gm_lb15;
                }
                gm_b16_8 t102;
                GM_ST(void *, (uint8_t *)&t102, (void *)(gm_sggmh06s4b0cs));
                GM_ST(uintptr_t, (uint8_t *)&t102 + 8, (uintptr_t)(22));
                GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t102);
                ((uint8_t *)&gm_l11)[16] = 1;
                goto gm_lb14;
            }
gm_lb15:;
            {
                {
                    void * t103 = gm_l1;
                    gm_t9qkh0rsooc8d t104 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t103) + 20));
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&t104) + 0));
                    uint8_t t106 = (uint8_t)((t105 == ((uint8_t)7ULL)));
                    if (!t106) {
                        goto gm_lb17;
                    }
                    uint8_t t107 = gm_l6;
                    uint8_t t108 = (uint8_t)!t107;
                    if (!t108) {
                        goto gm_lb17;
                    }
                    gm_b16_8 t109;
                    GM_ST(void *, (uint8_t *)&t109, (void *)(gm_s584medjf11u9));
                    GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(19));
                    gm_t9qkh0rsooc8d t110;
                    GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)7ULL));
                    GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t109);
                    ((uint8_t *)&gm_l11)[16] = 1;
                    goto gm_lb16;
                }
gm_lb17:;
                {
                    {
                        void * t111 = gm_l1;
                        gm_t9qkh0rsooc8d t112 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t111) + 20));
                        uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&t112) + 0));
                        uint8_t t114 = (uint8_t)((t113 == ((uint8_t)5ULL)));
                        if (!t114) {
                            goto gm_lb19;
                        }
                        uint8_t t115 = gm_l7;
                        uint8_t t116 = (uint8_t)!t115;
                        if (!t116) {
                            goto gm_lb19;
                        }
                        gm_b16_8 t117;
                        GM_ST(void *, (uint8_t *)&t117, (void *)(gm_s3on77ql0ndko));
                        GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(16));
                        gm_t9qkh0rsooc8d t118;
                        GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)5ULL));
                        GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t117);
                        ((uint8_t *)&gm_l11)[16] = 1;
                        goto gm_lb18;
                    }
gm_lb19:;
                    {
                        {
                            void * t119 = gm_l1;
                            {
                                {
                                    uint8_t t120 = (uint8_t)(((((uint8_t *)t119) + 12))[4] != 0);
                                    if (t120) {
                                        goto gm_lb23;
                                    }
                                    gm_l19 = ((uint8_t)0);
                                    goto gm_lb22;
                                }
gm_lb23:;
                                {
                                    gm_l19 = ((uint8_t)1);
                                    goto gm_lb22;
                                }
gm_lb24:;
                                gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 237, 15);
                            }
gm_lb22:;
                            uint8_t t121 = gm_l19;
                            if (!t121) {
                                goto gm_lb21;
                            }
                            uint8_t t122 = gm_l7;
                            uint8_t t123 = (uint8_t)!t122;
                            if (!t123) {
                                goto gm_lb21;
                            }
                            gm_b16_8 t124;
                            GM_ST(void *, (uint8_t *)&t124, (void *)(gm_s23qsffuqlc1v));
                            GM_ST(uintptr_t, (uint8_t *)&t124 + 8, (uintptr_t)(24));
                            GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t124);
                            ((uint8_t *)&gm_l11)[16] = 1;
                            goto gm_lb20;
                        }
gm_lb21:;
                        {
                            {
                                void * t125 = gm_l1;
                                uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)t125) + 2));
                                if (t126) {
                                    gm_l20 = ((uint8_t)1);
                                } else {
                                    void * t127 = gm_l1;
                                    uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)t127) + 4));
                                    gm_l20 = t128;
                                }
                                uint8_t t129 = gm_l20;
                                if (!t129) {
                                    goto gm_lb26;
                                }
                                uint8_t t130 = gm_l6;
                                if (t130) {
                                    gm_l21 = ((uint8_t)1);
                                } else {
                                    uint8_t t131 = gm_l7;
                                    gm_l21 = t131;
                                }
                                uint8_t t132 = gm_l21;
                                uint8_t t133 = (uint8_t)!t132;
                                if (!t133) {
                                    goto gm_lb26;
                                }
                                gm_b16_8 t134;
                                GM_ST(void *, (uint8_t *)&t134, (void *)(gm_soreld657hea2));
                                GM_ST(uintptr_t, (uint8_t *)&t134 + 8, (uintptr_t)(24));
                                GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t134);
                                ((uint8_t *)&gm_l11)[16] = 1;
                                goto gm_lb25;
                            }
gm_lb26:;
                        }
gm_lb25:;
                    }
gm_lb20:;
                }
gm_lb18:;
            }
gm_lb16:;
        }
gm_lb14:;
    }
gm_lb12:;
    uint8_t t135 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
    if (t135) {
        gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
        gm_l12 = t136;
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t137 = gm_l3;
    gm_t88rcucg1b7uk t138 = gm_l2;
    uint8_t t139 = gm_f_is_error_8k27gd1(t137, GM_CONV(gm_csguankko4lmhd, t138));
    if (t139) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_b16_8 t140 = gm_l12;
        void * t141 = gm_l0;
        gm_t88rcucg1b7uk t142 = gm_l2;
        gm_b16_8 t143 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t141, t142);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t144;
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 0), t140);
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 16), t143);
        gm_b16_8 t145 = gm_f_format_0t8rkc3_sso7d0d((void *)NULL, cx, NULL, &t144);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&t145));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t146);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
__attribute__((aligned(4))) void gm_f_check_template_brtb8t0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2, gm_tkn42u7na3t81 a3) {
    struct gm_fr_check_template_brtb8t0 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_tkn42u7na3t81 gm_l3; /* args */
    void * gm_l4; /* tys */
    uint64_t gm_l5; /* n */
    gm_th2lqbo77pvsc gm_l6; /* elems */
    gm_t88rcucg1b7uk gm_l7; /* a */
    gm_b16_8 gm_l8; /* es */
    gm_t88rcucg1b7uk gm_l9; /* a */
    gm_b16_8 gm_l10; /* es */
    gm_b16_8 gm_l11; /* msg */
    gm_b16_8 gm_l12; /* given */
    uint8_t gm_l13; /* ok */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* k */
    uint64_t gm_l17; /* at */
    gm_b16_8 gm_l18; /* msg */
    GM_STACK_CHECK(&F, 1262u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_tlehlk3mrhb8h gm_l19;
    gm_th2lqbo77pvsc gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    gm_th2lqbo77pvsc gm_l22;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    gm_l4 = t16;
    uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)a2) + 16) + 8));
    gm_l5 = t17;
    {
        gm_b16_8 t18 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l6), t19);
        ((uint8_t *)&gm_l6)[16] = 1;
    }
    {
        {
            uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
            if (!t20) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t21 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
            gm_l7 = t21;
            memset(&gm_l6, 0, sizeof gm_l6);
            {
                {
                    {
                        void * t22 = gm_l4;
                        gm_t88rcucg1b7uk t23 = gm_l7;
                        gm_f_kind_jcnt4hm((void *)&gm_l19, t22, GM_CONV(gm_csguankko4lmhd, t23));
                    }
                    uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)12ULL));
                    if (!t25) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t26 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l19) + 8));
                    gm_l8 = t26;
                    {
                        gm_b16_8 t27 = gm_l8;
                        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l6), t27);
                        ((uint8_t *)&gm_l6)[16] = 1;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
    if (t28) {
        gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
        gm_l10 = t29;
    } else {
        uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
        if (t30) {
            gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
            gm_l9 = t31;
        } else {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
        {
            void * t32 = gm_l0;
            gm_tl874t2atnlh3 t33 = gm_l1;
            uint64_t t34 = gm_l5;
            gm_b16_8 t35 = gm_f_placeholders_text_rtvia6b((void *)NULL, cx, NULL, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t36 = gm_l0;
            gm_t88rcucg1b7uk t37 = gm_l9;
            gm_b16_8 t38 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t36, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t39;
            GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t35);
            GM_ST(gm_b16_8, ((uint8_t *)&t39 + 16), t38);
            gm_b16_8 t40 = gm_f_format_cnhv2id((void *)NULL, cx, NULL, &t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
            gm_b0_1 t42 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t32, t33, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
    }
    gm_b16_8 t43 = gm_l10;
    gm_l10 = t43;
    uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)a2) + 32) + 8));
    uint8_t t45 = (t44 > ((uint64_t)0ULL));
    if (t45) {
        {
            {
                {
                    uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    gm_tfeab279c16rr t47 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)a2));
                    gm_f_numbered_error_07hll20((void *)&gm_l20, (void *)NULL, cx, NULL, &t47, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
                if (!t48) {
                    goto gm_lb6;
                }
                gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                gm_l11 = t49;
                void * t50 = gm_l0;
                gm_tl874t2atnlh3 t51 = gm_l1;
                gm_b16_8 t52 = gm_l11;
                gm_tnpifv20irnph t53;
                GM_ST(gm_b16_8, ((uint8_t *)&t53 + 0), t52);
                gm_b16_8 t54 = gm_f_format_mlqiori((void *)NULL, cx, NULL, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&t54));
                gm_b0_1 t56 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t50, t51, t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                }
            }
gm_lb6:;
        }
gm_lb5:;
    } else {
        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
        uint64_t t58 = gm_l5;
        uint8_t t59 = (!(t57 == t58));
        if (t59) {
            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t61 = ((t60 == ((uint64_t)1ULL)));
            if (t61) {
                gm_b16_8 t62;
                GM_ST(void *, (uint8_t *)&t62, (void *)(gm_scne9acm49p4h));
                GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(10));
                gm_l12 = t62;
            } else {
                uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                gm_t4ce0jd3tdro4 t64;
                GM_ST(uint64_t, ((uint8_t *)&t64 + 0), t63);
                gm_b16_8 t65 = gm_f_format_td6patj((void *)NULL, cx, NULL, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                gm_l12 = t66;
            }
            {
                void * t67 = gm_l0;
                gm_tl874t2atnlh3 t68 = gm_l1;
                uint64_t t69 = gm_l5;
                gm_b16_8 t70 = gm_f_placeholders_text_rtvia6b((void *)NULL, cx, NULL, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t71 = gm_l12;
                gm_t6j6smj7qoctu t72;
                GM_ST(gm_b16_8, ((uint8_t *)&t72 + 0), t70);
                GM_ST(gm_b16_8, ((uint8_t *)&t72 + 16), t71);
                gm_b16_8 t73 = gm_f_format_2rf8n5r((void *)NULL, cx, NULL, &t72);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&t73));
                gm_b0_1 t75 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t67, t68, t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
            }
        }
    }
    gm_l13 = ((uint8_t)1);
    gm_l15 = ((uint64_t)0ULL);
    uint64_t t76 = gm_l5;
    gm_l14 = t76;
    {
        for (;;) {
            uint64_t t77 = gm_l15;
            uint64_t t78 = gm_l14;
            uint8_t t79 = (t77 < t78);
            if (!t79) {
                goto gm_lb7;
            }
            {
                {
                    {
                        uint64_t t80 = gm_l15;
                        gm_l16 = t80;
                        uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)a2) + 32) + 8));
                        uint8_t t82 = (t81 > ((uint64_t)0ULL));
                        if (t82) {
                            void * t83 = GM_LD(void *, (((uint8_t *)a2) + 32));
                            uint64_t t84 = GM_LD(uint64_t, ((((uint8_t *)a2) + 32) + 8));
                            uint64_t t85 = gm_l16;
                            if ((uintptr_t)t85 >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)t85, t84, gm_src6d57grm686e3, 595, 44);
                            uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)t83) + (uintptr_t)t85 * 8));
                            gm_l17 = t86;
                        } else {
                            uint64_t t87 = gm_l16;
                            gm_l17 = t87;
                        }
                        {
                            {
                                void * t88 = gm_l0;
                                void * t89 = GM_LD(void *, (((uint8_t *)a2) + 16));
                                uint64_t t90 = GM_LD(uint64_t, ((((uint8_t *)a2) + 16) + 8));
                                uint64_t t91 = gm_l16;
                                void * t92 = (void *)(((uint8_t *)t89) + (uintptr_t)t91 * 24);
                                void * t93 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t95 = gm_l17;
                                if ((uintptr_t)t95 >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)t95, t94, gm_src6d57grm686e3, 596, 51);
                                gm_t88rcucg1b7uk t96 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t93) + (uintptr_t)t95 * 4));
                                gm_f_check_spec_4vp7jhg((void *)&gm_l21, (void *)NULL, cx, NULL, t88, t92, t96);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t97 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
                                if (!t97) {
                                    goto gm_lb13;
                                }
                                gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                gm_l18 = t98;
                                void * t99 = gm_l0;
                                gm_tl874t2atnlh3 t100 = gm_l1;
                                gm_b16_8 t101 = gm_l18;
                                gm_tnpifv20irnph t102;
                                GM_ST(gm_b16_8, ((uint8_t *)&t102 + 0), t101);
                                gm_b16_8 t103 = gm_f_format_mlqiori((void *)NULL, cx, NULL, t102);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&t103));
                                gm_b0_1 t105 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t99, t100, t104);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l13 = ((uint8_t)0);
                                goto gm_lb12;
                            }
gm_lb13:;
                        }
gm_lb12:;
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 594, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t106 = gm_l15;
            uint64_t t107 = (uint64_t)((uint64_t)t106 + (uint64_t)((uint64_t)1ULL));
            gm_l15 = t107;
        }
    }
gm_lb7:;
    uint8_t t108 = gm_l13;
    if (t108) {
        gm_b16_8 t109 = gm_l10;
        GM_ST(uint8_t, (uint8_t *)&gm_l22 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l22 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l22 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l22), t109);
        ((uint8_t *)&gm_l22)[16] = 1;
    } else {
        memset(&gm_l22, 0, sizeof gm_l22);
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l22), 24);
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
__attribute__((aligned(4))) void gm_f_check_template_brtb8t0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2, gm_tkn42u7na3t81 a3) {
    struct gm_fr_check_template_brtb8t0 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_tkn42u7na3t81 gm_l3; /* args */
    void * gm_l4; /* tys */
    uint64_t gm_l5; /* n */
    gm_th2lqbo77pvsc gm_l6; /* elems */
    gm_t88rcucg1b7uk gm_l7; /* a */
    gm_b16_8 gm_l8; /* es */
    gm_t88rcucg1b7uk gm_l9; /* a */
    gm_b16_8 gm_l10; /* es */
    gm_b16_8 gm_l11; /* msg */
    gm_b16_8 gm_l12; /* given */
    uint8_t gm_l13; /* ok */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* k */
    uint64_t gm_l17; /* at */
    gm_b16_8 gm_l18; /* msg */
    GM_STACK_CHECK(&F, 1262u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_tlehlk3mrhb8h gm_l19;
    gm_th2lqbo77pvsc gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    gm_th2lqbo77pvsc gm_l22;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    gm_l4 = t16;
    uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)a2) + 16) + 8));
    gm_l5 = t17;
    {
        gm_b16_8 t18 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l6), t19);
        ((uint8_t *)&gm_l6)[16] = 1;
    }
    {
        {
            uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
            if (!t20) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t21 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
            gm_l7 = t21;
            memset(&gm_l6, 0, sizeof gm_l6);
            {
                {
                    {
                        void * t22 = gm_l4;
                        gm_t88rcucg1b7uk t23 = gm_l7;
                        gm_f_kind_jcnt4hm((void *)&gm_l19, t22, GM_CONV(gm_csguankko4lmhd, t23));
                    }
                    uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)12ULL));
                    if (!t25) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t26 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l19) + 8));
                    gm_l8 = t26;
                    {
                        gm_b16_8 t27 = gm_l8;
                        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l6), t27);
                        ((uint8_t *)&gm_l6)[16] = 1;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
    if (t28) {
        gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
        gm_l10 = t29;
    } else {
        uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
        if (t30) {
            gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
            gm_l9 = t31;
        } else {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
        {
            void * t32 = gm_l0;
            gm_tl874t2atnlh3 t33 = gm_l1;
            uint64_t t34 = gm_l5;
            gm_b16_8 t35 = gm_f_placeholders_text_rtvia6b_sso7d0d((void *)NULL, cx, NULL, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t36 = gm_l0;
            gm_t88rcucg1b7uk t37 = gm_l9;
            gm_b16_8 t38 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t36, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t39;
            GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t35);
            GM_ST(gm_b16_8, ((uint8_t *)&t39 + 16), t38);
            gm_b16_8 t40 = gm_f_format_cnhv2id_sso7d0d((void *)NULL, cx, NULL, &t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
            gm_b0_1 t42 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t32, t33, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
    }
    gm_b16_8 t43 = gm_l10;
    gm_l10 = t43;
    uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)a2) + 32) + 8));
    uint8_t t45 = (t44 > ((uint64_t)0ULL));
    if (t45) {
        {
            {
                {
                    uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    gm_tfeab279c16rr t47 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)a2));
                    gm_f_numbered_error_07hll20_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, &t47, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
                if (!t48) {
                    goto gm_lb6;
                }
                gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                gm_l11 = t49;
                void * t50 = gm_l0;
                gm_tl874t2atnlh3 t51 = gm_l1;
                gm_b16_8 t52 = gm_l11;
                gm_tnpifv20irnph t53;
                GM_ST(gm_b16_8, ((uint8_t *)&t53 + 0), t52);
                gm_b16_8 t54 = gm_f_format_mlqiori_sso7d0d((void *)NULL, cx, NULL, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&t54));
                gm_b0_1 t56 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t50, t51, t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                }
            }
gm_lb6:;
        }
gm_lb5:;
    } else {
        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
        uint64_t t58 = gm_l5;
        uint8_t t59 = (!(t57 == t58));
        if (t59) {
            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t61 = ((t60 == ((uint64_t)1ULL)));
            if (t61) {
                gm_b16_8 t62;
                GM_ST(void *, (uint8_t *)&t62, (void *)(gm_scne9acm49p4h));
                GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(10));
                gm_l12 = t62;
            } else {
                uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                gm_t4ce0jd3tdro4 t64;
                GM_ST(uint64_t, ((uint8_t *)&t64 + 0), t63);
                gm_b16_8 t65 = gm_f_format_td6patj_sso7d0d((void *)NULL, cx, NULL, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                gm_l12 = t66;
            }
            {
                void * t67 = gm_l0;
                gm_tl874t2atnlh3 t68 = gm_l1;
                uint64_t t69 = gm_l5;
                gm_b16_8 t70 = gm_f_placeholders_text_rtvia6b_sso7d0d((void *)NULL, cx, NULL, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t71 = gm_l12;
                gm_t6j6smj7qoctu t72;
                GM_ST(gm_b16_8, ((uint8_t *)&t72 + 0), t70);
                GM_ST(gm_b16_8, ((uint8_t *)&t72 + 16), t71);
                gm_b16_8 t73 = gm_f_format_2rf8n5r_sso7d0d((void *)NULL, cx, NULL, &t72);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&t73));
                gm_b0_1 t75 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t67, t68, t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
            }
        }
    }
    gm_l13 = ((uint8_t)1);
    gm_l15 = ((uint64_t)0ULL);
    uint64_t t76 = gm_l5;
    gm_l14 = t76;
    {
        for (;;) {
            uint64_t t77 = gm_l15;
            uint64_t t78 = gm_l14;
            uint8_t t79 = (t77 < t78);
            if (!t79) {
                goto gm_lb7;
            }
            {
                {
                    {
                        uint64_t t80 = gm_l15;
                        gm_l16 = t80;
                        uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)a2) + 32) + 8));
                        uint8_t t82 = (t81 > ((uint64_t)0ULL));
                        if (t82) {
                            void * t83 = GM_LD(void *, (((uint8_t *)a2) + 32));
                            uint64_t t84 = GM_LD(uint64_t, ((((uint8_t *)a2) + 32) + 8));
                            uint64_t t85 = gm_l16;
                            if ((uintptr_t)t85 >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)t85, t84, gm_src6d57grm686e3, 595, 44);
                            uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)t83) + (uintptr_t)t85 * 8));
                            gm_l17 = t86;
                        } else {
                            uint64_t t87 = gm_l16;
                            gm_l17 = t87;
                        }
                        {
                            {
                                void * t88 = gm_l0;
                                void * t89 = GM_LD(void *, (((uint8_t *)a2) + 16));
                                uint64_t t90 = GM_LD(uint64_t, ((((uint8_t *)a2) + 16) + 8));
                                uint64_t t91 = gm_l16;
                                void * t92 = (void *)(((uint8_t *)t89) + (uintptr_t)t91 * 24);
                                void * t93 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t95 = gm_l17;
                                if ((uintptr_t)t95 >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)t95, t94, gm_src6d57grm686e3, 596, 51);
                                gm_t88rcucg1b7uk t96 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t93) + (uintptr_t)t95 * 4));
                                gm_f_check_spec_4vp7jhg_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t88, t92, t96);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t97 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
                                if (!t97) {
                                    goto gm_lb13;
                                }
                                gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                gm_l18 = t98;
                                void * t99 = gm_l0;
                                gm_tl874t2atnlh3 t100 = gm_l1;
                                gm_b16_8 t101 = gm_l18;
                                gm_tnpifv20irnph t102;
                                GM_ST(gm_b16_8, ((uint8_t *)&t102 + 0), t101);
                                gm_b16_8 t103 = gm_f_format_mlqiori_sso7d0d((void *)NULL, cx, NULL, t102);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&t103));
                                gm_b0_1 t105 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t99, t100, t104);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l13 = ((uint8_t)0);
                                goto gm_lb12;
                            }
gm_lb13:;
                        }
gm_lb12:;
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 594, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t106 = gm_l15;
            uint64_t t107 = (uint64_t)((uint64_t)t106 + (uint64_t)((uint64_t)1ULL));
            gm_l15 = t107;
        }
    }
gm_lb7:;
    uint8_t t108 = gm_l13;
    if (t108) {
        gm_b16_8 t109 = gm_l10;
        GM_ST(uint8_t, (uint8_t *)&gm_l22 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l22 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l22 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l22), t109);
        ((uint8_t *)&gm_l22)[16] = 1;
    } else {
        memset(&gm_l22, 0, sizeof gm_l22);
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l22), 24);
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
__attribute__((aligned(4))) void gm_f_const_template_5dvtt1m(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint32_t a3) {
    struct gm_fr_const_template_5dvtt1m F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    uint64_t gm_l2; /* module */
    uint32_t gm_l3; /* depth */
    void * gm_l4; /* inner */
    gm_tibupt4dmcqai gm_l5; /* lit */
    gm_t08olq97rscn3 gm_l6; /* id */
    uint64_t gm_l7; /* d */
    gm_t88rcucg1b7uk gm_l8; /* ty */
    void * gm_l9; /* item */
    GM_STACK_CHECK(&F, 822u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_th2lqbo77pvsc gm_l11;
    gm_th2lqbo77pvsc gm_l12;
    uint8_t gm_l13;
    gm_tj1k2redtkk85 gm_l14;
    gm_tf5srh4mp4b3i gm_l15;
    gm_th2lqbo77pvsc gm_l16;
    gm_t6c63nqn0p47o gm_l17;
    gm_th2lqbo77pvsc gm_l18;
    uint32_t t16 = gm_l3;
    uint8_t t17 = (t16 > ((uint32_t)8ULL));
    if (t17) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t18 = gm_l1;
    {
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)9ULL));
            if (!t20) {
                goto gm_lb2;
            }
            void * t21 = GM_LD(void *, ((((uint8_t *)t18) + 8) + 8));
            gm_l4 = t21;
            void * t22 = gm_l0;
            void * t23 = gm_l4;
            uint64_t t24 = gm_l2;
            uint32_t t25 = gm_l3;
            gm_f_const_template_5dvtt1m((void *)&gm_l11, (void *)NULL, cx, NULL, t22, t23, t24, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)2ULL));
            if (!t27) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l5), ((((uint8_t *)t18) + 8) + 8), 24);
            }
            gm_t9qkh0rsooc8d t28 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l5) + 16));
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&t28) + 0));
            uint8_t t30 = (uint8_t)((t29 == ((uint8_t)2ULL)));
            gm_t9qkh0rsooc8d t31;
            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)2ULL));
            if (t30) {
                memset(&gm_l12, 0, sizeof gm_l12);
            } else {
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                GM_ST(uint8_t, (uint8_t *)&gm_l12 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l12 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l12 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l12), t33);
                ((uint8_t *)&gm_l12)[16] = 1;
            }
            {
                memmove(((uint8_t *)&gm_l11), ((uint8_t *)&gm_l12), 24);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)6ULL));
            if (!t35) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&gm_l6), ((((uint8_t *)t18) + 8) + 8), 32);
            }
            {
                {
                    uint32_t t36 = gm_l3;
                    uint8_t t37 = ((t36 == ((uint32_t)0ULL)));
                    if (!t37) {
                        goto gm_lb6;
                    }
                    {
                        void * t38 = gm_l0;
                        gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                        gm_f_lookup_local_6f38t7p((void *)&gm_l14, t38, t39);
                    }
                    {
                        {
                            uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l14))[112] != 0);
                            if (t40) {
                                goto gm_lb8;
                            }
                            gm_l13 = ((uint8_t)0);
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            gm_l13 = ((uint8_t)1);
                            goto gm_lb7;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 277, 31);
                    }
gm_lb7:;
                    uint8_t t41 = gm_l13;
                    if (!t41) {
                        goto gm_lb6;
                    }
                    {
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                    }
                }
gm_lb6:;
            }
gm_lb5:;
            void * t42 = gm_l0;
            void * t43 = GM_LD(void *, (((uint8_t *)t42) + 384));
            uint64_t t44 = gm_l2;
            gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
            gm_tf5srh4mp4b3i t46 = gm_f_lookup_module_name_cukfp7t((void *)NULL, cx, NULL, t43, t44, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t46;
            uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
            if (t47) {
                uint64_t t48 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                gm_l7 = t48;
            } else {
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
            }
            {
                {
                    {
                        void * t49 = gm_l0;
                        void * t50 = GM_LD(void *, (((uint8_t *)t49) + 384));
                        uint64_t t51 = gm_l7;
                        gm_f_resolve_decl_pus042v((void *)&gm_l17, (void *)NULL, cx, NULL, t50, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
                    uint8_t t53 = (uint8_t)(t52 == ((uint8_t)8ULL));
                    if (!t53) {
                        goto gm_lb11;
                    }
                    gm_t88rcucg1b7uk t54 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l17) + 8));
                    gm_l8 = t54;
                    gm_t88rcucg1b7uk t55 = gm_l8;
                    void * t56 = gm_l0;
                    void * t57 = GM_LD(void *, (((uint8_t *)t56) + 384));
                    void * t58 = (void *)(((uint8_t *)t57) + 8);
                    gm_t88rcucg1b7uk t59 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t58);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t60 = (!gm_eq9m6mvtmgde(((uint8_t *)&t55), ((uint8_t *)&t59)));
                    if (t60) {
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                    }
                    void * t61 = gm_l0;
                    void * t62 = GM_LD(void *, (((uint8_t *)t61) + 384));
                    void * t63 = GM_LD(void *, ((uint8_t *)t62));
                    void * t64 = GM_LD(void *, (((uint8_t *)t63) + 240));
                    uint64_t t65 = GM_LD(uint64_t, ((((uint8_t *)t63) + 240) + 8));
                    uint64_t t66 = gm_l7;
                    if ((uintptr_t)t66 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t66, t65, gm_src6d57grm686e3, 281, 22);
                    void * t67 = (void *)(((uint8_t *)t64) + (uintptr_t)t66 * 216);
                    gm_l9 = t67;
                    {
                        {
                            {
                                void * t68 = gm_l9;
                                uint8_t t69 = GM_LD(uint8_t, (((((uint8_t *)t68) + 40) + 64) + 0));
                                uint8_t t70 = (uint8_t)(t69 == ((uint8_t)0ULL));
                                if (!t70) {
                                    goto gm_lb13;
                                }
                                memmove(((uint8_t *)&F.l10), (((((uint8_t *)t68) + 40) + 64) + 8), 64);
                            }
                            uint64_t t71 = GM_LD(uint64_t, ((((uint8_t *)&F.l10) + 8) + 8));
                            uint8_t t72 = (!(t71 == ((uint64_t)1ULL)));
                            if (t72) {
                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                goto gm_fdone;
                            }
                            {
                                void * t73 = gm_l0;
                                void * t74 = GM_LD(void *, (((uint8_t *)&F.l10) + 40));
                                void * t75 = gm_l9;
                                uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 32));
                                uint32_t t77 = gm_l3;
                                uint32_t r78; bool o79 = __builtin_add_overflow(t77, ((uint32_t)1ULL), &r78);
                                if (o79) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 284, 52);
                                uint32_t t80 = r78;
                                gm_f_const_template_5dvtt1m((void *)&gm_l18, (void *)NULL, cx, NULL, t73, t74, t76, t80);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                        gm_l18 = GM_ZERO(gm_th2lqbo77pvsc);
                    }
gm_lb12:;
                    {
                        memmove(((uint8_t *)&gm_l16), ((uint8_t *)&gm_l18), 24);
                    }
                    goto gm_lb10;
                }
gm_lb11:;
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
                gm_l16 = GM_ZERO(gm_th2lqbo77pvsc);
            }
gm_lb10:;
            {
                memmove(((uint8_t *)&gm_l11), ((uint8_t *)&gm_l16), 24);
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            memset(&gm_l11, 0, sizeof gm_l11);
            goto gm_lb1;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 273, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l11), 24);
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
__attribute__((aligned(4))) void gm_f_const_template_5dvtt1m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint32_t a3) {
    struct gm_fr_const_template_5dvtt1m F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    uint64_t gm_l2; /* module */
    uint32_t gm_l3; /* depth */
    void * gm_l4; /* inner */
    gm_tibupt4dmcqai gm_l5; /* lit */
    gm_t08olq97rscn3 gm_l6; /* id */
    uint64_t gm_l7; /* d */
    gm_t88rcucg1b7uk gm_l8; /* ty */
    void * gm_l9; /* item */
    GM_STACK_CHECK(&F, 822u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_th2lqbo77pvsc gm_l11;
    gm_th2lqbo77pvsc gm_l12;
    uint8_t gm_l13;
    gm_tj1k2redtkk85 gm_l14;
    gm_tf5srh4mp4b3i gm_l15;
    gm_th2lqbo77pvsc gm_l16;
    gm_t6c63nqn0p47o gm_l17;
    gm_th2lqbo77pvsc gm_l18;
    uint32_t t16 = gm_l3;
    uint8_t t17 = (t16 > ((uint32_t)8ULL));
    if (t17) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t18 = gm_l1;
    {
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)9ULL));
            if (!t20) {
                goto gm_lb2;
            }
            void * t21 = GM_LD(void *, ((((uint8_t *)t18) + 8) + 8));
            gm_l4 = t21;
            void * t22 = gm_l0;
            void * t23 = gm_l4;
            uint64_t t24 = gm_l2;
            uint32_t t25 = gm_l3;
            gm_f_const_template_5dvtt1m_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t22, t23, t24, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)2ULL));
            if (!t27) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l5), ((((uint8_t *)t18) + 8) + 8), 24);
            }
            gm_t9qkh0rsooc8d t28 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l5) + 16));
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&t28) + 0));
            uint8_t t30 = (uint8_t)((t29 == ((uint8_t)2ULL)));
            gm_t9qkh0rsooc8d t31;
            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)2ULL));
            if (t30) {
                memset(&gm_l12, 0, sizeof gm_l12);
            } else {
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                GM_ST(uint8_t, (uint8_t *)&gm_l12 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l12 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l12 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l12), t33);
                ((uint8_t *)&gm_l12)[16] = 1;
            }
            {
                memmove(((uint8_t *)&gm_l11), ((uint8_t *)&gm_l12), 24);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)6ULL));
            if (!t35) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&gm_l6), ((((uint8_t *)t18) + 8) + 8), 32);
            }
            {
                {
                    uint32_t t36 = gm_l3;
                    uint8_t t37 = ((t36 == ((uint32_t)0ULL)));
                    if (!t37) {
                        goto gm_lb6;
                    }
                    {
                        void * t38 = gm_l0;
                        gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                        gm_f_lookup_local_6f38t7p((void *)&gm_l14, t38, t39);
                    }
                    {
                        {
                            uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l14))[112] != 0);
                            if (t40) {
                                goto gm_lb8;
                            }
                            gm_l13 = ((uint8_t)0);
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            gm_l13 = ((uint8_t)1);
                            goto gm_lb7;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 277, 31);
                    }
gm_lb7:;
                    uint8_t t41 = gm_l13;
                    if (!t41) {
                        goto gm_lb6;
                    }
                    {
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                    }
                }
gm_lb6:;
            }
gm_lb5:;
            void * t42 = gm_l0;
            void * t43 = GM_LD(void *, (((uint8_t *)t42) + 384));
            uint64_t t44 = gm_l2;
            gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
            gm_tf5srh4mp4b3i t46 = gm_f_lookup_module_name_cukfp7t_sso7d0d((void *)NULL, cx, NULL, t43, t44, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t46;
            uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
            if (t47) {
                uint64_t t48 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                gm_l7 = t48;
            } else {
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
            }
            {
                {
                    {
                        void * t49 = gm_l0;
                        void * t50 = GM_LD(void *, (((uint8_t *)t49) + 384));
                        uint64_t t51 = gm_l7;
                        gm_f_resolve_decl_pus042v_sso7d0d((void *)&gm_l17, (void *)NULL, cx, NULL, t50, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
                    uint8_t t53 = (uint8_t)(t52 == ((uint8_t)8ULL));
                    if (!t53) {
                        goto gm_lb11;
                    }
                    gm_t88rcucg1b7uk t54 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l17) + 8));
                    gm_l8 = t54;
                    gm_t88rcucg1b7uk t55 = gm_l8;
                    void * t56 = gm_l0;
                    void * t57 = GM_LD(void *, (((uint8_t *)t56) + 384));
                    void * t58 = (void *)(((uint8_t *)t57) + 8);
                    gm_t88rcucg1b7uk t59 = gm_f_string_ty_j74ff0o_sso7d0d((void *)NULL, cx, NULL, t58);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t60 = (!gm_eq9m6mvtmgde(((uint8_t *)&t55), ((uint8_t *)&t59)));
                    if (t60) {
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                    }
                    void * t61 = gm_l0;
                    void * t62 = GM_LD(void *, (((uint8_t *)t61) + 384));
                    void * t63 = GM_LD(void *, ((uint8_t *)t62));
                    void * t64 = GM_LD(void *, (((uint8_t *)t63) + 240));
                    uint64_t t65 = GM_LD(uint64_t, ((((uint8_t *)t63) + 240) + 8));
                    uint64_t t66 = gm_l7;
                    if ((uintptr_t)t66 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t66, t65, gm_src6d57grm686e3, 281, 22);
                    void * t67 = (void *)(((uint8_t *)t64) + (uintptr_t)t66 * 216);
                    gm_l9 = t67;
                    {
                        {
                            {
                                void * t68 = gm_l9;
                                uint8_t t69 = GM_LD(uint8_t, (((((uint8_t *)t68) + 40) + 64) + 0));
                                uint8_t t70 = (uint8_t)(t69 == ((uint8_t)0ULL));
                                if (!t70) {
                                    goto gm_lb13;
                                }
                                memmove(((uint8_t *)&F.l10), (((((uint8_t *)t68) + 40) + 64) + 8), 64);
                            }
                            uint64_t t71 = GM_LD(uint64_t, ((((uint8_t *)&F.l10) + 8) + 8));
                            uint8_t t72 = (!(t71 == ((uint64_t)1ULL)));
                            if (t72) {
                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                goto gm_fdone;
                            }
                            {
                                void * t73 = gm_l0;
                                void * t74 = GM_LD(void *, (((uint8_t *)&F.l10) + 40));
                                void * t75 = gm_l9;
                                uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 32));
                                uint32_t t77 = gm_l3;
                                uint32_t r78; bool o79 = __builtin_add_overflow(t77, ((uint32_t)1ULL), &r78);
                                if (o79) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 284, 52);
                                uint32_t t80 = r78;
                                gm_f_const_template_5dvtt1m_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t73, t74, t76, t80);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                        gm_l18 = GM_ZERO(gm_th2lqbo77pvsc);
                    }
gm_lb12:;
                    {
                        memmove(((uint8_t *)&gm_l16), ((uint8_t *)&gm_l18), 24);
                    }
                    goto gm_lb10;
                }
gm_lb11:;
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
                gm_l16 = GM_ZERO(gm_th2lqbo77pvsc);
            }
gm_lb10:;
            {
                memmove(((uint8_t *)&gm_l11), ((uint8_t *)&gm_l16), 24);
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            memset(&gm_l11, 0, sizeof gm_l11);
            goto gm_lb1;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 273, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l11), 24);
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
inline __attribute__((aligned(4))) void gm_f_fn_name_at_5o2j1h9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_fn_name_at_5o2j1h9 F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* text */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint8_t gm_l5; /* c */
    uint8_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* <tmp> */
    uint8_t gm_l8; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    void * t7 = gm_l0;
    gm_tl874t2atnlh3 t8 = gm_l1;
    gm_b16_8 t9 = gm_f_span_text_sv6qv18(t7, GM_CONV(gm_cseahvg8v7p0vs, t8));
    gm_l2 = t9;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    gm_b16_8 t12 = gm_l2;
    gm_l3 = t12;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l4;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t18 = gm_l4;
                {
                    {
                        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1));
                        gm_l5 = t19;
                        uint8_t t20 = gm_l5;
                        gm_l6 = t20;
                        uint8_t t21 = gm_l6;
                        uint8_t t22 = (((uint8_t)97ULL) <= t21);
                        if (t22) {
                            uint8_t t23 = gm_l6;
                            uint8_t t24 = (t23 <= ((uint8_t)122ULL));
                            gm_l12 = t24;
                        } else {
                            gm_l12 = ((uint8_t)0);
                        }
                        uint8_t t25 = gm_l12;
                        if (t25) {
                            gm_l11 = ((uint8_t)1);
                        } else {
                            uint8_t t26 = gm_l5;
                            gm_l7 = t26;
                            uint8_t t27 = gm_l7;
                            uint8_t t28 = (((uint8_t)65ULL) <= t27);
                            if (t28) {
                                uint8_t t29 = gm_l7;
                                uint8_t t30 = (t29 <= ((uint8_t)90ULL));
                                gm_l13 = t30;
                            } else {
                                gm_l13 = ((uint8_t)0);
                            }
                            uint8_t t31 = gm_l13;
                            gm_l11 = t31;
                        }
                        uint8_t t32 = gm_l11;
                        if (t32) {
                            gm_l10 = ((uint8_t)1);
                        } else {
                            uint8_t t33 = gm_l5;
                            gm_l8 = t33;
                            uint8_t t34 = gm_l8;
                            uint8_t t35 = (((uint8_t)48ULL) <= t34);
                            if (t35) {
                                uint8_t t36 = gm_l8;
                                uint8_t t37 = (t36 <= ((uint8_t)57ULL));
                                gm_l14 = t37;
                            } else {
                                gm_l14 = ((uint8_t)0);
                            }
                            uint8_t t38 = gm_l14;
                            gm_l10 = t38;
                        }
                        uint8_t t39 = gm_l10;
                        if (t39) {
                            gm_l9 = ((uint8_t)1);
                        } else {
                            uint8_t t40 = gm_l5;
                            gm_tqs5p4n2tq19v t41;
                            GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)95ULL));
                            GM_ST(uint8_t, ((uint8_t *)&t41 + 1), ((uint8_t)46ULL));
                            uint8_t t42 = 0;
                            if (gm_eqjmccqdb90f(((uint8_t *)&t41) + 0, ((uint8_t *)&t40))) t42 = 1;
                            if (gm_eqjmccqdb90f(((uint8_t *)&t41) + 1, ((uint8_t *)&t40))) t42 = 1;
                            uint8_t t43 = (uint8_t)(t42);
                            gm_l9 = t43;
                        }
                        uint8_t t44 = gm_l9;
                        uint8_t t45 = (uint8_t)!t44;
                        if (t45) {
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 513, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t46 = gm_l4;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t47;
        }
    }
gm_lb1:;
    gm_b16_8 t48 = gm_l2;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t48);
    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_fn_name_at_5o2j1h9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_fn_name_at_5o2j1h9 F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* text */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint8_t gm_l5; /* c */
    uint8_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* <tmp> */
    uint8_t gm_l8; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    void * t7 = gm_l0;
    gm_tl874t2atnlh3 t8 = gm_l1;
    gm_b16_8 t9 = gm_f_span_text_sv6qv18(t7, GM_CONV(gm_cseahvg8v7p0vs, t8));
    gm_l2 = t9;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    gm_b16_8 t12 = gm_l2;
    gm_l3 = t12;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l4;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t18 = gm_l4;
                {
                    {
                        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1));
                        gm_l5 = t19;
                        uint8_t t20 = gm_l5;
                        gm_l6 = t20;
                        uint8_t t21 = gm_l6;
                        uint8_t t22 = (((uint8_t)97ULL) <= t21);
                        if (t22) {
                            uint8_t t23 = gm_l6;
                            uint8_t t24 = (t23 <= ((uint8_t)122ULL));
                            gm_l12 = t24;
                        } else {
                            gm_l12 = ((uint8_t)0);
                        }
                        uint8_t t25 = gm_l12;
                        if (t25) {
                            gm_l11 = ((uint8_t)1);
                        } else {
                            uint8_t t26 = gm_l5;
                            gm_l7 = t26;
                            uint8_t t27 = gm_l7;
                            uint8_t t28 = (((uint8_t)65ULL) <= t27);
                            if (t28) {
                                uint8_t t29 = gm_l7;
                                uint8_t t30 = (t29 <= ((uint8_t)90ULL));
                                gm_l13 = t30;
                            } else {
                                gm_l13 = ((uint8_t)0);
                            }
                            uint8_t t31 = gm_l13;
                            gm_l11 = t31;
                        }
                        uint8_t t32 = gm_l11;
                        if (t32) {
                            gm_l10 = ((uint8_t)1);
                        } else {
                            uint8_t t33 = gm_l5;
                            gm_l8 = t33;
                            uint8_t t34 = gm_l8;
                            uint8_t t35 = (((uint8_t)48ULL) <= t34);
                            if (t35) {
                                uint8_t t36 = gm_l8;
                                uint8_t t37 = (t36 <= ((uint8_t)57ULL));
                                gm_l14 = t37;
                            } else {
                                gm_l14 = ((uint8_t)0);
                            }
                            uint8_t t38 = gm_l14;
                            gm_l10 = t38;
                        }
                        uint8_t t39 = gm_l10;
                        if (t39) {
                            gm_l9 = ((uint8_t)1);
                        } else {
                            uint8_t t40 = gm_l5;
                            gm_tqs5p4n2tq19v t41;
                            GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)95ULL));
                            GM_ST(uint8_t, ((uint8_t *)&t41 + 1), ((uint8_t)46ULL));
                            uint8_t t42 = 0;
                            if (gm_eqjmccqdb90f(((uint8_t *)&t41) + 0, ((uint8_t *)&t40))) t42 = 1;
                            if (gm_eqjmccqdb90f(((uint8_t *)&t41) + 1, ((uint8_t *)&t40))) t42 = 1;
                            uint8_t t43 = (uint8_t)(t42);
                            gm_l9 = t43;
                        }
                        uint8_t t44 = gm_l9;
                        uint8_t t45 = (uint8_t)!t44;
                        if (t45) {
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 513, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t46 = gm_l4;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t47;
        }
    }
gm_lb1:;
    gm_b16_8 t48 = gm_l2;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t48);
    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_written_qtvia9n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fn_written_qtvia9n F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    gm_b16_8 gm_l3; /* name */
    GM_STACK_CHECK(&F, 775u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l5;
    {
        {
            void * t4 = gm_l1;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)27ULL));
            if (!t6) {
                goto gm_lb2;
            }
            {
                void * t7 = gm_l0;
                void * t8 = gm_l1;
                gm_tl874t2atnlh3 t9 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t8) + 72));
                gm_f_fn_name_at_5o2j1h9((void *)&gm_l5, (void *)NULL, cx, NULL, t7, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
            if (t10) {
                gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                gm_l3 = t11;
            } else {
                {
                    void * t12 = gm_l1;
                    gm_tl874t2atnlh3 t13 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t12) + 72));
                    gm_b16_8 t14;
                    GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sfl0j5tlur0e6));
                    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(54));
                    gm_t4gut2c9fj1kt t15;
                    gm_f_error_s6hn871((void *)&t15, (void *)NULL, cx, NULL, t13, t14);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l2 = t15;
                }
                void * t16 = (void *)((uint8_t *)&F.l2);
                gm_b16_8 t17;
                GM_ST(void *, (uint8_t *)&t17, (void *)(gm_snf4l98ljss2u));
                GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(88));
                gm_b0_1 t18 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t16, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t19 = gm_l0;
                    void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
                    gm_b0_1 t21 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t20, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l2)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            gm_b16_8 t22 = gm_l3;
            gm_l3 = t22;
            {
                void * t23 = gm_l1;
                gm_tl874t2atnlh3 t24 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t23) + 72));
                gm_b16_8 t25 = gm_l3;
                gm_tnpifv20irnph t26;
                GM_ST(gm_b16_8, ((uint8_t *)&t26 + 0), t25);
                gm_b16_8 t27 = gm_f_format_cub3u7l((void *)NULL, cx, NULL, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
                gm_t4gut2c9fj1kt t29;
                gm_f_error_s6hn871((void *)&t29, (void *)NULL, cx, NULL, t24, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l4 = t29;
            }
            {
                void * t30 = (void *)((uint8_t *)&F.l4);
                gm_b16_8 t31 = gm_l3;
                gm_b16_8 t32 = gm_l3;
                gm_t6j6smj7qoctu t33;
                GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t31);
                GM_ST(gm_b16_8, ((uint8_t *)&t33 + 16), t32);
                gm_b16_8 t34 = gm_f_format_j79pp86((void *)NULL, cx, NULL, &t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
                gm_b0_1 t36 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t30, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t37 = gm_l0;
                void * t38 = GM_LD(void *, (((uint8_t *)t37) + 384));
                gm_b0_1 t39 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t38, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l4)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_written_qtvia9n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fn_written_qtvia9n F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    gm_b16_8 gm_l3; /* name */
    GM_STACK_CHECK(&F, 775u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l5;
    {
        {
            void * t4 = gm_l1;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)27ULL));
            if (!t6) {
                goto gm_lb2;
            }
            {
                void * t7 = gm_l0;
                void * t8 = gm_l1;
                gm_tl874t2atnlh3 t9 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t8) + 72));
                gm_f_fn_name_at_5o2j1h9_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t7, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
            if (t10) {
                gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                gm_l3 = t11;
            } else {
                {
                    void * t12 = gm_l1;
                    gm_tl874t2atnlh3 t13 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t12) + 72));
                    gm_b16_8 t14;
                    GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sfl0j5tlur0e6));
                    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(54));
                    gm_t4gut2c9fj1kt t15;
                    gm_f_error_s6hn871_sso7d0d((void *)&t15, (void *)NULL, cx, NULL, t13, t14);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l2 = t15;
                }
                void * t16 = (void *)((uint8_t *)&F.l2);
                gm_b16_8 t17;
                GM_ST(void *, (uint8_t *)&t17, (void *)(gm_snf4l98ljss2u));
                GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(88));
                gm_b0_1 t18 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t16, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t19 = gm_l0;
                    void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
                    gm_b0_1 t21 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t20, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l2)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            gm_b16_8 t22 = gm_l3;
            gm_l3 = t22;
            {
                void * t23 = gm_l1;
                gm_tl874t2atnlh3 t24 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t23) + 72));
                gm_b16_8 t25 = gm_l3;
                gm_tnpifv20irnph t26;
                GM_ST(gm_b16_8, ((uint8_t *)&t26 + 0), t25);
                gm_b16_8 t27 = gm_f_format_cub3u7l_sso7d0d((void *)NULL, cx, NULL, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
                gm_t4gut2c9fj1kt t29;
                gm_f_error_s6hn871_sso7d0d((void *)&t29, (void *)NULL, cx, NULL, t24, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l4 = t29;
            }
            {
                void * t30 = (void *)((uint8_t *)&F.l4);
                gm_b16_8 t31 = gm_l3;
                gm_b16_8 t32 = gm_l3;
                gm_t6j6smj7qoctu t33;
                GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t31);
                GM_ST(gm_b16_8, ((uint8_t *)&t33 + 16), t32);
                gm_b16_8 t34 = gm_f_format_j79pp86_sso7d0d((void *)NULL, cx, NULL, &t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
                gm_b0_1 t36 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t30, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t37 = gm_l0;
                void * t38 = GM_LD(void *, (((uint8_t *)t37) + 384));
                gm_b0_1 t39 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t38, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l4)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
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
inline __attribute__((aligned(4))) void gm_f_number_at_esf7qkk(void *gm_out, gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_number_at_esf7qkk F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* i */
    uint64_t gm_l3; /* n */
    uint8_t gm_l4; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 266u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    uint64_t t5 = gm_l1;
    gm_l2 = t5;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t6 = gm_l2;
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t8 = (t6 < t7);
            if (!t8) {
                goto gm_lb1;
            }
            void * t9 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t11 = gm_l2;
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t9) + (uintptr_t)t11 * 1));
            gm_l4 = t12;
            uint8_t t13 = gm_l4;
            uint8_t t14 = (((uint8_t)48ULL) <= t13);
            if (t14) {
                uint8_t t15 = gm_l4;
                uint8_t t16 = (t15 <= ((uint8_t)57ULL));
                gm_l5 = t16;
            } else {
                gm_l5 = ((uint8_t)0);
            }
            uint8_t t17 = gm_l5;
            if (!t17) {
                goto gm_lb1;
            }
            {
                uint64_t t18 = gm_l3;
                uint64_t r19; bool o20 = __builtin_mul_overflow(t18, ((uint64_t)10ULL), &r19);
                if (o20) gm_trap("integer overflow in `*`", gm_src6d57grm686e3, 132, 13);
                uint64_t t21 = r19;
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t24 = gm_l2;
                uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)t22) + (uintptr_t)t24 * 1));
                uint8_t x28 = t25;
                uint8_t r26 = (uint8_t)(x28 - ((uint8_t)48ULL)); bool o27 = r26 > x28;
                if (o27) gm_trap("integer overflow in `-`", gm_src6d57grm686e3, 132, 26);
                uint8_t t29 = r26;
                uint64_t t30 = (uint64_t)t29;
                uint64_t r31; bool o32 = __builtin_add_overflow(t21, t30, &r31);
                if (o32) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 132, 13);
                uint64_t t33 = r31;
                gm_l3 = t33;
                uint64_t t34 = gm_l3;
                uint8_t t35 = (t34 > ((uint64_t)65536ULL));
                if (t35) {
                    gm_l3 = ((uint64_t)65537ULL);
                }
                uint64_t t36 = gm_l2;
                uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
                if (o38) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 134, 9);
                uint64_t t39 = r37;
                gm_l2 = t39;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t40 = gm_l2;
    uint64_t t41 = gm_l1;
    uint8_t t42 = ((t40 == t41));
    if (t42) {
        gm_t9805qtonbsag t43;
        memset(&t43, 0, sizeof t43);
        uint64_t t44 = gm_l1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 20, 0);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 0), t43);
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 8), t44);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 16), ((uint8_t)0));
        goto gm_fdone;
    }
    uint64_t t45 = gm_l3;
    uint8_t t46 = (t45 > ((uint64_t)65536ULL));
    if (t46) {
        gm_t9805qtonbsag t47;
        memset(&t47, 0, sizeof t47);
        uint64_t t48 = gm_l2;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 20, 0);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 0), t47);
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 8), t48);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 16), ((uint8_t)1));
        goto gm_fdone;
    }
    uint64_t t49 = gm_l3;
    if (!((uint64_t)(t49) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src6d57grm686e3, 138, 19);
    uint32_t t50 = (uint32_t)t49;
    gm_t9805qtonbsag t51;
    GM_ST(uint8_t, (uint8_t *)&t51 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t51 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t51), t50);
    ((uint8_t *)&t51)[4] = 1;
    uint64_t t52 = gm_l2;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 20, 0);
    GM_ST(gm_t9805qtonbsag, ((uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 0), t51);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 8), t52);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tmnrj1ud20adj *)gm_out) + 16), ((uint8_t)0));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tmnrj1ud20adj gm_f_number_at_esf7qkk_c(gm_b16_8 a0, uint64_t a1) { gm_tmnrj1ud20adj gm_r; gm_f_number_at_esf7qkk(&gm_r, a0, a1); return gm_r; }
__attribute__((aligned(4))) void gm_f_numbered_error_07hll20(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_numbered_error_07hll20 F;
    uint64_t gm_l1; /* m */
    gm_b16_8 gm_l2; /* given */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* ix */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* k */
    uint8_t gm_l9; /* used */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* ix */
    GM_STACK_CHECK(&F, 618u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    gm_b16_8 gm_l13;
    uint64_t t17 = gm_l1;
    uint8_t t18 = ((t17 == ((uint64_t)0ULL)));
    if (t18) {
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sp920qd66qq8t));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(19));
        gm_l2 = t19;
    } else {
        uint64_t t20 = gm_l1;
        uint8_t t21 = ((t20 == ((uint64_t)1ULL)));
        if (t21) {
            gm_b16_8 t22;
            GM_ST(void *, (uint8_t *)&t22, (void *)(gm_s378kfmdl5enf));
            GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(16));
            gm_l13 = t22;
        } else {
            uint64_t t23 = gm_l1;
            gm_t4ce0jd3tdro4 t24;
            GM_ST(uint64_t, ((uint8_t *)&t24 + 0), t23);
            gm_b16_8 t25 = gm_f_format_h02tha7((void *)NULL, cx, NULL, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
            gm_l13 = t26;
        }
        gm_b16_8 t27 = gm_l13;
        gm_l2 = t27;
    }
    gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 32));
    gm_l3 = t28;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t29 = gm_l4;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb1;
            }
            {
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t34 = gm_l4;
                {
                    {
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)t32) + (uintptr_t)t34 * 8));
                        gm_l5 = t35;
                        uint64_t t36 = gm_l5;
                        uint64_t t37 = gm_l1;
                        uint8_t t38 = (t36 >= t37);
                        if (t38) {
                            uint64_t t39 = gm_l5;
                            gm_b16_8 t40 = gm_l2;
                            gm_tf1bjg81u0glv t41;
                            GM_ST(uint64_t, ((uint8_t *)&t41 + 0), t39);
                            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 8), t40);
                            gm_b16_8 t42 = gm_f_format_ksi8bsm((void *)NULL, cx, NULL, &t41);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t43);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 350, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t44 = gm_l4;
            uint64_t t45 = (uint64_t)((uint64_t)t44 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t45;
        }
    }
gm_lb1:;
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t46 = gm_l1;
    gm_l6 = t46;
    {
        for (;;) {
            uint64_t t47 = gm_l7;
            uint64_t t48 = gm_l6;
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t50 = gm_l7;
                        gm_l8 = t50;
                        gm_l9 = ((uint8_t)0);
                        gm_b16_8 t51 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 32));
                        gm_l10 = t51;
                        gm_l11 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t52 = gm_l11;
                                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint8_t t54 = (t52 < t53);
                                if (!t54) {
                                    goto gm_lb11;
                                }
                                {
                                    void * t55 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                    uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                    uint64_t t57 = gm_l11;
                                    {
                                        {
                                            uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)t55) + (uintptr_t)t57 * 8));
                                            gm_l12 = t58;
                                            uint64_t t59 = gm_l12;
                                            uint64_t t60 = gm_l8;
                                            uint8_t t61 = ((t59 == t60));
                                            if (t61) {
                                                gm_l9 = ((uint8_t)1);
                                            }
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 355, 9);
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                uint64_t t62 = gm_l11;
                                uint64_t t63 = (uint64_t)((uint64_t)t62 + (uint64_t)((uint64_t)1ULL));
                                gm_l11 = t63;
                            }
                        }
gm_lb11:;
                        uint8_t t64 = gm_l9;
                        uint8_t t65 = (uint8_t)!t64;
                        if (t65) {
                            uint64_t t66 = gm_l8;
                            gm_t4ce0jd3tdro4 t67;
                            GM_ST(uint64_t, ((uint8_t *)&t67 + 0), t66);
                            gm_b16_8 t68 = gm_f_format_4duro1p((void *)NULL, cx, NULL, t67);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t69);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 353, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t70 = gm_l7;
            uint64_t t71 = (uint64_t)((uint64_t)t70 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t71;
        }
    }
gm_lb6:;
    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
__attribute__((aligned(4))) void gm_f_numbered_error_07hll20_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_numbered_error_07hll20 F;
    uint64_t gm_l1; /* m */
    gm_b16_8 gm_l2; /* given */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* ix */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* k */
    uint8_t gm_l9; /* used */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* ix */
    GM_STACK_CHECK(&F, 618u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    gm_b16_8 gm_l13;
    uint64_t t17 = gm_l1;
    uint8_t t18 = ((t17 == ((uint64_t)0ULL)));
    if (t18) {
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sp920qd66qq8t));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(19));
        gm_l2 = t19;
    } else {
        uint64_t t20 = gm_l1;
        uint8_t t21 = ((t20 == ((uint64_t)1ULL)));
        if (t21) {
            gm_b16_8 t22;
            GM_ST(void *, (uint8_t *)&t22, (void *)(gm_s378kfmdl5enf));
            GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(16));
            gm_l13 = t22;
        } else {
            uint64_t t23 = gm_l1;
            gm_t4ce0jd3tdro4 t24;
            GM_ST(uint64_t, ((uint8_t *)&t24 + 0), t23);
            gm_b16_8 t25 = gm_f_format_h02tha7_sso7d0d((void *)NULL, cx, NULL, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
            gm_l13 = t26;
        }
        gm_b16_8 t27 = gm_l13;
        gm_l2 = t27;
    }
    gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 32));
    gm_l3 = t28;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t29 = gm_l4;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb1;
            }
            {
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t34 = gm_l4;
                {
                    {
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)t32) + (uintptr_t)t34 * 8));
                        gm_l5 = t35;
                        uint64_t t36 = gm_l5;
                        uint64_t t37 = gm_l1;
                        uint8_t t38 = (t36 >= t37);
                        if (t38) {
                            uint64_t t39 = gm_l5;
                            gm_b16_8 t40 = gm_l2;
                            gm_tf1bjg81u0glv t41;
                            GM_ST(uint64_t, ((uint8_t *)&t41 + 0), t39);
                            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 8), t40);
                            gm_b16_8 t42 = gm_f_format_ksi8bsm_sso7d0d((void *)NULL, cx, NULL, &t41);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t43);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 350, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t44 = gm_l4;
            uint64_t t45 = (uint64_t)((uint64_t)t44 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t45;
        }
    }
gm_lb1:;
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t46 = gm_l1;
    gm_l6 = t46;
    {
        for (;;) {
            uint64_t t47 = gm_l7;
            uint64_t t48 = gm_l6;
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t50 = gm_l7;
                        gm_l8 = t50;
                        gm_l9 = ((uint8_t)0);
                        gm_b16_8 t51 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 32));
                        gm_l10 = t51;
                        gm_l11 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t52 = gm_l11;
                                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint8_t t54 = (t52 < t53);
                                if (!t54) {
                                    goto gm_lb11;
                                }
                                {
                                    void * t55 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                    uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                    uint64_t t57 = gm_l11;
                                    {
                                        {
                                            uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)t55) + (uintptr_t)t57 * 8));
                                            gm_l12 = t58;
                                            uint64_t t59 = gm_l12;
                                            uint64_t t60 = gm_l8;
                                            uint8_t t61 = ((t59 == t60));
                                            if (t61) {
                                                gm_l9 = ((uint8_t)1);
                                            }
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 355, 9);
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                uint64_t t62 = gm_l11;
                                uint64_t t63 = (uint64_t)((uint64_t)t62 + (uint64_t)((uint64_t)1ULL));
                                gm_l11 = t63;
                            }
                        }
gm_lb11:;
                        uint8_t t64 = gm_l9;
                        uint8_t t65 = (uint8_t)!t64;
                        if (t65) {
                            uint64_t t66 = gm_l8;
                            gm_t4ce0jd3tdro4 t67;
                            GM_ST(uint64_t, ((uint8_t *)&t67 + 0), t66);
                            gm_b16_8 t68 = gm_f_format_4duro1p_sso7d0d((void *)NULL, cx, NULL, t67);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t69);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 353, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t70 = gm_l7;
            uint64_t t71 = (uint64_t)((uint64_t)t70 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t71;
        }
    }
gm_lb6:;
    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
__attribute__((aligned(4))) void gm_f_parse_spec_iod83cp(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_spec_iod83cp F;
    gm_b16_8 gm_l0; /* s */
    gm_t7g88i52rrtm5 gm_l1; /* spec */
    uint64_t gm_l2; /* i */
    gm_taari1s0m51a7 gm_l3; /* second */
    gm_taari1s0m51a7 gm_l4; /* first */
    gm_t9qkh0rsooc8d gm_l5; /* a */
    gm_t9qkh0rsooc8d gm_l6; /* a */
    gm_tmnrj1ud20adj gm_l7; /* w */
    uint32_t gm_l8; /* v */
    gm_tmnrj1ud20adj gm_l9; /* p */
    uint32_t gm_l10; /* pv */
    uint8_t gm_l11; /* c */
    uint8_t gm_l12; /* based */
    GM_STACK_CHECK(&F, 976u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_tqs5p4n2tq19v gm_l16;
    gm_tqs5p4n2tq19v gm_l17;
    gm_tqs5p4n2tq19v gm_l18;
    gm_tqs5p4n2tq19v gm_l19;
    gm_tqs5p4n2tq19v gm_l20;
    gm_tqs5p4n2tq19v gm_l21;
    gm_t9qkh0rsooc8d gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    {
        gm_f_default_spec_9ntjq2s((void *)&gm_l1);
        gm_l2 = ((uint64_t)0ULL);
        gm_taari1s0m51a7 t28;
        memset(&t28, 0, sizeof t28);
        gm_l3 = t28;
        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t30 = (t29 >= ((uint64_t)2ULL));
        if (t30) {
            void * t31 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t32, gm_src6d57grm686e3, 147, 39);
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t31) + (uintptr_t)((uint64_t)1ULL) * 1));
            gm_taari1s0m51a7 t34 = gm_f_align_of_mks0ipd(t33);
            gm_l3 = t34;
        }
        gm_taari1s0m51a7 t35;
        memset(&t35, 0, sizeof t35);
        gm_l4 = t35;
        uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t37 = (t36 >= ((uint64_t)1ULL));
        if (t37) {
            void * t38 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t39, gm_src6d57grm686e3, 149, 38);
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t38) + (uintptr_t)((uint64_t)0ULL) * 1));
            gm_taari1s0m51a7 t41 = gm_f_align_of_mks0ipd(t40);
            gm_l4 = t41;
        }
        {
            {
                uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l3))[1] != 0);
                if (!t42) {
                    goto gm_lb2;
                }
                gm_t9qkh0rsooc8d t43 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l3));
                gm_l5 = t43;
                void * t44 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t45, gm_src6d57grm686e3, 151, 12);
                uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)t44) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t47 = ((t46 == ((uint8_t)123ULL)));
                if (t47) {
                    gm_l15 = ((uint8_t)1);
                } else {
                    void * t48 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t49, gm_src6d57grm686e3, 151, 27);
                    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t48) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t51 = (t50 >= ((uint8_t)128ULL));
                    gm_l15 = t51;
                }
                uint8_t t52 = gm_l15;
                if (t52) {
                    gm_l14 = ((uint8_t)1);
                } else {
                    void * t53 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t54, gm_src6d57grm686e3, 151, 42);
                    uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)t53) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t56 = (t55 < ((uint8_t)32ULL));
                    gm_l14 = t56;
                }
                uint8_t t57 = gm_l14;
                if (t57) {
                    gm_l13 = ((uint8_t)1);
                } else {
                    void * t58 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t59, gm_src6d57grm686e3, 151, 55);
                    uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)t58) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t61 = ((t60 == ((uint8_t)127ULL)));
                    gm_l13 = t61;
                }
                uint8_t t62 = gm_l13;
                if (t62) {
                    gm_b16_8 t63;
                    GM_ST(void *, (uint8_t *)&t63, (void *)(gm_sc4vvo9i5cgel));
                    GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(85));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t63);
                    goto gm_fdone;
                }
                void * t64 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t65, gm_src6d57grm686e3, 154, 21);
                uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)t64) + (uintptr_t)((uint64_t)0ULL) * 1));
                GM_ST(uint8_t, ((uint8_t *)&gm_l1), t66);
                gm_t9qkh0rsooc8d t67 = gm_l5;
                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1), t67);
                gm_l2 = ((uint64_t)2ULL);
                goto gm_lb1;
            }
gm_lb2:;
            {
                {
                    uint8_t t68 = (uint8_t)((((uint8_t *)&gm_l4))[1] != 0);
                    if (!t68) {
                        goto gm_lb4;
                    }
                    gm_t9qkh0rsooc8d t69 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l4));
                    gm_l6 = t69;
                    gm_t9qkh0rsooc8d t70 = gm_l6;
                    GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1), t70);
                    gm_l2 = ((uint64_t)1ULL);
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
        }
gm_lb1:;
    }
    {
        void * t71 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t73 = gm_l2;
        uint8_t t74 = (t73 < t72);
        if (t74) {
            uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)t71) + (uintptr_t)t73 * 1));
            gm_tqs5p4n2tq19v t76;
            GM_ST(uint8_t, ((uint8_t *)&t76), t75);
            ((uint8_t *)&t76)[1] = 1;
            gm_l16 = t76;
        } else {
            gm_tqs5p4n2tq19v t77;
            memset(&t77, 0, sizeof t77);
            gm_l16 = t77;
        }
        gm_tqs5p4n2tq19v t78 = gm_l16;
        gm_tqs5p4n2tq19v t79;
        GM_ST(uint8_t, ((uint8_t *)&t79), ((uint8_t)43ULL));
        ((uint8_t *)&t79)[1] = 1;
        uint8_t t80 = (gm_eqb44cb3cf1n(((uint8_t *)&t78), ((uint8_t *)&t79)));
        if (t80) {
            GM_ST(uint8_t, (((uint8_t *)&gm_l1) + 2), ((uint8_t)1));
            uint64_t t81 = gm_l2;
            uint64_t r82; bool o83 = __builtin_add_overflow(t81, ((uint64_t)1ULL), &r82);
            if (o83) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 163, 9);
            uint64_t t84 = r82;
            gm_l2 = t84;
        }
        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t87 = gm_l2;
        uint8_t t88 = (t87 < t86);
        if (t88) {
            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)t85) + (uintptr_t)t87 * 1));
            gm_tqs5p4n2tq19v t90;
            GM_ST(uint8_t, ((uint8_t *)&t90), t89);
            ((uint8_t *)&t90)[1] = 1;
            gm_l17 = t90;
        } else {
            gm_tqs5p4n2tq19v t91;
            memset(&t91, 0, sizeof t91);
            gm_l17 = t91;
        }
        gm_tqs5p4n2tq19v t92 = gm_l17;
        gm_tqs5p4n2tq19v t93;
        GM_ST(uint8_t, ((uint8_t *)&t93), ((uint8_t)35ULL));
        ((uint8_t *)&t93)[1] = 1;
        uint8_t t94 = (gm_eqb44cb3cf1n(((uint8_t *)&t92), ((uint8_t *)&t93)));
        if (t94) {
            GM_ST(uint8_t, (((uint8_t *)&gm_l1) + 3), ((uint8_t)1));
            uint64_t t95 = gm_l2;
            uint64_t r96; bool o97 = __builtin_add_overflow(t95, ((uint64_t)1ULL), &r96);
            if (o97) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 167, 9);
            uint64_t t98 = r96;
            gm_l2 = t98;
        }
        void * t99 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t101 = gm_l2;
        uint8_t t102 = (t101 < t100);
        if (t102) {
            uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)t99) + (uintptr_t)t101 * 1));
            gm_tqs5p4n2tq19v t104;
            GM_ST(uint8_t, ((uint8_t *)&t104), t103);
            ((uint8_t *)&t104)[1] = 1;
            gm_l18 = t104;
        } else {
            gm_tqs5p4n2tq19v t105;
            memset(&t105, 0, sizeof t105);
            gm_l18 = t105;
        }
        gm_tqs5p4n2tq19v t106 = gm_l18;
        gm_tqs5p4n2tq19v t107;
        GM_ST(uint8_t, ((uint8_t *)&t107), ((uint8_t)48ULL));
        ((uint8_t *)&t107)[1] = 1;
        uint8_t t108 = (gm_eqb44cb3cf1n(((uint8_t *)&t106), ((uint8_t *)&t107)));
        if (t108) {
            GM_ST(uint8_t, (((uint8_t *)&gm_l1) + 4), ((uint8_t)1));
            uint64_t t109 = gm_l2;
            uint64_t r110; bool o111 = __builtin_add_overflow(t109, ((uint64_t)1ULL), &r110);
            if (o111) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 171, 9);
            uint64_t t112 = r110;
            gm_l2 = t112;
        }
        gm_b16_8 t113 = gm_l0;
        uint64_t t114 = gm_l2;
        gm_f_number_at_esf7qkk((void *)&gm_l7, t113, t114);
        uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 16));
        if (t115) {
            gm_b16_8 t116;
            GM_ST(void *, (uint8_t *)&t116, (void *)(gm_sutmkmalrac6l));
            GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(44));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t116);
            goto gm_fdone;
        }
        {
            {
                uint8_t t117 = (uint8_t)((((uint8_t *)&gm_l7))[4] != 0);
                if (!t117) {
                    goto gm_lb6;
                }
                uint32_t t118 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
                gm_l8 = t118;
                uint32_t t119 = gm_l8;
                GM_ST(uint32_t, (((uint8_t *)&gm_l1) + 8), t119);
                goto gm_lb5;
            }
gm_lb6:;
        }
gm_lb5:;
    }
    {
        uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
        gm_l2 = t120;
        void * t121 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t123 = gm_l2;
        uint8_t t124 = (t123 < t122);
        if (t124) {
            uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)t121) + (uintptr_t)t123 * 1));
            gm_tqs5p4n2tq19v t126;
            GM_ST(uint8_t, ((uint8_t *)&t126), t125);
            ((uint8_t *)&t126)[1] = 1;
            gm_l19 = t126;
        } else {
            gm_tqs5p4n2tq19v t127;
            memset(&t127, 0, sizeof t127);
            gm_l19 = t127;
        }
        gm_tqs5p4n2tq19v t128 = gm_l19;
        gm_tqs5p4n2tq19v t129;
        GM_ST(uint8_t, ((uint8_t *)&t129), ((uint8_t)46ULL));
        ((uint8_t *)&t129)[1] = 1;
        uint8_t t130 = (gm_eqb44cb3cf1n(((uint8_t *)&t128), ((uint8_t *)&t129)));
        if (t130) {
            uint64_t t131 = gm_l2;
            uint64_t r132; bool o133 = __builtin_add_overflow(t131, ((uint64_t)1ULL), &r132);
            if (o133) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 178, 9);
            uint64_t t134 = r132;
            gm_l2 = t134;
            gm_b16_8 t135 = gm_l0;
            uint64_t t136 = gm_l2;
            gm_f_number_at_esf7qkk((void *)&gm_l9, t135, t136);
            uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 16));
            if (t137) {
                gm_b16_8 t138;
                GM_ST(void *, (uint8_t *)&t138, (void *)(gm_sutmkmalrac6l));
                GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(44));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t138);
                goto gm_fdone;
            }
            uint8_t t139 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
            if (t139) {
                uint32_t t140 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                gm_l10 = t140;
            } else {
                gm_b16_8 t141;
                GM_ST(void *, (uint8_t *)&t141, (void *)(gm_sm35km518bh68));
                GM_ST(uintptr_t, (uint8_t *)&t141 + 8, (uintptr_t)(51));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t141);
                goto gm_fdone;
            }
            uint32_t t142 = gm_l10;
            gm_t9805qtonbsag t143;
            GM_ST(uint8_t, (uint8_t *)&t143 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t143 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t143), t142);
            ((uint8_t *)&t143)[4] = 1;
            GM_ST(gm_t9805qtonbsag, (((uint8_t *)&gm_l1) + 12), t143);
            uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            gm_l2 = t144;
        }
        {
            {
                void * t145 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t147 = gm_l2;
                uint8_t t148 = (t147 < t146);
                if (t148) {
                    uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)t145) + (uintptr_t)t147 * 1));
                    gm_tqs5p4n2tq19v t150;
                    GM_ST(uint8_t, ((uint8_t *)&t150), t149);
                    ((uint8_t *)&t150)[1] = 1;
                    gm_l20 = t150;
                } else {
                    gm_tqs5p4n2tq19v t151;
                    memset(&t151, 0, sizeof t151);
                    gm_l20 = t151;
                }
                gm_tqs5p4n2tq19v t152 = gm_l20;
                gm_l21 = t152;
                uint8_t t153 = (uint8_t)((((uint8_t *)&gm_l21))[1] != 0);
                if (!t153) {
                    goto gm_lb8;
                }
                uint8_t t154 = GM_LD(uint8_t, ((uint8_t *)&gm_l21));
                gm_l11 = t154;
                {
                    {
                        uint8_t t155 = gm_l11;
                        uint8_t t156 = ((t155 == ((uint8_t)100ULL)));
                        if (!t156) {
                            goto gm_lb10;
                        }
                        gm_t9qkh0rsooc8d t157;
                        GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)7ULL));
                        gm_l22 = t157;
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        uint8_t t158 = gm_l11;
                        uint8_t t159 = ((t158 == ((uint8_t)120ULL)));
                        if (!t159) {
                            goto gm_lb11;
                        }
                        gm_t9qkh0rsooc8d t160;
                        GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)1ULL));
                        gm_l22 = t160;
                        goto gm_lb9;
                    }
gm_lb11:;
                    {
                        uint8_t t161 = gm_l11;
                        uint8_t t162 = ((t161 == ((uint8_t)88ULL)));
                        if (!t162) {
                            goto gm_lb12;
                        }
                        gm_t9qkh0rsooc8d t163;
                        GM_ST(uint8_t, ((uint8_t *)&t163 + 0), ((uint8_t)2ULL));
                        gm_l22 = t163;
                        goto gm_lb9;
                    }
gm_lb12:;
                    {
                        uint8_t t164 = gm_l11;
                        uint8_t t165 = ((t164 == ((uint8_t)111ULL)));
                        if (!t165) {
                            goto gm_lb13;
                        }
                        gm_t9qkh0rsooc8d t166;
                        GM_ST(uint8_t, ((uint8_t *)&t166 + 0), ((uint8_t)3ULL));
                        gm_l22 = t166;
                        goto gm_lb9;
                    }
gm_lb13:;
                    {
                        uint8_t t167 = gm_l11;
                        uint8_t t168 = ((t167 == ((uint8_t)98ULL)));
                        if (!t168) {
                            goto gm_lb14;
                        }
                        gm_t9qkh0rsooc8d t169;
                        GM_ST(uint8_t, ((uint8_t *)&t169 + 0), ((uint8_t)4ULL));
                        gm_l22 = t169;
                        goto gm_lb9;
                    }
gm_lb14:;
                    {
                        uint8_t t170 = gm_l11;
                        uint8_t t171 = ((t170 == ((uint8_t)101ULL)));
                        if (!t171) {
                            goto gm_lb15;
                        }
                        gm_t9qkh0rsooc8d t172;
                        GM_ST(uint8_t, ((uint8_t *)&t172 + 0), ((uint8_t)5ULL));
                        gm_l22 = t172;
                        goto gm_lb9;
                    }
gm_lb15:;
                    {
                        uint8_t t173 = gm_l11;
                        uint8_t t174 = ((t173 == ((uint8_t)113ULL)));
                        if (!t174) {
                            goto gm_lb16;
                        }
                        gm_t9qkh0rsooc8d t175;
                        GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)6ULL));
                        gm_l22 = t175;
                        goto gm_lb9;
                    }
gm_lb16:;
                    {
                        gm_b16_8 t176 = gm_l0;
                        gm_tnpifv20irnph t177;
                        GM_ST(gm_b16_8, ((uint8_t *)&t177 + 0), t176);
                        gm_b16_8 t178 = gm_f_format_oq31u8d((void *)NULL, cx, NULL, t177);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t179 = GM_LD(gm_b16_8, ((uint8_t *)&t178));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t179);
                        goto gm_fdone;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 186, 21);
                }
gm_lb9:;
                gm_t9qkh0rsooc8d t180 = gm_l22;
                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 20), t180);
                uint64_t t181 = gm_l2;
                uint64_t r182; bool o183 = __builtin_add_overflow(t181, ((uint64_t)1ULL), &r182);
                if (o183) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 196, 9);
                uint64_t t184 = r182;
                gm_l2 = t184;
                goto gm_lb7;
            }
gm_lb8:;
        }
gm_lb7:;
    }
    {
        uint64_t t185 = gm_l2;
        uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t187 = (!(t185 == t186));
        if (t187) {
            gm_b16_8 t188 = gm_l0;
            gm_tnpifv20irnph t189;
            GM_ST(gm_b16_8, ((uint8_t *)&t189 + 0), t188);
            gm_b16_8 t190 = gm_f_format_f2fgi8v((void *)NULL, cx, NULL, t189);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t191);
            goto gm_fdone;
        }
        {
            {
                uint8_t t192 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 4));
                if (!t192) {
                    goto gm_lb19;
                }
                gm_t9qkh0rsooc8d t193 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&t193) + 0));
                uint8_t t195 = (uint8_t)(!(t194 == ((uint8_t)0ULL)));
                if (!t195) {
                    goto gm_lb19;
                }
                gm_b16_8 t196;
                GM_ST(void *, (uint8_t *)&t196, (void *)(gm_sjil3d717dq6h));
                GM_ST(uintptr_t, (uint8_t *)&t196 + 8, (uintptr_t)(62));
                gm_t9qkh0rsooc8d t197;
                GM_ST(uint8_t, ((uint8_t *)&t197 + 0), ((uint8_t)0ULL));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t196);
                goto gm_fdone;
            }
gm_lb19:;
        }
gm_lb18:;
        gm_t9qkh0rsooc8d t198 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 20));
        uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&t198) + 0));
        uint8_t t200 = (uint8_t)((t199 == ((uint8_t)1ULL)));
        gm_t9qkh0rsooc8d t201;
        GM_ST(uint8_t, ((uint8_t *)&t201 + 0), ((uint8_t)1ULL));
        if (t200) {
            gm_l25 = ((uint8_t)1);
        } else {
            gm_t9qkh0rsooc8d t202 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 20));
            uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)&t202) + 0));
            uint8_t t204 = (uint8_t)((t203 == ((uint8_t)2ULL)));
            gm_t9qkh0rsooc8d t205;
            GM_ST(uint8_t, ((uint8_t *)&t205 + 0), ((uint8_t)2ULL));
            gm_l25 = t204;
        }
        uint8_t t206 = gm_l25;
        if (t206) {
            gm_l24 = ((uint8_t)1);
        } else {
            gm_t9qkh0rsooc8d t207 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 20));
            uint8_t t208 = GM_LD(uint8_t, (((uint8_t *)&t207) + 0));
            uint8_t t209 = (uint8_t)((t208 == ((uint8_t)3ULL)));
            gm_t9qkh0rsooc8d t210;
            GM_ST(uint8_t, ((uint8_t *)&t210 + 0), ((uint8_t)3ULL));
            gm_l24 = t209;
        }
        uint8_t t211 = gm_l24;
        if (t211) {
            gm_l23 = ((uint8_t)1);
        } else {
            gm_t9qkh0rsooc8d t212 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 20));
            uint8_t t213 = GM_LD(uint8_t, (((uint8_t *)&t212) + 0));
            uint8_t t214 = (uint8_t)((t213 == ((uint8_t)4ULL)));
            gm_t9qkh0rsooc8d t215;
            GM_ST(uint8_t, ((uint8_t *)&t215 + 0), ((uint8_t)4ULL));
            gm_l23 = t214;
        }
        uint8_t t216 = gm_l23;
        gm_l12 = t216;
        {
            {
                uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 3));
                if (!t217) {
                    goto gm_lb21;
                }
                uint8_t t218 = gm_l12;
                uint8_t t219 = (uint8_t)!t218;
                if (!t219) {
                    goto gm_lb21;
                }
                gm_b16_8 t220;
                GM_ST(void *, (uint8_t *)&t220, (void *)(gm_s8f0u3tjempi4));
                GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(52));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t220);
                goto gm_fdone;
            }
gm_lb21:;
        }
gm_lb20:;
        {
            {
                {
                    {
                        uint8_t t221 = (uint8_t)(((((uint8_t *)&gm_l1) + 12))[4] != 0);
                        if (t221) {
                            goto gm_lb25;
                        }
                        gm_l26 = ((uint8_t)0);
                        goto gm_lb24;
                    }
gm_lb25:;
                    {
                        gm_l26 = ((uint8_t)1);
                        goto gm_lb24;
                    }
gm_lb26:;
                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 206, 8);
                }
gm_lb24:;
                uint8_t t222 = gm_l26;
                if (!t222) {
                    goto gm_lb23;
                }
                gm_t9qkh0rsooc8d t223 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 20));
                uint8_t t224 = GM_LD(uint8_t, (((uint8_t *)&t223) + 0));
                uint8_t t225 = (uint8_t)(!(t224 == ((uint8_t)0ULL)));
                if (!t225) {
                    goto gm_lb23;
                }
                gm_t9qkh0rsooc8d t226 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 20));
                uint8_t t227 = GM_LD(uint8_t, (((uint8_t *)&t226) + 0));
                uint8_t t228 = (uint8_t)(!(t227 == ((uint8_t)5ULL)));
                if (!t228) {
                    goto gm_lb23;
                }
                gm_b16_8 t229;
                GM_ST(void *, (uint8_t *)&t229, (void *)(gm_sfu0in59pituf));
                GM_ST(uintptr_t, (uint8_t *)&t229 + 8, (uintptr_t)(61));
                gm_t9qkh0rsooc8d t230;
                GM_ST(uint8_t, ((uint8_t *)&t230 + 0), ((uint8_t)0ULL));
                gm_t9qkh0rsooc8d t231;
                GM_ST(uint8_t, ((uint8_t *)&t231 + 0), ((uint8_t)5ULL));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t229);
                goto gm_fdone;
            }
gm_lb23:;
        }
gm_lb22:;
    }
    {
        gm_t7g88i52rrtm5 t232 = GM_LD(gm_t7g88i52rrtm5, ((uint8_t *)&gm_l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(gm_t7g88i52rrtm5, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t232);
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
__attribute__((aligned(4))) void gm_f_parse_spec_iod83cp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_spec_iod83cp F;
    gm_b16_8 gm_l0; /* s */
    gm_t7g88i52rrtm5 gm_l1; /* spec */
    uint64_t gm_l2; /* i */
    gm_taari1s0m51a7 gm_l3; /* second */
    gm_taari1s0m51a7 gm_l4; /* first */
    gm_t9qkh0rsooc8d gm_l5; /* a */
    gm_t9qkh0rsooc8d gm_l6; /* a */
    gm_tmnrj1ud20adj gm_l7; /* w */
    uint32_t gm_l8; /* v */
    gm_tmnrj1ud20adj gm_l9; /* p */
    uint32_t gm_l10; /* pv */
    uint8_t gm_l11; /* c */
    uint8_t gm_l12; /* based */
    GM_STACK_CHECK(&F, 976u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_tqs5p4n2tq19v gm_l16;
    gm_tqs5p4n2tq19v gm_l17;
    gm_tqs5p4n2tq19v gm_l18;
    gm_tqs5p4n2tq19v gm_l19;
    gm_tqs5p4n2tq19v gm_l20;
    gm_tqs5p4n2tq19v gm_l21;
    gm_t9qkh0rsooc8d gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    {
        gm_f_default_spec_9ntjq2s((void *)&gm_l1);
        gm_l2 = ((uint64_t)0ULL);
        gm_taari1s0m51a7 t28;
        memset(&t28, 0, sizeof t28);
        gm_l3 = t28;
        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t30 = (t29 >= ((uint64_t)2ULL));
        if (t30) {
            void * t31 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t32, gm_src6d57grm686e3, 147, 39);
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t31) + (uintptr_t)((uint64_t)1ULL) * 1));
            gm_taari1s0m51a7 t34 = gm_f_align_of_mks0ipd(t33);
            gm_l3 = t34;
        }
        gm_taari1s0m51a7 t35;
        memset(&t35, 0, sizeof t35);
        gm_l4 = t35;
        uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t37 = (t36 >= ((uint64_t)1ULL));
        if (t37) {
            void * t38 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t39, gm_src6d57grm686e3, 149, 38);
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t38) + (uintptr_t)((uint64_t)0ULL) * 1));
            gm_taari1s0m51a7 t41 = gm_f_align_of_mks0ipd(t40);
            gm_l4 = t41;
        }
        {
            {
                uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l3))[1] != 0);
                if (!t42) {
                    goto gm_lb2;
                }
                gm_t9qkh0rsooc8d t43 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l3));
                gm_l5 = t43;
                void * t44 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t45, gm_src6d57grm686e3, 151, 12);
                uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)t44) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t47 = ((t46 == ((uint8_t)123ULL)));
                if (t47) {
                    gm_l15 = ((uint8_t)1);
                } else {
                    void * t48 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t49, gm_src6d57grm686e3, 151, 27);
                    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t48) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t51 = (t50 >= ((uint8_t)128ULL));
                    gm_l15 = t51;
                }
                uint8_t t52 = gm_l15;
                if (t52) {
                    gm_l14 = ((uint8_t)1);
                } else {
                    void * t53 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t54, gm_src6d57grm686e3, 151, 42);
                    uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)t53) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t56 = (t55 < ((uint8_t)32ULL));
                    gm_l14 = t56;
                }
                uint8_t t57 = gm_l14;
                if (t57) {
                    gm_l13 = ((uint8_t)1);
                } else {
                    void * t58 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t59, gm_src6d57grm686e3, 151, 55);
                    uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)t58) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t61 = ((t60 == ((uint8_t)127ULL)));
                    gm_l13 = t61;
                }
                uint8_t t62 = gm_l13;
                if (t62) {
                    gm_b16_8 t63;
                    GM_ST(void *, (uint8_t *)&t63, (void *)(gm_sc4vvo9i5cgel));
                    GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(85));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t63);
                    goto gm_fdone;
                }
                void * t64 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t65, gm_src6d57grm686e3, 154, 21);
                uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)t64) + (uintptr_t)((uint64_t)0ULL) * 1));
                GM_ST(uint8_t, ((uint8_t *)&gm_l1), t66);
                gm_t9qkh0rsooc8d t67 = gm_l5;
                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1), t67);
                gm_l2 = ((uint64_t)2ULL);
                goto gm_lb1;
            }
gm_lb2:;
            {
                {
                    uint8_t t68 = (uint8_t)((((uint8_t *)&gm_l4))[1] != 0);
                    if (!t68) {
                        goto gm_lb4;
                    }
                    gm_t9qkh0rsooc8d t69 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l4));
                    gm_l6 = t69;
                    gm_t9qkh0rsooc8d t70 = gm_l6;
                    GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1), t70);
                    gm_l2 = ((uint64_t)1ULL);
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
        }
gm_lb1:;
    }
    {
        void * t71 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t73 = gm_l2;
        uint8_t t74 = (t73 < t72);
        if (t74) {
            uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)t71) + (uintptr_t)t73 * 1));
            gm_tqs5p4n2tq19v t76;
            GM_ST(uint8_t, ((uint8_t *)&t76), t75);
            ((uint8_t *)&t76)[1] = 1;
            gm_l16 = t76;
        } else {
            gm_tqs5p4n2tq19v t77;
            memset(&t77, 0, sizeof t77);
            gm_l16 = t77;
        }
        gm_tqs5p4n2tq19v t78 = gm_l16;
        gm_tqs5p4n2tq19v t79;
        GM_ST(uint8_t, ((uint8_t *)&t79), ((uint8_t)43ULL));
        ((uint8_t *)&t79)[1] = 1;
        uint8_t t80 = (gm_eqb44cb3cf1n(((uint8_t *)&t78), ((uint8_t *)&t79)));
        if (t80) {
            GM_ST(uint8_t, (((uint8_t *)&gm_l1) + 2), ((uint8_t)1));
            uint64_t t81 = gm_l2;
            uint64_t r82; bool o83 = __builtin_add_overflow(t81, ((uint64_t)1ULL), &r82);
            if (o83) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 163, 9);
            uint64_t t84 = r82;
            gm_l2 = t84;
        }
        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t87 = gm_l2;
        uint8_t t88 = (t87 < t86);
        if (t88) {
            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)t85) + (uintptr_t)t87 * 1));
            gm_tqs5p4n2tq19v t90;
            GM_ST(uint8_t, ((uint8_t *)&t90), t89);
            ((uint8_t *)&t90)[1] = 1;
            gm_l17 = t90;
        } else {
            gm_tqs5p4n2tq19v t91;
            memset(&t91, 0, sizeof t91);
            gm_l17 = t91;
        }
        gm_tqs5p4n2tq19v t92 = gm_l17;
        gm_tqs5p4n2tq19v t93;
        GM_ST(uint8_t, ((uint8_t *)&t93), ((uint8_t)35ULL));
        ((uint8_t *)&t93)[1] = 1;
        uint8_t t94 = (gm_eqb44cb3cf1n(((uint8_t *)&t92), ((uint8_t *)&t93)));
        if (t94) {
            GM_ST(uint8_t, (((uint8_t *)&gm_l1) + 3), ((uint8_t)1));
            uint64_t t95 = gm_l2;
            uint64_t r96; bool o97 = __builtin_add_overflow(t95, ((uint64_t)1ULL), &r96);
            if (o97) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 167, 9);
            uint64_t t98 = r96;
            gm_l2 = t98;
        }
        void * t99 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t101 = gm_l2;
        uint8_t t102 = (t101 < t100);
        if (t102) {
            uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)t99) + (uintptr_t)t101 * 1));
            gm_tqs5p4n2tq19v t104;
            GM_ST(uint8_t, ((uint8_t *)&t104), t103);
            ((uint8_t *)&t104)[1] = 1;
            gm_l18 = t104;
        } else {
            gm_tqs5p4n2tq19v t105;
            memset(&t105, 0, sizeof t105);
            gm_l18 = t105;
        }
        gm_tqs5p4n2tq19v t106 = gm_l18;
        gm_tqs5p4n2tq19v t107;
        GM_ST(uint8_t, ((uint8_t *)&t107), ((uint8_t)48ULL));
        ((uint8_t *)&t107)[1] = 1;
        uint8_t t108 = (gm_eqb44cb3cf1n(((uint8_t *)&t106), ((uint8_t *)&t107)));
        if (t108) {
            GM_ST(uint8_t, (((uint8_t *)&gm_l1) + 4), ((uint8_t)1));
            uint64_t t109 = gm_l2;
            uint64_t r110; bool o111 = __builtin_add_overflow(t109, ((uint64_t)1ULL), &r110);
            if (o111) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 171, 9);
            uint64_t t112 = r110;
            gm_l2 = t112;
        }
        gm_b16_8 t113 = gm_l0;
        uint64_t t114 = gm_l2;
        gm_f_number_at_esf7qkk((void *)&gm_l7, t113, t114);
        uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 16));
        if (t115) {
            gm_b16_8 t116;
            GM_ST(void *, (uint8_t *)&t116, (void *)(gm_sutmkmalrac6l));
            GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(44));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t116);
            goto gm_fdone;
        }
        {
            {
                uint8_t t117 = (uint8_t)((((uint8_t *)&gm_l7))[4] != 0);
                if (!t117) {
                    goto gm_lb6;
                }
                uint32_t t118 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
                gm_l8 = t118;
                uint32_t t119 = gm_l8;
                GM_ST(uint32_t, (((uint8_t *)&gm_l1) + 8), t119);
                goto gm_lb5;
            }
gm_lb6:;
        }
gm_lb5:;
    }
    {
        uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
        gm_l2 = t120;
        void * t121 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t123 = gm_l2;
        uint8_t t124 = (t123 < t122);
        if (t124) {
            uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)t121) + (uintptr_t)t123 * 1));
            gm_tqs5p4n2tq19v t126;
            GM_ST(uint8_t, ((uint8_t *)&t126), t125);
            ((uint8_t *)&t126)[1] = 1;
            gm_l19 = t126;
        } else {
            gm_tqs5p4n2tq19v t127;
            memset(&t127, 0, sizeof t127);
            gm_l19 = t127;
        }
        gm_tqs5p4n2tq19v t128 = gm_l19;
        gm_tqs5p4n2tq19v t129;
        GM_ST(uint8_t, ((uint8_t *)&t129), ((uint8_t)46ULL));
        ((uint8_t *)&t129)[1] = 1;
        uint8_t t130 = (gm_eqb44cb3cf1n(((uint8_t *)&t128), ((uint8_t *)&t129)));
        if (t130) {
            uint64_t t131 = gm_l2;
            uint64_t r132; bool o133 = __builtin_add_overflow(t131, ((uint64_t)1ULL), &r132);
            if (o133) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 178, 9);
            uint64_t t134 = r132;
            gm_l2 = t134;
            gm_b16_8 t135 = gm_l0;
            uint64_t t136 = gm_l2;
            gm_f_number_at_esf7qkk((void *)&gm_l9, t135, t136);
            uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 16));
            if (t137) {
                gm_b16_8 t138;
                GM_ST(void *, (uint8_t *)&t138, (void *)(gm_sutmkmalrac6l));
                GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(44));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t138);
                goto gm_fdone;
            }
            uint8_t t139 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
            if (t139) {
                uint32_t t140 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                gm_l10 = t140;
            } else {
                gm_b16_8 t141;
                GM_ST(void *, (uint8_t *)&t141, (void *)(gm_sm35km518bh68));
                GM_ST(uintptr_t, (uint8_t *)&t141 + 8, (uintptr_t)(51));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t141);
                goto gm_fdone;
            }
            uint32_t t142 = gm_l10;
            gm_t9805qtonbsag t143;
            GM_ST(uint8_t, (uint8_t *)&t143 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t143 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t143), t142);
            ((uint8_t *)&t143)[4] = 1;
            GM_ST(gm_t9805qtonbsag, (((uint8_t *)&gm_l1) + 12), t143);
            uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            gm_l2 = t144;
        }
        {
            {
                void * t145 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t147 = gm_l2;
                uint8_t t148 = (t147 < t146);
                if (t148) {
                    uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)t145) + (uintptr_t)t147 * 1));
                    gm_tqs5p4n2tq19v t150;
                    GM_ST(uint8_t, ((uint8_t *)&t150), t149);
                    ((uint8_t *)&t150)[1] = 1;
                    gm_l20 = t150;
                } else {
                    gm_tqs5p4n2tq19v t151;
                    memset(&t151, 0, sizeof t151);
                    gm_l20 = t151;
                }
                gm_tqs5p4n2tq19v t152 = gm_l20;
                gm_l21 = t152;
                uint8_t t153 = (uint8_t)((((uint8_t *)&gm_l21))[1] != 0);
                if (!t153) {
                    goto gm_lb8;
                }
                uint8_t t154 = GM_LD(uint8_t, ((uint8_t *)&gm_l21));
                gm_l11 = t154;
                {
                    {
                        uint8_t t155 = gm_l11;
                        uint8_t t156 = ((t155 == ((uint8_t)100ULL)));
                        if (!t156) {
                            goto gm_lb10;
                        }
                        gm_t9qkh0rsooc8d t157;
                        GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)7ULL));
                        gm_l22 = t157;
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        uint8_t t158 = gm_l11;
                        uint8_t t159 = ((t158 == ((uint8_t)120ULL)));
                        if (!t159) {
                            goto gm_lb11;
                        }
                        gm_t9qkh0rsooc8d t160;
                        GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)1ULL));
                        gm_l22 = t160;
                        goto gm_lb9;
                    }
gm_lb11:;
                    {
                        uint8_t t161 = gm_l11;
                        uint8_t t162 = ((t161 == ((uint8_t)88ULL)));
                        if (!t162) {
                            goto gm_lb12;
                        }
                        gm_t9qkh0rsooc8d t163;
                        GM_ST(uint8_t, ((uint8_t *)&t163 + 0), ((uint8_t)2ULL));
                        gm_l22 = t163;
                        goto gm_lb9;
                    }
gm_lb12:;
                    {
                        uint8_t t164 = gm_l11;
                        uint8_t t165 = ((t164 == ((uint8_t)111ULL)));
                        if (!t165) {
                            goto gm_lb13;
                        }
                        gm_t9qkh0rsooc8d t166;
                        GM_ST(uint8_t, ((uint8_t *)&t166 + 0), ((uint8_t)3ULL));
                        gm_l22 = t166;
                        goto gm_lb9;
                    }
gm_lb13:;
                    {
                        uint8_t t167 = gm_l11;
                        uint8_t t168 = ((t167 == ((uint8_t)98ULL)));
                        if (!t168) {
                            goto gm_lb14;
                        }
                        gm_t9qkh0rsooc8d t169;
                        GM_ST(uint8_t, ((uint8_t *)&t169 + 0), ((uint8_t)4ULL));
                        gm_l22 = t169;
                        goto gm_lb9;
                    }
gm_lb14:;
                    {
                        uint8_t t170 = gm_l11;
                        uint8_t t171 = ((t170 == ((uint8_t)101ULL)));
                        if (!t171) {
                            goto gm_lb15;
                        }
                        gm_t9qkh0rsooc8d t172;
                        GM_ST(uint8_t, ((uint8_t *)&t172 + 0), ((uint8_t)5ULL));
                        gm_l22 = t172;
                        goto gm_lb9;
                    }
gm_lb15:;
                    {
                        uint8_t t173 = gm_l11;
                        uint8_t t174 = ((t173 == ((uint8_t)113ULL)));
                        if (!t174) {
                            goto gm_lb16;
                        }
                        gm_t9qkh0rsooc8d t175;
                        GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)6ULL));
                        gm_l22 = t175;
                        goto gm_lb9;
                    }
gm_lb16:;
                    {
                        gm_b16_8 t176 = gm_l0;
                        gm_tnpifv20irnph t177;
                        GM_ST(gm_b16_8, ((uint8_t *)&t177 + 0), t176);
                        gm_b16_8 t178 = gm_f_format_oq31u8d_sso7d0d((void *)NULL, cx, NULL, t177);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t179 = GM_LD(gm_b16_8, ((uint8_t *)&t178));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t179);
                        goto gm_fdone;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 186, 21);
                }
gm_lb9:;
                gm_t9qkh0rsooc8d t180 = gm_l22;
                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 20), t180);
                uint64_t t181 = gm_l2;
                uint64_t r182; bool o183 = __builtin_add_overflow(t181, ((uint64_t)1ULL), &r182);
                if (o183) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 196, 9);
                uint64_t t184 = r182;
                gm_l2 = t184;
                goto gm_lb7;
            }
gm_lb8:;
        }
gm_lb7:;
    }
    {
        uint64_t t185 = gm_l2;
        uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t187 = (!(t185 == t186));
        if (t187) {
            gm_b16_8 t188 = gm_l0;
            gm_tnpifv20irnph t189;
            GM_ST(gm_b16_8, ((uint8_t *)&t189 + 0), t188);
            gm_b16_8 t190 = gm_f_format_f2fgi8v_sso7d0d((void *)NULL, cx, NULL, t189);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t191);
            goto gm_fdone;
        }
        {
            {
                uint8_t t192 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 4));
                if (!t192) {
                    goto gm_lb19;
                }
                gm_t9qkh0rsooc8d t193 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&t193) + 0));
                uint8_t t195 = (uint8_t)(!(t194 == ((uint8_t)0ULL)));
                if (!t195) {
                    goto gm_lb19;
                }
                gm_b16_8 t196;
                GM_ST(void *, (uint8_t *)&t196, (void *)(gm_sjil3d717dq6h));
                GM_ST(uintptr_t, (uint8_t *)&t196 + 8, (uintptr_t)(62));
                gm_t9qkh0rsooc8d t197;
                GM_ST(uint8_t, ((uint8_t *)&t197 + 0), ((uint8_t)0ULL));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t196);
                goto gm_fdone;
            }
gm_lb19:;
        }
gm_lb18:;
        gm_t9qkh0rsooc8d t198 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 20));
        uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&t198) + 0));
        uint8_t t200 = (uint8_t)((t199 == ((uint8_t)1ULL)));
        gm_t9qkh0rsooc8d t201;
        GM_ST(uint8_t, ((uint8_t *)&t201 + 0), ((uint8_t)1ULL));
        if (t200) {
            gm_l25 = ((uint8_t)1);
        } else {
            gm_t9qkh0rsooc8d t202 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 20));
            uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)&t202) + 0));
            uint8_t t204 = (uint8_t)((t203 == ((uint8_t)2ULL)));
            gm_t9qkh0rsooc8d t205;
            GM_ST(uint8_t, ((uint8_t *)&t205 + 0), ((uint8_t)2ULL));
            gm_l25 = t204;
        }
        uint8_t t206 = gm_l25;
        if (t206) {
            gm_l24 = ((uint8_t)1);
        } else {
            gm_t9qkh0rsooc8d t207 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 20));
            uint8_t t208 = GM_LD(uint8_t, (((uint8_t *)&t207) + 0));
            uint8_t t209 = (uint8_t)((t208 == ((uint8_t)3ULL)));
            gm_t9qkh0rsooc8d t210;
            GM_ST(uint8_t, ((uint8_t *)&t210 + 0), ((uint8_t)3ULL));
            gm_l24 = t209;
        }
        uint8_t t211 = gm_l24;
        if (t211) {
            gm_l23 = ((uint8_t)1);
        } else {
            gm_t9qkh0rsooc8d t212 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 20));
            uint8_t t213 = GM_LD(uint8_t, (((uint8_t *)&t212) + 0));
            uint8_t t214 = (uint8_t)((t213 == ((uint8_t)4ULL)));
            gm_t9qkh0rsooc8d t215;
            GM_ST(uint8_t, ((uint8_t *)&t215 + 0), ((uint8_t)4ULL));
            gm_l23 = t214;
        }
        uint8_t t216 = gm_l23;
        gm_l12 = t216;
        {
            {
                uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 3));
                if (!t217) {
                    goto gm_lb21;
                }
                uint8_t t218 = gm_l12;
                uint8_t t219 = (uint8_t)!t218;
                if (!t219) {
                    goto gm_lb21;
                }
                gm_b16_8 t220;
                GM_ST(void *, (uint8_t *)&t220, (void *)(gm_s8f0u3tjempi4));
                GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(52));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t220);
                goto gm_fdone;
            }
gm_lb21:;
        }
gm_lb20:;
        {
            {
                {
                    {
                        uint8_t t221 = (uint8_t)(((((uint8_t *)&gm_l1) + 12))[4] != 0);
                        if (t221) {
                            goto gm_lb25;
                        }
                        gm_l26 = ((uint8_t)0);
                        goto gm_lb24;
                    }
gm_lb25:;
                    {
                        gm_l26 = ((uint8_t)1);
                        goto gm_lb24;
                    }
gm_lb26:;
                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 206, 8);
                }
gm_lb24:;
                uint8_t t222 = gm_l26;
                if (!t222) {
                    goto gm_lb23;
                }
                gm_t9qkh0rsooc8d t223 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 20));
                uint8_t t224 = GM_LD(uint8_t, (((uint8_t *)&t223) + 0));
                uint8_t t225 = (uint8_t)(!(t224 == ((uint8_t)0ULL)));
                if (!t225) {
                    goto gm_lb23;
                }
                gm_t9qkh0rsooc8d t226 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 20));
                uint8_t t227 = GM_LD(uint8_t, (((uint8_t *)&t226) + 0));
                uint8_t t228 = (uint8_t)(!(t227 == ((uint8_t)5ULL)));
                if (!t228) {
                    goto gm_lb23;
                }
                gm_b16_8 t229;
                GM_ST(void *, (uint8_t *)&t229, (void *)(gm_sfu0in59pituf));
                GM_ST(uintptr_t, (uint8_t *)&t229 + 8, (uintptr_t)(61));
                gm_t9qkh0rsooc8d t230;
                GM_ST(uint8_t, ((uint8_t *)&t230 + 0), ((uint8_t)0ULL));
                gm_t9qkh0rsooc8d t231;
                GM_ST(uint8_t, ((uint8_t *)&t231 + 0), ((uint8_t)5ULL));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)1ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t229);
                goto gm_fdone;
            }
gm_lb23:;
        }
gm_lb22:;
    }
    {
        gm_t7g88i52rrtm5 t232 = GM_LD(gm_t7g88i52rrtm5, ((uint8_t *)&gm_l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(gm_t7g88i52rrtm5, ((uint8_t *)&(*(gm_tpu7cfmd3m0cd *)gm_out) + 8), t232);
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
__attribute__((aligned(4))) void gm_f_parse_template_rlpl2k8(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_template_rlpl2k8 F;
    gm_b16_8 gm_l0; /* t */
    uint64_t gm_l5; /* plain */
    uint64_t gm_l6; /* i */
    uint8_t gm_l7; /* c */
    gm_tqs5p4n2tq19v gm_l8; /* next */
    uint64_t gm_l9; /* j */
    gm_tf5srh4mp4b3i gm_l10; /* idx */
    uint8_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* start */
    uint64_t gm_l13; /* n */
    uint8_t gm_l14; /* <tmp> */
    gm_tf5srh4mp4b3i gm_l15; /* close */
    uint64_t gm_l16; /* k */
    uint64_t gm_l17; /* end */
    gm_tpu7cfmd3m0cd gm_l18; /* r */
    gm_t7g88i52rrtm5 gm_l19; /* sp */
    gm_b16_8 gm_l20; /* m */
    gm_t7g88i52rrtm5 gm_l21; /* spec */
    uint64_t gm_l22; /* v */
    GM_STACK_CHECK(&F, 2095u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    {
        gm_trqfvmjtt4sij t26;
        gm_f_list_epvducg((void *)&t26, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t26;
        gm_trqfvmjtt4sij t27;
        gm_f_list_qtk22f3((void *)&t27, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t27;
        gm_trqfvmjtt4sij t28;
        gm_f_list_uvfu1k1((void *)&t28, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t28;
        gm_trqfvmjtt4sij t29;
        gm_f_list_5dhgg4i((void *)&t29, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t29;
        gm_l5 = ((uint64_t)0ULL);
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t30 = gm_l6;
                    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint8_t t32 = (t30 < t31);
                    if (!t32) {
                        goto gm_lb1;
                    }
                    {
                        {
                            void * t33 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t35 = gm_l6;
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
                            gm_l7 = t36;
                            uint64_t t37 = gm_l6;
                            uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
                            if (o39) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 42, 24);
                            uint64_t t40 = r38;
                            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t42 = (t40 < t41);
                            if (t42) {
                                void * t43 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t45 = gm_l6;
                                uint64_t r46; bool o47 = __builtin_add_overflow(t45, ((uint64_t)1ULL), &r46);
                                if (o47) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 42, 43);
                                uint64_t t48 = r46;
                                if ((uintptr_t)t48 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t48, t44, gm_src6d57grm686e3, 42, 41);
                                uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)t43) + (uintptr_t)t48 * 1));
                                gm_tqs5p4n2tq19v t50;
                                GM_ST(uint8_t, ((uint8_t *)&t50), t49);
                                ((uint8_t *)&t50)[1] = 1;
                                gm_l8 = t50;
                            } else {
                                gm_tqs5p4n2tq19v t51;
                                memset(&t51, 0, sizeof t51);
                                gm_l8 = t51;
                            }
                            uint8_t t52 = gm_l7;
                            uint8_t t53 = ((t52 == ((uint8_t)123ULL)));
                            if (t53) {
                                gm_tqs5p4n2tq19v t54 = gm_l8;
                                gm_tqs5p4n2tq19v t55;
                                GM_ST(uint8_t, ((uint8_t *)&t55), ((uint8_t)123ULL));
                                ((uint8_t *)&t55)[1] = 1;
                                uint8_t t56 = (gm_eqb44cb3cf1n(((uint8_t *)&t54), ((uint8_t *)&t55)));
                                gm_l24 = t56;
                            } else {
                                gm_l24 = ((uint8_t)0);
                            }
                            uint8_t t57 = gm_l24;
                            if (t57) {
                                gm_l23 = ((uint8_t)1);
                            } else {
                                uint8_t t58 = gm_l7;
                                uint8_t t59 = ((t58 == ((uint8_t)125ULL)));
                                if (t59) {
                                    gm_tqs5p4n2tq19v t60 = gm_l8;
                                    gm_tqs5p4n2tq19v t61;
                                    GM_ST(uint8_t, ((uint8_t *)&t61), ((uint8_t)125ULL));
                                    ((uint8_t *)&t61)[1] = 1;
                                    uint8_t t62 = (gm_eqb44cb3cf1n(((uint8_t *)&t60), ((uint8_t *)&t61)));
                                    gm_l25 = t62;
                                } else {
                                    gm_l25 = ((uint8_t)0);
                                }
                                uint8_t t63 = gm_l25;
                                gm_l23 = t63;
                            }
                            uint8_t t64 = gm_l23;
                            if (t64) {
                                void * t65 = (void *)((uint8_t *)&F.l3);
                                uint8_t t66 = gm_l7;
                                gm_b0_1 t67 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t68 = gm_l6;
                                uint64_t r69; bool o70 = __builtin_add_overflow(t68, ((uint64_t)2ULL), &r69);
                                if (o70) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 45, 13);
                                uint64_t t71 = r69;
                                gm_l6 = t71;
                            } else {
                                uint8_t t72 = gm_l7;
                                uint8_t t73 = ((t72 == ((uint8_t)123ULL)));
                                if (t73) {
                                    uint64_t t74 = gm_l6;
                                    uint64_t r75; bool o76 = __builtin_add_overflow(t74, ((uint64_t)1ULL), &r75);
                                    if (o76) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 48, 18);
                                    uint64_t t77 = r75;
                                    gm_l9 = t77;
                                    gm_tf5srh4mp4b3i t78;
                                    memset(&t78, 0, sizeof t78);
                                    gm_l10 = t78;
                                    {
                                        {
                                            uint64_t t79 = gm_l9;
                                            uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint8_t t81 = (t79 < t80);
                                            if (!t81) {
                                                goto gm_lb5;
                                            }
                                            void * t82 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                            uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint64_t t84 = gm_l9;
                                            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)t82) + (uintptr_t)t84 * 1));
                                            gm_l11 = t85;
                                            uint8_t t86 = gm_l11;
                                            uint8_t t87 = (((uint8_t)48ULL) <= t86);
                                            if (t87) {
                                                uint8_t t88 = gm_l11;
                                                uint8_t t89 = (t88 <= ((uint8_t)57ULL));
                                                gm_l26 = t89;
                                            } else {
                                                gm_l26 = ((uint8_t)0);
                                            }
                                            uint8_t t90 = gm_l26;
                                            if (!t90) {
                                                goto gm_lb5;
                                            }
                                            uint64_t t91 = gm_l9;
                                            gm_l12 = t91;
                                            gm_l13 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t92 = gm_l9;
                                                    uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                    uint8_t t94 = (t92 < t93);
                                                    if (!t94) {
                                                        goto gm_lb6;
                                                    }
                                                    void * t95 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                    uint64_t t97 = gm_l9;
                                                    uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)t95) + (uintptr_t)t97 * 1));
                                                    gm_l14 = t98;
                                                    uint8_t t99 = gm_l14;
                                                    uint8_t t100 = (((uint8_t)48ULL) <= t99);
                                                    if (t100) {
                                                        uint8_t t101 = gm_l14;
                                                        uint8_t t102 = (t101 <= ((uint8_t)57ULL));
                                                        gm_l27 = t102;
                                                    } else {
                                                        gm_l27 = ((uint8_t)0);
                                                    }
                                                    uint8_t t103 = gm_l27;
                                                    if (!t103) {
                                                        goto gm_lb6;
                                                    }
                                                    {
                                                        uint64_t t104 = gm_l13;
                                                        uint64_t r105; bool o106 = __builtin_mul_overflow(t104, ((uint64_t)10ULL), &r105);
                                                        if (o106) gm_trap("integer overflow in `*`", gm_src6d57grm686e3, 54, 25);
                                                        uint64_t t107 = r105;
                                                        void * t108 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                        uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                        uint64_t t110 = gm_l9;
                                                        uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)t108) + (uintptr_t)t110 * 1));
                                                        uint8_t x114 = t111;
                                                        uint8_t r112 = (uint8_t)(x114 - ((uint8_t)48ULL)); bool o113 = r112 > x114;
                                                        if (o113) gm_trap("integer overflow in `-`", gm_src6d57grm686e3, 54, 40);
                                                        uint8_t t115 = r112;
                                                        uint64_t t116 = (uint64_t)t115;
                                                        uint64_t r117; bool o118 = __builtin_add_overflow(t107, t116, &r117);
                                                        if (o118) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 54, 25);
                                                        uint64_t t119 = r117;
                                                        gm_l13 = t119;
                                                        uint64_t t120 = gm_l13;
                                                        uint8_t t121 = (t120 > ((uint64_t)65536ULL));
                                                        if (t121) {
                                                            gm_l13 = ((uint64_t)65537ULL);
                                                        }
                                                        uint64_t t122 = gm_l9;
                                                        uint64_t r123; bool o124 = __builtin_add_overflow(t122, ((uint64_t)1ULL), &r123);
                                                        if (o124) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 56, 21);
                                                        uint64_t t125 = r123;
                                                        gm_l9 = t125;
                                                    }
gm_lb8:;
                                                }
                                            }
gm_lb6:;
                                            {
                                                {
                                                    void * t126 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                    uint64_t t128 = gm_l12;
                                                    uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)t126) + (uintptr_t)t128 * 1));
                                                    uint8_t t130 = ((t129 == ((uint8_t)48ULL)));
                                                    if (!t130) {
                                                        goto gm_lb10;
                                                    }
                                                    uint64_t t131 = gm_l9;
                                                    uint64_t t132 = gm_l12;
                                                    uint64_t x135 = t131;
                                                    uint64_t r133 = (uint64_t)(x135 - t132); bool o134 = r133 > x135;
                                                    if (o134) gm_trap("integer overflow in `-`", gm_src6d57grm686e3, 58, 40);
                                                    uint64_t t136 = r133;
                                                    uint8_t t137 = (t136 > ((uint64_t)1ULL));
                                                    if (!t137) {
                                                        goto gm_lb10;
                                                    }
                                                    {
                                                        gm_b16_8 t138;
                                                        GM_ST(void *, (uint8_t *)&t138, (void *)(gm_s721l5hj93rdl));
                                                        GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(49));
                                                        gm_tf5srh4mp4b3i t139;
                                                        memset(&t139, 0, sizeof t139);
                                                        gm_tj64ui6kruni6 t140;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 0), t138);
                                                        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t140 + 16), t139);
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 40, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 48, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)1ULL));
                                                        GM_ST(gm_tj64ui6kruni6, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t140);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb10:;
                                            }
gm_lb9:;
                                            uint64_t t141 = gm_l13;
                                            uint8_t t142 = (t141 > ((uint64_t)65536ULL));
                                            if (t142) {
                                                gm_b16_8 t143;
                                                GM_ST(void *, (uint8_t *)&t143, (void *)(gm_sqqi4njr3i0t4));
                                                GM_ST(uintptr_t, (uint8_t *)&t143 + 8, (uintptr_t)(45));
                                                gm_tf5srh4mp4b3i t144;
                                                memset(&t144, 0, sizeof t144);
                                                gm_tj64ui6kruni6 t145;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t145 + 0), t143);
                                                GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t145 + 16), t144);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 40, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 48, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)1ULL));
                                                GM_ST(gm_tj64ui6kruni6, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t145);
                                                goto gm_fdone;
                                            }
                                            uint64_t t146 = gm_l13;
                                            gm_tf5srh4mp4b3i t147;
                                            GM_ST(uint8_t, (uint8_t *)&t147 + 9, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t147 + 10, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t147 + 12, 0);
                                            GM_ST(uint64_t, ((uint8_t *)&t147), t146);
                                            ((uint8_t *)&t147)[8] = 1;
                                            gm_l10 = t147;
                                            goto gm_lb4;
                                        }
gm_lb5:;
                                    }
gm_lb4:;
                                    {
                                        {
                                            uint64_t t148 = gm_l9;
                                            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint8_t t150 = (t148 < t149);
                                            if (!t150) {
                                                goto gm_lb12;
                                            }
                                            void * t151 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                            uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint64_t t153 = gm_l9;
                                            uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)t151) + (uintptr_t)t153 * 1));
                                            uint8_t t155 = ((t154 == ((uint8_t)125ULL)));
                                            if (!t155) {
                                                goto gm_lb12;
                                            }
                                            void * t156 = (void *)((uint8_t *)&F.l1);
                                            gm_b16_8 t157 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                                            gm_b16_8 t158 = GM_LD(gm_b16_8, ((uint8_t *)&t157));
                                            gm_b0_1 t159 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t156, t158);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            {
                                                gm_trqfvmjtt4sij t160;
                                                gm_f_list_uvfu1k1((void *)&t160, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                F.l3 = t160;
                                            }
                                            {
                                                void * t161 = (void *)((uint8_t *)&F.l2);
                                                gm_t7g88i52rrtm5 t162;
                                                gm_f_default_spec_9ntjq2s((void *)&t162);
                                                gm_b0_1 t163 = gm_f_push_nbmosph((void *)NULL, cx, NULL, t161, &t162);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint64_t t164 = gm_l9;
                                            uint64_t r165; bool o166 = __builtin_add_overflow(t164, ((uint64_t)1ULL), &r165);
                                            if (o166) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 70, 21);
                                            uint64_t t167 = r165;
                                            gm_l6 = t167;
                                            goto gm_lb11;
                                        }
gm_lb12:;
                                        {
                                            {
                                                uint64_t t168 = gm_l9;
                                                uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                uint8_t t170 = (t168 < t169);
                                                if (!t170) {
                                                    goto gm_lb14;
                                                }
                                                void * t171 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                uint64_t t173 = gm_l9;
                                                uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)t171) + (uintptr_t)t173 * 1));
                                                uint8_t t175 = ((t174 == ((uint8_t)58ULL)));
                                                if (!t175) {
                                                    goto gm_lb14;
                                                }
                                                gm_tf5srh4mp4b3i t176;
                                                memset(&t176, 0, sizeof t176);
                                                gm_l15 = t176;
                                                uint64_t t177 = gm_l9;
                                                uint64_t r178; bool o179 = __builtin_add_overflow(t177, ((uint64_t)1ULL), &r178);
                                                if (o179) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 73, 22);
                                                uint64_t t180 = r178;
                                                gm_l16 = t180;
                                                {
                                                    for (;;) {
                                                        uint64_t t181 = gm_l16;
                                                        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                        uint8_t t183 = (t181 < t182);
                                                        if (!t183) {
                                                            goto gm_lb15;
                                                        }
                                                        {
                                                            void * t184 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                            uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                            uint64_t t186 = gm_l16;
                                                            uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)t184) + (uintptr_t)t186 * 1));
                                                            uint8_t t188 = ((t187 == ((uint8_t)125ULL)));
                                                            if (t188) {
                                                                uint64_t t189 = gm_l16;
                                                                gm_tf5srh4mp4b3i t190;
                                                                GM_ST(uint8_t, (uint8_t *)&t190 + 9, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t190 + 10, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t190 + 12, 0);
                                                                GM_ST(uint64_t, ((uint8_t *)&t190), t189);
                                                                ((uint8_t *)&t190)[8] = 1;
                                                                gm_l15 = t190;
                                                                goto gm_lb15;
                                                            }
                                                            uint64_t t191 = gm_l16;
                                                            uint64_t r192; bool o193 = __builtin_add_overflow(t191, ((uint64_t)1ULL), &r192);
                                                            if (o193) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 79, 21);
                                                            uint64_t t194 = r192;
                                                            gm_l16 = t194;
                                                        }
gm_lb17:;
                                                    }
                                                }
gm_lb15:;
                                                uint8_t t195 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                                                if (t195) {
                                                    uint64_t t196 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                                                    gm_l17 = t196;
                                                } else {
                                                    gm_b16_8 t197;
                                                    GM_ST(void *, (uint8_t *)&t197, (void *)(gm_sl9bj93djc5da));
                                                    GM_ST(uintptr_t, (uint8_t *)&t197 + 8, (uintptr_t)(37));
                                                    gm_tf5srh4mp4b3i t198;
                                                    memset(&t198, 0, sizeof t198);
                                                    gm_tj64ui6kruni6 t199;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t199 + 0), t197);
                                                    GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t199 + 16), t198);
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 40, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 48, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)1ULL));
                                                    GM_ST(gm_tj64ui6kruni6, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t199);
                                                    goto gm_fdone;
                                                }
                                                {
                                                    void * t200 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                    uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                    uint64_t t202 = gm_l9;
                                                    uint64_t r203; bool o204 = __builtin_add_overflow(t202, ((uint64_t)1ULL), &r203);
                                                    if (o204) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 82, 35);
                                                    uint64_t t205 = r203;
                                                    uint64_t t206 = gm_l17;
                                                    uint64_t t207 = (uintptr_t)t205;
                                                    uint64_t t208 = (uintptr_t)t206;
                                                    if (t207 > t208 || t208 > (uintptr_t)t201) gm_trap_slice(t207, t208, t201, gm_src6d57grm686e3, 82, 33);
                                                    uint64_t t209 = ((uintptr_t)t206) - (uintptr_t)t205;
                                                    gm_b16_8 t210;
                                                    GM_ST(void *, (uint8_t *)&t210, (void *)(((uint8_t *)t200 + (uintptr_t)t205 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t210 + 8, (uintptr_t)(t209));
                                                    gm_f_parse_spec_iod83cp((void *)&gm_l18, (void *)NULL, cx, NULL, t210);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                {
                                                    {
                                                        uint8_t t211 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                                                        uint8_t t212 = (uint8_t)(t211 == ((uint8_t)0ULL));
                                                        if (!t212) {
                                                            goto gm_lb19;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&gm_l19), (((uint8_t *)&gm_l18) + 8), 24);
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&gm_l21), ((uint8_t *)&gm_l19), 24);
                                                        }
                                                        goto gm_lb18;
                                                    }
gm_lb19:;
                                                    {
                                                        uint8_t t213 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                                                        uint8_t t214 = (uint8_t)(t213 == ((uint8_t)1ULL));
                                                        if (!t214) {
                                                            goto gm_lb20;
                                                        }
                                                        gm_b16_8 t215 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
                                                        gm_l20 = t215;
                                                        {
                                                            gm_b16_8 t216 = gm_l20;
                                                            gm_tf5srh4mp4b3i t217;
                                                            memset(&t217, 0, sizeof t217);
                                                            gm_tj64ui6kruni6 t218;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t218 + 0), t216);
                                                            GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t218 + 16), t217);
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 40, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 48, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)1ULL));
                                                            GM_ST(gm_tj64ui6kruni6, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t218);
                                                            goto gm_fdone;
                                                        }
                                                    }
gm_lb20:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 83, 25);
                                                }
gm_lb18:;
                                                void * t219 = (void *)((uint8_t *)&F.l1);
                                                gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                                                gm_b16_8 t221 = GM_LD(gm_b16_8, ((uint8_t *)&t220));
                                                gm_b0_1 t222 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t219, t221);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                {
                                                    gm_trqfvmjtt4sij t223;
                                                    gm_f_list_uvfu1k1((void *)&t223, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    F.l3 = t223;
                                                }
                                                {
                                                    void * t224 = (void *)((uint8_t *)&F.l2);
                                                    gm_b0_1 t225 = gm_f_push_nbmosph((void *)NULL, cx, NULL, t224, &(*(gm_t7g88i52rrtm5 *)((uint8_t *)&gm_l21)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                uint64_t t226 = gm_l17;
                                                uint64_t r227; bool o228 = __builtin_add_overflow(t226, ((uint64_t)1ULL), &r227);
                                                if (o228) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 90, 21);
                                                uint64_t t229 = r227;
                                                gm_l6 = t229;
                                                goto gm_lb13;
                                            }
gm_lb14:;
                                            {
                                                gm_b16_8 t230;
                                                GM_ST(void *, (uint8_t *)&t230, (void *)(gm_s4k55k154s62m));
                                                GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(119));
                                                gm_tf5srh4mp4b3i t231;
                                                memset(&t231, 0, sizeof t231);
                                                gm_tj64ui6kruni6 t232;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t232 + 0), t230);
                                                GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t232 + 16), t231);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 40, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 48, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)1ULL));
                                                GM_ST(gm_tj64ui6kruni6, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t232);
                                                goto gm_fdone;
                                            }
                                        }
gm_lb13:;
                                    }
gm_lb11:;
                                    {
                                        {
                                            uint8_t t233 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
                                            if (!t233) {
                                                goto gm_lb22;
                                            }
                                            uint64_t t234 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                                            gm_l22 = t234;
                                            void * t235 = (void *)((uint8_t *)&F.l4);
                                            uint64_t t236 = gm_l22;
                                            gm_b0_1 t237 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t235, t236);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb21;
                                        }
gm_lb22:;
                                        uint64_t t238 = gm_l5;
                                        uint64_t r239; bool o240 = __builtin_add_overflow(t238, ((uint64_t)1ULL), &r239);
                                        if (o240) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 97, 17);
                                        uint64_t t241 = r239;
                                        gm_l5 = t241;
                                    }
gm_lb21:;
                                } else {
                                    uint8_t t242 = gm_l7;
                                    uint8_t t243 = ((t242 == ((uint8_t)125ULL)));
                                    if (t243) {
                                        gm_b16_8 t244;
                                        GM_ST(void *, (uint8_t *)&t244, (void *)(gm_smvgcg1j21t6v));
                                        GM_ST(uintptr_t, (uint8_t *)&t244 + 8, (uintptr_t)(26));
                                        uint64_t t245 = gm_l6;
                                        gm_tf5srh4mp4b3i t246;
                                        GM_ST(uint8_t, (uint8_t *)&t246 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t246 + 10, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t246 + 12, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t246), t245);
                                        ((uint8_t *)&t246)[8] = 1;
                                        gm_tj64ui6kruni6 t247;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t247 + 0), t244);
                                        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t247 + 16), t246);
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 40, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 48, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)1ULL));
                                        GM_ST(gm_tj64ui6kruni6, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t247);
                                        goto gm_fdone;
                                    } else {
                                        void * t248 = (void *)((uint8_t *)&F.l3);
                                        uint8_t t249 = gm_l7;
                                        gm_b0_1 t250 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t248, t249);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint64_t t251 = gm_l6;
                                        uint64_t r252; bool o253 = __builtin_add_overflow(t251, ((uint64_t)1ULL), &r252);
                                        if (o253) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 103, 13);
                                        uint64_t t254 = r252;
                                        gm_l6 = t254;
                                    }
                                }
                            }
                        }
                    }
gm_lb3:;
                }
            }
        }
gm_lb1:;
    }
    {
        void * t255 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t257 = GM_LD(gm_b16_8, ((uint8_t *)&t256));
        gm_b0_1 t258 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t255, t257);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint64_t t259 = gm_l5;
                uint8_t t260 = (t259 > ((uint64_t)0ULL));
                if (!t260) {
                    goto gm_lb24;
                }
                uint64_t t261 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                uint8_t t262 = (t261 > ((uint64_t)0ULL));
                if (!t262) {
                    goto gm_lb24;
                }
                {
                    gm_b16_8 t263;
                    GM_ST(void *, (uint8_t *)&t263, (void *)(gm_sppcm1qavsp1k));
                    GM_ST(uintptr_t, (uint8_t *)&t263 + 8, (uintptr_t)(79));
                    gm_tf5srh4mp4b3i t264;
                    memset(&t264, 0, sizeof t264);
                    gm_tj64ui6kruni6 t265;
                    GM_ST(gm_b16_8, ((uint8_t *)&t265 + 0), t263);
                    GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t265 + 16), t264);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 48, 0);
                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tj64ui6kruni6, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t265);
                    goto gm_fdone;
                }
            }
gm_lb24:;
        }
gm_lb23:;
        gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        gm_b16_8 t267 = GM_LD(gm_b16_8, ((uint8_t *)&t266));
        gm_b16_8 t268 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t269 = GM_LD(gm_b16_8, ((uint8_t *)&t268));
        gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
        gm_tfeab279c16rr t272;
        GM_ST(gm_b16_8, ((uint8_t *)&t272 + 0), t267);
        GM_ST(gm_b16_8, ((uint8_t *)&t272 + 16), t269);
        GM_ST(gm_b16_8, ((uint8_t *)&t272 + 32), t271);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(gm_tfeab279c16rr, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t272);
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
__attribute__((aligned(4))) void gm_f_parse_template_rlpl2k8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_template_rlpl2k8 F;
    gm_b16_8 gm_l0; /* t */
    uint64_t gm_l5; /* plain */
    uint64_t gm_l6; /* i */
    uint8_t gm_l7; /* c */
    gm_tqs5p4n2tq19v gm_l8; /* next */
    uint64_t gm_l9; /* j */
    gm_tf5srh4mp4b3i gm_l10; /* idx */
    uint8_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* start */
    uint64_t gm_l13; /* n */
    uint8_t gm_l14; /* <tmp> */
    gm_tf5srh4mp4b3i gm_l15; /* close */
    uint64_t gm_l16; /* k */
    uint64_t gm_l17; /* end */
    gm_tpu7cfmd3m0cd gm_l18; /* r */
    gm_t7g88i52rrtm5 gm_l19; /* sp */
    gm_b16_8 gm_l20; /* m */
    gm_t7g88i52rrtm5 gm_l21; /* spec */
    uint64_t gm_l22; /* v */
    GM_STACK_CHECK(&F, 2095u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    {
        gm_trqfvmjtt4sij t26;
        gm_f_list_epvducg_sso7d0d((void *)&t26, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t26;
        gm_trqfvmjtt4sij t27;
        gm_f_list_qtk22f3_sso7d0d((void *)&t27, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t27;
        gm_trqfvmjtt4sij t28;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t28, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t28;
        gm_trqfvmjtt4sij t29;
        gm_f_list_5dhgg4i_sso7d0d((void *)&t29, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t29;
        gm_l5 = ((uint64_t)0ULL);
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t30 = gm_l6;
                    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint8_t t32 = (t30 < t31);
                    if (!t32) {
                        goto gm_lb1;
                    }
                    {
                        {
                            void * t33 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t35 = gm_l6;
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
                            gm_l7 = t36;
                            uint64_t t37 = gm_l6;
                            uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
                            if (o39) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 42, 24);
                            uint64_t t40 = r38;
                            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t42 = (t40 < t41);
                            if (t42) {
                                void * t43 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t45 = gm_l6;
                                uint64_t r46; bool o47 = __builtin_add_overflow(t45, ((uint64_t)1ULL), &r46);
                                if (o47) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 42, 43);
                                uint64_t t48 = r46;
                                if ((uintptr_t)t48 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t48, t44, gm_src6d57grm686e3, 42, 41);
                                uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)t43) + (uintptr_t)t48 * 1));
                                gm_tqs5p4n2tq19v t50;
                                GM_ST(uint8_t, ((uint8_t *)&t50), t49);
                                ((uint8_t *)&t50)[1] = 1;
                                gm_l8 = t50;
                            } else {
                                gm_tqs5p4n2tq19v t51;
                                memset(&t51, 0, sizeof t51);
                                gm_l8 = t51;
                            }
                            uint8_t t52 = gm_l7;
                            uint8_t t53 = ((t52 == ((uint8_t)123ULL)));
                            if (t53) {
                                gm_tqs5p4n2tq19v t54 = gm_l8;
                                gm_tqs5p4n2tq19v t55;
                                GM_ST(uint8_t, ((uint8_t *)&t55), ((uint8_t)123ULL));
                                ((uint8_t *)&t55)[1] = 1;
                                uint8_t t56 = (gm_eqb44cb3cf1n(((uint8_t *)&t54), ((uint8_t *)&t55)));
                                gm_l24 = t56;
                            } else {
                                gm_l24 = ((uint8_t)0);
                            }
                            uint8_t t57 = gm_l24;
                            if (t57) {
                                gm_l23 = ((uint8_t)1);
                            } else {
                                uint8_t t58 = gm_l7;
                                uint8_t t59 = ((t58 == ((uint8_t)125ULL)));
                                if (t59) {
                                    gm_tqs5p4n2tq19v t60 = gm_l8;
                                    gm_tqs5p4n2tq19v t61;
                                    GM_ST(uint8_t, ((uint8_t *)&t61), ((uint8_t)125ULL));
                                    ((uint8_t *)&t61)[1] = 1;
                                    uint8_t t62 = (gm_eqb44cb3cf1n(((uint8_t *)&t60), ((uint8_t *)&t61)));
                                    gm_l25 = t62;
                                } else {
                                    gm_l25 = ((uint8_t)0);
                                }
                                uint8_t t63 = gm_l25;
                                gm_l23 = t63;
                            }
                            uint8_t t64 = gm_l23;
                            if (t64) {
                                void * t65 = (void *)((uint8_t *)&F.l3);
                                uint8_t t66 = gm_l7;
                                gm_b0_1 t67 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t68 = gm_l6;
                                uint64_t r69; bool o70 = __builtin_add_overflow(t68, ((uint64_t)2ULL), &r69);
                                if (o70) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 45, 13);
                                uint64_t t71 = r69;
                                gm_l6 = t71;
                            } else {
                                uint8_t t72 = gm_l7;
                                uint8_t t73 = ((t72 == ((uint8_t)123ULL)));
                                if (t73) {
                                    uint64_t t74 = gm_l6;
                                    uint64_t r75; bool o76 = __builtin_add_overflow(t74, ((uint64_t)1ULL), &r75);
                                    if (o76) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 48, 18);
                                    uint64_t t77 = r75;
                                    gm_l9 = t77;
                                    gm_tf5srh4mp4b3i t78;
                                    memset(&t78, 0, sizeof t78);
                                    gm_l10 = t78;
                                    {
                                        {
                                            uint64_t t79 = gm_l9;
                                            uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint8_t t81 = (t79 < t80);
                                            if (!t81) {
                                                goto gm_lb5;
                                            }
                                            void * t82 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                            uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint64_t t84 = gm_l9;
                                            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)t82) + (uintptr_t)t84 * 1));
                                            gm_l11 = t85;
                                            uint8_t t86 = gm_l11;
                                            uint8_t t87 = (((uint8_t)48ULL) <= t86);
                                            if (t87) {
                                                uint8_t t88 = gm_l11;
                                                uint8_t t89 = (t88 <= ((uint8_t)57ULL));
                                                gm_l26 = t89;
                                            } else {
                                                gm_l26 = ((uint8_t)0);
                                            }
                                            uint8_t t90 = gm_l26;
                                            if (!t90) {
                                                goto gm_lb5;
                                            }
                                            uint64_t t91 = gm_l9;
                                            gm_l12 = t91;
                                            gm_l13 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t92 = gm_l9;
                                                    uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                    uint8_t t94 = (t92 < t93);
                                                    if (!t94) {
                                                        goto gm_lb6;
                                                    }
                                                    void * t95 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                    uint64_t t97 = gm_l9;
                                                    uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)t95) + (uintptr_t)t97 * 1));
                                                    gm_l14 = t98;
                                                    uint8_t t99 = gm_l14;
                                                    uint8_t t100 = (((uint8_t)48ULL) <= t99);
                                                    if (t100) {
                                                        uint8_t t101 = gm_l14;
                                                        uint8_t t102 = (t101 <= ((uint8_t)57ULL));
                                                        gm_l27 = t102;
                                                    } else {
                                                        gm_l27 = ((uint8_t)0);
                                                    }
                                                    uint8_t t103 = gm_l27;
                                                    if (!t103) {
                                                        goto gm_lb6;
                                                    }
                                                    {
                                                        uint64_t t104 = gm_l13;
                                                        uint64_t r105; bool o106 = __builtin_mul_overflow(t104, ((uint64_t)10ULL), &r105);
                                                        if (o106) gm_trap("integer overflow in `*`", gm_src6d57grm686e3, 54, 25);
                                                        uint64_t t107 = r105;
                                                        void * t108 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                        uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                        uint64_t t110 = gm_l9;
                                                        uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)t108) + (uintptr_t)t110 * 1));
                                                        uint8_t x114 = t111;
                                                        uint8_t r112 = (uint8_t)(x114 - ((uint8_t)48ULL)); bool o113 = r112 > x114;
                                                        if (o113) gm_trap("integer overflow in `-`", gm_src6d57grm686e3, 54, 40);
                                                        uint8_t t115 = r112;
                                                        uint64_t t116 = (uint64_t)t115;
                                                        uint64_t r117; bool o118 = __builtin_add_overflow(t107, t116, &r117);
                                                        if (o118) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 54, 25);
                                                        uint64_t t119 = r117;
                                                        gm_l13 = t119;
                                                        uint64_t t120 = gm_l13;
                                                        uint8_t t121 = (t120 > ((uint64_t)65536ULL));
                                                        if (t121) {
                                                            gm_l13 = ((uint64_t)65537ULL);
                                                        }
                                                        uint64_t t122 = gm_l9;
                                                        uint64_t r123; bool o124 = __builtin_add_overflow(t122, ((uint64_t)1ULL), &r123);
                                                        if (o124) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 56, 21);
                                                        uint64_t t125 = r123;
                                                        gm_l9 = t125;
                                                    }
gm_lb8:;
                                                }
                                            }
gm_lb6:;
                                            {
                                                {
                                                    void * t126 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                    uint64_t t128 = gm_l12;
                                                    uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)t126) + (uintptr_t)t128 * 1));
                                                    uint8_t t130 = ((t129 == ((uint8_t)48ULL)));
                                                    if (!t130) {
                                                        goto gm_lb10;
                                                    }
                                                    uint64_t t131 = gm_l9;
                                                    uint64_t t132 = gm_l12;
                                                    uint64_t x135 = t131;
                                                    uint64_t r133 = (uint64_t)(x135 - t132); bool o134 = r133 > x135;
                                                    if (o134) gm_trap("integer overflow in `-`", gm_src6d57grm686e3, 58, 40);
                                                    uint64_t t136 = r133;
                                                    uint8_t t137 = (t136 > ((uint64_t)1ULL));
                                                    if (!t137) {
                                                        goto gm_lb10;
                                                    }
                                                    {
                                                        gm_b16_8 t138;
                                                        GM_ST(void *, (uint8_t *)&t138, (void *)(gm_s721l5hj93rdl));
                                                        GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(49));
                                                        gm_tf5srh4mp4b3i t139;
                                                        memset(&t139, 0, sizeof t139);
                                                        gm_tj64ui6kruni6 t140;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 0), t138);
                                                        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t140 + 16), t139);
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 40, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 48, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)1ULL));
                                                        GM_ST(gm_tj64ui6kruni6, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t140);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb10:;
                                            }
gm_lb9:;
                                            uint64_t t141 = gm_l13;
                                            uint8_t t142 = (t141 > ((uint64_t)65536ULL));
                                            if (t142) {
                                                gm_b16_8 t143;
                                                GM_ST(void *, (uint8_t *)&t143, (void *)(gm_sqqi4njr3i0t4));
                                                GM_ST(uintptr_t, (uint8_t *)&t143 + 8, (uintptr_t)(45));
                                                gm_tf5srh4mp4b3i t144;
                                                memset(&t144, 0, sizeof t144);
                                                gm_tj64ui6kruni6 t145;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t145 + 0), t143);
                                                GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t145 + 16), t144);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 40, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 48, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)1ULL));
                                                GM_ST(gm_tj64ui6kruni6, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t145);
                                                goto gm_fdone;
                                            }
                                            uint64_t t146 = gm_l13;
                                            gm_tf5srh4mp4b3i t147;
                                            GM_ST(uint8_t, (uint8_t *)&t147 + 9, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t147 + 10, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t147 + 12, 0);
                                            GM_ST(uint64_t, ((uint8_t *)&t147), t146);
                                            ((uint8_t *)&t147)[8] = 1;
                                            gm_l10 = t147;
                                            goto gm_lb4;
                                        }
gm_lb5:;
                                    }
gm_lb4:;
                                    {
                                        {
                                            uint64_t t148 = gm_l9;
                                            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint8_t t150 = (t148 < t149);
                                            if (!t150) {
                                                goto gm_lb12;
                                            }
                                            void * t151 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                            uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint64_t t153 = gm_l9;
                                            uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)t151) + (uintptr_t)t153 * 1));
                                            uint8_t t155 = ((t154 == ((uint8_t)125ULL)));
                                            if (!t155) {
                                                goto gm_lb12;
                                            }
                                            void * t156 = (void *)((uint8_t *)&F.l1);
                                            gm_b16_8 t157 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                                            gm_b16_8 t158 = GM_LD(gm_b16_8, ((uint8_t *)&t157));
                                            gm_b0_1 t159 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t156, t158);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            {
                                                gm_trqfvmjtt4sij t160;
                                                gm_f_list_uvfu1k1_sso7d0d((void *)&t160, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                F.l3 = t160;
                                            }
                                            {
                                                void * t161 = (void *)((uint8_t *)&F.l2);
                                                gm_t7g88i52rrtm5 t162;
                                                gm_f_default_spec_9ntjq2s((void *)&t162);
                                                gm_b0_1 t163 = gm_f_push_nbmosph_sso7d0d((void *)NULL, cx, NULL, t161, &t162);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint64_t t164 = gm_l9;
                                            uint64_t r165; bool o166 = __builtin_add_overflow(t164, ((uint64_t)1ULL), &r165);
                                            if (o166) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 70, 21);
                                            uint64_t t167 = r165;
                                            gm_l6 = t167;
                                            goto gm_lb11;
                                        }
gm_lb12:;
                                        {
                                            {
                                                uint64_t t168 = gm_l9;
                                                uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                uint8_t t170 = (t168 < t169);
                                                if (!t170) {
                                                    goto gm_lb14;
                                                }
                                                void * t171 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                uint64_t t173 = gm_l9;
                                                uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)t171) + (uintptr_t)t173 * 1));
                                                uint8_t t175 = ((t174 == ((uint8_t)58ULL)));
                                                if (!t175) {
                                                    goto gm_lb14;
                                                }
                                                gm_tf5srh4mp4b3i t176;
                                                memset(&t176, 0, sizeof t176);
                                                gm_l15 = t176;
                                                uint64_t t177 = gm_l9;
                                                uint64_t r178; bool o179 = __builtin_add_overflow(t177, ((uint64_t)1ULL), &r178);
                                                if (o179) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 73, 22);
                                                uint64_t t180 = r178;
                                                gm_l16 = t180;
                                                {
                                                    for (;;) {
                                                        uint64_t t181 = gm_l16;
                                                        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                        uint8_t t183 = (t181 < t182);
                                                        if (!t183) {
                                                            goto gm_lb15;
                                                        }
                                                        {
                                                            void * t184 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                            uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                            uint64_t t186 = gm_l16;
                                                            uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)t184) + (uintptr_t)t186 * 1));
                                                            uint8_t t188 = ((t187 == ((uint8_t)125ULL)));
                                                            if (t188) {
                                                                uint64_t t189 = gm_l16;
                                                                gm_tf5srh4mp4b3i t190;
                                                                GM_ST(uint8_t, (uint8_t *)&t190 + 9, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t190 + 10, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t190 + 12, 0);
                                                                GM_ST(uint64_t, ((uint8_t *)&t190), t189);
                                                                ((uint8_t *)&t190)[8] = 1;
                                                                gm_l15 = t190;
                                                                goto gm_lb15;
                                                            }
                                                            uint64_t t191 = gm_l16;
                                                            uint64_t r192; bool o193 = __builtin_add_overflow(t191, ((uint64_t)1ULL), &r192);
                                                            if (o193) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 79, 21);
                                                            uint64_t t194 = r192;
                                                            gm_l16 = t194;
                                                        }
gm_lb17:;
                                                    }
                                                }
gm_lb15:;
                                                uint8_t t195 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                                                if (t195) {
                                                    uint64_t t196 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                                                    gm_l17 = t196;
                                                } else {
                                                    gm_b16_8 t197;
                                                    GM_ST(void *, (uint8_t *)&t197, (void *)(gm_sl9bj93djc5da));
                                                    GM_ST(uintptr_t, (uint8_t *)&t197 + 8, (uintptr_t)(37));
                                                    gm_tf5srh4mp4b3i t198;
                                                    memset(&t198, 0, sizeof t198);
                                                    gm_tj64ui6kruni6 t199;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t199 + 0), t197);
                                                    GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t199 + 16), t198);
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 40, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 48, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)1ULL));
                                                    GM_ST(gm_tj64ui6kruni6, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t199);
                                                    goto gm_fdone;
                                                }
                                                {
                                                    void * t200 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                    uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                    uint64_t t202 = gm_l9;
                                                    uint64_t r203; bool o204 = __builtin_add_overflow(t202, ((uint64_t)1ULL), &r203);
                                                    if (o204) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 82, 35);
                                                    uint64_t t205 = r203;
                                                    uint64_t t206 = gm_l17;
                                                    uint64_t t207 = (uintptr_t)t205;
                                                    uint64_t t208 = (uintptr_t)t206;
                                                    if (t207 > t208 || t208 > (uintptr_t)t201) gm_trap_slice(t207, t208, t201, gm_src6d57grm686e3, 82, 33);
                                                    uint64_t t209 = ((uintptr_t)t206) - (uintptr_t)t205;
                                                    gm_b16_8 t210;
                                                    GM_ST(void *, (uint8_t *)&t210, (void *)(((uint8_t *)t200 + (uintptr_t)t205 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t210 + 8, (uintptr_t)(t209));
                                                    gm_f_parse_spec_iod83cp_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t210);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                {
                                                    {
                                                        uint8_t t211 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                                                        uint8_t t212 = (uint8_t)(t211 == ((uint8_t)0ULL));
                                                        if (!t212) {
                                                            goto gm_lb19;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&gm_l19), (((uint8_t *)&gm_l18) + 8), 24);
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&gm_l21), ((uint8_t *)&gm_l19), 24);
                                                        }
                                                        goto gm_lb18;
                                                    }
gm_lb19:;
                                                    {
                                                        uint8_t t213 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                                                        uint8_t t214 = (uint8_t)(t213 == ((uint8_t)1ULL));
                                                        if (!t214) {
                                                            goto gm_lb20;
                                                        }
                                                        gm_b16_8 t215 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
                                                        gm_l20 = t215;
                                                        {
                                                            gm_b16_8 t216 = gm_l20;
                                                            gm_tf5srh4mp4b3i t217;
                                                            memset(&t217, 0, sizeof t217);
                                                            gm_tj64ui6kruni6 t218;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t218 + 0), t216);
                                                            GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t218 + 16), t217);
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 40, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 48, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)1ULL));
                                                            GM_ST(gm_tj64ui6kruni6, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t218);
                                                            goto gm_fdone;
                                                        }
                                                    }
gm_lb20:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 83, 25);
                                                }
gm_lb18:;
                                                void * t219 = (void *)((uint8_t *)&F.l1);
                                                gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                                                gm_b16_8 t221 = GM_LD(gm_b16_8, ((uint8_t *)&t220));
                                                gm_b0_1 t222 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t219, t221);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                {
                                                    gm_trqfvmjtt4sij t223;
                                                    gm_f_list_uvfu1k1_sso7d0d((void *)&t223, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    F.l3 = t223;
                                                }
                                                {
                                                    void * t224 = (void *)((uint8_t *)&F.l2);
                                                    gm_b0_1 t225 = gm_f_push_nbmosph_sso7d0d((void *)NULL, cx, NULL, t224, &(*(gm_t7g88i52rrtm5 *)((uint8_t *)&gm_l21)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                uint64_t t226 = gm_l17;
                                                uint64_t r227; bool o228 = __builtin_add_overflow(t226, ((uint64_t)1ULL), &r227);
                                                if (o228) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 90, 21);
                                                uint64_t t229 = r227;
                                                gm_l6 = t229;
                                                goto gm_lb13;
                                            }
gm_lb14:;
                                            {
                                                gm_b16_8 t230;
                                                GM_ST(void *, (uint8_t *)&t230, (void *)(gm_s4k55k154s62m));
                                                GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(119));
                                                gm_tf5srh4mp4b3i t231;
                                                memset(&t231, 0, sizeof t231);
                                                gm_tj64ui6kruni6 t232;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t232 + 0), t230);
                                                GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t232 + 16), t231);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 40, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 48, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)1ULL));
                                                GM_ST(gm_tj64ui6kruni6, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t232);
                                                goto gm_fdone;
                                            }
                                        }
gm_lb13:;
                                    }
gm_lb11:;
                                    {
                                        {
                                            uint8_t t233 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
                                            if (!t233) {
                                                goto gm_lb22;
                                            }
                                            uint64_t t234 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                                            gm_l22 = t234;
                                            void * t235 = (void *)((uint8_t *)&F.l4);
                                            uint64_t t236 = gm_l22;
                                            gm_b0_1 t237 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t235, t236);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb21;
                                        }
gm_lb22:;
                                        uint64_t t238 = gm_l5;
                                        uint64_t r239; bool o240 = __builtin_add_overflow(t238, ((uint64_t)1ULL), &r239);
                                        if (o240) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 97, 17);
                                        uint64_t t241 = r239;
                                        gm_l5 = t241;
                                    }
gm_lb21:;
                                } else {
                                    uint8_t t242 = gm_l7;
                                    uint8_t t243 = ((t242 == ((uint8_t)125ULL)));
                                    if (t243) {
                                        gm_b16_8 t244;
                                        GM_ST(void *, (uint8_t *)&t244, (void *)(gm_smvgcg1j21t6v));
                                        GM_ST(uintptr_t, (uint8_t *)&t244 + 8, (uintptr_t)(26));
                                        uint64_t t245 = gm_l6;
                                        gm_tf5srh4mp4b3i t246;
                                        GM_ST(uint8_t, (uint8_t *)&t246 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t246 + 10, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t246 + 12, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t246), t245);
                                        ((uint8_t *)&t246)[8] = 1;
                                        gm_tj64ui6kruni6 t247;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t247 + 0), t244);
                                        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t247 + 16), t246);
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 40, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 48, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)1ULL));
                                        GM_ST(gm_tj64ui6kruni6, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t247);
                                        goto gm_fdone;
                                    } else {
                                        void * t248 = (void *)((uint8_t *)&F.l3);
                                        uint8_t t249 = gm_l7;
                                        gm_b0_1 t250 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t248, t249);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint64_t t251 = gm_l6;
                                        uint64_t r252; bool o253 = __builtin_add_overflow(t251, ((uint64_t)1ULL), &r252);
                                        if (o253) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 103, 13);
                                        uint64_t t254 = r252;
                                        gm_l6 = t254;
                                    }
                                }
                            }
                        }
                    }
gm_lb3:;
                }
            }
        }
gm_lb1:;
    }
    {
        void * t255 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t257 = GM_LD(gm_b16_8, ((uint8_t *)&t256));
        gm_b0_1 t258 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t255, t257);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint64_t t259 = gm_l5;
                uint8_t t260 = (t259 > ((uint64_t)0ULL));
                if (!t260) {
                    goto gm_lb24;
                }
                uint64_t t261 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                uint8_t t262 = (t261 > ((uint64_t)0ULL));
                if (!t262) {
                    goto gm_lb24;
                }
                {
                    gm_b16_8 t263;
                    GM_ST(void *, (uint8_t *)&t263, (void *)(gm_sppcm1qavsp1k));
                    GM_ST(uintptr_t, (uint8_t *)&t263 + 8, (uintptr_t)(79));
                    gm_tf5srh4mp4b3i t264;
                    memset(&t264, 0, sizeof t264);
                    gm_tj64ui6kruni6 t265;
                    GM_ST(gm_b16_8, ((uint8_t *)&t265 + 0), t263);
                    GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t265 + 16), t264);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 48, 0);
                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tj64ui6kruni6, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t265);
                    goto gm_fdone;
                }
            }
gm_lb24:;
        }
gm_lb23:;
        gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        gm_b16_8 t267 = GM_LD(gm_b16_8, ((uint8_t *)&t266));
        gm_b16_8 t268 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t269 = GM_LD(gm_b16_8, ((uint8_t *)&t268));
        gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
        gm_tfeab279c16rr t272;
        GM_ST(gm_b16_8, ((uint8_t *)&t272 + 0), t267);
        GM_ST(gm_b16_8, ((uint8_t *)&t272 + 16), t269);
        GM_ST(gm_b16_8, ((uint8_t *)&t272 + 32), t271);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(gm_tfeab279c16rr, ((uint8_t *)&(*(gm_t1jll27j7ae34 *)gm_out) + 8), t272);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_placeholders_text_rtvia6b(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_placeholders_text_rtvia6b_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_resolve_write_e97fjom(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_resolve_write_e97fjom F;
    void * gm_l0; /* s */
    void * gm_l1; /* mc */
    void * gm_l2; /* e */
    void * gm_l3; /* w */
    gm_tl874t2atnlh3 gm_l4; /* span */
    uint32_t gm_l5; /* l */
    void * gm_l6; /* sites */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tl874t2atnlh3 gm_l9; /* x */
    void * gm_l10; /* a */
    gm_b16_8 gm_l11; /* text */
    gm_tj64ui6kruni6 gm_l13; /* err */
    void * gm_l15; /* a */
    gm_b16_8 gm_l16; /* es */
    uint64_t gm_l17; /* n */
    uint8_t gm_l18; /* numbered */
    void * gm_l19; /* a */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    uint64_t gm_l25; /* at */
    void * gm_l26; /* base */
    void * gm_l27; /* write */
    GM_STACK_CHECK(&F, 2363u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tkn42u7na3t81 gm_l28;
    gm_t1jll27j7ae34 gm_l29;
    gm_tkn42u7na3t81 gm_l30;
    gm_th2lqbo77pvsc gm_l31;
    {
        {
            {
                {
                    {
                        void * t27 = gm_l2;
                        uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 0));
                        uint8_t t29 = (uint8_t)(t28 == ((uint8_t)57ULL));
                        if (!t29) {
                            goto gm_lb2;
                        }
                        void * t30 = GM_LD(void *, ((((uint8_t *)t27) + 8) + 8));
                        gm_l3 = t30;
                        void * t31 = gm_l1;
                        gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t31) + 96));
                        gm_l4 = t32;
                        void * t33 = gm_l2;
                        gm_b16_8 t34 = gm_f_empty_slice_g3tddrb_2();
                        gm_t2utdmquh0c0o t35;
                        memset(&t35, 0, sizeof t35);
                        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)36ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 8), t34);
                        GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t33) + 8), t35);
                        {
                            {
                                void * t36 = gm_l3;
                                void * t37 = GM_LD(void *, (((uint8_t *)t36) + 40));
                                uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t37) + 8) + 0));
                                uint8_t t39 = (uint8_t)(t38 == ((uint8_t)15ULL));
                                if (!t39) {
                                    goto gm_lb4;
                                }
                                uint32_t t40 = GM_LD(uint32_t, ((((uint8_t *)t37) + 8) + 8));
                                gm_l5 = t40;
                                void * t41 = gm_l1;
                                uint8_t t42 = (uint8_t)(GM_LD(void *, (((uint8_t *)t41) + 136)) != 0);
                                if (!t42) {
                                    goto gm_lb4;
                                }
                                void * t43 = GM_LD(void *, (((uint8_t *)t41) + 136));
                                gm_l6 = t43;
                                void * t44 = gm_l1;
                                gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t44) + 120));
                                gm_l7 = t45;
                                gm_l8 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t46 = gm_l8;
                                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint8_t t48 = (t46 < t47);
                                        if (!t48) {
                                            goto gm_lb5;
                                        }
                                        {
                                            void * t49 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                            uint64_t t51 = gm_l8;
                                            {
                                                {
                                                    gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t49) + (uintptr_t)t51 * 12));
                                                    gm_l9 = t52;
                                                    uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 4));
                                                    uint32_t t54 = gm_l5;
                                                    uint8_t t55 = ((t53 == t54));
                                                    if (t55) {
                                                        void * t56 = gm_l6;
                                                        uint32_t t57 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                                        void * t58 = gm_l3;
                                                        {
                                                            {
                                                                uint8_t t59 = (uint8_t)(GM_LD(void *, (((uint8_t *)t58) + 48)) != 0);
                                                                if (!t59) {
                                                                    goto gm_lb11;
                                                                }
                                                                void * t60 = GM_LD(void *, (((uint8_t *)t58) + 48));
                                                                gm_l10 = t60;
                                                                void * t61 = gm_l10;
                                                                gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t61));
                                                                gm_tkn42u7na3t81 t63;
                                                                GM_ST(uint8_t, (uint8_t *)&t63 + 5, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t63 + 6, 0);
                                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t63), t62);
                                                                ((uint8_t *)&t63)[4] = 1;
                                                                gm_l28 = t63;
                                                                goto gm_lb10;
                                                            }
gm_lb11:;
                                                            {
                                                                uint8_t t64 = (uint8_t)(GM_LD(void *, (((uint8_t *)t58) + 48)) != 0);
                                                                if (t64) {
                                                                    goto gm_lb12;
                                                                }
                                                                gm_tkn42u7na3t81 t65;
                                                                memset(&t65, 0, sizeof t65);
                                                                gm_l28 = t65;
                                                                goto gm_lb10;
                                                            }
gm_lb12:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 530, 65);
                                                        }
gm_lb10:;
                                                        gm_tkn42u7na3t81 t66 = gm_l28;
                                                        gm_tuo61a5rdrbtf t67;
                                                        GM_ST(uint32_t, ((uint8_t *)&t67 + 0), t57);
                                                        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t67 + 4), t66);
                                                        gm_b0_1 t68 = gm_f_push_0p2fb2b((void *)NULL, cx, NULL, t56, t67);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb8;
                                                }
gm_lb9:;
                                                gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 529, 9);
                                            }
gm_lb8:;
                                        }
gm_lb7:;
                                        uint64_t t69 = gm_l8;
                                        uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                                        gm_l8 = t70;
                                    }
                                }
gm_lb5:;
                                void * t71 = gm_l0;
                                void * t72 = gm_l2;
                                void * t73 = gm_l3;
                                gm_b0_1 t74 = gm_f_write_table_5n1kjkn((void *)NULL, cx, NULL, t71, t72, t73);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = GM_ZERO(gm_b0_1);
                                goto gm_fret;
                            }
gm_lb4:;
                        }
gm_lb3:;
                    }
                    {
                        {
                            {
                                void * t75 = gm_l3;
                                void * t76 = GM_LD(void *, (((uint8_t *)t75) + 40));
                                uint8_t t77 = GM_LD(uint8_t, ((((uint8_t *)t76) + 8) + 0));
                                uint8_t t78 = (uint8_t)(t77 == ((uint8_t)4ULL));
                                if (!t78) {
                                    goto gm_lb14;
                                }
                                gm_b16_8 t79 = GM_LD(gm_b16_8, ((((uint8_t *)t76) + 8) + 8));
                                gm_l11 = t79;
                                {
                                    gm_b16_8 t80 = gm_l11;
                                    gm_f_parse_template_rlpl2k8((void *)&gm_l29, (void *)NULL, cx, NULL, t80);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    {
                                        uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                        uint8_t t82 = (uint8_t)(t81 == ((uint8_t)0ULL));
                                        if (!t82) {
                                            goto gm_lb16;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l12), (((uint8_t *)&gm_l29) + 8), 48);
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l14), ((uint8_t *)&F.l12), 48);
                                        }
                                        goto gm_lb15;
                                    }
gm_lb16:;
                                    {
                                        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                        uint8_t t84 = (uint8_t)(t83 == ((uint8_t)1ULL));
                                        if (!t84) {
                                            goto gm_lb17;
                                        }
                                        memmove(((uint8_t *)&gm_l13), (((uint8_t *)&gm_l29) + 8), 32);
                                        void * t85 = gm_l0;
                                        gm_tl874t2atnlh3 t86 = gm_l4;
                                        gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                        gm_tnpifv20irnph t88;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t87);
                                        gm_b16_8 t89 = gm_f_format_jvf1ma2((void *)NULL, cx, NULL, t88);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
                                        gm_b0_1 t91 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t85, t86, t90);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = GM_ZERO(gm_b0_1);
                                        goto gm_fret;
                                    }
gm_lb17:;
                                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 539, 15);
                                }
gm_lb15:;
                                {
                                    void * t92 = gm_l0;
                                    gm_tl874t2atnlh3 t93 = gm_l4;
                                    void * t94 = gm_l3;
                                    gm_tfeab279c16rr t95 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)&F.l14));
                                    {
                                        {
                                            uint8_t t96 = (uint8_t)(GM_LD(void *, (((uint8_t *)t94) + 48)) != 0);
                                            if (!t96) {
                                                goto gm_lb19;
                                            }
                                            void * t97 = GM_LD(void *, (((uint8_t *)t94) + 48));
                                            gm_l15 = t97;
                                            void * t98 = gm_l15;
                                            gm_t88rcucg1b7uk t99 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t98));
                                            gm_tkn42u7na3t81 t100;
                                            GM_ST(uint8_t, (uint8_t *)&t100 + 5, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t100 + 6, 0);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t100), t99);
                                            ((uint8_t *)&t100)[4] = 1;
                                            gm_l30 = t100;
                                            goto gm_lb18;
                                        }
gm_lb19:;
                                        {
                                            uint8_t t101 = (uint8_t)(GM_LD(void *, (((uint8_t *)t94) + 48)) != 0);
                                            if (t101) {
                                                goto gm_lb20;
                                            }
                                            gm_tkn42u7na3t81 t102;
                                            memset(&t102, 0, sizeof t102);
                                            gm_l30 = t102;
                                            goto gm_lb18;
                                        }
gm_lb20:;
                                        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 546, 43);
                                    }
gm_lb18:;
                                    gm_tkn42u7na3t81 t103 = gm_l30;
                                    gm_f_check_template_brtb8t0((void *)&gm_l31, (void *)NULL, cx, NULL, t92, t93, &t95, t103);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t104 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
                                if (t104) {
                                    gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                    gm_l16 = t105;
                                } else {
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
                                uint64_t t106 = GM_LD(uint64_t, ((((uint8_t *)&F.l14) + 16) + 8));
                                gm_l17 = t106;
                                uint64_t t107 = GM_LD(uint64_t, ((((uint8_t *)&F.l14) + 32) + 8));
                                uint8_t t108 = (t107 > ((uint64_t)0ULL));
                                gm_l18 = t108;
                                void * t109 = gm_l3;
                                uint8_t t110 = (uint8_t)(GM_LD(void *, (((uint8_t *)t109) + 48)) != 0);
                                if (t110) {
                                    void * t111 = GM_LD(void *, (((uint8_t *)t109) + 48));
                                    gm_l19 = t111;
                                } else {
                                    {
                                        void * t112 = gm_l2;
                                        void * t113 = gm_l3;
                                        gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                        gm_b16_8 t115 = GM_LD(gm_b16_8, (((uint8_t *)&F.l14) + 16));
                                        gm_th1g69d7vpipg t116 = GM_LD(gm_th1g69d7vpipg, ((uint8_t *)t113));
                                        gm_b16_8 t117 = gm_f_empty_slice_g3tddrb_2();
                                        gm_t150deeftog49 t118;
                                        GM_ST(gm_th1g69d7vpipg, ((uint8_t *)&t118 + 0), t116);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t118 + 40), t114);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t118 + 56), t115);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t118 + 72), t117);
                                        GM_ST(void *, ((uint8_t *)&t118 + 88), ((void *)0));
                                        void * t119 = gm_f_new_2pnaa87((void *)NULL, cx, NULL, &t118, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k6c4fuabn3n)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_t2utdmquh0c0o t120;
                                        memset(&t120, 0, sizeof t120);
                                        GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)56ULL));
                                        GM_ST(void *, ((uint8_t *)&t120 + 8), t119);
                                        GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t112) + 8), t120);
                                    }
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
                                {
                                    gm_trqfvmjtt4sij t121;
                                    gm_f_list_ir0h3tc_2((void *)&t121, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l20 = t121;
                                }
                                {
                                    void * t122 = (void *)((uint8_t *)&F.l20);
                                    void * t123 = gm_l3;
                                    uint32_t t124 = GM_LD(uint32_t, (((uint8_t *)t123) + 56));
                                    void * t125 = gm_l19;
                                    gm_ttggq7ng4kp3p t126;
                                    GM_ST(uint32_t, (uint8_t *)&t126 + 4, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t126 + 0), t124);
                                    GM_ST(void *, ((uint8_t *)&t126 + 8), t125);
                                    gm_trcmmd12cefb1 t127;
                                    GM_ST(uint8_t, (uint8_t *)&t127 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t127 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t127 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t127 + 24, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)0ULL));
                                    GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t127 + 8), t126);
                                    gm_b0_1 t128 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t122, &t127);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    gm_trqfvmjtt4sij t129;
                                    gm_f_list_vp1djv1_2((void *)&t129, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l21 = t129;
                                }
                                gm_l23 = ((uint64_t)0ULL);
                                uint64_t t130 = gm_l17;
                                gm_l22 = t130;
                                {
                                    for (;;) {
                                        uint64_t t131 = gm_l23;
                                        uint64_t t132 = gm_l22;
                                        uint8_t t133 = (t131 < t132);
                                        if (!t133) {
                                            goto gm_lb21;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t134 = gm_l23;
                                                    gm_l24 = t134;
                                                    uint8_t t135 = gm_l18;
                                                    if (t135) {
                                                        void * t136 = GM_LD(void *, (((uint8_t *)&F.l14) + 32));
                                                        uint64_t t137 = GM_LD(uint64_t, ((((uint8_t *)&F.l14) + 32) + 8));
                                                        uint64_t t138 = gm_l24;
                                                        if ((uintptr_t)t138 >= (uintptr_t)(t137)) gm_trap_index((uintptr_t)t138, t137, gm_src6d57grm686e3, 557, 30);
                                                        uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)t136) + (uintptr_t)t138 * 8));
                                                        gm_l25 = t139;
                                                    } else {
                                                        uint64_t t140 = gm_l24;
                                                        gm_l25 = t140;
                                                    }
                                                    {
                                                        void * t141 = gm_l19;
                                                        gm_t88rcucg1b7uk t142 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t141));
                                                        void * t143 = gm_l3;
                                                        uint32_t t144 = GM_LD(uint32_t, (((uint8_t *)t143) + 56));
                                                        void * t145 = gm_l2;
                                                        gm_tl874t2atnlh3 t146 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t145) + 72));
                                                        gm_t2utdmquh0c0o t147;
                                                        memset(&t147, 0, sizeof t147);
                                                        GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)15ULL));
                                                        GM_ST(uint32_t, ((uint8_t *)&t147 + 8), t144);
                                                        void * t148 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t142, &t147, t146);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l26 = t148;
                                                    }
                                                    {
                                                        void * t149 = (void *)((uint8_t *)&F.l21);
                                                        void * t150 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                        uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                        uint64_t t152 = gm_l25;
                                                        if ((uintptr_t)t152 >= (uintptr_t)(t151)) gm_trap_index((uintptr_t)t152, t151, gm_src6d57grm686e3, 559, 28);
                                                        gm_t88rcucg1b7uk t153 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t150) + (uintptr_t)t152 * 4));
                                                        void * t154 = gm_l26;
                                                        uint64_t t155 = gm_l25;
                                                        if (!((uint64_t)(t155) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src6d57grm686e3, 559, 49);
                                                        uint32_t t156 = (uint32_t)t155;
                                                        gm_tbl8il92l97ut t157;
                                                        GM_ST(uint32_t, (uint8_t *)&t157 + 12, 0);
                                                        GM_ST(void *, ((uint8_t *)&t157 + 0), t154);
                                                        GM_ST(uint32_t, ((uint8_t *)&t157 + 8), t156);
                                                        void * t158 = gm_l2;
                                                        gm_tl874t2atnlh3 t159 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t158) + 72));
                                                        gm_t2utdmquh0c0o t160;
                                                        memset(&t160, 0, sizeof t160);
                                                        GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)19ULL));
                                                        GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t160 + 8), t157);
                                                        void * t161 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t153, &t160, t159);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b0_1 t162 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t149, &(*(gm_tu9od693vb52r *)((uint8_t *)t161)));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb24;
                                                }
gm_lb25:;
                                                gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 556, 5);
                                            }
gm_lb24:;
                                        }
gm_lb23:;
                                        uint64_t t163 = gm_l23;
                                        uint64_t t164 = (uint64_t)((uint64_t)t163 + (uint64_t)((uint64_t)1ULL));
                                        gm_l23 = t164;
                                    }
                                }
gm_lb21:;
                                {
                                    void * t165 = gm_l0;
                                    void * t166 = (void *)(((uint8_t *)t165) + 8);
                                    gm_t88rcucg1b7uk t167 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t166);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t168 = gm_l3;
                                    gm_b16_8 t169 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                    gm_b16_8 t170 = GM_LD(gm_b16_8, (((uint8_t *)&F.l14) + 16));
                                    gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                                    gm_th1g69d7vpipg t172 = GM_LD(gm_th1g69d7vpipg, ((uint8_t *)t168));
                                    gm_t150deeftog49 t173;
                                    GM_ST(gm_th1g69d7vpipg, ((uint8_t *)&t173 + 0), t172);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t173 + 40), t169);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t173 + 56), t170);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t173 + 72), t171);
                                    GM_ST(void *, ((uint8_t *)&t173 + 88), ((void *)0));
                                    void * t174 = gm_f_new_2pnaa87((void *)NULL, cx, NULL, &t173, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kpcg405k59t)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t175 = gm_l2;
                                    gm_tl874t2atnlh3 t176 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t175) + 72));
                                    gm_t2utdmquh0c0o t177;
                                    memset(&t177, 0, sizeof t177);
                                    GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)56ULL));
                                    GM_ST(void *, ((uint8_t *)&t177 + 8), t174);
                                    void * t178 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t167, &t177, t176);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l27 = t178;
                                }
                                {
                                    void * t179 = (void *)((uint8_t *)&F.l20);
                                    void * t180 = gm_l27;
                                    gm_trcmmd12cefb1 t181;
                                    GM_ST(uint8_t, (uint8_t *)&t181 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t181 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t181 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t181 + 16, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t181 + 24, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t181 + 0), ((uint8_t)4ULL));
                                    GM_ST(void *, ((uint8_t *)&t181 + 8), t180);
                                    gm_b0_1 t182 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t179, &t181);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    void * t183 = gm_l2;
                                    gm_b16_8 t184 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                    void * t185 = gm_l2;
                                    gm_tl874t2atnlh3 t186 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t185) + 72));
                                    gm_tgabaikr08mjg t187;
                                    GM_ST(uint32_t, (uint8_t *)&t187 + 36, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t187 + 0), t184);
                                    GM_ST(void *, ((uint8_t *)&t187 + 16), ((void *)0));
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t187 + 24), t186);
                                    void * t188 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t187, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kadkjrg8p54)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t2utdmquh0c0o t189;
                                    memset(&t189, 0, sizeof t189);
                                    GM_ST(uint8_t, ((uint8_t *)&t189 + 0), ((uint8_t)47ULL));
                                    GM_ST(void *, ((uint8_t *)&t189 + 8), t188);
                                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t183) + 8), t189);
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                            void * t190 = gm_l0;
                            gm_tl874t2atnlh3 t191 = gm_l4;
                            gm_b16_8 t192;
                            GM_ST(void *, (uint8_t *)&t192, (void *)(gm_srundlmqvm06p));
                            GM_ST(uintptr_t, (uint8_t *)&t192 + 8, (uintptr_t)(59));
                            gm_b0_1 t193 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t190, t191, t192);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
gm_lb13:;
                    }
                    {
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_resolve_write_e97fjom_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_resolve_write_e97fjom F;
    void * gm_l0; /* s */
    void * gm_l1; /* mc */
    void * gm_l2; /* e */
    void * gm_l3; /* w */
    gm_tl874t2atnlh3 gm_l4; /* span */
    uint32_t gm_l5; /* l */
    void * gm_l6; /* sites */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tl874t2atnlh3 gm_l9; /* x */
    void * gm_l10; /* a */
    gm_b16_8 gm_l11; /* text */
    gm_tj64ui6kruni6 gm_l13; /* err */
    void * gm_l15; /* a */
    gm_b16_8 gm_l16; /* es */
    uint64_t gm_l17; /* n */
    uint8_t gm_l18; /* numbered */
    void * gm_l19; /* a */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    uint64_t gm_l25; /* at */
    void * gm_l26; /* base */
    void * gm_l27; /* write */
    GM_STACK_CHECK(&F, 2363u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tkn42u7na3t81 gm_l28;
    gm_t1jll27j7ae34 gm_l29;
    gm_tkn42u7na3t81 gm_l30;
    gm_th2lqbo77pvsc gm_l31;
    {
        {
            {
                {
                    {
                        void * t27 = gm_l2;
                        uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 0));
                        uint8_t t29 = (uint8_t)(t28 == ((uint8_t)57ULL));
                        if (!t29) {
                            goto gm_lb2;
                        }
                        void * t30 = GM_LD(void *, ((((uint8_t *)t27) + 8) + 8));
                        gm_l3 = t30;
                        void * t31 = gm_l1;
                        gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t31) + 96));
                        gm_l4 = t32;
                        void * t33 = gm_l2;
                        gm_b16_8 t34 = gm_f_empty_slice_g3tddrb_2();
                        gm_t2utdmquh0c0o t35;
                        memset(&t35, 0, sizeof t35);
                        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)36ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 8), t34);
                        GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t33) + 8), t35);
                        {
                            {
                                void * t36 = gm_l3;
                                void * t37 = GM_LD(void *, (((uint8_t *)t36) + 40));
                                uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t37) + 8) + 0));
                                uint8_t t39 = (uint8_t)(t38 == ((uint8_t)15ULL));
                                if (!t39) {
                                    goto gm_lb4;
                                }
                                uint32_t t40 = GM_LD(uint32_t, ((((uint8_t *)t37) + 8) + 8));
                                gm_l5 = t40;
                                void * t41 = gm_l1;
                                uint8_t t42 = (uint8_t)(GM_LD(void *, (((uint8_t *)t41) + 136)) != 0);
                                if (!t42) {
                                    goto gm_lb4;
                                }
                                void * t43 = GM_LD(void *, (((uint8_t *)t41) + 136));
                                gm_l6 = t43;
                                void * t44 = gm_l1;
                                gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t44) + 120));
                                gm_l7 = t45;
                                gm_l8 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t46 = gm_l8;
                                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint8_t t48 = (t46 < t47);
                                        if (!t48) {
                                            goto gm_lb5;
                                        }
                                        {
                                            void * t49 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                            uint64_t t51 = gm_l8;
                                            {
                                                {
                                                    gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t49) + (uintptr_t)t51 * 12));
                                                    gm_l9 = t52;
                                                    uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 4));
                                                    uint32_t t54 = gm_l5;
                                                    uint8_t t55 = ((t53 == t54));
                                                    if (t55) {
                                                        void * t56 = gm_l6;
                                                        uint32_t t57 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                                        void * t58 = gm_l3;
                                                        {
                                                            {
                                                                uint8_t t59 = (uint8_t)(GM_LD(void *, (((uint8_t *)t58) + 48)) != 0);
                                                                if (!t59) {
                                                                    goto gm_lb11;
                                                                }
                                                                void * t60 = GM_LD(void *, (((uint8_t *)t58) + 48));
                                                                gm_l10 = t60;
                                                                void * t61 = gm_l10;
                                                                gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t61));
                                                                gm_tkn42u7na3t81 t63;
                                                                GM_ST(uint8_t, (uint8_t *)&t63 + 5, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t63 + 6, 0);
                                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t63), t62);
                                                                ((uint8_t *)&t63)[4] = 1;
                                                                gm_l28 = t63;
                                                                goto gm_lb10;
                                                            }
gm_lb11:;
                                                            {
                                                                uint8_t t64 = (uint8_t)(GM_LD(void *, (((uint8_t *)t58) + 48)) != 0);
                                                                if (t64) {
                                                                    goto gm_lb12;
                                                                }
                                                                gm_tkn42u7na3t81 t65;
                                                                memset(&t65, 0, sizeof t65);
                                                                gm_l28 = t65;
                                                                goto gm_lb10;
                                                            }
gm_lb12:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 530, 65);
                                                        }
gm_lb10:;
                                                        gm_tkn42u7na3t81 t66 = gm_l28;
                                                        gm_tuo61a5rdrbtf t67;
                                                        GM_ST(uint32_t, ((uint8_t *)&t67 + 0), t57);
                                                        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t67 + 4), t66);
                                                        gm_b0_1 t68 = gm_f_push_0p2fb2b_sso7d0d((void *)NULL, cx, NULL, t56, t67);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb8;
                                                }
gm_lb9:;
                                                gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 529, 9);
                                            }
gm_lb8:;
                                        }
gm_lb7:;
                                        uint64_t t69 = gm_l8;
                                        uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                                        gm_l8 = t70;
                                    }
                                }
gm_lb5:;
                                void * t71 = gm_l0;
                                void * t72 = gm_l2;
                                void * t73 = gm_l3;
                                gm_b0_1 t74 = gm_f_write_table_5n1kjkn_sso7d0d((void *)NULL, cx, NULL, t71, t72, t73);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = GM_ZERO(gm_b0_1);
                                goto gm_fret;
                            }
gm_lb4:;
                        }
gm_lb3:;
                    }
                    {
                        {
                            {
                                void * t75 = gm_l3;
                                void * t76 = GM_LD(void *, (((uint8_t *)t75) + 40));
                                uint8_t t77 = GM_LD(uint8_t, ((((uint8_t *)t76) + 8) + 0));
                                uint8_t t78 = (uint8_t)(t77 == ((uint8_t)4ULL));
                                if (!t78) {
                                    goto gm_lb14;
                                }
                                gm_b16_8 t79 = GM_LD(gm_b16_8, ((((uint8_t *)t76) + 8) + 8));
                                gm_l11 = t79;
                                {
                                    gm_b16_8 t80 = gm_l11;
                                    gm_f_parse_template_rlpl2k8_sso7d0d((void *)&gm_l29, (void *)NULL, cx, NULL, t80);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    {
                                        uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                        uint8_t t82 = (uint8_t)(t81 == ((uint8_t)0ULL));
                                        if (!t82) {
                                            goto gm_lb16;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l12), (((uint8_t *)&gm_l29) + 8), 48);
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l14), ((uint8_t *)&F.l12), 48);
                                        }
                                        goto gm_lb15;
                                    }
gm_lb16:;
                                    {
                                        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                        uint8_t t84 = (uint8_t)(t83 == ((uint8_t)1ULL));
                                        if (!t84) {
                                            goto gm_lb17;
                                        }
                                        memmove(((uint8_t *)&gm_l13), (((uint8_t *)&gm_l29) + 8), 32);
                                        void * t85 = gm_l0;
                                        gm_tl874t2atnlh3 t86 = gm_l4;
                                        gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                        gm_tnpifv20irnph t88;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t87);
                                        gm_b16_8 t89 = gm_f_format_jvf1ma2_sso7d0d((void *)NULL, cx, NULL, t88);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
                                        gm_b0_1 t91 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t85, t86, t90);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = GM_ZERO(gm_b0_1);
                                        goto gm_fret;
                                    }
gm_lb17:;
                                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 539, 15);
                                }
gm_lb15:;
                                {
                                    void * t92 = gm_l0;
                                    gm_tl874t2atnlh3 t93 = gm_l4;
                                    void * t94 = gm_l3;
                                    gm_tfeab279c16rr t95 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)&F.l14));
                                    {
                                        {
                                            uint8_t t96 = (uint8_t)(GM_LD(void *, (((uint8_t *)t94) + 48)) != 0);
                                            if (!t96) {
                                                goto gm_lb19;
                                            }
                                            void * t97 = GM_LD(void *, (((uint8_t *)t94) + 48));
                                            gm_l15 = t97;
                                            void * t98 = gm_l15;
                                            gm_t88rcucg1b7uk t99 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t98));
                                            gm_tkn42u7na3t81 t100;
                                            GM_ST(uint8_t, (uint8_t *)&t100 + 5, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t100 + 6, 0);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t100), t99);
                                            ((uint8_t *)&t100)[4] = 1;
                                            gm_l30 = t100;
                                            goto gm_lb18;
                                        }
gm_lb19:;
                                        {
                                            uint8_t t101 = (uint8_t)(GM_LD(void *, (((uint8_t *)t94) + 48)) != 0);
                                            if (t101) {
                                                goto gm_lb20;
                                            }
                                            gm_tkn42u7na3t81 t102;
                                            memset(&t102, 0, sizeof t102);
                                            gm_l30 = t102;
                                            goto gm_lb18;
                                        }
gm_lb20:;
                                        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 546, 43);
                                    }
gm_lb18:;
                                    gm_tkn42u7na3t81 t103 = gm_l30;
                                    gm_f_check_template_brtb8t0_sso7d0d((void *)&gm_l31, (void *)NULL, cx, NULL, t92, t93, &t95, t103);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t104 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
                                if (t104) {
                                    gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                    gm_l16 = t105;
                                } else {
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
                                uint64_t t106 = GM_LD(uint64_t, ((((uint8_t *)&F.l14) + 16) + 8));
                                gm_l17 = t106;
                                uint64_t t107 = GM_LD(uint64_t, ((((uint8_t *)&F.l14) + 32) + 8));
                                uint8_t t108 = (t107 > ((uint64_t)0ULL));
                                gm_l18 = t108;
                                void * t109 = gm_l3;
                                uint8_t t110 = (uint8_t)(GM_LD(void *, (((uint8_t *)t109) + 48)) != 0);
                                if (t110) {
                                    void * t111 = GM_LD(void *, (((uint8_t *)t109) + 48));
                                    gm_l19 = t111;
                                } else {
                                    {
                                        void * t112 = gm_l2;
                                        void * t113 = gm_l3;
                                        gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                        gm_b16_8 t115 = GM_LD(gm_b16_8, (((uint8_t *)&F.l14) + 16));
                                        gm_th1g69d7vpipg t116 = GM_LD(gm_th1g69d7vpipg, ((uint8_t *)t113));
                                        gm_b16_8 t117 = gm_f_empty_slice_g3tddrb_2();
                                        gm_t150deeftog49 t118;
                                        GM_ST(gm_th1g69d7vpipg, ((uint8_t *)&t118 + 0), t116);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t118 + 40), t114);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t118 + 56), t115);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t118 + 72), t117);
                                        GM_ST(void *, ((uint8_t *)&t118 + 88), ((void *)0));
                                        void * t119 = gm_f_new_2pnaa87_sso7d0d((void *)NULL, cx, NULL, &t118, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k6c4fuabn3n)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_t2utdmquh0c0o t120;
                                        memset(&t120, 0, sizeof t120);
                                        GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)56ULL));
                                        GM_ST(void *, ((uint8_t *)&t120 + 8), t119);
                                        GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t112) + 8), t120);
                                    }
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
                                {
                                    gm_trqfvmjtt4sij t121;
                                    gm_f_list_ir0h3tc_2_sso7d0d((void *)&t121, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l20 = t121;
                                }
                                {
                                    void * t122 = (void *)((uint8_t *)&F.l20);
                                    void * t123 = gm_l3;
                                    uint32_t t124 = GM_LD(uint32_t, (((uint8_t *)t123) + 56));
                                    void * t125 = gm_l19;
                                    gm_ttggq7ng4kp3p t126;
                                    GM_ST(uint32_t, (uint8_t *)&t126 + 4, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t126 + 0), t124);
                                    GM_ST(void *, ((uint8_t *)&t126 + 8), t125);
                                    gm_trcmmd12cefb1 t127;
                                    GM_ST(uint8_t, (uint8_t *)&t127 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t127 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t127 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t127 + 24, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)0ULL));
                                    GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t127 + 8), t126);
                                    gm_b0_1 t128 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t122, &t127);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    gm_trqfvmjtt4sij t129;
                                    gm_f_list_vp1djv1_2_sso7d0d((void *)&t129, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l21 = t129;
                                }
                                gm_l23 = ((uint64_t)0ULL);
                                uint64_t t130 = gm_l17;
                                gm_l22 = t130;
                                {
                                    for (;;) {
                                        uint64_t t131 = gm_l23;
                                        uint64_t t132 = gm_l22;
                                        uint8_t t133 = (t131 < t132);
                                        if (!t133) {
                                            goto gm_lb21;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t134 = gm_l23;
                                                    gm_l24 = t134;
                                                    uint8_t t135 = gm_l18;
                                                    if (t135) {
                                                        void * t136 = GM_LD(void *, (((uint8_t *)&F.l14) + 32));
                                                        uint64_t t137 = GM_LD(uint64_t, ((((uint8_t *)&F.l14) + 32) + 8));
                                                        uint64_t t138 = gm_l24;
                                                        if ((uintptr_t)t138 >= (uintptr_t)(t137)) gm_trap_index((uintptr_t)t138, t137, gm_src6d57grm686e3, 557, 30);
                                                        uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)t136) + (uintptr_t)t138 * 8));
                                                        gm_l25 = t139;
                                                    } else {
                                                        uint64_t t140 = gm_l24;
                                                        gm_l25 = t140;
                                                    }
                                                    {
                                                        void * t141 = gm_l19;
                                                        gm_t88rcucg1b7uk t142 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t141));
                                                        void * t143 = gm_l3;
                                                        uint32_t t144 = GM_LD(uint32_t, (((uint8_t *)t143) + 56));
                                                        void * t145 = gm_l2;
                                                        gm_tl874t2atnlh3 t146 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t145) + 72));
                                                        gm_t2utdmquh0c0o t147;
                                                        memset(&t147, 0, sizeof t147);
                                                        GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)15ULL));
                                                        GM_ST(uint32_t, ((uint8_t *)&t147 + 8), t144);
                                                        void * t148 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t142, &t147, t146);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l26 = t148;
                                                    }
                                                    {
                                                        void * t149 = (void *)((uint8_t *)&F.l21);
                                                        void * t150 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                        uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                        uint64_t t152 = gm_l25;
                                                        if ((uintptr_t)t152 >= (uintptr_t)(t151)) gm_trap_index((uintptr_t)t152, t151, gm_src6d57grm686e3, 559, 28);
                                                        gm_t88rcucg1b7uk t153 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t150) + (uintptr_t)t152 * 4));
                                                        void * t154 = gm_l26;
                                                        uint64_t t155 = gm_l25;
                                                        if (!((uint64_t)(t155) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src6d57grm686e3, 559, 49);
                                                        uint32_t t156 = (uint32_t)t155;
                                                        gm_tbl8il92l97ut t157;
                                                        GM_ST(uint32_t, (uint8_t *)&t157 + 12, 0);
                                                        GM_ST(void *, ((uint8_t *)&t157 + 0), t154);
                                                        GM_ST(uint32_t, ((uint8_t *)&t157 + 8), t156);
                                                        void * t158 = gm_l2;
                                                        gm_tl874t2atnlh3 t159 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t158) + 72));
                                                        gm_t2utdmquh0c0o t160;
                                                        memset(&t160, 0, sizeof t160);
                                                        GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)19ULL));
                                                        GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t160 + 8), t157);
                                                        void * t161 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t153, &t160, t159);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b0_1 t162 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t149, &(*(gm_tu9od693vb52r *)((uint8_t *)t161)));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb24;
                                                }
gm_lb25:;
                                                gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 556, 5);
                                            }
gm_lb24:;
                                        }
gm_lb23:;
                                        uint64_t t163 = gm_l23;
                                        uint64_t t164 = (uint64_t)((uint64_t)t163 + (uint64_t)((uint64_t)1ULL));
                                        gm_l23 = t164;
                                    }
                                }
gm_lb21:;
                                {
                                    void * t165 = gm_l0;
                                    void * t166 = (void *)(((uint8_t *)t165) + 8);
                                    gm_t88rcucg1b7uk t167 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t166);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t168 = gm_l3;
                                    gm_b16_8 t169 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                    gm_b16_8 t170 = GM_LD(gm_b16_8, (((uint8_t *)&F.l14) + 16));
                                    gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                                    gm_th1g69d7vpipg t172 = GM_LD(gm_th1g69d7vpipg, ((uint8_t *)t168));
                                    gm_t150deeftog49 t173;
                                    GM_ST(gm_th1g69d7vpipg, ((uint8_t *)&t173 + 0), t172);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t173 + 40), t169);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t173 + 56), t170);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t173 + 72), t171);
                                    GM_ST(void *, ((uint8_t *)&t173 + 88), ((void *)0));
                                    void * t174 = gm_f_new_2pnaa87_sso7d0d((void *)NULL, cx, NULL, &t173, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kpcg405k59t)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t175 = gm_l2;
                                    gm_tl874t2atnlh3 t176 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t175) + 72));
                                    gm_t2utdmquh0c0o t177;
                                    memset(&t177, 0, sizeof t177);
                                    GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)56ULL));
                                    GM_ST(void *, ((uint8_t *)&t177 + 8), t174);
                                    void * t178 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t167, &t177, t176);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l27 = t178;
                                }
                                {
                                    void * t179 = (void *)((uint8_t *)&F.l20);
                                    void * t180 = gm_l27;
                                    gm_trcmmd12cefb1 t181;
                                    GM_ST(uint8_t, (uint8_t *)&t181 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t181 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t181 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t181 + 16, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t181 + 24, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t181 + 0), ((uint8_t)4ULL));
                                    GM_ST(void *, ((uint8_t *)&t181 + 8), t180);
                                    gm_b0_1 t182 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t179, &t181);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    void * t183 = gm_l2;
                                    gm_b16_8 t184 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                    void * t185 = gm_l2;
                                    gm_tl874t2atnlh3 t186 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t185) + 72));
                                    gm_tgabaikr08mjg t187;
                                    GM_ST(uint32_t, (uint8_t *)&t187 + 36, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t187 + 0), t184);
                                    GM_ST(void *, ((uint8_t *)&t187 + 16), ((void *)0));
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t187 + 24), t186);
                                    void * t188 = gm_f_new_dsbahke_sso7d0d((void *)NULL, cx, NULL, &t187, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kadkjrg8p54)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t2utdmquh0c0o t189;
                                    memset(&t189, 0, sizeof t189);
                                    GM_ST(uint8_t, ((uint8_t *)&t189 + 0), ((uint8_t)47ULL));
                                    GM_ST(void *, ((uint8_t *)&t189 + 8), t188);
                                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t183) + 8), t189);
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                            void * t190 = gm_l0;
                            gm_tl874t2atnlh3 t191 = gm_l4;
                            gm_b16_8 t192;
                            GM_ST(void *, (uint8_t *)&t192, (void *)(gm_srundlmqvm06p));
                            GM_ST(uintptr_t, (uint8_t *)&t192 + 8, (uintptr_t)(59));
                            gm_b0_1 t193 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t190, t191, t192);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
gm_lb13:;
                    }
                    {
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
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
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_source_offset_of_vlcjdq6(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_source_offset_of_vlcjdq6 F;
    gm_b16_8 gm_l0; /* lit */
    uint64_t gm_l1; /* at */
    gm_b16_8 gm_l2; /* b */
    uint64_t gm_l3; /* i */
    uint64_t gm_l4; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 883u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    uint8_t gm_l6;
    gm_tf5srh4mp4b3i gm_l7;
    gm_tqs5p4n2tq19v gm_l8;
    gm_b16_8 t10 = gm_l0;
    gm_l2 = t10;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t12 = (t11 < ((uint64_t)2ULL));
    if (t12) {
        gm_l6 = ((uint8_t)1);
    } else {
        void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t14, gm_src6d57grm686e3, 252, 21);
        uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 1));
        uint8_t t16 = (!(t15 == ((uint8_t)34ULL)));
        gm_l6 = t16;
    }
    uint8_t t17 = gm_l6;
    if (t17) {
        gm_l5 = ((uint8_t)1);
    } else {
        void * t18 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t x23 = t20;
        uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
        if (o22) gm_trap("integer overflow in `-`", gm_src6d57grm686e3, 252, 42);
        uint64_t t24 = r21;
        if ((uintptr_t)t24 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t24, t19, gm_src6d57grm686e3, 252, 40);
        uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t24 * 1));
        uint8_t t26 = (!(t25 == ((uint8_t)34ULL)));
        gm_l5 = t26;
    }
    uint8_t t27 = gm_l5;
    if (t27) {
        gm_tf5srh4mp4b3i t28;
        memset(&t28, 0, sizeof t28);
        F.ret = t28;
        goto gm_fret;
    }
    {
        {
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t30 = (t29 >= ((uint64_t)3ULL));
            if (!t30) {
                goto gm_lb2;
            }
            void * t31 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t32, gm_src6d57grm686e3, 253, 23);
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t31) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint8_t t34 = ((t33 == ((uint8_t)34ULL)));
            if (!t34) {
                goto gm_lb2;
            }
            void * t35 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t36, gm_src6d57grm686e3, 253, 39);
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)t35) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint8_t t38 = ((t37 == ((uint8_t)34ULL)));
            if (!t38) {
                goto gm_lb2;
            }
            gm_tf5srh4mp4b3i t39;
            memset(&t39, 0, sizeof t39);
            F.ret = t39;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_l3 = ((uint64_t)1ULL);
    gm_l4 = ((uint64_t)0ULL);
    {
        {
            uint64_t t40 = gm_l3;
            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint64_t t42 = (uint64_t)((uint64_t)t41 - (uint64_t)((uint64_t)1ULL));
            uint8_t t43 = (t40 < t42);
            if (!t43) {
                goto gm_lb6;
            }
            uint64_t t44 = (uint64_t)((uint64_t)t42 - (uint64_t)((uint64_t)1ULL));
            uint8_t t45 = (((uint64_t)1ULL) <= t41);
            if (!t45) {
                goto gm_lb6;
            }
            uint8_t t46 = (t44 < t41);
            if (!t46) {
                goto gm_lb6;
            }
            for (;;) {
                uint64_t t47 = gm_l3;
                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t x51 = t48;
                uint64_t r49 = (uint64_t)(x51 - ((uint64_t)1ULL)); bool o50 = r49 > x51;
                if (o50) gm_trap("integer overflow in `-`", gm_src6d57grm686e3, 256, 15);
                uint64_t t52 = r49;
                uint8_t t53 = (t47 < t52);
                if (!t53) {
                    goto gm_lb3;
                }
                {
                    uint64_t t54 = gm_l4;
                    uint64_t t55 = gm_l1;
                    uint8_t t56 = ((t54 == t55));
                    if (t56) {
                        void * t57 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t59 = gm_l3;
                        uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)t57) + (uintptr_t)t59 * 1));
                        uint8_t t61 = (!(t60 == ((uint8_t)92ULL)));
                        if (t61) {
                            uint64_t t62 = gm_l3;
                            gm_tf5srh4mp4b3i t63;
                            GM_ST(uint8_t, (uint8_t *)&t63 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t63 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t63 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t63), t62);
                            ((uint8_t *)&t63)[8] = 1;
                            gm_l7 = t63;
                        } else {
                            gm_tf5srh4mp4b3i t64;
                            memset(&t64, 0, sizeof t64);
                            gm_l7 = t64;
                        }
                        gm_tf5srh4mp4b3i t65 = gm_l7;
                        F.ret = t65;
                        goto gm_fret;
                    }
                    void * t66 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t68 = gm_l3;
                    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t66) + (uintptr_t)t68 * 1));
                    uint8_t t70 = ((t69 == ((uint8_t)92ULL)));
                    if (t70) {
                        void * t71 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t73 = gm_l3;
                        uint64_t r74; bool o75 = __builtin_add_overflow(t73, ((uint64_t)1ULL), &r74);
                        if (o75) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 259, 22);
                        uint64_t t76 = r74;
                        uint8_t t77 = (t76 < t72);
                        if (t77) {
                            uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)t71) + (uintptr_t)t76 * 1));
                            gm_tqs5p4n2tq19v t79;
                            GM_ST(uint8_t, ((uint8_t *)&t79), t78);
                            ((uint8_t *)&t79)[1] = 1;
                            gm_l8 = t79;
                        } else {
                            gm_tqs5p4n2tq19v t80;
                            memset(&t80, 0, sizeof t80);
                            gm_l8 = t80;
                        }
                        gm_tqs5p4n2tq19v t81 = gm_l8;
                        gm_tqs5p4n2tq19v t82;
                        GM_ST(uint8_t, ((uint8_t *)&t82), ((uint8_t)110ULL));
                        ((uint8_t *)&t82)[1] = 1;
                        gm_tqs5p4n2tq19v t83;
                        GM_ST(uint8_t, ((uint8_t *)&t83), ((uint8_t)116ULL));
                        ((uint8_t *)&t83)[1] = 1;
                        gm_tqs5p4n2tq19v t84;
                        GM_ST(uint8_t, ((uint8_t *)&t84), ((uint8_t)114ULL));
                        ((uint8_t *)&t84)[1] = 1;
                        gm_tqs5p4n2tq19v t85;
                        GM_ST(uint8_t, ((uint8_t *)&t85), ((uint8_t)48ULL));
                        ((uint8_t *)&t85)[1] = 1;
                        gm_tqs5p4n2tq19v t86;
                        GM_ST(uint8_t, ((uint8_t *)&t86), ((uint8_t)92ULL));
                        ((uint8_t *)&t86)[1] = 1;
                        gm_tqs5p4n2tq19v t87;
                        GM_ST(uint8_t, ((uint8_t *)&t87), ((uint8_t)34ULL));
                        ((uint8_t *)&t87)[1] = 1;
                        gm_tqs5p4n2tq19v t88;
                        GM_ST(uint8_t, ((uint8_t *)&t88), ((uint8_t)39ULL));
                        ((uint8_t *)&t88)[1] = 1;
                        gm_t6s1lqopkm7fs t89;
                        GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t89 + 0), t82);
                        GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t89 + 2), t83);
                        GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t89 + 4), t84);
                        GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t89 + 6), t85);
                        GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t89 + 8), t86);
                        GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t89 + 10), t87);
                        GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t89 + 12), t88);
                        uint8_t t90 = 0;
                        if (gm_eqb44cb3cf1n(((uint8_t *)&t89) + 0, ((uint8_t *)&t81))) t90 = 1;
                        if (gm_eqb44cb3cf1n(((uint8_t *)&t89) + 2, ((uint8_t *)&t81))) t90 = 1;
                        if (gm_eqb44cb3cf1n(((uint8_t *)&t89) + 4, ((uint8_t *)&t81))) t90 = 1;
                        if (gm_eqb44cb3cf1n(((uint8_t *)&t89) + 6, ((uint8_t *)&t81))) t90 = 1;
                        if (gm_eqb44cb3cf1n(((uint8_t *)&t89) + 8, ((uint8_t *)&t81))) t90 = 1;
                        if (gm_eqb44cb3cf1n(((uint8_t *)&t89) + 10, ((uint8_t *)&t81))) t90 = 1;
                        if (gm_eqb44cb3cf1n(((uint8_t *)&t89) + 12, ((uint8_t *)&t81))) t90 = 1;
                        uint8_t t91 = (uint8_t)(!t90);
                        if (t91) {
                            gm_tf5srh4mp4b3i t92;
                            memset(&t92, 0, sizeof t92);
                            F.ret = t92;
                            goto gm_fret;
                        }
                        uint64_t t93 = gm_l3;
                        uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)2ULL), &r94);
                        if (o95) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 260, 13);
                        uint64_t t96 = r94;
                        gm_l3 = t96;
                    } else {
                        uint64_t t97 = gm_l3;
                        uint64_t r98; bool o99 = __builtin_add_overflow(t97, ((uint64_t)1ULL), &r98);
                        if (o99) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 262, 13);
                        uint64_t t100 = r98;
                        gm_l3 = t100;
                    }
                    uint64_t t101 = gm_l4;
                    uint64_t r102; bool o103 = __builtin_add_overflow(t101, ((uint64_t)1ULL), &r102);
                    if (o103) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 264, 9);
                    uint64_t t104 = r102;
                    gm_l4 = t104;
                }
gm_lb7:;
            }
        }
gm_lb6:;
        for (;;) {
            uint64_t t105 = gm_l3;
            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint64_t x109 = t106;
            uint64_t r107 = (uint64_t)(x109 - ((uint64_t)1ULL)); bool o108 = r107 > x109;
            if (o108) gm_trap("integer overflow in `-`", gm_src6d57grm686e3, 256, 15);
            uint64_t t110 = r107;
            uint8_t t111 = (t105 < t110);
            if (!t111) {
                goto gm_lb3;
            }
            {
                uint64_t t112 = gm_l4;
                uint64_t t113 = gm_l1;
                uint8_t t114 = ((t112 == t113));
                if (t114) {
                    void * t115 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t117 = gm_l3;
                    if ((uintptr_t)t117 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t117, t116, gm_src6d57grm686e3, 257, 32);
                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t115) + (uintptr_t)t117 * 1));
                    uint8_t t119 = (!(t118 == ((uint8_t)92ULL)));
                    if (t119) {
                        uint64_t t120 = gm_l3;
                        gm_tf5srh4mp4b3i t121;
                        GM_ST(uint8_t, (uint8_t *)&t121 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t121 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t121 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t121), t120);
                        ((uint8_t *)&t121)[8] = 1;
                        gm_l7 = t121;
                    } else {
                        gm_tf5srh4mp4b3i t122;
                        memset(&t122, 0, sizeof t122);
                        gm_l7 = t122;
                    }
                    gm_tf5srh4mp4b3i t123 = gm_l7;
                    F.ret = t123;
                    goto gm_fret;
                }
                void * t124 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t125 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t126 = gm_l3;
                if ((uintptr_t)t126 >= (uintptr_t)(t125)) gm_trap_index((uintptr_t)t126, t125, gm_src6d57grm686e3, 258, 12);
                uint8_t t127 = GM_LD(uint8_t, (((uint8_t *)t124) + (uintptr_t)t126 * 1));
                uint8_t t128 = ((t127 == ((uint8_t)92ULL)));
                if (t128) {
                    void * t129 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t131 = gm_l3;
                    uint64_t r132; bool o133 = __builtin_add_overflow(t131, ((uint64_t)1ULL), &r132);
                    if (o133) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 259, 22);
                    uint64_t t134 = r132;
                    uint8_t t135 = (t134 < t130);
                    if (t135) {
                        uint8_t t136 = GM_LD(uint8_t, (((uint8_t *)t129) + (uintptr_t)t134 * 1));
                        gm_tqs5p4n2tq19v t137;
                        GM_ST(uint8_t, ((uint8_t *)&t137), t136);
                        ((uint8_t *)&t137)[1] = 1;
                        gm_l8 = t137;
                    } else {
                        gm_tqs5p4n2tq19v t138;
                        memset(&t138, 0, sizeof t138);
                        gm_l8 = t138;
                    }
                    gm_tqs5p4n2tq19v t139 = gm_l8;
                    gm_tqs5p4n2tq19v t140;
                    GM_ST(uint8_t, ((uint8_t *)&t140), ((uint8_t)110ULL));
                    ((uint8_t *)&t140)[1] = 1;
                    gm_tqs5p4n2tq19v t141;
                    GM_ST(uint8_t, ((uint8_t *)&t141), ((uint8_t)116ULL));
                    ((uint8_t *)&t141)[1] = 1;
                    gm_tqs5p4n2tq19v t142;
                    GM_ST(uint8_t, ((uint8_t *)&t142), ((uint8_t)114ULL));
                    ((uint8_t *)&t142)[1] = 1;
                    gm_tqs5p4n2tq19v t143;
                    GM_ST(uint8_t, ((uint8_t *)&t143), ((uint8_t)48ULL));
                    ((uint8_t *)&t143)[1] = 1;
                    gm_tqs5p4n2tq19v t144;
                    GM_ST(uint8_t, ((uint8_t *)&t144), ((uint8_t)92ULL));
                    ((uint8_t *)&t144)[1] = 1;
                    gm_tqs5p4n2tq19v t145;
                    GM_ST(uint8_t, ((uint8_t *)&t145), ((uint8_t)34ULL));
                    ((uint8_t *)&t145)[1] = 1;
                    gm_tqs5p4n2tq19v t146;
                    GM_ST(uint8_t, ((uint8_t *)&t146), ((uint8_t)39ULL));
                    ((uint8_t *)&t146)[1] = 1;
                    gm_t6s1lqopkm7fs t147;
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t147 + 0), t140);
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t147 + 2), t141);
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t147 + 4), t142);
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t147 + 6), t143);
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t147 + 8), t144);
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t147 + 10), t145);
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t147 + 12), t146);
                    uint8_t t148 = 0;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t147) + 0, ((uint8_t *)&t139))) t148 = 1;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t147) + 2, ((uint8_t *)&t139))) t148 = 1;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t147) + 4, ((uint8_t *)&t139))) t148 = 1;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t147) + 6, ((uint8_t *)&t139))) t148 = 1;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t147) + 8, ((uint8_t *)&t139))) t148 = 1;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t147) + 10, ((uint8_t *)&t139))) t148 = 1;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t147) + 12, ((uint8_t *)&t139))) t148 = 1;
                    uint8_t t149 = (uint8_t)(!t148);
                    if (t149) {
                        gm_tf5srh4mp4b3i t150;
                        memset(&t150, 0, sizeof t150);
                        F.ret = t150;
                        goto gm_fret;
                    }
                    uint64_t t151 = gm_l3;
                    uint64_t r152; bool o153 = __builtin_add_overflow(t151, ((uint64_t)2ULL), &r152);
                    if (o153) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 260, 13);
                    uint64_t t154 = r152;
                    gm_l3 = t154;
                } else {
                    uint64_t t155 = gm_l3;
                    uint64_t r156; bool o157 = __builtin_add_overflow(t155, ((uint64_t)1ULL), &r156);
                    if (o157) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 262, 13);
                    uint64_t t158 = r156;
                    gm_l3 = t158;
                }
                uint64_t t159 = gm_l4;
                uint64_t r160; bool o161 = __builtin_add_overflow(t159, ((uint64_t)1ULL), &r160);
                if (o161) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 264, 9);
                uint64_t t162 = r160;
                gm_l4 = t162;
            }
gm_lb5:;
        }
    }
gm_lb3:;
    gm_tf5srh4mp4b3i t163;
    memset(&t163, 0, sizeof t163);
    F.ret = t163;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_template_args_vf1gdn1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_template_args_vf1gdn1 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* bytes */
    gm_tl874t2atnlh3 gm_l2; /* template_span */
    gm_b16_8 gm_l3; /* rest */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_tj64ui6kruni6 gm_l7; /* err */
    uint64_t gm_l9; /* at */
    gm_b16_8 gm_l10; /* text */
    uint64_t gm_l11; /* off */
    uint32_t gm_l12; /* lo */
    uint64_t gm_l14; /* n */
    uint8_t gm_l15; /* numbered */
    void * gm_l19; /* v0 */
    gm_t88rcucg1b7uk gm_l20; /* written */
    void * gm_l21; /* v */
    gm_t88rcucg1b7uk gm_l22; /* t */
    gm_b16_8 gm_l23; /* elems */
    uint32_t gm_l24; /* tmp */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* i */
    uint64_t gm_l28; /* at */
    void * gm_l29; /* base */
    gm_b16_8 gm_l30; /* elems */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    gm_b16_8 gm_l36; /* msg */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    uint64_t gm_l40; /* k */
    void * gm_l41; /* v */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint64_t gm_l44; /* ix */
    gm_b16_8 gm_l45; /* given */
    uint64_t gm_l46; /* <tmp> */
    uint64_t gm_l47; /* <tmp> */
    uint64_t gm_l48; /* k */
    uint64_t gm_l49; /* <tmp> */
    uint64_t gm_l50; /* <tmp> */
    uint64_t gm_l51; /* k */
    void * gm_l52; /* spec */
    void * gm_l53; /* v */
    uint8_t gm_l54; /* wants_float */
    gm_t88rcucg1b7uk gm_l55; /* t */
    gm_b16_8 gm_l56; /* msg */
    GM_STACK_CHECK(&F, 4054u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t1jll27j7ae34 gm_l57;
    gm_tf5srh4mp4b3i gm_l58;
    void * gm_l59;
    gm_tlehlk3mrhb8h gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    gm_th2lqbo77pvsc gm_l63;
    gm_tlehlk3mrhb8h gm_l64;
    gm_b16_8 gm_l65;
    gm_th2lqbo77pvsc gm_l66;
    gm_th2lqbo77pvsc gm_l67;
    uint8_t gm_l68;
    uint8_t gm_l69;
    gm_th2lqbo77pvsc gm_l70;
    {
        void * t59 = gm_l0;
        void * t60 = GM_LD(void *, (((uint8_t *)t59) + 384));
        void * t61 = (void *)(((uint8_t *)t60) + 8);
        gm_l5 = t61;
        gm_b16_8 t62 = gm_l1;
        gm_f_parse_template_rlpl2k8((void *)&gm_l57, (void *)NULL, cx, NULL, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l57) + 0));
                uint8_t t64 = (uint8_t)(t63 == ((uint8_t)0ULL));
                if (!t64) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l57) + 8), 48);
                }
                {
                    memmove(((uint8_t *)&F.l13), ((uint8_t *)&F.l6), 48);
                }
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&gm_l57) + 0));
                uint8_t t66 = (uint8_t)(t65 == ((uint8_t)1ULL));
                if (!t66) {
                    goto gm_lb3;
                }
                {
                    memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l57) + 8), 32);
                }
                {
                    gm_tl874t2atnlh3 t67 = gm_l2;
                    gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                    gm_tnpifv20irnph t69;
                    GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t68);
                    gm_b16_8 t70 = gm_f_format_68lf2sm((void *)NULL, cx, NULL, t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
                    gm_t4gut2c9fj1kt t72;
                    gm_f_error_s6hn871((void *)&t72, (void *)NULL, cx, NULL, t67, t71);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l8 = t72;
                }
                {
                    {
                        uint8_t t73 = (uint8_t)(((((uint8_t *)&gm_l7) + 16))[8] != 0);
                        if (!t73) {
                            goto gm_lb5;
                        }
                        uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 16));
                        gm_l9 = t74;
                        void * t75 = gm_l0;
                        void * t76 = GM_LD(void *, (((uint8_t *)t75) + 384));
                        void * t77 = GM_LD(void *, ((uint8_t *)t76));
                        void * t78 = GM_LD(void *, ((uint8_t *)t77));
                        uint32_t t79 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                        void * t80 = gm_f_file_o15fqku(t78, t79);
                        void * t81 = GM_LD(void *, (((uint8_t *)t80) + 16));
                        uint64_t t82 = GM_LD(uint64_t, ((((uint8_t *)t80) + 16) + 8));
                        uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
                        uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t85 = (uintptr_t)t83;
                        uint64_t t86 = (uintptr_t)t84;
                        if (t85 > t86 || t86 > (uintptr_t)t82) gm_trap_slice(t85, t86, t82, gm_src6d57grm686e3, 375, 25);
                        uint64_t t87 = ((uintptr_t)t84) - (uintptr_t)t83;
                        gm_b16_8 t88;
                        GM_ST(void *, (uint8_t *)&t88, (void *)(((uint8_t *)t81 + (uintptr_t)t83 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(t87));
                        gm_l10 = t88;
                        {
                            {
                                gm_b16_8 t89 = gm_l10;
                                uint64_t t90 = gm_l9;
                                gm_tf5srh4mp4b3i t91 = gm_f_source_offset_of_vlcjdq6(t89, t90);
                                gm_l58 = t91;
                                uint8_t t92 = (uint8_t)((((uint8_t *)&gm_l58))[8] != 0);
                                if (!t92) {
                                    goto gm_lb7;
                                }
                                uint64_t t93 = GM_LD(uint64_t, ((uint8_t *)&gm_l58));
                                gm_l11 = t93;
                                uint32_t t94 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
                                uint64_t t95 = gm_l11;
                                if (!((uint64_t)(t95) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src6d57grm686e3, 377, 46);
                                uint32_t t96 = (uint32_t)t95;
                                uint32_t r97; bool o98 = __builtin_add_overflow(t94, t96, &r97);
                                if (o98) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 377, 27);
                                uint32_t t99 = r97;
                                gm_l12 = t99;
                                void * t100 = (void *)((uint8_t *)&F.l8);
                                gm_b16_8 t101;
                                GM_ST(void *, (uint8_t *)&t101, (void *)(gm_s4087kcl9bpus));
                                GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(28));
                                uint32_t t102 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                                uint32_t t103 = gm_l12;
                                uint32_t t104 = gm_l12;
                                uint32_t r105; bool o106 = __builtin_add_overflow(t104, ((uint32_t)1ULL), &r105);
                                if (o106) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 378, 113);
                                uint32_t t107 = r105;
                                gm_tl874t2atnlh3 t108;
                                GM_ST(uint32_t, ((uint8_t *)&t108 + 0), t102);
                                GM_ST(uint32_t, ((uint8_t *)&t108 + 4), t103);
                                GM_ST(uint32_t, ((uint8_t *)&t108 + 8), t107);
                                gm_b16_8 t109;
                                GM_ST(void *, (uint8_t *)&t109, (void *)(gm_s6of1cedjphs7));
                                GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(2));
                                gm_b0_1 t110 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t100, t101, t108, t109);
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
                }
gm_lb4:;
                {
                    void * t111 = gm_l0;
                    void * t112 = GM_LD(void *, (((uint8_t *)t111) + 384));
                    gm_b0_1 t113 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t112, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                    goto gm_fdone;
                }
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 369, 15);
        }
gm_lb1:;
    }
    {
        memmove(((uint8_t *)&F.l13), ((uint8_t *)&F.l13), 48);
        uint64_t t114 = GM_LD(uint64_t, ((((uint8_t *)&F.l13) + 16) + 8));
        gm_l14 = t114;
        uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)&F.l13) + 32) + 8));
        uint8_t t116 = (t115 > ((uint64_t)0ULL));
        gm_l15 = t116;
        gm_trqfvmjtt4sij t117;
        gm_f_list_ir0h3tc_2((void *)&t117, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t117;
        gm_trqfvmjtt4sij t118;
        gm_f_list_vp1djv1_2((void *)&t118, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l17 = t118;
        {
            {
                {
                    uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t120 = ((t119 == ((uint64_t)1ULL)));
                    if (!t120) {
                        goto gm_lb9;
                    }
                    void * t121 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t122)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t122, gm_src6d57grm686e3, 389, 39);
                    uint8_t t123 = GM_LD(uint8_t, ((((uint8_t *)t121) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                    uint8_t t124 = (uint8_t)(t123 == ((uint8_t)2ULL));
                    if (!t124) {
                        goto gm_lb9;
                    }
                    memmove(((uint8_t *)&F.l18), ((((uint8_t *)t121) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                    void * t125 = gm_l0;
                    void * t126 = (void *)((uint8_t *)&F.l18);
                    gm_tkn42u7na3t81 t127;
                    memset(&t127, 0, sizeof t127);
                    void * t128 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t125, t126, t127);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t128;
                    void * t129 = gm_l0;
                    void * t130 = (void *)(((uint8_t *)t129) + 440);
                    void * t131 = gm_l0;
                    void * t132 = GM_LD(void *, (((uint8_t *)t131) + 384));
                    void * t133 = gm_l19;
                    gm_t88rcucg1b7uk t134 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t133));
                    gm_t88rcucg1b7uk t135 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t130, t132, t134);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l20 = t135;
                    void * t136 = gm_l0;
                    void * t137 = gm_l19;
                    gm_tl874t2atnlh3 t138 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 80));
                    void * t139 = gm_f_elements_tuple_gdm5n6q((void *)NULL, cx, NULL, t136, t137, t138);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l59 = t139;
                    uint8_t t140 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l59)) != 0);
                    if (t140) {
                        void * t141 = GM_LD(void *, ((uint8_t *)&gm_l59));
                        gm_l21 = t141;
                    } else {
                        memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                        goto gm_fdone;
                    }
                    void * t142 = gm_l0;
                    void * t143 = (void *)(((uint8_t *)t142) + 440);
                    void * t144 = gm_l0;
                    void * t145 = GM_LD(void *, (((uint8_t *)t144) + 384));
                    void * t146 = gm_l21;
                    gm_t88rcucg1b7uk t147 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t146));
                    gm_t88rcucg1b7uk t148 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t143, t145, t147);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t148;
                    {
                        {
                            {
                                void * t149 = gm_l5;
                                gm_t88rcucg1b7uk t150 = gm_l22;
                                gm_f_kind_jcnt4hm((void *)&gm_l60, t149, GM_CONV(gm_csguankko4lmhd, t150));
                            }
                            uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t152 = (uint8_t)(t151 == ((uint8_t)12ULL));
                            if (!t152) {
                                goto gm_lb11;
                            }
                            gm_b16_8 t153 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l60) + 8));
                            gm_l23 = t153;
                            uint8_t t154 = gm_l15;
                            if (t154) {
                                {
                                    uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                    gm_tfeab279c16rr t156 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)&F.l13));
                                    gm_f_numbered_error_07hll20((void *)&gm_l63, (void *)NULL, cx, NULL, &t156, t155);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    {
                                        uint8_t t157 = (uint8_t)((((uint8_t *)&gm_l63))[16] != 0);
                                        if (t157) {
                                            goto gm_lb13;
                                        }
                                        gm_l62 = ((uint8_t)1);
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    {
                                        gm_l62 = ((uint8_t)0);
                                        goto gm_lb12;
                                    }
gm_lb14:;
                                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 395, 63);
                                }
gm_lb12:;
                                uint8_t t158 = gm_l62;
                                gm_l61 = t158;
                            } else {
                                uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                uint64_t t160 = gm_l14;
                                uint8_t t161 = ((t159 == t160));
                                gm_l61 = t161;
                            }
                            uint8_t t162 = gm_l61;
                            if (!t162) {
                                goto gm_lb11;
                            }
                            void * t163 = gm_l0;
                            gm_t88rcucg1b7uk t164 = gm_l22;
                            gm_tl874t2atnlh3 t165 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 80));
                            uint32_t t166 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t163, t164, t165);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l24 = t166;
                            {
                                void * t167 = (void *)((uint8_t *)&F.l16);
                                uint32_t t168 = gm_l24;
                                void * t169 = gm_l21;
                                gm_ttggq7ng4kp3p t170;
                                GM_ST(uint32_t, (uint8_t *)&t170 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t170 + 0), t168);
                                GM_ST(void *, ((uint8_t *)&t170 + 8), t169);
                                gm_trcmmd12cefb1 t171;
                                GM_ST(uint8_t, (uint8_t *)&t171 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t171 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t171 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t171 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t171 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t171 + 8), t170);
                                gm_b0_1 t172 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t167, &t171);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            gm_l26 = ((uint64_t)0ULL);
                            uint64_t t173 = gm_l14;
                            gm_l25 = t173;
                            {
                                for (;;) {
                                    uint64_t t174 = gm_l26;
                                    uint64_t t175 = gm_l25;
                                    uint8_t t176 = (t174 < t175);
                                    if (!t176) {
                                        goto gm_lb15;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t177 = gm_l26;
                                                gm_l27 = t177;
                                                uint8_t t178 = gm_l15;
                                                if (t178) {
                                                    void * t179 = GM_LD(void *, (((uint8_t *)&F.l13) + 32));
                                                    uint64_t t180 = GM_LD(uint64_t, ((((uint8_t *)&F.l13) + 32) + 8));
                                                    uint64_t t181 = gm_l27;
                                                    if ((uintptr_t)t181 >= (uintptr_t)(t180)) gm_trap_index((uintptr_t)t181, t180, gm_src6d57grm686e3, 399, 38);
                                                    uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)t179) + (uintptr_t)t181 * 8));
                                                    gm_l28 = t182;
                                                } else {
                                                    uint64_t t183 = gm_l27;
                                                    gm_l28 = t183;
                                                }
                                                {
                                                    gm_t88rcucg1b7uk t184 = gm_l22;
                                                    uint32_t t185 = gm_l24;
                                                    gm_tl874t2atnlh3 t186 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 80));
                                                    gm_t2utdmquh0c0o t187;
                                                    memset(&t187, 0, sizeof t187);
                                                    GM_ST(uint8_t, ((uint8_t *)&t187 + 0), ((uint8_t)15ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t187 + 8), t185);
                                                    void * t188 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t184, &t187, t186);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l29 = t188;
                                                }
                                                {
                                                    void * t189 = (void *)((uint8_t *)&F.l17);
                                                    void * t190 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                    uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                    uint64_t t192 = gm_l28;
                                                    if ((uintptr_t)t192 >= (uintptr_t)(t191)) gm_trap_index((uintptr_t)t192, t191, gm_src6d57grm686e3, 401, 36);
                                                    gm_t88rcucg1b7uk t193 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t190) + (uintptr_t)t192 * 4));
                                                    void * t194 = gm_l29;
                                                    uint64_t t195 = gm_l28;
                                                    if (!((uint64_t)(t195) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src6d57grm686e3, 401, 60);
                                                    uint32_t t196 = (uint32_t)t195;
                                                    gm_tbl8il92l97ut t197;
                                                    GM_ST(uint32_t, (uint8_t *)&t197 + 12, 0);
                                                    GM_ST(void *, ((uint8_t *)&t197 + 0), t194);
                                                    GM_ST(uint32_t, ((uint8_t *)&t197 + 8), t196);
                                                    gm_tl874t2atnlh3 t198 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 80));
                                                    gm_t2utdmquh0c0o t199;
                                                    memset(&t199, 0, sizeof t199);
                                                    GM_ST(uint8_t, ((uint8_t *)&t199 + 0), ((uint8_t)19ULL));
                                                    GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t199 + 8), t197);
                                                    void * t200 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t193, &t199, t198);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t201 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t189, &(*(gm_tu9od693vb52r *)((uint8_t *)t200)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb18;
                                            }
gm_lb19:;
                                            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 398, 13);
                                        }
gm_lb18:;
                                    }
gm_lb17:;
                                    uint64_t t202 = gm_l26;
                                    uint64_t t203 = (uint64_t)((uint64_t)t202 + (uint64_t)((uint64_t)1ULL));
                                    gm_l26 = t203;
                                }
                            }
gm_lb15:;
                            goto gm_lb10;
                        }
gm_lb11:;
                        void * t204 = gm_l5;
                        gm_t88rcucg1b7uk t205 = gm_l22;
                        uint8_t t206 = gm_f_is_error_8k27gd1(t204, GM_CONV(gm_csguankko4lmhd, t205));
                        if (t206) {
                            memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                            goto gm_fdone;
                        } else {
                            uint8_t t207 = gm_l15;
                            if (t207) {
                                {
                                    {
                                        {
                                            void * t208 = gm_l5;
                                            gm_t88rcucg1b7uk t209 = gm_l22;
                                            gm_f_kind_jcnt4hm((void *)&gm_l64, t208, GM_CONV(gm_csguankko4lmhd, t209));
                                        }
                                        uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l64) + 0));
                                        uint8_t t211 = (uint8_t)(t210 == ((uint8_t)12ULL));
                                        if (!t211) {
                                            goto gm_lb21;
                                        }
                                        gm_b16_8 t212 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l64) + 8));
                                        gm_l30 = t212;
                                        {
                                            void * t213 = gm_l0;
                                            gm_tl874t2atnlh3 t214 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 80));
                                            uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                            gm_tfeab279c16rr t216 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)&F.l13));
                                            gm_f_numbered_error_07hll20((void *)&gm_l66, (void *)NULL, cx, NULL, &t216, t215);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t217 = (uint8_t)((((uint8_t *)&gm_l66))[16] != 0);
                                            if (t217) {
                                                gm_b16_8 t218 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l66));
                                                gm_l65 = t218;
                                            } else {
                                                gm_b16_8 t219;
                                                GM_ST(void *, (uint8_t *)&t219, (void *)(gm_sr4qbrk6tlgaa));
                                                GM_ST(uintptr_t, (uint8_t *)&t219 + 8, (uintptr_t)(0));
                                                gm_l65 = t219;
                                            }
                                            gm_b16_8 t220 = gm_l65;
                                            gm_b0_1 t221 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t213, t214, t220);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    void * t222 = gm_l0;
                                    gm_tl874t2atnlh3 t223 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 80));
                                    void * t224 = gm_l0;
                                    gm_t88rcucg1b7uk t225 = gm_l20;
                                    gm_b16_8 t226 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t224, t225);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tnpifv20irnph t227;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t227 + 0), t226);
                                    gm_b16_8 t228 = gm_f_format_les73rv((void *)NULL, cx, NULL, t227);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&t228));
                                    gm_b0_1 t230 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t222, t223, t229);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
gm_lb20:;
                                memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                                goto gm_fdone;
                            } else {
                                {
                                    void * t231 = gm_l0;
                                    gm_tl874t2atnlh3 t232 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 80));
                                    uint64_t t233 = gm_l14;
                                    gm_b16_8 t234 = gm_f_placeholders_text_rtvia6b((void *)NULL, cx, NULL, t233);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t235 = gm_l14;
                                    void * t236 = gm_l0;
                                    gm_t88rcucg1b7uk t237 = gm_l20;
                                    gm_b16_8 t238 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t236, t237);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tq3m5qgvkpje8 t239;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t239 + 0), t234);
                                    GM_ST(uint64_t, ((uint8_t *)&t239 + 16), t235);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t239 + 24), t238);
                                    gm_b16_8 t240 = gm_f_format_k6j7893((void *)NULL, cx, NULL, &t239);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t241 = GM_LD(gm_b16_8, ((uint8_t *)&t240));
                                    gm_b0_1 t242 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t231, t232, t241);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                                    goto gm_fdone;
                                }
                            }
                        }
                    }
gm_lb10:;
                    goto gm_lb8;
                }
gm_lb9:;
            }
            {
                gm_trqfvmjtt4sij t243;
                gm_f_list_vp1djv1((void *)&t243, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l31 = t243;
                gm_b16_8 t244 = gm_l3;
                gm_l32 = t244;
                gm_l33 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t245 = gm_l33;
                        uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                        uint8_t t247 = (t245 < t246);
                        if (!t247) {
                            goto gm_lb22;
                        }
                        {
                            void * t248 = GM_LD(void *, ((uint8_t *)&gm_l32));
                            uint64_t t249 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                            uint64_t t250 = gm_l33;
                            {
                                {
                                    memmove(((uint8_t *)&F.l34), (((uint8_t *)t248) + (uintptr_t)t250 * 152), 152);
                                    {
                                        {
                                            uint8_t t251 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 0));
                                            uint8_t t252 = (uint8_t)(t251 == ((uint8_t)0ULL));
                                            if (!t252) {
                                                goto gm_lb28;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l35), (((uint8_t *)&F.l34) + 8), 96);
                                            }
                                            {
                                                void * t253 = (void *)((uint8_t *)&F.l31);
                                                gm_b0_1 t254 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t253, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l35)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb27;
                                        }
gm_lb28:;
                                        void * t255 = gm_l0;
                                        gm_tl874t2atnlh3 t256 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l34) + 136));
                                        gm_b16_8 t257;
                                        GM_ST(void *, (uint8_t *)&t257, (void *)(gm_smom6v4b4s28c));
                                        GM_ST(uintptr_t, (uint8_t *)&t257 + 8, (uintptr_t)(51));
                                        gm_b0_1 t258 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t255, t256, t257);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                                        goto gm_fdone;
                                    }
gm_lb27:;
                                    goto gm_lb25;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 418, 9);
                            }
gm_lb25:;
                        }
gm_lb24:;
                        uint64_t t259 = gm_l33;
                        uint64_t t260 = (uint64_t)((uint64_t)t259 + (uint64_t)((uint64_t)1ULL));
                        gm_l33 = t260;
                    }
                }
gm_lb22:;
                uint8_t t261 = gm_l15;
                if (t261) {
                    {
                        {
                            {
                                uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                                gm_tfeab279c16rr t263 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)&F.l13));
                                gm_f_numbered_error_07hll20((void *)&gm_l67, (void *)NULL, cx, NULL, &t263, t262);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t264 = (uint8_t)((((uint8_t *)&gm_l67))[16] != 0);
                            if (!t264) {
                                goto gm_lb30;
                            }
                            gm_b16_8 t265 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l67));
                            gm_l36 = t265;
                            void * t266 = gm_l0;
                            gm_tl874t2atnlh3 t267 = gm_l4;
                            gm_b16_8 t268 = gm_l36;
                            gm_b0_1 t269 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t266, t267, t268);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                                goto gm_fdone;
                            }
                        }
gm_lb30:;
                    }
gm_lb29:;
                    gm_trqfvmjtt4sij t270;
                    gm_f_list_vp1djv1_2((void *)&t270, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l37 = t270;
                    gm_l39 = ((uint64_t)0ULL);
                    uint64_t t271 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                    gm_l38 = t271;
                    {
                        for (;;) {
                            uint64_t t272 = gm_l39;
                            uint64_t t273 = gm_l38;
                            uint8_t t274 = (t272 < t273);
                            if (!t274) {
                                goto gm_lb31;
                            }
                            {
                                {
                                    {
                                        uint64_t t275 = gm_l39;
                                        gm_l40 = t275;
                                        void * t276 = gm_l0;
                                        void * t277 = GM_LD(void *, ((uint8_t *)&F.l31));
                                        uint64_t t278 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                                        uint64_t t279 = gm_l40;
                                        if ((uintptr_t)t279 >= (uintptr_t)(t278)) gm_trap_index((uintptr_t)t279, t278, gm_src6d57grm686e3, 434, 31);
                                        void * t280 = (void *)(((uint8_t *)t277) + (uintptr_t)t279 * 96);
                                        gm_tkn42u7na3t81 t281;
                                        memset(&t281, 0, sizeof t281);
                                        void * t282 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t276, t280, t281);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l41 = t282;
                                        void * t283 = (void *)((uint8_t *)&F.l37);
                                        void * t284 = gm_l0;
                                        void * t285 = gm_l41;
                                        void * t286 = (void *)((uint8_t *)&F.l16);
                                        void * t287 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t284, t285, t286);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t288 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t283, &(*(gm_tu9od693vb52r *)((uint8_t *)t287)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 433, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t289 = gm_l39;
                            uint64_t t290 = (uint64_t)((uint64_t)t289 + (uint64_t)((uint64_t)1ULL));
                            gm_l39 = t290;
                        }
                    }
gm_lb31:;
                    gm_b16_8 t291 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 32));
                    gm_l42 = t291;
                    gm_l43 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t292 = gm_l43;
                            uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                            uint8_t t294 = (t292 < t293);
                            if (!t294) {
                                goto gm_lb36;
                            }
                            {
                                void * t295 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                uint64_t t297 = gm_l43;
                                {
                                    {
                                        uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)t295) + (uintptr_t)t297 * 8));
                                        gm_l44 = t298;
                                        void * t299 = (void *)((uint8_t *)&F.l17);
                                        void * t300 = GM_LD(void *, ((uint8_t *)&F.l37));
                                        uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&F.l37) + 8));
                                        uint64_t t302 = gm_l44;
                                        if ((uintptr_t)t302 >= (uintptr_t)(t301)) gm_trap_index((uintptr_t)t302, t301, gm_src6d57grm686e3, 437, 52);
                                        gm_b0_1 t303 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t299, &(*(gm_tu9od693vb52r *)(((uint8_t *)t300) + (uintptr_t)t302 * 88)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb39;
                                    }
gm_lb40:;
                                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 437, 13);
                                }
gm_lb39:;
                            }
gm_lb38:;
                            uint64_t t304 = gm_l43;
                            uint64_t t305 = (uint64_t)((uint64_t)t304 + (uint64_t)((uint64_t)1ULL));
                            gm_l43 = t305;
                        }
                    }
gm_lb36:;
                } else {
                    uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                    uint64_t t307 = gm_l14;
                    uint8_t t308 = (!(t306 == t307));
                    if (t308) {
                        uint64_t t309 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                        uint8_t t310 = ((t309 == ((uint64_t)1ULL)));
                        if (t310) {
                            gm_b16_8 t311;
                            GM_ST(void *, (uint8_t *)&t311, (void *)(gm_scne9acm49p4h));
                            GM_ST(uintptr_t, (uint8_t *)&t311 + 8, (uintptr_t)(10));
                            gm_l45 = t311;
                        } else {
                            uint64_t t312 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                            gm_t4ce0jd3tdro4 t313;
                            GM_ST(uint64_t, ((uint8_t *)&t313 + 0), t312);
                            gm_b16_8 t314 = gm_f_format_td6patj((void *)NULL, cx, NULL, t313);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t315 = GM_LD(gm_b16_8, ((uint8_t *)&t314));
                            gm_l45 = t315;
                        }
                        {
                            void * t316 = gm_l0;
                            gm_tl874t2atnlh3 t317 = gm_l4;
                            uint64_t t318 = gm_l14;
                            gm_b16_8 t319 = gm_f_placeholders_text_rtvia6b((void *)NULL, cx, NULL, t318);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t320 = gm_l45;
                            gm_t6j6smj7qoctu t321;
                            GM_ST(gm_b16_8, ((uint8_t *)&t321 + 0), t319);
                            GM_ST(gm_b16_8, ((uint8_t *)&t321 + 16), t320);
                            gm_b16_8 t322 = gm_f_format_2h4f9a5((void *)NULL, cx, NULL, &t321);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t323 = GM_LD(gm_b16_8, ((uint8_t *)&t322));
                            gm_b0_1 t324 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t316, t317, t323);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                            goto gm_fdone;
                        }
                    }
                }
            }
            {
                uint8_t t325 = gm_l15;
                uint8_t t326 = (uint8_t)!t325;
                if (t326) {
                    gm_l47 = ((uint64_t)0ULL);
                    uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                    gm_l46 = t327;
                    {
                        for (;;) {
                            uint64_t t328 = gm_l47;
                            uint64_t t329 = gm_l46;
                            uint8_t t330 = (t328 < t329);
                            if (!t330) {
                                goto gm_lb41;
                            }
                            {
                                {
                                    {
                                        uint64_t t331 = gm_l47;
                                        gm_l48 = t331;
                                        void * t332 = (void *)((uint8_t *)&F.l17);
                                        void * t333 = gm_l0;
                                        void * t334 = GM_LD(void *, ((uint8_t *)&F.l31));
                                        uint64_t t335 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                                        uint64_t t336 = gm_l48;
                                        if ((uintptr_t)t336 >= (uintptr_t)(t335)) gm_trap_index((uintptr_t)t336, t335, gm_src6d57grm686e3, 444, 57);
                                        void * t337 = (void *)(((uint8_t *)t334) + (uintptr_t)t336 * 96);
                                        gm_tkn42u7na3t81 t338;
                                        memset(&t338, 0, sizeof t338);
                                        void * t339 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t333, t337, t338);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t340 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t332, &(*(gm_tu9od693vb52r *)((uint8_t *)t339)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb44;
                                    }
gm_lb45:;
                                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 444, 13);
                                }
gm_lb44:;
                            }
gm_lb43:;
                            uint64_t t341 = gm_l47;
                            uint64_t t342 = (uint64_t)((uint64_t)t341 + (uint64_t)((uint64_t)1ULL));
                            gm_l47 = t342;
                        }
                    }
gm_lb41:;
                }
            }
        }
gm_lb8:;
    }
    {
        gm_l50 = ((uint64_t)0ULL);
        uint64_t t343 = gm_l14;
        gm_l49 = t343;
        {
            for (;;) {
                uint64_t t344 = gm_l50;
                uint64_t t345 = gm_l49;
                uint8_t t346 = (t344 < t345);
                if (!t346) {
                    goto gm_lb46;
                }
                {
                    {
                        {
                            uint64_t t347 = gm_l50;
                            gm_l51 = t347;
                            void * t348 = GM_LD(void *, (((uint8_t *)&F.l13) + 16));
                            uint64_t t349 = GM_LD(uint64_t, ((((uint8_t *)&F.l13) + 16) + 8));
                            uint64_t t350 = gm_l51;
                            void * t351 = (void *)(((uint8_t *)t348) + (uintptr_t)t350 * 24);
                            gm_l52 = t351;
                            void * t352 = gm_l52;
                            uint8_t t353 = gm_f_is_default_spec_cdd8jng(t352);
                            if (t353) {
                                goto gm_lb48;
                            }
                            void * t354 = GM_LD(void *, ((uint8_t *)&F.l17));
                            uint64_t t355 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                            uint64_t t356 = gm_l51;
                            if ((uintptr_t)t356 >= (uintptr_t)(t355)) gm_trap_index((uintptr_t)t356, t355, gm_src6d57grm686e3, 450, 15);
                            void * t357 = (void *)(((uint8_t *)t354) + (uintptr_t)t356 * 88);
                            gm_l53 = t357;
                            void * t358 = gm_l52;
                            gm_t9qkh0rsooc8d t359 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t358) + 20));
                            uint8_t t360 = GM_LD(uint8_t, (((uint8_t *)&t359) + 0));
                            uint8_t t361 = (uint8_t)((t360 == ((uint8_t)5ULL)));
                            gm_t9qkh0rsooc8d t362;
                            GM_ST(uint8_t, ((uint8_t *)&t362 + 0), ((uint8_t)5ULL));
                            if (t361) {
                                gm_l68 = ((uint8_t)1);
                            } else {
                                void * t363 = gm_l52;
                                {
                                    {
                                        uint8_t t364 = (uint8_t)(((((uint8_t *)t363) + 12))[4] != 0);
                                        if (t364) {
                                            goto gm_lb52;
                                        }
                                        gm_l69 = ((uint8_t)0);
                                        goto gm_lb51;
                                    }
gm_lb52:;
                                    {
                                        gm_l69 = ((uint8_t)1);
                                        goto gm_lb51;
                                    }
gm_lb53:;
                                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 452, 45);
                                }
gm_lb51:;
                                uint8_t t365 = gm_l69;
                                gm_l68 = t365;
                            }
                            uint8_t t366 = gm_l68;
                            gm_l54 = t366;
                            {
                                {
                                    uint8_t t367 = gm_l54;
                                    if (!t367) {
                                        goto gm_lb55;
                                    }
                                    void * t368 = gm_l0;
                                    void * t369 = (void *)(((uint8_t *)t368) + 440);
                                    void * t370 = gm_l5;
                                    void * t371 = gm_l53;
                                    gm_t88rcucg1b7uk t372 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t371));
                                    gm_taari1s0m51a7 t373 = gm_f_var_kind_1sl5sig((void *)NULL, cx, NULL, t369, t370, t372);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t9qkh0rsooc8d t374;
                                    GM_ST(uint8_t, ((uint8_t *)&t374 + 0), ((uint8_t)0ULL));
                                    gm_taari1s0m51a7 t375;
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t375), t374);
                                    ((uint8_t *)&t375)[1] = 1;
                                    uint8_t t376 = (gm_eq5307j5k9ms(((uint8_t *)&t373), ((uint8_t *)&t375)));
                                    if (!t376) {
                                        goto gm_lb55;
                                    }
                                    void * t377 = gm_l0;
                                    void * t378 = (void *)(((uint8_t *)t377) + 440);
                                    void * t379 = gm_l5;
                                    void * t380 = gm_l53;
                                    gm_t88rcucg1b7uk t381 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t380));
                                    void * t382 = gm_l5;
                                    gm_tlehlk3mrhb8h t383;
                                    memset(&t383, 0, sizeof t383);
                                    GM_ST(uint8_t, ((uint8_t *)&t383 + 0), ((uint8_t)3ULL));
                                    GM_ST(uint16_t, ((uint8_t *)&t383 + 8), ((uint16_t)64ULL));
                                    gm_t88rcucg1b7uk t384 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t382, &t383);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t9qkh0rsooc8d t385 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t378, t379, t381, t384);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb54;
                                }
gm_lb55:;
                            }
gm_lb54:;
                            void * t386 = gm_l0;
                            void * t387 = gm_l53;
                            gm_t88rcucg1b7uk t388 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t387));
                            void * t389 = gm_l53;
                            gm_tl874t2atnlh3 t390 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t389) + 72));
                            gm_t88rcucg1b7uk t391 = gm_f_settle_h9ikvs5((void *)NULL, cx, NULL, t386, t388, t390);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l55 = t391;
                            void * t392 = gm_l5;
                            gm_t88rcucg1b7uk t393 = gm_l55;
                            uint8_t t394 = gm_f_has_param_u9t0efs(t392, GM_CONV(gm_csguankko4lmhd, t393));
                            if (t394) {
                                goto gm_lb48;
                            }
                            {
                                {
                                    void * t395 = gm_l0;
                                    void * t396 = GM_LD(void *, (((uint8_t *)t395) + 384));
                                    void * t397 = gm_l52;
                                    gm_t88rcucg1b7uk t398 = gm_l55;
                                    gm_f_check_spec_4vp7jhg((void *)&gm_l70, (void *)NULL, cx, NULL, t396, t397, t398);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t399 = (uint8_t)((((uint8_t *)&gm_l70))[16] != 0);
                                    if (!t399) {
                                        goto gm_lb57;
                                    }
                                    gm_b16_8 t400 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l70));
                                    gm_l56 = t400;
                                    void * t401 = gm_l0;
                                    void * t402 = gm_l53;
                                    gm_tl874t2atnlh3 t403 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t402) + 72));
                                    gm_b16_8 t404 = gm_l56;
                                    gm_b0_1 t405 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t401, t403, t404);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb56;
                                }
gm_lb57:;
                            }
gm_lb56:;
                            goto gm_lb49;
                        }
gm_lb50:;
                        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 447, 5);
                    }
gm_lb49:;
                }
gm_lb48:;
                uint64_t t406 = gm_l50;
                uint64_t t407 = (uint64_t)((uint64_t)t406 + (uint64_t)((uint64_t)1ULL));
                gm_l50 = t407;
            }
        }
gm_lb46:;
    }
    {
        gm_b16_8 t408 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
        gm_b16_8 t409 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 16));
        gm_b16_8 t410 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
        gm_b16_8 t411 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
        gm_t0uuhaljsf410 t412;
        GM_ST(gm_b16_8, ((uint8_t *)&t412 + 0), t408);
        GM_ST(gm_b16_8, ((uint8_t *)&t412 + 16), t409);
        GM_ST(gm_b16_8, ((uint8_t *)&t412 + 32), t410);
        GM_ST(gm_b16_8, ((uint8_t *)&t412 + 48), t411);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out) + 65, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out) + 66, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out) + 68, 0);
        GM_ST(gm_t0uuhaljsf410, ((uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out)), t412);
        ((uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out))[64] = 1;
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
__attribute__((aligned(4))) void gm_f_template_args_vf1gdn1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_template_args_vf1gdn1 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* bytes */
    gm_tl874t2atnlh3 gm_l2; /* template_span */
    gm_b16_8 gm_l3; /* rest */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_tj64ui6kruni6 gm_l7; /* err */
    uint64_t gm_l9; /* at */
    gm_b16_8 gm_l10; /* text */
    uint64_t gm_l11; /* off */
    uint32_t gm_l12; /* lo */
    uint64_t gm_l14; /* n */
    uint8_t gm_l15; /* numbered */
    void * gm_l19; /* v0 */
    gm_t88rcucg1b7uk gm_l20; /* written */
    void * gm_l21; /* v */
    gm_t88rcucg1b7uk gm_l22; /* t */
    gm_b16_8 gm_l23; /* elems */
    uint32_t gm_l24; /* tmp */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* i */
    uint64_t gm_l28; /* at */
    void * gm_l29; /* base */
    gm_b16_8 gm_l30; /* elems */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    gm_b16_8 gm_l36; /* msg */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    uint64_t gm_l40; /* k */
    void * gm_l41; /* v */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint64_t gm_l44; /* ix */
    gm_b16_8 gm_l45; /* given */
    uint64_t gm_l46; /* <tmp> */
    uint64_t gm_l47; /* <tmp> */
    uint64_t gm_l48; /* k */
    uint64_t gm_l49; /* <tmp> */
    uint64_t gm_l50; /* <tmp> */
    uint64_t gm_l51; /* k */
    void * gm_l52; /* spec */
    void * gm_l53; /* v */
    uint8_t gm_l54; /* wants_float */
    gm_t88rcucg1b7uk gm_l55; /* t */
    gm_b16_8 gm_l56; /* msg */
    GM_STACK_CHECK(&F, 4054u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t1jll27j7ae34 gm_l57;
    gm_tf5srh4mp4b3i gm_l58;
    void * gm_l59;
    gm_tlehlk3mrhb8h gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    gm_th2lqbo77pvsc gm_l63;
    gm_tlehlk3mrhb8h gm_l64;
    gm_b16_8 gm_l65;
    gm_th2lqbo77pvsc gm_l66;
    gm_th2lqbo77pvsc gm_l67;
    uint8_t gm_l68;
    uint8_t gm_l69;
    gm_th2lqbo77pvsc gm_l70;
    {
        void * t59 = gm_l0;
        void * t60 = GM_LD(void *, (((uint8_t *)t59) + 384));
        void * t61 = (void *)(((uint8_t *)t60) + 8);
        gm_l5 = t61;
        gm_b16_8 t62 = gm_l1;
        gm_f_parse_template_rlpl2k8_sso7d0d((void *)&gm_l57, (void *)NULL, cx, NULL, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l57) + 0));
                uint8_t t64 = (uint8_t)(t63 == ((uint8_t)0ULL));
                if (!t64) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l57) + 8), 48);
                }
                {
                    memmove(((uint8_t *)&F.l13), ((uint8_t *)&F.l6), 48);
                }
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&gm_l57) + 0));
                uint8_t t66 = (uint8_t)(t65 == ((uint8_t)1ULL));
                if (!t66) {
                    goto gm_lb3;
                }
                {
                    memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l57) + 8), 32);
                }
                {
                    gm_tl874t2atnlh3 t67 = gm_l2;
                    gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                    gm_tnpifv20irnph t69;
                    GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t68);
                    gm_b16_8 t70 = gm_f_format_68lf2sm_sso7d0d((void *)NULL, cx, NULL, t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
                    gm_t4gut2c9fj1kt t72;
                    gm_f_error_s6hn871_sso7d0d((void *)&t72, (void *)NULL, cx, NULL, t67, t71);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l8 = t72;
                }
                {
                    {
                        uint8_t t73 = (uint8_t)(((((uint8_t *)&gm_l7) + 16))[8] != 0);
                        if (!t73) {
                            goto gm_lb5;
                        }
                        uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 16));
                        gm_l9 = t74;
                        void * t75 = gm_l0;
                        void * t76 = GM_LD(void *, (((uint8_t *)t75) + 384));
                        void * t77 = GM_LD(void *, ((uint8_t *)t76));
                        void * t78 = GM_LD(void *, ((uint8_t *)t77));
                        uint32_t t79 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                        void * t80 = gm_f_file_o15fqku(t78, t79);
                        void * t81 = GM_LD(void *, (((uint8_t *)t80) + 16));
                        uint64_t t82 = GM_LD(uint64_t, ((((uint8_t *)t80) + 16) + 8));
                        uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
                        uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t85 = (uintptr_t)t83;
                        uint64_t t86 = (uintptr_t)t84;
                        if (t85 > t86 || t86 > (uintptr_t)t82) gm_trap_slice(t85, t86, t82, gm_src6d57grm686e3, 375, 25);
                        uint64_t t87 = ((uintptr_t)t84) - (uintptr_t)t83;
                        gm_b16_8 t88;
                        GM_ST(void *, (uint8_t *)&t88, (void *)(((uint8_t *)t81 + (uintptr_t)t83 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(t87));
                        gm_l10 = t88;
                        {
                            {
                                gm_b16_8 t89 = gm_l10;
                                uint64_t t90 = gm_l9;
                                gm_tf5srh4mp4b3i t91 = gm_f_source_offset_of_vlcjdq6(t89, t90);
                                gm_l58 = t91;
                                uint8_t t92 = (uint8_t)((((uint8_t *)&gm_l58))[8] != 0);
                                if (!t92) {
                                    goto gm_lb7;
                                }
                                uint64_t t93 = GM_LD(uint64_t, ((uint8_t *)&gm_l58));
                                gm_l11 = t93;
                                uint32_t t94 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
                                uint64_t t95 = gm_l11;
                                if (!((uint64_t)(t95) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src6d57grm686e3, 377, 46);
                                uint32_t t96 = (uint32_t)t95;
                                uint32_t r97; bool o98 = __builtin_add_overflow(t94, t96, &r97);
                                if (o98) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 377, 27);
                                uint32_t t99 = r97;
                                gm_l12 = t99;
                                void * t100 = (void *)((uint8_t *)&F.l8);
                                gm_b16_8 t101;
                                GM_ST(void *, (uint8_t *)&t101, (void *)(gm_s4087kcl9bpus));
                                GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(28));
                                uint32_t t102 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                                uint32_t t103 = gm_l12;
                                uint32_t t104 = gm_l12;
                                uint32_t r105; bool o106 = __builtin_add_overflow(t104, ((uint32_t)1ULL), &r105);
                                if (o106) gm_trap("integer overflow in `+`", gm_src6d57grm686e3, 378, 113);
                                uint32_t t107 = r105;
                                gm_tl874t2atnlh3 t108;
                                GM_ST(uint32_t, ((uint8_t *)&t108 + 0), t102);
                                GM_ST(uint32_t, ((uint8_t *)&t108 + 4), t103);
                                GM_ST(uint32_t, ((uint8_t *)&t108 + 8), t107);
                                gm_b16_8 t109;
                                GM_ST(void *, (uint8_t *)&t109, (void *)(gm_s6of1cedjphs7));
                                GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(2));
                                gm_b0_1 t110 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t100, t101, t108, t109);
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
                }
gm_lb4:;
                {
                    void * t111 = gm_l0;
                    void * t112 = GM_LD(void *, (((uint8_t *)t111) + 384));
                    gm_b0_1 t113 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t112, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                    goto gm_fdone;
                }
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 369, 15);
        }
gm_lb1:;
    }
    {
        memmove(((uint8_t *)&F.l13), ((uint8_t *)&F.l13), 48);
        uint64_t t114 = GM_LD(uint64_t, ((((uint8_t *)&F.l13) + 16) + 8));
        gm_l14 = t114;
        uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)&F.l13) + 32) + 8));
        uint8_t t116 = (t115 > ((uint64_t)0ULL));
        gm_l15 = t116;
        gm_trqfvmjtt4sij t117;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t117, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t117;
        gm_trqfvmjtt4sij t118;
        gm_f_list_vp1djv1_2_sso7d0d((void *)&t118, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l17 = t118;
        {
            {
                {
                    uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t120 = ((t119 == ((uint64_t)1ULL)));
                    if (!t120) {
                        goto gm_lb9;
                    }
                    void * t121 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t122)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t122, gm_src6d57grm686e3, 389, 39);
                    uint8_t t123 = GM_LD(uint8_t, ((((uint8_t *)t121) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                    uint8_t t124 = (uint8_t)(t123 == ((uint8_t)2ULL));
                    if (!t124) {
                        goto gm_lb9;
                    }
                    memmove(((uint8_t *)&F.l18), ((((uint8_t *)t121) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                    void * t125 = gm_l0;
                    void * t126 = (void *)((uint8_t *)&F.l18);
                    gm_tkn42u7na3t81 t127;
                    memset(&t127, 0, sizeof t127);
                    void * t128 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t125, t126, t127);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t128;
                    void * t129 = gm_l0;
                    void * t130 = (void *)(((uint8_t *)t129) + 440);
                    void * t131 = gm_l0;
                    void * t132 = GM_LD(void *, (((uint8_t *)t131) + 384));
                    void * t133 = gm_l19;
                    gm_t88rcucg1b7uk t134 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t133));
                    gm_t88rcucg1b7uk t135 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t130, t132, t134);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l20 = t135;
                    void * t136 = gm_l0;
                    void * t137 = gm_l19;
                    gm_tl874t2atnlh3 t138 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 80));
                    void * t139 = gm_f_elements_tuple_gdm5n6q_sso7d0d((void *)NULL, cx, NULL, t136, t137, t138);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l59 = t139;
                    uint8_t t140 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l59)) != 0);
                    if (t140) {
                        void * t141 = GM_LD(void *, ((uint8_t *)&gm_l59));
                        gm_l21 = t141;
                    } else {
                        memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                        goto gm_fdone;
                    }
                    void * t142 = gm_l0;
                    void * t143 = (void *)(((uint8_t *)t142) + 440);
                    void * t144 = gm_l0;
                    void * t145 = GM_LD(void *, (((uint8_t *)t144) + 384));
                    void * t146 = gm_l21;
                    gm_t88rcucg1b7uk t147 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t146));
                    gm_t88rcucg1b7uk t148 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t143, t145, t147);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t148;
                    {
                        {
                            {
                                void * t149 = gm_l5;
                                gm_t88rcucg1b7uk t150 = gm_l22;
                                gm_f_kind_jcnt4hm((void *)&gm_l60, t149, GM_CONV(gm_csguankko4lmhd, t150));
                            }
                            uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t152 = (uint8_t)(t151 == ((uint8_t)12ULL));
                            if (!t152) {
                                goto gm_lb11;
                            }
                            gm_b16_8 t153 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l60) + 8));
                            gm_l23 = t153;
                            uint8_t t154 = gm_l15;
                            if (t154) {
                                {
                                    uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                    gm_tfeab279c16rr t156 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)&F.l13));
                                    gm_f_numbered_error_07hll20_sso7d0d((void *)&gm_l63, (void *)NULL, cx, NULL, &t156, t155);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    {
                                        uint8_t t157 = (uint8_t)((((uint8_t *)&gm_l63))[16] != 0);
                                        if (t157) {
                                            goto gm_lb13;
                                        }
                                        gm_l62 = ((uint8_t)1);
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    {
                                        gm_l62 = ((uint8_t)0);
                                        goto gm_lb12;
                                    }
gm_lb14:;
                                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 395, 63);
                                }
gm_lb12:;
                                uint8_t t158 = gm_l62;
                                gm_l61 = t158;
                            } else {
                                uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                uint64_t t160 = gm_l14;
                                uint8_t t161 = ((t159 == t160));
                                gm_l61 = t161;
                            }
                            uint8_t t162 = gm_l61;
                            if (!t162) {
                                goto gm_lb11;
                            }
                            void * t163 = gm_l0;
                            gm_t88rcucg1b7uk t164 = gm_l22;
                            gm_tl874t2atnlh3 t165 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 80));
                            uint32_t t166 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t163, t164, t165);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l24 = t166;
                            {
                                void * t167 = (void *)((uint8_t *)&F.l16);
                                uint32_t t168 = gm_l24;
                                void * t169 = gm_l21;
                                gm_ttggq7ng4kp3p t170;
                                GM_ST(uint32_t, (uint8_t *)&t170 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t170 + 0), t168);
                                GM_ST(void *, ((uint8_t *)&t170 + 8), t169);
                                gm_trcmmd12cefb1 t171;
                                GM_ST(uint8_t, (uint8_t *)&t171 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t171 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t171 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t171 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t171 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t171 + 8), t170);
                                gm_b0_1 t172 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t167, &t171);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            gm_l26 = ((uint64_t)0ULL);
                            uint64_t t173 = gm_l14;
                            gm_l25 = t173;
                            {
                                for (;;) {
                                    uint64_t t174 = gm_l26;
                                    uint64_t t175 = gm_l25;
                                    uint8_t t176 = (t174 < t175);
                                    if (!t176) {
                                        goto gm_lb15;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t177 = gm_l26;
                                                gm_l27 = t177;
                                                uint8_t t178 = gm_l15;
                                                if (t178) {
                                                    void * t179 = GM_LD(void *, (((uint8_t *)&F.l13) + 32));
                                                    uint64_t t180 = GM_LD(uint64_t, ((((uint8_t *)&F.l13) + 32) + 8));
                                                    uint64_t t181 = gm_l27;
                                                    if ((uintptr_t)t181 >= (uintptr_t)(t180)) gm_trap_index((uintptr_t)t181, t180, gm_src6d57grm686e3, 399, 38);
                                                    uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)t179) + (uintptr_t)t181 * 8));
                                                    gm_l28 = t182;
                                                } else {
                                                    uint64_t t183 = gm_l27;
                                                    gm_l28 = t183;
                                                }
                                                {
                                                    gm_t88rcucg1b7uk t184 = gm_l22;
                                                    uint32_t t185 = gm_l24;
                                                    gm_tl874t2atnlh3 t186 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 80));
                                                    gm_t2utdmquh0c0o t187;
                                                    memset(&t187, 0, sizeof t187);
                                                    GM_ST(uint8_t, ((uint8_t *)&t187 + 0), ((uint8_t)15ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t187 + 8), t185);
                                                    void * t188 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t184, &t187, t186);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l29 = t188;
                                                }
                                                {
                                                    void * t189 = (void *)((uint8_t *)&F.l17);
                                                    void * t190 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                    uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                    uint64_t t192 = gm_l28;
                                                    if ((uintptr_t)t192 >= (uintptr_t)(t191)) gm_trap_index((uintptr_t)t192, t191, gm_src6d57grm686e3, 401, 36);
                                                    gm_t88rcucg1b7uk t193 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t190) + (uintptr_t)t192 * 4));
                                                    void * t194 = gm_l29;
                                                    uint64_t t195 = gm_l28;
                                                    if (!((uint64_t)(t195) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src6d57grm686e3, 401, 60);
                                                    uint32_t t196 = (uint32_t)t195;
                                                    gm_tbl8il92l97ut t197;
                                                    GM_ST(uint32_t, (uint8_t *)&t197 + 12, 0);
                                                    GM_ST(void *, ((uint8_t *)&t197 + 0), t194);
                                                    GM_ST(uint32_t, ((uint8_t *)&t197 + 8), t196);
                                                    gm_tl874t2atnlh3 t198 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 80));
                                                    gm_t2utdmquh0c0o t199;
                                                    memset(&t199, 0, sizeof t199);
                                                    GM_ST(uint8_t, ((uint8_t *)&t199 + 0), ((uint8_t)19ULL));
                                                    GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t199 + 8), t197);
                                                    void * t200 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t193, &t199, t198);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t201 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t189, &(*(gm_tu9od693vb52r *)((uint8_t *)t200)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb18;
                                            }
gm_lb19:;
                                            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 398, 13);
                                        }
gm_lb18:;
                                    }
gm_lb17:;
                                    uint64_t t202 = gm_l26;
                                    uint64_t t203 = (uint64_t)((uint64_t)t202 + (uint64_t)((uint64_t)1ULL));
                                    gm_l26 = t203;
                                }
                            }
gm_lb15:;
                            goto gm_lb10;
                        }
gm_lb11:;
                        void * t204 = gm_l5;
                        gm_t88rcucg1b7uk t205 = gm_l22;
                        uint8_t t206 = gm_f_is_error_8k27gd1(t204, GM_CONV(gm_csguankko4lmhd, t205));
                        if (t206) {
                            memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                            goto gm_fdone;
                        } else {
                            uint8_t t207 = gm_l15;
                            if (t207) {
                                {
                                    {
                                        {
                                            void * t208 = gm_l5;
                                            gm_t88rcucg1b7uk t209 = gm_l22;
                                            gm_f_kind_jcnt4hm((void *)&gm_l64, t208, GM_CONV(gm_csguankko4lmhd, t209));
                                        }
                                        uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l64) + 0));
                                        uint8_t t211 = (uint8_t)(t210 == ((uint8_t)12ULL));
                                        if (!t211) {
                                            goto gm_lb21;
                                        }
                                        gm_b16_8 t212 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l64) + 8));
                                        gm_l30 = t212;
                                        {
                                            void * t213 = gm_l0;
                                            gm_tl874t2atnlh3 t214 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 80));
                                            uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                            gm_tfeab279c16rr t216 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)&F.l13));
                                            gm_f_numbered_error_07hll20_sso7d0d((void *)&gm_l66, (void *)NULL, cx, NULL, &t216, t215);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t217 = (uint8_t)((((uint8_t *)&gm_l66))[16] != 0);
                                            if (t217) {
                                                gm_b16_8 t218 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l66));
                                                gm_l65 = t218;
                                            } else {
                                                gm_b16_8 t219;
                                                GM_ST(void *, (uint8_t *)&t219, (void *)(gm_sr4qbrk6tlgaa));
                                                GM_ST(uintptr_t, (uint8_t *)&t219 + 8, (uintptr_t)(0));
                                                gm_l65 = t219;
                                            }
                                            gm_b16_8 t220 = gm_l65;
                                            gm_b0_1 t221 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t213, t214, t220);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    void * t222 = gm_l0;
                                    gm_tl874t2atnlh3 t223 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 80));
                                    void * t224 = gm_l0;
                                    gm_t88rcucg1b7uk t225 = gm_l20;
                                    gm_b16_8 t226 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t224, t225);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tnpifv20irnph t227;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t227 + 0), t226);
                                    gm_b16_8 t228 = gm_f_format_les73rv_sso7d0d((void *)NULL, cx, NULL, t227);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&t228));
                                    gm_b0_1 t230 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t222, t223, t229);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
gm_lb20:;
                                memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                                goto gm_fdone;
                            } else {
                                {
                                    void * t231 = gm_l0;
                                    gm_tl874t2atnlh3 t232 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 80));
                                    uint64_t t233 = gm_l14;
                                    gm_b16_8 t234 = gm_f_placeholders_text_rtvia6b_sso7d0d((void *)NULL, cx, NULL, t233);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t235 = gm_l14;
                                    void * t236 = gm_l0;
                                    gm_t88rcucg1b7uk t237 = gm_l20;
                                    gm_b16_8 t238 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t236, t237);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tq3m5qgvkpje8 t239;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t239 + 0), t234);
                                    GM_ST(uint64_t, ((uint8_t *)&t239 + 16), t235);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t239 + 24), t238);
                                    gm_b16_8 t240 = gm_f_format_k6j7893_sso7d0d((void *)NULL, cx, NULL, &t239);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t241 = GM_LD(gm_b16_8, ((uint8_t *)&t240));
                                    gm_b0_1 t242 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t231, t232, t241);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                                    goto gm_fdone;
                                }
                            }
                        }
                    }
gm_lb10:;
                    goto gm_lb8;
                }
gm_lb9:;
            }
            {
                gm_trqfvmjtt4sij t243;
                gm_f_list_vp1djv1_sso7d0d((void *)&t243, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l31 = t243;
                gm_b16_8 t244 = gm_l3;
                gm_l32 = t244;
                gm_l33 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t245 = gm_l33;
                        uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                        uint8_t t247 = (t245 < t246);
                        if (!t247) {
                            goto gm_lb22;
                        }
                        {
                            void * t248 = GM_LD(void *, ((uint8_t *)&gm_l32));
                            uint64_t t249 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                            uint64_t t250 = gm_l33;
                            {
                                {
                                    memmove(((uint8_t *)&F.l34), (((uint8_t *)t248) + (uintptr_t)t250 * 152), 152);
                                    {
                                        {
                                            uint8_t t251 = GM_LD(uint8_t, (((uint8_t *)&F.l34) + 0));
                                            uint8_t t252 = (uint8_t)(t251 == ((uint8_t)0ULL));
                                            if (!t252) {
                                                goto gm_lb28;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l35), (((uint8_t *)&F.l34) + 8), 96);
                                            }
                                            {
                                                void * t253 = (void *)((uint8_t *)&F.l31);
                                                gm_b0_1 t254 = gm_f_push_d943vgp_sso7d0d((void *)NULL, cx, NULL, t253, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l35)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb27;
                                        }
gm_lb28:;
                                        void * t255 = gm_l0;
                                        gm_tl874t2atnlh3 t256 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l34) + 136));
                                        gm_b16_8 t257;
                                        GM_ST(void *, (uint8_t *)&t257, (void *)(gm_smom6v4b4s28c));
                                        GM_ST(uintptr_t, (uint8_t *)&t257 + 8, (uintptr_t)(51));
                                        gm_b0_1 t258 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t255, t256, t257);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                                        goto gm_fdone;
                                    }
gm_lb27:;
                                    goto gm_lb25;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 418, 9);
                            }
gm_lb25:;
                        }
gm_lb24:;
                        uint64_t t259 = gm_l33;
                        uint64_t t260 = (uint64_t)((uint64_t)t259 + (uint64_t)((uint64_t)1ULL));
                        gm_l33 = t260;
                    }
                }
gm_lb22:;
                uint8_t t261 = gm_l15;
                if (t261) {
                    {
                        {
                            {
                                uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                                gm_tfeab279c16rr t263 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)&F.l13));
                                gm_f_numbered_error_07hll20_sso7d0d((void *)&gm_l67, (void *)NULL, cx, NULL, &t263, t262);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t264 = (uint8_t)((((uint8_t *)&gm_l67))[16] != 0);
                            if (!t264) {
                                goto gm_lb30;
                            }
                            gm_b16_8 t265 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l67));
                            gm_l36 = t265;
                            void * t266 = gm_l0;
                            gm_tl874t2atnlh3 t267 = gm_l4;
                            gm_b16_8 t268 = gm_l36;
                            gm_b0_1 t269 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t266, t267, t268);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                                goto gm_fdone;
                            }
                        }
gm_lb30:;
                    }
gm_lb29:;
                    gm_trqfvmjtt4sij t270;
                    gm_f_list_vp1djv1_2_sso7d0d((void *)&t270, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l37 = t270;
                    gm_l39 = ((uint64_t)0ULL);
                    uint64_t t271 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                    gm_l38 = t271;
                    {
                        for (;;) {
                            uint64_t t272 = gm_l39;
                            uint64_t t273 = gm_l38;
                            uint8_t t274 = (t272 < t273);
                            if (!t274) {
                                goto gm_lb31;
                            }
                            {
                                {
                                    {
                                        uint64_t t275 = gm_l39;
                                        gm_l40 = t275;
                                        void * t276 = gm_l0;
                                        void * t277 = GM_LD(void *, ((uint8_t *)&F.l31));
                                        uint64_t t278 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                                        uint64_t t279 = gm_l40;
                                        if ((uintptr_t)t279 >= (uintptr_t)(t278)) gm_trap_index((uintptr_t)t279, t278, gm_src6d57grm686e3, 434, 31);
                                        void * t280 = (void *)(((uint8_t *)t277) + (uintptr_t)t279 * 96);
                                        gm_tkn42u7na3t81 t281;
                                        memset(&t281, 0, sizeof t281);
                                        void * t282 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t276, t280, t281);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l41 = t282;
                                        void * t283 = (void *)((uint8_t *)&F.l37);
                                        void * t284 = gm_l0;
                                        void * t285 = gm_l41;
                                        void * t286 = (void *)((uint8_t *)&F.l16);
                                        void * t287 = gm_f_bind_temp_sa5rcbr_sso7d0d((void *)NULL, cx, NULL, t284, t285, t286);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t288 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t283, &(*(gm_tu9od693vb52r *)((uint8_t *)t287)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 433, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t289 = gm_l39;
                            uint64_t t290 = (uint64_t)((uint64_t)t289 + (uint64_t)((uint64_t)1ULL));
                            gm_l39 = t290;
                        }
                    }
gm_lb31:;
                    gm_b16_8 t291 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 32));
                    gm_l42 = t291;
                    gm_l43 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t292 = gm_l43;
                            uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                            uint8_t t294 = (t292 < t293);
                            if (!t294) {
                                goto gm_lb36;
                            }
                            {
                                void * t295 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                uint64_t t297 = gm_l43;
                                {
                                    {
                                        uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)t295) + (uintptr_t)t297 * 8));
                                        gm_l44 = t298;
                                        void * t299 = (void *)((uint8_t *)&F.l17);
                                        void * t300 = GM_LD(void *, ((uint8_t *)&F.l37));
                                        uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&F.l37) + 8));
                                        uint64_t t302 = gm_l44;
                                        if ((uintptr_t)t302 >= (uintptr_t)(t301)) gm_trap_index((uintptr_t)t302, t301, gm_src6d57grm686e3, 437, 52);
                                        gm_b0_1 t303 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t299, &(*(gm_tu9od693vb52r *)(((uint8_t *)t300) + (uintptr_t)t302 * 88)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb39;
                                    }
gm_lb40:;
                                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 437, 13);
                                }
gm_lb39:;
                            }
gm_lb38:;
                            uint64_t t304 = gm_l43;
                            uint64_t t305 = (uint64_t)((uint64_t)t304 + (uint64_t)((uint64_t)1ULL));
                            gm_l43 = t305;
                        }
                    }
gm_lb36:;
                } else {
                    uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                    uint64_t t307 = gm_l14;
                    uint8_t t308 = (!(t306 == t307));
                    if (t308) {
                        uint64_t t309 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                        uint8_t t310 = ((t309 == ((uint64_t)1ULL)));
                        if (t310) {
                            gm_b16_8 t311;
                            GM_ST(void *, (uint8_t *)&t311, (void *)(gm_scne9acm49p4h));
                            GM_ST(uintptr_t, (uint8_t *)&t311 + 8, (uintptr_t)(10));
                            gm_l45 = t311;
                        } else {
                            uint64_t t312 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                            gm_t4ce0jd3tdro4 t313;
                            GM_ST(uint64_t, ((uint8_t *)&t313 + 0), t312);
                            gm_b16_8 t314 = gm_f_format_td6patj_sso7d0d((void *)NULL, cx, NULL, t313);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t315 = GM_LD(gm_b16_8, ((uint8_t *)&t314));
                            gm_l45 = t315;
                        }
                        {
                            void * t316 = gm_l0;
                            gm_tl874t2atnlh3 t317 = gm_l4;
                            uint64_t t318 = gm_l14;
                            gm_b16_8 t319 = gm_f_placeholders_text_rtvia6b_sso7d0d((void *)NULL, cx, NULL, t318);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t320 = gm_l45;
                            gm_t6j6smj7qoctu t321;
                            GM_ST(gm_b16_8, ((uint8_t *)&t321 + 0), t319);
                            GM_ST(gm_b16_8, ((uint8_t *)&t321 + 16), t320);
                            gm_b16_8 t322 = gm_f_format_2h4f9a5_sso7d0d((void *)NULL, cx, NULL, &t321);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t323 = GM_LD(gm_b16_8, ((uint8_t *)&t322));
                            gm_b0_1 t324 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t316, t317, t323);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
                            goto gm_fdone;
                        }
                    }
                }
            }
            {
                uint8_t t325 = gm_l15;
                uint8_t t326 = (uint8_t)!t325;
                if (t326) {
                    gm_l47 = ((uint64_t)0ULL);
                    uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                    gm_l46 = t327;
                    {
                        for (;;) {
                            uint64_t t328 = gm_l47;
                            uint64_t t329 = gm_l46;
                            uint8_t t330 = (t328 < t329);
                            if (!t330) {
                                goto gm_lb41;
                            }
                            {
                                {
                                    {
                                        uint64_t t331 = gm_l47;
                                        gm_l48 = t331;
                                        void * t332 = (void *)((uint8_t *)&F.l17);
                                        void * t333 = gm_l0;
                                        void * t334 = GM_LD(void *, ((uint8_t *)&F.l31));
                                        uint64_t t335 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 8));
                                        uint64_t t336 = gm_l48;
                                        if ((uintptr_t)t336 >= (uintptr_t)(t335)) gm_trap_index((uintptr_t)t336, t335, gm_src6d57grm686e3, 444, 57);
                                        void * t337 = (void *)(((uint8_t *)t334) + (uintptr_t)t336 * 96);
                                        gm_tkn42u7na3t81 t338;
                                        memset(&t338, 0, sizeof t338);
                                        void * t339 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t333, t337, t338);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t340 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t332, &(*(gm_tu9od693vb52r *)((uint8_t *)t339)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb44;
                                    }
gm_lb45:;
                                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 444, 13);
                                }
gm_lb44:;
                            }
gm_lb43:;
                            uint64_t t341 = gm_l47;
                            uint64_t t342 = (uint64_t)((uint64_t)t341 + (uint64_t)((uint64_t)1ULL));
                            gm_l47 = t342;
                        }
                    }
gm_lb41:;
                }
            }
        }
gm_lb8:;
    }
    {
        gm_l50 = ((uint64_t)0ULL);
        uint64_t t343 = gm_l14;
        gm_l49 = t343;
        {
            for (;;) {
                uint64_t t344 = gm_l50;
                uint64_t t345 = gm_l49;
                uint8_t t346 = (t344 < t345);
                if (!t346) {
                    goto gm_lb46;
                }
                {
                    {
                        {
                            uint64_t t347 = gm_l50;
                            gm_l51 = t347;
                            void * t348 = GM_LD(void *, (((uint8_t *)&F.l13) + 16));
                            uint64_t t349 = GM_LD(uint64_t, ((((uint8_t *)&F.l13) + 16) + 8));
                            uint64_t t350 = gm_l51;
                            void * t351 = (void *)(((uint8_t *)t348) + (uintptr_t)t350 * 24);
                            gm_l52 = t351;
                            void * t352 = gm_l52;
                            uint8_t t353 = gm_f_is_default_spec_cdd8jng(t352);
                            if (t353) {
                                goto gm_lb48;
                            }
                            void * t354 = GM_LD(void *, ((uint8_t *)&F.l17));
                            uint64_t t355 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                            uint64_t t356 = gm_l51;
                            if ((uintptr_t)t356 >= (uintptr_t)(t355)) gm_trap_index((uintptr_t)t356, t355, gm_src6d57grm686e3, 450, 15);
                            void * t357 = (void *)(((uint8_t *)t354) + (uintptr_t)t356 * 88);
                            gm_l53 = t357;
                            void * t358 = gm_l52;
                            gm_t9qkh0rsooc8d t359 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t358) + 20));
                            uint8_t t360 = GM_LD(uint8_t, (((uint8_t *)&t359) + 0));
                            uint8_t t361 = (uint8_t)((t360 == ((uint8_t)5ULL)));
                            gm_t9qkh0rsooc8d t362;
                            GM_ST(uint8_t, ((uint8_t *)&t362 + 0), ((uint8_t)5ULL));
                            if (t361) {
                                gm_l68 = ((uint8_t)1);
                            } else {
                                void * t363 = gm_l52;
                                {
                                    {
                                        uint8_t t364 = (uint8_t)(((((uint8_t *)t363) + 12))[4] != 0);
                                        if (t364) {
                                            goto gm_lb52;
                                        }
                                        gm_l69 = ((uint8_t)0);
                                        goto gm_lb51;
                                    }
gm_lb52:;
                                    {
                                        gm_l69 = ((uint8_t)1);
                                        goto gm_lb51;
                                    }
gm_lb53:;
                                    gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 452, 45);
                                }
gm_lb51:;
                                uint8_t t365 = gm_l69;
                                gm_l68 = t365;
                            }
                            uint8_t t366 = gm_l68;
                            gm_l54 = t366;
                            {
                                {
                                    uint8_t t367 = gm_l54;
                                    if (!t367) {
                                        goto gm_lb55;
                                    }
                                    void * t368 = gm_l0;
                                    void * t369 = (void *)(((uint8_t *)t368) + 440);
                                    void * t370 = gm_l5;
                                    void * t371 = gm_l53;
                                    gm_t88rcucg1b7uk t372 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t371));
                                    gm_taari1s0m51a7 t373 = gm_f_var_kind_1sl5sig_sso7d0d((void *)NULL, cx, NULL, t369, t370, t372);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t9qkh0rsooc8d t374;
                                    GM_ST(uint8_t, ((uint8_t *)&t374 + 0), ((uint8_t)0ULL));
                                    gm_taari1s0m51a7 t375;
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t375), t374);
                                    ((uint8_t *)&t375)[1] = 1;
                                    uint8_t t376 = (gm_eq5307j5k9ms(((uint8_t *)&t373), ((uint8_t *)&t375)));
                                    if (!t376) {
                                        goto gm_lb55;
                                    }
                                    void * t377 = gm_l0;
                                    void * t378 = (void *)(((uint8_t *)t377) + 440);
                                    void * t379 = gm_l5;
                                    void * t380 = gm_l53;
                                    gm_t88rcucg1b7uk t381 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t380));
                                    void * t382 = gm_l5;
                                    gm_tlehlk3mrhb8h t383;
                                    memset(&t383, 0, sizeof t383);
                                    GM_ST(uint8_t, ((uint8_t *)&t383 + 0), ((uint8_t)3ULL));
                                    GM_ST(uint16_t, ((uint8_t *)&t383 + 8), ((uint16_t)64ULL));
                                    gm_t88rcucg1b7uk t384 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t382, &t383);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t9qkh0rsooc8d t385 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t378, t379, t381, t384);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb54;
                                }
gm_lb55:;
                            }
gm_lb54:;
                            void * t386 = gm_l0;
                            void * t387 = gm_l53;
                            gm_t88rcucg1b7uk t388 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t387));
                            void * t389 = gm_l53;
                            gm_tl874t2atnlh3 t390 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t389) + 72));
                            gm_t88rcucg1b7uk t391 = gm_f_settle_h9ikvs5_sso7d0d((void *)NULL, cx, NULL, t386, t388, t390);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l55 = t391;
                            void * t392 = gm_l5;
                            gm_t88rcucg1b7uk t393 = gm_l55;
                            uint8_t t394 = gm_f_has_param_u9t0efs(t392, GM_CONV(gm_csguankko4lmhd, t393));
                            if (t394) {
                                goto gm_lb48;
                            }
                            {
                                {
                                    void * t395 = gm_l0;
                                    void * t396 = GM_LD(void *, (((uint8_t *)t395) + 384));
                                    void * t397 = gm_l52;
                                    gm_t88rcucg1b7uk t398 = gm_l55;
                                    gm_f_check_spec_4vp7jhg_sso7d0d((void *)&gm_l70, (void *)NULL, cx, NULL, t396, t397, t398);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t399 = (uint8_t)((((uint8_t *)&gm_l70))[16] != 0);
                                    if (!t399) {
                                        goto gm_lb57;
                                    }
                                    gm_b16_8 t400 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l70));
                                    gm_l56 = t400;
                                    void * t401 = gm_l0;
                                    void * t402 = gm_l53;
                                    gm_tl874t2atnlh3 t403 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t402) + 72));
                                    gm_b16_8 t404 = gm_l56;
                                    gm_b0_1 t405 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t401, t403, t404);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb56;
                                }
gm_lb57:;
                            }
gm_lb56:;
                            goto gm_lb49;
                        }
gm_lb50:;
                        gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 447, 5);
                    }
gm_lb49:;
                }
gm_lb48:;
                uint64_t t406 = gm_l50;
                uint64_t t407 = (uint64_t)((uint64_t)t406 + (uint64_t)((uint64_t)1ULL));
                gm_l50 = t407;
            }
        }
gm_lb46:;
    }
    {
        gm_b16_8 t408 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
        gm_b16_8 t409 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 16));
        gm_b16_8 t410 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
        gm_b16_8 t411 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
        gm_t0uuhaljsf410 t412;
        GM_ST(gm_b16_8, ((uint8_t *)&t412 + 0), t408);
        GM_ST(gm_b16_8, ((uint8_t *)&t412 + 16), t409);
        GM_ST(gm_b16_8, ((uint8_t *)&t412 + 32), t410);
        GM_ST(gm_b16_8, ((uint8_t *)&t412 + 48), t411);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out) + 65, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out) + 66, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out) + 68, 0);
        GM_ST(gm_t0uuhaljsf410, ((uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out)), t412);
        ((uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out))[64] = 1;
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
__attribute__((aligned(4))) void * gm_f_write_deferred_kbicf34(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_write_deferred_kbicf34 F;
    void * gm_l0; /* cx */
    void * gm_l2; /* t */
    gm_b16_8 gm_l3; /* rest */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    void * gm_l6; /* args */
    void * gm_l8; /* v */
    void * gm_l9; /* a */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t88rcucg1b7uk gm_l19; /* ty */
    void * gm_l20; /* a */
    gm_t88rcucg1b7uk gm_l21; /* ty */
    uint32_t gm_l22; /* tmp */
    GM_STACK_CHECK(&F, 1378u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l23;
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, (((uint8_t *)t18) + 384));
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_l5 = t20;
    gm_l6 = ((void *)0);
    {
        {
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t22 = ((t21 == ((uint64_t)1ULL)));
            if (!t22) {
                goto gm_lb2;
            }
            void * t23 = GM_LD(void *, ((uint8_t *)&gm_l3));
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t24, gm_src6d57grm686e3, 469, 39);
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)2ULL));
            if (!t26) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l7), ((((uint8_t *)t23) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            void * t27 = gm_l0;
            void * t28 = (void *)((uint8_t *)&F.l7);
            gm_tkn42u7na3t81 t29;
            memset(&t29, 0, sizeof t29);
            void * t30 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t27, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t30;
            void * t31 = gm_l0;
            void * t32 = gm_l8;
            gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l7) + 80));
            void * t34 = gm_f_elements_tuple_gdm5n6q((void *)NULL, cx, NULL, t31, t32, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l23 = t34;
            uint8_t t35 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l23)) != 0);
            if (t35) {
                void * t36 = GM_LD(void *, ((uint8_t *)&gm_l23));
                gm_l9 = t36;
            } else {
                void * t37 = gm_l0;
                void * t38 = GM_LD(void *, (((uint8_t *)t37) + 384));
                gm_tl874t2atnlh3 t39 = gm_l4;
                void * t40 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t38, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t40;
                goto gm_fret;
            }
            void * t41 = gm_l9;
            gm_l6 = t41;
            goto gm_lb1;
        }
gm_lb2:;
        uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t43 = (t42 > ((uint64_t)0ULL));
        if (t43) {
            {
                gm_trqfvmjtt4sij t44;
                gm_f_list_vp1djv1_2((void *)&t44, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l10 = t44;
            }
            gm_b16_8 t45 = gm_l3;
            gm_l11 = t45;
            gm_l12 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t46 = gm_l12;
                    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t48 = (t46 < t47);
                    if (!t48) {
                        goto gm_lb3;
                    }
                    {
                        void * t49 = GM_LD(void *, ((uint8_t *)&gm_l11));
                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t t51 = gm_l12;
                        {
                            {
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)t49) + (uintptr_t)t51 * 152), 152);
                                {
                                    {
                                        uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                                        uint8_t t53 = (uint8_t)(t52 == ((uint8_t)0ULL));
                                        if (!t53) {
                                            goto gm_lb9;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l14), (((uint8_t *)&F.l13) + 8), 96);
                                        }
                                        {
                                            void * t54 = (void *)((uint8_t *)&F.l10);
                                            void * t55 = gm_l0;
                                            void * t56 = (void *)((uint8_t *)&F.l14);
                                            gm_tkn42u7na3t81 t57;
                                            memset(&t57, 0, sizeof t57);
                                            void * t58 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t55, t56, t57);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t59 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t54, &(*(gm_tu9od693vb52r *)((uint8_t *)t58)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t60 = gm_l0;
                                        void * t61 = GM_LD(void *, ((uint8_t *)&F.l10));
                                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                        uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                        uint64_t x66 = t63;
                                        uint64_t r64 = (uint64_t)(x66 - ((uint64_t)1ULL)); bool o65 = r64 > x66;
                                        if (o65) gm_trap("integer overflow in `-`", gm_src6d57grm686e3, 481, 34);
                                        uint64_t t67 = r64;
                                        if ((uintptr_t)t67 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t67, t62, gm_src6d57grm686e3, 481, 28);
                                        void * t68 = (void *)(((uint8_t *)t61) + (uintptr_t)t67 * 88);
                                        gm_b0_1 t69 = gm_f_fn_written_qtvia9n((void *)NULL, cx, NULL, t60, t68);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    void * t70 = gm_l0;
                                    gm_tl874t2atnlh3 t71 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l13) + 136));
                                    gm_b16_8 t72;
                                    GM_ST(void *, (uint8_t *)&t72, (void *)(gm_smom6v4b4s28c));
                                    GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(51));
                                    gm_b0_1 t73 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t70, t71, t72);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t74 = gm_l0;
                                    void * t75 = GM_LD(void *, (((uint8_t *)t74) + 384));
                                    gm_tl874t2atnlh3 t76 = gm_l4;
                                    void * t77 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t75, t76);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t77;
                                    goto gm_fret;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 475, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t78 = gm_l12;
                    uint64_t t79 = (uint64_t)((uint64_t)t78 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t79;
                }
            }
gm_lb3:;
            {
                gm_trqfvmjtt4sij t80;
                gm_f_list_nof7vfj((void *)&t80, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l15 = t80;
            }
            gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
            gm_l16 = t81;
            gm_l17 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t82 = gm_l17;
                    uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                    uint8_t t84 = (t82 < t83);
                    if (!t84) {
                        goto gm_lb10;
                    }
                    {
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l16));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                        uint64_t t87 = gm_l17;
                        {
                            {
                                memmove(((uint8_t *)&F.l18), (((uint8_t *)t85) + (uintptr_t)t87 * 88), 88);
                                void * t88 = (void *)((uint8_t *)&F.l15);
                                void * t89 = gm_l0;
                                void * t90 = (void *)(((uint8_t *)t89) + 440);
                                void * t91 = gm_l0;
                                void * t92 = GM_LD(void *, (((uint8_t *)t91) + 384));
                                gm_t88rcucg1b7uk t93 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l18));
                                gm_t88rcucg1b7uk t94 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t90, t92, t93);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t95 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t88, t94);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 484, 9);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t96 = gm_l17;
                    uint64_t t97 = (uint64_t)((uint64_t)t96 + (uint64_t)((uint64_t)1ULL));
                    gm_l17 = t97;
                }
            }
gm_lb10:;
            {
                void * t98 = gm_l5;
                gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
                gm_b16_8 t101 = gm_f_empty_slice_5nn7ph0();
                gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
                gm_t6j6smj7qoctu t103;
                GM_ST(gm_b16_8, ((uint8_t *)&t103 + 0), t100);
                GM_ST(gm_b16_8, ((uint8_t *)&t103 + 16), t102);
                gm_tlehlk3mrhb8h t104;
                GM_ST(uint8_t, (uint8_t *)&t104 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t104 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t104 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t104 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t104 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)12ULL));
                GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t104 + 8), t103);
                gm_t88rcucg1b7uk t105 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t98, &t104);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l19 = t105;
            }
            {
                gm_t88rcucg1b7uk t106 = gm_l19;
                gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                gm_tl874t2atnlh3 t108 = gm_l4;
                gm_t2utdmquh0c0o t109;
                memset(&t109, 0, sizeof t109);
                GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)36ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t109 + 8), t107);
                void * t110 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t106, &t109, t108);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t110;
            }
        }
    }
gm_lb1:;
    {
        {
            uint8_t t111 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
            if (!t111) {
                goto gm_lb16;
            }
            void * t112 = GM_LD(void *, ((uint8_t *)&gm_l6));
            gm_l20 = t112;
            void * t113 = gm_l0;
            void * t114 = (void *)(((uint8_t *)t113) + 440);
            void * t115 = gm_l0;
            void * t116 = GM_LD(void *, (((uint8_t *)t115) + 384));
            void * t117 = gm_l20;
            gm_t88rcucg1b7uk t118 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t117));
            gm_t88rcucg1b7uk t119 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t114, t116, t118);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l21 = t119;
            goto gm_lb15;
        }
gm_lb16:;
        void * t120 = gm_l5;
        gm_t88rcucg1b7uk t121 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t121;
    }
gm_lb15:;
    void * t122 = gm_l0;
    gm_t88rcucg1b7uk t123 = gm_l21;
    gm_tl874t2atnlh3 t124 = gm_l4;
    uint32_t t125 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t122, t123, t124);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l22 = t125;
    {
        void * t126 = gm_l5;
        gm_t88rcucg1b7uk t127 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t128 = gm_l2;
        void * t129 = gm_l6;
        uint32_t t130 = gm_l22;
        gm_th1g69d7vpipg t131 = GM_LD(gm_th1g69d7vpipg, ((uint8_t *)a1));
        gm_t9i38ih07bojq t132;
        GM_ST(uint32_t, (uint8_t *)&t132 + 60, 0);
        GM_ST(gm_th1g69d7vpipg, ((uint8_t *)&t132 + 0), t131);
        GM_ST(void *, ((uint8_t *)&t132 + 40), t128);
        GM_ST(void *, ((uint8_t *)&t132 + 48), t129);
        GM_ST(uint32_t, ((uint8_t *)&t132 + 56), t130);
        void * t133 = gm_f_new_ges19gd((void *)NULL, cx, NULL, &t132, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kb0phgshpcr)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t134 = gm_l4;
        gm_t2utdmquh0c0o t135;
        memset(&t135, 0, sizeof t135);
        GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)57ULL));
        GM_ST(void *, ((uint8_t *)&t135 + 8), t133);
        void * t136 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t127, &t135, t134);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t136;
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
__attribute__((aligned(4))) void * gm_f_write_deferred_kbicf34_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_write_deferred_kbicf34 F;
    void * gm_l0; /* cx */
    void * gm_l2; /* t */
    gm_b16_8 gm_l3; /* rest */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    void * gm_l6; /* args */
    void * gm_l8; /* v */
    void * gm_l9; /* a */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t88rcucg1b7uk gm_l19; /* ty */
    void * gm_l20; /* a */
    gm_t88rcucg1b7uk gm_l21; /* ty */
    uint32_t gm_l22; /* tmp */
    GM_STACK_CHECK(&F, 1378u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l23;
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, (((uint8_t *)t18) + 384));
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_l5 = t20;
    gm_l6 = ((void *)0);
    {
        {
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t22 = ((t21 == ((uint64_t)1ULL)));
            if (!t22) {
                goto gm_lb2;
            }
            void * t23 = GM_LD(void *, ((uint8_t *)&gm_l3));
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t24, gm_src6d57grm686e3, 469, 39);
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)2ULL));
            if (!t26) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l7), ((((uint8_t *)t23) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            void * t27 = gm_l0;
            void * t28 = (void *)((uint8_t *)&F.l7);
            gm_tkn42u7na3t81 t29;
            memset(&t29, 0, sizeof t29);
            void * t30 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t27, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t30;
            void * t31 = gm_l0;
            void * t32 = gm_l8;
            gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l7) + 80));
            void * t34 = gm_f_elements_tuple_gdm5n6q_sso7d0d((void *)NULL, cx, NULL, t31, t32, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l23 = t34;
            uint8_t t35 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l23)) != 0);
            if (t35) {
                void * t36 = GM_LD(void *, ((uint8_t *)&gm_l23));
                gm_l9 = t36;
            } else {
                void * t37 = gm_l0;
                void * t38 = GM_LD(void *, (((uint8_t *)t37) + 384));
                gm_tl874t2atnlh3 t39 = gm_l4;
                void * t40 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t38, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t40;
                goto gm_fret;
            }
            void * t41 = gm_l9;
            gm_l6 = t41;
            goto gm_lb1;
        }
gm_lb2:;
        uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t43 = (t42 > ((uint64_t)0ULL));
        if (t43) {
            {
                gm_trqfvmjtt4sij t44;
                gm_f_list_vp1djv1_2_sso7d0d((void *)&t44, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l10 = t44;
            }
            gm_b16_8 t45 = gm_l3;
            gm_l11 = t45;
            gm_l12 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t46 = gm_l12;
                    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t48 = (t46 < t47);
                    if (!t48) {
                        goto gm_lb3;
                    }
                    {
                        void * t49 = GM_LD(void *, ((uint8_t *)&gm_l11));
                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t t51 = gm_l12;
                        {
                            {
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)t49) + (uintptr_t)t51 * 152), 152);
                                {
                                    {
                                        uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                                        uint8_t t53 = (uint8_t)(t52 == ((uint8_t)0ULL));
                                        if (!t53) {
                                            goto gm_lb9;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l14), (((uint8_t *)&F.l13) + 8), 96);
                                        }
                                        {
                                            void * t54 = (void *)((uint8_t *)&F.l10);
                                            void * t55 = gm_l0;
                                            void * t56 = (void *)((uint8_t *)&F.l14);
                                            gm_tkn42u7na3t81 t57;
                                            memset(&t57, 0, sizeof t57);
                                            void * t58 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t55, t56, t57);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t59 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t54, &(*(gm_tu9od693vb52r *)((uint8_t *)t58)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t60 = gm_l0;
                                        void * t61 = GM_LD(void *, ((uint8_t *)&F.l10));
                                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                        uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                        uint64_t x66 = t63;
                                        uint64_t r64 = (uint64_t)(x66 - ((uint64_t)1ULL)); bool o65 = r64 > x66;
                                        if (o65) gm_trap("integer overflow in `-`", gm_src6d57grm686e3, 481, 34);
                                        uint64_t t67 = r64;
                                        if ((uintptr_t)t67 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t67, t62, gm_src6d57grm686e3, 481, 28);
                                        void * t68 = (void *)(((uint8_t *)t61) + (uintptr_t)t67 * 88);
                                        gm_b0_1 t69 = gm_f_fn_written_qtvia9n_sso7d0d((void *)NULL, cx, NULL, t60, t68);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    void * t70 = gm_l0;
                                    gm_tl874t2atnlh3 t71 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l13) + 136));
                                    gm_b16_8 t72;
                                    GM_ST(void *, (uint8_t *)&t72, (void *)(gm_smom6v4b4s28c));
                                    GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(51));
                                    gm_b0_1 t73 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t70, t71, t72);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t74 = gm_l0;
                                    void * t75 = GM_LD(void *, (((uint8_t *)t74) + 384));
                                    gm_tl874t2atnlh3 t76 = gm_l4;
                                    void * t77 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t75, t76);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t77;
                                    goto gm_fret;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 475, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t78 = gm_l12;
                    uint64_t t79 = (uint64_t)((uint64_t)t78 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t79;
                }
            }
gm_lb3:;
            {
                gm_trqfvmjtt4sij t80;
                gm_f_list_nof7vfj_sso7d0d((void *)&t80, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l15 = t80;
            }
            gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
            gm_l16 = t81;
            gm_l17 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t82 = gm_l17;
                    uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                    uint8_t t84 = (t82 < t83);
                    if (!t84) {
                        goto gm_lb10;
                    }
                    {
                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l16));
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                        uint64_t t87 = gm_l17;
                        {
                            {
                                memmove(((uint8_t *)&F.l18), (((uint8_t *)t85) + (uintptr_t)t87 * 88), 88);
                                void * t88 = (void *)((uint8_t *)&F.l15);
                                void * t89 = gm_l0;
                                void * t90 = (void *)(((uint8_t *)t89) + 440);
                                void * t91 = gm_l0;
                                void * t92 = GM_LD(void *, (((uint8_t *)t91) + 384));
                                gm_t88rcucg1b7uk t93 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l18));
                                gm_t88rcucg1b7uk t94 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t90, t92, t93);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t95 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t88, t94);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 484, 9);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t96 = gm_l17;
                    uint64_t t97 = (uint64_t)((uint64_t)t96 + (uint64_t)((uint64_t)1ULL));
                    gm_l17 = t97;
                }
            }
gm_lb10:;
            {
                void * t98 = gm_l5;
                gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
                gm_b16_8 t101 = gm_f_empty_slice_5nn7ph0();
                gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
                gm_t6j6smj7qoctu t103;
                GM_ST(gm_b16_8, ((uint8_t *)&t103 + 0), t100);
                GM_ST(gm_b16_8, ((uint8_t *)&t103 + 16), t102);
                gm_tlehlk3mrhb8h t104;
                GM_ST(uint8_t, (uint8_t *)&t104 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t104 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t104 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t104 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t104 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)12ULL));
                GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t104 + 8), t103);
                gm_t88rcucg1b7uk t105 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t98, &t104);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l19 = t105;
            }
            {
                gm_t88rcucg1b7uk t106 = gm_l19;
                gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                gm_tl874t2atnlh3 t108 = gm_l4;
                gm_t2utdmquh0c0o t109;
                memset(&t109, 0, sizeof t109);
                GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)36ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t109 + 8), t107);
                void * t110 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t106, &t109, t108);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t110;
            }
        }
    }
gm_lb1:;
    {
        {
            uint8_t t111 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
            if (!t111) {
                goto gm_lb16;
            }
            void * t112 = GM_LD(void *, ((uint8_t *)&gm_l6));
            gm_l20 = t112;
            void * t113 = gm_l0;
            void * t114 = (void *)(((uint8_t *)t113) + 440);
            void * t115 = gm_l0;
            void * t116 = GM_LD(void *, (((uint8_t *)t115) + 384));
            void * t117 = gm_l20;
            gm_t88rcucg1b7uk t118 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t117));
            gm_t88rcucg1b7uk t119 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t114, t116, t118);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l21 = t119;
            goto gm_lb15;
        }
gm_lb16:;
        void * t120 = gm_l5;
        gm_t88rcucg1b7uk t121 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t121;
    }
gm_lb15:;
    void * t122 = gm_l0;
    gm_t88rcucg1b7uk t123 = gm_l21;
    gm_tl874t2atnlh3 t124 = gm_l4;
    uint32_t t125 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t122, t123, t124);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l22 = t125;
    {
        void * t126 = gm_l5;
        gm_t88rcucg1b7uk t127 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t128 = gm_l2;
        void * t129 = gm_l6;
        uint32_t t130 = gm_l22;
        gm_th1g69d7vpipg t131 = GM_LD(gm_th1g69d7vpipg, ((uint8_t *)a1));
        gm_t9i38ih07bojq t132;
        GM_ST(uint32_t, (uint8_t *)&t132 + 60, 0);
        GM_ST(gm_th1g69d7vpipg, ((uint8_t *)&t132 + 0), t131);
        GM_ST(void *, ((uint8_t *)&t132 + 40), t128);
        GM_ST(void *, ((uint8_t *)&t132 + 48), t129);
        GM_ST(uint32_t, ((uint8_t *)&t132 + 56), t130);
        void * t133 = gm_f_new_ges19gd_sso7d0d((void *)NULL, cx, NULL, &t132, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kb0phgshpcr)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t134 = gm_l4;
        gm_t2utdmquh0c0o t135;
        memset(&t135, 0, sizeof t135);
        GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)57ULL));
        GM_ST(void *, ((uint8_t *)&t135 + 8), t133);
        void * t136 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t127, &t135, t134);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t136;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_table_5n1kjkn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_write_table_5n1kjkn F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    void * gm_l2; /* w */
    void * gm_l3; /* a */
    gm_b16_8 gm_l4; /* es */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    void * gm_l10; /* base */
    void * gm_l11; /* write */
    GM_STACK_CHECK(&F, 1576u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l12;
    void * t9 = gm_l2;
    uint8_t t10 = (uint8_t)(GM_LD(void *, (((uint8_t *)t9) + 48)) != 0);
    if (t10) {
        void * t11 = GM_LD(void *, (((uint8_t *)t9) + 48));
        gm_l3 = t11;
    } else {
        {
            void * t12 = gm_l1;
            void * t13 = gm_l2;
            gm_th1g69d7vpipg t14 = GM_LD(gm_th1g69d7vpipg, ((uint8_t *)t13));
            gm_b16_8 t15 = gm_f_empty_slice_5nn7ph0();
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
            gm_b16_8 t17 = gm_f_empty_slice_moftl2f();
            gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
            gm_b16_8 t19 = gm_f_empty_slice_g3tddrb_2();
            void * t20 = gm_l2;
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 40));
            gm_t150deeftog49 t22;
            GM_ST(gm_th1g69d7vpipg, ((uint8_t *)&t22 + 0), t14);
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 40), t16);
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 56), t18);
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 72), t19);
            GM_ST(void *, ((uint8_t *)&t22 + 88), t21);
            void * t23 = gm_f_new_2pnaa87((void *)NULL, cx, NULL, &t22, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_koqb0ll1q6c)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t2utdmquh0c0o t24;
            memset(&t24, 0, sizeof t24);
            GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)56ULL));
            GM_ST(void *, ((uint8_t *)&t24 + 8), t23);
            GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t12) + 8), t24);
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            {
                void * t25 = gm_l0;
                void * t26 = (void *)(((uint8_t *)t25) + 8);
                void * t27 = gm_l3;
                gm_t88rcucg1b7uk t28 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t27));
                gm_f_kind_jcnt4hm((void *)&gm_l12, t26, GM_CONV(gm_csguankko4lmhd, t28));
            }
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)12ULL));
            if (!t30) {
                goto gm_lb2;
            }
            gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
            gm_l4 = t31;
            {
                gm_trqfvmjtt4sij t32;
                gm_f_list_ir0h3tc_2((void *)&t32, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t32;
            }
            {
                void * t33 = (void *)((uint8_t *)&F.l5);
                void * t34 = gm_l2;
                uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)t34) + 56));
                void * t36 = gm_l3;
                gm_ttggq7ng4kp3p t37;
                GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t37 + 0), t35);
                GM_ST(void *, ((uint8_t *)&t37 + 8), t36);
                gm_trcmmd12cefb1 t38;
                GM_ST(uint8_t, (uint8_t *)&t38 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t38 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t38 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t38 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t38 + 8), t37);
                gm_b0_1 t39 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t33, &t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t40;
                gm_f_list_vp1djv1_2((void *)&t40, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l6 = t40;
            }
            gm_l8 = ((uint64_t)0ULL);
            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_l7 = t41;
            {
                for (;;) {
                    uint64_t t42 = gm_l8;
                    uint64_t t43 = gm_l7;
                    uint8_t t44 = (t42 < t43);
                    if (!t44) {
                        goto gm_lb3;
                    }
                    {
                        {
                            {
                                uint64_t t45 = gm_l8;
                                gm_l9 = t45;
                                {
                                    void * t46 = gm_l3;
                                    gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t46));
                                    void * t48 = gm_l2;
                                    uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)t48) + 56));
                                    void * t50 = gm_l1;
                                    gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t50) + 72));
                                    gm_t2utdmquh0c0o t52;
                                    memset(&t52, 0, sizeof t52);
                                    GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)15ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t52 + 8), t49);
                                    void * t53 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t47, &t52, t51);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l10 = t53;
                                }
                                {
                                    void * t54 = (void *)((uint8_t *)&F.l6);
                                    void * t55 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t57 = gm_l9;
                                    gm_t88rcucg1b7uk t58 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t55) + (uintptr_t)t57 * 4));
                                    void * t59 = gm_l10;
                                    uint64_t t60 = gm_l9;
                                    if (!((uint64_t)(t60) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src6d57grm686e3, 618, 48);
                                    uint32_t t61 = (uint32_t)t60;
                                    gm_tbl8il92l97ut t62;
                                    GM_ST(uint32_t, (uint8_t *)&t62 + 12, 0);
                                    GM_ST(void *, ((uint8_t *)&t62 + 0), t59);
                                    GM_ST(uint32_t, ((uint8_t *)&t62 + 8), t61);
                                    void * t63 = gm_l1;
                                    gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t63) + 72));
                                    gm_t2utdmquh0c0o t65;
                                    memset(&t65, 0, sizeof t65);
                                    GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)19ULL));
                                    GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t65 + 8), t62);
                                    void * t66 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t58, &t65, t64);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t67 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t54, &(*(gm_tu9od693vb52r *)((uint8_t *)t66)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 616, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t68 = gm_l8;
                    uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
                    gm_l8 = t69;
                }
            }
gm_lb3:;
            {
                void * t70 = gm_l0;
                void * t71 = (void *)(((uint8_t *)t70) + 8);
                gm_t88rcucg1b7uk t72 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t73 = gm_l2;
                gm_th1g69d7vpipg t74 = GM_LD(gm_th1g69d7vpipg, ((uint8_t *)t73));
                gm_b16_8 t75 = gm_f_empty_slice_5nn7ph0();
                gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                gm_b16_8 t77 = gm_f_empty_slice_moftl2f();
                gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
                gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                void * t80 = gm_l2;
                void * t81 = GM_LD(void *, (((uint8_t *)t80) + 40));
                gm_t150deeftog49 t82;
                GM_ST(gm_th1g69d7vpipg, ((uint8_t *)&t82 + 0), t74);
                GM_ST(gm_b16_8, ((uint8_t *)&t82 + 40), t76);
                GM_ST(gm_b16_8, ((uint8_t *)&t82 + 56), t78);
                GM_ST(gm_b16_8, ((uint8_t *)&t82 + 72), t79);
                GM_ST(void *, ((uint8_t *)&t82 + 88), t81);
                void * t83 = gm_f_new_2pnaa87((void *)NULL, cx, NULL, &t82, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k13ckco556s)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t84 = gm_l1;
                gm_tl874t2atnlh3 t85 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t84) + 72));
                gm_t2utdmquh0c0o t86;
                memset(&t86, 0, sizeof t86);
                GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)56ULL));
                GM_ST(void *, ((uint8_t *)&t86 + 8), t83);
                void * t87 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t72, &t86, t85);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t87;
            }
            {
                void * t88 = (void *)((uint8_t *)&F.l5);
                void * t89 = gm_l11;
                gm_trcmmd12cefb1 t90;
                GM_ST(uint8_t, (uint8_t *)&t90 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t90 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t90 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t90 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t90 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)4ULL));
                GM_ST(void *, ((uint8_t *)&t90 + 8), t89);
                gm_b0_1 t91 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t88, &t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t92 = gm_l1;
                gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                void * t94 = gm_l1;
                gm_tl874t2atnlh3 t95 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t94) + 72));
                gm_tgabaikr08mjg t96;
                GM_ST(uint32_t, (uint8_t *)&t96 + 36, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t93);
                GM_ST(void *, ((uint8_t *)&t96 + 16), ((void *)0));
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t96 + 24), t95);
                void * t97 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t96, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kp338cjivec)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t2utdmquh0c0o t98;
                memset(&t98, 0, sizeof t98);
                GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)47ULL));
                GM_ST(void *, ((uint8_t *)&t98 + 8), t97);
                GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t92) + 8), t98);
            }
            goto gm_lb1;
        }
gm_lb2:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_table_5n1kjkn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_write_table_5n1kjkn F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    void * gm_l2; /* w */
    void * gm_l3; /* a */
    gm_b16_8 gm_l4; /* es */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    void * gm_l10; /* base */
    void * gm_l11; /* write */
    GM_STACK_CHECK(&F, 1576u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l12;
    void * t9 = gm_l2;
    uint8_t t10 = (uint8_t)(GM_LD(void *, (((uint8_t *)t9) + 48)) != 0);
    if (t10) {
        void * t11 = GM_LD(void *, (((uint8_t *)t9) + 48));
        gm_l3 = t11;
    } else {
        {
            void * t12 = gm_l1;
            void * t13 = gm_l2;
            gm_th1g69d7vpipg t14 = GM_LD(gm_th1g69d7vpipg, ((uint8_t *)t13));
            gm_b16_8 t15 = gm_f_empty_slice_5nn7ph0();
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
            gm_b16_8 t17 = gm_f_empty_slice_moftl2f();
            gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
            gm_b16_8 t19 = gm_f_empty_slice_g3tddrb_2();
            void * t20 = gm_l2;
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 40));
            gm_t150deeftog49 t22;
            GM_ST(gm_th1g69d7vpipg, ((uint8_t *)&t22 + 0), t14);
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 40), t16);
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 56), t18);
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 72), t19);
            GM_ST(void *, ((uint8_t *)&t22 + 88), t21);
            void * t23 = gm_f_new_2pnaa87_sso7d0d((void *)NULL, cx, NULL, &t22, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_koqb0ll1q6c)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t2utdmquh0c0o t24;
            memset(&t24, 0, sizeof t24);
            GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)56ULL));
            GM_ST(void *, ((uint8_t *)&t24 + 8), t23);
            GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t12) + 8), t24);
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            {
                void * t25 = gm_l0;
                void * t26 = (void *)(((uint8_t *)t25) + 8);
                void * t27 = gm_l3;
                gm_t88rcucg1b7uk t28 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t27));
                gm_f_kind_jcnt4hm((void *)&gm_l12, t26, GM_CONV(gm_csguankko4lmhd, t28));
            }
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)12ULL));
            if (!t30) {
                goto gm_lb2;
            }
            gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
            gm_l4 = t31;
            {
                gm_trqfvmjtt4sij t32;
                gm_f_list_ir0h3tc_2_sso7d0d((void *)&t32, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t32;
            }
            {
                void * t33 = (void *)((uint8_t *)&F.l5);
                void * t34 = gm_l2;
                uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)t34) + 56));
                void * t36 = gm_l3;
                gm_ttggq7ng4kp3p t37;
                GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t37 + 0), t35);
                GM_ST(void *, ((uint8_t *)&t37 + 8), t36);
                gm_trcmmd12cefb1 t38;
                GM_ST(uint8_t, (uint8_t *)&t38 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t38 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t38 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t38 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t38 + 8), t37);
                gm_b0_1 t39 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t33, &t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t40;
                gm_f_list_vp1djv1_2_sso7d0d((void *)&t40, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l6 = t40;
            }
            gm_l8 = ((uint64_t)0ULL);
            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            gm_l7 = t41;
            {
                for (;;) {
                    uint64_t t42 = gm_l8;
                    uint64_t t43 = gm_l7;
                    uint8_t t44 = (t42 < t43);
                    if (!t44) {
                        goto gm_lb3;
                    }
                    {
                        {
                            {
                                uint64_t t45 = gm_l8;
                                gm_l9 = t45;
                                {
                                    void * t46 = gm_l3;
                                    gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t46));
                                    void * t48 = gm_l2;
                                    uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)t48) + 56));
                                    void * t50 = gm_l1;
                                    gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t50) + 72));
                                    gm_t2utdmquh0c0o t52;
                                    memset(&t52, 0, sizeof t52);
                                    GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)15ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t52 + 8), t49);
                                    void * t53 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t47, &t52, t51);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l10 = t53;
                                }
                                {
                                    void * t54 = (void *)((uint8_t *)&F.l6);
                                    void * t55 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t57 = gm_l9;
                                    gm_t88rcucg1b7uk t58 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t55) + (uintptr_t)t57 * 4));
                                    void * t59 = gm_l10;
                                    uint64_t t60 = gm_l9;
                                    if (!((uint64_t)(t60) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src6d57grm686e3, 618, 48);
                                    uint32_t t61 = (uint32_t)t60;
                                    gm_tbl8il92l97ut t62;
                                    GM_ST(uint32_t, (uint8_t *)&t62 + 12, 0);
                                    GM_ST(void *, ((uint8_t *)&t62 + 0), t59);
                                    GM_ST(uint32_t, ((uint8_t *)&t62 + 8), t61);
                                    void * t63 = gm_l1;
                                    gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t63) + 72));
                                    gm_t2utdmquh0c0o t65;
                                    memset(&t65, 0, sizeof t65);
                                    GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)19ULL));
                                    GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t65 + 8), t62);
                                    void * t66 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t58, &t65, t64);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t67 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t54, &(*(gm_tu9od693vb52r *)((uint8_t *)t66)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src6d57grm686e3, 616, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t68 = gm_l8;
                    uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
                    gm_l8 = t69;
                }
            }
gm_lb3:;
            {
                void * t70 = gm_l0;
                void * t71 = (void *)(((uint8_t *)t70) + 8);
                gm_t88rcucg1b7uk t72 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t73 = gm_l2;
                gm_th1g69d7vpipg t74 = GM_LD(gm_th1g69d7vpipg, ((uint8_t *)t73));
                gm_b16_8 t75 = gm_f_empty_slice_5nn7ph0();
                gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                gm_b16_8 t77 = gm_f_empty_slice_moftl2f();
                gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
                gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                void * t80 = gm_l2;
                void * t81 = GM_LD(void *, (((uint8_t *)t80) + 40));
                gm_t150deeftog49 t82;
                GM_ST(gm_th1g69d7vpipg, ((uint8_t *)&t82 + 0), t74);
                GM_ST(gm_b16_8, ((uint8_t *)&t82 + 40), t76);
                GM_ST(gm_b16_8, ((uint8_t *)&t82 + 56), t78);
                GM_ST(gm_b16_8, ((uint8_t *)&t82 + 72), t79);
                GM_ST(void *, ((uint8_t *)&t82 + 88), t81);
                void * t83 = gm_f_new_2pnaa87_sso7d0d((void *)NULL, cx, NULL, &t82, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k13ckco556s)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t84 = gm_l1;
                gm_tl874t2atnlh3 t85 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t84) + 72));
                gm_t2utdmquh0c0o t86;
                memset(&t86, 0, sizeof t86);
                GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)56ULL));
                GM_ST(void *, ((uint8_t *)&t86 + 8), t83);
                void * t87 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t72, &t86, t85);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t87;
            }
            {
                void * t88 = (void *)((uint8_t *)&F.l5);
                void * t89 = gm_l11;
                gm_trcmmd12cefb1 t90;
                GM_ST(uint8_t, (uint8_t *)&t90 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t90 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t90 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t90 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t90 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)4ULL));
                GM_ST(void *, ((uint8_t *)&t90 + 8), t89);
                gm_b0_1 t91 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t88, &t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t92 = gm_l1;
                gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                void * t94 = gm_l1;
                gm_tl874t2atnlh3 t95 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t94) + 72));
                gm_tgabaikr08mjg t96;
                GM_ST(uint32_t, (uint8_t *)&t96 + 36, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t93);
                GM_ST(void *, ((uint8_t *)&t96 + 16), ((void *)0));
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t96 + 24), t95);
                void * t97 = gm_f_new_dsbahke_sso7d0d((void *)NULL, cx, NULL, &t96, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kp338cjivec)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t2utdmquh0c0o t98;
                memset(&t98, 0, sizeof t98);
                GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)47ULL));
                GM_ST(void *, ((uint8_t *)&t98 + 8), t97);
                GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t92) + 8), t98);
            }
            goto gm_lb1;
        }
gm_lb2:;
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
