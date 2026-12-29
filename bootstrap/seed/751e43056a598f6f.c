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
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_5_t;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { int64_t f0; uint8_t f1; uint8_t pe[7]; } gm_t913bb735pvt5;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_ta24rd13gupia;
typedef struct { uint64_t a[3]; } gm_tc0nbpdhofi37;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint8_t f1; } gm_ttsm01t0d8srg;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; uint64_t f2; } gm_tuglhjjmj2g58;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; int64_t f1; } gm_t4d55u65a2eb7;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tuglhjjmj2g58 v0; uint16_t v1; } f1; } gm_t5v8n6qrn4rh4;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t913bb735pvt5) == 16 && _Alignof(gm_t913bb735pvt5) == 8 && offsetof(gm_t913bb735pvt5, f0) == 0 && offsetof(gm_t913bb735pvt5, f1) == 8, "layout of `?i64`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta24rd13gupia) == 32 && _Alignof(gm_ta24rd13gupia) == 16 && offsetof(gm_ta24rd13gupia, f0) == 0 && offsetof(gm_ta24rd13gupia, f1) == 16, "layout of `?i128`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tc0nbpdhofi37) == 24 && _Alignof(gm_tc0nbpdhofi37) == 8 && offsetof(gm_tc0nbpdhofi37, a) == 0, "layout of `[3]usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; uint64_t f1; uint8_t f2; uint8_t pe[7]; } gm_th5c3ge61oapm;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ttsm01t0d8srg) == 1 && _Alignof(gm_ttsm01t0d8srg) == 1 && offsetof(gm_ttsm01t0d8srg, f1) == 0, "layout of `?()`");
_Static_assert(sizeof(gm_tuglhjjmj2g58) == 16 && _Alignof(gm_tuglhjjmj2g58) == 8 && offsetof(gm_tuglhjjmj2g58, f0) == 0 && offsetof(gm_tuglhjjmj2g58, f1) == 4 && offsetof(gm_tuglhjjmj2g58, f2) == 8, "layout of `(signed: bool, bits: u32, storage: u64)`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
typedef struct { uint64_t f0; gm_th2lqbo77pvsc f1; } gm_t13urt52695sh;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t4d55u65a2eb7) == 24 && _Alignof(gm_t4d55u65a2eb7) == 8 && offsetof(gm_t4d55u65a2eb7, f0) == 0 && offsetof(gm_t4d55u65a2eb7, f1) == 16, "layout of `([]u8, i64)`");
typedef struct { gm_th5c3ge61oapm f0; uint8_t f1; uint8_t pe[7]; } gm_t4ml5v7ugcjrt;
_Static_assert(sizeof(gm_t5v8n6qrn4rh4) == 24 && _Alignof(gm_t5v8n6qrn4rh4) == 8 && offsetof(gm_t5v8n6qrn4rh4, f0) == 0 && offsetof(gm_t5v8n6qrn4rh4, f1) == 8, "layout of `Repr`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { uint64_t f0; gm_t0mglksrkfa5e f1; } gm_t8ta482bl6be0;
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_th5c3ge61oapm) == 32 && _Alignof(gm_th5c3ge61oapm) == 8 && offsetof(gm_th5c3ge61oapm, f0) == 0 && offsetof(gm_th5c3ge61oapm, f1) == 16 && offsetof(gm_th5c3ge61oapm, f2) == 24, "layout of `EnumInfo`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
typedef struct { gm_ti1pf1a08scv7 f0; gm_trqfvmjtt4sij f1; uint8_t f2; uint8_t p3[7]; gm_trqfvmjtt4sij f3; gm_ti1pf1a08scv7 f4; gm_ti1pf1a08scv7 f5; } gm_tqnu8rf6nctum;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t6j6smj7qoctu f0; uint8_t f1; uint8_t pe[7]; } gm_ttu09lij36f8c;
_Static_assert(sizeof(gm_t13urt52695sh) == 32 && _Alignof(gm_t13urt52695sh) == 8 && offsetof(gm_t13urt52695sh, f0) == 0 && offsetof(gm_t13urt52695sh, f1) == 8, "layout of `(usize, ?string)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4ml5v7ugcjrt) == 40 && _Alignof(gm_t4ml5v7ugcjrt) == 8 && offsetof(gm_t4ml5v7ugcjrt, f0) == 0 && offsetof(gm_t4ml5v7ugcjrt, f1) == 32, "layout of `?EnumInfo`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t8ta482bl6be0) == 48 && _Alignof(gm_t8ta482bl6be0) == 8 && offsetof(gm_t8ta482bl6be0, f0) == 0 && offsetof(gm_t8ta482bl6be0, f1) == 8, "layout of `(usize, FieldDef)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_ttu09lij36f8c f1; } gm_ten6g22fo1lnu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tqnu8rf6nctum) == 280 && _Alignof(gm_tqnu8rf6nctum) == 8 && offsetof(gm_tqnu8rf6nctum, f0) == 0 && offsetof(gm_tqnu8rf6nctum, f1) == 64 && offsetof(gm_tqnu8rf6nctum, f2) == 104 && offsetof(gm_tqnu8rf6nctum, f3) == 112 && offsetof(gm_tqnu8rf6nctum, f4) == 152 && offsetof(gm_tqnu8rf6nctum, f5) == 216, "layout of `Views`");
_Static_assert(sizeof(gm_ttu09lij36f8c) == 40 && _Alignof(gm_ttu09lij36f8c) == 8 && offsetof(gm_ttu09lij36f8c, f0) == 0 && offsetof(gm_ttu09lij36f8c, f1) == 32, "layout of `?Split`");
typedef struct { gm_ttu09lij36f8c f0; uint8_t f1; uint8_t pe[7]; } gm_tu3261i9p5758;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_ten6g22fo1lnu) == 48 && _Alignof(gm_ten6g22fo1lnu) == 8 && offsetof(gm_ten6g22fo1lnu, f0) == 0 && offsetof(gm_ten6g22fo1lnu, f1) == 8, "layout of `Slot(u32, ?View)`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbil905j7kv47 f2; } gm_tn8h8p6g79tcs;
_Static_assert(sizeof(gm_tu3261i9p5758) == 48 && _Alignof(gm_tu3261i9p5758) == 8 && offsetof(gm_tu3261i9p5758, f0) == 0 && offsetof(gm_tu3261i9p5758, f1) == 40, "layout of `??View`");
_Static_assert(sizeof(gm_tn8h8p6g79tcs) == 72 && _Alignof(gm_tn8h8p6g79tcs) == 8 && offsetof(gm_tn8h8p6g79tcs, f0) == 0 && offsetof(gm_tn8h8p6g79tcs, f1) == 16 && offsetof(gm_tn8h8p6g79tcs, f2) == 24, "layout of `VariantDef`");
typedef struct { uint64_t f0; gm_tn8h8p6g79tcs f1; } gm_tr07c0cocqm1g;
_Static_assert(sizeof(gm_tr07c0cocqm1g) == 80 && _Alignof(gm_tr07c0cocqm1g) == 8 && offsetof(gm_tr07c0cocqm1g, f0) == 0 && offsetof(gm_tr07c0cocqm1g, f1) == 8, "layout of `(usize, VariantDef)`");
struct gm_fr_add_member_name_j3i0eje {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_debug_view_gp38euq {
    gm_frame h;
    gm_ttu09lij36f8c l2; /* v */
    gm_ttu09lij36f8c ret;
};
struct gm_fr_define_enum_v780plg {
    gm_frame h;
    gm_tn8h8p6g79tcs l14; /* v */
    gm_trqfvmjtt4sij l15; /* items */
    gm_tn8h8p6g79tcs l20; /* v */
    gm_b16_8 ret;
};
struct gm_fr_define_view_sob497j {
    gm_frame h;
    gm_ttu09lij36f8c l2; /* cached */
    gm_trqfvmjtt4sij l7; /* members */
    gm_ti1pf1a08scv7 l8; /* taken */
    gm_trqfvmjtt4sij l11; /* labels */
    gm_trqfvmjtt4sij l30; /* arms */
    gm_tpautr4br7h3l l31; /* def */
    gm_trqfvmjtt4sij l32; /* names */
    gm_t0mglksrkfa5e l35; /* f */
    gm_t0mglksrkfa5e l40; /* f */
    gm_trqfvmjtt4sij l43; /* names */
    gm_t0mglksrkfa5e l46; /* f */
    gm_trqfvmjtt4sij l48; /* arms */
    gm_t0mglksrkfa5e l52; /* f */
    gm_trqfvmjtt4sij l56; /* names */
    gm_tn8h8p6g79tcs l59; /* vd */
    gm_trqfvmjtt4sij l61; /* arms */
    gm_tn8h8p6g79tcs l65; /* vd */
    gm_trqfvmjtt4sij l67; /* body */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_3v2gjd4_3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dpjcq5f {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_js3tkq1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_k21v01c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_tv2p23d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_2955pua {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_a65f8nu {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_e13ikfp {
    gm_frame h;
    gm_ttu09lij36f8c l2; /* default */
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_enum_info_61n2nkp {
    gm_frame h;
    gm_t4ml5v7ugcjrt ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_722uua4 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_2buf226 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_5dt56rc {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_n07jd99 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_p1k923m {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_b1hf3tu_12 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_13 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_4 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_format_08mmoe2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_0bd7vot {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3qphnbe {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6a91mh8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7c4i91d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7nu71mn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8ibn6ei {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_cn4968h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hn5gv7p {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_ivs3cj0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jk4dii4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_kl4ha3s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lfjb9aq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_of6149p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_phh9f1s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tc7tn98 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ubnq9mq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_v301q4v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_fq78978 {
    gm_frame h;
    gm_ttsm01t0d8srg ret;
};
struct gm_fr_get_p217beu {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_ffgu6bs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_roafia8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_tnfeen1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_map_5kr0r9p {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_9mnq5mu {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_cuh4fs9 {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_is_aggregate_buh1uic {
    gm_frame h;
    gm_tpautr4br7h3l l2; /* def */
    gm_tn8h8p6g79tcs l6; /* v */
    uint8_t ret;
};
struct gm_fr_is_signed_integer_ige9b74 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_7nhp7gb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_l22e6mq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_td9pjmr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_hebjkbg {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_nkn0rq8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_odgtuo9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_ghvav22 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_layout_of_e6hfj1r {
    gm_frame h;
    gm_tbccvikg6b96e ret;
};
struct gm_fr_list_58nr42v_3 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_at7dsst {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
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
struct gm_fr_offsets_eh6vfle {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_packed_v79gj1r {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_pad_juftt9c {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_pointer_view_efkbf4q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_pop_knqt0be {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_bpovr2k_3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_m7lva8q {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_member_eubf7s6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_union_m2cqbk2 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* decls */
    gm_b0_1 ret;
};
struct gm_fr_put_00pon0c {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_25ngckq {
    gm_frame h;
    gm_ttu09lij36f8c l2; /* v */
    gm_b0_1 ret;
};
struct gm_fr_put_5c6qgui {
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
struct gm_fr_regrow_4usjfl0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h9tbucc_3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reserve_40g0de6 {
    gm_frame h;
    gm_ttu09lij36f8c l4; /* v */
    gm_ttu09lij36f8c ret;
};
struct gm_fr_scalar_f0e206b {
    gm_frame h;
    gm_ttu09lij36f8c ret;
};
struct gm_fr_show_5qbi623 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_size_dmhtkib {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_size_of_k0fluj2 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_static_assert_15uo2jf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_target_view_ams6b9s {
    gm_frame h;
    gm_ttu09lij36f8c l2; /* cached */
    gm_b16_8 ret;
};
struct gm_fr_to_i64_4cgpvak {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_t913bb735pvt5 ret;
};
struct gm_fr_to_i64_hbv6udc {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_t913bb735pvt5 ret;
};
struct gm_fr_unique_view_members_3bvsjcm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_usize_ty_9mijhtc {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_view_defs_u461okc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_view_kind_pth6nol {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_view_number_29hi30b {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_view_qkqm3in {
    gm_frame h;
    gm_ttu09lij36f8c l2; /* cached */
    gm_ttu09lij36f8c l7; /* r */
    gm_ttu09lij36f8c l11; /* r */
    gm_ttu09lij36f8c l12; /* v */
    gm_ttu09lij36f8c ret;
};
struct gm_fr_views_bc1b3r4 {
    gm_frame h;
    gm_tqnu8rf6nctum ret;
};
struct gm_fr_write_dqbiqk0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_ier753o {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_u1no4ia {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_ue93873 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_vfiknt5 {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_member_name_j3i0eje(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_member_name_j3i0eje_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_adt_of_gej99vn(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void gm_f_debug_view_gp38euq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_debug_view_gp38euq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_define_enum_v780plg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_define_enum_v780plg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_define_view_sob497j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_define_view_sob497j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4_3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dpjcq5f(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_js3tkq1(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_k21v01c(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tv2p23d(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_2955pua(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_2955pua_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_a65f8nu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b0_1 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_a65f8nu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b0_1 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e13ikfp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e13ikfp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) void gm_f_enum_info_61n2nkp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_enum_info_61n2nkp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_722uua4(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_2buf226(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_5dt56rc(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_n07jd99(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_p1k923m(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_12(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_13(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_4(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_08mmoe2(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_08mmoe2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0bd7vot(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0bd7vot_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3qphnbe(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3qphnbe_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6a91mh8(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6a91mh8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7c4i91d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7c4i91d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7nu71mn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7nu71mn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8ibn6ei(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8ibn6ei_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_bqgl4hq(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_bqgl4hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cn4968h(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cn4968h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hn5gv7p(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hn5gv7p_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ivs3cj0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ivs3cj0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jk4dii4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jk4dii4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kl4ha3s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kl4ha3s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lfjb9aq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lfjb9aq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_of6149p(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_of6149p_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_phh9f1s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_phh9f1s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tc7tn98(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tc7tn98_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ubnq9mq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ubnq9mq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_utdcsob(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_utdcsob_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v301q4v(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v301q4v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_ttsm01t0d8srg gm_f_get_fq78978(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_p217beu(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_get_v0dhnfj(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ffgu6bs(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ffgu6bs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_roafia8(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_roafia8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_tnfeen1(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_tnfeen1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint64_t gm_f_hash64_apkb7bo(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_hash_map_5kr0r9p(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_5kr0r9p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_9mnq5mu(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_9mnq5mu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_cuh4fs9(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_cuh4fs9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_text_4aekv10(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_text_4aekv10_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_aggregate_buh1uic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_is_aggregate_buh1uic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_ige9b74(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_s66djm7(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_l22e6mq(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_hebjkbg(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_ghvav22(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_3(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_at7dsst(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_at7dsst_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) void gm_f_member_name_mj2bvs3(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_member_name_mj2bvs3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_packed_v79gj1r(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_packed_v79gj1r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_pad_juftt9c(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_pad_juftt9c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_pointer_view_efkbf4q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_pointer_view_efkbf4q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tkn42u7na3t81 gm_f_pop_knqt0be(void * a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_m7lva8q(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_m7lva8q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_member_eubf7s6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_member_eubf7s6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_union_m2cqbk2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_union_m2cqbk2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_00pon0c(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b0_1 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_00pon0c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b0_1 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_25ngckq(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_25ngckq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4usjfl0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4usjfl0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_remove_6blu1gh(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_repr_53quqki(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_repr_53quqki_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_reserve_40g0de6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_reserve_40g0de6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_scalar_f0e206b(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) gm_ttu09lij36f8c gm_f_scalar_f0e206b_c(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_split_once_mqcu1ce(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_static_assert_15uo2jf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_static_assert_15uo2jf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_target_view_ams6b9s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_target_view_ams6b9s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_to_i128_4k46qfq(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_to_i64_4cgpvak(const void * a0);
inline __attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_to_i64_hbv6udc(const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unique_view_members_3bvsjcm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unique_view_members_3bvsjcm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_unique_with_mffff7e(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_unique_with_mffff7e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_9mijhtc(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_9mijhtc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_view_defs_u461okc(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_view_kind_pth6nol(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_view_kind_pth6nol_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint64_t gm_f_view_number_29hi30b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint64_t gm_f_view_number_29hi30b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_view_qkqm3in(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_view_qkqm3in_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_views_bc1b3r4(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_views_bc1b3r4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_av01663(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_av01663_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dqbiqk0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dqbiqk0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ier753o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ier753o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oepvt6a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oepvt6a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_s3v41br(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_s3v41br_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u1no4ia(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u1no4ia_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ue93873(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ue93873_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vfiknt5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vfiknt5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashb2nno7n67r(const uint8_t *v, uint64_t h);
extern const gm_cgsmfcq937e_5_t gm_cgsmfcq937e_5[1] __attribute__((aligned(8)));
extern const uint8_t gm_s0dhnude2n5fe[8];
extern const uint8_t gm_s137iv03ua7e7[30];
extern const uint8_t gm_s1csgs22c4bhh[13];
extern const uint8_t gm_s1dmrsprfdp53[8];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3p17h7dbk8us[8];
extern const uint8_t gm_s420tm9ua7ggg[4];
extern const uint8_t gm_s44ek1gecbajs[7];
extern const uint8_t gm_s4v09sn49l08n[7];
extern const uint8_t gm_s557bv2sfqcom[6];
extern const uint8_t gm_s5qkai093c1q0[6];
extern const uint8_t gm_s5qpqp0tch0l9[7];
extern const uint8_t gm_s6l0iqp1ptptl[17];
extern const uint8_t gm_s77aa5te2lvj3[6];
extern const uint8_t gm_s8s03uo3h8dsp[9];
extern const uint8_t gm_sakkgen9m77d6[16];
extern const uint8_t gm_sdtv0pa4ahtps[52];
extern const uint8_t gm_sead5oitv3opu[39];
extern const uint8_t gm_selmtbgalekup[10];
extern const uint8_t gm_sfbr39r30psvt[4];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_shhr1hlq1ethc[4];
extern const uint8_t gm_si68bogf7eu32[8];
extern const uint8_t gm_sjeopa747clpb[4];
extern const uint8_t gm_sk2tgsi47prt7[14];
extern const uint8_t gm_sk8hn2ar9njah[15];
extern const uint8_t gm_sko48juemga53[34];
extern const uint8_t gm_smg3p90in08sb[10];
extern const uint8_t gm_snokcvhtidt97[6];
extern const uint8_t gm_so31m6feg820p[4];
extern const uint8_t gm_soim4k70n6bc7[3];
extern const uint8_t gm_sonrpqr05q208[14];
extern const uint8_t gm_soulf4opjqcvv[10];
extern const uint8_t gm_sp75410cl55v2[13];
extern const uint8_t gm_sqmf3k0nnjf4r[4];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcs9q7ghsrcgv5[];
extern const uint8_t gm_ss3lpq4se4ir5[5];
extern const uint8_t gm_stc6hgo9kskc3[8];
extern const uint8_t gm_stntm4cqqrhf7[7];
extern const uint8_t gm_sts5j6f5pkov0[5];
extern const uint8_t gm_sumv38t63phct[14];
extern const uint8_t gm_sv3d9namfmaua[9];
extern const uint8_t gm_svmo2cukmep6f[9];
extern const gm_tmpl gm_tpl0o9c14r51hfo;
extern const gm_tmpl gm_tpl1avjsgn54rqb;
extern const gm_tmpl gm_tpl3qt6ss8l9cgf;
extern const gm_tmpl gm_tpl48h8br68c917;
extern const gm_tmpl gm_tpl4g6bpqlb10dt;
extern const gm_tmpl gm_tpl4n3cnfr6vo96;
extern const gm_tmpl gm_tpl4u6a7su34sch;
extern const gm_tmpl gm_tpl5r25bpo8hobt;
extern const gm_tmpl gm_tpl6d7dqphpmhs7;
extern const gm_tmpl gm_tpl6gp425a13qgr;
extern const gm_tmpl gm_tplbr5d1kr4l84u;
extern const gm_tmpl gm_tplcouqld11oeil;
extern const gm_tmpl gm_tpldofkl5m8hqug;
extern const gm_tmpl gm_tplf27d39e1vcer;
extern const gm_tmpl gm_tplg05c24rh8peq;
extern const gm_tmpl gm_tplg24lfmv0pffq;
extern const gm_tmpl gm_tpli8aunvo88ks7;
extern const gm_tmpl gm_tpliig5tr0gjn5a;
extern const gm_tmpl gm_tplm3dvc32djhr7;
extern const gm_tmpl gm_tplpnk24geo6qd8;
extern const gm_tmpl gm_tplvdft4iatcp17;
extern const gm_tmpl gm_tplvdkp4jmav7jr;
extern const gm_tmpl gm_tplvkf7arb107q2;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_member_name_j3i0eje(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_member_name_j3i0eje F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l1; /* name */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 880);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_put_5c6qgui((void *)NULL, cx, NULL, t3, t4, ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_member_name_j3i0eje_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_member_name_j3i0eje F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l1; /* name */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 880);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_put_5c6qgui_sso7d0d((void *)NULL, cx, NULL, t3, t4, ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4_3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3v2gjd4_3 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dpjcq5f(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dpjcq5f F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_js3tkq1(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_js3tkq1 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_k21v01c(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_k21v01c F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tv2p23d(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_tv2p23d F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_2955pua(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_entry_2955pua F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint8_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 551u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_2buf226(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_ffgu6bs((void *)NULL, cx, NULL, t28);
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
        uint8_t t64 = gm_l2;
        gm_th2lqbo77pvsc t65;
        GM_ST(uint8_t, (uint8_t *)&t65 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t65 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t65 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t63);
        GM_ST(uint8_t, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_2955pua_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_entry_2955pua F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint8_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 551u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_2buf226(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_ffgu6bs_sso7d0d((void *)NULL, cx, NULL, t28);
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
        uint8_t t64 = gm_l2;
        gm_th2lqbo77pvsc t65;
        GM_ST(uint8_t, (uint8_t *)&t65 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t65 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t65 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t63);
        GM_ST(uint8_t, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_a65f8nu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b0_1 a2) {
    struct gm_fr_entry_a65f8nu F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    gm_b0_1 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 517u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_n07jd99(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 8);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 8) + 8);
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
        gm_b0_1 t29 = gm_f_grow_tnfeen1((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 8);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint64_t t63 = gm_l1;
    gm_t4ce0jd3tdro4 t64;
    GM_ST(uint64_t, ((uint8_t *)&t64 + 0), t63);
    GM_ST(gm_b0_1, ((uint8_t *)&t64 + 8), GM_ZERO(gm_b0_1));
    GM_ST(gm_t4ce0jd3tdro4, ((uint8_t *)t62), t64);
    void * t65 = gm_l6;
    void * t66 = (void *)((uint8_t *)t65);
    void * t67 = gm_l6;
    void * t68 = (void *)(((uint8_t *)t67) + 8);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t66);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t68);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_a65f8nu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b0_1 a2) {
    struct gm_fr_entry_a65f8nu F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    gm_b0_1 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 517u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_n07jd99(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 8);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 8) + 8);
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
        gm_b0_1 t29 = gm_f_grow_tnfeen1_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 8);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint64_t t63 = gm_l1;
    gm_t4ce0jd3tdro4 t64;
    GM_ST(uint64_t, ((uint8_t *)&t64 + 0), t63);
    GM_ST(gm_b0_1, ((uint8_t *)&t64 + 8), GM_ZERO(gm_b0_1));
    GM_ST(gm_t4ce0jd3tdro4, ((uint8_t *)t62), t64);
    void * t65 = gm_l6;
    void * t66 = (void *)((uint8_t *)t65);
    void * t67 = gm_l6;
    void * t68 = (void *)(((uint8_t *)t67) + 8);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t66);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t68);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e13ikfp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_entry_e13ikfp F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 589u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_5dt56rc(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 48);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 48) + 8);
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
        gm_b0_1 t29 = gm_f_grow_roafia8((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 48);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        uint32_t t63 = gm_l1;
        gm_ttu09lij36f8c t64 = GM_LD(gm_ttu09lij36f8c, ((uint8_t *)a2));
        gm_ten6g22fo1lnu t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_ttu09lij36f8c, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_ten6g22fo1lnu, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e13ikfp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_entry_e13ikfp F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 589u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_5dt56rc(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 48);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 48) + 8);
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
        gm_b0_1 t29 = gm_f_grow_roafia8_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 48);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        uint32_t t63 = gm_l1;
        gm_ttu09lij36f8c t64 = GM_LD(gm_ttu09lij36f8c, ((uint8_t *)a2));
        gm_ten6g22fo1lnu t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_ttu09lij36f8c, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_ten6g22fo1lnu, ((uint8_t *)t62), t65);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_722uua4(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_722uua4 F;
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
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_2buf226(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_2buf226(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_2buf226 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_5dt56rc(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_5dt56rc F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 48);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_td9pjmr(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_n07jd99(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_n07jd99 F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 8);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_p1k923m(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_p1k923m F;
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
    uint64_t t11 = gm_f_key_hash_hebjkbg(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_n07jd99(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_12(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_12 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_13(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_13 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_4(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_4 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_08mmoe2(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_08mmoe2 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s6l0iqp1ptptl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(16));
    gm_b16_8 t3 = gm_f_format_bqgl4hq((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplpnk24geo6qd8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_08mmoe2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_08mmoe2 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s6l0iqp1ptptl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(16));
    gm_b16_8 t3 = gm_f_format_bqgl4hq_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplpnk24geo6qd8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0bd7vot(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_0bd7vot F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfbr39r30psvt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli8aunvo88ks7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0bd7vot_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_0bd7vot F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfbr39r30psvt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli8aunvo88ks7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3qphnbe(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3qphnbe F;
    gm_t4d55u65a2eb7 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1dmrsprfdp53));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_utdcsob((void *)NULL, cx, NULL, &(*(gm_t4d55u65a2eb7 *)((uint8_t *)a0)), ((void *)&gm_tpl5r25bpo8hobt), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3qphnbe_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3qphnbe F;
    gm_t4d55u65a2eb7 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1dmrsprfdp53));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_utdcsob_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t4d55u65a2eb7 *)((uint8_t *)a0)), ((void *)&gm_tpl5r25bpo8hobt), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6a91mh8(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6a91mh8 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5qpqp0tch0l9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_bqgl4hq((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tpl6gp425a13qgr), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6a91mh8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6a91mh8 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5qpqp0tch0l9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_bqgl4hq_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tpl6gp425a13qgr), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7c4i91d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_7c4i91d F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqmf3k0nnjf4r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4n3cnfr6vo96), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7c4i91d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_7c4i91d F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqmf3k0nnjf4r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4n3cnfr6vo96), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7nu71mn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7nu71mn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0dhnude2n5fe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbr5d1kr4l84u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7nu71mn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7nu71mn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0dhnude2n5fe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbr5d1kr4l84u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8ibn6ei(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_8ibn6ei F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp75410cl55v2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplm3dvc32djhr7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8ibn6ei_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_8ibn6ei F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp75410cl55v2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplm3dvc32djhr7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cn4968h(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_cn4968h F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sv3d9namfmaua));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3qt6ss8l9cgf), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cn4968h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_cn4968h F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sv3d9namfmaua));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3qt6ss8l9cgf), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hn5gv7p(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hn5gv7p F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8s03uo3h8dsp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl6d7dqphpmhs7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hn5gv7p_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hn5gv7p F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8s03uo3h8dsp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl6d7dqphpmhs7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ivs3cj0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ivs3cj0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sko48juemga53));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(33));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4u6a7su34sch), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ivs3cj0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ivs3cj0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sko48juemga53));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(33));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4u6a7su34sch), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jk4dii4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jk4dii4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stc6hgo9kskc3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4g6bpqlb10dt), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jk4dii4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jk4dii4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stc6hgo9kskc3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4g6bpqlb10dt), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kl4ha3s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kl4ha3s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soulf4opjqcvv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1avjsgn54rqb), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kl4ha3s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kl4ha3s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soulf4opjqcvv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1avjsgn54rqb), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lfjb9aq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_lfjb9aq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss3lpq4se4ir5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplg05c24rh8peq), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lfjb9aq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_lfjb9aq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss3lpq4se4ir5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplg05c24rh8peq), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_of6149p(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_of6149p F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s77aa5te2lvj3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0o9c14r51hfo), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_of6149p_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_of6149p F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s77aa5te2lvj3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0o9c14r51hfo), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_phh9f1s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_phh9f1s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sead5oitv3opu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvkf7arb107q2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_phh9f1s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_phh9f1s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sead5oitv3opu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvkf7arb107q2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tc7tn98(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_tc7tn98 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so31m6feg820p));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldofkl5m8hqug), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tc7tn98_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_tc7tn98 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so31m6feg820p));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldofkl5m8hqug), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ubnq9mq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ubnq9mq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svmo2cukmep6f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplcouqld11oeil), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ubnq9mq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ubnq9mq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svmo2cukmep6f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplcouqld11oeil), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v301q4v(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_v301q4v F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s137iv03ua7e7));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplvdkp4jmav7jr), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v301q4v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_v301q4v F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s137iv03ua7e7));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplvdkp4jmav7jr), t2);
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
inline __attribute__((aligned(4))) gm_ttsm01t0d8srg gm_f_get_fq78978(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_fq78978 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_p1k923m(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_ttsm01t0d8srg t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    gm_ttsm01t0d8srg t12;
    GM_ST(gm_b0_1, ((uint8_t *)&t12), GM_ZERO(gm_b0_1));
    ((uint8_t *)&t12)[0] = 1;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_p217beu(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_p217beu F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 130u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_722uua4(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tqs5p4n2tq19v t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 24) + 16));
    gm_tqs5p4n2tq19v t13;
    GM_ST(uint8_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[1] = 1;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ffgu6bs(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_ffgu6bs F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_4));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ffgu6bs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_ffgu6bs F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_4));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_roafia8(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_roafia8 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)48ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_13));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_roafia8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_roafia8 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)48ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_13));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_tnfeen1(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_tnfeen1 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_12));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_tnfeen1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_tnfeen1 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_12));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_5kr0r9p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_5kr0r9p F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_dpjcq5f();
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
inline __attribute__((aligned(4))) void gm_f_hash_map_9mnq5mu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_9mnq5mu F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_tv2p23d();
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
inline __attribute__((aligned(4))) void gm_f_hash_map_cuh4fs9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_cuh4fs9 F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_k21v01c();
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_ige9b74(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_signed_integer_ige9b74 F;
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
    uint8_t t6 = gm_f_is_signed_integer_s66djm7(t4, GM_CONV(gm_csguankko4lmhd, t5));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_td9pjmr F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 101u);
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
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)t11));
    void * t13 = gm_l1;
    uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)t13));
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
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_nkn0rq8 F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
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
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash467d5cm1d5(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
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
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_layout_of_e6hfj1r F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&(*(gm_tbccvikg6b96e *)gm_out), (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_layout_of_e6hfj1r F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_sso7d0d((void *)&(*(gm_tbccvikg6b96e *)gm_out), (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_3(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_58nr42v_3 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3v2gjd4_3();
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
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_58nr42v_3 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3v2gjd4_3();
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
inline __attribute__((aligned(4))) void gm_f_list_at7dsst(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_at7dsst F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_js3tkq1();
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
inline __attribute__((aligned(4))) void gm_f_list_at7dsst_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_at7dsst F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_js3tkq1();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_offsets_eh6vfle F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_of_e6hfj1r((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_offsets_eh6vfle F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_of_e6hfj1r_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tkn42u7na3t81 gm_f_pop_knqt0be(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_knqt0be F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_t88rcucg1b7uk gm_l2; /* x */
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
        gm_tkn42u7na3t81 t6;
        memset(&t6, 0, sizeof t6);
        F.ret = t6;
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint64_t t10 = gm_l1;
    uint64_t x13 = t10;
    uint64_t r11 = (uint64_t)(x13 - ((uint64_t)1ULL)); bool o12 = r11 > x13;
    if (o12) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
    uint64_t t14 = r11;
    if ((uintptr_t)t14 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t14, t9, gm_srcrgc9bkquf6nr, 148, 10);
    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t8) + (uintptr_t)t14 * 4));
    gm_l2 = t15;
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t17) + 8));
    uint64_t t20 = gm_l1;
    uint64_t x23 = t20;
    uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
    if (o22) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t24 = r21;
    uint64_t t25 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t26 = (uintptr_t)t24;
    if (t25 > t26 || t26 > (uintptr_t)t19) gm_trap_slice(t25, t26, t19, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t27 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t28);
    gm_t88rcucg1b7uk t29 = gm_l2;
    gm_tkn42u7na3t81 t30;
    GM_ST(uint8_t, (uint8_t *)&t30 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t30 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t30), t29);
    ((uint8_t *)&t30)[4] = 1;
    F.ret = t30;
    goto gm_fret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bpovr2k_3 F;
    void * gm_l0; /* l */
    gm_tcmkompbl09il gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3v2gjd4_3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h9tbucc_3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bpovr2k_3 F;
    void * gm_l0; /* l */
    gm_tcmkompbl09il gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3v2gjd4_3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h9tbucc_3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_m7lva8q(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_m7lva8q F;
    void * gm_l0; /* l */
    gm_tbccvikg6b96e gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_js3tkq1();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4usjfl0((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_m7lva8q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_m7lva8q F;
    void * gm_l0; /* l */
    gm_tbccvikg6b96e gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_js3tkq1();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4usjfl0_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_00pon0c(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b0_1 a2) {
    struct gm_fr_put_00pon0c F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    gm_b0_1 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_f_entry_a65f8nu((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, GM_ZERO(gm_b0_1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t4) {
        void * t5 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_00pon0c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b0_1 a2) {
    struct gm_fr_put_00pon0c F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    gm_b0_1 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_f_entry_a65f8nu_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, GM_ZERO(gm_b0_1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t4) {
        void * t5 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_25ngckq(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_put_25ngckq F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l1;
        gm_ttu09lij36f8c t4 = GM_LD(gm_ttu09lij36f8c, ((uint8_t *)&F.l2));
        gm_f_entry_e13ikfp((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        memmove(((uint8_t *)t6), ((uint8_t *)&F.l2), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_25ngckq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_put_25ngckq F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l1;
        gm_ttu09lij36f8c t4 = GM_LD(gm_ttu09lij36f8c, ((uint8_t *)&F.l2));
        gm_f_entry_e13ikfp_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        memmove(((uint8_t *)t6), ((uint8_t *)&F.l2), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_put_5c6qgui F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint8_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_f_entry_2955pua((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint8_t t7 = gm_l2;
        GM_ST(uint8_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_put_5c6qgui F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint8_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_f_entry_2955pua_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint8_t t7 = gm_l2;
        GM_ST(uint8_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4usjfl0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4usjfl0 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4usjfl0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4usjfl0 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h9tbucc_3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h9tbucc_3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) void gm_f_scalar_f0e206b(void *gm_out, gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_scalar_f0e206b F;
    gm_b16_8 gm_l0; /* cty */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgsmfcq937e_5));
    gm_t6j6smj7qoctu t4;
    GM_ST(gm_b16_8, ((uint8_t *)&t4 + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&t4 + 16), t3);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t4);
    ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_5qbi623 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_b16_8 t6 = gm_f_show_kmjeh8s((void *)NULL, cx, NULL, t4, t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_5qbi623 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_b16_8 t6 = gm_f_show_kmjeh8s_sso7d0d((void *)NULL, cx, NULL, t4, t5);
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_dmhtkib F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint64_t t5 = gm_f_size_of_k0fluj2((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_dmhtkib F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint64_t t5 = gm_f_size_of_k0fluj2_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_k0fluj2 F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_k0fluj2 F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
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
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_starts_with_6vvt01e F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t4 = (t2 > t3);
    if (t4) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t8 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    gm_b16_8 t10 = gm_l1;
    uint8_t t11 = (gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_static_assert_15uo2jf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_static_assert_15uo2jf F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l1; /* cty */
    uint64_t gm_l2; /* size */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)((((uint8_t *)t2) + 944) + 112);
    gm_b16_8 t4 = gm_l1;
    uint64_t t5 = gm_l2;
    gm_t3877pk7lv748 t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t4);
    GM_ST(uint64_t, ((uint8_t *)&t6 + 16), t5);
    gm_b0_1 t7 = gm_f_write_u1no4ia((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_static_assert_15uo2jf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_static_assert_15uo2jf F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l1; /* cty */
    uint64_t gm_l2; /* size */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)((((uint8_t *)t2) + 944) + 112);
    gm_b16_8 t4 = gm_l1;
    uint64_t t5 = gm_l2;
    gm_t3877pk7lv748 t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t4);
    GM_ST(uint64_t, ((uint8_t *)&t6 + 16), t5);
    gm_b0_1 t7 = gm_f_write_u1no4ia_sso7d0d((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_to_i64_4cgpvak(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_i64_4cgpvak F;
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t913bb735pvt5 t2 = gm_f_to_i64_hbv6udc(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_to_i64_hbv6udc(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_i64_hbv6udc F;
    __int128 gm_l1; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 233u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_ta24rd13gupia gm_l2;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_to_i128_4k46qfq((void *)&gm_l2, &t2);
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t3) {
        __int128 t4 = GM_LD(__int128, ((uint8_t *)&gm_l2));
        gm_l1 = t4;
    } else {
        gm_t913bb735pvt5 t5;
        memset(&t5, 0, sizeof t5);
        F.ret = t5;
        goto gm_fret;
    }
    __int128 t6 = gm_l1;
    gm_t913bb735pvt5 t7;
    int64_t t8 = (int64_t)t6;
    gm_t913bb735pvt5 t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(int64_t, ((uint8_t *)&t9), t8);
    ((uint8_t *)&t9)[8] = 1;
    gm_t913bb735pvt5 t10;
    memset(&t10, 0, sizeof t10);
    t7 = ((__int128)(t6) >= ((__int128)(((unsigned __int128)18446744073709551615ULL << 64) | 9223372036854775808ULL)) && ((__int128)(t6) < 0 || (unsigned __int128)(t6) <= (((unsigned __int128)0ULL << 64) | 9223372036854775807ULL))) ? t9 : t10;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unique_view_members_3bvsjcm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_unique_view_members_3bvsjcm F;
    gm_b16_8 gm_l0; /* names */
    void * gm_l1; /* taken */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    void * t3 = gm_l1;
    gm_b16_8 t4 = gm_f_unique_with_mffff7e((void *)NULL, cx, NULL, t2, t3, ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unique_view_members_3bvsjcm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_unique_view_members_3bvsjcm F;
    gm_b16_8 gm_l0; /* names */
    void * gm_l1; /* taken */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    void * t3 = gm_l1;
    gm_b16_8 t4 = gm_f_unique_with_mffff7e_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_view_defs_u461okc(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_view_defs_u461okc F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((((uint8_t *)t2) + 944) + 112));
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dqbiqk0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_dqbiqk0 F;
    void * gm_l0; /* l */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sjeopa747clpb));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplvdft4iatcp17), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dqbiqk0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_dqbiqk0 F;
    void * gm_l0; /* l */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sjeopa747clpb));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplvdft4iatcp17), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ier753o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_ier753o F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sonrpqr05q208));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b0_1 t4 = gm_f_write_av01663((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplf27d39e1vcer), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ier753o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_ier753o F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sonrpqr05q208));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b0_1 t4 = gm_f_write_av01663_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplf27d39e1vcer), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u1no4ia(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_u1no4ia F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdtv0pa4ahtps));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b0_1 t4 = gm_f_write_oepvt6a((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplg24lfmv0pffq), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u1no4ia_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_u1no4ia F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdtv0pa4ahtps));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b0_1 t4 = gm_f_write_oepvt6a_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplg24lfmv0pffq), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ue93873(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_ue93873 F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1csgs22c4bhh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b0_1 t4 = gm_f_write_av01663((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpliig5tr0gjn5a), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ue93873_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_ue93873 F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1csgs22c4bhh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b0_1 t4 = gm_f_write_av01663_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpliig5tr0gjn5a), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vfiknt5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_vfiknt5 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_selmtbgalekup));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b0_1 t4 = gm_f_write_s3v41br((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpl48h8br68c917), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vfiknt5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_vfiknt5 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_selmtbgalekup));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b0_1 t4 = gm_f_write_s3v41br_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpl48h8br68c917), t3);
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
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h) {
    uint64_t n = GM_LD(uintptr_t, v + 8); const uint8_t *d = GM_LD(void *, v);
    h = gm_mix64(h, n);
    h = gm_mix_bytes(h, d, n);
    return h;
}
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint32_t, v));
}
inline uint64_t gm_hashb2nno7n67r(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint64_t, v));
}
inline __attribute__((aligned(4))) void gm_f_debug_view_gp38euq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_debug_view_gp38euq F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l3; /* p */
    GM_STACK_CHECK(&F, 114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tkn42u7na3t81 gm_l4;
    void * t5 = gm_l0;
    uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)t5) + 944) + 104));
    if (t6) {
        void * t7 = gm_l0;
        gm_t88rcucg1b7uk t8 = gm_l1;
        gm_f_view_qkqm3in((void *)&(*(gm_ttu09lij36f8c *)gm_out), (void *)NULL, cx, NULL, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t9 = gm_l0;
    GM_ST(uint8_t, ((((uint8_t *)t9) + 944) + 104), ((uint8_t)1));
    {
        void * t10 = gm_l0;
        gm_t88rcucg1b7uk t11 = gm_l1;
        gm_f_view_qkqm3in((void *)&F.l2, (void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t12 = gm_l0;
            void * t13 = (void *)((((uint8_t *)t12) + 944) + 64);
            gm_tkn42u7na3t81 t14 = gm_f_pop_knqt0be(t13);
            gm_l4 = t14;
            uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
            if (!t15) {
                goto gm_lb1;
            }
            gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l4));
            gm_l3 = t16;
            {
                void * t17 = gm_l0;
                gm_t88rcucg1b7uk t18 = gm_l3;
                gm_b0_1 t19 = gm_f_define_view_sob497j((void *)NULL, cx, NULL, t17, t18);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t20 = gm_l0;
    GM_ST(uint8_t, ((((uint8_t *)t20) + 944) + 104), ((uint8_t)0));
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
inline __attribute__((aligned(4))) void gm_f_debug_view_gp38euq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_debug_view_gp38euq F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l3; /* p */
    GM_STACK_CHECK(&F, 114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tkn42u7na3t81 gm_l4;
    void * t5 = gm_l0;
    uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)t5) + 944) + 104));
    if (t6) {
        void * t7 = gm_l0;
        gm_t88rcucg1b7uk t8 = gm_l1;
        gm_f_view_qkqm3in_sso7d0d((void *)&(*(gm_ttu09lij36f8c *)gm_out), (void *)NULL, cx, NULL, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t9 = gm_l0;
    GM_ST(uint8_t, ((((uint8_t *)t9) + 944) + 104), ((uint8_t)1));
    {
        void * t10 = gm_l0;
        gm_t88rcucg1b7uk t11 = gm_l1;
        gm_f_view_qkqm3in_sso7d0d((void *)&F.l2, (void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t12 = gm_l0;
            void * t13 = (void *)((((uint8_t *)t12) + 944) + 64);
            gm_tkn42u7na3t81 t14 = gm_f_pop_knqt0be(t13);
            gm_l4 = t14;
            uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
            if (!t15) {
                goto gm_lb1;
            }
            gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l4));
            gm_l3 = t16;
            {
                void * t17 = gm_l0;
                gm_t88rcucg1b7uk t18 = gm_l3;
                gm_b0_1 t19 = gm_f_define_view_sob497j_sso7d0d((void *)NULL, cx, NULL, t17, t18);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t20 = gm_l0;
    GM_ST(uint8_t, ((((uint8_t *)t20) + 944) + 104), ((uint8_t)0));
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_define_enum_v780plg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_define_enum_v780plg F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* view */
    void * gm_l3; /* def */
    gm_t88rcucg1b7uk gm_l4; /* tag */
    gm_b16_8 gm_l5; /* variants */
    gm_th5c3ge61oapm gm_l6; /* info */
    gm_b16_8 gm_l7; /* name */
    uint64_t gm_l8; /* n */
    gm_b16_8 gm_l9; /* prefix */
    uint64_t gm_l10; /* k */
    uint8_t gm_l11; /* clash */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    int64_t gm_l16; /* lo */
    int64_t gm_l17; /* hi */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_b16_8 gm_l21; /* e */
    int64_t gm_l22; /* value */
    uint64_t gm_l23; /* natural */
    gm_tc0nbpdhofi37 gm_l24; /* <tmp> */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* s */
    uint64_t gm_l28; /* bits */
    uint8_t gm_l29; /* fits */
    uint64_t gm_l30; /* bits */
    int64_t gm_l31; /* wide */
    gm_b16_8 gm_l32; /* e */
    GM_STACK_CHECK(&F, 2301u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l33;
    gm_t4ml5v7ugcjrt gm_l34;
    uint8_t gm_l35;
    gm_tqs5p4n2tq19v gm_l36;
    gm_t913bb735pvt5 gm_l37;
    uint8_t gm_l38;
    {
        void * t25 = gm_l0;
        gm_t88rcucg1b7uk t26 = gm_l1;
        void * t27 = gm_f_adt_of_gej99vn(t25, GM_CONV(gm_csguankko4lmhd, t26));
        gm_l3 = t27;
        {
            {
                {
                    {
                        void * t28 = gm_l3;
                        uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t28) + 24) + 0));
                        uint8_t t30 = (uint8_t)(t29 == ((uint8_t)1ULL));
                        if (!t30) {
                            goto gm_lb2;
                        }
                        gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t28) + 24) + 8));
                        gm_l4 = t31;
                        gm_b16_8 t32 = GM_LD(gm_b16_8, (((((uint8_t *)t28) + 24) + 8) + 8));
                        gm_l5 = t32;
                        void * t33 = gm_l0;
                        gm_t88rcucg1b7uk t34 = gm_l1;
                        gm_f_enum_info_61n2nkp((void *)&gm_l34, (void *)NULL, cx, NULL, t33, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l34))[32] != 0);
                        if (t35) {
                            memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l34), 32);
                        } else {
                            void * t36 = gm_l0;
                            gm_t88rcucg1b7uk t37 = gm_l4;
                            gm_b16_8 t38 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t36, t37);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t38;
                            goto gm_fret;
                        }
                        gm_b16_8 t39 = gm_l2;
                        gm_l7 = t39;
                        gm_b16_8 t40 = gm_l2;
                        gm_b16_8 t41;
                        GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s557bv2sfqcom));
                        GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(5));
                        uint8_t t42 = gm_f_starts_with_6vvt01e(t40, t41);
                        uint8_t t43 = (uint8_t)!t42;
                        if (t43) {
                            void * t44 = gm_l0;
                            void * t45 = gm_l0;
                            gm_t88rcucg1b7uk t46 = gm_l1;
                            gm_b16_8 t47 = gm_f_show_5qbi623((void *)NULL, cx, NULL, t45, t46);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t48;
                            GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t47);
                            gm_b16_8 t49 = gm_f_format_kl4ha3s((void *)NULL, cx, NULL, t48);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&t49));
                            uint64_t t51 = gm_f_view_number_29hi30b((void *)NULL, cx, NULL, t44, t50);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l8 = t51;
                            uint64_t t52 = gm_l8;
                            gm_t4ce0jd3tdro4 t53;
                            GM_ST(uint64_t, ((uint8_t *)&t53 + 0), t52);
                            gm_b16_8 t54 = gm_f_format_8ibn6ei((void *)NULL, cx, NULL, t53);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&t54));
                            gm_l7 = t55;
                        }
                        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                        gm_l9 = t56;
                        gm_l10 = ((uint64_t)3ULL);
                        {
                            for (;;) {
                                if (!((uint8_t)1)) {
                                    goto gm_lb3;
                                }
                                {
                                    gm_l11 = ((uint8_t)0);
                                    gm_b16_8 t57 = gm_l5;
                                    gm_l12 = t57;
                                    gm_l13 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t58 = gm_l13;
                                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                            uint8_t t60 = (t58 < t59);
                                            if (!t60) {
                                                goto gm_lb6;
                                            }
                                            {
                                                void * t61 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                                uint64_t t63 = gm_l13;
                                                {
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&F.l14), (((uint8_t *)t61) + (uintptr_t)t63 * 72), 72);
                                                        }
                                                        {
                                                            void * t64 = gm_l0;
                                                            void * t65 = (void *)((((uint8_t *)t64) + 944) + 216);
                                                            gm_b16_8 t66 = gm_l9;
                                                            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                                            gm_t6j6smj7qoctu t68;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t68 + 0), t66);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t68 + 16), t67);
                                                            gm_b16_8 t69 = gm_f_format_of6149p((void *)NULL, cx, NULL, &t68);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&t69));
                                                            gm_tqs5p4n2tq19v t71 = gm_f_get_p217beu(t65, t70);
                                                            gm_l36 = t71;
                                                        }
                                                        {
                                                            {
                                                                uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l36))[1] != 0);
                                                                if (t72) {
                                                                    goto gm_lb12;
                                                                }
                                                                gm_l35 = ((uint8_t)0);
                                                                goto gm_lb11;
                                                            }
gm_lb12:;
                                                            {
                                                                gm_l35 = ((uint8_t)1);
                                                                goto gm_lb11;
                                                            }
gm_lb13:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 383, 16);
                                                        }
gm_lb11:;
                                                        uint8_t t73 = gm_l35;
                                                        if (t73) {
                                                            gm_l11 = ((uint8_t)1);
                                                        }
                                                        goto gm_lb9;
                                                    }
gm_lb10:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 382, 9);
                                                }
gm_lb9:;
                                            }
gm_lb8:;
                                            uint64_t t74 = gm_l13;
                                            uint64_t t75 = (uint64_t)((uint64_t)t74 + (uint64_t)((uint64_t)1ULL));
                                            gm_l13 = t75;
                                        }
                                    }
gm_lb6:;
                                    uint8_t t76 = gm_l11;
                                    uint8_t t77 = (uint8_t)!t76;
                                    if (t77) {
                                        goto gm_lb3;
                                    }
                                    gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                                    void * t79 = gm_l0;
                                    gm_t88rcucg1b7uk t80 = gm_l1;
                                    gm_b16_8 t81 = gm_f_show_5qbi623((void *)NULL, cx, NULL, t79, t80);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t82 = gm_l10;
                                    gm_b16_8 t83 = gm_f_hash_text_4aekv10((void *)NULL, cx, NULL, t81, t82);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6j6smj7qoctu t84;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t84 + 0), t78);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t84 + 16), t83);
                                    gm_b16_8 t85 = gm_f_format_of6149p((void *)NULL, cx, NULL, &t84);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
                                    gm_l9 = t86;
                                    uint64_t t87 = gm_l10;
                                    uint64_t r88; bool o89 = __builtin_add_overflow(t87, ((uint64_t)1ULL), &r88);
                                    if (o89) gm_trap("integer overflow in `+`", gm_srcs9q7ghsrcgv5, 387, 9);
                                    uint64_t t90 = r88;
                                    gm_l10 = t90;
                                }
gm_lb5:;
                            }
                        }
gm_lb3:;
                    }
                    {
                        gm_trqfvmjtt4sij t91;
                        gm_f_list_epvducg((void *)&t91, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l15 = t91;
                        gm_l16 = ((int64_t)0LL);
                        gm_l17 = ((int64_t)0LL);
                        gm_b16_8 t92 = gm_l5;
                        gm_l18 = t92;
                        gm_l19 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t93 = gm_l19;
                                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                uint8_t t95 = (t93 < t94);
                                if (!t95) {
                                    goto gm_lb14;
                                }
                                {
                                    void * t96 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                    uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                    uint64_t t98 = gm_l19;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l20), (((uint8_t *)t96) + (uintptr_t)t98 * 72), 72);
                                            }
                                            {
                                                gm_b16_8 t99 = gm_l9;
                                                gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                gm_t6j6smj7qoctu t101;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t101 + 0), t99);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t101 + 16), t100);
                                                gm_b16_8 t102 = gm_f_format_of6149p((void *)NULL, cx, NULL, &t101);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l21 = t102;
                                            }
                                            {
                                                gm_t913bb735pvt5 t103 = gm_f_to_i64_4cgpvak(&(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l20) + 24)));
                                                gm_l37 = t103;
                                            }
                                            uint8_t t104 = (uint8_t)((((uint8_t *)&gm_l37))[8] != 0);
                                            if (t104) {
                                                int64_t t105 = GM_LD(int64_t, ((uint8_t *)&gm_l37));
                                                gm_l22 = t105;
                                            } else {
                                                gm_l22 = ((int64_t)0LL);
                                            }
                                            int64_t t106 = gm_l16;
                                            int64_t t107 = gm_l22;
                                            int64_t t108 = (t106 < t107 ? t106 : t107);
                                            gm_l16 = t108;
                                            int64_t t109 = gm_l17;
                                            int64_t t110 = gm_l22;
                                            int64_t t111 = (t109 > t110 ? t109 : t110);
                                            gm_l17 = t111;
                                            void * t112 = gm_l0;
                                            void * t113 = (void *)((((uint8_t *)t112) + 944) + 216);
                                            gm_b16_8 t114 = gm_l21;
                                            gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
                                            gm_b0_1 t116 = gm_f_put_5c6qgui((void *)NULL, cx, NULL, t113, t115, ((uint8_t)1));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t117 = gm_l0;
                                            gm_b16_8 t118 = gm_l21;
                                            gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&t118));
                                            gm_b0_1 t120 = gm_f_add_member_name_j3i0eje((void *)NULL, cx, NULL, t117, t119);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            {
                                                void * t121 = (void *)((uint8_t *)&F.l15);
                                                gm_b16_8 t122 = gm_l21;
                                                int64_t t123 = gm_l22;
                                                gm_t4d55u65a2eb7 t124;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t122);
                                                GM_ST(int64_t, ((uint8_t *)&t124 + 16), t123);
                                                gm_b16_8 t125 = gm_f_format_3qphnbe((void *)NULL, cx, NULL, &t124);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
                                                gm_b0_1 t127 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t121, t126);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb17;
                                        }
gm_lb18:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 392, 5);
                                    }
gm_lb17:;
                                }
gm_lb16:;
                                uint64_t t128 = gm_l19;
                                uint64_t t129 = (uint64_t)((uint64_t)t128 + (uint64_t)((uint64_t)1ULL));
                                gm_l19 = t129;
                            }
                        }
gm_lb14:;
                        gm_l23 = ((uint64_t)4ULL);
                    }
                    {
                        gm_tc0nbpdhofi37 t130;
                        GM_ST(uint64_t, ((uint8_t *)&t130 + 0), ((uint64_t)1ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t130 + 8), ((uint64_t)2ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t130 + 16), ((uint64_t)4ULL));
                        gm_l24 = t130;
                        void * t131 = (void *)((uint8_t *)&gm_l24);
                        uint64_t t132 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t133;
                        GM_ST(void *, (uint8_t *)&t133, (void *)(((uint8_t *)t131 + (uintptr_t)((uint64_t)0ULL) * 8)));
                        GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(t132));
                        gm_l25 = t133;
                        gm_l26 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t134 = gm_l26;
                                uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                uint8_t t136 = (t134 < t135);
                                if (!t136) {
                                    goto gm_lb19;
                                }
                                {
                                    void * t137 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                    uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                    uint64_t t139 = gm_l26;
                                    {
                                        {
                                            uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)t137) + (uintptr_t)t139 * 8));
                                            gm_l27 = t140;
                                            uint64_t t141 = gm_l27;
                                            uint64_t r142; bool o143 = __builtin_mul_overflow(((uint64_t)8ULL), t141, &r142);
                                            if (o143) gm_trap("integer overflow in `*`", gm_srcs9q7ghsrcgv5, 405, 17);
                                            uint64_t t144 = r142;
                                            gm_l28 = t144;
                                            int64_t t145 = gm_l16;
                                            uint8_t t146 = (t145 < ((int64_t)0LL));
                                            if (t146) {
                                                int64_t t147 = gm_l16;
                                                uint64_t t148 = gm_l28;
                                                uint64_t x151 = t148;
                                                uint64_t r149 = (uint64_t)(x151 - ((uint64_t)1ULL)); bool o150 = r149 > x151;
                                                if (o150) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 406, 49);
                                                uint64_t t152 = r149;
                                                unsigned __int128 n153 = (unsigned __int128)t152;
                                                if (n153 >= 64) gm_trap_shift((uint64_t)n153, "i64", gm_srcs9q7ghsrcgv5, 406, 38);
                                                int64_t r154 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n153);
                                                bool o155 = (int64_t)(r154 >> (int)n153) != ((int64_t)1LL);
                                                if (o155) gm_trap("integer overflow in `<<`", gm_srcs9q7ghsrcgv5, 406, 38);
                                                int64_t t156 = r154;
                                                if (t156 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 406, 36);
                                                int64_t t157 = (int64_t)((uint64_t)0 - (uint64_t)t156);
                                                uint8_t t158 = (t147 >= t157);
                                                if (t158) {
                                                    int64_t t159 = gm_l17;
                                                    uint64_t t160 = gm_l28;
                                                    uint64_t x163 = t160;
                                                    uint64_t r161 = (uint64_t)(x163 - ((uint64_t)1ULL)); bool o162 = r161 > x163;
                                                    if (o162) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 406, 81);
                                                    uint64_t t164 = r161;
                                                    unsigned __int128 n165 = (unsigned __int128)t164;
                                                    if (n165 >= 64) gm_trap_shift((uint64_t)n165, "i64", gm_srcs9q7ghsrcgv5, 406, 70);
                                                    int64_t r166 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n165);
                                                    bool o167 = (int64_t)(r166 >> (int)n165) != ((int64_t)1LL);
                                                    if (o167) gm_trap("integer overflow in `<<`", gm_srcs9q7ghsrcgv5, 406, 70);
                                                    int64_t t168 = r166;
                                                    uint8_t t169 = (t159 < t168);
                                                    gm_l38 = t169;
                                                } else {
                                                    gm_l38 = ((uint8_t)0);
                                                }
                                                uint8_t t170 = gm_l38;
                                                gm_l29 = t170;
                                            } else {
                                                int64_t t171 = gm_l17;
                                                uint64_t t172 = gm_l28;
                                                unsigned __int128 n173 = (unsigned __int128)t172;
                                                if (n173 >= 64) gm_trap_shift((uint64_t)n173, "i64", gm_srcs9q7ghsrcgv5, 406, 103);
                                                int64_t r174 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n173);
                                                bool o175 = (int64_t)(r174 >> (int)n173) != ((int64_t)1LL);
                                                if (o175) gm_trap("integer overflow in `<<`", gm_srcs9q7ghsrcgv5, 406, 103);
                                                int64_t t176 = r174;
                                                uint8_t t177 = (t171 < t176);
                                                gm_l29 = t177;
                                            }
                                            uint8_t t178 = gm_l29;
                                            if (t178) {
                                                uint64_t t179 = gm_l27;
                                                gm_l23 = t179;
                                                goto gm_lb19;
                                            }
                                            goto gm_lb22;
                                        }
gm_lb23:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 404, 5);
                                    }
gm_lb22:;
                                }
gm_lb21:;
                                uint64_t t180 = gm_l26;
                                uint64_t t181 = (uint64_t)((uint64_t)t180 + (uint64_t)((uint64_t)1ULL));
                                gm_l26 = t181;
                            }
                        }
gm_lb19:;
                        uint64_t t182 = gm_l23;
                        uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 16));
                        uint8_t t184 = (t182 < t183);
                        if (t184) {
                            uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 16));
                            if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcs9q7ghsrcgv5, 413, 22);
                            uint64_t t186 = (uint64_t)(t185 / ((uint64_t)2ULL));
                            uint64_t r187; bool o188 = __builtin_mul_overflow(((uint64_t)8ULL), t186, &r187);
                            if (o188) gm_trap("integer overflow in `*`", gm_srcs9q7ghsrcgv5, 413, 17);
                            uint64_t t189 = r187;
                            gm_l30 = t189;
                            uint8_t t190 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 24));
                            if (t190) {
                                uint64_t t191 = gm_l30;
                                uint64_t x194 = t191;
                                uint64_t r192 = (uint64_t)(x194 - ((uint64_t)1ULL)); bool o193 = r192 > x194;
                                if (o193) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 414, 52);
                                uint64_t t195 = r192;
                                unsigned __int128 n196 = (unsigned __int128)t195;
                                if (n196 >= 64) gm_trap_shift((uint64_t)n196, "i64", gm_srcs9q7ghsrcgv5, 414, 41);
                                int64_t r197 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n196);
                                bool o198 = (int64_t)(r197 >> (int)n196) != ((int64_t)1LL);
                                if (o198) gm_trap("integer overflow in `<<`", gm_srcs9q7ghsrcgv5, 414, 41);
                                int64_t t199 = r197;
                                if (t199 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 414, 39);
                                int64_t t200 = (int64_t)((uint64_t)0 - (uint64_t)t199);
                                int64_t r201; bool o202 = __builtin_sub_overflow(t200, ((int64_t)1LL), &r201);
                                if (o202) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 414, 39);
                                int64_t t203 = r201;
                                gm_l31 = t203;
                            } else {
                                uint64_t t204 = gm_l30;
                                unsigned __int128 n205 = (unsigned __int128)t204;
                                if (n205 >= 64) gm_trap_shift((uint64_t)n205, "i64", gm_srcs9q7ghsrcgv5, 414, 72);
                                int64_t r206 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n205);
                                bool o207 = (int64_t)(r206 >> (int)n205) != ((int64_t)1LL);
                                if (o207) gm_trap("integer overflow in `<<`", gm_srcs9q7ghsrcgv5, 414, 72);
                                int64_t t208 = r206;
                                gm_l31 = t208;
                            }
                            gm_b16_8 t209 = gm_l9;
                            gm_tnpifv20irnph t210;
                            GM_ST(gm_b16_8, ((uint8_t *)&t210 + 0), t209);
                            gm_b16_8 t211 = gm_f_format_ubnq9mq((void *)NULL, cx, NULL, t210);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l32 = t211;
                            void * t212 = gm_l0;
                            void * t213 = (void *)((((uint8_t *)t212) + 944) + 216);
                            gm_b16_8 t214 = gm_l32;
                            gm_b16_8 t215 = GM_LD(gm_b16_8, ((uint8_t *)&t214));
                            gm_b0_1 t216 = gm_f_put_5c6qgui((void *)NULL, cx, NULL, t213, t215, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t217 = gm_l0;
                            gm_b16_8 t218 = gm_l32;
                            gm_b16_8 t219 = GM_LD(gm_b16_8, ((uint8_t *)&t218));
                            gm_b0_1 t220 = gm_f_add_member_name_j3i0eje((void *)NULL, cx, NULL, t217, t219);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t221 = (void *)((uint8_t *)&F.l15);
                            gm_b16_8 t222 = gm_l32;
                            int64_t t223 = gm_l31;
                            gm_t4d55u65a2eb7 t224;
                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 0), t222);
                            GM_ST(int64_t, ((uint8_t *)&t224 + 16), t223);
                            gm_b16_8 t225 = gm_f_format_3qphnbe((void *)NULL, cx, NULL, &t224);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t226 = GM_LD(gm_b16_8, ((uint8_t *)&t225));
                            gm_b0_1 t227 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t221, t226);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    {
                        void * t228 = gm_l0;
                        void * t229 = (void *)((((uint8_t *)t228) + 944) + 112);
                        gm_b16_8 t230 = gm_l7;
                        gm_b16_8 t231 = gm_f_packed_v79gj1r((void *)NULL, cx, NULL, t230);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t232 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                        gm_b16_8 t233 = GM_LD(gm_b16_8, ((uint8_t *)&t232));
                        gm_b16_8 t234;
                        GM_ST(void *, (uint8_t *)&t234, (void *)(gm_sg5gdnrith2i6));
                        GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(2));
                        gm_b16_8 t235 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t233, t234);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t236;
                        GM_ST(gm_b16_8, ((uint8_t *)&t236 + 0), t231);
                        GM_ST(gm_b16_8, ((uint8_t *)&t236 + 16), t235);
                        gm_b0_1 t237 = gm_f_write_ier753o((void *)NULL, cx, NULL, t229, &t236);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t238 = gm_l0;
                        gm_b16_8 t239 = gm_l7;
                        uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 16));
                        gm_b0_1 t241 = gm_f_static_assert_15uo2jf((void *)NULL, cx, NULL, t238, t239, t240);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t242 = gm_l7;
                        gm_l33 = t242;
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                gm_trap("reached `@unreachable()`", gm_srcs9q7ghsrcgv5, 369, 43);
                gm_l33 = GM_ZERO(gm_b16_8);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t243 = gm_l33;
        F.ret = t243;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_define_enum_v780plg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_define_enum_v780plg F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* view */
    void * gm_l3; /* def */
    gm_t88rcucg1b7uk gm_l4; /* tag */
    gm_b16_8 gm_l5; /* variants */
    gm_th5c3ge61oapm gm_l6; /* info */
    gm_b16_8 gm_l7; /* name */
    uint64_t gm_l8; /* n */
    gm_b16_8 gm_l9; /* prefix */
    uint64_t gm_l10; /* k */
    uint8_t gm_l11; /* clash */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    int64_t gm_l16; /* lo */
    int64_t gm_l17; /* hi */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_b16_8 gm_l21; /* e */
    int64_t gm_l22; /* value */
    uint64_t gm_l23; /* natural */
    gm_tc0nbpdhofi37 gm_l24; /* <tmp> */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* s */
    uint64_t gm_l28; /* bits */
    uint8_t gm_l29; /* fits */
    uint64_t gm_l30; /* bits */
    int64_t gm_l31; /* wide */
    gm_b16_8 gm_l32; /* e */
    GM_STACK_CHECK(&F, 2301u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l33;
    gm_t4ml5v7ugcjrt gm_l34;
    uint8_t gm_l35;
    gm_tqs5p4n2tq19v gm_l36;
    gm_t913bb735pvt5 gm_l37;
    uint8_t gm_l38;
    {
        void * t25 = gm_l0;
        gm_t88rcucg1b7uk t26 = gm_l1;
        void * t27 = gm_f_adt_of_gej99vn(t25, GM_CONV(gm_csguankko4lmhd, t26));
        gm_l3 = t27;
        {
            {
                {
                    {
                        void * t28 = gm_l3;
                        uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t28) + 24) + 0));
                        uint8_t t30 = (uint8_t)(t29 == ((uint8_t)1ULL));
                        if (!t30) {
                            goto gm_lb2;
                        }
                        gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t28) + 24) + 8));
                        gm_l4 = t31;
                        gm_b16_8 t32 = GM_LD(gm_b16_8, (((((uint8_t *)t28) + 24) + 8) + 8));
                        gm_l5 = t32;
                        void * t33 = gm_l0;
                        gm_t88rcucg1b7uk t34 = gm_l1;
                        gm_f_enum_info_61n2nkp_sso7d0d((void *)&gm_l34, (void *)NULL, cx, NULL, t33, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l34))[32] != 0);
                        if (t35) {
                            memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l34), 32);
                        } else {
                            void * t36 = gm_l0;
                            gm_t88rcucg1b7uk t37 = gm_l4;
                            gm_b16_8 t38 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t36, t37);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t38;
                            goto gm_fret;
                        }
                        gm_b16_8 t39 = gm_l2;
                        gm_l7 = t39;
                        gm_b16_8 t40 = gm_l2;
                        gm_b16_8 t41;
                        GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s557bv2sfqcom));
                        GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(5));
                        uint8_t t42 = gm_f_starts_with_6vvt01e(t40, t41);
                        uint8_t t43 = (uint8_t)!t42;
                        if (t43) {
                            void * t44 = gm_l0;
                            void * t45 = gm_l0;
                            gm_t88rcucg1b7uk t46 = gm_l1;
                            gm_b16_8 t47 = gm_f_show_5qbi623_sso7d0d((void *)NULL, cx, NULL, t45, t46);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t48;
                            GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t47);
                            gm_b16_8 t49 = gm_f_format_kl4ha3s_sso7d0d((void *)NULL, cx, NULL, t48);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&t49));
                            uint64_t t51 = gm_f_view_number_29hi30b_sso7d0d((void *)NULL, cx, NULL, t44, t50);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l8 = t51;
                            uint64_t t52 = gm_l8;
                            gm_t4ce0jd3tdro4 t53;
                            GM_ST(uint64_t, ((uint8_t *)&t53 + 0), t52);
                            gm_b16_8 t54 = gm_f_format_8ibn6ei_sso7d0d((void *)NULL, cx, NULL, t53);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&t54));
                            gm_l7 = t55;
                        }
                        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                        gm_l9 = t56;
                        gm_l10 = ((uint64_t)3ULL);
                        {
                            for (;;) {
                                if (!((uint8_t)1)) {
                                    goto gm_lb3;
                                }
                                {
                                    gm_l11 = ((uint8_t)0);
                                    gm_b16_8 t57 = gm_l5;
                                    gm_l12 = t57;
                                    gm_l13 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t58 = gm_l13;
                                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                            uint8_t t60 = (t58 < t59);
                                            if (!t60) {
                                                goto gm_lb6;
                                            }
                                            {
                                                void * t61 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                                uint64_t t63 = gm_l13;
                                                {
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&F.l14), (((uint8_t *)t61) + (uintptr_t)t63 * 72), 72);
                                                        }
                                                        {
                                                            void * t64 = gm_l0;
                                                            void * t65 = (void *)((((uint8_t *)t64) + 944) + 216);
                                                            gm_b16_8 t66 = gm_l9;
                                                            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                                            gm_t6j6smj7qoctu t68;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t68 + 0), t66);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t68 + 16), t67);
                                                            gm_b16_8 t69 = gm_f_format_of6149p_sso7d0d((void *)NULL, cx, NULL, &t68);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&t69));
                                                            gm_tqs5p4n2tq19v t71 = gm_f_get_p217beu(t65, t70);
                                                            gm_l36 = t71;
                                                        }
                                                        {
                                                            {
                                                                uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l36))[1] != 0);
                                                                if (t72) {
                                                                    goto gm_lb12;
                                                                }
                                                                gm_l35 = ((uint8_t)0);
                                                                goto gm_lb11;
                                                            }
gm_lb12:;
                                                            {
                                                                gm_l35 = ((uint8_t)1);
                                                                goto gm_lb11;
                                                            }
gm_lb13:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 383, 16);
                                                        }
gm_lb11:;
                                                        uint8_t t73 = gm_l35;
                                                        if (t73) {
                                                            gm_l11 = ((uint8_t)1);
                                                        }
                                                        goto gm_lb9;
                                                    }
gm_lb10:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 382, 9);
                                                }
gm_lb9:;
                                            }
gm_lb8:;
                                            uint64_t t74 = gm_l13;
                                            uint64_t t75 = (uint64_t)((uint64_t)t74 + (uint64_t)((uint64_t)1ULL));
                                            gm_l13 = t75;
                                        }
                                    }
gm_lb6:;
                                    uint8_t t76 = gm_l11;
                                    uint8_t t77 = (uint8_t)!t76;
                                    if (t77) {
                                        goto gm_lb3;
                                    }
                                    gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                                    void * t79 = gm_l0;
                                    gm_t88rcucg1b7uk t80 = gm_l1;
                                    gm_b16_8 t81 = gm_f_show_5qbi623_sso7d0d((void *)NULL, cx, NULL, t79, t80);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t82 = gm_l10;
                                    gm_b16_8 t83 = gm_f_hash_text_4aekv10_sso7d0d((void *)NULL, cx, NULL, t81, t82);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6j6smj7qoctu t84;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t84 + 0), t78);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t84 + 16), t83);
                                    gm_b16_8 t85 = gm_f_format_of6149p_sso7d0d((void *)NULL, cx, NULL, &t84);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
                                    gm_l9 = t86;
                                    uint64_t t87 = gm_l10;
                                    uint64_t r88; bool o89 = __builtin_add_overflow(t87, ((uint64_t)1ULL), &r88);
                                    if (o89) gm_trap("integer overflow in `+`", gm_srcs9q7ghsrcgv5, 387, 9);
                                    uint64_t t90 = r88;
                                    gm_l10 = t90;
                                }
gm_lb5:;
                            }
                        }
gm_lb3:;
                    }
                    {
                        gm_trqfvmjtt4sij t91;
                        gm_f_list_epvducg_sso7d0d((void *)&t91, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l15 = t91;
                        gm_l16 = ((int64_t)0LL);
                        gm_l17 = ((int64_t)0LL);
                        gm_b16_8 t92 = gm_l5;
                        gm_l18 = t92;
                        gm_l19 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t93 = gm_l19;
                                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                uint8_t t95 = (t93 < t94);
                                if (!t95) {
                                    goto gm_lb14;
                                }
                                {
                                    void * t96 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                    uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                    uint64_t t98 = gm_l19;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l20), (((uint8_t *)t96) + (uintptr_t)t98 * 72), 72);
                                            }
                                            {
                                                gm_b16_8 t99 = gm_l9;
                                                gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                gm_t6j6smj7qoctu t101;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t101 + 0), t99);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t101 + 16), t100);
                                                gm_b16_8 t102 = gm_f_format_of6149p_sso7d0d((void *)NULL, cx, NULL, &t101);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l21 = t102;
                                            }
                                            {
                                                gm_t913bb735pvt5 t103 = gm_f_to_i64_4cgpvak(&(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l20) + 24)));
                                                gm_l37 = t103;
                                            }
                                            uint8_t t104 = (uint8_t)((((uint8_t *)&gm_l37))[8] != 0);
                                            if (t104) {
                                                int64_t t105 = GM_LD(int64_t, ((uint8_t *)&gm_l37));
                                                gm_l22 = t105;
                                            } else {
                                                gm_l22 = ((int64_t)0LL);
                                            }
                                            int64_t t106 = gm_l16;
                                            int64_t t107 = gm_l22;
                                            int64_t t108 = (t106 < t107 ? t106 : t107);
                                            gm_l16 = t108;
                                            int64_t t109 = gm_l17;
                                            int64_t t110 = gm_l22;
                                            int64_t t111 = (t109 > t110 ? t109 : t110);
                                            gm_l17 = t111;
                                            void * t112 = gm_l0;
                                            void * t113 = (void *)((((uint8_t *)t112) + 944) + 216);
                                            gm_b16_8 t114 = gm_l21;
                                            gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
                                            gm_b0_1 t116 = gm_f_put_5c6qgui_sso7d0d((void *)NULL, cx, NULL, t113, t115, ((uint8_t)1));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t117 = gm_l0;
                                            gm_b16_8 t118 = gm_l21;
                                            gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&t118));
                                            gm_b0_1 t120 = gm_f_add_member_name_j3i0eje_sso7d0d((void *)NULL, cx, NULL, t117, t119);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            {
                                                void * t121 = (void *)((uint8_t *)&F.l15);
                                                gm_b16_8 t122 = gm_l21;
                                                int64_t t123 = gm_l22;
                                                gm_t4d55u65a2eb7 t124;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t122);
                                                GM_ST(int64_t, ((uint8_t *)&t124 + 16), t123);
                                                gm_b16_8 t125 = gm_f_format_3qphnbe_sso7d0d((void *)NULL, cx, NULL, &t124);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
                                                gm_b0_1 t127 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t121, t126);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb17;
                                        }
gm_lb18:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 392, 5);
                                    }
gm_lb17:;
                                }
gm_lb16:;
                                uint64_t t128 = gm_l19;
                                uint64_t t129 = (uint64_t)((uint64_t)t128 + (uint64_t)((uint64_t)1ULL));
                                gm_l19 = t129;
                            }
                        }
gm_lb14:;
                        gm_l23 = ((uint64_t)4ULL);
                    }
                    {
                        gm_tc0nbpdhofi37 t130;
                        GM_ST(uint64_t, ((uint8_t *)&t130 + 0), ((uint64_t)1ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t130 + 8), ((uint64_t)2ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t130 + 16), ((uint64_t)4ULL));
                        gm_l24 = t130;
                        void * t131 = (void *)((uint8_t *)&gm_l24);
                        uint64_t t132 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t133;
                        GM_ST(void *, (uint8_t *)&t133, (void *)(((uint8_t *)t131 + (uintptr_t)((uint64_t)0ULL) * 8)));
                        GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(t132));
                        gm_l25 = t133;
                        gm_l26 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t134 = gm_l26;
                                uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                uint8_t t136 = (t134 < t135);
                                if (!t136) {
                                    goto gm_lb19;
                                }
                                {
                                    void * t137 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                    uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                    uint64_t t139 = gm_l26;
                                    {
                                        {
                                            uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)t137) + (uintptr_t)t139 * 8));
                                            gm_l27 = t140;
                                            uint64_t t141 = gm_l27;
                                            uint64_t r142; bool o143 = __builtin_mul_overflow(((uint64_t)8ULL), t141, &r142);
                                            if (o143) gm_trap("integer overflow in `*`", gm_srcs9q7ghsrcgv5, 405, 17);
                                            uint64_t t144 = r142;
                                            gm_l28 = t144;
                                            int64_t t145 = gm_l16;
                                            uint8_t t146 = (t145 < ((int64_t)0LL));
                                            if (t146) {
                                                int64_t t147 = gm_l16;
                                                uint64_t t148 = gm_l28;
                                                uint64_t x151 = t148;
                                                uint64_t r149 = (uint64_t)(x151 - ((uint64_t)1ULL)); bool o150 = r149 > x151;
                                                if (o150) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 406, 49);
                                                uint64_t t152 = r149;
                                                unsigned __int128 n153 = (unsigned __int128)t152;
                                                if (n153 >= 64) gm_trap_shift((uint64_t)n153, "i64", gm_srcs9q7ghsrcgv5, 406, 38);
                                                int64_t r154 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n153);
                                                bool o155 = (int64_t)(r154 >> (int)n153) != ((int64_t)1LL);
                                                if (o155) gm_trap("integer overflow in `<<`", gm_srcs9q7ghsrcgv5, 406, 38);
                                                int64_t t156 = r154;
                                                if (t156 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 406, 36);
                                                int64_t t157 = (int64_t)((uint64_t)0 - (uint64_t)t156);
                                                uint8_t t158 = (t147 >= t157);
                                                if (t158) {
                                                    int64_t t159 = gm_l17;
                                                    uint64_t t160 = gm_l28;
                                                    uint64_t x163 = t160;
                                                    uint64_t r161 = (uint64_t)(x163 - ((uint64_t)1ULL)); bool o162 = r161 > x163;
                                                    if (o162) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 406, 81);
                                                    uint64_t t164 = r161;
                                                    unsigned __int128 n165 = (unsigned __int128)t164;
                                                    if (n165 >= 64) gm_trap_shift((uint64_t)n165, "i64", gm_srcs9q7ghsrcgv5, 406, 70);
                                                    int64_t r166 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n165);
                                                    bool o167 = (int64_t)(r166 >> (int)n165) != ((int64_t)1LL);
                                                    if (o167) gm_trap("integer overflow in `<<`", gm_srcs9q7ghsrcgv5, 406, 70);
                                                    int64_t t168 = r166;
                                                    uint8_t t169 = (t159 < t168);
                                                    gm_l38 = t169;
                                                } else {
                                                    gm_l38 = ((uint8_t)0);
                                                }
                                                uint8_t t170 = gm_l38;
                                                gm_l29 = t170;
                                            } else {
                                                int64_t t171 = gm_l17;
                                                uint64_t t172 = gm_l28;
                                                unsigned __int128 n173 = (unsigned __int128)t172;
                                                if (n173 >= 64) gm_trap_shift((uint64_t)n173, "i64", gm_srcs9q7ghsrcgv5, 406, 103);
                                                int64_t r174 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n173);
                                                bool o175 = (int64_t)(r174 >> (int)n173) != ((int64_t)1LL);
                                                if (o175) gm_trap("integer overflow in `<<`", gm_srcs9q7ghsrcgv5, 406, 103);
                                                int64_t t176 = r174;
                                                uint8_t t177 = (t171 < t176);
                                                gm_l29 = t177;
                                            }
                                            uint8_t t178 = gm_l29;
                                            if (t178) {
                                                uint64_t t179 = gm_l27;
                                                gm_l23 = t179;
                                                goto gm_lb19;
                                            }
                                            goto gm_lb22;
                                        }
gm_lb23:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 404, 5);
                                    }
gm_lb22:;
                                }
gm_lb21:;
                                uint64_t t180 = gm_l26;
                                uint64_t t181 = (uint64_t)((uint64_t)t180 + (uint64_t)((uint64_t)1ULL));
                                gm_l26 = t181;
                            }
                        }
gm_lb19:;
                        uint64_t t182 = gm_l23;
                        uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 16));
                        uint8_t t184 = (t182 < t183);
                        if (t184) {
                            uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 16));
                            if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcs9q7ghsrcgv5, 413, 22);
                            uint64_t t186 = (uint64_t)(t185 / ((uint64_t)2ULL));
                            uint64_t r187; bool o188 = __builtin_mul_overflow(((uint64_t)8ULL), t186, &r187);
                            if (o188) gm_trap("integer overflow in `*`", gm_srcs9q7ghsrcgv5, 413, 17);
                            uint64_t t189 = r187;
                            gm_l30 = t189;
                            uint8_t t190 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 24));
                            if (t190) {
                                uint64_t t191 = gm_l30;
                                uint64_t x194 = t191;
                                uint64_t r192 = (uint64_t)(x194 - ((uint64_t)1ULL)); bool o193 = r192 > x194;
                                if (o193) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 414, 52);
                                uint64_t t195 = r192;
                                unsigned __int128 n196 = (unsigned __int128)t195;
                                if (n196 >= 64) gm_trap_shift((uint64_t)n196, "i64", gm_srcs9q7ghsrcgv5, 414, 41);
                                int64_t r197 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n196);
                                bool o198 = (int64_t)(r197 >> (int)n196) != ((int64_t)1LL);
                                if (o198) gm_trap("integer overflow in `<<`", gm_srcs9q7ghsrcgv5, 414, 41);
                                int64_t t199 = r197;
                                if (t199 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 414, 39);
                                int64_t t200 = (int64_t)((uint64_t)0 - (uint64_t)t199);
                                int64_t r201; bool o202 = __builtin_sub_overflow(t200, ((int64_t)1LL), &r201);
                                if (o202) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 414, 39);
                                int64_t t203 = r201;
                                gm_l31 = t203;
                            } else {
                                uint64_t t204 = gm_l30;
                                unsigned __int128 n205 = (unsigned __int128)t204;
                                if (n205 >= 64) gm_trap_shift((uint64_t)n205, "i64", gm_srcs9q7ghsrcgv5, 414, 72);
                                int64_t r206 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n205);
                                bool o207 = (int64_t)(r206 >> (int)n205) != ((int64_t)1LL);
                                if (o207) gm_trap("integer overflow in `<<`", gm_srcs9q7ghsrcgv5, 414, 72);
                                int64_t t208 = r206;
                                gm_l31 = t208;
                            }
                            gm_b16_8 t209 = gm_l9;
                            gm_tnpifv20irnph t210;
                            GM_ST(gm_b16_8, ((uint8_t *)&t210 + 0), t209);
                            gm_b16_8 t211 = gm_f_format_ubnq9mq_sso7d0d((void *)NULL, cx, NULL, t210);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l32 = t211;
                            void * t212 = gm_l0;
                            void * t213 = (void *)((((uint8_t *)t212) + 944) + 216);
                            gm_b16_8 t214 = gm_l32;
                            gm_b16_8 t215 = GM_LD(gm_b16_8, ((uint8_t *)&t214));
                            gm_b0_1 t216 = gm_f_put_5c6qgui_sso7d0d((void *)NULL, cx, NULL, t213, t215, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t217 = gm_l0;
                            gm_b16_8 t218 = gm_l32;
                            gm_b16_8 t219 = GM_LD(gm_b16_8, ((uint8_t *)&t218));
                            gm_b0_1 t220 = gm_f_add_member_name_j3i0eje_sso7d0d((void *)NULL, cx, NULL, t217, t219);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t221 = (void *)((uint8_t *)&F.l15);
                            gm_b16_8 t222 = gm_l32;
                            int64_t t223 = gm_l31;
                            gm_t4d55u65a2eb7 t224;
                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 0), t222);
                            GM_ST(int64_t, ((uint8_t *)&t224 + 16), t223);
                            gm_b16_8 t225 = gm_f_format_3qphnbe_sso7d0d((void *)NULL, cx, NULL, &t224);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t226 = GM_LD(gm_b16_8, ((uint8_t *)&t225));
                            gm_b0_1 t227 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t221, t226);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    {
                        void * t228 = gm_l0;
                        void * t229 = (void *)((((uint8_t *)t228) + 944) + 112);
                        gm_b16_8 t230 = gm_l7;
                        gm_b16_8 t231 = gm_f_packed_v79gj1r_sso7d0d((void *)NULL, cx, NULL, t230);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t232 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                        gm_b16_8 t233 = GM_LD(gm_b16_8, ((uint8_t *)&t232));
                        gm_b16_8 t234;
                        GM_ST(void *, (uint8_t *)&t234, (void *)(gm_sg5gdnrith2i6));
                        GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(2));
                        gm_b16_8 t235 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t233, t234);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t236;
                        GM_ST(gm_b16_8, ((uint8_t *)&t236 + 0), t231);
                        GM_ST(gm_b16_8, ((uint8_t *)&t236 + 16), t235);
                        gm_b0_1 t237 = gm_f_write_ier753o_sso7d0d((void *)NULL, cx, NULL, t229, &t236);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t238 = gm_l0;
                        gm_b16_8 t239 = gm_l7;
                        uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 16));
                        gm_b0_1 t241 = gm_f_static_assert_15uo2jf_sso7d0d((void *)NULL, cx, NULL, t238, t239, t240);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t242 = gm_l7;
                        gm_l33 = t242;
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                gm_trap("reached `@unreachable()`", gm_srcs9q7ghsrcgv5, 369, 43);
                gm_l33 = GM_ZERO(gm_b16_8);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t243 = gm_l33;
        F.ret = t243;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_define_view_sob497j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_define_view_sob497j F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t6j6smj7qoctu gm_l3; /* v */
    gm_b16_8 gm_l4; /* cty */
    uint64_t gm_l5; /* size */
    gm_b16_8 gm_l6; /* offs */
    gm_b16_8 gm_l9; /* elems */
    gm_b16_8 gm_l10; /* names */
    gm_b16_8 gm_l12; /* chosen */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* k */
    gm_th2lqbo77pvsc gm_l16; /* n */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* k */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* k */
    gm_t88rcucg1b7uk gm_l23; /* e */
    gm_t88rcucg1b7uk gm_l24; /* elem */
    gm_b16_8 gm_l25; /* target */
    gm_b16_8 gm_l26; /* len */
    gm_t88rcucg1b7uk gm_l27; /* inner */
    gm_t88rcucg1b7uk gm_l28; /* err */
    gm_t88rcucg1b7uk gm_l29; /* ok */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    gm_b16_8 gm_l36; /* chosen */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* k */
    gm_b16_8 gm_l41; /* name */
    gm_b16_8 gm_l42; /* fields */
    gm_b16_8 gm_l44; /* <tmp> */
    uint64_t gm_l45; /* <tmp> */
    gm_b16_8 gm_l47; /* chosen */
    gm_b16_8 gm_l49; /* <tmp> */
    uint64_t gm_l50; /* <tmp> */
    uint64_t gm_l51; /* k */
    gm_t88rcucg1b7uk gm_l53; /* tag */
    gm_b16_8 gm_l54; /* variants */
    gm_b16_8 gm_l55; /* tag_cty */
    gm_b16_8 gm_l57; /* <tmp> */
    uint64_t gm_l58; /* <tmp> */
    gm_b16_8 gm_l60; /* chosen */
    gm_b16_8 gm_l62; /* <tmp> */
    uint64_t gm_l63; /* <tmp> */
    uint64_t gm_l64; /* k */
    gm_t88rcucg1b7uk gm_l66; /* p */
    uint64_t gm_l68; /* at */
    gm_b16_8 gm_l69; /* <tmp> */
    uint64_t gm_l70; /* <tmp> */
    gm_tbccvikg6b96e gm_l71; /* m */
    GM_STACK_CHECK(&F, 5072u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tu3261i9p5758 gm_l72;
    gm_tlehlk3mrhb8h gm_l73;
    gm_t13urt52695sh gm_l74;
    gm_b16_8 gm_l75;
    gm_tlcm4lvu3g1a8 gm_l76;
    gm_t8ta482bl6be0 gm_l77;
    gm_t8ta482bl6be0 gm_l78;
    gm_b16_8 gm_l79;
    gm_tr07c0cocqm1g gm_l80;
    gm_b16_8 gm_l81;
    {
        void * t63 = gm_l0;
        void * t64 = (void *)(((uint8_t *)t63) + 944);
        uint32_t t65 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        gm_f_get_v0dhnfj((void *)&gm_l72, t64, t65);
        uint8_t t66 = (uint8_t)((((uint8_t *)&gm_l72))[40] != 0);
        if (t66) {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l72), 40);
        } else {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint8_t t67 = (uint8_t)((((uint8_t *)&F.l2))[32] != 0);
        if (t67) {
            memmove(((uint8_t *)&gm_l3), ((uint8_t *)&F.l2), 32);
        } else {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
        gm_l4 = t68;
        void * t69 = gm_l0;
        gm_t88rcucg1b7uk t70 = gm_l1;
        uint64_t t71 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t69, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t71;
        void * t72 = gm_l0;
        gm_t88rcucg1b7uk t73 = gm_l1;
        gm_b16_8 t74 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t72, t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t74;
        gm_trqfvmjtt4sij t75;
        gm_f_list_at7dsst((void *)&t75, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t75;
        gm_ti1pf1a08scv7 t76;
        gm_f_hash_map_cuh4fs9((void *)&t76, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t76;
        void * t77 = gm_l0;
        gm_t88rcucg1b7uk t78 = gm_l1;
        gm_f_kind_ghvav22((void *)&gm_l73, t77, GM_CONV(gm_csguankko4lmhd, t78));
        {
            {
                {
                    uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l73) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)12ULL));
                    if (!t80) {
                        goto gm_lb2;
                    }
                    gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l73) + 8));
                    gm_l9 = t81;
                    gm_b16_8 t82 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l73) + 8) + 16));
                    gm_l10 = t82;
                    gm_trqfvmjtt4sij t83;
                    gm_f_list_epvducg((void *)&t83, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l11 = t83;
                    uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t85 = (t84 > ((uint64_t)0ULL));
                    if (t85) {
                        gm_b16_8 t86 = gm_l10;
                        void * t87 = (void *)((uint8_t *)&F.l8);
                        gm_b16_8 t88 = gm_f_unique_view_members_3bvsjcm((void *)NULL, cx, NULL, t86, t87);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l12 = t88;
                        gm_b16_8 t89 = gm_l12;
                        gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
                        gm_l13 = t90;
                        gm_l14 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t91 = gm_l14;
                                uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint8_t t93 = (t91 < t92);
                                if (!t93) {
                                    goto gm_lb3;
                                }
                                {
                                    {
                                        uint64_t t94 = gm_l14;
                                        void * t95 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                        uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                        uint64_t t97 = gm_l14;
                                        gm_th2lqbo77pvsc t98 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)t95) + (uintptr_t)t97 * 24));
                                        GM_ST(uint64_t, ((uint8_t *)&gm_l74 + 0), t94);
                                        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l74 + 8), t98);
                                    }
                                    {
                                        {
                                            uint64_t t99 = GM_LD(uint64_t, ((uint8_t *)&gm_l74));
                                            gm_l15 = t99;
                                            memmove(((uint8_t *)&gm_l16), (((uint8_t *)&gm_l74) + 8), 24);
                                            void * t100 = (void *)((uint8_t *)&F.l11);
                                            uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                                            if (t101) {
                                                gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                                gm_l75 = t102;
                                            } else {
                                                uint64_t t103 = gm_l15;
                                                gm_t4ce0jd3tdro4 t104;
                                                GM_ST(uint64_t, ((uint8_t *)&t104 + 0), t103);
                                                gm_b16_8 t105 = gm_f_format_7c4i91d((void *)NULL, cx, NULL, t104);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&t105));
                                                gm_l75 = t106;
                                            }
                                            gm_b16_8 t107 = gm_l75;
                                            gm_b0_1 t108 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t100, t107);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb6;
                                        }
gm_lb7:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 235, 17);
                                    }
gm_lb6:;
                                }
gm_lb5:;
                                uint64_t t109 = gm_l14;
                                uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
                                gm_l14 = t110;
                            }
                        }
gm_lb3:;
                    } else {
                        gm_l18 = ((uint64_t)0ULL);
                        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        gm_l17 = t111;
                        {
                            for (;;) {
                                uint64_t t112 = gm_l18;
                                uint64_t t113 = gm_l17;
                                uint8_t t114 = (t112 < t113);
                                if (!t114) {
                                    goto gm_lb8;
                                }
                                {
                                    {
                                        {
                                            uint64_t t115 = gm_l18;
                                            gm_l19 = t115;
                                            void * t116 = (void *)((uint8_t *)&F.l11);
                                            uint64_t t117 = gm_l19;
                                            gm_t4ce0jd3tdro4 t118;
                                            GM_ST(uint64_t, ((uint8_t *)&t118 + 0), t117);
                                            gm_b16_8 t119 = gm_f_format_7c4i91d((void *)NULL, cx, NULL, t118);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
                                            gm_b0_1 t121 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t116, t120);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb11;
                                        }
gm_lb12:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 237, 17);
                                    }
gm_lb11:;
                                }
gm_lb10:;
                                uint64_t t122 = gm_l18;
                                uint64_t t123 = (uint64_t)((uint64_t)t122 + (uint64_t)((uint64_t)1ULL));
                                gm_l18 = t123;
                            }
                        }
gm_lb8:;
                    }
                    gm_b16_8 t124 = gm_l9;
                    gm_l20 = t124;
                    gm_l21 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t125 = gm_l21;
                            uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            uint8_t t127 = (t125 < t126);
                            if (!t127) {
                                goto gm_lb13;
                            }
                            {
                                uint64_t t128 = gm_l21;
                                void * t129 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                uint64_t t131 = gm_l21;
                                gm_t88rcucg1b7uk t132 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t129) + (uintptr_t)t131 * 4));
                                gm_tlcm4lvu3g1a8 t133;
                                GM_ST(uint32_t, (uint8_t *)&t133 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t133 + 0), t128);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t133 + 8), t132);
                                gm_l76 = t133;
                                {
                                    {
                                        uint64_t t134 = GM_LD(uint64_t, ((uint8_t *)&gm_l76));
                                        gm_l22 = t134;
                                        gm_t88rcucg1b7uk t135 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l76) + 8));
                                        gm_l23 = t135;
                                        void * t136 = gm_l0;
                                        void * t137 = (void *)((uint8_t *)&F.l7);
                                        void * t138 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t140 = gm_l22;
                                        if ((uintptr_t)t140 >= (uintptr_t)(t139)) gm_trap_index((uintptr_t)t140, t139, gm_srcs9q7ghsrcgv5, 239, 69);
                                        uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t138) + (uintptr_t)t140 * 8));
                                        gm_t88rcucg1b7uk t142 = gm_l23;
                                        void * t143 = GM_LD(void *, ((uint8_t *)&F.l11));
                                        uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                        uint64_t t145 = gm_l22;
                                        if ((uintptr_t)t145 >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)t145, t144, gm_srcs9q7ghsrcgv5, 239, 81);
                                        gm_b16_8 t146 = GM_LD(gm_b16_8, (((uint8_t *)t143) + (uintptr_t)t145 * 16));
                                        gm_b0_1 t147 = gm_f_push_member_eubf7s6((void *)NULL, cx, NULL, t136, t137, t141, t142, t146);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 239, 13);
                                }
gm_lb16:;
                            }
gm_lb15:;
                            uint64_t t148 = gm_l21;
                            uint64_t t149 = (uint64_t)((uint64_t)t148 + (uint64_t)((uint64_t)1ULL));
                            gm_l21 = t149;
                        }
                    }
gm_lb13:;
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&gm_l73) + 0));
                    uint8_t t151 = (uint8_t)(t150 == ((uint8_t)10ULL));
                    if (!t151) {
                        goto gm_lb18;
                    }
                    gm_t88rcucg1b7uk t152 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l73) + 8) + 4));
                    gm_l24 = t152;
                    void * t153 = gm_l0;
                    gm_t88rcucg1b7uk t154 = gm_l24;
                    gm_b16_8 t155 = gm_f_target_view_ams6b9s((void *)NULL, cx, NULL, t153, t154);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l25 = t155;
                    void * t156 = gm_l0;
                    void * t157 = gm_l0;
                    gm_t88rcucg1b7uk t158 = gm_f_usize_ty_9mijhtc((void *)NULL, cx, NULL, t157);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t159 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t156, t158);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l26 = t159;
                    {
                        void * t160 = (void *)((uint8_t *)&F.l7);
                        void * t161 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t162)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t162, gm_srcs9q7ghsrcgv5, 244, 45);
                        uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)t161) + (uintptr_t)((uint64_t)0ULL) * 8));
                        void * t164 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t165)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t165, gm_srcs9q7ghsrcgv5, 244, 60);
                        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)t164) + (uintptr_t)((uint64_t)1ULL) * 8));
                        gm_b16_8 t167 = gm_l25;
                        gm_tnpifv20irnph t168;
                        GM_ST(gm_b16_8, ((uint8_t *)&t168 + 0), t167);
                        gm_b16_8 t169 = gm_f_format_cn4968h((void *)NULL, cx, NULL, t168);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&t169));
                        gm_tbccvikg6b96e t171;
                        GM_ST(uint64_t, ((uint8_t *)&t171 + 0), t163);
                        GM_ST(uint64_t, ((uint8_t *)&t171 + 8), t166);
                        GM_ST(gm_b16_8, ((uint8_t *)&t171 + 16), t170);
                        gm_b0_1 t172 = gm_f_push_m7lva8q((void *)NULL, cx, NULL, t160, &t171);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t173 = (void *)((uint8_t *)&F.l7);
                        void * t174 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t175, gm_srcs9q7ghsrcgv5, 245, 45);
                        uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)t174) + (uintptr_t)((uint64_t)1ULL) * 8));
                        uint64_t t177 = gm_l5;
                        void * t178 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t179)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t179, gm_srcs9q7ghsrcgv5, 245, 67);
                        uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)t178) + (uintptr_t)((uint64_t)1ULL) * 8));
                        uint64_t x183 = t177;
                        uint64_t r181 = (uint64_t)(x183 - t180); bool o182 = r181 > x183;
                        if (o182) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 245, 60);
                        uint64_t t184 = r181;
                        gm_b16_8 t185 = gm_l26;
                        gm_tnpifv20irnph t186;
                        GM_ST(gm_b16_8, ((uint8_t *)&t186 + 0), t185);
                        gm_b16_8 t187 = gm_f_format_jk4dii4((void *)NULL, cx, NULL, t186);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&t187));
                        gm_tbccvikg6b96e t189;
                        GM_ST(uint64_t, ((uint8_t *)&t189 + 0), t176);
                        GM_ST(uint64_t, ((uint8_t *)&t189 + 8), t184);
                        GM_ST(gm_b16_8, ((uint8_t *)&t189 + 16), t188);
                        gm_b0_1 t190 = gm_f_push_m7lva8q((void *)NULL, cx, NULL, t173, &t189);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t191 = GM_LD(uint8_t, (((uint8_t *)&gm_l73) + 0));
                    uint8_t t192 = (uint8_t)(t191 == ((uint8_t)13ULL));
                    if (!t192) {
                        goto gm_lb19;
                    }
                    gm_t88rcucg1b7uk t193 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l73) + 8));
                    gm_l27 = t193;
                    void * t194 = gm_l0;
                    void * t195 = (void *)((uint8_t *)&F.l7);
                    void * t196 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t197, gm_srcs9q7ghsrcgv5, 248, 38);
                    uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)t196) + (uintptr_t)((uint64_t)0ULL) * 8));
                    gm_t88rcucg1b7uk t199 = gm_l27;
                    gm_b16_8 t200;
                    GM_ST(void *, (uint8_t *)&t200, (void *)(gm_s5qkai093c1q0));
                    GM_ST(uintptr_t, (uint8_t *)&t200 + 8, (uintptr_t)(5));
                    gm_b0_1 t201 = gm_f_push_member_eubf7s6((void *)NULL, cx, NULL, t194, t195, t198, t199, t200);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t202 = (void *)((uint8_t *)&F.l7);
                    void * t203 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t204)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t204, gm_srcs9q7ghsrcgv5, 249, 45);
                    uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)t203) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_b16_8 t206;
                    GM_ST(void *, (uint8_t *)&t206, (void *)(gm_sk8hn2ar9njah));
                    GM_ST(uintptr_t, (uint8_t *)&t206 + 8, (uintptr_t)(14));
                    gm_tbccvikg6b96e t207;
                    GM_ST(uint64_t, ((uint8_t *)&t207 + 0), t205);
                    GM_ST(uint64_t, ((uint8_t *)&t207 + 8), ((uint64_t)1ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&t207 + 16), t206);
                    gm_b0_1 t208 = gm_f_push_m7lva8q((void *)NULL, cx, NULL, t202, &t207);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb19:;
            }
            {
                {
                    uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&gm_l73) + 0));
                    uint8_t t210 = (uint8_t)(t209 == ((uint8_t)14ULL));
                    if (!t210) {
                        goto gm_lb20;
                    }
                    gm_t88rcucg1b7uk t211 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l73) + 8));
                    gm_l28 = t211;
                    gm_t88rcucg1b7uk t212 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l73) + 8) + 4));
                    gm_l29 = t212;
                    {
                        void * t213 = (void *)((uint8_t *)&F.l7);
                        void * t214 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t215)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t215, gm_srcs9q7ghsrcgv5, 252, 45);
                        uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)t214) + (uintptr_t)((uint64_t)0ULL) * 8));
                        gm_b16_8 t217;
                        GM_ST(void *, (uint8_t *)&t217, (void *)(gm_sk2tgsi47prt7));
                        GM_ST(uintptr_t, (uint8_t *)&t217 + 8, (uintptr_t)(13));
                        gm_tbccvikg6b96e t218;
                        GM_ST(uint64_t, ((uint8_t *)&t218 + 0), t216);
                        GM_ST(uint64_t, ((uint8_t *)&t218 + 8), ((uint64_t)1ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 16), t217);
                        gm_b0_1 t219 = gm_f_push_m7lva8q((void *)NULL, cx, NULL, t213, &t218);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_trqfvmjtt4sij t220;
                        gm_f_list_58nr42v_3((void *)&t220, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l30 = t220;
                    }
                    {
                        void * t221 = (void *)((uint8_t *)&F.l30);
                        gm_t88rcucg1b7uk t222 = gm_l29;
                        gm_b16_8 t223;
                        GM_ST(void *, (uint8_t *)&t223, (void *)(gm_soim4k70n6bc7));
                        GM_ST(uintptr_t, (uint8_t *)&t223 + 8, (uintptr_t)(2));
                        gm_tcmkompbl09il t224;
                        GM_ST(uint32_t, (uint8_t *)&t224 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t224 + 0), t222);
                        GM_ST(gm_b16_8, ((uint8_t *)&t224 + 8), t223);
                        gm_b0_1 t225 = gm_f_push_bpovr2k_3((void *)NULL, cx, NULL, t221, &t224);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t226 = (void *)((uint8_t *)&F.l30);
                        gm_t88rcucg1b7uk t227 = gm_l28;
                        gm_b16_8 t228;
                        GM_ST(void *, (uint8_t *)&t228, (void *)(gm_shhr1hlq1ethc));
                        GM_ST(uintptr_t, (uint8_t *)&t228 + 8, (uintptr_t)(3));
                        gm_tcmkompbl09il t229;
                        GM_ST(uint32_t, (uint8_t *)&t229 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t229 + 0), t227);
                        GM_ST(gm_b16_8, ((uint8_t *)&t229 + 8), t228);
                        gm_b0_1 t230 = gm_f_push_bpovr2k_3((void *)NULL, cx, NULL, t226, &t229);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t231 = gm_l0;
                    void * t232 = (void *)((uint8_t *)&F.l7);
                    void * t233 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t234 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t234)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t234, gm_srcs9q7ghsrcgv5, 256, 37);
                    uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)t233) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
                    gm_b16_8 t237 = GM_LD(gm_b16_8, ((uint8_t *)&t236));
                    gm_b0_1 t238 = gm_f_push_union_m2cqbk2((void *)NULL, cx, NULL, t231, t232, t235, t237);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb20:;
                {
                    {
                        uint8_t t239 = GM_LD(uint8_t, (((uint8_t *)&gm_l73) + 0));
                        uint8_t t240 = (uint8_t)(t239 == ((uint8_t)17ULL));
                        if (!t240) {
                            goto gm_lb21;
                        }
                        void * t241 = gm_l0;
                        gm_t88rcucg1b7uk t242 = gm_l1;
                        void * t243 = gm_f_adt_of_gej99vn(t241, GM_CONV(gm_csguankko4lmhd, t242));
                        {
                            {
                                {
                                    uint8_t t244 = GM_LD(uint8_t, ((((uint8_t *)t243) + 24) + 0));
                                    uint8_t t245 = (uint8_t)(t244 == ((uint8_t)0ULL));
                                    if (!t245) {
                                        goto gm_lb23;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l31), ((((uint8_t *)t243) + 24) + 8), 48);
                                    }
                                    {
                                        gm_trqfvmjtt4sij t246;
                                        gm_f_list_epvducg((void *)&t246, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l32 = t246;
                                    }
                                    gm_b16_8 t247 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                                    gm_l33 = t247;
                                    gm_l34 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t248 = gm_l34;
                                            uint64_t t249 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                            uint8_t t250 = (t248 < t249);
                                            if (!t250) {
                                                goto gm_lb24;
                                            }
                                            {
                                                void * t251 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                uint64_t t252 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                uint64_t t253 = gm_l34;
                                                {
                                                    {
                                                        memmove(((uint8_t *)&F.l35), (((uint8_t *)t251) + (uintptr_t)t253 * 40), 40);
                                                        void * t254 = (void *)((uint8_t *)&F.l32);
                                                        gm_b16_8 t255 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                                                        gm_b0_1 t256 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t254, t255);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb27;
                                                    }
gm_lb28:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 262, 21);
                                                }
gm_lb27:;
                                            }
gm_lb26:;
                                            uint64_t t257 = gm_l34;
                                            uint64_t t258 = (uint64_t)((uint64_t)t257 + (uint64_t)((uint64_t)1ULL));
                                            gm_l34 = t258;
                                        }
                                    }
gm_lb24:;
                                    gm_b16_8 t259 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                    gm_b16_8 t260 = GM_LD(gm_b16_8, ((uint8_t *)&t259));
                                    void * t261 = (void *)((uint8_t *)&F.l8);
                                    gm_b16_8 t262 = gm_f_unique_view_members_3bvsjcm((void *)NULL, cx, NULL, t260, t261);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l36 = t262;
                                    gm_b16_8 t263 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                                    gm_b16_8 t264 = GM_LD(gm_b16_8, ((uint8_t *)&t263));
                                    gm_l37 = t264;
                                    gm_l38 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t265 = gm_l38;
                                            uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                            uint8_t t267 = (t265 < t266);
                                            if (!t267) {
                                                goto gm_lb29;
                                            }
                                            {
                                                {
                                                    uint64_t t268 = gm_l38;
                                                    void * t269 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                    uint64_t t270 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                    uint64_t t271 = gm_l38;
                                                    gm_t0mglksrkfa5e t272 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t269) + (uintptr_t)t271 * 40));
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l77 + 0), t268);
                                                    GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l77 + 8), t272);
                                                }
                                                {
                                                    {
                                                        uint64_t t273 = GM_LD(uint64_t, ((uint8_t *)&gm_l77));
                                                        gm_l39 = t273;
                                                        memmove(((uint8_t *)&F.l40), (((uint8_t *)&gm_l77) + 8), 40);
                                                        void * t274 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                                        uint64_t t275 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                        uint64_t t276 = gm_l39;
                                                        if ((uintptr_t)t276 >= (uintptr_t)(t275)) gm_trap_index((uintptr_t)t276, t275, gm_srcs9q7ghsrcgv5, 265, 33);
                                                        uint8_t t277 = (uint8_t)(((((uint8_t *)t274) + (uintptr_t)t276 * 24))[16] != 0);
                                                        if (t277) {
                                                            gm_b16_8 t278 = GM_LD(gm_b16_8, (((uint8_t *)t274) + (uintptr_t)t276 * 24));
                                                            gm_l41 = t278;
                                                        } else {
                                                            uint64_t t279 = gm_l39;
                                                            gm_t4ce0jd3tdro4 t280;
                                                            GM_ST(uint64_t, ((uint8_t *)&t280 + 0), t279);
                                                            gm_b16_8 t281 = gm_f_format_tc7tn98((void *)NULL, cx, NULL, t280);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t282 = GM_LD(gm_b16_8, ((uint8_t *)&t281));
                                                            gm_l41 = t282;
                                                        }
                                                        void * t283 = gm_l0;
                                                        void * t284 = (void *)((uint8_t *)&F.l7);
                                                        void * t285 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                        uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                        uint64_t t287 = gm_l39;
                                                        if ((uintptr_t)t287 >= (uintptr_t)(t286)) gm_trap_index((uintptr_t)t287, t286, gm_srcs9q7ghsrcgv5, 266, 50);
                                                        uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)t285) + (uintptr_t)t287 * 8));
                                                        gm_t88rcucg1b7uk t289 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l40) + 16));
                                                        gm_b16_8 t290 = gm_l41;
                                                        gm_b0_1 t291 = gm_f_push_member_eubf7s6((void *)NULL, cx, NULL, t283, t284, t288, t289, t290);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb32;
                                                    }
gm_lb33:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 264, 21);
                                                }
gm_lb32:;
                                            }
gm_lb31:;
                                            uint64_t t292 = gm_l38;
                                            uint64_t t293 = (uint64_t)((uint64_t)t292 + (uint64_t)((uint64_t)1ULL));
                                            gm_l38 = t293;
                                        }
                                    }
gm_lb29:;
                                    goto gm_lb22;
                                }
gm_lb23:;
                            }
                            {
                                {
                                    uint8_t t294 = GM_LD(uint8_t, ((((uint8_t *)t243) + 24) + 0));
                                    uint8_t t295 = (uint8_t)(t294 == ((uint8_t)2ULL));
                                    if (!t295) {
                                        goto gm_lb34;
                                    }
                                    gm_b16_8 t296 = GM_LD(gm_b16_8, ((((uint8_t *)t243) + 24) + 8));
                                    gm_l42 = t296;
                                    {
                                        gm_trqfvmjtt4sij t297;
                                        gm_f_list_epvducg((void *)&t297, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l43 = t297;
                                    }
                                    gm_b16_8 t298 = gm_l42;
                                    gm_l44 = t298;
                                    gm_l45 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t299 = gm_l45;
                                            uint64_t t300 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                                            uint8_t t301 = (t299 < t300);
                                            if (!t301) {
                                                goto gm_lb35;
                                            }
                                            {
                                                void * t302 = GM_LD(void *, ((uint8_t *)&gm_l44));
                                                uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                                                uint64_t t304 = gm_l45;
                                                {
                                                    {
                                                        memmove(((uint8_t *)&F.l46), (((uint8_t *)t302) + (uintptr_t)t304 * 40), 40);
                                                        void * t305 = (void *)((uint8_t *)&F.l43);
                                                        gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                        gm_b0_1 t307 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t305, t306);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb38;
                                                    }
gm_lb39:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 271, 21);
                                                }
gm_lb38:;
                                            }
gm_lb37:;
                                            uint64_t t308 = gm_l45;
                                            uint64_t t309 = (uint64_t)((uint64_t)t308 + (uint64_t)((uint64_t)1ULL));
                                            gm_l45 = t309;
                                        }
                                    }
gm_lb35:;
                                    gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
                                    gm_b16_8 t311 = GM_LD(gm_b16_8, ((uint8_t *)&t310));
                                    void * t312 = (void *)((uint8_t *)&F.l8);
                                    gm_b16_8 t313 = gm_f_unique_view_members_3bvsjcm((void *)NULL, cx, NULL, t311, t312);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l47 = t313;
                                    {
                                        gm_trqfvmjtt4sij t314;
                                        gm_f_list_58nr42v_3((void *)&t314, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l48 = t314;
                                    }
                                    gm_b16_8 t315 = gm_l42;
                                    gm_b16_8 t316 = GM_LD(gm_b16_8, ((uint8_t *)&t315));
                                    gm_l49 = t316;
                                    gm_l50 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t317 = gm_l50;
                                            uint64_t t318 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                                            uint8_t t319 = (t317 < t318);
                                            if (!t319) {
                                                goto gm_lb40;
                                            }
                                            {
                                                {
                                                    uint64_t t320 = gm_l50;
                                                    void * t321 = GM_LD(void *, ((uint8_t *)&gm_l49));
                                                    uint64_t t322 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                                                    uint64_t t323 = gm_l50;
                                                    gm_t0mglksrkfa5e t324 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t321) + (uintptr_t)t323 * 40));
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l78 + 0), t320);
                                                    GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l78 + 8), t324);
                                                }
                                                {
                                                    {
                                                        uint64_t t325 = GM_LD(uint64_t, ((uint8_t *)&gm_l78));
                                                        gm_l51 = t325;
                                                        {
                                                            memmove(((uint8_t *)&F.l52), (((uint8_t *)&gm_l78) + 8), 40);
                                                        }
                                                        {
                                                            void * t326 = (void *)((uint8_t *)&F.l48);
                                                            gm_t88rcucg1b7uk t327 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l52) + 16));
                                                            void * t328 = GM_LD(void *, ((uint8_t *)&gm_l47));
                                                            uint64_t t329 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                                            uint64_t t330 = gm_l51;
                                                            if ((uintptr_t)t330 >= (uintptr_t)(t329)) gm_trap_index((uintptr_t)t330, t329, gm_srcs9q7ghsrcgv5, 275, 55);
                                                            uint8_t t331 = (uint8_t)(((((uint8_t *)t328) + (uintptr_t)t330 * 24))[16] != 0);
                                                            if (t331) {
                                                                gm_b16_8 t332 = GM_LD(gm_b16_8, (((uint8_t *)t328) + (uintptr_t)t330 * 24));
                                                                gm_l79 = t332;
                                                            } else {
                                                                uint64_t t333 = gm_l51;
                                                                gm_t4ce0jd3tdro4 t334;
                                                                GM_ST(uint64_t, ((uint8_t *)&t334 + 0), t333);
                                                                gm_b16_8 t335 = gm_f_format_tc7tn98((void *)NULL, cx, NULL, t334);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t336 = GM_LD(gm_b16_8, ((uint8_t *)&t335));
                                                                gm_l79 = t336;
                                                            }
                                                            gm_b16_8 t337 = gm_l79;
                                                            gm_tcmkompbl09il t338;
                                                            GM_ST(uint32_t, (uint8_t *)&t338 + 4, 0);
                                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t338 + 0), t327);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t338 + 8), t337);
                                                            gm_b0_1 t339 = gm_f_push_bpovr2k_3((void *)NULL, cx, NULL, t326, &t338);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        goto gm_lb43;
                                                    }
gm_lb44:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 274, 21);
                                                }
gm_lb43:;
                                            }
gm_lb42:;
                                            uint64_t t340 = gm_l50;
                                            uint64_t t341 = (uint64_t)((uint64_t)t340 + (uint64_t)((uint64_t)1ULL));
                                            gm_l50 = t341;
                                        }
                                    }
gm_lb40:;
                                    void * t342 = gm_l0;
                                    void * t343 = (void *)((uint8_t *)&F.l7);
                                    gm_b16_8 t344 = GM_LD(gm_b16_8, ((uint8_t *)&F.l48));
                                    gm_b16_8 t345 = GM_LD(gm_b16_8, ((uint8_t *)&t344));
                                    gm_b0_1 t346 = gm_f_push_union_m2cqbk2((void *)NULL, cx, NULL, t342, t343, ((uint64_t)0ULL), t345);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb22;
                                }
gm_lb34:;
                            }
                            {
                                {
                                    uint8_t t347 = GM_LD(uint8_t, ((((uint8_t *)t243) + 24) + 0));
                                    uint8_t t348 = (uint8_t)(t347 == ((uint8_t)1ULL));
                                    if (!t348) {
                                        goto gm_lb45;
                                    }
                                    gm_t88rcucg1b7uk t349 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t243) + 24) + 8));
                                    gm_l53 = t349;
                                    gm_b16_8 t350 = GM_LD(gm_b16_8, (((((uint8_t *)t243) + 24) + 8) + 8));
                                    gm_l54 = t350;
                                    void * t351 = gm_l0;
                                    gm_t88rcucg1b7uk t352 = gm_l1;
                                    gm_b16_8 t353 = gm_l4;
                                    gm_b16_8 t354 = gm_f_define_enum_v780plg((void *)NULL, cx, NULL, t351, t352, t353);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l55 = t354;
                                    void * t355 = gm_l0;
                                    gm_t88rcucg1b7uk t356 = gm_l1;
                                    uint8_t t357 = gm_f_is_aggregate_buh1uic((void *)NULL, cx, NULL, t355, t356);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t358 = (uint8_t)!t357;
                                    if (t358) {
                                        F.ret = GM_ZERO(gm_b0_1);
                                        goto gm_fret;
                                    }
                                    {
                                        void * t359 = (void *)((uint8_t *)&F.l7);
                                        void * t360 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t361 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t361)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t361, gm_srcs9q7ghsrcgv5, 282, 53);
                                        uint64_t t362 = GM_LD(uint64_t, (((uint8_t *)t360) + (uintptr_t)((uint64_t)0ULL) * 8));
                                        void * t363 = gm_l0;
                                        gm_t88rcucg1b7uk t364 = gm_l53;
                                        uint64_t t365 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t363, t364);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t366 = gm_l55;
                                        gm_tnpifv20irnph t367;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t367 + 0), t366);
                                        gm_b16_8 t368 = gm_f_format_7nu71mn((void *)NULL, cx, NULL, t367);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t369 = GM_LD(gm_b16_8, ((uint8_t *)&t368));
                                        gm_tbccvikg6b96e t370;
                                        GM_ST(uint64_t, ((uint8_t *)&t370 + 0), t362);
                                        GM_ST(uint64_t, ((uint8_t *)&t370 + 8), t365);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t370 + 16), t369);
                                        gm_b0_1 t371 = gm_f_push_m7lva8q((void *)NULL, cx, NULL, t359, &t370);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t372 = (void *)((uint8_t *)&F.l8);
                                    gm_b16_8 t373;
                                    GM_ST(void *, (uint8_t *)&t373, (void *)(gm_s420tm9ua7ggg));
                                    GM_ST(uintptr_t, (uint8_t *)&t373 + 8, (uintptr_t)(3));
                                    gm_b0_1 t374 = gm_f_put_5c6qgui((void *)NULL, cx, NULL, t372, t373, ((uint8_t)1));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    {
                                        gm_trqfvmjtt4sij t375;
                                        gm_f_list_epvducg((void *)&t375, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l56 = t375;
                                    }
                                    gm_b16_8 t376 = gm_l54;
                                    gm_l57 = t376;
                                    gm_l58 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t377 = gm_l58;
                                            uint64_t t378 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                                            uint8_t t379 = (t377 < t378);
                                            if (!t379) {
                                                goto gm_lb46;
                                            }
                                            {
                                                void * t380 = GM_LD(void *, ((uint8_t *)&gm_l57));
                                                uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                                                uint64_t t382 = gm_l58;
                                                {
                                                    {
                                                        memmove(((uint8_t *)&F.l59), (((uint8_t *)t380) + (uintptr_t)t382 * 72), 72);
                                                        void * t383 = (void *)((uint8_t *)&F.l56);
                                                        gm_b16_8 t384 = GM_LD(gm_b16_8, ((uint8_t *)&F.l59));
                                                        gm_b0_1 t385 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t383, t384);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb49;
                                                    }
gm_lb50:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 285, 21);
                                                }
gm_lb49:;
                                            }
gm_lb48:;
                                            uint64_t t386 = gm_l58;
                                            uint64_t t387 = (uint64_t)((uint64_t)t386 + (uint64_t)((uint64_t)1ULL));
                                            gm_l58 = t387;
                                        }
                                    }
gm_lb46:;
                                    gm_b16_8 t388 = GM_LD(gm_b16_8, ((uint8_t *)&F.l56));
                                    gm_b16_8 t389 = GM_LD(gm_b16_8, ((uint8_t *)&t388));
                                    void * t390 = (void *)((uint8_t *)&F.l8);
                                    gm_b16_8 t391 = gm_f_unique_view_members_3bvsjcm((void *)NULL, cx, NULL, t389, t390);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l60 = t391;
                                    {
                                        gm_trqfvmjtt4sij t392;
                                        gm_f_list_58nr42v_3((void *)&t392, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l61 = t392;
                                    }
                                    gm_b16_8 t393 = gm_l54;
                                    gm_b16_8 t394 = GM_LD(gm_b16_8, ((uint8_t *)&t393));
                                    gm_l62 = t394;
                                    gm_l63 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t395 = gm_l63;
                                            uint64_t t396 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                                            uint8_t t397 = (t395 < t396);
                                            if (!t397) {
                                                goto gm_lb51;
                                            }
                                            {
                                                {
                                                    uint64_t t398 = gm_l63;
                                                    void * t399 = GM_LD(void *, ((uint8_t *)&gm_l62));
                                                    uint64_t t400 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                                                    uint64_t t401 = gm_l63;
                                                    gm_tn8h8p6g79tcs t402 = GM_LD(gm_tn8h8p6g79tcs, (((uint8_t *)t399) + (uintptr_t)t401 * 72));
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l80 + 0), t398);
                                                    GM_ST(gm_tn8h8p6g79tcs, ((uint8_t *)&gm_l80 + 8), t402);
                                                }
                                                {
                                                    {
                                                        uint64_t t403 = GM_LD(uint64_t, ((uint8_t *)&gm_l80));
                                                        gm_l64 = t403;
                                                        {
                                                            memmove(((uint8_t *)&F.l65), (((uint8_t *)&gm_l80) + 8), 72);
                                                        }
                                                        uint8_t t404 = (uint8_t)(((((uint8_t *)&F.l65) + 16))[4] != 0);
                                                        if (t404) {
                                                            gm_t88rcucg1b7uk t405 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l65) + 16));
                                                            gm_l66 = t405;
                                                        } else {
                                                            goto gm_lb53;
                                                        }
                                                        {
                                                            void * t406 = (void *)((uint8_t *)&F.l61);
                                                            gm_t88rcucg1b7uk t407 = gm_l66;
                                                            void * t408 = GM_LD(void *, ((uint8_t *)&gm_l60));
                                                            uint64_t t409 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                                                            uint64_t t410 = gm_l64;
                                                            if ((uintptr_t)t410 >= (uintptr_t)(t409)) gm_trap_index((uintptr_t)t410, t409, gm_srcs9q7ghsrcgv5, 290, 52);
                                                            uint8_t t411 = (uint8_t)(((((uint8_t *)t408) + (uintptr_t)t410 * 24))[16] != 0);
                                                            if (t411) {
                                                                gm_b16_8 t412 = GM_LD(gm_b16_8, (((uint8_t *)t408) + (uintptr_t)t410 * 24));
                                                                gm_l81 = t412;
                                                            } else {
                                                                uint64_t t413 = gm_l64;
                                                                gm_t4ce0jd3tdro4 t414;
                                                                GM_ST(uint64_t, ((uint8_t *)&t414 + 0), t413);
                                                                gm_b16_8 t415 = gm_f_format_0bd7vot((void *)NULL, cx, NULL, t414);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t416 = GM_LD(gm_b16_8, ((uint8_t *)&t415));
                                                                gm_l81 = t416;
                                                            }
                                                            gm_b16_8 t417 = gm_l81;
                                                            gm_tcmkompbl09il t418;
                                                            GM_ST(uint32_t, (uint8_t *)&t418 + 4, 0);
                                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t418 + 0), t407);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t418 + 8), t417);
                                                            gm_b0_1 t419 = gm_f_push_bpovr2k_3((void *)NULL, cx, NULL, t406, &t418);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        goto gm_lb54;
                                                    }
gm_lb55:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 288, 21);
                                                }
gm_lb54:;
                                            }
gm_lb53:;
                                            uint64_t t420 = gm_l63;
                                            uint64_t t421 = (uint64_t)((uint64_t)t420 + (uint64_t)((uint64_t)1ULL));
                                            gm_l63 = t421;
                                        }
                                    }
gm_lb51:;
                                    void * t422 = gm_l0;
                                    void * t423 = (void *)((uint8_t *)&F.l7);
                                    void * t424 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                    uint64_t t425 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t425)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t425, gm_srcs9q7ghsrcgv5, 292, 45);
                                    uint64_t t426 = GM_LD(uint64_t, (((uint8_t *)t424) + (uintptr_t)((uint64_t)1ULL) * 8));
                                    gm_b16_8 t427 = GM_LD(gm_b16_8, ((uint8_t *)&F.l61));
                                    gm_b16_8 t428 = GM_LD(gm_b16_8, ((uint8_t *)&t427));
                                    gm_b0_1 t429 = gm_f_push_union_m2cqbk2((void *)NULL, cx, NULL, t422, t423, t426, t428);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb22;
                                }
gm_lb45:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 259, 13);
                            }
                        }
gm_lb22:;
                    }
                    {
                        goto gm_lb1;
                    }
                }
gm_lb21:;
            }
            {
                {
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb56:;
                gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 230, 5);
            }
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t430;
        gm_f_list_uvfu1k1((void *)&t430, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l67 = t430;
        gm_l68 = ((uint64_t)0ULL);
        gm_b16_8 t431 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_l69 = t431;
        gm_l70 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t432 = gm_l70;
                uint64_t t433 = GM_LD(uint64_t, (((uint8_t *)&gm_l69) + 8));
                uint8_t t434 = (t432 < t433);
                if (!t434) {
                    goto gm_lb57;
                }
                {
                    void * t435 = GM_LD(void *, ((uint8_t *)&gm_l69));
                    uint64_t t436 = GM_LD(uint64_t, (((uint8_t *)&gm_l69) + 8));
                    uint64_t t437 = gm_l70;
                    {
                        {
                            memmove(((uint8_t *)&gm_l71), (((uint8_t *)t435) + (uintptr_t)t437 * 32), 32);
                            void * t438 = (void *)((uint8_t *)&F.l67);
                            uint64_t t439 = GM_LD(uint64_t, ((uint8_t *)&gm_l71));
                            uint64_t t440 = gm_l68;
                            uint64_t x443 = t439;
                            uint64_t r441 = (uint64_t)(x443 - t440); bool o442 = r441 > x443;
                            if (o442) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 301, 20);
                            uint64_t t444 = r441;
                            gm_b0_1 t445 = gm_f_pad_juftt9c((void *)NULL, cx, NULL, t438, t444);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t446 = (void *)((uint8_t *)&F.l67);
                            gm_b16_8 t447 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l71) + 16));
                            gm_tnpifv20irnph t448;
                            GM_ST(gm_b16_8, ((uint8_t *)&t448 + 0), t447);
                            gm_b0_1 t449 = gm_f_write_dqbiqk0((void *)NULL, cx, NULL, t446, t448);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t450 = GM_LD(uint64_t, ((uint8_t *)&gm_l71));
                            uint64_t t451 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                            uint64_t r452; bool o453 = __builtin_add_overflow(t450, t451, &r452);
                            if (o453) gm_trap("integer overflow in `+`", gm_srcs9q7ghsrcgv5, 303, 14);
                            uint64_t t454 = r452;
                            gm_l68 = t454;
                            goto gm_lb60;
                        }
gm_lb61:;
                        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 300, 5);
                    }
gm_lb60:;
                }
gm_lb59:;
                uint64_t t455 = gm_l70;
                uint64_t t456 = (uint64_t)((uint64_t)t455 + (uint64_t)((uint64_t)1ULL));
                gm_l70 = t456;
            }
        }
gm_lb57:;
        void * t457 = (void *)((uint8_t *)&F.l67);
        uint64_t t458 = gm_l5;
        uint64_t t459 = gm_l68;
        uint64_t x462 = t458;
        uint64_t r460 = (uint64_t)(x462 - t459); bool o461 = r460 > x462;
        if (o461) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 305, 16);
        uint64_t t463 = r460;
        gm_b0_1 t464 = gm_f_pad_juftt9c((void *)NULL, cx, NULL, t457, t463);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t465 = gm_l0;
        void * t466 = (void *)((((uint8_t *)t465) + 944) + 112);
        gm_b16_8 t467 = gm_l4;
        gm_b16_8 t468 = gm_f_packed_v79gj1r((void *)NULL, cx, NULL, t467);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t469 = GM_LD(gm_b16_8, ((uint8_t *)&F.l67));
        gm_t6j6smj7qoctu t470;
        GM_ST(gm_b16_8, ((uint8_t *)&t470 + 0), t468);
        GM_ST(gm_b16_8, ((uint8_t *)&t470 + 16), t469);
        gm_b0_1 t471 = gm_f_write_ue93873((void *)NULL, cx, NULL, t466, &t470);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t472 = gm_l0;
        gm_b16_8 t473 = gm_l4;
        uint64_t t474 = gm_l5;
        gm_b0_1 t475 = gm_f_static_assert_15uo2jf((void *)NULL, cx, NULL, t472, t473, t474);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_define_view_sob497j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_define_view_sob497j F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t6j6smj7qoctu gm_l3; /* v */
    gm_b16_8 gm_l4; /* cty */
    uint64_t gm_l5; /* size */
    gm_b16_8 gm_l6; /* offs */
    gm_b16_8 gm_l9; /* elems */
    gm_b16_8 gm_l10; /* names */
    gm_b16_8 gm_l12; /* chosen */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* k */
    gm_th2lqbo77pvsc gm_l16; /* n */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* k */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* k */
    gm_t88rcucg1b7uk gm_l23; /* e */
    gm_t88rcucg1b7uk gm_l24; /* elem */
    gm_b16_8 gm_l25; /* target */
    gm_b16_8 gm_l26; /* len */
    gm_t88rcucg1b7uk gm_l27; /* inner */
    gm_t88rcucg1b7uk gm_l28; /* err */
    gm_t88rcucg1b7uk gm_l29; /* ok */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    gm_b16_8 gm_l36; /* chosen */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* k */
    gm_b16_8 gm_l41; /* name */
    gm_b16_8 gm_l42; /* fields */
    gm_b16_8 gm_l44; /* <tmp> */
    uint64_t gm_l45; /* <tmp> */
    gm_b16_8 gm_l47; /* chosen */
    gm_b16_8 gm_l49; /* <tmp> */
    uint64_t gm_l50; /* <tmp> */
    uint64_t gm_l51; /* k */
    gm_t88rcucg1b7uk gm_l53; /* tag */
    gm_b16_8 gm_l54; /* variants */
    gm_b16_8 gm_l55; /* tag_cty */
    gm_b16_8 gm_l57; /* <tmp> */
    uint64_t gm_l58; /* <tmp> */
    gm_b16_8 gm_l60; /* chosen */
    gm_b16_8 gm_l62; /* <tmp> */
    uint64_t gm_l63; /* <tmp> */
    uint64_t gm_l64; /* k */
    gm_t88rcucg1b7uk gm_l66; /* p */
    uint64_t gm_l68; /* at */
    gm_b16_8 gm_l69; /* <tmp> */
    uint64_t gm_l70; /* <tmp> */
    gm_tbccvikg6b96e gm_l71; /* m */
    GM_STACK_CHECK(&F, 5072u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tu3261i9p5758 gm_l72;
    gm_tlehlk3mrhb8h gm_l73;
    gm_t13urt52695sh gm_l74;
    gm_b16_8 gm_l75;
    gm_tlcm4lvu3g1a8 gm_l76;
    gm_t8ta482bl6be0 gm_l77;
    gm_t8ta482bl6be0 gm_l78;
    gm_b16_8 gm_l79;
    gm_tr07c0cocqm1g gm_l80;
    gm_b16_8 gm_l81;
    {
        void * t63 = gm_l0;
        void * t64 = (void *)(((uint8_t *)t63) + 944);
        uint32_t t65 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        gm_f_get_v0dhnfj((void *)&gm_l72, t64, t65);
        uint8_t t66 = (uint8_t)((((uint8_t *)&gm_l72))[40] != 0);
        if (t66) {
            memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l72), 40);
        } else {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint8_t t67 = (uint8_t)((((uint8_t *)&F.l2))[32] != 0);
        if (t67) {
            memmove(((uint8_t *)&gm_l3), ((uint8_t *)&F.l2), 32);
        } else {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
        gm_l4 = t68;
        void * t69 = gm_l0;
        gm_t88rcucg1b7uk t70 = gm_l1;
        uint64_t t71 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t69, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t71;
        void * t72 = gm_l0;
        gm_t88rcucg1b7uk t73 = gm_l1;
        gm_b16_8 t74 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t72, t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t74;
        gm_trqfvmjtt4sij t75;
        gm_f_list_at7dsst_sso7d0d((void *)&t75, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t75;
        gm_ti1pf1a08scv7 t76;
        gm_f_hash_map_cuh4fs9_sso7d0d((void *)&t76, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t76;
        void * t77 = gm_l0;
        gm_t88rcucg1b7uk t78 = gm_l1;
        gm_f_kind_ghvav22((void *)&gm_l73, t77, GM_CONV(gm_csguankko4lmhd, t78));
        {
            {
                {
                    uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l73) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)12ULL));
                    if (!t80) {
                        goto gm_lb2;
                    }
                    gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l73) + 8));
                    gm_l9 = t81;
                    gm_b16_8 t82 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l73) + 8) + 16));
                    gm_l10 = t82;
                    gm_trqfvmjtt4sij t83;
                    gm_f_list_epvducg_sso7d0d((void *)&t83, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l11 = t83;
                    uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t85 = (t84 > ((uint64_t)0ULL));
                    if (t85) {
                        gm_b16_8 t86 = gm_l10;
                        void * t87 = (void *)((uint8_t *)&F.l8);
                        gm_b16_8 t88 = gm_f_unique_view_members_3bvsjcm_sso7d0d((void *)NULL, cx, NULL, t86, t87);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l12 = t88;
                        gm_b16_8 t89 = gm_l12;
                        gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
                        gm_l13 = t90;
                        gm_l14 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t91 = gm_l14;
                                uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint8_t t93 = (t91 < t92);
                                if (!t93) {
                                    goto gm_lb3;
                                }
                                {
                                    {
                                        uint64_t t94 = gm_l14;
                                        void * t95 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                        uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                        uint64_t t97 = gm_l14;
                                        gm_th2lqbo77pvsc t98 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)t95) + (uintptr_t)t97 * 24));
                                        GM_ST(uint64_t, ((uint8_t *)&gm_l74 + 0), t94);
                                        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l74 + 8), t98);
                                    }
                                    {
                                        {
                                            uint64_t t99 = GM_LD(uint64_t, ((uint8_t *)&gm_l74));
                                            gm_l15 = t99;
                                            memmove(((uint8_t *)&gm_l16), (((uint8_t *)&gm_l74) + 8), 24);
                                            void * t100 = (void *)((uint8_t *)&F.l11);
                                            uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                                            if (t101) {
                                                gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                                gm_l75 = t102;
                                            } else {
                                                uint64_t t103 = gm_l15;
                                                gm_t4ce0jd3tdro4 t104;
                                                GM_ST(uint64_t, ((uint8_t *)&t104 + 0), t103);
                                                gm_b16_8 t105 = gm_f_format_7c4i91d_sso7d0d((void *)NULL, cx, NULL, t104);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&t105));
                                                gm_l75 = t106;
                                            }
                                            gm_b16_8 t107 = gm_l75;
                                            gm_b0_1 t108 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t100, t107);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb6;
                                        }
gm_lb7:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 235, 17);
                                    }
gm_lb6:;
                                }
gm_lb5:;
                                uint64_t t109 = gm_l14;
                                uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
                                gm_l14 = t110;
                            }
                        }
gm_lb3:;
                    } else {
                        gm_l18 = ((uint64_t)0ULL);
                        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        gm_l17 = t111;
                        {
                            for (;;) {
                                uint64_t t112 = gm_l18;
                                uint64_t t113 = gm_l17;
                                uint8_t t114 = (t112 < t113);
                                if (!t114) {
                                    goto gm_lb8;
                                }
                                {
                                    {
                                        {
                                            uint64_t t115 = gm_l18;
                                            gm_l19 = t115;
                                            void * t116 = (void *)((uint8_t *)&F.l11);
                                            uint64_t t117 = gm_l19;
                                            gm_t4ce0jd3tdro4 t118;
                                            GM_ST(uint64_t, ((uint8_t *)&t118 + 0), t117);
                                            gm_b16_8 t119 = gm_f_format_7c4i91d_sso7d0d((void *)NULL, cx, NULL, t118);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
                                            gm_b0_1 t121 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t116, t120);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb11;
                                        }
gm_lb12:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 237, 17);
                                    }
gm_lb11:;
                                }
gm_lb10:;
                                uint64_t t122 = gm_l18;
                                uint64_t t123 = (uint64_t)((uint64_t)t122 + (uint64_t)((uint64_t)1ULL));
                                gm_l18 = t123;
                            }
                        }
gm_lb8:;
                    }
                    gm_b16_8 t124 = gm_l9;
                    gm_l20 = t124;
                    gm_l21 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t125 = gm_l21;
                            uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            uint8_t t127 = (t125 < t126);
                            if (!t127) {
                                goto gm_lb13;
                            }
                            {
                                uint64_t t128 = gm_l21;
                                void * t129 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                uint64_t t131 = gm_l21;
                                gm_t88rcucg1b7uk t132 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t129) + (uintptr_t)t131 * 4));
                                gm_tlcm4lvu3g1a8 t133;
                                GM_ST(uint32_t, (uint8_t *)&t133 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t133 + 0), t128);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t133 + 8), t132);
                                gm_l76 = t133;
                                {
                                    {
                                        uint64_t t134 = GM_LD(uint64_t, ((uint8_t *)&gm_l76));
                                        gm_l22 = t134;
                                        gm_t88rcucg1b7uk t135 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l76) + 8));
                                        gm_l23 = t135;
                                        void * t136 = gm_l0;
                                        void * t137 = (void *)((uint8_t *)&F.l7);
                                        void * t138 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t140 = gm_l22;
                                        if ((uintptr_t)t140 >= (uintptr_t)(t139)) gm_trap_index((uintptr_t)t140, t139, gm_srcs9q7ghsrcgv5, 239, 69);
                                        uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t138) + (uintptr_t)t140 * 8));
                                        gm_t88rcucg1b7uk t142 = gm_l23;
                                        void * t143 = GM_LD(void *, ((uint8_t *)&F.l11));
                                        uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                        uint64_t t145 = gm_l22;
                                        if ((uintptr_t)t145 >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)t145, t144, gm_srcs9q7ghsrcgv5, 239, 81);
                                        gm_b16_8 t146 = GM_LD(gm_b16_8, (((uint8_t *)t143) + (uintptr_t)t145 * 16));
                                        gm_b0_1 t147 = gm_f_push_member_eubf7s6_sso7d0d((void *)NULL, cx, NULL, t136, t137, t141, t142, t146);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 239, 13);
                                }
gm_lb16:;
                            }
gm_lb15:;
                            uint64_t t148 = gm_l21;
                            uint64_t t149 = (uint64_t)((uint64_t)t148 + (uint64_t)((uint64_t)1ULL));
                            gm_l21 = t149;
                        }
                    }
gm_lb13:;
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&gm_l73) + 0));
                    uint8_t t151 = (uint8_t)(t150 == ((uint8_t)10ULL));
                    if (!t151) {
                        goto gm_lb18;
                    }
                    gm_t88rcucg1b7uk t152 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l73) + 8) + 4));
                    gm_l24 = t152;
                    void * t153 = gm_l0;
                    gm_t88rcucg1b7uk t154 = gm_l24;
                    gm_b16_8 t155 = gm_f_target_view_ams6b9s_sso7d0d((void *)NULL, cx, NULL, t153, t154);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l25 = t155;
                    void * t156 = gm_l0;
                    void * t157 = gm_l0;
                    gm_t88rcucg1b7uk t158 = gm_f_usize_ty_9mijhtc_sso7d0d((void *)NULL, cx, NULL, t157);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t159 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t156, t158);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l26 = t159;
                    {
                        void * t160 = (void *)((uint8_t *)&F.l7);
                        void * t161 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t162)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t162, gm_srcs9q7ghsrcgv5, 244, 45);
                        uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)t161) + (uintptr_t)((uint64_t)0ULL) * 8));
                        void * t164 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t165)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t165, gm_srcs9q7ghsrcgv5, 244, 60);
                        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)t164) + (uintptr_t)((uint64_t)1ULL) * 8));
                        gm_b16_8 t167 = gm_l25;
                        gm_tnpifv20irnph t168;
                        GM_ST(gm_b16_8, ((uint8_t *)&t168 + 0), t167);
                        gm_b16_8 t169 = gm_f_format_cn4968h_sso7d0d((void *)NULL, cx, NULL, t168);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&t169));
                        gm_tbccvikg6b96e t171;
                        GM_ST(uint64_t, ((uint8_t *)&t171 + 0), t163);
                        GM_ST(uint64_t, ((uint8_t *)&t171 + 8), t166);
                        GM_ST(gm_b16_8, ((uint8_t *)&t171 + 16), t170);
                        gm_b0_1 t172 = gm_f_push_m7lva8q_sso7d0d((void *)NULL, cx, NULL, t160, &t171);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t173 = (void *)((uint8_t *)&F.l7);
                        void * t174 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t175, gm_srcs9q7ghsrcgv5, 245, 45);
                        uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)t174) + (uintptr_t)((uint64_t)1ULL) * 8));
                        uint64_t t177 = gm_l5;
                        void * t178 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t179)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t179, gm_srcs9q7ghsrcgv5, 245, 67);
                        uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)t178) + (uintptr_t)((uint64_t)1ULL) * 8));
                        uint64_t x183 = t177;
                        uint64_t r181 = (uint64_t)(x183 - t180); bool o182 = r181 > x183;
                        if (o182) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 245, 60);
                        uint64_t t184 = r181;
                        gm_b16_8 t185 = gm_l26;
                        gm_tnpifv20irnph t186;
                        GM_ST(gm_b16_8, ((uint8_t *)&t186 + 0), t185);
                        gm_b16_8 t187 = gm_f_format_jk4dii4_sso7d0d((void *)NULL, cx, NULL, t186);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&t187));
                        gm_tbccvikg6b96e t189;
                        GM_ST(uint64_t, ((uint8_t *)&t189 + 0), t176);
                        GM_ST(uint64_t, ((uint8_t *)&t189 + 8), t184);
                        GM_ST(gm_b16_8, ((uint8_t *)&t189 + 16), t188);
                        gm_b0_1 t190 = gm_f_push_m7lva8q_sso7d0d((void *)NULL, cx, NULL, t173, &t189);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t191 = GM_LD(uint8_t, (((uint8_t *)&gm_l73) + 0));
                    uint8_t t192 = (uint8_t)(t191 == ((uint8_t)13ULL));
                    if (!t192) {
                        goto gm_lb19;
                    }
                    gm_t88rcucg1b7uk t193 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l73) + 8));
                    gm_l27 = t193;
                    void * t194 = gm_l0;
                    void * t195 = (void *)((uint8_t *)&F.l7);
                    void * t196 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t197, gm_srcs9q7ghsrcgv5, 248, 38);
                    uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)t196) + (uintptr_t)((uint64_t)0ULL) * 8));
                    gm_t88rcucg1b7uk t199 = gm_l27;
                    gm_b16_8 t200;
                    GM_ST(void *, (uint8_t *)&t200, (void *)(gm_s5qkai093c1q0));
                    GM_ST(uintptr_t, (uint8_t *)&t200 + 8, (uintptr_t)(5));
                    gm_b0_1 t201 = gm_f_push_member_eubf7s6_sso7d0d((void *)NULL, cx, NULL, t194, t195, t198, t199, t200);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t202 = (void *)((uint8_t *)&F.l7);
                    void * t203 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t204)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t204, gm_srcs9q7ghsrcgv5, 249, 45);
                    uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)t203) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_b16_8 t206;
                    GM_ST(void *, (uint8_t *)&t206, (void *)(gm_sk8hn2ar9njah));
                    GM_ST(uintptr_t, (uint8_t *)&t206 + 8, (uintptr_t)(14));
                    gm_tbccvikg6b96e t207;
                    GM_ST(uint64_t, ((uint8_t *)&t207 + 0), t205);
                    GM_ST(uint64_t, ((uint8_t *)&t207 + 8), ((uint64_t)1ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&t207 + 16), t206);
                    gm_b0_1 t208 = gm_f_push_m7lva8q_sso7d0d((void *)NULL, cx, NULL, t202, &t207);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb19:;
            }
            {
                {
                    uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&gm_l73) + 0));
                    uint8_t t210 = (uint8_t)(t209 == ((uint8_t)14ULL));
                    if (!t210) {
                        goto gm_lb20;
                    }
                    gm_t88rcucg1b7uk t211 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l73) + 8));
                    gm_l28 = t211;
                    gm_t88rcucg1b7uk t212 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l73) + 8) + 4));
                    gm_l29 = t212;
                    {
                        void * t213 = (void *)((uint8_t *)&F.l7);
                        void * t214 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t215)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t215, gm_srcs9q7ghsrcgv5, 252, 45);
                        uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)t214) + (uintptr_t)((uint64_t)0ULL) * 8));
                        gm_b16_8 t217;
                        GM_ST(void *, (uint8_t *)&t217, (void *)(gm_sk2tgsi47prt7));
                        GM_ST(uintptr_t, (uint8_t *)&t217 + 8, (uintptr_t)(13));
                        gm_tbccvikg6b96e t218;
                        GM_ST(uint64_t, ((uint8_t *)&t218 + 0), t216);
                        GM_ST(uint64_t, ((uint8_t *)&t218 + 8), ((uint64_t)1ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 16), t217);
                        gm_b0_1 t219 = gm_f_push_m7lva8q_sso7d0d((void *)NULL, cx, NULL, t213, &t218);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_trqfvmjtt4sij t220;
                        gm_f_list_58nr42v_3_sso7d0d((void *)&t220, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l30 = t220;
                    }
                    {
                        void * t221 = (void *)((uint8_t *)&F.l30);
                        gm_t88rcucg1b7uk t222 = gm_l29;
                        gm_b16_8 t223;
                        GM_ST(void *, (uint8_t *)&t223, (void *)(gm_soim4k70n6bc7));
                        GM_ST(uintptr_t, (uint8_t *)&t223 + 8, (uintptr_t)(2));
                        gm_tcmkompbl09il t224;
                        GM_ST(uint32_t, (uint8_t *)&t224 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t224 + 0), t222);
                        GM_ST(gm_b16_8, ((uint8_t *)&t224 + 8), t223);
                        gm_b0_1 t225 = gm_f_push_bpovr2k_3_sso7d0d((void *)NULL, cx, NULL, t221, &t224);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t226 = (void *)((uint8_t *)&F.l30);
                        gm_t88rcucg1b7uk t227 = gm_l28;
                        gm_b16_8 t228;
                        GM_ST(void *, (uint8_t *)&t228, (void *)(gm_shhr1hlq1ethc));
                        GM_ST(uintptr_t, (uint8_t *)&t228 + 8, (uintptr_t)(3));
                        gm_tcmkompbl09il t229;
                        GM_ST(uint32_t, (uint8_t *)&t229 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t229 + 0), t227);
                        GM_ST(gm_b16_8, ((uint8_t *)&t229 + 8), t228);
                        gm_b0_1 t230 = gm_f_push_bpovr2k_3_sso7d0d((void *)NULL, cx, NULL, t226, &t229);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t231 = gm_l0;
                    void * t232 = (void *)((uint8_t *)&F.l7);
                    void * t233 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t234 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t234)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t234, gm_srcs9q7ghsrcgv5, 256, 37);
                    uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)t233) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
                    gm_b16_8 t237 = GM_LD(gm_b16_8, ((uint8_t *)&t236));
                    gm_b0_1 t238 = gm_f_push_union_m2cqbk2_sso7d0d((void *)NULL, cx, NULL, t231, t232, t235, t237);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb20:;
                {
                    {
                        uint8_t t239 = GM_LD(uint8_t, (((uint8_t *)&gm_l73) + 0));
                        uint8_t t240 = (uint8_t)(t239 == ((uint8_t)17ULL));
                        if (!t240) {
                            goto gm_lb21;
                        }
                        void * t241 = gm_l0;
                        gm_t88rcucg1b7uk t242 = gm_l1;
                        void * t243 = gm_f_adt_of_gej99vn(t241, GM_CONV(gm_csguankko4lmhd, t242));
                        {
                            {
                                {
                                    uint8_t t244 = GM_LD(uint8_t, ((((uint8_t *)t243) + 24) + 0));
                                    uint8_t t245 = (uint8_t)(t244 == ((uint8_t)0ULL));
                                    if (!t245) {
                                        goto gm_lb23;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l31), ((((uint8_t *)t243) + 24) + 8), 48);
                                    }
                                    {
                                        gm_trqfvmjtt4sij t246;
                                        gm_f_list_epvducg_sso7d0d((void *)&t246, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l32 = t246;
                                    }
                                    gm_b16_8 t247 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                                    gm_l33 = t247;
                                    gm_l34 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t248 = gm_l34;
                                            uint64_t t249 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                            uint8_t t250 = (t248 < t249);
                                            if (!t250) {
                                                goto gm_lb24;
                                            }
                                            {
                                                void * t251 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                uint64_t t252 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                uint64_t t253 = gm_l34;
                                                {
                                                    {
                                                        memmove(((uint8_t *)&F.l35), (((uint8_t *)t251) + (uintptr_t)t253 * 40), 40);
                                                        void * t254 = (void *)((uint8_t *)&F.l32);
                                                        gm_b16_8 t255 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                                                        gm_b0_1 t256 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t254, t255);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb27;
                                                    }
gm_lb28:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 262, 21);
                                                }
gm_lb27:;
                                            }
gm_lb26:;
                                            uint64_t t257 = gm_l34;
                                            uint64_t t258 = (uint64_t)((uint64_t)t257 + (uint64_t)((uint64_t)1ULL));
                                            gm_l34 = t258;
                                        }
                                    }
gm_lb24:;
                                    gm_b16_8 t259 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                    gm_b16_8 t260 = GM_LD(gm_b16_8, ((uint8_t *)&t259));
                                    void * t261 = (void *)((uint8_t *)&F.l8);
                                    gm_b16_8 t262 = gm_f_unique_view_members_3bvsjcm_sso7d0d((void *)NULL, cx, NULL, t260, t261);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l36 = t262;
                                    gm_b16_8 t263 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                                    gm_b16_8 t264 = GM_LD(gm_b16_8, ((uint8_t *)&t263));
                                    gm_l37 = t264;
                                    gm_l38 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t265 = gm_l38;
                                            uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                            uint8_t t267 = (t265 < t266);
                                            if (!t267) {
                                                goto gm_lb29;
                                            }
                                            {
                                                {
                                                    uint64_t t268 = gm_l38;
                                                    void * t269 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                    uint64_t t270 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                    uint64_t t271 = gm_l38;
                                                    gm_t0mglksrkfa5e t272 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t269) + (uintptr_t)t271 * 40));
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l77 + 0), t268);
                                                    GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l77 + 8), t272);
                                                }
                                                {
                                                    {
                                                        uint64_t t273 = GM_LD(uint64_t, ((uint8_t *)&gm_l77));
                                                        gm_l39 = t273;
                                                        memmove(((uint8_t *)&F.l40), (((uint8_t *)&gm_l77) + 8), 40);
                                                        void * t274 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                                        uint64_t t275 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                        uint64_t t276 = gm_l39;
                                                        if ((uintptr_t)t276 >= (uintptr_t)(t275)) gm_trap_index((uintptr_t)t276, t275, gm_srcs9q7ghsrcgv5, 265, 33);
                                                        uint8_t t277 = (uint8_t)(((((uint8_t *)t274) + (uintptr_t)t276 * 24))[16] != 0);
                                                        if (t277) {
                                                            gm_b16_8 t278 = GM_LD(gm_b16_8, (((uint8_t *)t274) + (uintptr_t)t276 * 24));
                                                            gm_l41 = t278;
                                                        } else {
                                                            uint64_t t279 = gm_l39;
                                                            gm_t4ce0jd3tdro4 t280;
                                                            GM_ST(uint64_t, ((uint8_t *)&t280 + 0), t279);
                                                            gm_b16_8 t281 = gm_f_format_tc7tn98_sso7d0d((void *)NULL, cx, NULL, t280);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t282 = GM_LD(gm_b16_8, ((uint8_t *)&t281));
                                                            gm_l41 = t282;
                                                        }
                                                        void * t283 = gm_l0;
                                                        void * t284 = (void *)((uint8_t *)&F.l7);
                                                        void * t285 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                        uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                        uint64_t t287 = gm_l39;
                                                        if ((uintptr_t)t287 >= (uintptr_t)(t286)) gm_trap_index((uintptr_t)t287, t286, gm_srcs9q7ghsrcgv5, 266, 50);
                                                        uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)t285) + (uintptr_t)t287 * 8));
                                                        gm_t88rcucg1b7uk t289 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l40) + 16));
                                                        gm_b16_8 t290 = gm_l41;
                                                        gm_b0_1 t291 = gm_f_push_member_eubf7s6_sso7d0d((void *)NULL, cx, NULL, t283, t284, t288, t289, t290);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb32;
                                                    }
gm_lb33:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 264, 21);
                                                }
gm_lb32:;
                                            }
gm_lb31:;
                                            uint64_t t292 = gm_l38;
                                            uint64_t t293 = (uint64_t)((uint64_t)t292 + (uint64_t)((uint64_t)1ULL));
                                            gm_l38 = t293;
                                        }
                                    }
gm_lb29:;
                                    goto gm_lb22;
                                }
gm_lb23:;
                            }
                            {
                                {
                                    uint8_t t294 = GM_LD(uint8_t, ((((uint8_t *)t243) + 24) + 0));
                                    uint8_t t295 = (uint8_t)(t294 == ((uint8_t)2ULL));
                                    if (!t295) {
                                        goto gm_lb34;
                                    }
                                    gm_b16_8 t296 = GM_LD(gm_b16_8, ((((uint8_t *)t243) + 24) + 8));
                                    gm_l42 = t296;
                                    {
                                        gm_trqfvmjtt4sij t297;
                                        gm_f_list_epvducg_sso7d0d((void *)&t297, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l43 = t297;
                                    }
                                    gm_b16_8 t298 = gm_l42;
                                    gm_l44 = t298;
                                    gm_l45 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t299 = gm_l45;
                                            uint64_t t300 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                                            uint8_t t301 = (t299 < t300);
                                            if (!t301) {
                                                goto gm_lb35;
                                            }
                                            {
                                                void * t302 = GM_LD(void *, ((uint8_t *)&gm_l44));
                                                uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                                                uint64_t t304 = gm_l45;
                                                {
                                                    {
                                                        memmove(((uint8_t *)&F.l46), (((uint8_t *)t302) + (uintptr_t)t304 * 40), 40);
                                                        void * t305 = (void *)((uint8_t *)&F.l43);
                                                        gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                        gm_b0_1 t307 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t305, t306);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb38;
                                                    }
gm_lb39:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 271, 21);
                                                }
gm_lb38:;
                                            }
gm_lb37:;
                                            uint64_t t308 = gm_l45;
                                            uint64_t t309 = (uint64_t)((uint64_t)t308 + (uint64_t)((uint64_t)1ULL));
                                            gm_l45 = t309;
                                        }
                                    }
gm_lb35:;
                                    gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
                                    gm_b16_8 t311 = GM_LD(gm_b16_8, ((uint8_t *)&t310));
                                    void * t312 = (void *)((uint8_t *)&F.l8);
                                    gm_b16_8 t313 = gm_f_unique_view_members_3bvsjcm_sso7d0d((void *)NULL, cx, NULL, t311, t312);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l47 = t313;
                                    {
                                        gm_trqfvmjtt4sij t314;
                                        gm_f_list_58nr42v_3_sso7d0d((void *)&t314, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l48 = t314;
                                    }
                                    gm_b16_8 t315 = gm_l42;
                                    gm_b16_8 t316 = GM_LD(gm_b16_8, ((uint8_t *)&t315));
                                    gm_l49 = t316;
                                    gm_l50 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t317 = gm_l50;
                                            uint64_t t318 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                                            uint8_t t319 = (t317 < t318);
                                            if (!t319) {
                                                goto gm_lb40;
                                            }
                                            {
                                                {
                                                    uint64_t t320 = gm_l50;
                                                    void * t321 = GM_LD(void *, ((uint8_t *)&gm_l49));
                                                    uint64_t t322 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                                                    uint64_t t323 = gm_l50;
                                                    gm_t0mglksrkfa5e t324 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t321) + (uintptr_t)t323 * 40));
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l78 + 0), t320);
                                                    GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l78 + 8), t324);
                                                }
                                                {
                                                    {
                                                        uint64_t t325 = GM_LD(uint64_t, ((uint8_t *)&gm_l78));
                                                        gm_l51 = t325;
                                                        {
                                                            memmove(((uint8_t *)&F.l52), (((uint8_t *)&gm_l78) + 8), 40);
                                                        }
                                                        {
                                                            void * t326 = (void *)((uint8_t *)&F.l48);
                                                            gm_t88rcucg1b7uk t327 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l52) + 16));
                                                            void * t328 = GM_LD(void *, ((uint8_t *)&gm_l47));
                                                            uint64_t t329 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                                            uint64_t t330 = gm_l51;
                                                            if ((uintptr_t)t330 >= (uintptr_t)(t329)) gm_trap_index((uintptr_t)t330, t329, gm_srcs9q7ghsrcgv5, 275, 55);
                                                            uint8_t t331 = (uint8_t)(((((uint8_t *)t328) + (uintptr_t)t330 * 24))[16] != 0);
                                                            if (t331) {
                                                                gm_b16_8 t332 = GM_LD(gm_b16_8, (((uint8_t *)t328) + (uintptr_t)t330 * 24));
                                                                gm_l79 = t332;
                                                            } else {
                                                                uint64_t t333 = gm_l51;
                                                                gm_t4ce0jd3tdro4 t334;
                                                                GM_ST(uint64_t, ((uint8_t *)&t334 + 0), t333);
                                                                gm_b16_8 t335 = gm_f_format_tc7tn98_sso7d0d((void *)NULL, cx, NULL, t334);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t336 = GM_LD(gm_b16_8, ((uint8_t *)&t335));
                                                                gm_l79 = t336;
                                                            }
                                                            gm_b16_8 t337 = gm_l79;
                                                            gm_tcmkompbl09il t338;
                                                            GM_ST(uint32_t, (uint8_t *)&t338 + 4, 0);
                                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t338 + 0), t327);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t338 + 8), t337);
                                                            gm_b0_1 t339 = gm_f_push_bpovr2k_3_sso7d0d((void *)NULL, cx, NULL, t326, &t338);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        goto gm_lb43;
                                                    }
gm_lb44:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 274, 21);
                                                }
gm_lb43:;
                                            }
gm_lb42:;
                                            uint64_t t340 = gm_l50;
                                            uint64_t t341 = (uint64_t)((uint64_t)t340 + (uint64_t)((uint64_t)1ULL));
                                            gm_l50 = t341;
                                        }
                                    }
gm_lb40:;
                                    void * t342 = gm_l0;
                                    void * t343 = (void *)((uint8_t *)&F.l7);
                                    gm_b16_8 t344 = GM_LD(gm_b16_8, ((uint8_t *)&F.l48));
                                    gm_b16_8 t345 = GM_LD(gm_b16_8, ((uint8_t *)&t344));
                                    gm_b0_1 t346 = gm_f_push_union_m2cqbk2_sso7d0d((void *)NULL, cx, NULL, t342, t343, ((uint64_t)0ULL), t345);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb22;
                                }
gm_lb34:;
                            }
                            {
                                {
                                    uint8_t t347 = GM_LD(uint8_t, ((((uint8_t *)t243) + 24) + 0));
                                    uint8_t t348 = (uint8_t)(t347 == ((uint8_t)1ULL));
                                    if (!t348) {
                                        goto gm_lb45;
                                    }
                                    gm_t88rcucg1b7uk t349 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t243) + 24) + 8));
                                    gm_l53 = t349;
                                    gm_b16_8 t350 = GM_LD(gm_b16_8, (((((uint8_t *)t243) + 24) + 8) + 8));
                                    gm_l54 = t350;
                                    void * t351 = gm_l0;
                                    gm_t88rcucg1b7uk t352 = gm_l1;
                                    gm_b16_8 t353 = gm_l4;
                                    gm_b16_8 t354 = gm_f_define_enum_v780plg_sso7d0d((void *)NULL, cx, NULL, t351, t352, t353);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l55 = t354;
                                    void * t355 = gm_l0;
                                    gm_t88rcucg1b7uk t356 = gm_l1;
                                    uint8_t t357 = gm_f_is_aggregate_buh1uic_sso7d0d((void *)NULL, cx, NULL, t355, t356);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t358 = (uint8_t)!t357;
                                    if (t358) {
                                        F.ret = GM_ZERO(gm_b0_1);
                                        goto gm_fret;
                                    }
                                    {
                                        void * t359 = (void *)((uint8_t *)&F.l7);
                                        void * t360 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t361 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t361)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t361, gm_srcs9q7ghsrcgv5, 282, 53);
                                        uint64_t t362 = GM_LD(uint64_t, (((uint8_t *)t360) + (uintptr_t)((uint64_t)0ULL) * 8));
                                        void * t363 = gm_l0;
                                        gm_t88rcucg1b7uk t364 = gm_l53;
                                        uint64_t t365 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t363, t364);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t366 = gm_l55;
                                        gm_tnpifv20irnph t367;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t367 + 0), t366);
                                        gm_b16_8 t368 = gm_f_format_7nu71mn_sso7d0d((void *)NULL, cx, NULL, t367);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t369 = GM_LD(gm_b16_8, ((uint8_t *)&t368));
                                        gm_tbccvikg6b96e t370;
                                        GM_ST(uint64_t, ((uint8_t *)&t370 + 0), t362);
                                        GM_ST(uint64_t, ((uint8_t *)&t370 + 8), t365);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t370 + 16), t369);
                                        gm_b0_1 t371 = gm_f_push_m7lva8q_sso7d0d((void *)NULL, cx, NULL, t359, &t370);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t372 = (void *)((uint8_t *)&F.l8);
                                    gm_b16_8 t373;
                                    GM_ST(void *, (uint8_t *)&t373, (void *)(gm_s420tm9ua7ggg));
                                    GM_ST(uintptr_t, (uint8_t *)&t373 + 8, (uintptr_t)(3));
                                    gm_b0_1 t374 = gm_f_put_5c6qgui_sso7d0d((void *)NULL, cx, NULL, t372, t373, ((uint8_t)1));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    {
                                        gm_trqfvmjtt4sij t375;
                                        gm_f_list_epvducg_sso7d0d((void *)&t375, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l56 = t375;
                                    }
                                    gm_b16_8 t376 = gm_l54;
                                    gm_l57 = t376;
                                    gm_l58 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t377 = gm_l58;
                                            uint64_t t378 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                                            uint8_t t379 = (t377 < t378);
                                            if (!t379) {
                                                goto gm_lb46;
                                            }
                                            {
                                                void * t380 = GM_LD(void *, ((uint8_t *)&gm_l57));
                                                uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                                                uint64_t t382 = gm_l58;
                                                {
                                                    {
                                                        memmove(((uint8_t *)&F.l59), (((uint8_t *)t380) + (uintptr_t)t382 * 72), 72);
                                                        void * t383 = (void *)((uint8_t *)&F.l56);
                                                        gm_b16_8 t384 = GM_LD(gm_b16_8, ((uint8_t *)&F.l59));
                                                        gm_b0_1 t385 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t383, t384);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb49;
                                                    }
gm_lb50:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 285, 21);
                                                }
gm_lb49:;
                                            }
gm_lb48:;
                                            uint64_t t386 = gm_l58;
                                            uint64_t t387 = (uint64_t)((uint64_t)t386 + (uint64_t)((uint64_t)1ULL));
                                            gm_l58 = t387;
                                        }
                                    }
gm_lb46:;
                                    gm_b16_8 t388 = GM_LD(gm_b16_8, ((uint8_t *)&F.l56));
                                    gm_b16_8 t389 = GM_LD(gm_b16_8, ((uint8_t *)&t388));
                                    void * t390 = (void *)((uint8_t *)&F.l8);
                                    gm_b16_8 t391 = gm_f_unique_view_members_3bvsjcm_sso7d0d((void *)NULL, cx, NULL, t389, t390);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l60 = t391;
                                    {
                                        gm_trqfvmjtt4sij t392;
                                        gm_f_list_58nr42v_3_sso7d0d((void *)&t392, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l61 = t392;
                                    }
                                    gm_b16_8 t393 = gm_l54;
                                    gm_b16_8 t394 = GM_LD(gm_b16_8, ((uint8_t *)&t393));
                                    gm_l62 = t394;
                                    gm_l63 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t395 = gm_l63;
                                            uint64_t t396 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                                            uint8_t t397 = (t395 < t396);
                                            if (!t397) {
                                                goto gm_lb51;
                                            }
                                            {
                                                {
                                                    uint64_t t398 = gm_l63;
                                                    void * t399 = GM_LD(void *, ((uint8_t *)&gm_l62));
                                                    uint64_t t400 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                                                    uint64_t t401 = gm_l63;
                                                    gm_tn8h8p6g79tcs t402 = GM_LD(gm_tn8h8p6g79tcs, (((uint8_t *)t399) + (uintptr_t)t401 * 72));
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l80 + 0), t398);
                                                    GM_ST(gm_tn8h8p6g79tcs, ((uint8_t *)&gm_l80 + 8), t402);
                                                }
                                                {
                                                    {
                                                        uint64_t t403 = GM_LD(uint64_t, ((uint8_t *)&gm_l80));
                                                        gm_l64 = t403;
                                                        {
                                                            memmove(((uint8_t *)&F.l65), (((uint8_t *)&gm_l80) + 8), 72);
                                                        }
                                                        uint8_t t404 = (uint8_t)(((((uint8_t *)&F.l65) + 16))[4] != 0);
                                                        if (t404) {
                                                            gm_t88rcucg1b7uk t405 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l65) + 16));
                                                            gm_l66 = t405;
                                                        } else {
                                                            goto gm_lb53;
                                                        }
                                                        {
                                                            void * t406 = (void *)((uint8_t *)&F.l61);
                                                            gm_t88rcucg1b7uk t407 = gm_l66;
                                                            void * t408 = GM_LD(void *, ((uint8_t *)&gm_l60));
                                                            uint64_t t409 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                                                            uint64_t t410 = gm_l64;
                                                            if ((uintptr_t)t410 >= (uintptr_t)(t409)) gm_trap_index((uintptr_t)t410, t409, gm_srcs9q7ghsrcgv5, 290, 52);
                                                            uint8_t t411 = (uint8_t)(((((uint8_t *)t408) + (uintptr_t)t410 * 24))[16] != 0);
                                                            if (t411) {
                                                                gm_b16_8 t412 = GM_LD(gm_b16_8, (((uint8_t *)t408) + (uintptr_t)t410 * 24));
                                                                gm_l81 = t412;
                                                            } else {
                                                                uint64_t t413 = gm_l64;
                                                                gm_t4ce0jd3tdro4 t414;
                                                                GM_ST(uint64_t, ((uint8_t *)&t414 + 0), t413);
                                                                gm_b16_8 t415 = gm_f_format_0bd7vot_sso7d0d((void *)NULL, cx, NULL, t414);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t416 = GM_LD(gm_b16_8, ((uint8_t *)&t415));
                                                                gm_l81 = t416;
                                                            }
                                                            gm_b16_8 t417 = gm_l81;
                                                            gm_tcmkompbl09il t418;
                                                            GM_ST(uint32_t, (uint8_t *)&t418 + 4, 0);
                                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t418 + 0), t407);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t418 + 8), t417);
                                                            gm_b0_1 t419 = gm_f_push_bpovr2k_3_sso7d0d((void *)NULL, cx, NULL, t406, &t418);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        goto gm_lb54;
                                                    }
gm_lb55:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 288, 21);
                                                }
gm_lb54:;
                                            }
gm_lb53:;
                                            uint64_t t420 = gm_l63;
                                            uint64_t t421 = (uint64_t)((uint64_t)t420 + (uint64_t)((uint64_t)1ULL));
                                            gm_l63 = t421;
                                        }
                                    }
gm_lb51:;
                                    void * t422 = gm_l0;
                                    void * t423 = (void *)((uint8_t *)&F.l7);
                                    void * t424 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                    uint64_t t425 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t425)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t425, gm_srcs9q7ghsrcgv5, 292, 45);
                                    uint64_t t426 = GM_LD(uint64_t, (((uint8_t *)t424) + (uintptr_t)((uint64_t)1ULL) * 8));
                                    gm_b16_8 t427 = GM_LD(gm_b16_8, ((uint8_t *)&F.l61));
                                    gm_b16_8 t428 = GM_LD(gm_b16_8, ((uint8_t *)&t427));
                                    gm_b0_1 t429 = gm_f_push_union_m2cqbk2_sso7d0d((void *)NULL, cx, NULL, t422, t423, t426, t428);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb22;
                                }
gm_lb45:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 259, 13);
                            }
                        }
gm_lb22:;
                    }
                    {
                        goto gm_lb1;
                    }
                }
gm_lb21:;
            }
            {
                {
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb56:;
                gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 230, 5);
            }
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t430;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t430, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l67 = t430;
        gm_l68 = ((uint64_t)0ULL);
        gm_b16_8 t431 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_l69 = t431;
        gm_l70 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t432 = gm_l70;
                uint64_t t433 = GM_LD(uint64_t, (((uint8_t *)&gm_l69) + 8));
                uint8_t t434 = (t432 < t433);
                if (!t434) {
                    goto gm_lb57;
                }
                {
                    void * t435 = GM_LD(void *, ((uint8_t *)&gm_l69));
                    uint64_t t436 = GM_LD(uint64_t, (((uint8_t *)&gm_l69) + 8));
                    uint64_t t437 = gm_l70;
                    {
                        {
                            memmove(((uint8_t *)&gm_l71), (((uint8_t *)t435) + (uintptr_t)t437 * 32), 32);
                            void * t438 = (void *)((uint8_t *)&F.l67);
                            uint64_t t439 = GM_LD(uint64_t, ((uint8_t *)&gm_l71));
                            uint64_t t440 = gm_l68;
                            uint64_t x443 = t439;
                            uint64_t r441 = (uint64_t)(x443 - t440); bool o442 = r441 > x443;
                            if (o442) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 301, 20);
                            uint64_t t444 = r441;
                            gm_b0_1 t445 = gm_f_pad_juftt9c_sso7d0d((void *)NULL, cx, NULL, t438, t444);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t446 = (void *)((uint8_t *)&F.l67);
                            gm_b16_8 t447 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l71) + 16));
                            gm_tnpifv20irnph t448;
                            GM_ST(gm_b16_8, ((uint8_t *)&t448 + 0), t447);
                            gm_b0_1 t449 = gm_f_write_dqbiqk0_sso7d0d((void *)NULL, cx, NULL, t446, t448);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t450 = GM_LD(uint64_t, ((uint8_t *)&gm_l71));
                            uint64_t t451 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                            uint64_t r452; bool o453 = __builtin_add_overflow(t450, t451, &r452);
                            if (o453) gm_trap("integer overflow in `+`", gm_srcs9q7ghsrcgv5, 303, 14);
                            uint64_t t454 = r452;
                            gm_l68 = t454;
                            goto gm_lb60;
                        }
gm_lb61:;
                        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 300, 5);
                    }
gm_lb60:;
                }
gm_lb59:;
                uint64_t t455 = gm_l70;
                uint64_t t456 = (uint64_t)((uint64_t)t455 + (uint64_t)((uint64_t)1ULL));
                gm_l70 = t456;
            }
        }
gm_lb57:;
        void * t457 = (void *)((uint8_t *)&F.l67);
        uint64_t t458 = gm_l5;
        uint64_t t459 = gm_l68;
        uint64_t x462 = t458;
        uint64_t r460 = (uint64_t)(x462 - t459); bool o461 = r460 > x462;
        if (o461) gm_trap("integer overflow in `-`", gm_srcs9q7ghsrcgv5, 305, 16);
        uint64_t t463 = r460;
        gm_b0_1 t464 = gm_f_pad_juftt9c_sso7d0d((void *)NULL, cx, NULL, t457, t463);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t465 = gm_l0;
        void * t466 = (void *)((((uint8_t *)t465) + 944) + 112);
        gm_b16_8 t467 = gm_l4;
        gm_b16_8 t468 = gm_f_packed_v79gj1r_sso7d0d((void *)NULL, cx, NULL, t467);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t469 = GM_LD(gm_b16_8, ((uint8_t *)&F.l67));
        gm_t6j6smj7qoctu t470;
        GM_ST(gm_b16_8, ((uint8_t *)&t470 + 0), t468);
        GM_ST(gm_b16_8, ((uint8_t *)&t470 + 16), t469);
        gm_b0_1 t471 = gm_f_write_ue93873_sso7d0d((void *)NULL, cx, NULL, t466, &t470);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t472 = gm_l0;
        gm_b16_8 t473 = gm_l4;
        uint64_t t474 = gm_l5;
        gm_b0_1 t475 = gm_f_static_assert_15uo2jf_sso7d0d((void *)NULL, cx, NULL, t472, t473, t474);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) void gm_f_enum_info_61n2nkp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_enum_info_61n2nkp F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    void * gm_l2; /* def */
    gm_t88rcucg1b7uk gm_l3; /* tag */
    uint64_t gm_l4; /* size */
    uint64_t gm_l5; /* n */
    uint8_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* <tmp> */
    uint8_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l9; /* base */
    GM_STACK_CHECK(&F, 654u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t4ml5v7ugcjrt gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    gm_t4ml5v7ugcjrt gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    gm_th2lqbo77pvsc gm_l20;
    {
        {
            {
                void * t12 = gm_l0;
                gm_t88rcucg1b7uk t13 = gm_l1;
                gm_f_kind_ghvav22((void *)&gm_l11, t12, GM_CONV(gm_csguankko4lmhd, t13));
            }
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)17ULL));
            if (!t15) {
                goto gm_lb2;
            }
            void * t16 = gm_l0;
            gm_t88rcucg1b7uk t17 = gm_l1;
            void * t18 = gm_f_adt_of_gej99vn(t16, GM_CONV(gm_csguankko4lmhd, t17));
            gm_l2 = t18;
            {
                {
                    void * t19 = gm_l2;
                    uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t19) + 24) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)1ULL));
                    if (!t21) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t19) + 24) + 8));
                    gm_l3 = t22;
                    void * t23 = gm_l0;
                    gm_t88rcucg1b7uk t24 = gm_l3;
                    uint64_t t25 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t23, t24);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l4 = t25;
                    uint64_t t26 = gm_l4;
                    uint8_t t27 = (t26 > ((uint64_t)4ULL));
                    if (t27) {
                        memset(&(*(gm_t4ml5v7ugcjrt *)gm_out), 0, sizeof (*(gm_t4ml5v7ugcjrt *)gm_out));
                        goto gm_fdone;
                    }
                    gm_l5 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t28 = gm_l5;
                            void * t29 = gm_l2;
                            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 8));
                            uint8_t t31 = (t28 < t30);
                            if (!t31) {
                                goto gm_lb5;
                            }
                            void * t32 = gm_l2;
                            void * t33 = GM_LD(void *, ((uint8_t *)t32));
                            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)t32) + 8));
                            uint64_t t35 = gm_l5;
                            if ((uintptr_t)t35 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t35, t34, gm_srcs9q7ghsrcgv5, 358, 33);
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
                            gm_l6 = t36;
                            uint8_t t37 = gm_l6;
                            uint8_t t38 = (((uint8_t)97ULL) <= t37);
                            if (t38) {
                                uint8_t t39 = gm_l6;
                                uint8_t t40 = (t39 <= ((uint8_t)122ULL));
                                gm_l16 = t40;
                            } else {
                                gm_l16 = ((uint8_t)0);
                            }
                            uint8_t t41 = gm_l16;
                            if (t41) {
                                gm_l15 = ((uint8_t)1);
                            } else {
                                void * t42 = gm_l2;
                                void * t43 = GM_LD(void *, ((uint8_t *)t42));
                                uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)t42) + 8));
                                uint64_t t45 = gm_l5;
                                if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_srcs9q7ghsrcgv5, 358, 61);
                                uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)t43) + (uintptr_t)t45 * 1));
                                gm_l7 = t46;
                                uint8_t t47 = gm_l7;
                                uint8_t t48 = (((uint8_t)65ULL) <= t47);
                                if (t48) {
                                    uint8_t t49 = gm_l7;
                                    uint8_t t50 = (t49 <= ((uint8_t)90ULL));
                                    gm_l17 = t50;
                                } else {
                                    gm_l17 = ((uint8_t)0);
                                }
                                uint8_t t51 = gm_l17;
                                gm_l15 = t51;
                            }
                            uint8_t t52 = gm_l15;
                            if (t52) {
                                gm_l14 = ((uint8_t)1);
                            } else {
                                void * t53 = gm_l2;
                                void * t54 = GM_LD(void *, ((uint8_t *)t53));
                                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)t53) + 8));
                                uint64_t t56 = gm_l5;
                                if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_srcs9q7ghsrcgv5, 358, 89);
                                uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)t54) + (uintptr_t)t56 * 1));
                                gm_l8 = t57;
                                uint8_t t58 = gm_l8;
                                uint8_t t59 = (((uint8_t)48ULL) <= t58);
                                if (t59) {
                                    uint8_t t60 = gm_l8;
                                    uint8_t t61 = (t60 <= ((uint8_t)57ULL));
                                    gm_l18 = t61;
                                } else {
                                    gm_l18 = ((uint8_t)0);
                                }
                                uint8_t t62 = gm_l18;
                                gm_l14 = t62;
                            }
                            uint8_t t63 = gm_l14;
                            if (t63) {
                                gm_l13 = ((uint8_t)1);
                            } else {
                                void * t64 = gm_l2;
                                void * t65 = GM_LD(void *, ((uint8_t *)t64));
                                uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)t64) + 8));
                                uint64_t t67 = gm_l5;
                                if ((uintptr_t)t67 >= (uintptr_t)(t66)) gm_trap_index((uintptr_t)t67, t66, gm_srcs9q7ghsrcgv5, 358, 117);
                                uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)t65) + (uintptr_t)t67 * 1));
                                uint8_t t69 = ((t68 == ((uint8_t)95ULL)));
                                gm_l13 = t69;
                            }
                            uint8_t t70 = gm_l13;
                            if (!t70) {
                                goto gm_lb5;
                            }
                            {
                                uint64_t t71 = gm_l5;
                                uint64_t r72; bool o73 = __builtin_add_overflow(t71, ((uint64_t)1ULL), &r72);
                                if (o73) gm_trap("integer overflow in `+`", gm_srcs9q7ghsrcgv5, 358, 139);
                                uint64_t t74 = r72;
                                gm_l5 = t74;
                            }
gm_lb7:;
                        }
                    }
gm_lb5:;
                    void * t75 = gm_l2;
                    void * t76 = GM_LD(void *, ((uint8_t *)t75));
                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)t75) + 8));
                    uint64_t t78 = gm_l5;
                    uint64_t t79 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t80 = (uintptr_t)t78;
                    if (t79 > t80 || t80 > (uintptr_t)t77) gm_trap_slice(t79, t80, t77, gm_srcs9q7ghsrcgv5, 359, 13);
                    uint64_t t81 = ((uintptr_t)t78) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t82;
                    GM_ST(void *, (uint8_t *)&t82, (void *)(((uint8_t *)t76 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(t81));
                    gm_l9 = t82;
                    {
                        gm_b16_8 t83 = gm_l9;
                        gm_f_member_name_mj2bvs3((void *)&gm_l20, (void *)NULL, cx, NULL, t83);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
                            if (t84) {
                                goto gm_lb9;
                            }
                            gm_l19 = ((uint8_t)1);
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            gm_l19 = ((uint8_t)0);
                            goto gm_lb8;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 360, 8);
                    }
gm_lb8:;
                    uint8_t t85 = gm_l19;
                    if (t85) {
                        memset(&(*(gm_t4ml5v7ugcjrt *)gm_out), 0, sizeof (*(gm_t4ml5v7ugcjrt *)gm_out));
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t86 = gm_l9;
                        uint64_t t87 = gm_l4;
                        void * t88 = gm_l0;
                        gm_t88rcucg1b7uk t89 = gm_l3;
                        uint8_t t90 = gm_f_is_signed_integer_ige9b74(t88, GM_CONV(gm_csguankko4lmhd, t89));
                        gm_th5c3ge61oapm t91;
                        GM_ST(uint8_t, (uint8_t *)&t91 + 25, 0);
                        GM_ST(uint16_t, (uint8_t *)&t91 + 26, 0);
                        GM_ST(uint32_t, (uint8_t *)&t91 + 28, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t91 + 0), t86);
                        GM_ST(uint64_t, ((uint8_t *)&t91 + 16), t87);
                        GM_ST(uint8_t, ((uint8_t *)&t91 + 24), t90);
                        GM_ST(uint8_t, (uint8_t *)&gm_l12 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l12 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l12 + 36, 0);
                        GM_ST(gm_th5c3ge61oapm, ((uint8_t *)&gm_l12), t91);
                        ((uint8_t *)&gm_l12)[32] = 1;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                memset(&(*(gm_t4ml5v7ugcjrt *)gm_out), 0, sizeof (*(gm_t4ml5v7ugcjrt *)gm_out));
                goto gm_fdone;
                gm_l12 = GM_ZERO(gm_t4ml5v7ugcjrt);
            }
gm_lb3:;
            {
                memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l12), 40);
            }
            goto gm_lb1;
        }
gm_lb2:;
        memset(&(*(gm_t4ml5v7ugcjrt *)gm_out), 0, sizeof (*(gm_t4ml5v7ugcjrt *)gm_out));
        goto gm_fdone;
        gm_l10 = GM_ZERO(gm_t4ml5v7ugcjrt);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l10), 40);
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
__attribute__((aligned(4))) void gm_f_enum_info_61n2nkp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_enum_info_61n2nkp F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    void * gm_l2; /* def */
    gm_t88rcucg1b7uk gm_l3; /* tag */
    uint64_t gm_l4; /* size */
    uint64_t gm_l5; /* n */
    uint8_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* <tmp> */
    uint8_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l9; /* base */
    GM_STACK_CHECK(&F, 654u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t4ml5v7ugcjrt gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    gm_t4ml5v7ugcjrt gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    gm_th2lqbo77pvsc gm_l20;
    {
        {
            {
                void * t12 = gm_l0;
                gm_t88rcucg1b7uk t13 = gm_l1;
                gm_f_kind_ghvav22((void *)&gm_l11, t12, GM_CONV(gm_csguankko4lmhd, t13));
            }
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)17ULL));
            if (!t15) {
                goto gm_lb2;
            }
            void * t16 = gm_l0;
            gm_t88rcucg1b7uk t17 = gm_l1;
            void * t18 = gm_f_adt_of_gej99vn(t16, GM_CONV(gm_csguankko4lmhd, t17));
            gm_l2 = t18;
            {
                {
                    void * t19 = gm_l2;
                    uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t19) + 24) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)1ULL));
                    if (!t21) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t19) + 24) + 8));
                    gm_l3 = t22;
                    void * t23 = gm_l0;
                    gm_t88rcucg1b7uk t24 = gm_l3;
                    uint64_t t25 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t23, t24);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l4 = t25;
                    uint64_t t26 = gm_l4;
                    uint8_t t27 = (t26 > ((uint64_t)4ULL));
                    if (t27) {
                        memset(&(*(gm_t4ml5v7ugcjrt *)gm_out), 0, sizeof (*(gm_t4ml5v7ugcjrt *)gm_out));
                        goto gm_fdone;
                    }
                    gm_l5 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t28 = gm_l5;
                            void * t29 = gm_l2;
                            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 8));
                            uint8_t t31 = (t28 < t30);
                            if (!t31) {
                                goto gm_lb5;
                            }
                            void * t32 = gm_l2;
                            void * t33 = GM_LD(void *, ((uint8_t *)t32));
                            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)t32) + 8));
                            uint64_t t35 = gm_l5;
                            if ((uintptr_t)t35 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t35, t34, gm_srcs9q7ghsrcgv5, 358, 33);
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
                            gm_l6 = t36;
                            uint8_t t37 = gm_l6;
                            uint8_t t38 = (((uint8_t)97ULL) <= t37);
                            if (t38) {
                                uint8_t t39 = gm_l6;
                                uint8_t t40 = (t39 <= ((uint8_t)122ULL));
                                gm_l16 = t40;
                            } else {
                                gm_l16 = ((uint8_t)0);
                            }
                            uint8_t t41 = gm_l16;
                            if (t41) {
                                gm_l15 = ((uint8_t)1);
                            } else {
                                void * t42 = gm_l2;
                                void * t43 = GM_LD(void *, ((uint8_t *)t42));
                                uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)t42) + 8));
                                uint64_t t45 = gm_l5;
                                if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_srcs9q7ghsrcgv5, 358, 61);
                                uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)t43) + (uintptr_t)t45 * 1));
                                gm_l7 = t46;
                                uint8_t t47 = gm_l7;
                                uint8_t t48 = (((uint8_t)65ULL) <= t47);
                                if (t48) {
                                    uint8_t t49 = gm_l7;
                                    uint8_t t50 = (t49 <= ((uint8_t)90ULL));
                                    gm_l17 = t50;
                                } else {
                                    gm_l17 = ((uint8_t)0);
                                }
                                uint8_t t51 = gm_l17;
                                gm_l15 = t51;
                            }
                            uint8_t t52 = gm_l15;
                            if (t52) {
                                gm_l14 = ((uint8_t)1);
                            } else {
                                void * t53 = gm_l2;
                                void * t54 = GM_LD(void *, ((uint8_t *)t53));
                                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)t53) + 8));
                                uint64_t t56 = gm_l5;
                                if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_srcs9q7ghsrcgv5, 358, 89);
                                uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)t54) + (uintptr_t)t56 * 1));
                                gm_l8 = t57;
                                uint8_t t58 = gm_l8;
                                uint8_t t59 = (((uint8_t)48ULL) <= t58);
                                if (t59) {
                                    uint8_t t60 = gm_l8;
                                    uint8_t t61 = (t60 <= ((uint8_t)57ULL));
                                    gm_l18 = t61;
                                } else {
                                    gm_l18 = ((uint8_t)0);
                                }
                                uint8_t t62 = gm_l18;
                                gm_l14 = t62;
                            }
                            uint8_t t63 = gm_l14;
                            if (t63) {
                                gm_l13 = ((uint8_t)1);
                            } else {
                                void * t64 = gm_l2;
                                void * t65 = GM_LD(void *, ((uint8_t *)t64));
                                uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)t64) + 8));
                                uint64_t t67 = gm_l5;
                                if ((uintptr_t)t67 >= (uintptr_t)(t66)) gm_trap_index((uintptr_t)t67, t66, gm_srcs9q7ghsrcgv5, 358, 117);
                                uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)t65) + (uintptr_t)t67 * 1));
                                uint8_t t69 = ((t68 == ((uint8_t)95ULL)));
                                gm_l13 = t69;
                            }
                            uint8_t t70 = gm_l13;
                            if (!t70) {
                                goto gm_lb5;
                            }
                            {
                                uint64_t t71 = gm_l5;
                                uint64_t r72; bool o73 = __builtin_add_overflow(t71, ((uint64_t)1ULL), &r72);
                                if (o73) gm_trap("integer overflow in `+`", gm_srcs9q7ghsrcgv5, 358, 139);
                                uint64_t t74 = r72;
                                gm_l5 = t74;
                            }
gm_lb7:;
                        }
                    }
gm_lb5:;
                    void * t75 = gm_l2;
                    void * t76 = GM_LD(void *, ((uint8_t *)t75));
                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)t75) + 8));
                    uint64_t t78 = gm_l5;
                    uint64_t t79 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t80 = (uintptr_t)t78;
                    if (t79 > t80 || t80 > (uintptr_t)t77) gm_trap_slice(t79, t80, t77, gm_srcs9q7ghsrcgv5, 359, 13);
                    uint64_t t81 = ((uintptr_t)t78) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t82;
                    GM_ST(void *, (uint8_t *)&t82, (void *)(((uint8_t *)t76 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(t81));
                    gm_l9 = t82;
                    {
                        gm_b16_8 t83 = gm_l9;
                        gm_f_member_name_mj2bvs3_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t83);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
                            if (t84) {
                                goto gm_lb9;
                            }
                            gm_l19 = ((uint8_t)1);
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            gm_l19 = ((uint8_t)0);
                            goto gm_lb8;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 360, 8);
                    }
gm_lb8:;
                    uint8_t t85 = gm_l19;
                    if (t85) {
                        memset(&(*(gm_t4ml5v7ugcjrt *)gm_out), 0, sizeof (*(gm_t4ml5v7ugcjrt *)gm_out));
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t86 = gm_l9;
                        uint64_t t87 = gm_l4;
                        void * t88 = gm_l0;
                        gm_t88rcucg1b7uk t89 = gm_l3;
                        uint8_t t90 = gm_f_is_signed_integer_ige9b74(t88, GM_CONV(gm_csguankko4lmhd, t89));
                        gm_th5c3ge61oapm t91;
                        GM_ST(uint8_t, (uint8_t *)&t91 + 25, 0);
                        GM_ST(uint16_t, (uint8_t *)&t91 + 26, 0);
                        GM_ST(uint32_t, (uint8_t *)&t91 + 28, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t91 + 0), t86);
                        GM_ST(uint64_t, ((uint8_t *)&t91 + 16), t87);
                        GM_ST(uint8_t, ((uint8_t *)&t91 + 24), t90);
                        GM_ST(uint8_t, (uint8_t *)&gm_l12 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l12 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l12 + 36, 0);
                        GM_ST(gm_th5c3ge61oapm, ((uint8_t *)&gm_l12), t91);
                        ((uint8_t *)&gm_l12)[32] = 1;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                memset(&(*(gm_t4ml5v7ugcjrt *)gm_out), 0, sizeof (*(gm_t4ml5v7ugcjrt *)gm_out));
                goto gm_fdone;
                gm_l12 = GM_ZERO(gm_t4ml5v7ugcjrt);
            }
gm_lb3:;
            {
                memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l12), 40);
            }
            goto gm_lb1;
        }
gm_lb2:;
        memset(&(*(gm_t4ml5v7ugcjrt *)gm_out), 0, sizeof (*(gm_t4ml5v7ugcjrt *)gm_out));
        goto gm_fdone;
        gm_l10 = GM_ZERO(gm_t4ml5v7ugcjrt);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l10), 40);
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
__attribute__((aligned(4))) uint8_t gm_f_is_aggregate_buh1uic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_is_aggregate_buh1uic F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l3; /* variants */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t88rcucg1b7uk gm_l7; /* p */
    GM_STACK_CHECK(&F, 346u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    void * t25 = gm_l0;
    gm_t88rcucg1b7uk t26 = gm_l1;
    gm_f_kind_ghvav22((void *)&gm_l9, t25, GM_CONV(gm_csguankko4lmhd, t26));
    {
        {
            {
                {
                    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)12ULL));
                    if (!t28) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)10ULL));
                    if (!t30) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)14ULL));
                    if (!t32) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l8 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)13ULL));
            if (!t34) {
                goto gm_lb7;
            }
            {
                void * t35 = gm_l0;
                gm_t88rcucg1b7uk t36 = gm_l1;
                gm_t5v8n6qrn4rh4 t37;
                gm_f_repr_53quqki((void *)&t37, (void *)NULL, cx, NULL, t35, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&t37) + 0));
                uint8_t t39 = (uint8_t)(!(t38 == ((uint8_t)3ULL)));
                gm_t5v8n6qrn4rh4 t40;
                GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t40 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t40 + 16, 0);
                GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)3ULL));
                gm_l8 = t39;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)17ULL));
            if (!t42) {
                goto gm_lb8;
            }
            void * t43 = gm_l0;
            gm_t88rcucg1b7uk t44 = gm_l1;
            void * t45 = gm_f_adt_of_gej99vn(t43, GM_CONV(gm_csguankko4lmhd, t44));
            {
                {
                    uint8_t t46 = GM_LD(uint8_t, ((((uint8_t *)t45) + 24) + 0));
                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)0ULL));
                    if (!t47) {
                        goto gm_lb10;
                    }
                    memmove(((uint8_t *)&F.l2), ((((uint8_t *)t45) + 24) + 8), 48);
                    {
                        {
                            uint8_t t48 = (uint8_t)(((((uint8_t *)&F.l2) + 40))[4] != 0);
                            if (t48) {
                                goto gm_lb12;
                            }
                            gm_l11 = ((uint8_t)1);
                            goto gm_lb11;
                        }
gm_lb12:;
                        {
                            gm_l11 = ((uint8_t)0);
                            goto gm_lb11;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 142, 29);
                    }
gm_lb11:;
                    uint8_t t49 = gm_l11;
                    gm_l10 = t49;
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t45) + 24) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)2ULL));
                    if (!t51) {
                        goto gm_lb14;
                    }
                    gm_l10 = ((uint8_t)1);
                    goto gm_lb9;
                }
gm_lb14:;
                {
                    uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t45) + 24) + 0));
                    uint8_t t53 = (uint8_t)(t52 == ((uint8_t)1ULL));
                    if (!t53) {
                        goto gm_lb15;
                    }
                    gm_b16_8 t54 = GM_LD(gm_b16_8, (((((uint8_t *)t45) + 24) + 8) + 8));
                    gm_l3 = t54;
                    gm_b16_8 t55 = gm_l3;
                    gm_l4 = t55;
                    gm_l5 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t56 = gm_l5;
                            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint8_t t58 = (t56 < t57);
                            if (!t58) {
                                goto gm_lb16;
                            }
                            {
                                void * t59 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t61 = gm_l5;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t59) + (uintptr_t)t61 * 72), 72);
                                        {
                                            {
                                                uint8_t t62 = (uint8_t)(((((uint8_t *)&F.l6) + 16))[4] != 0);
                                                if (!t62) {
                                                    goto gm_lb22;
                                                }
                                                gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 16));
                                                gm_l7 = t63;
                                                void * t64 = gm_l0;
                                                gm_t88rcucg1b7uk t65 = gm_l7;
                                                uint64_t t66 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t64, t65);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t67 = (t66 > ((uint64_t)0ULL));
                                                if (t67) {
                                                    F.ret = ((uint8_t)1);
                                                    goto gm_fret;
                                                }
                                                goto gm_lb21;
                                            }
gm_lb22:;
                                        }
gm_lb21:;
                                        goto gm_lb19;
                                    }
gm_lb20:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 145, 17);
                                }
gm_lb19:;
                            }
gm_lb18:;
                            uint64_t t68 = gm_l5;
                            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
                            gm_l5 = t69;
                        }
                    }
gm_lb16:;
                    gm_l10 = ((uint8_t)0);
                    goto gm_lb9;
                }
gm_lb15:;
                gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 141, 9);
            }
gm_lb9:;
            uint8_t t70 = gm_l10;
            gm_l8 = t70;
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_l8 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb23:;
        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 136, 63);
    }
gm_lb1:;
    uint8_t t71 = gm_l8;
    F.ret = t71;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_is_aggregate_buh1uic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_is_aggregate_buh1uic F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l3; /* variants */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t88rcucg1b7uk gm_l7; /* p */
    GM_STACK_CHECK(&F, 346u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    void * t25 = gm_l0;
    gm_t88rcucg1b7uk t26 = gm_l1;
    gm_f_kind_ghvav22((void *)&gm_l9, t25, GM_CONV(gm_csguankko4lmhd, t26));
    {
        {
            {
                {
                    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)12ULL));
                    if (!t28) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)10ULL));
                    if (!t30) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)14ULL));
                    if (!t32) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l8 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)13ULL));
            if (!t34) {
                goto gm_lb7;
            }
            {
                void * t35 = gm_l0;
                gm_t88rcucg1b7uk t36 = gm_l1;
                gm_t5v8n6qrn4rh4 t37;
                gm_f_repr_53quqki_sso7d0d((void *)&t37, (void *)NULL, cx, NULL, t35, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&t37) + 0));
                uint8_t t39 = (uint8_t)(!(t38 == ((uint8_t)3ULL)));
                gm_t5v8n6qrn4rh4 t40;
                GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t40 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t40 + 16, 0);
                GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)3ULL));
                gm_l8 = t39;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)17ULL));
            if (!t42) {
                goto gm_lb8;
            }
            void * t43 = gm_l0;
            gm_t88rcucg1b7uk t44 = gm_l1;
            void * t45 = gm_f_adt_of_gej99vn(t43, GM_CONV(gm_csguankko4lmhd, t44));
            {
                {
                    uint8_t t46 = GM_LD(uint8_t, ((((uint8_t *)t45) + 24) + 0));
                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)0ULL));
                    if (!t47) {
                        goto gm_lb10;
                    }
                    memmove(((uint8_t *)&F.l2), ((((uint8_t *)t45) + 24) + 8), 48);
                    {
                        {
                            uint8_t t48 = (uint8_t)(((((uint8_t *)&F.l2) + 40))[4] != 0);
                            if (t48) {
                                goto gm_lb12;
                            }
                            gm_l11 = ((uint8_t)1);
                            goto gm_lb11;
                        }
gm_lb12:;
                        {
                            gm_l11 = ((uint8_t)0);
                            goto gm_lb11;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 142, 29);
                    }
gm_lb11:;
                    uint8_t t49 = gm_l11;
                    gm_l10 = t49;
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t45) + 24) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)2ULL));
                    if (!t51) {
                        goto gm_lb14;
                    }
                    gm_l10 = ((uint8_t)1);
                    goto gm_lb9;
                }
gm_lb14:;
                {
                    uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t45) + 24) + 0));
                    uint8_t t53 = (uint8_t)(t52 == ((uint8_t)1ULL));
                    if (!t53) {
                        goto gm_lb15;
                    }
                    gm_b16_8 t54 = GM_LD(gm_b16_8, (((((uint8_t *)t45) + 24) + 8) + 8));
                    gm_l3 = t54;
                    gm_b16_8 t55 = gm_l3;
                    gm_l4 = t55;
                    gm_l5 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t56 = gm_l5;
                            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint8_t t58 = (t56 < t57);
                            if (!t58) {
                                goto gm_lb16;
                            }
                            {
                                void * t59 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t61 = gm_l5;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t59) + (uintptr_t)t61 * 72), 72);
                                        {
                                            {
                                                uint8_t t62 = (uint8_t)(((((uint8_t *)&F.l6) + 16))[4] != 0);
                                                if (!t62) {
                                                    goto gm_lb22;
                                                }
                                                gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 16));
                                                gm_l7 = t63;
                                                void * t64 = gm_l0;
                                                gm_t88rcucg1b7uk t65 = gm_l7;
                                                uint64_t t66 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t64, t65);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t67 = (t66 > ((uint64_t)0ULL));
                                                if (t67) {
                                                    F.ret = ((uint8_t)1);
                                                    goto gm_fret;
                                                }
                                                goto gm_lb21;
                                            }
gm_lb22:;
                                        }
gm_lb21:;
                                        goto gm_lb19;
                                    }
gm_lb20:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 145, 17);
                                }
gm_lb19:;
                            }
gm_lb18:;
                            uint64_t t68 = gm_l5;
                            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
                            gm_l5 = t69;
                        }
                    }
gm_lb16:;
                    gm_l10 = ((uint8_t)0);
                    goto gm_lb9;
                }
gm_lb15:;
                gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 141, 9);
            }
gm_lb9:;
            uint8_t t70 = gm_l10;
            gm_l8 = t70;
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_l8 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb23:;
        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 136, 63);
    }
gm_lb1:;
    uint8_t t71 = gm_l8;
    F.ret = t71;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_packed_v79gj1r(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_packed_v79gj1r F;
    gm_b16_8 gm_l0; /* cty */
    gm_t6j6smj7qoctu gm_l1; /* sp */
    GM_STACK_CHECK(&F, 313u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_ttu09lij36f8c gm_l2;
    {
        {
            {
                gm_b16_8 t4 = gm_l0;
                gm_b16_8 t5;
                GM_ST(void *, (uint8_t *)&t5, (void *)(gm_s3p0rbs9hc3lg));
                GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(1));
                gm_f_split_once_mqcu1ce((void *)&gm_l2, t4, t5);
            }
            uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l2))[32] != 0);
            if (!t6) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l1), ((uint8_t *)&gm_l2), 32);
            }
            {
                gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
                gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l1) + 16));
                gm_t6j6smj7qoctu t9;
                GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t7);
                GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
                gm_b16_8 t10 = gm_f_format_v301q4v((void *)NULL, cx, NULL, &t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
                F.ret = t11;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t12 = gm_l0;
    gm_tnpifv20irnph t13;
    GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
    gm_b16_8 t14 = gm_f_format_ivs3cj0((void *)NULL, cx, NULL, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
    F.ret = t15;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_packed_v79gj1r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_packed_v79gj1r F;
    gm_b16_8 gm_l0; /* cty */
    gm_t6j6smj7qoctu gm_l1; /* sp */
    GM_STACK_CHECK(&F, 313u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_ttu09lij36f8c gm_l2;
    {
        {
            {
                gm_b16_8 t4 = gm_l0;
                gm_b16_8 t5;
                GM_ST(void *, (uint8_t *)&t5, (void *)(gm_s3p0rbs9hc3lg));
                GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(1));
                gm_f_split_once_mqcu1ce((void *)&gm_l2, t4, t5);
            }
            uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l2))[32] != 0);
            if (!t6) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l1), ((uint8_t *)&gm_l2), 32);
            }
            {
                gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
                gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l1) + 16));
                gm_t6j6smj7qoctu t9;
                GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t7);
                GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
                gm_b16_8 t10 = gm_f_format_v301q4v_sso7d0d((void *)NULL, cx, NULL, &t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
                F.ret = t11;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t12 = gm_l0;
    gm_tnpifv20irnph t13;
    GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
    gm_b16_8 t14 = gm_f_format_ivs3cj0_sso7d0d((void *)NULL, cx, NULL, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
    F.ret = t15;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_juftt9c(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_pad_juftt9c F;
    void * gm_l0; /* body */
    uint64_t gm_l1; /* bytes */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 194u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t12 = gm_l1;
    if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcs9q7ghsrcgv5, 433, 17);
    uint64_t t13 = (uint64_t)(t12 / ((uint64_t)8ULL));
    gm_l2 = t13;
    {
        for (;;) {
            uint64_t t14 = gm_l3;
            uint64_t t15 = gm_l2;
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t17 = gm_l0;
                        gm_b16_8 t18;
                        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sakkgen9m77d6));
                        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(15));
                        gm_b0_1 t19 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t17, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 433, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l3;
            uint64_t t21 = (uint64_t)((uint64_t)t20 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t21;
        }
    }
gm_lb1:;
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t22 = gm_l1;
    if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcs9q7ghsrcgv5, 434, 17);
    uint64_t t23 = (uint64_t)(t22 % ((uint64_t)8ULL));
    gm_l4 = t23;
    {
        for (;;) {
            uint64_t t24 = gm_l5;
            uint64_t t25 = gm_l4;
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb6;
            }
            {
                {
                    {
                        void * t27 = gm_l0;
                        gm_b16_8 t28;
                        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_sumv38t63phct));
                        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(13));
                        gm_b0_1 t29 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t27, t28);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 434, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t30 = gm_l5;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t31;
        }
    }
gm_lb6:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_juftt9c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_pad_juftt9c F;
    void * gm_l0; /* body */
    uint64_t gm_l1; /* bytes */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 194u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t12 = gm_l1;
    if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcs9q7ghsrcgv5, 433, 17);
    uint64_t t13 = (uint64_t)(t12 / ((uint64_t)8ULL));
    gm_l2 = t13;
    {
        for (;;) {
            uint64_t t14 = gm_l3;
            uint64_t t15 = gm_l2;
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t17 = gm_l0;
                        gm_b16_8 t18;
                        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sakkgen9m77d6));
                        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(15));
                        gm_b0_1 t19 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t17, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 433, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l3;
            uint64_t t21 = (uint64_t)((uint64_t)t20 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t21;
        }
    }
gm_lb1:;
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t22 = gm_l1;
    if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcs9q7ghsrcgv5, 434, 17);
    uint64_t t23 = (uint64_t)(t22 % ((uint64_t)8ULL));
    gm_l4 = t23;
    {
        for (;;) {
            uint64_t t24 = gm_l5;
            uint64_t t25 = gm_l4;
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb6;
            }
            {
                {
                    {
                        void * t27 = gm_l0;
                        gm_b16_8 t28;
                        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_sumv38t63phct));
                        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(13));
                        gm_b0_1 t29 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t27, t28);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 434, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t30 = gm_l5;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t31;
        }
    }
gm_lb6:;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_pointer_view_efkbf4q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_pointer_view_efkbf4q F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* pointee */
    gm_t88rcucg1b7uk gm_l3; /* elem */
    gm_t88rcucg1b7uk gm_l4; /* inner */
    gm_t88rcucg1b7uk gm_l5; /* target */
    GM_STACK_CHECK(&F, 274u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tlehlk3mrhb8h gm_l6;
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_f_kind_ghvav22((void *)&gm_l6, t7, GM_CONV(gm_csguankko4lmhd, t8));
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)8ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l6) + 8) + 4));
            gm_l2 = t11;
            gm_t88rcucg1b7uk t12 = gm_l2;
            gm_l5 = t12;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)9ULL));
            if (!t14) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l6) + 8) + 4));
            gm_l3 = t15;
            gm_t88rcucg1b7uk t16 = gm_l3;
            gm_l5 = t16;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)13ULL));
            if (!t18) {
                goto gm_lb4;
            }
            gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
            gm_l4 = t19;
            void * t20 = gm_l0;
            gm_t88rcucg1b7uk t21 = gm_l4;
            gm_b16_8 t22 = gm_f_pointer_view_efkbf4q((void *)NULL, cx, NULL, t20, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t22;
            goto gm_fret;
        }
gm_lb4:;
        {
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s44ek1gecbajs));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(6));
            F.ret = t23;
            goto gm_fret;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 190, 18);
    }
gm_lb1:;
    void * t24 = gm_l0;
    gm_t88rcucg1b7uk t25 = gm_l5;
    gm_b16_8 t26 = gm_f_target_view_ams6b9s((void *)NULL, cx, NULL, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t27;
    GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t26);
    gm_b16_8 t28 = gm_f_format_lfjb9aq((void *)NULL, cx, NULL, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
    F.ret = t29;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_pointer_view_efkbf4q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_pointer_view_efkbf4q F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* pointee */
    gm_t88rcucg1b7uk gm_l3; /* elem */
    gm_t88rcucg1b7uk gm_l4; /* inner */
    gm_t88rcucg1b7uk gm_l5; /* target */
    GM_STACK_CHECK(&F, 274u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tlehlk3mrhb8h gm_l6;
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_f_kind_ghvav22((void *)&gm_l6, t7, GM_CONV(gm_csguankko4lmhd, t8));
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)8ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l6) + 8) + 4));
            gm_l2 = t11;
            gm_t88rcucg1b7uk t12 = gm_l2;
            gm_l5 = t12;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)9ULL));
            if (!t14) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l6) + 8) + 4));
            gm_l3 = t15;
            gm_t88rcucg1b7uk t16 = gm_l3;
            gm_l5 = t16;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)13ULL));
            if (!t18) {
                goto gm_lb4;
            }
            gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
            gm_l4 = t19;
            void * t20 = gm_l0;
            gm_t88rcucg1b7uk t21 = gm_l4;
            gm_b16_8 t22 = gm_f_pointer_view_efkbf4q_sso7d0d((void *)NULL, cx, NULL, t20, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t22;
            goto gm_fret;
        }
gm_lb4:;
        {
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s44ek1gecbajs));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(6));
            F.ret = t23;
            goto gm_fret;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 190, 18);
    }
gm_lb1:;
    void * t24 = gm_l0;
    gm_t88rcucg1b7uk t25 = gm_l5;
    gm_b16_8 t26 = gm_f_target_view_ams6b9s_sso7d0d((void *)NULL, cx, NULL, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t27;
    GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t26);
    gm_b16_8 t28 = gm_f_format_lfjb9aq_sso7d0d((void *)NULL, cx, NULL, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
    F.ret = t29;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_member_eubf7s6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4) {
    struct gm_fr_push_member_eubf7s6 F;
    void * gm_l0; /* ty */
    void * gm_l1; /* members */
    uint64_t gm_l2; /* offset */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_b16_8 gm_l4; /* name */
    gm_t6j6smj7qoctu gm_l5; /* v */
    GM_STACK_CHECK(&F, 349u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_ttu09lij36f8c gm_l6;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l3;
        gm_f_view_qkqm3in((void *)&gm_l6, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l6))[32] != 0);
    if (t4) {
        memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l6), 32);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t5 = gm_l0;
    gm_b16_8 t6 = gm_l4;
    gm_b0_1 t7 = gm_f_add_member_name_j3i0eje((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t8 = gm_l1;
        uint64_t t9 = gm_l2;
        void * t10 = gm_l0;
        gm_t88rcucg1b7uk t11 = gm_l3;
        uint64_t t12 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_b16_8 t14 = gm_l4;
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 16));
        gm_tfeab279c16rr t16;
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t13);
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 16), t14);
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 32), t15);
        gm_b16_8 t17 = gm_f_format_hn5gv7p((void *)NULL, cx, NULL, &t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
        gm_tbccvikg6b96e t19;
        GM_ST(uint64_t, ((uint8_t *)&t19 + 0), t9);
        GM_ST(uint64_t, ((uint8_t *)&t19 + 8), t12);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 16), t18);
        gm_b0_1 t20 = gm_f_push_m7lva8q((void *)NULL, cx, NULL, t8, &t19);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_member_eubf7s6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4) {
    struct gm_fr_push_member_eubf7s6 F;
    void * gm_l0; /* ty */
    void * gm_l1; /* members */
    uint64_t gm_l2; /* offset */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_b16_8 gm_l4; /* name */
    gm_t6j6smj7qoctu gm_l5; /* v */
    GM_STACK_CHECK(&F, 349u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_ttu09lij36f8c gm_l6;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l3;
        gm_f_view_qkqm3in_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l6))[32] != 0);
    if (t4) {
        memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l6), 32);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t5 = gm_l0;
    gm_b16_8 t6 = gm_l4;
    gm_b0_1 t7 = gm_f_add_member_name_j3i0eje_sso7d0d((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t8 = gm_l1;
        uint64_t t9 = gm_l2;
        void * t10 = gm_l0;
        gm_t88rcucg1b7uk t11 = gm_l3;
        uint64_t t12 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_b16_8 t14 = gm_l4;
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 16));
        gm_tfeab279c16rr t16;
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t13);
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 16), t14);
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 32), t15);
        gm_b16_8 t17 = gm_f_format_hn5gv7p_sso7d0d((void *)NULL, cx, NULL, &t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
        gm_tbccvikg6b96e t19;
        GM_ST(uint64_t, ((uint8_t *)&t19 + 0), t9);
        GM_ST(uint64_t, ((uint8_t *)&t19 + 8), t12);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 16), t18);
        gm_b0_1 t20 = gm_f_push_m7lva8q_sso7d0d((void *)NULL, cx, NULL, t8, &t19);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_union_m2cqbk2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_b16_8 a3) {
    struct gm_fr_push_union_m2cqbk2 F;
    void * gm_l0; /* ty */
    void * gm_l1; /* members */
    uint64_t gm_l2; /* offset */
    gm_b16_8 gm_l3; /* arms */
    uint64_t gm_l5; /* size */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tcmkompbl09il gm_l8; /* arm */
    gm_t6j6smj7qoctu gm_l9; /* v */
    GM_STACK_CHECK(&F, 587u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_ttu09lij36f8c gm_l10;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l4 = t7;
    gm_l5 = ((uint64_t)0ULL);
    gm_b16_8 t8 = gm_l3;
    gm_l6 = t8;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l7;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t14 = gm_l7;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l8), (((uint8_t *)t12) + (uintptr_t)t14 * 24), 24);
                        }
                        {
                            void * t15 = gm_l0;
                            gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
                            gm_f_view_qkqm3in((void *)&gm_l10, (void *)NULL, cx, NULL, t15, t16);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l10))[32] != 0);
                        if (t17) {
                            memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l10), 32);
                        } else {
                            goto gm_lb3;
                        }
                        void * t18 = gm_l0;
                        gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                        gm_b0_1 t20 = gm_f_add_member_name_j3i0eje((void *)NULL, cx, NULL, t18, t19);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            void * t21 = (void *)((uint8_t *)&F.l4);
                            gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
                            gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                            gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 16));
                            gm_tfeab279c16rr t25;
                            GM_ST(gm_b16_8, ((uint8_t *)&t25 + 0), t22);
                            GM_ST(gm_b16_8, ((uint8_t *)&t25 + 16), t23);
                            GM_ST(gm_b16_8, ((uint8_t *)&t25 + 32), t24);
                            gm_b0_1 t26 = gm_f_write_vfiknt5((void *)NULL, cx, NULL, t21, &t25);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint64_t t27 = gm_l5;
                        void * t28 = gm_l0;
                        gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
                        uint64_t t30 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t28, t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t31 = (t27 > t30 ? t27 : t30);
                        gm_l5 = t31;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 327, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t32 = gm_l7;
            uint64_t t33 = (uint64_t)((uint64_t)t32 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t33;
        }
    }
gm_lb1:;
    uint64_t t34 = gm_l5;
    uint8_t t35 = (t34 > ((uint64_t)0ULL));
    if (t35) {
        void * t36 = gm_l1;
        uint64_t t37 = gm_l2;
        uint64_t t38 = gm_l5;
        gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_tnpifv20irnph t40;
        GM_ST(gm_b16_8, ((uint8_t *)&t40 + 0), t39);
        gm_b16_8 t41 = gm_f_format_phh9f1s((void *)NULL, cx, NULL, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
        gm_tbccvikg6b96e t43;
        GM_ST(uint64_t, ((uint8_t *)&t43 + 0), t37);
        GM_ST(uint64_t, ((uint8_t *)&t43 + 8), t38);
        GM_ST(gm_b16_8, ((uint8_t *)&t43 + 16), t42);
        gm_b0_1 t44 = gm_f_push_m7lva8q((void *)NULL, cx, NULL, t36, &t43);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_union_m2cqbk2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_b16_8 a3) {
    struct gm_fr_push_union_m2cqbk2 F;
    void * gm_l0; /* ty */
    void * gm_l1; /* members */
    uint64_t gm_l2; /* offset */
    gm_b16_8 gm_l3; /* arms */
    uint64_t gm_l5; /* size */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tcmkompbl09il gm_l8; /* arm */
    gm_t6j6smj7qoctu gm_l9; /* v */
    GM_STACK_CHECK(&F, 587u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_ttu09lij36f8c gm_l10;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l4 = t7;
    gm_l5 = ((uint64_t)0ULL);
    gm_b16_8 t8 = gm_l3;
    gm_l6 = t8;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l7;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t14 = gm_l7;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l8), (((uint8_t *)t12) + (uintptr_t)t14 * 24), 24);
                        }
                        {
                            void * t15 = gm_l0;
                            gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
                            gm_f_view_qkqm3in_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t15, t16);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l10))[32] != 0);
                        if (t17) {
                            memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l10), 32);
                        } else {
                            goto gm_lb3;
                        }
                        void * t18 = gm_l0;
                        gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                        gm_b0_1 t20 = gm_f_add_member_name_j3i0eje_sso7d0d((void *)NULL, cx, NULL, t18, t19);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            void * t21 = (void *)((uint8_t *)&F.l4);
                            gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
                            gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                            gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 16));
                            gm_tfeab279c16rr t25;
                            GM_ST(gm_b16_8, ((uint8_t *)&t25 + 0), t22);
                            GM_ST(gm_b16_8, ((uint8_t *)&t25 + 16), t23);
                            GM_ST(gm_b16_8, ((uint8_t *)&t25 + 32), t24);
                            gm_b0_1 t26 = gm_f_write_vfiknt5_sso7d0d((void *)NULL, cx, NULL, t21, &t25);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint64_t t27 = gm_l5;
                        void * t28 = gm_l0;
                        gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
                        uint64_t t30 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t28, t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t31 = (t27 > t30 ? t27 : t30);
                        gm_l5 = t31;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 327, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t32 = gm_l7;
            uint64_t t33 = (uint64_t)((uint64_t)t32 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t33;
        }
    }
gm_lb1:;
    uint64_t t34 = gm_l5;
    uint8_t t35 = (t34 > ((uint64_t)0ULL));
    if (t35) {
        void * t36 = gm_l1;
        uint64_t t37 = gm_l2;
        uint64_t t38 = gm_l5;
        gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_tnpifv20irnph t40;
        GM_ST(gm_b16_8, ((uint8_t *)&t40 + 0), t39);
        gm_b16_8 t41 = gm_f_format_phh9f1s_sso7d0d((void *)NULL, cx, NULL, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
        gm_tbccvikg6b96e t43;
        GM_ST(uint64_t, ((uint8_t *)&t43 + 0), t37);
        GM_ST(uint64_t, ((uint8_t *)&t43 + 8), t38);
        GM_ST(gm_b16_8, ((uint8_t *)&t43 + 16), t42);
        gm_b0_1 t44 = gm_f_push_m7lva8q_sso7d0d((void *)NULL, cx, NULL, t36, &t43);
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
inline __attribute__((aligned(4))) void gm_f_reserve_40g0de6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_reserve_40g0de6 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* cty */
    GM_STACK_CHECK(&F, 269u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b16_8 t5 = gm_f_show_5qbi623((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t6 = gm_f_view_number_29hi30b((void *)NULL, cx, NULL, t2, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t6;
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l1;
    uint8_t t9 = gm_f_is_aggregate_buh1uic((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t9) {
        uint64_t t10 = gm_l2;
        void * t11 = gm_l0;
        gm_t88rcucg1b7uk t12 = gm_l1;
        gm_b16_8 t13 = gm_f_view_kind_pth6nol((void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tf1bjg81u0glv t14;
        GM_ST(uint64_t, ((uint8_t *)&t14 + 0), t10);
        GM_ST(gm_b16_8, ((uint8_t *)&t14 + 8), t13);
        gm_b16_8 t15 = gm_f_format_08mmoe2((void *)NULL, cx, NULL, &t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
        gm_l3 = t16;
    } else {
        uint64_t t17 = gm_l2;
        gm_t4ce0jd3tdro4 t18;
        GM_ST(uint64_t, ((uint8_t *)&t18 + 0), t17);
        gm_b16_8 t19 = gm_f_format_8ibn6ei((void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
        gm_l3 = t20;
    }
    {
        gm_b16_8 t21 = gm_l3;
        gm_f_scalar_f0e206b((void *)&F.l4, t21);
    }
    {
        void * t22 = gm_l0;
        void * t23 = (void *)(((uint8_t *)t22) + 944);
        uint32_t t24 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        gm_b0_1 t25 = gm_f_put_25ngckq((void *)NULL, cx, NULL, t23, t24, &(*(gm_ttu09lij36f8c *)((uint8_t *)&F.l4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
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
inline __attribute__((aligned(4))) void gm_f_reserve_40g0de6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_reserve_40g0de6 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* cty */
    GM_STACK_CHECK(&F, 269u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b16_8 t5 = gm_f_show_5qbi623_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t6 = gm_f_view_number_29hi30b_sso7d0d((void *)NULL, cx, NULL, t2, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t6;
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l1;
    uint8_t t9 = gm_f_is_aggregate_buh1uic_sso7d0d((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t9) {
        uint64_t t10 = gm_l2;
        void * t11 = gm_l0;
        gm_t88rcucg1b7uk t12 = gm_l1;
        gm_b16_8 t13 = gm_f_view_kind_pth6nol_sso7d0d((void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tf1bjg81u0glv t14;
        GM_ST(uint64_t, ((uint8_t *)&t14 + 0), t10);
        GM_ST(gm_b16_8, ((uint8_t *)&t14 + 8), t13);
        gm_b16_8 t15 = gm_f_format_08mmoe2_sso7d0d((void *)NULL, cx, NULL, &t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
        gm_l3 = t16;
    } else {
        uint64_t t17 = gm_l2;
        gm_t4ce0jd3tdro4 t18;
        GM_ST(uint64_t, ((uint8_t *)&t18 + 0), t17);
        gm_b16_8 t19 = gm_f_format_8ibn6ei_sso7d0d((void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
        gm_l3 = t20;
    }
    {
        gm_b16_8 t21 = gm_l3;
        gm_f_scalar_f0e206b((void *)&F.l4, t21);
    }
    {
        void * t22 = gm_l0;
        void * t23 = (void *)(((uint8_t *)t22) + 944);
        uint32_t t24 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        gm_b0_1 t25 = gm_f_put_25ngckq_sso7d0d((void *)NULL, cx, NULL, t23, t24, &(*(gm_ttu09lij36f8c *)((uint8_t *)&F.l4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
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
extern __attribute__((aligned(4))) void gm_f_scalar_f0e206b(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) gm_ttu09lij36f8c gm_f_scalar_f0e206b_c(gm_b16_8 a0) { gm_ttu09lij36f8c gm_r; gm_f_scalar_f0e206b(&gm_r, a0); return gm_r; }
extern __attribute__((aligned(4))) gm_b0_1 gm_f_static_assert_15uo2jf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_static_assert_15uo2jf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_target_view_ams6b9s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_target_view_ams6b9s F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t6j6smj7qoctu gm_l3; /* v */
    gm_t6j6smj7qoctu gm_l4; /* v */
    gm_t6j6smj7qoctu gm_l5; /* v */
    GM_STACK_CHECK(&F, 552u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tu3261i9p5758 gm_l6;
    gm_ttu09lij36f8c gm_l7;
    gm_ttu09lij36f8c gm_l8;
    {
        {
            {
                void * t12 = gm_l0;
                void * t13 = (void *)(((uint8_t *)t12) + 944);
                uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
                gm_f_get_v0dhnfj((void *)&gm_l6, t13, t14);
            }
            uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l6))[40] != 0);
            if (!t15) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l6), 40);
            }
            {
                {
                    uint8_t t16 = (uint8_t)((((uint8_t *)&F.l2))[32] != 0);
                    if (!t16) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&gm_l3), ((uint8_t *)&F.l2), 32);
                    {
                        {
                            uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)&gm_l3) + 16) + 8));
                            uint8_t t18 = ((t17 == ((uint64_t)0ULL)));
                            if (!t18) {
                                goto gm_lb6;
                            }
                            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                            gm_b16_8 t20;
                            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_s557bv2sfqcom));
                            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(5));
                            uint8_t t21 = gm_f_starts_with_6vvt01e(t19, t20);
                            uint8_t t22 = (uint8_t)!t21;
                            if (!t22) {
                                goto gm_lb6;
                            }
                            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                            F.ret = t23;
                            goto gm_fret;
                        }
gm_lb6:;
                    }
gm_lb5:;
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            gm_b16_8 t24;
            GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sts5j6f5pkov0));
            GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(4));
            F.ret = t24;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t25 = gm_l0;
    gm_t88rcucg1b7uk t26 = gm_l1;
    uint64_t t27 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t28 = ((t27 == ((uint64_t)0ULL)));
    if (t28) {
        gm_b16_8 t29;
        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sts5j6f5pkov0));
        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(4));
        F.ret = t29;
        goto gm_fret;
    }
    void * t30 = gm_l0;
    gm_t88rcucg1b7uk t31 = gm_l1;
    uint8_t t32 = gm_f_is_aggregate_buh1uic((void *)NULL, cx, NULL, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t32) {
        {
            void * t33 = gm_l0;
            gm_t88rcucg1b7uk t34 = gm_l1;
            gm_f_reserve_40g0de6((void *)&gm_l7, (void *)NULL, cx, NULL, t33, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l7))[32] != 0);
        if (!t35) gm_trap("unwrap of null", gm_srcs9q7ghsrcgv5, 210, 14);
        {
            memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l7), 32);
        }
        void * t36 = gm_l0;
        void * t37 = (void *)((((uint8_t *)t36) + 944) + 64);
        gm_t88rcucg1b7uk t38 = gm_l1;
        gm_b0_1 t39 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        F.ret = t40;
        goto gm_fret;
    }
    {
        {
            {
                void * t41 = gm_l0;
                gm_t88rcucg1b7uk t42 = gm_l1;
                gm_f_view_qkqm3in((void *)&gm_l8, (void *)NULL, cx, NULL, t41, t42);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l8))[32] != 0);
            if (!t43) {
                goto gm_lb8;
            }
            {
                memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l8), 32);
            }
            {
                {
                    uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)&gm_l5) + 16) + 8));
                    uint8_t t45 = ((t44 == ((uint64_t)0ULL)));
                    if (!t45) {
                        goto gm_lb10;
                    }
                    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                    gm_b16_8 t47;
                    GM_ST(void *, (uint8_t *)&t47, (void *)(gm_s557bv2sfqcom));
                    GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(5));
                    uint8_t t48 = gm_f_starts_with_6vvt01e(t46, t47);
                    uint8_t t49 = (uint8_t)!t48;
                    if (!t49) {
                        goto gm_lb10;
                    }
                    gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                    F.ret = t50;
                    goto gm_fret;
                }
gm_lb10:;
            }
gm_lb9:;
            goto gm_lb7;
        }
gm_lb8:;
    }
gm_lb7:;
    gm_b16_8 t51;
    GM_ST(void *, (uint8_t *)&t51, (void *)(gm_sts5j6f5pkov0));
    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(4));
    F.ret = t51;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_target_view_ams6b9s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_target_view_ams6b9s F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t6j6smj7qoctu gm_l3; /* v */
    gm_t6j6smj7qoctu gm_l4; /* v */
    gm_t6j6smj7qoctu gm_l5; /* v */
    GM_STACK_CHECK(&F, 552u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tu3261i9p5758 gm_l6;
    gm_ttu09lij36f8c gm_l7;
    gm_ttu09lij36f8c gm_l8;
    {
        {
            {
                void * t12 = gm_l0;
                void * t13 = (void *)(((uint8_t *)t12) + 944);
                uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
                gm_f_get_v0dhnfj((void *)&gm_l6, t13, t14);
            }
            uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l6))[40] != 0);
            if (!t15) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l6), 40);
            }
            {
                {
                    uint8_t t16 = (uint8_t)((((uint8_t *)&F.l2))[32] != 0);
                    if (!t16) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&gm_l3), ((uint8_t *)&F.l2), 32);
                    {
                        {
                            uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)&gm_l3) + 16) + 8));
                            uint8_t t18 = ((t17 == ((uint64_t)0ULL)));
                            if (!t18) {
                                goto gm_lb6;
                            }
                            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                            gm_b16_8 t20;
                            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_s557bv2sfqcom));
                            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(5));
                            uint8_t t21 = gm_f_starts_with_6vvt01e(t19, t20);
                            uint8_t t22 = (uint8_t)!t21;
                            if (!t22) {
                                goto gm_lb6;
                            }
                            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                            F.ret = t23;
                            goto gm_fret;
                        }
gm_lb6:;
                    }
gm_lb5:;
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            gm_b16_8 t24;
            GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sts5j6f5pkov0));
            GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(4));
            F.ret = t24;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t25 = gm_l0;
    gm_t88rcucg1b7uk t26 = gm_l1;
    uint64_t t27 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t28 = ((t27 == ((uint64_t)0ULL)));
    if (t28) {
        gm_b16_8 t29;
        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sts5j6f5pkov0));
        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(4));
        F.ret = t29;
        goto gm_fret;
    }
    void * t30 = gm_l0;
    gm_t88rcucg1b7uk t31 = gm_l1;
    uint8_t t32 = gm_f_is_aggregate_buh1uic_sso7d0d((void *)NULL, cx, NULL, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t32) {
        {
            void * t33 = gm_l0;
            gm_t88rcucg1b7uk t34 = gm_l1;
            gm_f_reserve_40g0de6_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t33, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l7))[32] != 0);
        if (!t35) gm_trap("unwrap of null", gm_srcs9q7ghsrcgv5, 210, 14);
        {
            memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l7), 32);
        }
        void * t36 = gm_l0;
        void * t37 = (void *)((((uint8_t *)t36) + 944) + 64);
        gm_t88rcucg1b7uk t38 = gm_l1;
        gm_b0_1 t39 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        F.ret = t40;
        goto gm_fret;
    }
    {
        {
            {
                void * t41 = gm_l0;
                gm_t88rcucg1b7uk t42 = gm_l1;
                gm_f_view_qkqm3in_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t41, t42);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l8))[32] != 0);
            if (!t43) {
                goto gm_lb8;
            }
            {
                memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l8), 32);
            }
            {
                {
                    uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)&gm_l5) + 16) + 8));
                    uint8_t t45 = ((t44 == ((uint64_t)0ULL)));
                    if (!t45) {
                        goto gm_lb10;
                    }
                    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                    gm_b16_8 t47;
                    GM_ST(void *, (uint8_t *)&t47, (void *)(gm_s557bv2sfqcom));
                    GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(5));
                    uint8_t t48 = gm_f_starts_with_6vvt01e(t46, t47);
                    uint8_t t49 = (uint8_t)!t48;
                    if (!t49) {
                        goto gm_lb10;
                    }
                    gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                    F.ret = t50;
                    goto gm_fret;
                }
gm_lb10:;
            }
gm_lb9:;
            goto gm_lb7;
        }
gm_lb8:;
    }
gm_lb7:;
    gm_b16_8 t51;
    GM_ST(void *, (uint8_t *)&t51, (void *)(gm_sts5j6f5pkov0));
    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(4));
    F.ret = t51;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_view_defs_u461okc(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_view_kind_pth6nol(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_view_kind_pth6nol F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    GM_STACK_CHECK(&F, 434u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    uint8_t gm_l5;
    gm_tlehlk3mrhb8h gm_l6;
    gm_b16_8 gm_l7;
    uint8_t gm_l8;
    gm_t4ml5v7ugcjrt gm_l9;
    void * t14 = gm_l0;
    gm_t88rcucg1b7uk t15 = gm_l1;
    gm_f_kind_ghvav22((void *)&gm_l4, t14, GM_CONV(gm_csguankko4lmhd, t15));
    {
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)10ULL));
            if (!t17) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l4) + 8) + 4));
            gm_l2 = t18;
            void * t19 = gm_l0;
            gm_t88rcucg1b7uk t20 = gm_l2;
            gm_f_kind_ghvav22((void *)&gm_l6, t19, GM_CONV(gm_csguankko4lmhd, t20));
            {
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
                    if (!t22) {
                        goto gm_lb4;
                    }
                    uint16_t t23 = GM_LD(uint16_t, ((((uint8_t *)&gm_l6) + 8) + 2));
                    uint8_t t24 = ((t23 == ((uint16_t)8ULL)));
                    if (!t24) {
                        goto gm_lb4;
                    }
                    gm_l5 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l5 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 161, 12);
            }
gm_lb3:;
            uint8_t t25 = gm_l5;
            if (t25) {
                gm_b16_8 t26;
                GM_ST(void *, (uint8_t *)&t26, (void *)(gm_s3p17h7dbk8us));
                GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(7));
                F.ret = t26;
                goto gm_fret;
            }
            gm_b16_8 t27;
            GM_ST(void *, (uint8_t *)&t27, (void *)(gm_stntm4cqqrhf7));
            GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(6));
            gm_l3 = t27;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)13ULL));
            if (!t29) {
                goto gm_lb6;
            }
            gm_b16_8 t30;
            GM_ST(void *, (uint8_t *)&t30, (void *)(gm_smg3p90in08sb));
            GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(9));
            gm_l3 = t30;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)14ULL));
            if (!t32) {
                goto gm_lb7;
            }
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(gm_si68bogf7eu32));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(7));
            gm_l3 = t33;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)17ULL));
            if (!t35) {
                goto gm_lb8;
            }
            void * t36 = gm_l0;
            gm_t88rcucg1b7uk t37 = gm_l1;
            gm_f_enum_info_61n2nkp((void *)&gm_l9, (void *)NULL, cx, NULL, t36, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l9))[32] != 0);
                    if (t38) {
                        goto gm_lb10;
                    }
                    gm_l8 = ((uint8_t)0);
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    gm_l8 = ((uint8_t)1);
                    goto gm_lb9;
                }
gm_lb11:;
                gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 166, 22);
            }
gm_lb9:;
            uint8_t t39 = gm_l8;
            if (t39) {
                gm_b16_8 t40;
                GM_ST(void *, (uint8_t *)&t40, (void *)(gm_s4v09sn49l08n));
                GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(6));
                gm_l7 = t40;
            } else {
                gm_b16_8 t41;
                GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(0));
                gm_l7 = t41;
            }
            gm_b16_8 t42 = gm_l7;
            gm_l3 = t42;
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(0));
            gm_l3 = t43;
            goto gm_lb1;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 159, 62);
    }
gm_lb1:;
    gm_b16_8 t44 = gm_l3;
    F.ret = t44;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_view_kind_pth6nol_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_view_kind_pth6nol F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    GM_STACK_CHECK(&F, 434u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    uint8_t gm_l5;
    gm_tlehlk3mrhb8h gm_l6;
    gm_b16_8 gm_l7;
    uint8_t gm_l8;
    gm_t4ml5v7ugcjrt gm_l9;
    void * t14 = gm_l0;
    gm_t88rcucg1b7uk t15 = gm_l1;
    gm_f_kind_ghvav22((void *)&gm_l4, t14, GM_CONV(gm_csguankko4lmhd, t15));
    {
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)10ULL));
            if (!t17) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l4) + 8) + 4));
            gm_l2 = t18;
            void * t19 = gm_l0;
            gm_t88rcucg1b7uk t20 = gm_l2;
            gm_f_kind_ghvav22((void *)&gm_l6, t19, GM_CONV(gm_csguankko4lmhd, t20));
            {
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
                    if (!t22) {
                        goto gm_lb4;
                    }
                    uint16_t t23 = GM_LD(uint16_t, ((((uint8_t *)&gm_l6) + 8) + 2));
                    uint8_t t24 = ((t23 == ((uint16_t)8ULL)));
                    if (!t24) {
                        goto gm_lb4;
                    }
                    gm_l5 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l5 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 161, 12);
            }
gm_lb3:;
            uint8_t t25 = gm_l5;
            if (t25) {
                gm_b16_8 t26;
                GM_ST(void *, (uint8_t *)&t26, (void *)(gm_s3p17h7dbk8us));
                GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(7));
                F.ret = t26;
                goto gm_fret;
            }
            gm_b16_8 t27;
            GM_ST(void *, (uint8_t *)&t27, (void *)(gm_stntm4cqqrhf7));
            GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(6));
            gm_l3 = t27;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)13ULL));
            if (!t29) {
                goto gm_lb6;
            }
            gm_b16_8 t30;
            GM_ST(void *, (uint8_t *)&t30, (void *)(gm_smg3p90in08sb));
            GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(9));
            gm_l3 = t30;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)14ULL));
            if (!t32) {
                goto gm_lb7;
            }
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(gm_si68bogf7eu32));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(7));
            gm_l3 = t33;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)17ULL));
            if (!t35) {
                goto gm_lb8;
            }
            void * t36 = gm_l0;
            gm_t88rcucg1b7uk t37 = gm_l1;
            gm_f_enum_info_61n2nkp_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t36, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l9))[32] != 0);
                    if (t38) {
                        goto gm_lb10;
                    }
                    gm_l8 = ((uint8_t)0);
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    gm_l8 = ((uint8_t)1);
                    goto gm_lb9;
                }
gm_lb11:;
                gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 166, 22);
            }
gm_lb9:;
            uint8_t t39 = gm_l8;
            if (t39) {
                gm_b16_8 t40;
                GM_ST(void *, (uint8_t *)&t40, (void *)(gm_s4v09sn49l08n));
                GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(6));
                gm_l7 = t40;
            } else {
                gm_b16_8 t41;
                GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(0));
                gm_l7 = t41;
            }
            gm_b16_8 t42 = gm_l7;
            gm_l3 = t42;
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(0));
            gm_l3 = t43;
            goto gm_lb1;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 159, 62);
    }
gm_lb1:;
    gm_b16_8 t44 = gm_l3;
    F.ret = t44;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_view_number_29hi30b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_view_number_29hi30b F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l1; /* key */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 165u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_ttsm01t0d8srg gm_l4;
    gm_b16_8 t8 = gm_l1;
    uint64_t t9 = gm_f_hash64_apkb7bo(t8);
    if (((uint64_t)1000000000000ULL) == 0) gm_trap("division by zero", gm_srcs9q7ghsrcgv5, 173, 10);
    uint64_t t10 = (uint64_t)(t9 % ((uint64_t)1000000000000ULL));
    gm_l2 = t10;
    {
        for (;;) {
            void * t11 = gm_l0;
            void * t12 = (void *)((((uint8_t *)t11) + 944) + 152);
            uint64_t t13 = gm_l2;
            gm_ttsm01t0d8srg t14 = gm_f_get_fq78978(t12, t13);
            gm_l4 = t14;
            {
                {
                    uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[0] != 0);
                    if (t15) {
                        goto gm_lb5;
                    }
                    gm_l3 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l3 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 174, 11);
            }
gm_lb4:;
            uint8_t t16 = gm_l3;
            if (!t16) {
                goto gm_lb1;
            }
            {
                uint64_t t17 = gm_l2;
                uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)1ULL), &r18);
                if (o19) gm_trap("integer overflow in `+`", gm_srcs9q7ghsrcgv5, 174, 54);
                uint64_t t20 = r18;
                if (((uint64_t)1000000000000ULL) == 0) gm_trap("division by zero", gm_srcs9q7ghsrcgv5, 174, 53);
                uint64_t t21 = (uint64_t)(t20 % ((uint64_t)1000000000000ULL));
                gm_l2 = t21;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t22 = gm_l0;
    void * t23 = (void *)((((uint8_t *)t22) + 944) + 152);
    uint64_t t24 = gm_l2;
    gm_b0_1 t25 = gm_f_put_00pon0c((void *)NULL, cx, NULL, t23, t24, GM_ZERO(gm_b0_1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t26 = gm_l2;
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
inline __attribute__((aligned(4))) uint64_t gm_f_view_number_29hi30b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_view_number_29hi30b F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l1; /* key */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 165u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_ttsm01t0d8srg gm_l4;
    gm_b16_8 t8 = gm_l1;
    uint64_t t9 = gm_f_hash64_apkb7bo(t8);
    if (((uint64_t)1000000000000ULL) == 0) gm_trap("division by zero", gm_srcs9q7ghsrcgv5, 173, 10);
    uint64_t t10 = (uint64_t)(t9 % ((uint64_t)1000000000000ULL));
    gm_l2 = t10;
    {
        for (;;) {
            void * t11 = gm_l0;
            void * t12 = (void *)((((uint8_t *)t11) + 944) + 152);
            uint64_t t13 = gm_l2;
            gm_ttsm01t0d8srg t14 = gm_f_get_fq78978(t12, t13);
            gm_l4 = t14;
            {
                {
                    uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[0] != 0);
                    if (t15) {
                        goto gm_lb5;
                    }
                    gm_l3 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l3 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 174, 11);
            }
gm_lb4:;
            uint8_t t16 = gm_l3;
            if (!t16) {
                goto gm_lb1;
            }
            {
                uint64_t t17 = gm_l2;
                uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)1ULL), &r18);
                if (o19) gm_trap("integer overflow in `+`", gm_srcs9q7ghsrcgv5, 174, 54);
                uint64_t t20 = r18;
                if (((uint64_t)1000000000000ULL) == 0) gm_trap("division by zero", gm_srcs9q7ghsrcgv5, 174, 53);
                uint64_t t21 = (uint64_t)(t20 % ((uint64_t)1000000000000ULL));
                gm_l2 = t21;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t22 = gm_l0;
    void * t23 = (void *)((((uint8_t *)t22) + 944) + 152);
    uint64_t t24 = gm_l2;
    gm_b0_1 t25 = gm_f_put_00pon0c_sso7d0d((void *)NULL, cx, NULL, t23, t24, GM_ZERO(gm_b0_1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t26 = gm_l2;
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
__attribute__((aligned(4))) void gm_f_view_qkqm3in(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_view_qkqm3in F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* k */
    gm_t88rcucg1b7uk gm_l6; /* p */
    uint64_t gm_l8; /* len */
    gm_t88rcucg1b7uk gm_l9; /* elem */
    gm_t6j6smj7qoctu gm_l10; /* e */
    GM_STACK_CHECK(&F, 1135u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tu3261i9p5758 gm_l13;
    gm_tlcm4lvu3g1a8 gm_l14;
    gm_t5v8n6qrn4rh4 gm_l15;
    gm_ttu09lij36f8c gm_l16;
    gm_ttu09lij36f8c gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    gm_ttu09lij36f8c gm_l19;
    gm_ttu09lij36f8c gm_l20;
    uint8_t gm_l21;
    gm_t4ml5v7ugcjrt gm_l22;
    {
        {
            {
                void * t23 = gm_l0;
                void * t24 = (void *)(((uint8_t *)t23) + 944);
                uint32_t t25 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
                gm_f_get_v0dhnfj((void *)&gm_l13, t24, t25);
            }
            uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l13))[40] != 0);
            if (!t26) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l13), 40);
            }
            void * t27 = gm_l0;
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((((uint8_t *)t27) + 944) + 64));
            gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
            gm_l3 = t29;
            gm_l4 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t30 = gm_l4;
                    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t32 = (t30 < t31);
                    if (!t32) {
                        goto gm_lb3;
                    }
                    {
                        uint64_t t33 = gm_l4;
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t36 = gm_l4;
                        gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t34) + (uintptr_t)t36 * 4));
                        gm_tlcm4lvu3g1a8 t38;
                        GM_ST(uint32_t, (uint8_t *)&t38 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t38 + 0), t33);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t38 + 8), t37);
                        gm_l14 = t38;
                        {
                            {
                                uint64_t t39 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                                gm_l5 = t39;
                                gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 8));
                                gm_l6 = t40;
                                uint32_t t41 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                                uint32_t t42 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
                                uint8_t t43 = ((t41 == t42));
                                if (t43) {
                                    void * t44 = gm_l0;
                                    void * t45 = (void *)((((uint8_t *)t44) + 944) + 64);
                                    uint64_t t46 = gm_l5;
                                    gm_t88rcucg1b7uk t47 = GM_CONV(gm_t88rcucg1b7uk, gm_f_remove_6blu1gh(t45, t46));
                                    void * t48 = gm_l0;
                                    gm_t88rcucg1b7uk t49 = gm_l1;
                                    gm_b0_1 t50 = gm_f_define_view_sob497j((void *)NULL, cx, NULL, t48, t49);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb3;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 89, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t51 = gm_l4;
                    uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
                    gm_l4 = t52;
                }
            }
gm_lb3:;
            {
                memmove(gm_out, ((uint8_t *)&F.l2), 40);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t53 = gm_l0;
    gm_t88rcucg1b7uk t54 = gm_l1;
    uint64_t t55 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t53, t54);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t56 = ((t55 == ((uint64_t)0ULL)));
    if (t56) {
        {
            void * t57 = gm_l0;
            void * t58 = (void *)(((uint8_t *)t57) + 944);
            uint32_t t59 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
            gm_ttu09lij36f8c t60;
            memset(&t60, 0, sizeof t60);
            gm_b0_1 t61 = gm_f_put_25ngckq((void *)NULL, cx, NULL, t58, t59, &t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
            goto gm_fdone;
        }
    }
    {
        void * t62 = gm_l0;
        gm_t88rcucg1b7uk t63 = gm_l1;
        gm_f_repr_53quqki((void *)&gm_l15, (void *)NULL, cx, NULL, t62, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)2ULL));
            if (!t65) {
                goto gm_lb9;
            }
            gm_b16_8 t66;
            GM_ST(void *, (uint8_t *)&t66, (void *)(gm_snokcvhtidt97));
            GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(5));
            gm_f_scalar_f0e206b((void *)&F.l12, t66);
            goto gm_lb8;
        }
gm_lb9:;
        {
            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)3ULL));
            if (!t68) {
                goto gm_lb10;
            }
            void * t69 = gm_l0;
            gm_t88rcucg1b7uk t70 = gm_l1;
            gm_b16_8 t71 = gm_f_pointer_view_efkbf4q((void *)NULL, cx, NULL, t69, t70);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_f_scalar_f0e206b((void *)&F.l12, t71);
            goto gm_lb8;
        }
gm_lb10:;
        {
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)6ULL));
            if (!t73) {
                goto gm_lb11;
            }
            void * t74 = gm_l0;
            gm_t88rcucg1b7uk t75 = gm_l1;
            uint8_t t76 = gm_f_is_aggregate_buh1uic((void *)NULL, cx, NULL, t74, t75);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t76) {
                {
                    void * t77 = gm_l0;
                    gm_t88rcucg1b7uk t78 = gm_l1;
                    gm_f_reserve_40g0de6((void *)&F.l7, (void *)NULL, cx, NULL, t77, t78);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t79 = gm_l0;
                gm_t88rcucg1b7uk t80 = gm_l1;
                gm_b0_1 t81 = gm_f_define_view_sob497j((void *)NULL, cx, NULL, t79, t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    memmove(((uint8_t *)&gm_l16), ((uint8_t *)&F.l7), 40);
                }
            } else {
                {
                    void * t82 = gm_l0;
                    gm_t88rcucg1b7uk t83 = gm_l1;
                    gm_f_kind_ghvav22((void *)&gm_l18, t82, GM_CONV(gm_csguankko4lmhd, t83));
                }
                {
                    {
                        uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                        uint8_t t85 = (uint8_t)(t84 == ((uint8_t)11ULL));
                        if (!t85) {
                            goto gm_lb13;
                        }
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                        gm_l8 = t86;
                        gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l18) + 8) + 8));
                        gm_l9 = t87;
                        {
                            {
                                {
                                    void * t88 = gm_l0;
                                    gm_t88rcucg1b7uk t89 = gm_l9;
                                    gm_f_view_qkqm3in((void *)&gm_l20, (void *)NULL, cx, NULL, t88, t89);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t90 = (uint8_t)((((uint8_t *)&gm_l20))[32] != 0);
                                if (!t90) {
                                    goto gm_lb15;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l20), 32);
                                }
                                {
                                    gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                                    uint64_t t92 = gm_l8;
                                    gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 16));
                                    gm_tf1bjg81u0glv t94;
                                    GM_ST(uint64_t, ((uint8_t *)&t94 + 0), t92);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t94 + 8), t93);
                                    gm_b16_8 t95 = gm_f_format_6a91mh8((void *)NULL, cx, NULL, &t94);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
                                    gm_t6j6smj7qoctu t97;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t97 + 0), t91);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t97 + 16), t96);
                                    GM_ST(uint8_t, (uint8_t *)&gm_l19 + 33, 0);
                                    GM_ST(uint16_t, (uint8_t *)&gm_l19 + 34, 0);
                                    GM_ST(uint32_t, (uint8_t *)&gm_l19 + 36, 0);
                                    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&gm_l19), t97);
                                    ((uint8_t *)&gm_l19)[32] = 1;
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                            void * t98 = gm_l0;
                            gm_t88rcucg1b7uk t99 = gm_l1;
                            gm_b16_8 t100 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t98, t99);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_f_scalar_f0e206b((void *)&gm_l19, t100);
                        }
gm_lb14:;
                        memmove(((uint8_t *)&gm_l17), ((uint8_t *)&gm_l19), 40);
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                        uint8_t t102 = (uint8_t)(t101 == ((uint8_t)17ULL));
                        if (!t102) {
                            goto gm_lb16;
                        }
                        {
                            void * t103 = gm_l0;
                            gm_t88rcucg1b7uk t104 = gm_l1;
                            gm_f_enum_info_61n2nkp((void *)&gm_l22, (void *)NULL, cx, NULL, t103, t104);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t105 = (uint8_t)((((uint8_t *)&gm_l22))[32] != 0);
                                if (t105) {
                                    goto gm_lb18;
                                }
                                gm_l21 = ((uint8_t)0);
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                gm_l21 = ((uint8_t)1);
                                goto gm_lb17;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 119, 38);
                        }
gm_lb17:;
                        uint8_t t106 = gm_l21;
                        if (!t106) {
                            goto gm_lb16;
                        }
                        {
                            void * t107 = gm_l0;
                            gm_t88rcucg1b7uk t108 = gm_l1;
                            gm_f_reserve_40g0de6((void *)&F.l11, (void *)NULL, cx, NULL, t107, t108);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t109 = gm_l0;
                        gm_t88rcucg1b7uk t110 = gm_l1;
                        gm_b0_1 t111 = gm_f_define_view_sob497j((void *)NULL, cx, NULL, t109, t110);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            memmove(((uint8_t *)&gm_l17), ((uint8_t *)&F.l11), 40);
                        }
                        goto gm_lb12;
                    }
gm_lb16:;
                    {
                        void * t112 = gm_l0;
                        gm_t88rcucg1b7uk t113 = gm_l1;
                        gm_b16_8 t114 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t112, t113);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_scalar_f0e206b((void *)&gm_l17, t114);
                        goto gm_lb12;
                    }
gm_lb20:;
                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 111, 17);
                }
gm_lb12:;
                {
                    memmove(((uint8_t *)&gm_l16), ((uint8_t *)&gm_l17), 40);
                }
            }
            memmove(((uint8_t *)&F.l12), ((uint8_t *)&gm_l16), 40);
            goto gm_lb8;
        }
gm_lb11:;
        {
            void * t115 = gm_l0;
            gm_t88rcucg1b7uk t116 = gm_l1;
            gm_b16_8 t117 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t115, t116);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_f_scalar_f0e206b((void *)&F.l12, t117);
            goto gm_lb8;
        }
gm_lb21:;
        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 102, 16);
    }
gm_lb8:;
    {
        memmove(((uint8_t *)&F.l12), ((uint8_t *)&F.l12), 40);
    }
    {
        void * t118 = gm_l0;
        void * t119 = (void *)(((uint8_t *)t118) + 944);
        uint32_t t120 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        gm_b0_1 t121 = gm_f_put_25ngckq((void *)NULL, cx, NULL, t119, t120, &(*(gm_ttu09lij36f8c *)((uint8_t *)&F.l12)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l12), 40);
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
__attribute__((aligned(4))) void gm_f_view_qkqm3in_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_view_qkqm3in F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* k */
    gm_t88rcucg1b7uk gm_l6; /* p */
    uint64_t gm_l8; /* len */
    gm_t88rcucg1b7uk gm_l9; /* elem */
    gm_t6j6smj7qoctu gm_l10; /* e */
    GM_STACK_CHECK(&F, 1135u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tu3261i9p5758 gm_l13;
    gm_tlcm4lvu3g1a8 gm_l14;
    gm_t5v8n6qrn4rh4 gm_l15;
    gm_ttu09lij36f8c gm_l16;
    gm_ttu09lij36f8c gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    gm_ttu09lij36f8c gm_l19;
    gm_ttu09lij36f8c gm_l20;
    uint8_t gm_l21;
    gm_t4ml5v7ugcjrt gm_l22;
    {
        {
            {
                void * t23 = gm_l0;
                void * t24 = (void *)(((uint8_t *)t23) + 944);
                uint32_t t25 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
                gm_f_get_v0dhnfj((void *)&gm_l13, t24, t25);
            }
            uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l13))[40] != 0);
            if (!t26) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l13), 40);
            }
            void * t27 = gm_l0;
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((((uint8_t *)t27) + 944) + 64));
            gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
            gm_l3 = t29;
            gm_l4 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t30 = gm_l4;
                    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t32 = (t30 < t31);
                    if (!t32) {
                        goto gm_lb3;
                    }
                    {
                        uint64_t t33 = gm_l4;
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t36 = gm_l4;
                        gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t34) + (uintptr_t)t36 * 4));
                        gm_tlcm4lvu3g1a8 t38;
                        GM_ST(uint32_t, (uint8_t *)&t38 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t38 + 0), t33);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t38 + 8), t37);
                        gm_l14 = t38;
                        {
                            {
                                uint64_t t39 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                                gm_l5 = t39;
                                gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 8));
                                gm_l6 = t40;
                                uint32_t t41 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                                uint32_t t42 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
                                uint8_t t43 = ((t41 == t42));
                                if (t43) {
                                    void * t44 = gm_l0;
                                    void * t45 = (void *)((((uint8_t *)t44) + 944) + 64);
                                    uint64_t t46 = gm_l5;
                                    gm_t88rcucg1b7uk t47 = GM_CONV(gm_t88rcucg1b7uk, gm_f_remove_6blu1gh(t45, t46));
                                    void * t48 = gm_l0;
                                    gm_t88rcucg1b7uk t49 = gm_l1;
                                    gm_b0_1 t50 = gm_f_define_view_sob497j_sso7d0d((void *)NULL, cx, NULL, t48, t49);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb3;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 89, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t51 = gm_l4;
                    uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
                    gm_l4 = t52;
                }
            }
gm_lb3:;
            {
                memmove(gm_out, ((uint8_t *)&F.l2), 40);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t53 = gm_l0;
    gm_t88rcucg1b7uk t54 = gm_l1;
    uint64_t t55 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t53, t54);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t56 = ((t55 == ((uint64_t)0ULL)));
    if (t56) {
        {
            void * t57 = gm_l0;
            void * t58 = (void *)(((uint8_t *)t57) + 944);
            uint32_t t59 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
            gm_ttu09lij36f8c t60;
            memset(&t60, 0, sizeof t60);
            gm_b0_1 t61 = gm_f_put_25ngckq_sso7d0d((void *)NULL, cx, NULL, t58, t59, &t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
            goto gm_fdone;
        }
    }
    {
        void * t62 = gm_l0;
        gm_t88rcucg1b7uk t63 = gm_l1;
        gm_f_repr_53quqki_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t62, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)2ULL));
            if (!t65) {
                goto gm_lb9;
            }
            gm_b16_8 t66;
            GM_ST(void *, (uint8_t *)&t66, (void *)(gm_snokcvhtidt97));
            GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(5));
            gm_f_scalar_f0e206b((void *)&F.l12, t66);
            goto gm_lb8;
        }
gm_lb9:;
        {
            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)3ULL));
            if (!t68) {
                goto gm_lb10;
            }
            void * t69 = gm_l0;
            gm_t88rcucg1b7uk t70 = gm_l1;
            gm_b16_8 t71 = gm_f_pointer_view_efkbf4q_sso7d0d((void *)NULL, cx, NULL, t69, t70);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_f_scalar_f0e206b((void *)&F.l12, t71);
            goto gm_lb8;
        }
gm_lb10:;
        {
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)6ULL));
            if (!t73) {
                goto gm_lb11;
            }
            void * t74 = gm_l0;
            gm_t88rcucg1b7uk t75 = gm_l1;
            uint8_t t76 = gm_f_is_aggregate_buh1uic_sso7d0d((void *)NULL, cx, NULL, t74, t75);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t76) {
                {
                    void * t77 = gm_l0;
                    gm_t88rcucg1b7uk t78 = gm_l1;
                    gm_f_reserve_40g0de6_sso7d0d((void *)&F.l7, (void *)NULL, cx, NULL, t77, t78);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t79 = gm_l0;
                gm_t88rcucg1b7uk t80 = gm_l1;
                gm_b0_1 t81 = gm_f_define_view_sob497j_sso7d0d((void *)NULL, cx, NULL, t79, t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    memmove(((uint8_t *)&gm_l16), ((uint8_t *)&F.l7), 40);
                }
            } else {
                {
                    void * t82 = gm_l0;
                    gm_t88rcucg1b7uk t83 = gm_l1;
                    gm_f_kind_ghvav22((void *)&gm_l18, t82, GM_CONV(gm_csguankko4lmhd, t83));
                }
                {
                    {
                        uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                        uint8_t t85 = (uint8_t)(t84 == ((uint8_t)11ULL));
                        if (!t85) {
                            goto gm_lb13;
                        }
                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                        gm_l8 = t86;
                        gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l18) + 8) + 8));
                        gm_l9 = t87;
                        {
                            {
                                {
                                    void * t88 = gm_l0;
                                    gm_t88rcucg1b7uk t89 = gm_l9;
                                    gm_f_view_qkqm3in_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t88, t89);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t90 = (uint8_t)((((uint8_t *)&gm_l20))[32] != 0);
                                if (!t90) {
                                    goto gm_lb15;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l20), 32);
                                }
                                {
                                    gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                                    uint64_t t92 = gm_l8;
                                    gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 16));
                                    gm_tf1bjg81u0glv t94;
                                    GM_ST(uint64_t, ((uint8_t *)&t94 + 0), t92);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t94 + 8), t93);
                                    gm_b16_8 t95 = gm_f_format_6a91mh8_sso7d0d((void *)NULL, cx, NULL, &t94);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
                                    gm_t6j6smj7qoctu t97;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t97 + 0), t91);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t97 + 16), t96);
                                    GM_ST(uint8_t, (uint8_t *)&gm_l19 + 33, 0);
                                    GM_ST(uint16_t, (uint8_t *)&gm_l19 + 34, 0);
                                    GM_ST(uint32_t, (uint8_t *)&gm_l19 + 36, 0);
                                    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&gm_l19), t97);
                                    ((uint8_t *)&gm_l19)[32] = 1;
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                            void * t98 = gm_l0;
                            gm_t88rcucg1b7uk t99 = gm_l1;
                            gm_b16_8 t100 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t98, t99);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_f_scalar_f0e206b((void *)&gm_l19, t100);
                        }
gm_lb14:;
                        memmove(((uint8_t *)&gm_l17), ((uint8_t *)&gm_l19), 40);
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                        uint8_t t102 = (uint8_t)(t101 == ((uint8_t)17ULL));
                        if (!t102) {
                            goto gm_lb16;
                        }
                        {
                            void * t103 = gm_l0;
                            gm_t88rcucg1b7uk t104 = gm_l1;
                            gm_f_enum_info_61n2nkp_sso7d0d((void *)&gm_l22, (void *)NULL, cx, NULL, t103, t104);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t105 = (uint8_t)((((uint8_t *)&gm_l22))[32] != 0);
                                if (t105) {
                                    goto gm_lb18;
                                }
                                gm_l21 = ((uint8_t)0);
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                gm_l21 = ((uint8_t)1);
                                goto gm_lb17;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 119, 38);
                        }
gm_lb17:;
                        uint8_t t106 = gm_l21;
                        if (!t106) {
                            goto gm_lb16;
                        }
                        {
                            void * t107 = gm_l0;
                            gm_t88rcucg1b7uk t108 = gm_l1;
                            gm_f_reserve_40g0de6_sso7d0d((void *)&F.l11, (void *)NULL, cx, NULL, t107, t108);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t109 = gm_l0;
                        gm_t88rcucg1b7uk t110 = gm_l1;
                        gm_b0_1 t111 = gm_f_define_view_sob497j_sso7d0d((void *)NULL, cx, NULL, t109, t110);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            memmove(((uint8_t *)&gm_l17), ((uint8_t *)&F.l11), 40);
                        }
                        goto gm_lb12;
                    }
gm_lb16:;
                    {
                        void * t112 = gm_l0;
                        gm_t88rcucg1b7uk t113 = gm_l1;
                        gm_b16_8 t114 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t112, t113);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_scalar_f0e206b((void *)&gm_l17, t114);
                        goto gm_lb12;
                    }
gm_lb20:;
                    gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 111, 17);
                }
gm_lb12:;
                {
                    memmove(((uint8_t *)&gm_l16), ((uint8_t *)&gm_l17), 40);
                }
            }
            memmove(((uint8_t *)&F.l12), ((uint8_t *)&gm_l16), 40);
            goto gm_lb8;
        }
gm_lb11:;
        {
            void * t115 = gm_l0;
            gm_t88rcucg1b7uk t116 = gm_l1;
            gm_b16_8 t117 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t115, t116);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_f_scalar_f0e206b((void *)&F.l12, t117);
            goto gm_lb8;
        }
gm_lb21:;
        gm_trap("no match arm matched the scrutinee", gm_srcs9q7ghsrcgv5, 102, 16);
    }
gm_lb8:;
    {
        memmove(((uint8_t *)&F.l12), ((uint8_t *)&F.l12), 40);
    }
    {
        void * t118 = gm_l0;
        void * t119 = (void *)(((uint8_t *)t118) + 944);
        uint32_t t120 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        gm_b0_1 t121 = gm_f_put_25ngckq_sso7d0d((void *)NULL, cx, NULL, t119, t120, &(*(gm_ttu09lij36f8c *)((uint8_t *)&F.l12)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l12), 40);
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
inline __attribute__((aligned(4))) void gm_f_views_bc1b3r4(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_views_bc1b3r4 F;
    GM_STACK_CHECK(&F, 272u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_ti1pf1a08scv7 t2;
    gm_f_hash_map_9mnq5mu((void *)&t2, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t3;
    gm_f_list_nof7vfj((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t4;
    gm_f_list_uvfu1k1((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t5;
    gm_f_hash_map_5kr0r9p((void *)&t5, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t6;
    gm_f_hash_map_cuh4fs9((void *)&t6, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 105, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 106, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 108, 0);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 0), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 64), t3);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 104), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 112), t4);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 152), t5);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 216), t6);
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
inline __attribute__((aligned(4))) void gm_f_views_bc1b3r4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_views_bc1b3r4 F;
    GM_STACK_CHECK(&F, 272u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_ti1pf1a08scv7 t2;
    gm_f_hash_map_9mnq5mu_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t3;
    gm_f_list_nof7vfj_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t4;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t5;
    gm_f_hash_map_5kr0r9p_sso7d0d((void *)&t5, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t6;
    gm_f_hash_map_cuh4fs9_sso7d0d((void *)&t6, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 105, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 106, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 108, 0);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 0), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 64), t3);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 104), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 112), t4);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 152), t5);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tqnu8rf6nctum *)gm_out) + 216), t6);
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
