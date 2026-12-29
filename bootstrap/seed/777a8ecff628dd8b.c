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
typedef struct gm_cs2ol0jh1r0gjb { _Bool f0; uint32_t f1; uint64_t f2; uint64_t f3; } gm_cs2ol0jh1r0gjb;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9p3mkeb46p_t;
typedef struct { uint32_t a[5]; } gm_t0e287jdve4n8;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; uint64_t f2; uint64_t f3; } gm_tgd79ackp4o1m;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; } gm_thpdbp3q7rdrc;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint32_t a[3]; } gm_tnvjvq9sj1ue3;
typedef struct { uint32_t a[6]; } gm_tp2nehb65hpoj;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_cs2ol0jh1r0gjb) == 24 && _Alignof(gm_cs2ol0jh1r0gjb) == 8 && offsetof(gm_cs2ol0jh1r0gjb, f0) == 0 && offsetof(gm_cs2ol0jh1r0gjb, f1) == 4 && offsetof(gm_cs2ol0jh1r0gjb, f2) == 8 && offsetof(gm_cs2ol0jh1r0gjb, f3) == 16, "layout of `Spot`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
_Static_assert(sizeof(gm_t0e287jdve4n8) == 20 && _Alignof(gm_t0e287jdve4n8) == 4 && offsetof(gm_t0e287jdve4n8, a) == 0, "layout of `[5]u32`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tgd79ackp4o1m) == 24 && _Alignof(gm_tgd79ackp4o1m) == 8 && offsetof(gm_tgd79ackp4o1m, f0) == 0 && offsetof(gm_tgd79ackp4o1m, f1) == 4 && offsetof(gm_tgd79ackp4o1m, f2) == 8 && offsetof(gm_tgd79ackp4o1m, f3) == 16, "layout of `Spot`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_thpdbp3q7rdrc) == 16 && _Alignof(gm_thpdbp3q7rdrc) == 4 && offsetof(gm_thpdbp3q7rdrc, f0) == 0 && offsetof(gm_thpdbp3q7rdrc, f1) == 4 && offsetof(gm_thpdbp3q7rdrc, f2) == 8 && offsetof(gm_thpdbp3q7rdrc, f3) == 12, "layout of `(u32, u32, u32, u32)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tnvjvq9sj1ue3) == 12 && _Alignof(gm_tnvjvq9sj1ue3) == 4 && offsetof(gm_tnvjvq9sj1ue3, a) == 0, "layout of `[3]u32`");
_Static_assert(sizeof(gm_tp2nehb65hpoj) == 24 && _Alignof(gm_tp2nehb65hpoj) == 4 && offsetof(gm_tp2nehb65hpoj, a) == 0, "layout of `[6]u32`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf5srh4mp4b3i v0; uint32_t v1; } f1; } gm_tuae49dkifkg0;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; uint8_t f4; uint8_t p5[3]; uint32_t f5; uint32_t f6; uint32_t f7; uint32_t f8; uint32_t f9; uint8_t p10[4]; int64_t f10; } gm_tv02ib90236ti;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; gm_trqfvmjtt4sij f2; gm_trqfvmjtt4sij f3; } gm_ttqer3atnsm61;
_Static_assert(sizeof(gm_tuae49dkifkg0) == 24 && _Alignof(gm_tuae49dkifkg0) == 8 && offsetof(gm_tuae49dkifkg0, f0) == 0 && offsetof(gm_tuae49dkifkg0, f1) == 8, "layout of `Side`");
_Static_assert(sizeof(gm_tv02ib90236ti) == 40 && _Alignof(gm_tv02ib90236ti) == 8 && offsetof(gm_tv02ib90236ti, f0) == 0 && offsetof(gm_tv02ib90236ti, f1) == 1 && offsetof(gm_tv02ib90236ti, f2) == 2 && offsetof(gm_tv02ib90236ti, f3) == 3 && offsetof(gm_tv02ib90236ti, f4) == 4 && offsetof(gm_tv02ib90236ti, f5) == 8 && offsetof(gm_tv02ib90236ti, f6) == 12 && offsetof(gm_tv02ib90236ti, f7) == 16 && offsetof(gm_tv02ib90236ti, f8) == 20 && offsetof(gm_tv02ib90236ti, f9) == 24 && offsetof(gm_tv02ib90236ti, f10) == 32, "layout of `Ins`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_ttqer3atnsm61) == 96 && _Alignof(gm_ttqer3atnsm61) == 8 && offsetof(gm_ttqer3atnsm61, f0) == 0 && offsetof(gm_ttqer3atnsm61, f1) == 8 && offsetof(gm_ttqer3atnsm61, f2) == 16 && offsetof(gm_ttqer3atnsm61, f3) == 56, "layout of `Views`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
struct gm_fr_add_jpm83m4 {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    uint32_t ret;
};
struct gm_fr_bare_ffjg4rq {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_call_3prpu33 {
    gm_frame h;
    gm_tcc1rq4n1avb2 ret;
};
struct gm_fr_call_npmfkm1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_call_p23rrnb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_call_smtg24n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_cap_key_qnjfna4 {
    gm_frame h;
    void * l0; /* b */
    uint32_t l2; /* depth */
    uint64_t ret;
};
struct gm_fr_cap_of_5grgmk5 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_check_get_pn40jho {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_count_ncci55h {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_do_rt_45seaif {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dlji8pk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_j41rrvu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_uqno19f {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_find_hashed_hv8tesi {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_q7vjs04 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_b1hf3tu_25 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_forget_4cdmaj2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fresh_0dpu8tg {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_get_pointer_8e1sjn8 {
    gm_frame h;
    void * l0; /* b */
    uint32_t l1; /* p */
    uint32_t l2; /* c */
    uint32_t ret;
};
struct gm_fr_get_sfe481k {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_get_usize_5hmm8k3 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_get_value_nu74s64 {
    gm_frame h;
    void * l0; /* b */
    uint32_t l2; /* src */
    uint64_t l4; /* n */
    gm_b0_1 ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_uc552lr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_in_shadow_dra8o49 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_is_own_snp7sgq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_quick_qgkp1he {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_td9pjmr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_nkn0rq8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_of_3jjrs0s {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_new_ins_0iqo16j {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    uint32_t ret;
};
struct gm_fr_of_75m0lid {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_often_n91btg8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_owned_ter9cet {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_pointer_0375rn1 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_ptr_mt_e6bhfsa {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_push_7g6eqp6 {
    gm_frame h;
    gm_tv02ib90236ti l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_7o6oubd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_bukvb3e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_ajkmq73 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_bytes_mhuqh5l {
    gm_frame h;
    void * l0; /* b */
    gm_thpdbp3q7rdrc l5; /* r */
    uint32_t l7; /* aux */
    uint64_t l8; /* word */
    gm_b0_1 ret;
};
struct gm_fr_put_pointer_pqv7kn5 {
    gm_frame h;
    void * l0; /* b */
    uint32_t l1; /* p */
    uint32_t l2; /* v */
    gm_b0_1 ret;
};
struct gm_fr_put_value_lnna01v {
    gm_frame h;
    void * l0; /* b */
    uint32_t l1; /* dst */
    uint64_t l4; /* n */
    gm_b0_1 ret;
};
struct gm_fr_quiet_end_o4nnt3i {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_rarely_j8asek0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reach_muiq3fp {
    gm_frame h;
    gm_thpdbp3q7rdrc ret;
};
struct gm_fr_record_of_6emmadd {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_80s6ctu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hvk9f35 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_pedoaml {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_set_const_9hmlvgl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_set_spot_vqjjkja {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_set_usize_8qtq7ms {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_shadow_s5t16ca {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_side_of_jvc0u51 {
    gm_frame h;
    gm_tuae49dkifkg0 ret;
};
struct gm_fr_sig_mix_sqdekle {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_size_of_na7dscb {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_slot_bytes_lhh2p0m {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_spot_of_bu22tqf {
    gm_frame h;
    gm_tgd79ackp4o1m ret;
};
struct gm_fr_start_0o17kvs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_usual_e0bna1d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_view_of_a078il8 {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_views_begin_0sjie6k {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_views_end_s2e07mf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_views_forget_t14o7oq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_whole_vtppn5c {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_with_caps_qi9kdrv {
    gm_frame h;
    uint64_t ret;
};
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_bare_ffjg4rq(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_bare_ffjg4rq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_bare_ffjg4rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_tcc1rq4n1avb2 gm_f_call_3prpu33(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_call_npmfkm1(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_call_p23rrnb(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_call_ptr_rt_pod50li(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint32_t gm_f_call_rt_7ejf901(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint32_t gm_f_call_rt_7ejf901_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint32_t gm_f_call_rt_7ejf901_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_call_smtg24n(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint64_t gm_f_cap_key_qnjfna4(void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_cap_of_5grgmk5(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_cap_of_5grgmk5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_cap_of_5grgmk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_get_pn40jho(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_get_pn40jho_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_get_pn40jho_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_read_n45nrkk(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_read_n45nrkk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_read_n45nrkk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_checked_write_i3hoj09(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_checked_write_i3hoj09_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_checked_write_i3hoj09_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, gm_closure a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_5c1pdns(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_5c1pdns_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_5c1pdns_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_imm_qaovhot(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_imm_qaovhot_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_imm_qaovhot_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_copy_caps_7nhucp2(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint32_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_copy_caps_7nhucp2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint32_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_copy_caps_7nhucp2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint32_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_copy_mem_bs0tmiu(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_copy_mem_bs0tmiu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_copy_mem_bs0tmiu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
inline __attribute__((aligned(4))) uint32_t gm_f_count_ncci55h(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_count_ncci55h_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_count_ncci55h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_do_rt_45seaif(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_do_rt_45seaif_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_do_rt_45seaif_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dlji8pk(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_uqno19f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_uqno19f_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_uqno19f_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_extern_2qrpc5q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) uint32_t gm_f_extern_2qrpc5q_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) uint32_t gm_f_extern_2qrpc5q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_hv8tesi(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_q7vjs04(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_25(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_forget_4cdmaj2(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_get_cap_1o3p8vj(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_get_cap_1o3p8vj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_get_cap_1o3p8vj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_get_mem_0eoode2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_get_mem_0eoode2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_get_mem_0eoode2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_get_pointer_8e1sjn8(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_get_pointer_8e1sjn8_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_get_pointer_8e1sjn8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_sfe481k(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_get_usize_5hmm8k3(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_get_usize_5hmm8k3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_get_usize_5hmm8k3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_get_value_nu74s64(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_get_value_nu74s64_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_get_value_nu74s64_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_goto_7ergjtc(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_goto_7ergjtc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_goto_7ergjtc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_uc552lr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_uc552lr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_uc552lr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_in_shadow_dra8o49(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_in_shadow_dra8o49_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_in_shadow_dra8o49_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_otljluv(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_insert_d2f3mei(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_insert_d2f3mei_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_insert_d2f3mei_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_int_8pufbas(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_int_8pufbas_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_int_8pufbas_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_own_snp7sgq(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_quick_qgkp1he(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_of_3jjrs0s(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_new_ikg6167(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ikg6167_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ikg6167_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_slot_0agjbb3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_new_slot_0agjbb3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_new_slot_0agjbb3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint64_t gm_f_of_75m0lid(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) uint32_t gm_f_offset_8v9plgf(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_offset_8v9plgf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_offset_8v9plgf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) void gm_f_often_n91btg8(void * a0);
__attribute__((aligned(4))) uint32_t gm_f_op2_b8ruras(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op2_b8ruras_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op2_b8ruras_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op_imm_6gjhs1o(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op_imm_6gjhs1o_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op_imm_6gjhs1o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
inline __attribute__((aligned(4))) uint32_t gm_f_owned_ter9cet(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_owned_ter9cet_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_owned_ter9cet_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_pointer_0375rn1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_pointer_0375rn1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_pointer_0375rn1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_ptr_mt_e6bhfsa(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bukvb3e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bukvb3e_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bukvb3e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ajkmq73(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ajkmq73_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ajkmq73_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_bytes_mhuqh5l(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_bytes_mhuqh5l_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_bytes_mhuqh5l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_closure a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_pointer_pqv7kn5(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_pointer_pqv7kn5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_pointer_pqv7kn5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_value_lnna01v(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_value_lnna01v_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_value_lnna01v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) uint64_t gm_f_quiet_end_o4nnt3i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) uint64_t gm_f_quiet_end_o4nnt3i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) uint64_t gm_f_quiet_end_o4nnt3i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) uint8_t gm_f_quiet_t6jn2ka(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_quiet_t6jn2ka_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_quiet_t6jn2ka_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_rarely_j8asek0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_rarely_j8asek0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_rarely_j8asek0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_thpdbp3q7rdrc gm_f_reach_muiq3fp(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint8_t a3, uint8_t a4);
__attribute__((aligned(4))) gm_thpdbp3q7rdrc gm_f_reach_muiq3fp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint8_t a3, uint8_t a4);
__attribute__((aligned(4))) gm_thpdbp3q7rdrc gm_f_reach_muiq3fp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint8_t a3, uint8_t a4);
__attribute__((aligned(4))) uint32_t gm_f_record_of_6emmadd(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_record_of_6emmadd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_record_of_6emmadd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_pedoaml(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_pedoaml_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_pedoaml_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_cap_c91c956(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_cap_c91c956_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_cap_c91c956_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint32_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_const_9hmlvgl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3, uint64_t a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_const_9hmlvgl_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3, uint64_t a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_const_9hmlvgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_mem_ki6qrhr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_mem_ki6qrhr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_mem_ki6qrhr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3, uint64_t a4);
__attribute__((aligned(4))) uint32_t gm_f_set_spot_vqjjkja(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_set_spot_vqjjkja_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_set_spot_vqjjkja_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_usize_8qtq7ms(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_usize_8qtq7ms_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_usize_8qtq7ms_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
inline __attribute__((aligned(4))) uint32_t gm_f_shadow_s5t16ca(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_shadow_s5t16ca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_shadow_s5t16ca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_side_of_jvc0u51(void *gm_out, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_sig_mix_sqdekle(uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_site_addr_1mh4a9l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) void gm_f_spot_of_bu22tqf(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_cs2ol0jh1r0gjb gm_f_spot_of_bu22tqf_c(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_sym_addr_mpd3avl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_sym_addr_mpd3avl_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_sym_addr_mpd3avl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_usual_e0bna1d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_usual_e0bna1d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_usual_e0bna1d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_view_of_a078il8(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_view_of_a078il8_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_view_of_a078il8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_views_begin_0sjie6k(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_views_begin_0sjie6k_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_views_begin_0sjie6k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_views_end_s2e07mf(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_views_end_s2e07mf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_views_end_s2e07mf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_views_forget_t14o7oq(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_views_forget_t14o7oq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_views_forget_t14o7oq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_false_b3lgoa0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_false_b3lgoa0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_false_b3lgoa0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_true_i5i48vj(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_true_i5i48vj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_true_i5i48vj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_whole_vtppn5c(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint32_t gm_f_whole_vtppn5c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint32_t gm_f_whole_vtppn5c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint64_t gm_f_with_caps_qi9kdrv(void * a0, uint64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_with_side_l5indmj(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_with_side_l5indmj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_with_side_l5indmj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_zero_caps_88qlluu(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_zero_caps_88qlluu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_zero_caps_88qlluu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_zero_mem_ubjichp(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_zero_mem_ubjichp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_zero_mem_ubjichp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h);
extern const uint8_t gm_cdeitfka372[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_2[1] __attribute__((aligned(1)));
extern const gm_k9p3mkeb46p_t gm_k9p3mkeb46p[1] __attribute__((aligned(8)));
extern const uint8_t gm_kfire8m185v[24] __attribute__((aligned(8)));
extern const uint8_t gm_kpt1jk9keqg[24] __attribute__((aligned(8)));
extern const uint8_t gm_s3rduasr5hadf[15];
extern const uint8_t gm_s698f88psjcgf[12];
extern const uint8_t gm_scv45u0ruf32i[12];
extern const uint8_t gm_sgh2mqgpmv8vm[11];
extern const uint8_t gm_skdcp7opvjnbt[15];
extern const uint8_t gm_slnmdo5kj2aqh[11];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcb9ccvcdlp6nm[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclihpvinlr4pp[];
extern const char gm_srcmi6k1ff8buo5[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_sujfl2e5uresm[16];
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_jpm83m4 F;
    void * gm_l0; /* b */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
    uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
    if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcb9ccvcdlp6nm, 427, 5);
    void * t10 = (void *)(((uint8_t *)t6) + (uintptr_t)t9 * 88);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_l2;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_jpm83m4 F;
    void * gm_l0; /* b */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
    uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
    if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcb9ccvcdlp6nm, 427, 5);
    void * t10 = (void *)(((uint8_t *)t6) + (uintptr_t)t9 * 88);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_l2;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_jpm83m4 F;
    void * gm_l0; /* b */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
    uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
    if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcb9ccvcdlp6nm, 427, 5);
    void * t10 = (void *)(((uint8_t *)t6) + (uintptr_t)t9 * 88);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_l2;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_bare_ffjg4rq(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_bare_ffjg4rq F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* v */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_tuae49dkifkg0 t4;
    GM_ST(uint8_t, (uint8_t *)&t4 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t4 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t4 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t4 + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&t4 + 16, 0);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)0ULL));
    uint32_t t5 = gm_f_with_side_l5indmj((void *)NULL, cx, NULL, t2, t3, &t4);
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
inline __attribute__((aligned(4))) uint32_t gm_f_bare_ffjg4rq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_bare_ffjg4rq F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* v */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_tuae49dkifkg0 t4;
    GM_ST(uint8_t, (uint8_t *)&t4 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t4 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t4 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t4 + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&t4 + 16, 0);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)0ULL));
    uint32_t t5 = gm_f_with_side_l5indmj_s8bq5vr((void *)NULL, cx, NULL, t2, t3, &t4);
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
inline __attribute__((aligned(4))) uint32_t gm_f_bare_ffjg4rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_bare_ffjg4rq F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* v */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_tuae49dkifkg0 t4;
    GM_ST(uint8_t, (uint8_t *)&t4 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t4 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t4 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t4 + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&t4 + 16, 0);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)0ULL));
    uint32_t t5 = gm_f_with_side_l5indmj_sso7d0d((void *)NULL, cx, NULL, t2, t3, &t4);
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
inline __attribute__((aligned(4))) uint32_t gm_f_cap_of_5grgmk5(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_cap_of_5grgmk5 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* v */
    uint32_t gm_l2; /* c */
    GM_STACK_CHECK(&F, 90u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l3;
    gm_tuae49dkifkg0 gm_l4;
    {
        {
            void * t4 = gm_l0;
            uint32_t t5 = gm_l1;
            gm_f_side_of_jvc0u51((void *)&gm_l4, t4, t5);
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)2ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            uint32_t t9 = gm_l2;
            gm_l3 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        void * t10 = gm_l0;
        uint32_t t11 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t10, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t11;
    }
gm_lb1:;
    uint32_t t12 = gm_l3;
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
inline __attribute__((aligned(4))) uint32_t gm_f_cap_of_5grgmk5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_cap_of_5grgmk5 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* v */
    uint32_t gm_l2; /* c */
    GM_STACK_CHECK(&F, 90u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l3;
    gm_tuae49dkifkg0 gm_l4;
    {
        {
            void * t4 = gm_l0;
            uint32_t t5 = gm_l1;
            gm_f_side_of_jvc0u51((void *)&gm_l4, t4, t5);
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)2ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            uint32_t t9 = gm_l2;
            gm_l3 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        void * t10 = gm_l0;
        uint32_t t11 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t10, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t11;
    }
gm_lb1:;
    uint32_t t12 = gm_l3;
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
inline __attribute__((aligned(4))) uint32_t gm_f_cap_of_5grgmk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_cap_of_5grgmk5 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* v */
    uint32_t gm_l2; /* c */
    GM_STACK_CHECK(&F, 90u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l3;
    gm_tuae49dkifkg0 gm_l4;
    {
        {
            void * t4 = gm_l0;
            uint32_t t5 = gm_l1;
            gm_f_side_of_jvc0u51((void *)&gm_l4, t4, t5);
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)2ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            uint32_t t9 = gm_l2;
            gm_l3 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        void * t10 = gm_l0;
        uint32_t t11 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t10, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t11;
    }
gm_lb1:;
    uint32_t t12 = gm_l3;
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
inline __attribute__((aligned(4))) uint32_t gm_f_count_ncci55h(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_count_ncci55h F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* v */
    GM_STACK_CHECK(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    int64_t t4;
    memset(&t4, 0, sizeof t4); memcpy(&t4, ((uint8_t *)&t3), sizeof t4 < 8 ? sizeof t4 : 8);
    uint32_t t5 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t2, t4);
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
inline __attribute__((aligned(4))) uint32_t gm_f_count_ncci55h_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_count_ncci55h F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* v */
    GM_STACK_CHECK(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    int64_t t4;
    memset(&t4, 0, sizeof t4); memcpy(&t4, ((uint8_t *)&t3), sizeof t4 < 8 ? sizeof t4 : 8);
    uint32_t t5 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t2, t4);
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
inline __attribute__((aligned(4))) uint32_t gm_f_count_ncci55h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_count_ncci55h F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* v */
    GM_STACK_CHECK(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    int64_t t4;
    memset(&t4, 0, sizeof t4); memcpy(&t4, ((uint8_t *)&t3), sizeof t4 < 8 ? sizeof t4 : 8);
    uint32_t t5 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t2, t4);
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
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_do_rt_45seaif(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_do_rt_45seaif F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* args */
    GM_STACK_CHECK(&F, 85u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)0ULL));
    uint32_t t6 = gm_f_call_rt_7ejf901((void *)NULL, cx, NULL, t2, t3, t5, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_do_rt_45seaif_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_do_rt_45seaif F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* args */
    GM_STACK_CHECK(&F, 85u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)0ULL));
    uint32_t t6 = gm_f_call_rt_7ejf901_s8bq5vr((void *)NULL, cx, NULL, t2, t3, t5, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_do_rt_45seaif_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_do_rt_45seaif F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* args */
    GM_STACK_CHECK(&F, 85u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)0ULL));
    uint32_t t6 = gm_f_call_rt_7ejf901_sso7d0d((void *)NULL, cx, NULL, t2, t3, t5, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dlji8pk(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dlji8pk F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_j41rrvu F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_uqno19f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_entry_uqno19f F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* default */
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_hv8tesi(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_uc552lr((void *)NULL, cx, NULL, t28);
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
    uint32_t t63 = gm_l1;
    uint64_t t64 = gm_l2;
    gm_tb31k5l794t7p t65;
    GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint64_t, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_uqno19f_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_entry_uqno19f F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* default */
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_hv8tesi(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_uc552lr_s8bq5vr((void *)NULL, cx, NULL, t28);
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
    uint32_t t63 = gm_l1;
    uint64_t t64 = gm_l2;
    gm_tb31k5l794t7p t65;
    GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint64_t, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_uqno19f_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_entry_uqno19f F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* default */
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
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_hv8tesi(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_uc552lr_sso7d0d((void *)NULL, cx, NULL, t28);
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
    uint32_t t63 = gm_l1;
    uint64_t t64 = gm_l2;
    gm_tb31k5l794t7p t65;
    GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint64_t, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_hv8tesi(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_hv8tesi F;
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_q7vjs04(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_q7vjs04 F;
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
    uint64_t t11 = gm_f_key_hash_nkn0rq8(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_hv8tesi(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_25(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_25 F;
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fresh_0dpu8tg F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_block_9e7d5je((void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fresh_0dpu8tg F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_block_9e7d5je_s8bq5vr((void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fresh_0dpu8tg F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_block_9e7d5je_sso7d0d((void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_sfe481k(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_sfe481k F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 181u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_q7vjs04(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tf5srh4mp4b3i t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 16) + 8));
    gm_tf5srh4mp4b3i t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[8] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_get_usize_5hmm8k3(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_get_usize_5hmm8k3 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint64_t gm_l2; /* off */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_t9qkh0rsooc8d t5 = gm_f_ptr_mt_e6bhfsa(t4);
    uint32_t t6 = gm_l1;
    uint64_t t7 = gm_l2;
    uint32_t t8 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t2, t5, t6, t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_get_usize_5hmm8k3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_get_usize_5hmm8k3 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint64_t gm_l2; /* off */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_t9qkh0rsooc8d t5 = gm_f_ptr_mt_e6bhfsa(t4);
    uint32_t t6 = gm_l1;
    uint64_t t7 = gm_l2;
    uint32_t t8 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t2, t5, t6, t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_get_usize_5hmm8k3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_get_usize_5hmm8k3 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint64_t gm_l2; /* off */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_t9qkh0rsooc8d t5 = gm_f_ptr_mt_e6bhfsa(t4);
    uint32_t t6 = gm_l1;
    uint64_t t7 = gm_l2;
    uint32_t t8 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t2, t5, t6, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_uc552lr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_uc552lr F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_25));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_uc552lr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_uc552lr F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_s8bq5vr((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_25));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_uc552lr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_uc552lr F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_25));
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
inline __attribute__((aligned(4))) uint32_t gm_f_in_shadow_dra8o49(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_in_shadow_dra8o49 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* aux */
    uint32_t gm_l2; /* off */
    GM_STACK_CHECK(&F, 95u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 496));
    uint8_t t7 = ((t6 == ((uint64_t)4ULL)));
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)9ULL));
    if (t7) {
        void * t9 = gm_l0;
        uint32_t t10 = gm_l2;
        gm_t9qkh0rsooc8d t11;
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)11ULL));
        uint32_t t12 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t9, t11, t10, ((int64_t)2LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t12;
    } else {
        uint32_t t13 = gm_l2;
        gm_l3 = t13;
    }
    uint32_t t14 = gm_l3;
    uint32_t t15 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t2, t8, t3, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) uint32_t gm_f_in_shadow_dra8o49_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_in_shadow_dra8o49 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* aux */
    uint32_t gm_l2; /* off */
    GM_STACK_CHECK(&F, 95u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 496));
    uint8_t t7 = ((t6 == ((uint64_t)4ULL)));
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)9ULL));
    if (t7) {
        void * t9 = gm_l0;
        uint32_t t10 = gm_l2;
        gm_t9qkh0rsooc8d t11;
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)11ULL));
        uint32_t t12 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t9, t11, t10, ((int64_t)2LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t12;
    } else {
        uint32_t t13 = gm_l2;
        gm_l3 = t13;
    }
    uint32_t t14 = gm_l3;
    uint32_t t15 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t2, t8, t3, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) uint32_t gm_f_in_shadow_dra8o49_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_in_shadow_dra8o49 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* aux */
    uint32_t gm_l2; /* off */
    GM_STACK_CHECK(&F, 95u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 496));
    uint8_t t7 = ((t6 == ((uint64_t)4ULL)));
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)9ULL));
    if (t7) {
        void * t9 = gm_l0;
        uint32_t t10 = gm_l2;
        gm_t9qkh0rsooc8d t11;
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)11ULL));
        uint32_t t12 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t9, t11, t10, ((int64_t)2LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t12;
    } else {
        uint32_t t13 = gm_l2;
        gm_l3 = t13;
    }
    uint32_t t14 = gm_l3;
    uint32_t t15 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t2, t8, t3, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_own_snp7sgq(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_own_snp7sgq F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 51u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tgd79ackp4o1m gm_l2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_f_spot_of_bu22tqf((void *)&gm_l2, t2, t3);
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)&gm_l2));
    F.ret = t4;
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
inline __attribute__((aligned(4))) void gm_f_kind_of_3jjrs0s(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_of_3jjrs0s F;
    void * gm_l0; /* g */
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
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 346, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 346, 5);
    uint32_t t11 = (uint32_t)t10;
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6_s8bq5vr((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 346, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 346, 5);
    uint32_t t11 = (uint32_t)t10;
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 346, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 346, 5);
    uint32_t t11 = (uint32_t)t10;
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
inline __attribute__((aligned(4))) uint64_t gm_f_of_75m0lid(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_of_75m0lid F;
    uint32_t gm_l0; /* v */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l1;
    uint32_t t2 = gm_l0;
    uint8_t t3 = ((t2 == ((uint32_t)4294967295ULL)));
    if (t3) {
        gm_l1 = ((uint64_t)0ULL);
    } else {
        void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_cap_key_qnjfna4 *)((&F.h)->up))->l0));
        uint32_t t5 = gm_l0;
        uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_cap_key_qnjfna4 *)((&F.h)->up))->l2));
        uint32_t r7; bool o8 = __builtin_add_overflow(t6, ((uint32_t)1ULL), &r7);
        if (o8) gm_trap("integer overflow in `+`", gm_srcmi6k1ff8buo5, 84, 68);
        uint32_t t9 = r7;
        uint64_t t10 = gm_f_cap_key_qnjfna4(t4, t5, t9);
        gm_l1 = t10;
    }
    uint64_t t11 = gm_l1;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_often_n91btg8(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_often_n91btg8 F;
    void * gm_l0; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 25u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)t3) + 589));
    GM_ST(uint8_t, (((uint8_t *)t2) + 588), t4);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint32_t gm_f_owned_ter9cet(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_owned_ter9cet F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_f_set_spot_vqjjkja((void *)NULL, cx, NULL, t2, t3, &(*(gm_tgd79ackp4o1m *)((uint8_t *)gm_kpt1jk9keqg)));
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
inline __attribute__((aligned(4))) uint32_t gm_f_owned_ter9cet_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_owned_ter9cet F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_f_set_spot_vqjjkja_s8bq5vr((void *)NULL, cx, NULL, t2, t3, &(*(gm_tgd79ackp4o1m *)((uint8_t *)gm_kpt1jk9keqg)));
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
inline __attribute__((aligned(4))) uint32_t gm_f_owned_ter9cet_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_owned_ter9cet F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_f_set_spot_vqjjkja_sso7d0d((void *)NULL, cx, NULL, t2, t3, &(*(gm_tgd79ackp4o1m *)((uint8_t *)gm_kpt1jk9keqg)));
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
inline __attribute__((aligned(4))) uint32_t gm_f_pointer_0375rn1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_pointer_0375rn1 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* v */
    uint32_t gm_l2; /* c */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_tuae49dkifkg0 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t5 + 16, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)2ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t4);
    uint32_t t6 = gm_f_with_side_l5indmj((void *)NULL, cx, NULL, t2, t3, &t5);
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
inline __attribute__((aligned(4))) uint32_t gm_f_pointer_0375rn1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_pointer_0375rn1 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* v */
    uint32_t gm_l2; /* c */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_tuae49dkifkg0 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t5 + 16, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)2ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t4);
    uint32_t t6 = gm_f_with_side_l5indmj_s8bq5vr((void *)NULL, cx, NULL, t2, t3, &t5);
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
inline __attribute__((aligned(4))) uint32_t gm_f_pointer_0375rn1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_pointer_0375rn1 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* v */
    uint32_t gm_l2; /* c */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_tuae49dkifkg0 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t5 + 16, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)2ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t4);
    uint32_t t6 = gm_f_with_side_l5indmj_sso7d0d((void *)NULL, cx, NULL, t2, t3, &t5);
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_ptr_mt_e6bhfsa(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ptr_mt_e6bhfsa F;
    void * gm_l0; /* g */
    GM_STACK_CHECK_SHALLOW(&F, 31u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 496));
    uint8_t t4 = ((t3 == ((uint64_t)4ULL)));
    if (t4) {
        gm_t9qkh0rsooc8d t5;
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)5ULL));
        gm_l1 = t5;
    } else {
        gm_t9qkh0rsooc8d t6;
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)7ULL));
        gm_l1 = t6;
    }
    gm_t9qkh0rsooc8d t7 = gm_l1;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_hvk9f35_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_hvk9f35_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bukvb3e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bukvb3e F;
    void * gm_l0; /* l */
    gm_tgd79ackp4o1m gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_dlji8pk();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_pedoaml((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bukvb3e_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bukvb3e F;
    void * gm_l0; /* l */
    gm_tgd79ackp4o1m gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_dlji8pk();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_pedoaml_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bukvb3e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bukvb3e F;
    void * gm_l0; /* l */
    gm_tgd79ackp4o1m gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_dlji8pk();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_pedoaml_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_2onqfca_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ajkmq73(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_put_ajkmq73 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint64_t t4 = gm_l2;
    gm_f_entry_uqno19f((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint64_t t7 = gm_l2;
        GM_ST(uint64_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ajkmq73_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_put_ajkmq73 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint64_t t4 = gm_l2;
    gm_f_entry_uqno19f_s8bq5vr((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint64_t t7 = gm_l2;
        GM_ST(uint64_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ajkmq73_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_put_ajkmq73 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint64_t t4 = gm_l2;
    gm_f_entry_uqno19f_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint64_t t7 = gm_l2;
        GM_ST(uint64_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_rarely_j8asek0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_rarely_j8asek0 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)t3) + 588));
    GM_ST(uint8_t, (((uint8_t *)t2) + 589), t4);
    void * t5 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t5) + 588), ((uint8_t)1));
    void * t6 = gm_l0;
    uint32_t t7 = gm_l1;
    gm_b0_1 t8 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_rarely_j8asek0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_rarely_j8asek0 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)t3) + 588));
    GM_ST(uint8_t, (((uint8_t *)t2) + 589), t4);
    void * t5 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t5) + 588), ((uint8_t)1));
    void * t6 = gm_l0;
    uint32_t t7 = gm_l1;
    gm_b0_1 t8 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_rarely_j8asek0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_rarely_j8asek0 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)t3) + 588));
    GM_ST(uint8_t, (((uint8_t *)t2) + 589), t4);
    void * t5 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t5) + 588), ((uint8_t)1));
    void * t6 = gm_l0;
    uint32_t t7 = gm_l1;
    gm_b0_1 t8 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_pedoaml(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_pedoaml F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_pedoaml_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_pedoaml F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_pedoaml_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_pedoaml F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_const_9hmlvgl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3, uint64_t a4) {
    struct gm_fr_set_const_9hmlvgl F;
    void * gm_l0; /* b */
    gm_t9qkh0rsooc8d gm_l1; /* mt */
    uint32_t gm_l2; /* a */
    int64_t gm_l3; /* v */
    uint64_t gm_l4; /* off */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint32_t t4 = gm_l2;
    void * t5 = gm_l0;
    int64_t t6 = gm_l3;
    uint32_t t7 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t8 = gm_l4;
    gm_b0_1 t9 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t2, t3, t4, t7, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_const_9hmlvgl_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3, uint64_t a4) {
    struct gm_fr_set_const_9hmlvgl F;
    void * gm_l0; /* b */
    gm_t9qkh0rsooc8d gm_l1; /* mt */
    uint32_t gm_l2; /* a */
    int64_t gm_l3; /* v */
    uint64_t gm_l4; /* off */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint32_t t4 = gm_l2;
    void * t5 = gm_l0;
    int64_t t6 = gm_l3;
    uint32_t t7 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t8 = gm_l4;
    gm_b0_1 t9 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t2, t3, t4, t7, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_const_9hmlvgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3, uint64_t a4) {
    struct gm_fr_set_const_9hmlvgl F;
    void * gm_l0; /* b */
    gm_t9qkh0rsooc8d gm_l1; /* mt */
    uint32_t gm_l2; /* a */
    int64_t gm_l3; /* v */
    uint64_t gm_l4; /* off */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint32_t t4 = gm_l2;
    void * t5 = gm_l0;
    int64_t t6 = gm_l3;
    uint32_t t7 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t8 = gm_l4;
    gm_b0_1 t9 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4, t7, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_usize_8qtq7ms(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3) {
    struct gm_fr_set_usize_8qtq7ms F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint32_t gm_l2; /* v */
    uint64_t gm_l3; /* off */
    GM_STACK_CHECK(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_t9qkh0rsooc8d t5 = gm_f_ptr_mt_e6bhfsa(t4);
    uint32_t t6 = gm_l1;
    uint32_t t7 = gm_l2;
    uint64_t t8 = gm_l3;
    gm_b0_1 t9 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t2, t5, t6, t7, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_usize_8qtq7ms_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3) {
    struct gm_fr_set_usize_8qtq7ms F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint32_t gm_l2; /* v */
    uint64_t gm_l3; /* off */
    GM_STACK_CHECK(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_t9qkh0rsooc8d t5 = gm_f_ptr_mt_e6bhfsa(t4);
    uint32_t t6 = gm_l1;
    uint32_t t7 = gm_l2;
    uint64_t t8 = gm_l3;
    gm_b0_1 t9 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t2, t5, t6, t7, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_usize_8qtq7ms_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3) {
    struct gm_fr_set_usize_8qtq7ms F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint32_t gm_l2; /* v */
    uint64_t gm_l3; /* off */
    GM_STACK_CHECK(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_t9qkh0rsooc8d t5 = gm_f_ptr_mt_e6bhfsa(t4);
    uint32_t t6 = gm_l1;
    uint32_t t7 = gm_l2;
    uint64_t t8 = gm_l3;
    gm_b0_1 t9 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t2, t5, t6, t7, t8);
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
inline __attribute__((aligned(4))) uint32_t gm_f_shadow_s5t16ca(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_shadow_s5t16ca F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* rec */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 496) + 320));
    uint32_t t7 = gm_f_get_usize_5hmm8k3((void *)NULL, cx, NULL, t2, t3, t6);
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
inline __attribute__((aligned(4))) uint32_t gm_f_shadow_s5t16ca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_shadow_s5t16ca F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* rec */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 496) + 320));
    uint32_t t7 = gm_f_get_usize_5hmm8k3_s8bq5vr((void *)NULL, cx, NULL, t2, t3, t6);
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
inline __attribute__((aligned(4))) uint32_t gm_f_shadow_s5t16ca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_shadow_s5t16ca F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* rec */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 496) + 320));
    uint32_t t7 = gm_f_get_usize_5hmm8k3_sso7d0d((void *)NULL, cx, NULL, t2, t3, t6);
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
inline __attribute__((aligned(4))) void gm_f_side_of_jvc0u51(void *gm_out, void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_side_of_jvc0u51 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 93u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tuae49dkifkg0 gm_l2;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 432) + 8));
    uint8_t t6 = (t3 < t5);
    if (t6) {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, (((uint8_t *)t7) + 432));
        uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 432) + 8));
        uint32_t t10 = gm_l1;
        if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srclihpvinlr4pp, 106, 79);
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)t8) + (uintptr_t)t10 * 24), 24);
    } else {
        GM_ST(uint8_t, (uint8_t *)&gm_l2 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l2 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l2 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l2 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l2 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l2 + 0), ((uint8_t)0ULL));
    }
    memmove(gm_out, ((uint8_t *)&gm_l2), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint64_t gm_f_sig_mix_sqdekle(uint64_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sig_mix_sqdekle F;
    uint64_t gm_l0; /* h */
    uint64_t gm_l1; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint64_t t4 = (uint64_t)(t2 ^ t3);
    uint64_t t5 = (uint64_t)((uint64_t)t4 * (uint64_t)((uint64_t)1099511628211ULL));
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_na7dscb F;
    void * gm_l0; /* g */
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_na7dscb F;
    void * gm_l0; /* g */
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
    gm_f_layout_a5ovnrm_s8bq5vr((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_na7dscb F;
    void * gm_l0; /* g */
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
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_slot_bytes_lhh2p0m F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    uint32_t t7 = gm_f_new_slot_0agjbb3((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = gm_f_slot_addr_46umsoc((void *)NULL, cx, NULL, t2, t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_slot_bytes_lhh2p0m F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    uint32_t t7 = gm_f_new_slot_0agjbb3_s8bq5vr((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = gm_f_slot_addr_46umsoc_s8bq5vr((void *)NULL, cx, NULL, t2, t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_slot_bytes_lhh2p0m F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    uint32_t t7 = gm_f_new_slot_0agjbb3_sso7d0d((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = gm_f_slot_addr_46umsoc_sso7d0d((void *)NULL, cx, NULL, t2, t7);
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
inline __attribute__((aligned(4))) void gm_f_spot_of_bu22tqf(void *gm_out, void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_spot_of_bu22tqf F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 93u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tgd79ackp4o1m gm_l2;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 472) + 8));
    uint8_t t6 = (t3 < t5);
    if (t6) {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, (((uint8_t *)t7) + 472));
        uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 472) + 8));
        uint32_t t10 = gm_l1;
        if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcmi6k1ff8buo5, 118, 79);
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)t8) + (uintptr_t)t10 * 24), 24);
    } else {
        GM_ST(uint8_t, (uint8_t *)&gm_l2 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l2 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l2 + 0), ((uint8_t)0));
        GM_ST(uint32_t, ((uint8_t *)&gm_l2 + 4), ((uint32_t)4294967295ULL));
        GM_ST(uint64_t, ((uint8_t *)&gm_l2 + 8), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&gm_l2 + 16), ((uint64_t)0ULL));
    }
    memmove(gm_out, ((uint8_t *)&gm_l2), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_start_0o17kvs F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)((((uint8_t *)t2) + 8) + 128);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((((uint8_t *)t6) + 8) + 88));
    uint64_t t8 = GM_LD(uint64_t, (((((uint8_t *)t6) + 8) + 88) + 8));
    uint32_t t9 = gm_l1;
    if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_srcb9ccvcdlp6nm, 441, 5);
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 588));
    GM_ST(uint8_t, ((((uint8_t *)t7) + (uintptr_t)t9 * 88) + 80), t11);
    void * t12 = gm_l0;
    uint32_t t13 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t12) + 584), t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_start_0o17kvs F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)((((uint8_t *)t2) + 8) + 128);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((((uint8_t *)t6) + 8) + 88));
    uint64_t t8 = GM_LD(uint64_t, (((((uint8_t *)t6) + 8) + 88) + 8));
    uint32_t t9 = gm_l1;
    if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_srcb9ccvcdlp6nm, 441, 5);
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 588));
    GM_ST(uint8_t, ((((uint8_t *)t7) + (uintptr_t)t9 * 88) + 80), t11);
    void * t12 = gm_l0;
    uint32_t t13 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t12) + 584), t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_start_0o17kvs F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)((((uint8_t *)t2) + 8) + 128);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((((uint8_t *)t6) + 8) + 88));
    uint64_t t8 = GM_LD(uint64_t, (((((uint8_t *)t6) + 8) + 88) + 8));
    uint32_t t9 = gm_l1;
    if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_srcb9ccvcdlp6nm, 441, 5);
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 588));
    GM_ST(uint8_t, ((((uint8_t *)t7) + (uintptr_t)t9 * 88) + 80), t11);
    void * t12 = gm_l0;
    uint32_t t13 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t12) + 584), t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) uint64_t gm_f_with_caps_qi9kdrv(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_with_caps_qi9kdrv F;
    void * gm_l0; /* g */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 496));
    if (t4 == 0) gm_trap("division by zero", gm_srclihpvinlr4pp, 98, 54);
    uint64_t t5 = (uint64_t)(((uint64_t)8ULL) / t4);
    uint64_t t6 = gm_l1;
    uint64_t r7; bool o8 = __builtin_mul_overflow(t5, t6, &r7);
    if (o8) gm_trap("integer overflow in `*`", gm_srclihpvinlr4pp, 98, 54);
    uint64_t t9 = r7;
    uint64_t r10; bool o11 = __builtin_add_overflow(t2, t9, &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srclihpvinlr4pp, 98, 50);
    uint64_t t12 = r10;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint32_t, v));
}
inline __attribute__((aligned(4))) gm_tcc1rq4n1avb2 gm_f_call_3prpu33(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_call_3prpu33 F;
    gm_tnvjvq9sj1ue3 gm_l0; /* <temporary array> */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_pointer_8e1sjn8 *)((&F.h)->up))->l0));
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3rduasr5hadf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(14));
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_pointer_8e1sjn8 *)((&F.h)->up))->l0));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_get_pointer_8e1sjn8 *)((&F.h)->up))->l1));
    uint32_t t6 = gm_f_bare_ffjg4rq((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_get_pointer_8e1sjn8 *)((&F.h)->up))->l2));
    void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_pointer_8e1sjn8 *)((&F.h)->up))->l0));
    void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_pointer_8e1sjn8 *)((&F.h)->up))->l0));
    gm_tl874t2atnlh3 t10 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t9) + 976));
    uint32_t t11 = gm_f_site_addr_1mh4a9l((void *)NULL, cx, NULL, t8, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnvjvq9sj1ue3 t12;
    GM_ST(uint32_t, ((uint8_t *)&t12 + 0), t6);
    GM_ST(uint32_t, ((uint8_t *)&t12 + 4), t7);
    GM_ST(uint32_t, ((uint8_t *)&t12 + 8), t11);
    gm_l0 = t12;
    void * t13 = (void *)((uint8_t *)&gm_l0);
    uint64_t t14 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(((uint8_t *)t13 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(t14));
    uint32_t t16 = gm_f_call_ptr_rt_pod50li((void *)NULL, cx, NULL, t2, t3, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t16;
    uint32_t t17 = gm_l1;
    void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_pointer_8e1sjn8 *)((&F.h)->up))->l0));
    uint32_t t19 = gm_l1;
    uint32_t t20 = gm_f_cap_of_5grgmk5((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tcc1rq4n1avb2 t21;
    GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t17);
    GM_ST(uint32_t, ((uint8_t *)&t21 + 4), t20);
    F.ret = t21;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_call_npmfkm1(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint64_t a1) {
    struct gm_fr_call_npmfkm1 F;
    uint32_t gm_l0; /* to */
    uint64_t gm_l1; /* d */
    gm_tp2nehb65hpoj gm_l2; /* <temporary array> */
    GM_STACK_CHECK(&F, 228u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_value_nu74s64 *)((&F.h)->up))->l0));
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slnmdo5kj2aqh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_value_nu74s64 *)((&F.h)->up))->l0));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_get_value_nu74s64 *)((&F.h)->up))->l2));
    uint32_t t6 = gm_f_bare_ffjg4rq((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_value_nu74s64 *)((&F.h)->up))->l0));
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_get_value_nu74s64 *)((&F.h)->up))->l2));
    uint32_t t9 = gm_f_cap_of_5grgmk5((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t10 = gm_l0;
    void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_value_nu74s64 *)((&F.h)->up))->l0));
    uint32_t t12 = gm_l0;
    uint64_t t13 = gm_l1;
    uint32_t t14 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t11, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t15 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_value_nu74s64 *)((&F.h)->up))->l0));
    uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_get_value_nu74s64 *)((&F.h)->up))->l4));
    uint32_t t17 = gm_f_count_ncci55h((void *)NULL, cx, NULL, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_value_nu74s64 *)((&F.h)->up))->l0));
    void * t19 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_value_nu74s64 *)((&F.h)->up))->l0));
    gm_tl874t2atnlh3 t20 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t19) + 976));
    uint32_t t21 = gm_f_site_addr_1mh4a9l((void *)NULL, cx, NULL, t18, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tp2nehb65hpoj t22;
    GM_ST(uint32_t, ((uint8_t *)&t22 + 0), t6);
    GM_ST(uint32_t, ((uint8_t *)&t22 + 4), t9);
    GM_ST(uint32_t, ((uint8_t *)&t22 + 8), t10);
    GM_ST(uint32_t, ((uint8_t *)&t22 + 12), t14);
    GM_ST(uint32_t, ((uint8_t *)&t22 + 16), t17);
    GM_ST(uint32_t, ((uint8_t *)&t22 + 20), t21);
    gm_l2 = t22;
    void * t23 = (void *)((uint8_t *)&gm_l2);
    uint64_t t24 = ((uintptr_t)((uint64_t)6ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t25;
    GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t23 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
    gm_b0_1 t26 = gm_f_do_rt_45seaif((void *)NULL, cx, NULL, t2, t3, t25);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_call_p23rrnb(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint64_t a1) {
    struct gm_fr_call_p23rrnb F;
    uint32_t gm_l0; /* from */
    uint64_t gm_l1; /* d */
    gm_tp2nehb65hpoj gm_l2; /* <temporary array> */
    GM_STACK_CHECK(&F, 228u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_value_lnna01v *)((&F.h)->up))->l0));
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scv45u0ruf32i));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_value_lnna01v *)((&F.h)->up))->l0));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_put_value_lnna01v *)((&F.h)->up))->l1));
    uint32_t t6 = gm_f_bare_ffjg4rq((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_value_lnna01v *)((&F.h)->up))->l0));
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_put_value_lnna01v *)((&F.h)->up))->l1));
    uint32_t t9 = gm_f_cap_of_5grgmk5((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t10 = gm_l0;
    void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_value_lnna01v *)((&F.h)->up))->l0));
    uint32_t t12 = gm_l0;
    uint64_t t13 = gm_l1;
    uint32_t t14 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t11, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t15 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_value_lnna01v *)((&F.h)->up))->l0));
    uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_put_value_lnna01v *)((&F.h)->up))->l4));
    uint32_t t17 = gm_f_count_ncci55h((void *)NULL, cx, NULL, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_value_lnna01v *)((&F.h)->up))->l0));
    void * t19 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_value_lnna01v *)((&F.h)->up))->l0));
    gm_tl874t2atnlh3 t20 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t19) + 976));
    uint32_t t21 = gm_f_site_addr_1mh4a9l((void *)NULL, cx, NULL, t18, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tp2nehb65hpoj t22;
    GM_ST(uint32_t, ((uint8_t *)&t22 + 0), t6);
    GM_ST(uint32_t, ((uint8_t *)&t22 + 4), t9);
    GM_ST(uint32_t, ((uint8_t *)&t22 + 8), t10);
    GM_ST(uint32_t, ((uint8_t *)&t22 + 12), t14);
    GM_ST(uint32_t, ((uint8_t *)&t22 + 16), t17);
    GM_ST(uint32_t, ((uint8_t *)&t22 + 20), t21);
    gm_l2 = t22;
    void * t23 = (void *)((uint8_t *)&gm_l2);
    uint64_t t24 = ((uintptr_t)((uint64_t)6ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t25;
    GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t23 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
    gm_b0_1 t26 = gm_f_do_rt_45seaif((void *)NULL, cx, NULL, t2, t3, t25);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_call_smtg24n(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_call_smtg24n F;
    gm_t0e287jdve4n8 gm_l0; /* <temporary array> */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_pointer_pqv7kn5 *)((&F.h)->up))->l0));
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sujfl2e5uresm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_pointer_pqv7kn5 *)((&F.h)->up))->l0));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_put_pointer_pqv7kn5 *)((&F.h)->up))->l1));
    uint32_t t6 = gm_f_bare_ffjg4rq((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_pointer_pqv7kn5 *)((&F.h)->up))->l0));
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_put_pointer_pqv7kn5 *)((&F.h)->up))->l1));
    uint32_t t9 = gm_f_cap_of_5grgmk5((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t10 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_pointer_pqv7kn5 *)((&F.h)->up))->l0));
    uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_put_pointer_pqv7kn5 *)((&F.h)->up))->l2));
    uint32_t t12 = gm_f_bare_ffjg4rq((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t13 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_pointer_pqv7kn5 *)((&F.h)->up))->l0));
    uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_put_pointer_pqv7kn5 *)((&F.h)->up))->l2));
    uint32_t t15 = gm_f_cap_of_5grgmk5((void *)NULL, cx, NULL, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t16 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_pointer_pqv7kn5 *)((&F.h)->up))->l0));
    void * t17 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_pointer_pqv7kn5 *)((&F.h)->up))->l0));
    gm_tl874t2atnlh3 t18 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t17) + 976));
    uint32_t t19 = gm_f_site_addr_1mh4a9l((void *)NULL, cx, NULL, t16, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t0e287jdve4n8 t20;
    GM_ST(uint32_t, ((uint8_t *)&t20 + 0), t6);
    GM_ST(uint32_t, ((uint8_t *)&t20 + 4), t9);
    GM_ST(uint32_t, ((uint8_t *)&t20 + 8), t12);
    GM_ST(uint32_t, ((uint8_t *)&t20 + 12), t15);
    GM_ST(uint32_t, ((uint8_t *)&t20 + 16), t19);
    gm_l0 = t20;
    void * t21 = (void *)((uint8_t *)&gm_l0);
    uint64_t t22 = ((uintptr_t)((uint64_t)5ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t21 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
    gm_b0_1 t24 = gm_f_do_rt_45seaif((void *)NULL, cx, NULL, t2, t3, t23);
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
__attribute__((aligned(4))) uint64_t gm_f_cap_key_qnjfna4(void * a0, uint32_t a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cap_key_qnjfna4 F;
    uint32_t gm_l1; /* c */
    uint64_t gm_l3; /* k */
    void * gm_l4; /* i */
    gm_closure gm_l5; /* of */
    GM_STACK_CHECK(&F, 930u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_tf5srh4mp4b3i gm_l6;
    uint64_t gm_l7;
    uint64_t gm_l8;
    uint64_t gm_l9;
    {
        {
            void * t22 = F.l0;
            void * t23 = (void *)(((uint8_t *)t22) + 512);
            uint32_t t24 = gm_l1;
            gm_tf5srh4mp4b3i t25 = gm_f_get_sfe481k(t23, t24);
            gm_l6 = t25;
            uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
            if (!t26) {
                goto gm_lb2;
            }
            uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
            gm_l3 = t27;
            uint64_t t28 = gm_l3;
            F.ret = t28;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t29 = F.l0;
    void * t30 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
    uint64_t t31 = GM_LD(uint64_t, (((((uint8_t *)t29) + 8) + 8) + 8));
    uint32_t t32 = gm_l1;
    if ((uintptr_t)t32 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t32, t31, gm_srcmi6k1ff8buo5, 82, 11);
    void * t33 = (void *)(((uint8_t *)t30) + (uintptr_t)t32 * 40);
    gm_l4 = t33;
    uint32_t t34 = F.l2;
    uint8_t t35 = (t34 > ((uint32_t)6ULL));
    if (t35) {
        uint32_t t36 = gm_l1;
        uint64_t t37 = (uint64_t)t36;
        uint64_t t38 = gm_f_sig_mix_sqdekle(((uint64_t)0ULL), t37);
        F.ret = t38;
        goto gm_fret;
    }
    gm_closure t39 = ((gm_closure){(void *)gm_f_of_75m0lid, (void *)&F.h, cx});
    gm_l5 = t39;
    void * t40 = gm_l4;
    {
        {
            {
                {
                    uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t40) + 0));
                    uint8_t t42 = (uint8_t)(t41 == ((uint8_t)3ULL));
                    if (!t42) {
                        goto gm_lb6;
                    }
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)t40) + 0));
                    uint8_t t44 = (uint8_t)(t43 == ((uint8_t)4ULL));
                    if (!t44) {
                        goto gm_lb7;
                    }
                    goto gm_lb5;
                }
gm_lb7:;
                {
                    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t40) + 0));
                    uint8_t t46 = (uint8_t)(t45 == ((uint8_t)5ULL));
                    if (!t46) {
                        goto gm_lb8;
                    }
                    goto gm_lb5;
                }
gm_lb8:;
                {
                    uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t40) + 0));
                    uint8_t t48 = (uint8_t)(t47 == ((uint8_t)6ULL));
                    if (!t48) {
                        goto gm_lb9;
                    }
                    goto gm_lb5;
                }
gm_lb9:;
                goto gm_lb4;
            }
gm_lb5:;
            void * t49 = gm_l4;
            gm_t9qkh0rsooc8d t50 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t49));
            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&t50) + 0));
            uint8_t t52 = (uint8_t)((t51 == ((uint8_t)3ULL)));
            gm_t9qkh0rsooc8d t53;
            GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)3ULL));
            uint64_t t54 = (uint64_t)(int64_t)t52;
            uint64_t r55; bool o56 = __builtin_add_overflow(((uint64_t)1ULL), t54, &r55);
            if (o56) gm_trap("integer overflow in `+`", gm_srcmi6k1ff8buo5, 86, 64);
            uint64_t t57 = r55;
            void * t58 = gm_l4;
            uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)t58) + 20));
            uint64_t t60 = (uint64_t)t59;
            uint64_t t61 = gm_f_sig_mix_sqdekle(t57, t60);
            void * t62 = gm_l4;
            int64_t t63 = GM_LD(int64_t, (((uint8_t *)t62) + 32));
            uint64_t t64;
            memset(&t64, 0, sizeof t64); memcpy(&t64, ((uint8_t *)&t63), sizeof t64 < 8 ? sizeof t64 : 8);
            uint64_t t65 = gm_f_sig_mix_sqdekle(t61, t64);
            gm_l7 = t65;
            goto gm_lb3;
        }
gm_lb4:;
        {
            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)t40) + 0));
            uint8_t t67 = (uint8_t)(t66 == ((uint8_t)1ULL));
            if (!t67) {
                goto gm_lb10;
            }
            void * t68 = gm_l4;
            int64_t t69 = GM_LD(int64_t, (((uint8_t *)t68) + 32));
            uint64_t t70;
            memset(&t70, 0, sizeof t70); memcpy(&t70, ((uint8_t *)&t69), sizeof t70 < 8 ? sizeof t70 : 8);
            uint64_t t71 = gm_f_sig_mix_sqdekle(((uint64_t)3ULL), t70);
            gm_l7 = t71;
            goto gm_lb3;
        }
gm_lb10:;
        {
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)t40) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)8ULL));
            if (!t73) {
                goto gm_lb11;
            }
            gm_closure t74 = gm_l5;
            void * t75 = gm_l4;
            uint32_t t76 = GM_LD(uint32_t, (((uint8_t *)t75) + 8));
            gm_closure t77 = t74;
            gm_node *ccx78 = t77.cx;
            void * t79 = t77.code;
            uint64_t t80;
            if (GM_PTR_TAGGED(t79)) {
                t80 = ((uint64_t (*)(uint32_t))GM_PTR_UNTAG(t79))(t76);
            } else {
                t80 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint32_t))t79)(t77.env, ccx78, NULL, t76);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t80;
            goto gm_lb3;
        }
gm_lb11:;
        {
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t40) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)43ULL));
                    if (!t82) {
                        goto gm_lb14;
                    }
                    goto gm_lb13;
                }
gm_lb14:;
                {
                    uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)t40) + 0));
                    uint8_t t84 = (uint8_t)(t83 == ((uint8_t)9ULL));
                    if (!t84) {
                        goto gm_lb15;
                    }
                    goto gm_lb13;
                }
gm_lb15:;
                goto gm_lb12;
            }
gm_lb13:;
            void * t85 = gm_l4;
            gm_t9qkh0rsooc8d t86 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t85));
            uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&t86) + 0));
            uint8_t t88 = (uint8_t)((t87 == ((uint8_t)43ULL)));
            gm_t9qkh0rsooc8d t89;
            GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)43ULL));
            if (t88) {
                gm_l8 = ((uint64_t)4ULL);
            } else {
                gm_l8 = ((uint64_t)5ULL);
            }
            uint64_t t90 = gm_l8;
            gm_closure t91 = gm_l5;
            void * t92 = gm_l4;
            uint32_t t93 = GM_LD(uint32_t, (((uint8_t *)t92) + 8));
            gm_closure t94 = t91;
            gm_node *ccx95 = t94.cx;
            void * t96 = t94.code;
            uint64_t t97;
            if (GM_PTR_TAGGED(t96)) {
                t97 = ((uint64_t (*)(uint32_t))GM_PTR_UNTAG(t96))(t93);
            } else {
                t97 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint32_t))t96)(t94.env, ccx95, NULL, t93);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t98 = gm_f_sig_mix_sqdekle(t90, t97);
            gm_closure t99 = gm_l5;
            void * t100 = gm_l4;
            uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)t100) + 12));
            gm_closure t102 = t99;
            gm_node *ccx103 = t102.cx;
            void * t104 = t102.code;
            uint64_t t105;
            if (GM_PTR_TAGGED(t104)) {
                t105 = ((uint64_t (*)(uint32_t))GM_PTR_UNTAG(t104))(t101);
            } else {
                t105 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint32_t))t104)(t102.env, ccx103, NULL, t101);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t106 = gm_f_sig_mix_sqdekle(t98, t105);
            void * t107 = gm_l4;
            int64_t t108 = GM_LD(int64_t, (((uint8_t *)t107) + 32));
            uint64_t t109;
            memset(&t109, 0, sizeof t109); memcpy(&t109, ((uint8_t *)&t108), sizeof t109 < 8 ? sizeof t109 : 8);
            uint64_t t110 = gm_f_sig_mix_sqdekle(t106, t109);
            gm_l7 = t110;
            goto gm_lb3;
        }
gm_lb12:;
        {
            {
                {
                    uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)t40) + 0));
                    uint8_t t112 = (uint8_t)(t111 == ((uint8_t)13ULL));
                    if (!t112) {
                        goto gm_lb18;
                    }
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)t40) + 0));
                    uint8_t t114 = (uint8_t)(t113 == ((uint8_t)15ULL));
                    if (!t114) {
                        goto gm_lb19;
                    }
                    goto gm_lb17;
                }
gm_lb19:;
                goto gm_lb16;
            }
gm_lb17:;
            void * t115 = gm_l4;
            gm_t9qkh0rsooc8d t116 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t115));
            uint8_t t117 = GM_LD(uint8_t, (((uint8_t *)&t116) + 0));
            uint8_t t118 = (uint8_t)((t117 == ((uint8_t)13ULL)));
            gm_t9qkh0rsooc8d t119;
            GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)13ULL));
            if (t118) {
                gm_l9 = ((uint64_t)7ULL);
            } else {
                gm_l9 = ((uint64_t)8ULL);
            }
            uint64_t t120 = gm_l9;
            gm_closure t121 = gm_l5;
            void * t122 = gm_l4;
            uint32_t t123 = GM_LD(uint32_t, (((uint8_t *)t122) + 8));
            gm_closure t124 = t121;
            gm_node *ccx125 = t124.cx;
            void * t126 = t124.code;
            uint64_t t127;
            if (GM_PTR_TAGGED(t126)) {
                t127 = ((uint64_t (*)(uint32_t))GM_PTR_UNTAG(t126))(t123);
            } else {
                t127 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint32_t))t126)(t124.env, ccx125, NULL, t123);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t128 = gm_f_sig_mix_sqdekle(t120, t127);
            gm_closure t129 = gm_l5;
            void * t130 = gm_l4;
            uint32_t t131 = GM_LD(uint32_t, (((uint8_t *)t130) + 12));
            gm_closure t132 = t129;
            gm_node *ccx133 = t132.cx;
            void * t134 = t132.code;
            uint64_t t135;
            if (GM_PTR_TAGGED(t134)) {
                t135 = ((uint64_t (*)(uint32_t))GM_PTR_UNTAG(t134))(t131);
            } else {
                t135 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint32_t))t134)(t132.env, ccx133, NULL, t131);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t136 = gm_f_sig_mix_sqdekle(t128, t135);
            void * t137 = gm_l4;
            int64_t t138 = GM_LD(int64_t, (((uint8_t *)t137) + 32));
            uint64_t t139;
            memset(&t139, 0, sizeof t139); memcpy(&t139, ((uint8_t *)&t138), sizeof t139 < 8 ? sizeof t139 : 8);
            uint64_t t140 = gm_f_sig_mix_sqdekle(t136, t139);
            gm_l7 = t140;
            goto gm_lb3;
        }
gm_lb16:;
        {
            uint32_t t141 = gm_l1;
            uint64_t t142 = (uint64_t)t141;
            uint64_t t143 = gm_f_sig_mix_sqdekle(((uint64_t)0ULL), t142);
            gm_l7 = t143;
            goto gm_lb3;
        }
gm_lb20:;
        gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 85, 5);
    }
gm_lb3:;
    uint64_t t144 = gm_l7;
    F.ret = t144;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_get_pn40jho(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_check_get_pn40jho F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    uint64_t gm_l2; /* n */
    gm_thpdbp3q7rdrc gm_l3; /* r */
    uint32_t gm_l4; /* done */
    GM_STACK_CHECK(&F, 248u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        {
            void * t4 = gm_l0;
            uint32_t t5 = gm_l1;
            uint8_t t6 = gm_f_is_own_snp7sgq(t4, t5);
            if (!t6) {
                goto gm_lb2;
            }
            uint64_t t7 = gm_l2;
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (!t8) {
                goto gm_lb2;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t9 = gm_l0;
    uint64_t t10 = gm_l2;
    uint8_t t11 = gm_f_is_quick_qgkp1he(t9, t10);
    uint8_t t12 = (uint8_t)!t11;
    if (t12) {
        void * t13 = gm_l0;
        uint32_t t14 = gm_l1;
        void * t15 = gm_l0;
        uint64_t t16 = gm_l2;
        uint32_t t17 = gm_f_count_ncci55h((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t18 = gm_f_check_read_n45nrkk((void *)NULL, cx, NULL, t13, t14, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t19 = gm_l0;
    uint32_t t20 = gm_l1;
    uint64_t t21 = gm_l2;
    gm_thpdbp3q7rdrc t22 = gm_f_reach_muiq3fp((void *)NULL, cx, NULL, t19, t20, t21, ((uint8_t)0), ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t22;
    void * t23 = gm_l0;
    uint32_t t24 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t24;
    void * t25 = gm_l0;
    uint32_t t26 = gm_l4;
    gm_b0_1 t27 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t28 = gm_l0;
    uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 12));
    gm_b0_1 t30 = gm_f_rarely_j8asek0((void *)NULL, cx, NULL, t28, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t31 = gm_l0;
    uint32_t t32 = gm_l1;
    void * t33 = gm_l0;
    uint64_t t34 = gm_l2;
    uint32_t t35 = gm_f_count_ncci55h((void *)NULL, cx, NULL, t33, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t36 = gm_f_check_read_n45nrkk((void *)NULL, cx, NULL, t31, t32, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t37 = gm_l0;
    uint32_t t38 = gm_l4;
    gm_b0_1 t39 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t37, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t40 = gm_l0;
    gm_f_often_n91btg8(t40);
    void * t41 = gm_l0;
    uint32_t t42 = gm_l4;
    gm_b0_1 t43 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t41, t42);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_get_pn40jho_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_check_get_pn40jho F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    uint64_t gm_l2; /* n */
    gm_thpdbp3q7rdrc gm_l3; /* r */
    uint32_t gm_l4; /* done */
    GM_STACK_CHECK(&F, 248u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        {
            void * t4 = gm_l0;
            uint32_t t5 = gm_l1;
            uint8_t t6 = gm_f_is_own_snp7sgq(t4, t5);
            if (!t6) {
                goto gm_lb2;
            }
            uint64_t t7 = gm_l2;
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (!t8) {
                goto gm_lb2;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t9 = gm_l0;
    uint64_t t10 = gm_l2;
    uint8_t t11 = gm_f_is_quick_qgkp1he(t9, t10);
    uint8_t t12 = (uint8_t)!t11;
    if (t12) {
        void * t13 = gm_l0;
        uint32_t t14 = gm_l1;
        void * t15 = gm_l0;
        uint64_t t16 = gm_l2;
        uint32_t t17 = gm_f_count_ncci55h_s8bq5vr((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t18 = gm_f_check_read_n45nrkk_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t19 = gm_l0;
    uint32_t t20 = gm_l1;
    uint64_t t21 = gm_l2;
    gm_thpdbp3q7rdrc t22 = gm_f_reach_muiq3fp_s8bq5vr((void *)NULL, cx, NULL, t19, t20, t21, ((uint8_t)0), ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t22;
    void * t23 = gm_l0;
    uint32_t t24 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t24;
    void * t25 = gm_l0;
    uint32_t t26 = gm_l4;
    gm_b0_1 t27 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t28 = gm_l0;
    uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 12));
    gm_b0_1 t30 = gm_f_rarely_j8asek0_s8bq5vr((void *)NULL, cx, NULL, t28, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t31 = gm_l0;
    uint32_t t32 = gm_l1;
    void * t33 = gm_l0;
    uint64_t t34 = gm_l2;
    uint32_t t35 = gm_f_count_ncci55h_s8bq5vr((void *)NULL, cx, NULL, t33, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t36 = gm_f_check_read_n45nrkk_s8bq5vr((void *)NULL, cx, NULL, t31, t32, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t37 = gm_l0;
    uint32_t t38 = gm_l4;
    gm_b0_1 t39 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t37, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t40 = gm_l0;
    gm_f_often_n91btg8(t40);
    void * t41 = gm_l0;
    uint32_t t42 = gm_l4;
    gm_b0_1 t43 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t41, t42);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_get_pn40jho_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_check_get_pn40jho F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    uint64_t gm_l2; /* n */
    gm_thpdbp3q7rdrc gm_l3; /* r */
    uint32_t gm_l4; /* done */
    GM_STACK_CHECK(&F, 248u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        {
            void * t4 = gm_l0;
            uint32_t t5 = gm_l1;
            uint8_t t6 = gm_f_is_own_snp7sgq(t4, t5);
            if (!t6) {
                goto gm_lb2;
            }
            uint64_t t7 = gm_l2;
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (!t8) {
                goto gm_lb2;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t9 = gm_l0;
    uint64_t t10 = gm_l2;
    uint8_t t11 = gm_f_is_quick_qgkp1he(t9, t10);
    uint8_t t12 = (uint8_t)!t11;
    if (t12) {
        void * t13 = gm_l0;
        uint32_t t14 = gm_l1;
        void * t15 = gm_l0;
        uint64_t t16 = gm_l2;
        uint32_t t17 = gm_f_count_ncci55h_sso7d0d((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t18 = gm_f_check_read_n45nrkk_sso7d0d((void *)NULL, cx, NULL, t13, t14, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t19 = gm_l0;
    uint32_t t20 = gm_l1;
    uint64_t t21 = gm_l2;
    gm_thpdbp3q7rdrc t22 = gm_f_reach_muiq3fp_sso7d0d((void *)NULL, cx, NULL, t19, t20, t21, ((uint8_t)0), ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t22;
    void * t23 = gm_l0;
    uint32_t t24 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t24;
    void * t25 = gm_l0;
    uint32_t t26 = gm_l4;
    gm_b0_1 t27 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t28 = gm_l0;
    uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 12));
    gm_b0_1 t30 = gm_f_rarely_j8asek0_sso7d0d((void *)NULL, cx, NULL, t28, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t31 = gm_l0;
    uint32_t t32 = gm_l1;
    void * t33 = gm_l0;
    uint64_t t34 = gm_l2;
    uint32_t t35 = gm_f_count_ncci55h_sso7d0d((void *)NULL, cx, NULL, t33, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t36 = gm_f_check_read_n45nrkk_sso7d0d((void *)NULL, cx, NULL, t31, t32, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t37 = gm_l0;
    uint32_t t38 = gm_l4;
    gm_b0_1 t39 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t37, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t40 = gm_l0;
    gm_f_often_n91btg8(t40);
    void * t41 = gm_l0;
    uint32_t t42 = gm_l4;
    gm_b0_1 t43 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t41, t42);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_forget_4cdmaj2(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_forget_4cdmaj2 F;
    uint64_t gm_l0; /* at */
    GM_STACK_CHECK(&F, 94u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_bytes_mhuqh5l *)((&F.h)->up))->l0));
    void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_bytes_mhuqh5l *)((&F.h)->up))->l0));
    uint32_t t4 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_put_bytes_mhuqh5l *)((&F.h)->up))->l7));
    void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_bytes_mhuqh5l *)((&F.h)->up))->l0));
    void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_put_bytes_mhuqh5l *)((&F.h)->up))->l0));
    uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)&((struct gm_fr_put_bytes_mhuqh5l *)((&F.h)->up))->l5) + 8));
    uint64_t t8 = gm_l0;
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)7ULL));
    gm_t9qkh0rsooc8d t10;
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)12ULL));
    uint32_t t11 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_put_bytes_mhuqh5l *)((&F.h)->up))->l8));
    if (!((uint64_t)(t12) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcmi6k1ff8buo5, 284, 118);
    int64_t t13 = (int64_t)t12;
    if (t13 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 284, 117);
    int64_t t14 = (int64_t)((uint64_t)0 - (uint64_t)t13);
    uint32_t t15 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t5, t10, t11, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t16 = gm_f_in_shadow_dra8o49((void *)NULL, cx, NULL, t3, t4, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t17 = gm_f_set_const_9hmlvgl((void *)NULL, cx, NULL, t2, t9, t16, ((int64_t)0LL), ((uint64_t)0ULL));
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
__attribute__((aligned(4))) uint32_t gm_f_get_pointer_8e1sjn8(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_get_pointer_8e1sjn8 F;
    gm_closure gm_l3; /* call */
    uint64_t gm_l4; /* word */
    uint32_t gm_l5; /* v */
    uint32_t gm_l6; /* vc */
    uint32_t gm_l7; /* out */
    gm_thpdbp3q7rdrc gm_l8; /* r */
    uint32_t gm_l9; /* done */
    uint32_t gm_l10; /* aux */
    uint32_t gm_l11; /* v */
    uint32_t gm_l12; /* vc */
    uint32_t gm_l13; /* got */
    void * gm_l14; /* i */
    GM_STACK_CHECK(&F, 847u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_tcc1rq4n1avb2 gm_l15;
    gm_tcc1rq4n1avb2 gm_l16;
    uint64_t gm_l17;
    void * t4 = F.l0;
    uint32_t t5 = F.l1;
    uint32_t t6 = gm_f_cap_of_5grgmk5((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t6;
    gm_closure t7 = ((gm_closure){(void *)gm_f_call_3prpu33, (void *)&F.h, cx});
    gm_l3 = t7;
    void * t8 = F.l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 496));
    gm_l4 = t10;
    void * t11 = F.l0;
    uint64_t t12 = gm_l4;
    uint8_t t13 = gm_f_is_quick_qgkp1he(t11, t12);
    uint8_t t14 = (uint8_t)!t13;
    if (t14) {
        gm_closure t15 = gm_l3;
        gm_closure t16 = t15;
        gm_node *ccx17 = t16.cx;
        gm_node cn18; { gm_node *f = gm_find(cx, 587034433); if (f) { cn18 = *f; cn18.next = ccx17; ccx17 = &cn18; } }
        void * t19 = t16.code;
        gm_tcc1rq4n1avb2 t20;
        if (GM_PTR_TAGGED(t19)) {
            t20 = ((gm_tcc1rq4n1avb2 (*)(void))GM_PTR_UNTAG(t19))();
        } else {
            t20 = ((gm_tcc1rq4n1avb2 (*)(void *, gm_node *, gm_node *))t19)(t16.env, ccx17, NULL);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t20;
        uint32_t t21 = GM_LD(uint32_t, ((uint8_t *)&gm_l15));
        gm_l5 = t21;
        uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)&gm_l15) + 4));
        gm_l6 = t22;
        void * t23 = F.l0;
        uint32_t t24 = gm_l5;
        uint32_t t25 = gm_l6;
        uint32_t t26 = gm_f_pointer_0375rn1((void *)NULL, cx, NULL, t23, t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t26;
        goto gm_fret;
    }
    void * t27 = F.l0;
    uint32_t t28 = gm_f_slot_bytes_lhh2p0m((void *)NULL, cx, NULL, t27, ((uint64_t)16ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t28;
    void * t29 = F.l0;
    uint32_t t30 = F.l1;
    uint64_t t31 = gm_l4;
    gm_thpdbp3q7rdrc t32 = gm_f_reach_muiq3fp((void *)NULL, cx, NULL, t29, t30, t31, ((uint8_t)0), ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t32;
    void * t33 = F.l0;
    uint32_t t34 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t34;
    void * t35 = F.l0;
    uint32_t t36 = gm_l7;
    void * t37 = F.l0;
    uint32_t t38 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
    gm_t9qkh0rsooc8d t39;
    GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)7ULL));
    uint32_t t40 = gm_f_get_usize_5hmm8k3((void *)NULL, cx, NULL, t37, t38, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t41 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t35, t39, t36, t40, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t42 = F.l0;
    uint32_t t43 = gm_l7;
    gm_t9qkh0rsooc8d t44;
    GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)7ULL));
    gm_b0_1 t45 = gm_f_set_const_9hmlvgl((void *)NULL, cx, NULL, t42, t44, t43, ((int64_t)0LL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t46 = F.l0;
    uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
    uint32_t t48 = gm_f_shadow_s5t16ca((void *)NULL, cx, NULL, t46, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t48;
    void * t49 = F.l0;
    uint32_t t50 = gm_l10;
    uint32_t t51 = gm_l9;
    gm_b0_1 t52 = gm_f_when_false_b3lgoa0((void *)NULL, cx, NULL, t49, t50, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t53 = F.l0;
    uint32_t t54 = gm_l7;
    void * t55 = F.l0;
    void * t56 = F.l0;
    uint32_t t57 = gm_l10;
    uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
    gm_t9qkh0rsooc8d t59;
    GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)7ULL));
    gm_t9qkh0rsooc8d t60;
    GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)7ULL));
    uint32_t t61 = gm_f_in_shadow_dra8o49((void *)NULL, cx, NULL, t56, t57, t58);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t62 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t55, t60, t61, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t63 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t53, t59, t54, t62, ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t64 = F.l0;
    uint32_t t65 = gm_l9;
    gm_b0_1 t66 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t64, t65);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t67 = F.l0;
    uint32_t t68 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
    gm_b0_1 t69 = gm_f_rarely_j8asek0((void *)NULL, cx, NULL, t67, t68);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t70 = gm_l3;
    gm_closure t71 = t70;
    gm_node *ccx72 = t71.cx;
    gm_node cn73; { gm_node *f = gm_find(cx, 587034433); if (f) { cn73 = *f; cn73.next = ccx72; ccx72 = &cn73; } }
    void * t74 = t71.code;
    gm_tcc1rq4n1avb2 t75;
    if (GM_PTR_TAGGED(t74)) {
        t75 = ((gm_tcc1rq4n1avb2 (*)(void))GM_PTR_UNTAG(t74))();
    } else {
        t75 = ((gm_tcc1rq4n1avb2 (*)(void *, gm_node *, gm_node *))t74)(t71.env, ccx72, NULL);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t75;
    uint32_t t76 = GM_LD(uint32_t, ((uint8_t *)&gm_l16));
    gm_l11 = t76;
    uint32_t t77 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 4));
    gm_l12 = t77;
    void * t78 = F.l0;
    uint32_t t79 = gm_l7;
    void * t80 = F.l0;
    uint32_t t81 = gm_l11;
    gm_t9qkh0rsooc8d t82;
    GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)7ULL));
    uint32_t t83 = gm_f_bare_ffjg4rq((void *)NULL, cx, NULL, t80, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t84 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t78, t82, t79, t83, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t85 = F.l0;
    uint32_t t86 = gm_l7;
    uint32_t t87 = gm_l12;
    gm_t9qkh0rsooc8d t88;
    GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)7ULL));
    gm_b0_1 t89 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t85, t88, t86, t87, ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t90 = F.l0;
    uint32_t t91 = gm_l9;
    gm_b0_1 t92 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t90, t91);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t93 = F.l0;
    gm_f_often_n91btg8(t93);
    void * t94 = F.l0;
    uint32_t t95 = gm_l9;
    gm_b0_1 t96 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t94, t95);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t97 = F.l0;
    uint32_t t98 = gm_l7;
    gm_t9qkh0rsooc8d t99;
    GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)7ULL));
    uint32_t t100 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t97, t99, t98, ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t100;
    void * t101 = F.l0;
    void * t102 = GM_LD(void *, ((((uint8_t *)t101) + 8) + 8));
    uint64_t t103 = GM_LD(uint64_t, (((((uint8_t *)t101) + 8) + 8) + 8));
    uint32_t t104 = F.l1;
    if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srcmi6k1ff8buo5, 327, 11);
    void * t105 = (void *)(((uint8_t *)t102) + (uintptr_t)t104 * 40);
    gm_l14 = t105;
    void * t106 = F.l0;
    void * t107 = (void *)(((uint8_t *)t106) + 512);
    uint32_t t108 = gm_l13;
    void * t109 = F.l0;
    uint32_t t110 = F.l2;
    uint64_t t111 = gm_f_cap_key_qnjfna4(t109, t110, ((uint32_t)0ULL));
    uint64_t t112 = gm_f_sig_mix_sqdekle(((uint64_t)6ULL), t111);
    {
        {
            void * t113 = gm_l14;
            gm_t9qkh0rsooc8d t114 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t113));
            uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&t114) + 0));
            uint8_t t116 = (uint8_t)((t115 == ((uint8_t)9ULL)));
            if (!t116) {
                goto gm_lb2;
            }
            void * t117 = gm_l14;
            uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)t117) + 12));
            uint8_t t119 = ((t118 == ((uint32_t)4294967295ULL)));
            if (!t119) {
                goto gm_lb2;
            }
            void * t120 = gm_l14;
            int64_t t121 = GM_LD(int64_t, (((uint8_t *)t120) + 32));
            gm_t9qkh0rsooc8d t122;
            GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)9ULL));
            uint64_t t123;
            memset(&t123, 0, sizeof t123); memcpy(&t123, ((uint8_t *)&t121), sizeof t123 < 8 ? sizeof t123 : 8);
            gm_l17 = t123;
            goto gm_lb1;
        }
gm_lb2:;
        gm_l17 = ((uint64_t)0ULL);
    }
gm_lb1:;
    uint64_t t124 = gm_l17;
    uint64_t t125 = gm_f_sig_mix_sqdekle(t112, t124);
    gm_b0_1 t126 = gm_f_put_ajkmq73((void *)NULL, cx, NULL, t107, t108, t125);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t127 = F.l0;
    void * t128 = F.l0;
    uint32_t t129 = gm_l7;
    gm_t9qkh0rsooc8d t130;
    GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)7ULL));
    uint32_t t131 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t128, t130, t129, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t132 = gm_l13;
    uint32_t t133 = gm_f_pointer_0375rn1((void *)NULL, cx, NULL, t127, t131, t132);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t133;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint32_t gm_f_get_pointer_8e1sjn8_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_get_pointer_8e1sjn8 F;
    gm_closure gm_l3; /* call */
    uint64_t gm_l4; /* word */
    uint32_t gm_l5; /* v */
    uint32_t gm_l6; /* vc */
    uint32_t gm_l7; /* out */
    gm_thpdbp3q7rdrc gm_l8; /* r */
    uint32_t gm_l9; /* done */
    uint32_t gm_l10; /* aux */
    uint32_t gm_l11; /* v */
    uint32_t gm_l12; /* vc */
    uint32_t gm_l13; /* got */
    void * gm_l14; /* i */
    GM_STACK_CHECK(&F, 847u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_tcc1rq4n1avb2 gm_l15;
    gm_tcc1rq4n1avb2 gm_l16;
    uint64_t gm_l17;
    void * t4 = F.l0;
    uint32_t t5 = F.l1;
    uint32_t t6 = gm_f_cap_of_5grgmk5_s8bq5vr((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t6;
    gm_closure t7 = ((gm_closure){(void *)gm_f_call_3prpu33, (void *)&F.h, cx});
    gm_l3 = t7;
    void * t8 = F.l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 496));
    gm_l4 = t10;
    void * t11 = F.l0;
    uint64_t t12 = gm_l4;
    uint8_t t13 = gm_f_is_quick_qgkp1he(t11, t12);
    uint8_t t14 = (uint8_t)!t13;
    if (t14) {
        gm_closure t15 = gm_l3;
        gm_closure t16 = t15;
        gm_node *ccx17 = t16.cx;
        gm_node cn18; { gm_node *f = gm_find(cx, 587034433); if (f) { cn18 = *f; cn18.next = ccx17; ccx17 = &cn18; } }
        void * t19 = t16.code;
        gm_tcc1rq4n1avb2 t20;
        if (GM_PTR_TAGGED(t19)) {
            t20 = ((gm_tcc1rq4n1avb2 (*)(void))GM_PTR_UNTAG(t19))();
        } else {
            t20 = ((gm_tcc1rq4n1avb2 (*)(void *, gm_node *, gm_node *))t19)(t16.env, ccx17, NULL);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t20;
        uint32_t t21 = GM_LD(uint32_t, ((uint8_t *)&gm_l15));
        gm_l5 = t21;
        uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)&gm_l15) + 4));
        gm_l6 = t22;
        void * t23 = F.l0;
        uint32_t t24 = gm_l5;
        uint32_t t25 = gm_l6;
        uint32_t t26 = gm_f_pointer_0375rn1_s8bq5vr((void *)NULL, cx, NULL, t23, t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t26;
        goto gm_fret;
    }
    void * t27 = F.l0;
    uint32_t t28 = gm_f_slot_bytes_lhh2p0m_s8bq5vr((void *)NULL, cx, NULL, t27, ((uint64_t)16ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t28;
    void * t29 = F.l0;
    uint32_t t30 = F.l1;
    uint64_t t31 = gm_l4;
    gm_thpdbp3q7rdrc t32 = gm_f_reach_muiq3fp_s8bq5vr((void *)NULL, cx, NULL, t29, t30, t31, ((uint8_t)0), ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t32;
    void * t33 = F.l0;
    uint32_t t34 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t34;
    void * t35 = F.l0;
    uint32_t t36 = gm_l7;
    void * t37 = F.l0;
    uint32_t t38 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
    gm_t9qkh0rsooc8d t39;
    GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)7ULL));
    uint32_t t40 = gm_f_get_usize_5hmm8k3_s8bq5vr((void *)NULL, cx, NULL, t37, t38, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t41 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t35, t39, t36, t40, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t42 = F.l0;
    uint32_t t43 = gm_l7;
    gm_t9qkh0rsooc8d t44;
    GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)7ULL));
    gm_b0_1 t45 = gm_f_set_const_9hmlvgl_s8bq5vr((void *)NULL, cx, NULL, t42, t44, t43, ((int64_t)0LL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t46 = F.l0;
    uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
    uint32_t t48 = gm_f_shadow_s5t16ca_s8bq5vr((void *)NULL, cx, NULL, t46, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t48;
    void * t49 = F.l0;
    uint32_t t50 = gm_l10;
    uint32_t t51 = gm_l9;
    gm_b0_1 t52 = gm_f_when_false_b3lgoa0_s8bq5vr((void *)NULL, cx, NULL, t49, t50, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t53 = F.l0;
    uint32_t t54 = gm_l7;
    void * t55 = F.l0;
    void * t56 = F.l0;
    uint32_t t57 = gm_l10;
    uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
    gm_t9qkh0rsooc8d t59;
    GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)7ULL));
    gm_t9qkh0rsooc8d t60;
    GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)7ULL));
    uint32_t t61 = gm_f_in_shadow_dra8o49_s8bq5vr((void *)NULL, cx, NULL, t56, t57, t58);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t62 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t55, t60, t61, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t63 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t53, t59, t54, t62, ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t64 = F.l0;
    uint32_t t65 = gm_l9;
    gm_b0_1 t66 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t64, t65);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t67 = F.l0;
    uint32_t t68 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
    gm_b0_1 t69 = gm_f_rarely_j8asek0_s8bq5vr((void *)NULL, cx, NULL, t67, t68);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t70 = gm_l3;
    gm_closure t71 = t70;
    gm_node *ccx72 = t71.cx;
    gm_node cn73; { gm_node *f = gm_find(cx, 587034433); if (f) { cn73 = *f; cn73.next = ccx72; ccx72 = &cn73; } }
    void * t74 = t71.code;
    gm_tcc1rq4n1avb2 t75;
    if (GM_PTR_TAGGED(t74)) {
        t75 = ((gm_tcc1rq4n1avb2 (*)(void))GM_PTR_UNTAG(t74))();
    } else {
        t75 = ((gm_tcc1rq4n1avb2 (*)(void *, gm_node *, gm_node *))t74)(t71.env, ccx72, NULL);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t75;
    uint32_t t76 = GM_LD(uint32_t, ((uint8_t *)&gm_l16));
    gm_l11 = t76;
    uint32_t t77 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 4));
    gm_l12 = t77;
    void * t78 = F.l0;
    uint32_t t79 = gm_l7;
    void * t80 = F.l0;
    uint32_t t81 = gm_l11;
    gm_t9qkh0rsooc8d t82;
    GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)7ULL));
    uint32_t t83 = gm_f_bare_ffjg4rq_s8bq5vr((void *)NULL, cx, NULL, t80, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t84 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t78, t82, t79, t83, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t85 = F.l0;
    uint32_t t86 = gm_l7;
    uint32_t t87 = gm_l12;
    gm_t9qkh0rsooc8d t88;
    GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)7ULL));
    gm_b0_1 t89 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t85, t88, t86, t87, ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t90 = F.l0;
    uint32_t t91 = gm_l9;
    gm_b0_1 t92 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t90, t91);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t93 = F.l0;
    gm_f_often_n91btg8(t93);
    void * t94 = F.l0;
    uint32_t t95 = gm_l9;
    gm_b0_1 t96 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t94, t95);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t97 = F.l0;
    uint32_t t98 = gm_l7;
    gm_t9qkh0rsooc8d t99;
    GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)7ULL));
    uint32_t t100 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t97, t99, t98, ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t100;
    void * t101 = F.l0;
    void * t102 = GM_LD(void *, ((((uint8_t *)t101) + 8) + 8));
    uint64_t t103 = GM_LD(uint64_t, (((((uint8_t *)t101) + 8) + 8) + 8));
    uint32_t t104 = F.l1;
    if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srcmi6k1ff8buo5, 327, 11);
    void * t105 = (void *)(((uint8_t *)t102) + (uintptr_t)t104 * 40);
    gm_l14 = t105;
    void * t106 = F.l0;
    void * t107 = (void *)(((uint8_t *)t106) + 512);
    uint32_t t108 = gm_l13;
    void * t109 = F.l0;
    uint32_t t110 = F.l2;
    uint64_t t111 = gm_f_cap_key_qnjfna4(t109, t110, ((uint32_t)0ULL));
    uint64_t t112 = gm_f_sig_mix_sqdekle(((uint64_t)6ULL), t111);
    {
        {
            void * t113 = gm_l14;
            gm_t9qkh0rsooc8d t114 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t113));
            uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&t114) + 0));
            uint8_t t116 = (uint8_t)((t115 == ((uint8_t)9ULL)));
            if (!t116) {
                goto gm_lb2;
            }
            void * t117 = gm_l14;
            uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)t117) + 12));
            uint8_t t119 = ((t118 == ((uint32_t)4294967295ULL)));
            if (!t119) {
                goto gm_lb2;
            }
            void * t120 = gm_l14;
            int64_t t121 = GM_LD(int64_t, (((uint8_t *)t120) + 32));
            gm_t9qkh0rsooc8d t122;
            GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)9ULL));
            uint64_t t123;
            memset(&t123, 0, sizeof t123); memcpy(&t123, ((uint8_t *)&t121), sizeof t123 < 8 ? sizeof t123 : 8);
            gm_l17 = t123;
            goto gm_lb1;
        }
gm_lb2:;
        gm_l17 = ((uint64_t)0ULL);
    }
gm_lb1:;
    uint64_t t124 = gm_l17;
    uint64_t t125 = gm_f_sig_mix_sqdekle(t112, t124);
    gm_b0_1 t126 = gm_f_put_ajkmq73_s8bq5vr((void *)NULL, cx, NULL, t107, t108, t125);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t127 = F.l0;
    void * t128 = F.l0;
    uint32_t t129 = gm_l7;
    gm_t9qkh0rsooc8d t130;
    GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)7ULL));
    uint32_t t131 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t128, t130, t129, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t132 = gm_l13;
    uint32_t t133 = gm_f_pointer_0375rn1_s8bq5vr((void *)NULL, cx, NULL, t127, t131, t132);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t133;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint32_t gm_f_get_pointer_8e1sjn8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_get_pointer_8e1sjn8 F;
    gm_closure gm_l3; /* call */
    uint64_t gm_l4; /* word */
    uint32_t gm_l5; /* v */
    uint32_t gm_l6; /* vc */
    uint32_t gm_l7; /* out */
    gm_thpdbp3q7rdrc gm_l8; /* r */
    uint32_t gm_l9; /* done */
    uint32_t gm_l10; /* aux */
    uint32_t gm_l11; /* v */
    uint32_t gm_l12; /* vc */
    uint32_t gm_l13; /* got */
    void * gm_l14; /* i */
    GM_STACK_CHECK(&F, 847u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_tcc1rq4n1avb2 gm_l15;
    gm_tcc1rq4n1avb2 gm_l16;
    uint64_t gm_l17;
    void * t4 = F.l0;
    uint32_t t5 = F.l1;
    uint32_t t6 = gm_f_cap_of_5grgmk5_sso7d0d((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t6;
    gm_closure t7 = ((gm_closure){(void *)gm_f_call_3prpu33, (void *)&F.h, cx});
    gm_l3 = t7;
    void * t8 = F.l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 496));
    gm_l4 = t10;
    void * t11 = F.l0;
    uint64_t t12 = gm_l4;
    uint8_t t13 = gm_f_is_quick_qgkp1he(t11, t12);
    uint8_t t14 = (uint8_t)!t13;
    if (t14) {
        gm_closure t15 = gm_l3;
        gm_closure t16 = t15;
        gm_node *ccx17 = t16.cx;
        gm_node cn18; { gm_node *f = gm_find(cx, 587034433); if (f) { cn18 = *f; cn18.next = ccx17; ccx17 = &cn18; } }
        void * t19 = t16.code;
        gm_tcc1rq4n1avb2 t20;
        if (GM_PTR_TAGGED(t19)) {
            t20 = ((gm_tcc1rq4n1avb2 (*)(void))GM_PTR_UNTAG(t19))();
        } else {
            t20 = ((gm_tcc1rq4n1avb2 (*)(void *, gm_node *, gm_node *))t19)(t16.env, ccx17, NULL);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t20;
        uint32_t t21 = GM_LD(uint32_t, ((uint8_t *)&gm_l15));
        gm_l5 = t21;
        uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)&gm_l15) + 4));
        gm_l6 = t22;
        void * t23 = F.l0;
        uint32_t t24 = gm_l5;
        uint32_t t25 = gm_l6;
        uint32_t t26 = gm_f_pointer_0375rn1_sso7d0d((void *)NULL, cx, NULL, t23, t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t26;
        goto gm_fret;
    }
    void * t27 = F.l0;
    uint32_t t28 = gm_f_slot_bytes_lhh2p0m_sso7d0d((void *)NULL, cx, NULL, t27, ((uint64_t)16ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t28;
    void * t29 = F.l0;
    uint32_t t30 = F.l1;
    uint64_t t31 = gm_l4;
    gm_thpdbp3q7rdrc t32 = gm_f_reach_muiq3fp_sso7d0d((void *)NULL, cx, NULL, t29, t30, t31, ((uint8_t)0), ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t32;
    void * t33 = F.l0;
    uint32_t t34 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t34;
    void * t35 = F.l0;
    uint32_t t36 = gm_l7;
    void * t37 = F.l0;
    uint32_t t38 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
    gm_t9qkh0rsooc8d t39;
    GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)7ULL));
    uint32_t t40 = gm_f_get_usize_5hmm8k3_sso7d0d((void *)NULL, cx, NULL, t37, t38, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t41 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t35, t39, t36, t40, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t42 = F.l0;
    uint32_t t43 = gm_l7;
    gm_t9qkh0rsooc8d t44;
    GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)7ULL));
    gm_b0_1 t45 = gm_f_set_const_9hmlvgl_sso7d0d((void *)NULL, cx, NULL, t42, t44, t43, ((int64_t)0LL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t46 = F.l0;
    uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
    uint32_t t48 = gm_f_shadow_s5t16ca_sso7d0d((void *)NULL, cx, NULL, t46, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t48;
    void * t49 = F.l0;
    uint32_t t50 = gm_l10;
    uint32_t t51 = gm_l9;
    gm_b0_1 t52 = gm_f_when_false_b3lgoa0_sso7d0d((void *)NULL, cx, NULL, t49, t50, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t53 = F.l0;
    uint32_t t54 = gm_l7;
    void * t55 = F.l0;
    void * t56 = F.l0;
    uint32_t t57 = gm_l10;
    uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
    gm_t9qkh0rsooc8d t59;
    GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)7ULL));
    gm_t9qkh0rsooc8d t60;
    GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)7ULL));
    uint32_t t61 = gm_f_in_shadow_dra8o49_sso7d0d((void *)NULL, cx, NULL, t56, t57, t58);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t62 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t55, t60, t61, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t63 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t53, t59, t54, t62, ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t64 = F.l0;
    uint32_t t65 = gm_l9;
    gm_b0_1 t66 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t64, t65);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t67 = F.l0;
    uint32_t t68 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
    gm_b0_1 t69 = gm_f_rarely_j8asek0_sso7d0d((void *)NULL, cx, NULL, t67, t68);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t70 = gm_l3;
    gm_closure t71 = t70;
    gm_node *ccx72 = t71.cx;
    gm_node cn73; { gm_node *f = gm_find(cx, 587034433); if (f) { cn73 = *f; cn73.next = ccx72; ccx72 = &cn73; } }
    void * t74 = t71.code;
    gm_tcc1rq4n1avb2 t75;
    if (GM_PTR_TAGGED(t74)) {
        t75 = ((gm_tcc1rq4n1avb2 (*)(void))GM_PTR_UNTAG(t74))();
    } else {
        t75 = ((gm_tcc1rq4n1avb2 (*)(void *, gm_node *, gm_node *))t74)(t71.env, ccx72, NULL);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t75;
    uint32_t t76 = GM_LD(uint32_t, ((uint8_t *)&gm_l16));
    gm_l11 = t76;
    uint32_t t77 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 4));
    gm_l12 = t77;
    void * t78 = F.l0;
    uint32_t t79 = gm_l7;
    void * t80 = F.l0;
    uint32_t t81 = gm_l11;
    gm_t9qkh0rsooc8d t82;
    GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)7ULL));
    uint32_t t83 = gm_f_bare_ffjg4rq_sso7d0d((void *)NULL, cx, NULL, t80, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t84 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t78, t82, t79, t83, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t85 = F.l0;
    uint32_t t86 = gm_l7;
    uint32_t t87 = gm_l12;
    gm_t9qkh0rsooc8d t88;
    GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)7ULL));
    gm_b0_1 t89 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t85, t88, t86, t87, ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t90 = F.l0;
    uint32_t t91 = gm_l9;
    gm_b0_1 t92 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t90, t91);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t93 = F.l0;
    gm_f_often_n91btg8(t93);
    void * t94 = F.l0;
    uint32_t t95 = gm_l9;
    gm_b0_1 t96 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t94, t95);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t97 = F.l0;
    uint32_t t98 = gm_l7;
    gm_t9qkh0rsooc8d t99;
    GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)7ULL));
    uint32_t t100 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t97, t99, t98, ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t100;
    void * t101 = F.l0;
    void * t102 = GM_LD(void *, ((((uint8_t *)t101) + 8) + 8));
    uint64_t t103 = GM_LD(uint64_t, (((((uint8_t *)t101) + 8) + 8) + 8));
    uint32_t t104 = F.l1;
    if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srcmi6k1ff8buo5, 327, 11);
    void * t105 = (void *)(((uint8_t *)t102) + (uintptr_t)t104 * 40);
    gm_l14 = t105;
    void * t106 = F.l0;
    void * t107 = (void *)(((uint8_t *)t106) + 512);
    uint32_t t108 = gm_l13;
    void * t109 = F.l0;
    uint32_t t110 = F.l2;
    uint64_t t111 = gm_f_cap_key_qnjfna4(t109, t110, ((uint32_t)0ULL));
    uint64_t t112 = gm_f_sig_mix_sqdekle(((uint64_t)6ULL), t111);
    {
        {
            void * t113 = gm_l14;
            gm_t9qkh0rsooc8d t114 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t113));
            uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&t114) + 0));
            uint8_t t116 = (uint8_t)((t115 == ((uint8_t)9ULL)));
            if (!t116) {
                goto gm_lb2;
            }
            void * t117 = gm_l14;
            uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)t117) + 12));
            uint8_t t119 = ((t118 == ((uint32_t)4294967295ULL)));
            if (!t119) {
                goto gm_lb2;
            }
            void * t120 = gm_l14;
            int64_t t121 = GM_LD(int64_t, (((uint8_t *)t120) + 32));
            gm_t9qkh0rsooc8d t122;
            GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)9ULL));
            uint64_t t123;
            memset(&t123, 0, sizeof t123); memcpy(&t123, ((uint8_t *)&t121), sizeof t123 < 8 ? sizeof t123 : 8);
            gm_l17 = t123;
            goto gm_lb1;
        }
gm_lb2:;
        gm_l17 = ((uint64_t)0ULL);
    }
gm_lb1:;
    uint64_t t124 = gm_l17;
    uint64_t t125 = gm_f_sig_mix_sqdekle(t112, t124);
    gm_b0_1 t126 = gm_f_put_ajkmq73_sso7d0d((void *)NULL, cx, NULL, t107, t108, t125);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t127 = F.l0;
    void * t128 = F.l0;
    uint32_t t129 = gm_l7;
    gm_t9qkh0rsooc8d t130;
    GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)7ULL));
    uint32_t t131 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t128, t130, t129, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t132 = gm_l13;
    uint32_t t133 = gm_f_pointer_0375rn1_sso7d0d((void *)NULL, cx, NULL, t127, t131, t132);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t133;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_get_value_nu74s64(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3, uint64_t a4) {
    struct gm_fr_get_value_nu74s64 F;
    uint32_t gm_l1; /* dst */
    uint64_t gm_l3; /* dist */
    gm_closure gm_l5; /* call */
    uint32_t gm_l6; /* to */
    uint64_t gm_l7; /* word */
    gm_thpdbp3q7rdrc gm_l8; /* r */
    uint32_t gm_l9; /* done */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    uint32_t gm_l13; /* aux */
    uint32_t gm_l14; /* caps */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* k */
    uint32_t gm_l18; /* tmp */
    GM_STACK_CHECK(&F, 971u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_closure t12 = ((gm_closure){(void *)gm_f_call_npmfkm1, (void *)&F.h, cx});
    gm_l5 = t12;
    void * t13 = F.l0;
    uint32_t t14 = gm_l1;
    uint32_t t15 = gm_f_bare_ffjg4rq((void *)NULL, cx, NULL, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t15;
    void * t16 = F.l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t17) + 496));
    gm_l7 = t18;
    uint64_t t19 = F.l4;
    uint64_t t20 = gm_l7;
    if (t20 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 356, 8);
    uint64_t t21 = (uint64_t)(t19 % t20);
    uint8_t t22 = (!(t21 == ((uint64_t)0ULL)));
    if (t22) {
        gm_l20 = ((uint8_t)1);
    } else {
        uint64_t t23 = F.l4;
        uint8_t t24 = (t23 > ((uint64_t)32ULL));
        gm_l20 = t24;
    }
    uint8_t t25 = gm_l20;
    if (t25) {
        gm_l19 = ((uint8_t)1);
    } else {
        void * t26 = F.l0;
        uint64_t t27 = F.l4;
        uint8_t t28 = gm_f_is_quick_qgkp1he(t26, t27);
        uint8_t t29 = (uint8_t)!t28;
        gm_l19 = t29;
    }
    uint8_t t30 = gm_l19;
    if (t30) {
        gm_closure t31 = gm_l5;
        uint32_t t32 = gm_l6;
        uint64_t t33 = gm_l3;
        gm_closure t34 = t31;
        gm_node *ccx35 = t34.cx;
        gm_node cn36; { gm_node *f = gm_find(cx, 587034433); if (f) { cn36 = *f; cn36.next = ccx35; ccx35 = &cn36; } }
        void * t37 = t34.code;
        gm_b0_1 t38;
        if (GM_PTR_TAGGED(t37)) {
            ((void (*)(uint32_t, uint64_t))GM_PTR_UNTAG(t37))(t32, t33);
        } else {
            t38 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t))t37)(t34.env, ccx35, NULL, t32, t33);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t39 = F.l0;
    uint32_t t40 = F.l2;
    uint64_t t41 = F.l4;
    gm_thpdbp3q7rdrc t42 = gm_f_reach_muiq3fp((void *)NULL, cx, NULL, t39, t40, t41, ((uint8_t)0), ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t42;
    void * t43 = F.l0;
    uint32_t t44 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t44;
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t45 = F.l4;
    uint64_t t46 = gm_l7;
    if (t46 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 359, 17);
    uint64_t t47 = (uint64_t)(t45 / t46);
    gm_l10 = t47;
    {
        for (;;) {
            uint64_t t49 = gm_l11;
            uint64_t t50 = gm_l10;
            uint8_t t51 = (t49 < t50);
            if (!t51) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t52 = gm_l11;
                        gm_l12 = t52;
                        void * t53 = F.l0;
                        uint32_t t54 = gm_l6;
                        void * t55 = F.l0;
                        uint32_t t56 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                        uint64_t t57 = gm_l12;
                        uint64_t t58 = gm_l7;
                        uint64_t r59; bool o60 = __builtin_mul_overflow(t57, t58, &r59);
                        if (o60) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 359, 63);
                        uint64_t t61 = r59;
                        uint32_t t62 = gm_f_get_usize_5hmm8k3((void *)NULL, cx, NULL, t55, t56, t61);
                        if (gm_unw.kind) {
                            goto gm_ll48;
                        }
                        uint64_t t63 = gm_l12;
                        uint64_t t64 = gm_l7;
                        uint64_t r65; bool o66 = __builtin_mul_overflow(t63, t64, &r65);
                        if (o66) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 359, 74);
                        uint64_t t67 = r65;
                        gm_b0_1 t68 = gm_f_set_usize_8qtq7ms((void *)NULL, cx, NULL, t53, t54, t62, t67);
                        if (gm_unw.kind) {
                            goto gm_ll48;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 359, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t69 = gm_l11;
            uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t70;
        }
    }
    goto gm_ls71;
gm_ll48:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls71:;
gm_lb1:;
    void * t72 = F.l0;
    uint32_t t73 = gm_l6;
    uint64_t t74 = gm_l3;
    uint64_t t75 = F.l4;
    gm_b0_1 t76 = gm_f_zero_caps_88qlluu((void *)NULL, cx, NULL, t72, t73, t74, t75);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t77 = F.l0;
    uint32_t t78 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
    uint32_t t79 = gm_f_shadow_s5t16ca((void *)NULL, cx, NULL, t77, t78);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t79;
    void * t80 = F.l0;
    uint32_t t81 = gm_l13;
    uint32_t t82 = gm_l9;
    gm_b0_1 t83 = gm_f_when_false_b3lgoa0((void *)NULL, cx, NULL, t80, t81, t82);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t84 = F.l0;
    uint32_t t85 = gm_l13;
    uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
    uint32_t t87 = gm_f_in_shadow_dra8o49((void *)NULL, cx, NULL, t84, t85, t86);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t87;
    gm_l16 = ((uint64_t)0ULL);
    uint64_t t88 = F.l4;
    uint64_t t89 = gm_l7;
    if (t89 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 364, 17);
    uint64_t t90 = (uint64_t)(t88 / t89);
    gm_l15 = t90;
    {
        for (;;) {
            uint64_t t92 = gm_l16;
            uint64_t t93 = gm_l15;
            uint8_t t94 = (t92 < t93);
            if (!t94) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t95 = gm_l16;
                        gm_l17 = t95;
                        void * t96 = F.l0;
                        void * t97 = F.l0;
                        uint32_t t98 = gm_l6;
                        uint64_t t99 = gm_l17;
                        uint64_t t100 = gm_l7;
                        uint64_t r101; bool o102 = __builtin_mul_overflow(t99, t100, &r101);
                        if (o102) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 364, 51);
                        uint64_t t103 = r101;
                        uint32_t t104 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t97, t98, t103);
                        if (gm_unw.kind) {
                            goto gm_ll91;
                        }
                        uint64_t t105 = gm_l3;
                        void * t106 = F.l0;
                        uint32_t t107 = gm_l14;
                        uint64_t t108 = gm_l17;
                        uint64_t r109; bool o110 = __builtin_mul_overflow(t108, ((uint64_t)8ULL), &r109);
                        if (o110) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 364, 90);
                        uint64_t t111 = r109;
                        gm_t9qkh0rsooc8d t112;
                        GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)7ULL));
                        uint32_t t113 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t106, t112, t107, t111);
                        if (gm_unw.kind) {
                            goto gm_ll91;
                        }
                        gm_b0_1 t114 = gm_f_set_cap_c91c956((void *)NULL, cx, NULL, t96, t104, t105, t113);
                        if (gm_unw.kind) {
                            goto gm_ll91;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 364, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t115 = gm_l16;
            uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
            gm_l16 = t116;
        }
    }
    goto gm_ls117;
gm_ll91:;
    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb6; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb8; }
    }
    goto gm_lad;
gm_ls117:;
gm_lb6:;
    void * t118 = F.l0;
    uint32_t t119 = gm_l9;
    gm_b0_1 t120 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t118, t119);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t121 = F.l0;
    uint32_t t122 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
    gm_b0_1 t123 = gm_f_rarely_j8asek0((void *)NULL, cx, NULL, t121, t122);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t124 = F.l0;
    void * t125 = F.l0;
    void * t126 = GM_LD(void *, ((uint8_t *)t125));
    uint64_t t127 = F.l4;
    uint64_t t128 = gm_f_with_caps_qi9kdrv(t126, t127);
    uint32_t t129 = gm_f_slot_bytes_lhh2p0m((void *)NULL, cx, NULL, t124, t128, ((uint64_t)16ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l18 = t129;
    gm_closure t130 = gm_l5;
    uint32_t t131 = gm_l18;
    uint64_t t132 = F.l4;
    gm_closure t133 = t130;
    gm_node *ccx134 = t133.cx;
    gm_node cn135; { gm_node *f = gm_find(cx, 587034433); if (f) { cn135 = *f; cn135.next = ccx134; ccx134 = &cn135; } }
    void * t136 = t133.code;
    gm_b0_1 t137;
    if (GM_PTR_TAGGED(t136)) {
        ((void (*)(uint32_t, uint64_t))GM_PTR_UNTAG(t136))(t131, t132);
    } else {
        t137 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t))t136)(t133.env, ccx134, NULL, t131, t132);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t138 = F.l0;
    uint32_t t139 = gm_l6;
    uint32_t t140 = gm_l18;
    uint64_t t141 = F.l4;
    gm_b0_1 t142 = gm_f_copy_mem_bs0tmiu((void *)NULL, cx, NULL, t138, t139, t140, t141);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t143 = F.l0;
    uint32_t t144 = gm_l6;
    uint64_t t145 = gm_l3;
    uint32_t t146 = gm_l18;
    uint64_t t147 = F.l4;
    uint64_t t148 = F.l4;
    gm_b0_1 t149 = gm_f_copy_caps_7nhucp2((void *)NULL, cx, NULL, t143, t144, t145, t146, t147, t148);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t150 = F.l0;
    uint32_t t151 = gm_l9;
    gm_b0_1 t152 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t150, t151);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t153 = F.l0;
    gm_f_often_n91btg8(t153);
    void * t154 = F.l0;
    uint32_t t155 = gm_l9;
    gm_b0_1 t156 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t154, t155);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_get_value_nu74s64_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3, uint64_t a4) {
    struct gm_fr_get_value_nu74s64 F;
    uint32_t gm_l1; /* dst */
    uint64_t gm_l3; /* dist */
    gm_closure gm_l5; /* call */
    uint32_t gm_l6; /* to */
    uint64_t gm_l7; /* word */
    gm_thpdbp3q7rdrc gm_l8; /* r */
    uint32_t gm_l9; /* done */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    uint32_t gm_l13; /* aux */
    uint32_t gm_l14; /* caps */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* k */
    uint32_t gm_l18; /* tmp */
    GM_STACK_CHECK(&F, 971u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_closure t12 = ((gm_closure){(void *)gm_f_call_npmfkm1, (void *)&F.h, cx});
    gm_l5 = t12;
    void * t13 = F.l0;
    uint32_t t14 = gm_l1;
    uint32_t t15 = gm_f_bare_ffjg4rq_s8bq5vr((void *)NULL, cx, NULL, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t15;
    void * t16 = F.l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t17) + 496));
    gm_l7 = t18;
    uint64_t t19 = F.l4;
    uint64_t t20 = gm_l7;
    if (t20 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 356, 8);
    uint64_t t21 = (uint64_t)(t19 % t20);
    uint8_t t22 = (!(t21 == ((uint64_t)0ULL)));
    if (t22) {
        gm_l20 = ((uint8_t)1);
    } else {
        uint64_t t23 = F.l4;
        uint8_t t24 = (t23 > ((uint64_t)32ULL));
        gm_l20 = t24;
    }
    uint8_t t25 = gm_l20;
    if (t25) {
        gm_l19 = ((uint8_t)1);
    } else {
        void * t26 = F.l0;
        uint64_t t27 = F.l4;
        uint8_t t28 = gm_f_is_quick_qgkp1he(t26, t27);
        uint8_t t29 = (uint8_t)!t28;
        gm_l19 = t29;
    }
    uint8_t t30 = gm_l19;
    if (t30) {
        gm_closure t31 = gm_l5;
        uint32_t t32 = gm_l6;
        uint64_t t33 = gm_l3;
        gm_closure t34 = t31;
        gm_node *ccx35 = t34.cx;
        gm_node cn36; { gm_node *f = gm_find(cx, 587034433); if (f) { cn36 = *f; cn36.next = ccx35; ccx35 = &cn36; } }
        void * t37 = t34.code;
        gm_b0_1 t38;
        if (GM_PTR_TAGGED(t37)) {
            ((void (*)(uint32_t, uint64_t))GM_PTR_UNTAG(t37))(t32, t33);
        } else {
            t38 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t))t37)(t34.env, ccx35, NULL, t32, t33);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t39 = F.l0;
    uint32_t t40 = F.l2;
    uint64_t t41 = F.l4;
    gm_thpdbp3q7rdrc t42 = gm_f_reach_muiq3fp_s8bq5vr((void *)NULL, cx, NULL, t39, t40, t41, ((uint8_t)0), ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t42;
    void * t43 = F.l0;
    uint32_t t44 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t44;
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t45 = F.l4;
    uint64_t t46 = gm_l7;
    if (t46 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 359, 17);
    uint64_t t47 = (uint64_t)(t45 / t46);
    gm_l10 = t47;
    {
        for (;;) {
            uint64_t t49 = gm_l11;
            uint64_t t50 = gm_l10;
            uint8_t t51 = (t49 < t50);
            if (!t51) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t52 = gm_l11;
                        gm_l12 = t52;
                        void * t53 = F.l0;
                        uint32_t t54 = gm_l6;
                        void * t55 = F.l0;
                        uint32_t t56 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                        uint64_t t57 = gm_l12;
                        uint64_t t58 = gm_l7;
                        uint64_t r59; bool o60 = __builtin_mul_overflow(t57, t58, &r59);
                        if (o60) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 359, 63);
                        uint64_t t61 = r59;
                        uint32_t t62 = gm_f_get_usize_5hmm8k3_s8bq5vr((void *)NULL, cx, NULL, t55, t56, t61);
                        if (gm_unw.kind) {
                            goto gm_ll48;
                        }
                        uint64_t t63 = gm_l12;
                        uint64_t t64 = gm_l7;
                        uint64_t r65; bool o66 = __builtin_mul_overflow(t63, t64, &r65);
                        if (o66) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 359, 74);
                        uint64_t t67 = r65;
                        gm_b0_1 t68 = gm_f_set_usize_8qtq7ms_s8bq5vr((void *)NULL, cx, NULL, t53, t54, t62, t67);
                        if (gm_unw.kind) {
                            goto gm_ll48;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 359, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t69 = gm_l11;
            uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t70;
        }
    }
    goto gm_ls71;
gm_ll48:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls71:;
gm_lb1:;
    void * t72 = F.l0;
    uint32_t t73 = gm_l6;
    uint64_t t74 = gm_l3;
    uint64_t t75 = F.l4;
    gm_b0_1 t76 = gm_f_zero_caps_88qlluu_s8bq5vr((void *)NULL, cx, NULL, t72, t73, t74, t75);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t77 = F.l0;
    uint32_t t78 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
    uint32_t t79 = gm_f_shadow_s5t16ca_s8bq5vr((void *)NULL, cx, NULL, t77, t78);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t79;
    void * t80 = F.l0;
    uint32_t t81 = gm_l13;
    uint32_t t82 = gm_l9;
    gm_b0_1 t83 = gm_f_when_false_b3lgoa0_s8bq5vr((void *)NULL, cx, NULL, t80, t81, t82);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t84 = F.l0;
    uint32_t t85 = gm_l13;
    uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
    uint32_t t87 = gm_f_in_shadow_dra8o49_s8bq5vr((void *)NULL, cx, NULL, t84, t85, t86);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t87;
    gm_l16 = ((uint64_t)0ULL);
    uint64_t t88 = F.l4;
    uint64_t t89 = gm_l7;
    if (t89 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 364, 17);
    uint64_t t90 = (uint64_t)(t88 / t89);
    gm_l15 = t90;
    {
        for (;;) {
            uint64_t t92 = gm_l16;
            uint64_t t93 = gm_l15;
            uint8_t t94 = (t92 < t93);
            if (!t94) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t95 = gm_l16;
                        gm_l17 = t95;
                        void * t96 = F.l0;
                        void * t97 = F.l0;
                        uint32_t t98 = gm_l6;
                        uint64_t t99 = gm_l17;
                        uint64_t t100 = gm_l7;
                        uint64_t r101; bool o102 = __builtin_mul_overflow(t99, t100, &r101);
                        if (o102) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 364, 51);
                        uint64_t t103 = r101;
                        uint32_t t104 = gm_f_offset_8v9plgf_s8bq5vr((void *)NULL, cx, NULL, t97, t98, t103);
                        if (gm_unw.kind) {
                            goto gm_ll91;
                        }
                        uint64_t t105 = gm_l3;
                        void * t106 = F.l0;
                        uint32_t t107 = gm_l14;
                        uint64_t t108 = gm_l17;
                        uint64_t r109; bool o110 = __builtin_mul_overflow(t108, ((uint64_t)8ULL), &r109);
                        if (o110) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 364, 90);
                        uint64_t t111 = r109;
                        gm_t9qkh0rsooc8d t112;
                        GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)7ULL));
                        uint32_t t113 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t106, t112, t107, t111);
                        if (gm_unw.kind) {
                            goto gm_ll91;
                        }
                        gm_b0_1 t114 = gm_f_set_cap_c91c956_s8bq5vr((void *)NULL, cx, NULL, t96, t104, t105, t113);
                        if (gm_unw.kind) {
                            goto gm_ll91;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 364, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t115 = gm_l16;
            uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
            gm_l16 = t116;
        }
    }
    goto gm_ls117;
gm_ll91:;
    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb6; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb8; }
    }
    goto gm_lad;
gm_ls117:;
gm_lb6:;
    void * t118 = F.l0;
    uint32_t t119 = gm_l9;
    gm_b0_1 t120 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t118, t119);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t121 = F.l0;
    uint32_t t122 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
    gm_b0_1 t123 = gm_f_rarely_j8asek0_s8bq5vr((void *)NULL, cx, NULL, t121, t122);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t124 = F.l0;
    void * t125 = F.l0;
    void * t126 = GM_LD(void *, ((uint8_t *)t125));
    uint64_t t127 = F.l4;
    uint64_t t128 = gm_f_with_caps_qi9kdrv(t126, t127);
    uint32_t t129 = gm_f_slot_bytes_lhh2p0m_s8bq5vr((void *)NULL, cx, NULL, t124, t128, ((uint64_t)16ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l18 = t129;
    gm_closure t130 = gm_l5;
    uint32_t t131 = gm_l18;
    uint64_t t132 = F.l4;
    gm_closure t133 = t130;
    gm_node *ccx134 = t133.cx;
    gm_node cn135; { gm_node *f = gm_find(cx, 587034433); if (f) { cn135 = *f; cn135.next = ccx134; ccx134 = &cn135; } }
    void * t136 = t133.code;
    gm_b0_1 t137;
    if (GM_PTR_TAGGED(t136)) {
        ((void (*)(uint32_t, uint64_t))GM_PTR_UNTAG(t136))(t131, t132);
    } else {
        t137 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t))t136)(t133.env, ccx134, NULL, t131, t132);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t138 = F.l0;
    uint32_t t139 = gm_l6;
    uint32_t t140 = gm_l18;
    uint64_t t141 = F.l4;
    gm_b0_1 t142 = gm_f_copy_mem_bs0tmiu_s8bq5vr((void *)NULL, cx, NULL, t138, t139, t140, t141);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t143 = F.l0;
    uint32_t t144 = gm_l6;
    uint64_t t145 = gm_l3;
    uint32_t t146 = gm_l18;
    uint64_t t147 = F.l4;
    uint64_t t148 = F.l4;
    gm_b0_1 t149 = gm_f_copy_caps_7nhucp2_s8bq5vr((void *)NULL, cx, NULL, t143, t144, t145, t146, t147, t148);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t150 = F.l0;
    uint32_t t151 = gm_l9;
    gm_b0_1 t152 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t150, t151);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t153 = F.l0;
    gm_f_often_n91btg8(t153);
    void * t154 = F.l0;
    uint32_t t155 = gm_l9;
    gm_b0_1 t156 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t154, t155);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_get_value_nu74s64_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3, uint64_t a4) {
    struct gm_fr_get_value_nu74s64 F;
    uint32_t gm_l1; /* dst */
    uint64_t gm_l3; /* dist */
    gm_closure gm_l5; /* call */
    uint32_t gm_l6; /* to */
    uint64_t gm_l7; /* word */
    gm_thpdbp3q7rdrc gm_l8; /* r */
    uint32_t gm_l9; /* done */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    uint32_t gm_l13; /* aux */
    uint32_t gm_l14; /* caps */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* k */
    uint32_t gm_l18; /* tmp */
    GM_STACK_CHECK(&F, 971u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_closure t12 = ((gm_closure){(void *)gm_f_call_npmfkm1, (void *)&F.h, cx});
    gm_l5 = t12;
    void * t13 = F.l0;
    uint32_t t14 = gm_l1;
    uint32_t t15 = gm_f_bare_ffjg4rq_sso7d0d((void *)NULL, cx, NULL, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t15;
    void * t16 = F.l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t17) + 496));
    gm_l7 = t18;
    uint64_t t19 = F.l4;
    uint64_t t20 = gm_l7;
    if (t20 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 356, 8);
    uint64_t t21 = (uint64_t)(t19 % t20);
    uint8_t t22 = (!(t21 == ((uint64_t)0ULL)));
    if (t22) {
        gm_l20 = ((uint8_t)1);
    } else {
        uint64_t t23 = F.l4;
        uint8_t t24 = (t23 > ((uint64_t)32ULL));
        gm_l20 = t24;
    }
    uint8_t t25 = gm_l20;
    if (t25) {
        gm_l19 = ((uint8_t)1);
    } else {
        void * t26 = F.l0;
        uint64_t t27 = F.l4;
        uint8_t t28 = gm_f_is_quick_qgkp1he(t26, t27);
        uint8_t t29 = (uint8_t)!t28;
        gm_l19 = t29;
    }
    uint8_t t30 = gm_l19;
    if (t30) {
        gm_closure t31 = gm_l5;
        uint32_t t32 = gm_l6;
        uint64_t t33 = gm_l3;
        gm_closure t34 = t31;
        gm_node *ccx35 = t34.cx;
        gm_node cn36; { gm_node *f = gm_find(cx, 587034433); if (f) { cn36 = *f; cn36.next = ccx35; ccx35 = &cn36; } }
        void * t37 = t34.code;
        gm_b0_1 t38;
        if (GM_PTR_TAGGED(t37)) {
            ((void (*)(uint32_t, uint64_t))GM_PTR_UNTAG(t37))(t32, t33);
        } else {
            t38 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t))t37)(t34.env, ccx35, NULL, t32, t33);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t39 = F.l0;
    uint32_t t40 = F.l2;
    uint64_t t41 = F.l4;
    gm_thpdbp3q7rdrc t42 = gm_f_reach_muiq3fp_sso7d0d((void *)NULL, cx, NULL, t39, t40, t41, ((uint8_t)0), ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t42;
    void * t43 = F.l0;
    uint32_t t44 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t44;
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t45 = F.l4;
    uint64_t t46 = gm_l7;
    if (t46 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 359, 17);
    uint64_t t47 = (uint64_t)(t45 / t46);
    gm_l10 = t47;
    {
        for (;;) {
            uint64_t t49 = gm_l11;
            uint64_t t50 = gm_l10;
            uint8_t t51 = (t49 < t50);
            if (!t51) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t52 = gm_l11;
                        gm_l12 = t52;
                        void * t53 = F.l0;
                        uint32_t t54 = gm_l6;
                        void * t55 = F.l0;
                        uint32_t t56 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                        uint64_t t57 = gm_l12;
                        uint64_t t58 = gm_l7;
                        uint64_t r59; bool o60 = __builtin_mul_overflow(t57, t58, &r59);
                        if (o60) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 359, 63);
                        uint64_t t61 = r59;
                        uint32_t t62 = gm_f_get_usize_5hmm8k3_sso7d0d((void *)NULL, cx, NULL, t55, t56, t61);
                        if (gm_unw.kind) {
                            goto gm_ll48;
                        }
                        uint64_t t63 = gm_l12;
                        uint64_t t64 = gm_l7;
                        uint64_t r65; bool o66 = __builtin_mul_overflow(t63, t64, &r65);
                        if (o66) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 359, 74);
                        uint64_t t67 = r65;
                        gm_b0_1 t68 = gm_f_set_usize_8qtq7ms_sso7d0d((void *)NULL, cx, NULL, t53, t54, t62, t67);
                        if (gm_unw.kind) {
                            goto gm_ll48;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 359, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t69 = gm_l11;
            uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t70;
        }
    }
    goto gm_ls71;
gm_ll48:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls71:;
gm_lb1:;
    void * t72 = F.l0;
    uint32_t t73 = gm_l6;
    uint64_t t74 = gm_l3;
    uint64_t t75 = F.l4;
    gm_b0_1 t76 = gm_f_zero_caps_88qlluu_sso7d0d((void *)NULL, cx, NULL, t72, t73, t74, t75);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t77 = F.l0;
    uint32_t t78 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
    uint32_t t79 = gm_f_shadow_s5t16ca_sso7d0d((void *)NULL, cx, NULL, t77, t78);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t79;
    void * t80 = F.l0;
    uint32_t t81 = gm_l13;
    uint32_t t82 = gm_l9;
    gm_b0_1 t83 = gm_f_when_false_b3lgoa0_sso7d0d((void *)NULL, cx, NULL, t80, t81, t82);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t84 = F.l0;
    uint32_t t85 = gm_l13;
    uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
    uint32_t t87 = gm_f_in_shadow_dra8o49_sso7d0d((void *)NULL, cx, NULL, t84, t85, t86);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t87;
    gm_l16 = ((uint64_t)0ULL);
    uint64_t t88 = F.l4;
    uint64_t t89 = gm_l7;
    if (t89 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 364, 17);
    uint64_t t90 = (uint64_t)(t88 / t89);
    gm_l15 = t90;
    {
        for (;;) {
            uint64_t t92 = gm_l16;
            uint64_t t93 = gm_l15;
            uint8_t t94 = (t92 < t93);
            if (!t94) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t95 = gm_l16;
                        gm_l17 = t95;
                        void * t96 = F.l0;
                        void * t97 = F.l0;
                        uint32_t t98 = gm_l6;
                        uint64_t t99 = gm_l17;
                        uint64_t t100 = gm_l7;
                        uint64_t r101; bool o102 = __builtin_mul_overflow(t99, t100, &r101);
                        if (o102) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 364, 51);
                        uint64_t t103 = r101;
                        uint32_t t104 = gm_f_offset_8v9plgf_sso7d0d((void *)NULL, cx, NULL, t97, t98, t103);
                        if (gm_unw.kind) {
                            goto gm_ll91;
                        }
                        uint64_t t105 = gm_l3;
                        void * t106 = F.l0;
                        uint32_t t107 = gm_l14;
                        uint64_t t108 = gm_l17;
                        uint64_t r109; bool o110 = __builtin_mul_overflow(t108, ((uint64_t)8ULL), &r109);
                        if (o110) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 364, 90);
                        uint64_t t111 = r109;
                        gm_t9qkh0rsooc8d t112;
                        GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)7ULL));
                        uint32_t t113 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t106, t112, t107, t111);
                        if (gm_unw.kind) {
                            goto gm_ll91;
                        }
                        gm_b0_1 t114 = gm_f_set_cap_c91c956_sso7d0d((void *)NULL, cx, NULL, t96, t104, t105, t113);
                        if (gm_unw.kind) {
                            goto gm_ll91;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 364, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t115 = gm_l16;
            uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
            gm_l16 = t116;
        }
    }
    goto gm_ls117;
gm_ll91:;
    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb6; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb8; }
    }
    goto gm_lad;
gm_ls117:;
gm_lb6:;
    void * t118 = F.l0;
    uint32_t t119 = gm_l9;
    gm_b0_1 t120 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t118, t119);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t121 = F.l0;
    uint32_t t122 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
    gm_b0_1 t123 = gm_f_rarely_j8asek0_sso7d0d((void *)NULL, cx, NULL, t121, t122);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t124 = F.l0;
    void * t125 = F.l0;
    void * t126 = GM_LD(void *, ((uint8_t *)t125));
    uint64_t t127 = F.l4;
    uint64_t t128 = gm_f_with_caps_qi9kdrv(t126, t127);
    uint32_t t129 = gm_f_slot_bytes_lhh2p0m_sso7d0d((void *)NULL, cx, NULL, t124, t128, ((uint64_t)16ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l18 = t129;
    gm_closure t130 = gm_l5;
    uint32_t t131 = gm_l18;
    uint64_t t132 = F.l4;
    gm_closure t133 = t130;
    gm_node *ccx134 = t133.cx;
    gm_node cn135; { gm_node *f = gm_find(cx, 587034433); if (f) { cn135 = *f; cn135.next = ccx134; ccx134 = &cn135; } }
    void * t136 = t133.code;
    gm_b0_1 t137;
    if (GM_PTR_TAGGED(t136)) {
        ((void (*)(uint32_t, uint64_t))GM_PTR_UNTAG(t136))(t131, t132);
    } else {
        t137 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t))t136)(t133.env, ccx134, NULL, t131, t132);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t138 = F.l0;
    uint32_t t139 = gm_l6;
    uint32_t t140 = gm_l18;
    uint64_t t141 = F.l4;
    gm_b0_1 t142 = gm_f_copy_mem_bs0tmiu_sso7d0d((void *)NULL, cx, NULL, t138, t139, t140, t141);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t143 = F.l0;
    uint32_t t144 = gm_l6;
    uint64_t t145 = gm_l3;
    uint32_t t146 = gm_l18;
    uint64_t t147 = F.l4;
    uint64_t t148 = F.l4;
    gm_b0_1 t149 = gm_f_copy_caps_7nhucp2_sso7d0d((void *)NULL, cx, NULL, t143, t144, t145, t146, t147, t148);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t150 = F.l0;
    uint32_t t151 = gm_l9;
    gm_b0_1 t152 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t150, t151);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t153 = F.l0;
    gm_f_often_n91btg8(t153);
    void * t154 = F.l0;
    uint32_t t155 = gm_l9;
    gm_b0_1 t156 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t154, t155);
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
extern __attribute__((aligned(4))) uint32_t gm_f_in_shadow_dra8o49(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
extern __attribute__((aligned(4))) uint32_t gm_f_in_shadow_dra8o49_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
extern __attribute__((aligned(4))) uint32_t gm_f_in_shadow_dra8o49_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
extern __attribute__((aligned(4))) uint8_t gm_f_is_own_snp7sgq(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_quick_qgkp1he(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_quick_qgkp1he F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint64_t t2 = gm_l1;
    uint8_t t3 = (t2 > ((uint64_t)0ULL));
    if (t3) {
        uint64_t t4 = gm_l1;
        unsigned __int128 n5 = (unsigned __int128)((uint64_t)31ULL);
        if (n5 >= 64) gm_trap_shift((uint64_t)n5, "u64", gm_srcmi6k1ff8buo5, 255, 65);
        uint64_t r6 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n5);
        bool o7 = (uint64_t)(r6 >> (int)n5) != ((uint64_t)1ULL);
        if (o7) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 255, 65);
        uint64_t t8 = r6;
        uint8_t t9 = (t4 < t8);
        gm_l4 = t9;
    } else {
        gm_l4 = ((uint8_t)0);
    }
    uint8_t t10 = gm_l4;
    if (t10) {
        void * t11 = gm_l0;
        uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t11) + 588));
        uint8_t t13 = (uint8_t)!t12;
        gm_l3 = t13;
    } else {
        gm_l3 = ((uint8_t)0);
    }
    uint8_t t14 = gm_l3;
    if (t14) {
        void * t15 = gm_l0;
        uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 418));
        uint8_t t17 = (uint8_t)!t16;
        gm_l2 = t17;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t18 = gm_l2;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint64_t gm_f_of_75m0lid(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
extern __attribute__((aligned(4))) void gm_f_often_n91btg8(void * a0);
extern __attribute__((aligned(4))) uint32_t gm_f_owned_ter9cet(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
extern __attribute__((aligned(4))) uint32_t gm_f_owned_ter9cet_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
extern __attribute__((aligned(4))) uint32_t gm_f_owned_ter9cet_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_bytes_mhuqh5l(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_closure a3) {
    struct gm_fr_put_bytes_mhuqh5l F;
    uint32_t gm_l1; /* p */
    uint64_t gm_l2; /* n */
    gm_closure gm_l3; /* write */
    uint8_t gm_l4; /* own */
    uint32_t gm_l6; /* done */
    gm_closure gm_l9; /* forget */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_tnvjvq9sj1ue3 gm_l13; /* <temporary array> */
    GM_STACK_CHECK(&F, 845u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t9 = F.l0;
    uint64_t t10 = gm_l2;
    uint8_t t11 = gm_f_is_quick_qgkp1he(t9, t10);
    uint8_t t12 = (uint8_t)!t11;
    if (t12) {
        void * t13 = F.l0;
        uint32_t t14 = gm_l1;
        void * t15 = F.l0;
        uint64_t t16 = gm_l2;
        uint32_t t17 = gm_f_count_ncci55h((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t18 = gm_l3;
        gm_b0_1 t19 = gm_f_checked_write_i3hoj09((void *)NULL, cx, NULL, t13, t14, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t20 = F.l0;
    uint32_t t21 = gm_l1;
    uint8_t t22 = gm_f_is_own_snp7sgq(t20, t21);
    gm_l4 = t22;
    void * t23 = F.l0;
    uint32_t t24 = gm_l1;
    uint64_t t25 = gm_l2;
    gm_thpdbp3q7rdrc t26 = gm_f_reach_muiq3fp((void *)NULL, cx, NULL, t23, t24, t25, ((uint8_t)1), ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t26;
    void * t27 = F.l0;
    uint32_t t28 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t28;
    gm_closure t29 = gm_l3;
    uint32_t t30 = GM_LD(uint32_t, ((uint8_t *)&F.l5));
    gm_closure t31 = t29;
    gm_node *ccx32 = t31.cx;
    gm_node cn33; { gm_node *f = gm_find(cx, 587034433); if (f) { cn33 = *f; cn33.next = ccx32; ccx32 = &cn33; } }
    void * t34 = t31.code;
    gm_b0_1 t35;
    if (GM_PTR_TAGGED(t34)) {
        ((void (*)(uint32_t))GM_PTR_UNTAG(t34))(t30);
    } else {
        t35 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t34)(t31.env, ccx32, NULL, t30);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t36 = F.l0;
    uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 4));
    uint32_t t38 = gm_f_shadow_s5t16ca((void *)NULL, cx, NULL, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t38;
    void * t39 = F.l0;
    uint32_t t40 = F.l7;
    uint32_t t41 = gm_l6;
    gm_b0_1 t42 = gm_f_when_false_b3lgoa0((void *)NULL, cx, NULL, t39, t40, t41);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t43 = gm_l2;
    uint8_t t44 = (t43 <= ((uint64_t)8ULL));
    if (t44) {
        void * t45 = F.l0;
        void * t46 = GM_LD(void *, ((uint8_t *)t45));
        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)t46) + 496));
        F.l8 = t47;
        gm_closure t48 = ((gm_closure){(void *)gm_f_forget_4cdmaj2, (void *)&F.h, cx});
        gm_l9 = t48;
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t49 = gm_l2;
        uint64_t t50 = F.l8;
        uint64_t r51; bool o52 = __builtin_add_overflow(t49, t50, &r51);
        if (o52) gm_trap("integer overflow in `+`", gm_srcmi6k1ff8buo5, 285, 22);
        uint64_t t53 = r51;
        uint64_t x56 = t53;
        uint64_t r54 = (uint64_t)(x56 - ((uint64_t)1ULL)); bool o55 = r54 > x56;
        if (o55) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 285, 22);
        uint64_t t57 = r54;
        uint64_t t58 = F.l8;
        if (t58 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 285, 21);
        uint64_t t59 = (uint64_t)(t57 / t58);
        gm_l10 = t59;
        {
            for (;;) {
                uint64_t t61 = gm_l11;
                uint64_t t62 = gm_l10;
                uint8_t t63 = (t61 < t62);
                if (!t63) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t64 = gm_l11;
                            gm_l12 = t64;
                            gm_closure t65 = gm_l9;
                            uint64_t t66 = gm_l12;
                            uint64_t t67 = F.l8;
                            uint64_t r68; bool o69 = __builtin_mul_overflow(t66, t67, &r68);
                            if (o69) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 285, 52);
                            uint64_t t70 = r68;
                            gm_closure t71 = t65;
                            gm_node *ccx72 = t71.cx;
                            gm_node cn73; { gm_node *f = gm_find(cx, 587034433); if (f) { cn73 = *f; cn73.next = ccx72; ccx72 = &cn73; } }
                            void * t74 = t71.code;
                            gm_b0_1 t75;
                            if (GM_PTR_TAGGED(t74)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t74))(t70);
                            } else {
                                t75 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t74)(t71.env, ccx72, NULL, t70);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll60;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 285, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t76 = gm_l11;
                uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t77;
            }
        }
        goto gm_ls78;
gm_ll60:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls78:;
gm_lb1:;
        {
            {
                uint64_t t79 = gm_l2;
                uint8_t t80 = (t79 > ((uint64_t)1ULL));
                if (!t80) {
                    goto gm_lb7;
                }
                uint8_t t81 = gm_l4;
                uint8_t t82 = (uint8_t)!t81;
                if (!t82) {
                    goto gm_lb7;
                }
                gm_closure t83 = gm_l9;
                uint64_t t84 = gm_l2;
                uint64_t x87 = t84;
                uint64_t r85 = (uint64_t)(x87 - ((uint64_t)1ULL)); bool o86 = r85 > x87;
                if (o86) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 286, 39);
                uint64_t t88 = r85;
                gm_closure t89 = t83;
                gm_node *ccx90 = t89.cx;
                gm_node cn91; { gm_node *f = gm_find(cx, 587034433); if (f) { cn91 = *f; cn91.next = ccx90; ccx90 = &cn91; } }
                void * t92 = t89.code;
                gm_b0_1 t93;
                if (GM_PTR_TAGGED(t92)) {
                    ((void (*)(uint64_t))GM_PTR_UNTAG(t92))(t88);
                } else {
                    t93 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t92)(t89.env, ccx90, NULL, t88);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb6;
            }
gm_lb7:;
        }
gm_lb6:;
    } else {
        void * t94 = F.l0;
        gm_b16_8 t95;
        GM_ST(void *, (uint8_t *)&t95, (void *)(gm_s698f88psjcgf));
        GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(11));
        uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 4));
        uint32_t t97 = GM_LD(uint32_t, ((uint8_t *)&F.l5));
        void * t98 = F.l0;
        uint64_t t99 = gm_l2;
        uint32_t t100 = gm_f_count_ncci55h((void *)NULL, cx, NULL, t98, t99);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnvjvq9sj1ue3 t101;
        GM_ST(uint32_t, ((uint8_t *)&t101 + 0), t96);
        GM_ST(uint32_t, ((uint8_t *)&t101 + 4), t97);
        GM_ST(uint32_t, ((uint8_t *)&t101 + 8), t100);
        gm_l13 = t101;
        void * t102 = (void *)((uint8_t *)&gm_l13);
        uint64_t t103 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t104;
        GM_ST(void *, (uint8_t *)&t104, (void *)(((uint8_t *)t102 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(t103));
        gm_b0_1 t105 = gm_f_do_rt_45seaif((void *)NULL, cx, NULL, t94, t95, t104);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t106 = F.l0;
    uint32_t t107 = gm_l6;
    gm_b0_1 t108 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t106, t107);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t109 = F.l0;
    uint32_t t110 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 12));
    gm_b0_1 t111 = gm_f_rarely_j8asek0((void *)NULL, cx, NULL, t109, t110);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t112 = F.l0;
    uint32_t t113 = gm_l1;
    void * t114 = F.l0;
    uint64_t t115 = gm_l2;
    uint32_t t116 = gm_f_count_ncci55h((void *)NULL, cx, NULL, t114, t115);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t117 = gm_l3;
    gm_b0_1 t118 = gm_f_checked_write_i3hoj09((void *)NULL, cx, NULL, t112, t113, t116, t117);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t119 = F.l0;
    uint32_t t120 = gm_l6;
    gm_b0_1 t121 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t119, t120);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t122 = F.l0;
    gm_f_often_n91btg8(t122);
    void * t123 = F.l0;
    uint32_t t124 = gm_l6;
    gm_b0_1 t125 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t123, t124);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_put_bytes_mhuqh5l_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_closure a3) {
    struct gm_fr_put_bytes_mhuqh5l F;
    uint32_t gm_l1; /* p */
    uint64_t gm_l2; /* n */
    gm_closure gm_l3; /* write */
    uint8_t gm_l4; /* own */
    uint32_t gm_l6; /* done */
    gm_closure gm_l9; /* forget */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_tnvjvq9sj1ue3 gm_l13; /* <temporary array> */
    GM_STACK_CHECK(&F, 845u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t9 = F.l0;
    uint64_t t10 = gm_l2;
    uint8_t t11 = gm_f_is_quick_qgkp1he(t9, t10);
    uint8_t t12 = (uint8_t)!t11;
    if (t12) {
        void * t13 = F.l0;
        uint32_t t14 = gm_l1;
        void * t15 = F.l0;
        uint64_t t16 = gm_l2;
        uint32_t t17 = gm_f_count_ncci55h_s8bq5vr((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t18 = gm_l3;
        gm_b0_1 t19 = gm_f_checked_write_i3hoj09_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t20 = F.l0;
    uint32_t t21 = gm_l1;
    uint8_t t22 = gm_f_is_own_snp7sgq(t20, t21);
    gm_l4 = t22;
    void * t23 = F.l0;
    uint32_t t24 = gm_l1;
    uint64_t t25 = gm_l2;
    gm_thpdbp3q7rdrc t26 = gm_f_reach_muiq3fp_s8bq5vr((void *)NULL, cx, NULL, t23, t24, t25, ((uint8_t)1), ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t26;
    void * t27 = F.l0;
    uint32_t t28 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t28;
    gm_closure t29 = gm_l3;
    uint32_t t30 = GM_LD(uint32_t, ((uint8_t *)&F.l5));
    gm_closure t31 = t29;
    gm_node *ccx32 = t31.cx;
    gm_node cn33; { gm_node *f = gm_find(cx, 587034433); if (f) { cn33 = *f; cn33.next = ccx32; ccx32 = &cn33; } }
    void * t34 = t31.code;
    gm_b0_1 t35;
    if (GM_PTR_TAGGED(t34)) {
        ((void (*)(uint32_t))GM_PTR_UNTAG(t34))(t30);
    } else {
        t35 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t34)(t31.env, ccx32, NULL, t30);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t36 = F.l0;
    uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 4));
    uint32_t t38 = gm_f_shadow_s5t16ca_s8bq5vr((void *)NULL, cx, NULL, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t38;
    void * t39 = F.l0;
    uint32_t t40 = F.l7;
    uint32_t t41 = gm_l6;
    gm_b0_1 t42 = gm_f_when_false_b3lgoa0_s8bq5vr((void *)NULL, cx, NULL, t39, t40, t41);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t43 = gm_l2;
    uint8_t t44 = (t43 <= ((uint64_t)8ULL));
    if (t44) {
        void * t45 = F.l0;
        void * t46 = GM_LD(void *, ((uint8_t *)t45));
        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)t46) + 496));
        F.l8 = t47;
        gm_closure t48 = ((gm_closure){(void *)gm_f_forget_4cdmaj2, (void *)&F.h, cx});
        gm_l9 = t48;
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t49 = gm_l2;
        uint64_t t50 = F.l8;
        uint64_t r51; bool o52 = __builtin_add_overflow(t49, t50, &r51);
        if (o52) gm_trap("integer overflow in `+`", gm_srcmi6k1ff8buo5, 285, 22);
        uint64_t t53 = r51;
        uint64_t x56 = t53;
        uint64_t r54 = (uint64_t)(x56 - ((uint64_t)1ULL)); bool o55 = r54 > x56;
        if (o55) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 285, 22);
        uint64_t t57 = r54;
        uint64_t t58 = F.l8;
        if (t58 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 285, 21);
        uint64_t t59 = (uint64_t)(t57 / t58);
        gm_l10 = t59;
        {
            for (;;) {
                uint64_t t61 = gm_l11;
                uint64_t t62 = gm_l10;
                uint8_t t63 = (t61 < t62);
                if (!t63) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t64 = gm_l11;
                            gm_l12 = t64;
                            gm_closure t65 = gm_l9;
                            uint64_t t66 = gm_l12;
                            uint64_t t67 = F.l8;
                            uint64_t r68; bool o69 = __builtin_mul_overflow(t66, t67, &r68);
                            if (o69) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 285, 52);
                            uint64_t t70 = r68;
                            gm_closure t71 = t65;
                            gm_node *ccx72 = t71.cx;
                            gm_node cn73; { gm_node *f = gm_find(cx, 587034433); if (f) { cn73 = *f; cn73.next = ccx72; ccx72 = &cn73; } }
                            void * t74 = t71.code;
                            gm_b0_1 t75;
                            if (GM_PTR_TAGGED(t74)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t74))(t70);
                            } else {
                                t75 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t74)(t71.env, ccx72, NULL, t70);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll60;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 285, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t76 = gm_l11;
                uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t77;
            }
        }
        goto gm_ls78;
gm_ll60:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls78:;
gm_lb1:;
        {
            {
                uint64_t t79 = gm_l2;
                uint8_t t80 = (t79 > ((uint64_t)1ULL));
                if (!t80) {
                    goto gm_lb7;
                }
                uint8_t t81 = gm_l4;
                uint8_t t82 = (uint8_t)!t81;
                if (!t82) {
                    goto gm_lb7;
                }
                gm_closure t83 = gm_l9;
                uint64_t t84 = gm_l2;
                uint64_t x87 = t84;
                uint64_t r85 = (uint64_t)(x87 - ((uint64_t)1ULL)); bool o86 = r85 > x87;
                if (o86) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 286, 39);
                uint64_t t88 = r85;
                gm_closure t89 = t83;
                gm_node *ccx90 = t89.cx;
                gm_node cn91; { gm_node *f = gm_find(cx, 587034433); if (f) { cn91 = *f; cn91.next = ccx90; ccx90 = &cn91; } }
                void * t92 = t89.code;
                gm_b0_1 t93;
                if (GM_PTR_TAGGED(t92)) {
                    ((void (*)(uint64_t))GM_PTR_UNTAG(t92))(t88);
                } else {
                    t93 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t92)(t89.env, ccx90, NULL, t88);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb6;
            }
gm_lb7:;
        }
gm_lb6:;
    } else {
        void * t94 = F.l0;
        gm_b16_8 t95;
        GM_ST(void *, (uint8_t *)&t95, (void *)(gm_s698f88psjcgf));
        GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(11));
        uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 4));
        uint32_t t97 = GM_LD(uint32_t, ((uint8_t *)&F.l5));
        void * t98 = F.l0;
        uint64_t t99 = gm_l2;
        uint32_t t100 = gm_f_count_ncci55h_s8bq5vr((void *)NULL, cx, NULL, t98, t99);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnvjvq9sj1ue3 t101;
        GM_ST(uint32_t, ((uint8_t *)&t101 + 0), t96);
        GM_ST(uint32_t, ((uint8_t *)&t101 + 4), t97);
        GM_ST(uint32_t, ((uint8_t *)&t101 + 8), t100);
        gm_l13 = t101;
        void * t102 = (void *)((uint8_t *)&gm_l13);
        uint64_t t103 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t104;
        GM_ST(void *, (uint8_t *)&t104, (void *)(((uint8_t *)t102 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(t103));
        gm_b0_1 t105 = gm_f_do_rt_45seaif_s8bq5vr((void *)NULL, cx, NULL, t94, t95, t104);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t106 = F.l0;
    uint32_t t107 = gm_l6;
    gm_b0_1 t108 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t106, t107);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t109 = F.l0;
    uint32_t t110 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 12));
    gm_b0_1 t111 = gm_f_rarely_j8asek0_s8bq5vr((void *)NULL, cx, NULL, t109, t110);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t112 = F.l0;
    uint32_t t113 = gm_l1;
    void * t114 = F.l0;
    uint64_t t115 = gm_l2;
    uint32_t t116 = gm_f_count_ncci55h_s8bq5vr((void *)NULL, cx, NULL, t114, t115);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t117 = gm_l3;
    gm_b0_1 t118 = gm_f_checked_write_i3hoj09_s8bq5vr((void *)NULL, cx, NULL, t112, t113, t116, t117);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t119 = F.l0;
    uint32_t t120 = gm_l6;
    gm_b0_1 t121 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t119, t120);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t122 = F.l0;
    gm_f_often_n91btg8(t122);
    void * t123 = F.l0;
    uint32_t t124 = gm_l6;
    gm_b0_1 t125 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t123, t124);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_put_bytes_mhuqh5l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_closure a3) {
    struct gm_fr_put_bytes_mhuqh5l F;
    uint32_t gm_l1; /* p */
    uint64_t gm_l2; /* n */
    gm_closure gm_l3; /* write */
    uint8_t gm_l4; /* own */
    uint32_t gm_l6; /* done */
    gm_closure gm_l9; /* forget */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_tnvjvq9sj1ue3 gm_l13; /* <temporary array> */
    GM_STACK_CHECK(&F, 845u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t9 = F.l0;
    uint64_t t10 = gm_l2;
    uint8_t t11 = gm_f_is_quick_qgkp1he(t9, t10);
    uint8_t t12 = (uint8_t)!t11;
    if (t12) {
        void * t13 = F.l0;
        uint32_t t14 = gm_l1;
        void * t15 = F.l0;
        uint64_t t16 = gm_l2;
        uint32_t t17 = gm_f_count_ncci55h_sso7d0d((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t18 = gm_l3;
        gm_b0_1 t19 = gm_f_checked_write_i3hoj09_sso7d0d((void *)NULL, cx, NULL, t13, t14, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t20 = F.l0;
    uint32_t t21 = gm_l1;
    uint8_t t22 = gm_f_is_own_snp7sgq(t20, t21);
    gm_l4 = t22;
    void * t23 = F.l0;
    uint32_t t24 = gm_l1;
    uint64_t t25 = gm_l2;
    gm_thpdbp3q7rdrc t26 = gm_f_reach_muiq3fp_sso7d0d((void *)NULL, cx, NULL, t23, t24, t25, ((uint8_t)1), ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t26;
    void * t27 = F.l0;
    uint32_t t28 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t28;
    gm_closure t29 = gm_l3;
    uint32_t t30 = GM_LD(uint32_t, ((uint8_t *)&F.l5));
    gm_closure t31 = t29;
    gm_node *ccx32 = t31.cx;
    gm_node cn33; { gm_node *f = gm_find(cx, 587034433); if (f) { cn33 = *f; cn33.next = ccx32; ccx32 = &cn33; } }
    void * t34 = t31.code;
    gm_b0_1 t35;
    if (GM_PTR_TAGGED(t34)) {
        ((void (*)(uint32_t))GM_PTR_UNTAG(t34))(t30);
    } else {
        t35 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t34)(t31.env, ccx32, NULL, t30);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t36 = F.l0;
    uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 4));
    uint32_t t38 = gm_f_shadow_s5t16ca_sso7d0d((void *)NULL, cx, NULL, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t38;
    void * t39 = F.l0;
    uint32_t t40 = F.l7;
    uint32_t t41 = gm_l6;
    gm_b0_1 t42 = gm_f_when_false_b3lgoa0_sso7d0d((void *)NULL, cx, NULL, t39, t40, t41);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t43 = gm_l2;
    uint8_t t44 = (t43 <= ((uint64_t)8ULL));
    if (t44) {
        void * t45 = F.l0;
        void * t46 = GM_LD(void *, ((uint8_t *)t45));
        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)t46) + 496));
        F.l8 = t47;
        gm_closure t48 = ((gm_closure){(void *)gm_f_forget_4cdmaj2, (void *)&F.h, cx});
        gm_l9 = t48;
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t49 = gm_l2;
        uint64_t t50 = F.l8;
        uint64_t r51; bool o52 = __builtin_add_overflow(t49, t50, &r51);
        if (o52) gm_trap("integer overflow in `+`", gm_srcmi6k1ff8buo5, 285, 22);
        uint64_t t53 = r51;
        uint64_t x56 = t53;
        uint64_t r54 = (uint64_t)(x56 - ((uint64_t)1ULL)); bool o55 = r54 > x56;
        if (o55) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 285, 22);
        uint64_t t57 = r54;
        uint64_t t58 = F.l8;
        if (t58 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 285, 21);
        uint64_t t59 = (uint64_t)(t57 / t58);
        gm_l10 = t59;
        {
            for (;;) {
                uint64_t t61 = gm_l11;
                uint64_t t62 = gm_l10;
                uint8_t t63 = (t61 < t62);
                if (!t63) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t64 = gm_l11;
                            gm_l12 = t64;
                            gm_closure t65 = gm_l9;
                            uint64_t t66 = gm_l12;
                            uint64_t t67 = F.l8;
                            uint64_t r68; bool o69 = __builtin_mul_overflow(t66, t67, &r68);
                            if (o69) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 285, 52);
                            uint64_t t70 = r68;
                            gm_closure t71 = t65;
                            gm_node *ccx72 = t71.cx;
                            gm_node cn73; { gm_node *f = gm_find(cx, 587034433); if (f) { cn73 = *f; cn73.next = ccx72; ccx72 = &cn73; } }
                            void * t74 = t71.code;
                            gm_b0_1 t75;
                            if (GM_PTR_TAGGED(t74)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t74))(t70);
                            } else {
                                t75 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t74)(t71.env, ccx72, NULL, t70);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll60;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 285, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t76 = gm_l11;
                uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t77;
            }
        }
        goto gm_ls78;
gm_ll60:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls78:;
gm_lb1:;
        {
            {
                uint64_t t79 = gm_l2;
                uint8_t t80 = (t79 > ((uint64_t)1ULL));
                if (!t80) {
                    goto gm_lb7;
                }
                uint8_t t81 = gm_l4;
                uint8_t t82 = (uint8_t)!t81;
                if (!t82) {
                    goto gm_lb7;
                }
                gm_closure t83 = gm_l9;
                uint64_t t84 = gm_l2;
                uint64_t x87 = t84;
                uint64_t r85 = (uint64_t)(x87 - ((uint64_t)1ULL)); bool o86 = r85 > x87;
                if (o86) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 286, 39);
                uint64_t t88 = r85;
                gm_closure t89 = t83;
                gm_node *ccx90 = t89.cx;
                gm_node cn91; { gm_node *f = gm_find(cx, 587034433); if (f) { cn91 = *f; cn91.next = ccx90; ccx90 = &cn91; } }
                void * t92 = t89.code;
                gm_b0_1 t93;
                if (GM_PTR_TAGGED(t92)) {
                    ((void (*)(uint64_t))GM_PTR_UNTAG(t92))(t88);
                } else {
                    t93 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t92)(t89.env, ccx90, NULL, t88);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb6;
            }
gm_lb7:;
        }
gm_lb6:;
    } else {
        void * t94 = F.l0;
        gm_b16_8 t95;
        GM_ST(void *, (uint8_t *)&t95, (void *)(gm_s698f88psjcgf));
        GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(11));
        uint32_t t96 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 4));
        uint32_t t97 = GM_LD(uint32_t, ((uint8_t *)&F.l5));
        void * t98 = F.l0;
        uint64_t t99 = gm_l2;
        uint32_t t100 = gm_f_count_ncci55h_sso7d0d((void *)NULL, cx, NULL, t98, t99);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnvjvq9sj1ue3 t101;
        GM_ST(uint32_t, ((uint8_t *)&t101 + 0), t96);
        GM_ST(uint32_t, ((uint8_t *)&t101 + 4), t97);
        GM_ST(uint32_t, ((uint8_t *)&t101 + 8), t100);
        gm_l13 = t101;
        void * t102 = (void *)((uint8_t *)&gm_l13);
        uint64_t t103 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t104;
        GM_ST(void *, (uint8_t *)&t104, (void *)(((uint8_t *)t102 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(t103));
        gm_b0_1 t105 = gm_f_do_rt_45seaif_sso7d0d((void *)NULL, cx, NULL, t94, t95, t104);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t106 = F.l0;
    uint32_t t107 = gm_l6;
    gm_b0_1 t108 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t106, t107);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t109 = F.l0;
    uint32_t t110 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 12));
    gm_b0_1 t111 = gm_f_rarely_j8asek0_sso7d0d((void *)NULL, cx, NULL, t109, t110);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t112 = F.l0;
    uint32_t t113 = gm_l1;
    void * t114 = F.l0;
    uint64_t t115 = gm_l2;
    uint32_t t116 = gm_f_count_ncci55h_sso7d0d((void *)NULL, cx, NULL, t114, t115);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t117 = gm_l3;
    gm_b0_1 t118 = gm_f_checked_write_i3hoj09_sso7d0d((void *)NULL, cx, NULL, t112, t113, t116, t117);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t119 = F.l0;
    uint32_t t120 = gm_l6;
    gm_b0_1 t121 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t119, t120);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t122 = F.l0;
    gm_f_often_n91btg8(t122);
    void * t123 = F.l0;
    uint32_t t124 = gm_l6;
    gm_b0_1 t125 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t123, t124);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_pointer_pqv7kn5(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_put_pointer_pqv7kn5 F;
    gm_closure gm_l3; /* call */
    gm_thpdbp3q7rdrc gm_l4; /* r */
    uint32_t gm_l5; /* aux */
    uint32_t gm_l6; /* done */
    GM_STACK_CHECK(&F, 443u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_closure t2 = ((gm_closure){(void *)gm_f_call_smtg24n, (void *)&F.h, cx});
    gm_l3 = t2;
    void * t3 = F.l0;
    void * t4 = F.l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 496));
    uint8_t t7 = gm_f_is_quick_qgkp1he(t3, t6);
    uint8_t t8 = (uint8_t)!t7;
    if (t8) {
        gm_closure t9 = gm_l3;
        gm_closure t10 = t9;
        gm_node *ccx11 = t10.cx;
        gm_node cn12; { gm_node *f = gm_find(cx, 587034433); if (f) { cn12 = *f; cn12.next = ccx11; ccx11 = &cn12; } }
        void * t13 = t10.code;
        gm_b0_1 t14;
        if (GM_PTR_TAGGED(t13)) {
            ((void (*)(void))GM_PTR_UNTAG(t13))();
        } else {
            t14 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *))t13)(t10.env, ccx11, NULL);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t15 = F.l0;
    uint32_t t16 = F.l1;
    void * t17 = F.l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t18) + 496));
    gm_thpdbp3q7rdrc t20 = gm_f_reach_muiq3fp((void *)NULL, cx, NULL, t15, t16, t19, ((uint8_t)1), ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t20;
    void * t21 = F.l0;
    uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
    uint32_t t23 = gm_f_shadow_s5t16ca((void *)NULL, cx, NULL, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t23;
    void * t24 = F.l0;
    uint32_t t25 = gm_l5;
    uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 12));
    gm_b0_1 t27 = gm_f_when_false_b3lgoa0((void *)NULL, cx, NULL, t24, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t28 = F.l0;
    uint32_t t29 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    void * t30 = F.l0;
    uint32_t t31 = F.l2;
    uint32_t t32 = gm_f_bare_ffjg4rq((void *)NULL, cx, NULL, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t33 = gm_f_set_usize_8qtq7ms((void *)NULL, cx, NULL, t28, t29, t32, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t34 = F.l0;
    void * t35 = F.l0;
    uint32_t t36 = gm_l5;
    uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
    gm_t9qkh0rsooc8d t38;
    GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)7ULL));
    uint32_t t39 = gm_f_in_shadow_dra8o49((void *)NULL, cx, NULL, t35, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t40 = F.l0;
    uint32_t t41 = F.l2;
    uint32_t t42 = gm_f_cap_of_5grgmk5((void *)NULL, cx, NULL, t40, t41);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t43 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t34, t38, t39, t42, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t44 = F.l0;
    uint32_t t45 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t44);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t45;
    void * t46 = F.l0;
    uint32_t t47 = gm_l6;
    gm_b0_1 t48 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t46, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t49 = F.l0;
    uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 12));
    gm_b0_1 t51 = gm_f_rarely_j8asek0((void *)NULL, cx, NULL, t49, t50);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t52 = gm_l3;
    gm_closure t53 = t52;
    gm_node *ccx54 = t53.cx;
    gm_node cn55; { gm_node *f = gm_find(cx, 587034433); if (f) { cn55 = *f; cn55.next = ccx54; ccx54 = &cn55; } }
    void * t56 = t53.code;
    gm_b0_1 t57;
    if (GM_PTR_TAGGED(t56)) {
        ((void (*)(void))GM_PTR_UNTAG(t56))();
    } else {
        t57 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *))t56)(t53.env, ccx54, NULL);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t58 = F.l0;
    uint32_t t59 = gm_l6;
    gm_b0_1 t60 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t58, t59);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t61 = F.l0;
    gm_f_often_n91btg8(t61);
    void * t62 = F.l0;
    uint32_t t63 = gm_l6;
    gm_b0_1 t64 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t62, t63);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_pointer_pqv7kn5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_put_pointer_pqv7kn5 F;
    gm_closure gm_l3; /* call */
    gm_thpdbp3q7rdrc gm_l4; /* r */
    uint32_t gm_l5; /* aux */
    uint32_t gm_l6; /* done */
    GM_STACK_CHECK(&F, 443u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_closure t2 = ((gm_closure){(void *)gm_f_call_smtg24n, (void *)&F.h, cx});
    gm_l3 = t2;
    void * t3 = F.l0;
    void * t4 = F.l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 496));
    uint8_t t7 = gm_f_is_quick_qgkp1he(t3, t6);
    uint8_t t8 = (uint8_t)!t7;
    if (t8) {
        gm_closure t9 = gm_l3;
        gm_closure t10 = t9;
        gm_node *ccx11 = t10.cx;
        gm_node cn12; { gm_node *f = gm_find(cx, 587034433); if (f) { cn12 = *f; cn12.next = ccx11; ccx11 = &cn12; } }
        void * t13 = t10.code;
        gm_b0_1 t14;
        if (GM_PTR_TAGGED(t13)) {
            ((void (*)(void))GM_PTR_UNTAG(t13))();
        } else {
            t14 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *))t13)(t10.env, ccx11, NULL);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t15 = F.l0;
    uint32_t t16 = F.l1;
    void * t17 = F.l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t18) + 496));
    gm_thpdbp3q7rdrc t20 = gm_f_reach_muiq3fp_s8bq5vr((void *)NULL, cx, NULL, t15, t16, t19, ((uint8_t)1), ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t20;
    void * t21 = F.l0;
    uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
    uint32_t t23 = gm_f_shadow_s5t16ca_s8bq5vr((void *)NULL, cx, NULL, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t23;
    void * t24 = F.l0;
    uint32_t t25 = gm_l5;
    uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 12));
    gm_b0_1 t27 = gm_f_when_false_b3lgoa0_s8bq5vr((void *)NULL, cx, NULL, t24, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t28 = F.l0;
    uint32_t t29 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    void * t30 = F.l0;
    uint32_t t31 = F.l2;
    uint32_t t32 = gm_f_bare_ffjg4rq_s8bq5vr((void *)NULL, cx, NULL, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t33 = gm_f_set_usize_8qtq7ms_s8bq5vr((void *)NULL, cx, NULL, t28, t29, t32, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t34 = F.l0;
    void * t35 = F.l0;
    uint32_t t36 = gm_l5;
    uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
    gm_t9qkh0rsooc8d t38;
    GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)7ULL));
    uint32_t t39 = gm_f_in_shadow_dra8o49_s8bq5vr((void *)NULL, cx, NULL, t35, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t40 = F.l0;
    uint32_t t41 = F.l2;
    uint32_t t42 = gm_f_cap_of_5grgmk5_s8bq5vr((void *)NULL, cx, NULL, t40, t41);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t43 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t34, t38, t39, t42, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t44 = F.l0;
    uint32_t t45 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t44);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t45;
    void * t46 = F.l0;
    uint32_t t47 = gm_l6;
    gm_b0_1 t48 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t46, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t49 = F.l0;
    uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 12));
    gm_b0_1 t51 = gm_f_rarely_j8asek0_s8bq5vr((void *)NULL, cx, NULL, t49, t50);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t52 = gm_l3;
    gm_closure t53 = t52;
    gm_node *ccx54 = t53.cx;
    gm_node cn55; { gm_node *f = gm_find(cx, 587034433); if (f) { cn55 = *f; cn55.next = ccx54; ccx54 = &cn55; } }
    void * t56 = t53.code;
    gm_b0_1 t57;
    if (GM_PTR_TAGGED(t56)) {
        ((void (*)(void))GM_PTR_UNTAG(t56))();
    } else {
        t57 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *))t56)(t53.env, ccx54, NULL);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t58 = F.l0;
    uint32_t t59 = gm_l6;
    gm_b0_1 t60 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t58, t59);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t61 = F.l0;
    gm_f_often_n91btg8(t61);
    void * t62 = F.l0;
    uint32_t t63 = gm_l6;
    gm_b0_1 t64 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t62, t63);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_pointer_pqv7kn5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_put_pointer_pqv7kn5 F;
    gm_closure gm_l3; /* call */
    gm_thpdbp3q7rdrc gm_l4; /* r */
    uint32_t gm_l5; /* aux */
    uint32_t gm_l6; /* done */
    GM_STACK_CHECK(&F, 443u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_closure t2 = ((gm_closure){(void *)gm_f_call_smtg24n, (void *)&F.h, cx});
    gm_l3 = t2;
    void * t3 = F.l0;
    void * t4 = F.l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 496));
    uint8_t t7 = gm_f_is_quick_qgkp1he(t3, t6);
    uint8_t t8 = (uint8_t)!t7;
    if (t8) {
        gm_closure t9 = gm_l3;
        gm_closure t10 = t9;
        gm_node *ccx11 = t10.cx;
        gm_node cn12; { gm_node *f = gm_find(cx, 587034433); if (f) { cn12 = *f; cn12.next = ccx11; ccx11 = &cn12; } }
        void * t13 = t10.code;
        gm_b0_1 t14;
        if (GM_PTR_TAGGED(t13)) {
            ((void (*)(void))GM_PTR_UNTAG(t13))();
        } else {
            t14 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *))t13)(t10.env, ccx11, NULL);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t15 = F.l0;
    uint32_t t16 = F.l1;
    void * t17 = F.l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t18) + 496));
    gm_thpdbp3q7rdrc t20 = gm_f_reach_muiq3fp_sso7d0d((void *)NULL, cx, NULL, t15, t16, t19, ((uint8_t)1), ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t20;
    void * t21 = F.l0;
    uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
    uint32_t t23 = gm_f_shadow_s5t16ca_sso7d0d((void *)NULL, cx, NULL, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t23;
    void * t24 = F.l0;
    uint32_t t25 = gm_l5;
    uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 12));
    gm_b0_1 t27 = gm_f_when_false_b3lgoa0_sso7d0d((void *)NULL, cx, NULL, t24, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t28 = F.l0;
    uint32_t t29 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    void * t30 = F.l0;
    uint32_t t31 = F.l2;
    uint32_t t32 = gm_f_bare_ffjg4rq_sso7d0d((void *)NULL, cx, NULL, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t33 = gm_f_set_usize_8qtq7ms_sso7d0d((void *)NULL, cx, NULL, t28, t29, t32, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t34 = F.l0;
    void * t35 = F.l0;
    uint32_t t36 = gm_l5;
    uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
    gm_t9qkh0rsooc8d t38;
    GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)7ULL));
    uint32_t t39 = gm_f_in_shadow_dra8o49_sso7d0d((void *)NULL, cx, NULL, t35, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t40 = F.l0;
    uint32_t t41 = F.l2;
    uint32_t t42 = gm_f_cap_of_5grgmk5_sso7d0d((void *)NULL, cx, NULL, t40, t41);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t43 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t34, t38, t39, t42, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t44 = F.l0;
    uint32_t t45 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t44);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t45;
    void * t46 = F.l0;
    uint32_t t47 = gm_l6;
    gm_b0_1 t48 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t46, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t49 = F.l0;
    uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 12));
    gm_b0_1 t51 = gm_f_rarely_j8asek0_sso7d0d((void *)NULL, cx, NULL, t49, t50);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t52 = gm_l3;
    gm_closure t53 = t52;
    gm_node *ccx54 = t53.cx;
    gm_node cn55; { gm_node *f = gm_find(cx, 587034433); if (f) { cn55 = *f; cn55.next = ccx54; ccx54 = &cn55; } }
    void * t56 = t53.code;
    gm_b0_1 t57;
    if (GM_PTR_TAGGED(t56)) {
        ((void (*)(void))GM_PTR_UNTAG(t56))();
    } else {
        t57 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *))t56)(t53.env, ccx54, NULL);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t58 = F.l0;
    uint32_t t59 = gm_l6;
    gm_b0_1 t60 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t58, t59);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t61 = F.l0;
    gm_f_often_n91btg8(t61);
    void * t62 = F.l0;
    uint32_t t63 = gm_l6;
    gm_b0_1 t64 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t62, t63);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_put_value_lnna01v(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3, uint64_t a4) {
    struct gm_fr_put_value_lnna01v F;
    uint32_t gm_l2; /* src */
    uint64_t gm_l3; /* dist */
    gm_closure gm_l5; /* call */
    uint32_t gm_l6; /* from */
    uint64_t gm_l7; /* word */
    gm_thpdbp3q7rdrc gm_l8; /* r */
    uint32_t gm_l9; /* aux */
    uint32_t gm_l10; /* caps */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    uint32_t gm_l14; /* done */
    uint32_t gm_l15; /* tmp */
    GM_STACK_CHECK(&F, 854u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_closure t7 = ((gm_closure){(void *)gm_f_call_p23rrnb, (void *)&F.h, cx});
    gm_l5 = t7;
    void * t8 = F.l0;
    uint32_t t9 = gm_l2;
    uint32_t t10 = gm_f_bare_ffjg4rq((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t10;
    void * t11 = F.l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 496));
    gm_l7 = t13;
    uint64_t t14 = F.l4;
    uint64_t t15 = gm_l7;
    if (t15 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 384, 8);
    uint64_t t16 = (uint64_t)(t14 % t15);
    uint8_t t17 = (!(t16 == ((uint64_t)0ULL)));
    if (t17) {
        gm_l17 = ((uint8_t)1);
    } else {
        uint64_t t18 = F.l4;
        uint8_t t19 = (t18 > ((uint64_t)32ULL));
        gm_l17 = t19;
    }
    uint8_t t20 = gm_l17;
    if (t20) {
        gm_l16 = ((uint8_t)1);
    } else {
        void * t21 = F.l0;
        uint64_t t22 = F.l4;
        uint8_t t23 = gm_f_is_quick_qgkp1he(t21, t22);
        uint8_t t24 = (uint8_t)!t23;
        gm_l16 = t24;
    }
    uint8_t t25 = gm_l16;
    if (t25) {
        gm_closure t26 = gm_l5;
        uint32_t t27 = gm_l6;
        uint64_t t28 = gm_l3;
        gm_closure t29 = t26;
        gm_node *ccx30 = t29.cx;
        gm_node cn31; { gm_node *f = gm_find(cx, 587034433); if (f) { cn31 = *f; cn31.next = ccx30; ccx30 = &cn31; } }
        void * t32 = t29.code;
        gm_b0_1 t33;
        if (GM_PTR_TAGGED(t32)) {
            ((void (*)(uint32_t, uint64_t))GM_PTR_UNTAG(t32))(t27, t28);
        } else {
            t33 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t))t32)(t29.env, ccx30, NULL, t27, t28);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t34 = F.l0;
    uint32_t t35 = F.l1;
    uint64_t t36 = F.l4;
    gm_thpdbp3q7rdrc t37 = gm_f_reach_muiq3fp((void *)NULL, cx, NULL, t34, t35, t36, ((uint8_t)1), ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t37;
    void * t38 = F.l0;
    uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
    uint32_t t40 = gm_f_shadow_s5t16ca((void *)NULL, cx, NULL, t38, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t40;
    void * t41 = F.l0;
    uint32_t t42 = gm_l9;
    uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
    gm_b0_1 t44 = gm_f_when_false_b3lgoa0((void *)NULL, cx, NULL, t41, t42, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t45 = F.l0;
    uint32_t t46 = gm_l9;
    uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
    uint32_t t48 = gm_f_in_shadow_dra8o49((void *)NULL, cx, NULL, t45, t46, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t48;
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t49 = F.l4;
    uint64_t t50 = gm_l7;
    if (t50 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 389, 17);
    uint64_t t51 = (uint64_t)(t49 / t50);
    gm_l11 = t51;
    {
        for (;;) {
            uint64_t t53 = gm_l12;
            uint64_t t54 = gm_l11;
            uint8_t t55 = (t53 < t54);
            if (!t55) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t56 = gm_l12;
                        gm_l13 = t56;
                        void * t57 = F.l0;
                        uint32_t t58 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                        void * t59 = F.l0;
                        uint32_t t60 = gm_l6;
                        uint64_t t61 = gm_l13;
                        uint64_t t62 = gm_l7;
                        uint64_t r63; bool o64 = __builtin_mul_overflow(t61, t62, &r63);
                        if (o64) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 390, 46);
                        uint64_t t65 = r63;
                        uint32_t t66 = gm_f_get_usize_5hmm8k3((void *)NULL, cx, NULL, t59, t60, t65);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        uint64_t t67 = gm_l13;
                        uint64_t t68 = gm_l7;
                        uint64_t r69; bool o70 = __builtin_mul_overflow(t67, t68, &r69);
                        if (o70) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 390, 57);
                        uint64_t t71 = r69;
                        gm_b0_1 t72 = gm_f_set_usize_8qtq7ms((void *)NULL, cx, NULL, t57, t58, t66, t71);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        void * t73 = F.l0;
                        uint32_t t74 = gm_l10;
                        void * t75 = F.l0;
                        void * t76 = F.l0;
                        uint32_t t77 = gm_l6;
                        uint64_t t78 = gm_l13;
                        uint64_t t79 = gm_l7;
                        uint64_t r80; bool o81 = __builtin_mul_overflow(t78, t79, &r80);
                        if (o81) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 391, 56);
                        uint64_t t82 = r80;
                        gm_t9qkh0rsooc8d t83;
                        GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)7ULL));
                        uint32_t t84 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t76, t77, t82);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        uint64_t t85 = gm_l3;
                        uint32_t t86 = gm_f_get_cap_1o3p8vj((void *)NULL, cx, NULL, t75, t84, t85);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        uint64_t t87 = gm_l13;
                        uint64_t r88; bool o89 = __builtin_mul_overflow(t87, ((uint64_t)8ULL), &r88);
                        if (o89) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 391, 74);
                        uint64_t t90 = r88;
                        gm_b0_1 t91 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t73, t83, t74, t86, t90);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 389, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t92 = gm_l12;
            uint64_t t93 = (uint64_t)((uint64_t)t92 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t93;
        }
    }
    goto gm_ls94;
gm_ll52:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls94:;
gm_lb1:;
    void * t95 = F.l0;
    uint32_t t96 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t95);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t96;
    void * t97 = F.l0;
    uint32_t t98 = gm_l14;
    gm_b0_1 t99 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t97, t98);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t100 = F.l0;
    uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
    gm_b0_1 t102 = gm_f_rarely_j8asek0((void *)NULL, cx, NULL, t100, t101);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t103 = F.l0;
    void * t104 = F.l0;
    void * t105 = GM_LD(void *, ((uint8_t *)t104));
    uint64_t t106 = F.l4;
    uint64_t t107 = gm_f_with_caps_qi9kdrv(t105, t106);
    uint32_t t108 = gm_f_slot_bytes_lhh2p0m((void *)NULL, cx, NULL, t103, t107, ((uint64_t)16ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t108;
    void * t109 = F.l0;
    uint32_t t110 = gm_l15;
    uint32_t t111 = gm_l6;
    uint64_t t112 = F.l4;
    gm_b0_1 t113 = gm_f_copy_mem_bs0tmiu((void *)NULL, cx, NULL, t109, t110, t111, t112);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t114 = F.l0;
    uint32_t t115 = gm_l15;
    uint64_t t116 = F.l4;
    uint32_t t117 = gm_l6;
    uint64_t t118 = gm_l3;
    uint64_t t119 = F.l4;
    gm_b0_1 t120 = gm_f_copy_caps_7nhucp2((void *)NULL, cx, NULL, t114, t115, t116, t117, t118, t119);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t121 = gm_l5;
    uint32_t t122 = gm_l15;
    uint64_t t123 = F.l4;
    gm_closure t124 = t121;
    gm_node *ccx125 = t124.cx;
    gm_node cn126; { gm_node *f = gm_find(cx, 587034433); if (f) { cn126 = *f; cn126.next = ccx125; ccx125 = &cn126; } }
    void * t127 = t124.code;
    gm_b0_1 t128;
    if (GM_PTR_TAGGED(t127)) {
        ((void (*)(uint32_t, uint64_t))GM_PTR_UNTAG(t127))(t122, t123);
    } else {
        t128 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t))t127)(t124.env, ccx125, NULL, t122, t123);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t129 = F.l0;
    uint32_t t130 = gm_l14;
    gm_b0_1 t131 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t129, t130);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t132 = F.l0;
    gm_f_often_n91btg8(t132);
    void * t133 = F.l0;
    uint32_t t134 = gm_l14;
    gm_b0_1 t135 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t133, t134);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_put_value_lnna01v_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3, uint64_t a4) {
    struct gm_fr_put_value_lnna01v F;
    uint32_t gm_l2; /* src */
    uint64_t gm_l3; /* dist */
    gm_closure gm_l5; /* call */
    uint32_t gm_l6; /* from */
    uint64_t gm_l7; /* word */
    gm_thpdbp3q7rdrc gm_l8; /* r */
    uint32_t gm_l9; /* aux */
    uint32_t gm_l10; /* caps */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    uint32_t gm_l14; /* done */
    uint32_t gm_l15; /* tmp */
    GM_STACK_CHECK(&F, 854u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_closure t7 = ((gm_closure){(void *)gm_f_call_p23rrnb, (void *)&F.h, cx});
    gm_l5 = t7;
    void * t8 = F.l0;
    uint32_t t9 = gm_l2;
    uint32_t t10 = gm_f_bare_ffjg4rq_s8bq5vr((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t10;
    void * t11 = F.l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 496));
    gm_l7 = t13;
    uint64_t t14 = F.l4;
    uint64_t t15 = gm_l7;
    if (t15 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 384, 8);
    uint64_t t16 = (uint64_t)(t14 % t15);
    uint8_t t17 = (!(t16 == ((uint64_t)0ULL)));
    if (t17) {
        gm_l17 = ((uint8_t)1);
    } else {
        uint64_t t18 = F.l4;
        uint8_t t19 = (t18 > ((uint64_t)32ULL));
        gm_l17 = t19;
    }
    uint8_t t20 = gm_l17;
    if (t20) {
        gm_l16 = ((uint8_t)1);
    } else {
        void * t21 = F.l0;
        uint64_t t22 = F.l4;
        uint8_t t23 = gm_f_is_quick_qgkp1he(t21, t22);
        uint8_t t24 = (uint8_t)!t23;
        gm_l16 = t24;
    }
    uint8_t t25 = gm_l16;
    if (t25) {
        gm_closure t26 = gm_l5;
        uint32_t t27 = gm_l6;
        uint64_t t28 = gm_l3;
        gm_closure t29 = t26;
        gm_node *ccx30 = t29.cx;
        gm_node cn31; { gm_node *f = gm_find(cx, 587034433); if (f) { cn31 = *f; cn31.next = ccx30; ccx30 = &cn31; } }
        void * t32 = t29.code;
        gm_b0_1 t33;
        if (GM_PTR_TAGGED(t32)) {
            ((void (*)(uint32_t, uint64_t))GM_PTR_UNTAG(t32))(t27, t28);
        } else {
            t33 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t))t32)(t29.env, ccx30, NULL, t27, t28);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t34 = F.l0;
    uint32_t t35 = F.l1;
    uint64_t t36 = F.l4;
    gm_thpdbp3q7rdrc t37 = gm_f_reach_muiq3fp_s8bq5vr((void *)NULL, cx, NULL, t34, t35, t36, ((uint8_t)1), ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t37;
    void * t38 = F.l0;
    uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
    uint32_t t40 = gm_f_shadow_s5t16ca_s8bq5vr((void *)NULL, cx, NULL, t38, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t40;
    void * t41 = F.l0;
    uint32_t t42 = gm_l9;
    uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
    gm_b0_1 t44 = gm_f_when_false_b3lgoa0_s8bq5vr((void *)NULL, cx, NULL, t41, t42, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t45 = F.l0;
    uint32_t t46 = gm_l9;
    uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
    uint32_t t48 = gm_f_in_shadow_dra8o49_s8bq5vr((void *)NULL, cx, NULL, t45, t46, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t48;
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t49 = F.l4;
    uint64_t t50 = gm_l7;
    if (t50 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 389, 17);
    uint64_t t51 = (uint64_t)(t49 / t50);
    gm_l11 = t51;
    {
        for (;;) {
            uint64_t t53 = gm_l12;
            uint64_t t54 = gm_l11;
            uint8_t t55 = (t53 < t54);
            if (!t55) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t56 = gm_l12;
                        gm_l13 = t56;
                        void * t57 = F.l0;
                        uint32_t t58 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                        void * t59 = F.l0;
                        uint32_t t60 = gm_l6;
                        uint64_t t61 = gm_l13;
                        uint64_t t62 = gm_l7;
                        uint64_t r63; bool o64 = __builtin_mul_overflow(t61, t62, &r63);
                        if (o64) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 390, 46);
                        uint64_t t65 = r63;
                        uint32_t t66 = gm_f_get_usize_5hmm8k3_s8bq5vr((void *)NULL, cx, NULL, t59, t60, t65);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        uint64_t t67 = gm_l13;
                        uint64_t t68 = gm_l7;
                        uint64_t r69; bool o70 = __builtin_mul_overflow(t67, t68, &r69);
                        if (o70) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 390, 57);
                        uint64_t t71 = r69;
                        gm_b0_1 t72 = gm_f_set_usize_8qtq7ms_s8bq5vr((void *)NULL, cx, NULL, t57, t58, t66, t71);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        void * t73 = F.l0;
                        uint32_t t74 = gm_l10;
                        void * t75 = F.l0;
                        void * t76 = F.l0;
                        uint32_t t77 = gm_l6;
                        uint64_t t78 = gm_l13;
                        uint64_t t79 = gm_l7;
                        uint64_t r80; bool o81 = __builtin_mul_overflow(t78, t79, &r80);
                        if (o81) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 391, 56);
                        uint64_t t82 = r80;
                        gm_t9qkh0rsooc8d t83;
                        GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)7ULL));
                        uint32_t t84 = gm_f_offset_8v9plgf_s8bq5vr((void *)NULL, cx, NULL, t76, t77, t82);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        uint64_t t85 = gm_l3;
                        uint32_t t86 = gm_f_get_cap_1o3p8vj_s8bq5vr((void *)NULL, cx, NULL, t75, t84, t85);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        uint64_t t87 = gm_l13;
                        uint64_t r88; bool o89 = __builtin_mul_overflow(t87, ((uint64_t)8ULL), &r88);
                        if (o89) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 391, 74);
                        uint64_t t90 = r88;
                        gm_b0_1 t91 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t73, t83, t74, t86, t90);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 389, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t92 = gm_l12;
            uint64_t t93 = (uint64_t)((uint64_t)t92 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t93;
        }
    }
    goto gm_ls94;
gm_ll52:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls94:;
gm_lb1:;
    void * t95 = F.l0;
    uint32_t t96 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t95);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t96;
    void * t97 = F.l0;
    uint32_t t98 = gm_l14;
    gm_b0_1 t99 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t97, t98);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t100 = F.l0;
    uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
    gm_b0_1 t102 = gm_f_rarely_j8asek0_s8bq5vr((void *)NULL, cx, NULL, t100, t101);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t103 = F.l0;
    void * t104 = F.l0;
    void * t105 = GM_LD(void *, ((uint8_t *)t104));
    uint64_t t106 = F.l4;
    uint64_t t107 = gm_f_with_caps_qi9kdrv(t105, t106);
    uint32_t t108 = gm_f_slot_bytes_lhh2p0m_s8bq5vr((void *)NULL, cx, NULL, t103, t107, ((uint64_t)16ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t108;
    void * t109 = F.l0;
    uint32_t t110 = gm_l15;
    uint32_t t111 = gm_l6;
    uint64_t t112 = F.l4;
    gm_b0_1 t113 = gm_f_copy_mem_bs0tmiu_s8bq5vr((void *)NULL, cx, NULL, t109, t110, t111, t112);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t114 = F.l0;
    uint32_t t115 = gm_l15;
    uint64_t t116 = F.l4;
    uint32_t t117 = gm_l6;
    uint64_t t118 = gm_l3;
    uint64_t t119 = F.l4;
    gm_b0_1 t120 = gm_f_copy_caps_7nhucp2_s8bq5vr((void *)NULL, cx, NULL, t114, t115, t116, t117, t118, t119);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t121 = gm_l5;
    uint32_t t122 = gm_l15;
    uint64_t t123 = F.l4;
    gm_closure t124 = t121;
    gm_node *ccx125 = t124.cx;
    gm_node cn126; { gm_node *f = gm_find(cx, 587034433); if (f) { cn126 = *f; cn126.next = ccx125; ccx125 = &cn126; } }
    void * t127 = t124.code;
    gm_b0_1 t128;
    if (GM_PTR_TAGGED(t127)) {
        ((void (*)(uint32_t, uint64_t))GM_PTR_UNTAG(t127))(t122, t123);
    } else {
        t128 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t))t127)(t124.env, ccx125, NULL, t122, t123);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t129 = F.l0;
    uint32_t t130 = gm_l14;
    gm_b0_1 t131 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t129, t130);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t132 = F.l0;
    gm_f_often_n91btg8(t132);
    void * t133 = F.l0;
    uint32_t t134 = gm_l14;
    gm_b0_1 t135 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t133, t134);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_put_value_lnna01v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3, uint64_t a4) {
    struct gm_fr_put_value_lnna01v F;
    uint32_t gm_l2; /* src */
    uint64_t gm_l3; /* dist */
    gm_closure gm_l5; /* call */
    uint32_t gm_l6; /* from */
    uint64_t gm_l7; /* word */
    gm_thpdbp3q7rdrc gm_l8; /* r */
    uint32_t gm_l9; /* aux */
    uint32_t gm_l10; /* caps */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    uint32_t gm_l14; /* done */
    uint32_t gm_l15; /* tmp */
    GM_STACK_CHECK(&F, 854u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_closure t7 = ((gm_closure){(void *)gm_f_call_p23rrnb, (void *)&F.h, cx});
    gm_l5 = t7;
    void * t8 = F.l0;
    uint32_t t9 = gm_l2;
    uint32_t t10 = gm_f_bare_ffjg4rq_sso7d0d((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t10;
    void * t11 = F.l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 496));
    gm_l7 = t13;
    uint64_t t14 = F.l4;
    uint64_t t15 = gm_l7;
    if (t15 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 384, 8);
    uint64_t t16 = (uint64_t)(t14 % t15);
    uint8_t t17 = (!(t16 == ((uint64_t)0ULL)));
    if (t17) {
        gm_l17 = ((uint8_t)1);
    } else {
        uint64_t t18 = F.l4;
        uint8_t t19 = (t18 > ((uint64_t)32ULL));
        gm_l17 = t19;
    }
    uint8_t t20 = gm_l17;
    if (t20) {
        gm_l16 = ((uint8_t)1);
    } else {
        void * t21 = F.l0;
        uint64_t t22 = F.l4;
        uint8_t t23 = gm_f_is_quick_qgkp1he(t21, t22);
        uint8_t t24 = (uint8_t)!t23;
        gm_l16 = t24;
    }
    uint8_t t25 = gm_l16;
    if (t25) {
        gm_closure t26 = gm_l5;
        uint32_t t27 = gm_l6;
        uint64_t t28 = gm_l3;
        gm_closure t29 = t26;
        gm_node *ccx30 = t29.cx;
        gm_node cn31; { gm_node *f = gm_find(cx, 587034433); if (f) { cn31 = *f; cn31.next = ccx30; ccx30 = &cn31; } }
        void * t32 = t29.code;
        gm_b0_1 t33;
        if (GM_PTR_TAGGED(t32)) {
            ((void (*)(uint32_t, uint64_t))GM_PTR_UNTAG(t32))(t27, t28);
        } else {
            t33 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t))t32)(t29.env, ccx30, NULL, t27, t28);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t34 = F.l0;
    uint32_t t35 = F.l1;
    uint64_t t36 = F.l4;
    gm_thpdbp3q7rdrc t37 = gm_f_reach_muiq3fp_sso7d0d((void *)NULL, cx, NULL, t34, t35, t36, ((uint8_t)1), ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t37;
    void * t38 = F.l0;
    uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
    uint32_t t40 = gm_f_shadow_s5t16ca_sso7d0d((void *)NULL, cx, NULL, t38, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t40;
    void * t41 = F.l0;
    uint32_t t42 = gm_l9;
    uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
    gm_b0_1 t44 = gm_f_when_false_b3lgoa0_sso7d0d((void *)NULL, cx, NULL, t41, t42, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t45 = F.l0;
    uint32_t t46 = gm_l9;
    uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
    uint32_t t48 = gm_f_in_shadow_dra8o49_sso7d0d((void *)NULL, cx, NULL, t45, t46, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t48;
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t49 = F.l4;
    uint64_t t50 = gm_l7;
    if (t50 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 389, 17);
    uint64_t t51 = (uint64_t)(t49 / t50);
    gm_l11 = t51;
    {
        for (;;) {
            uint64_t t53 = gm_l12;
            uint64_t t54 = gm_l11;
            uint8_t t55 = (t53 < t54);
            if (!t55) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t56 = gm_l12;
                        gm_l13 = t56;
                        void * t57 = F.l0;
                        uint32_t t58 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                        void * t59 = F.l0;
                        uint32_t t60 = gm_l6;
                        uint64_t t61 = gm_l13;
                        uint64_t t62 = gm_l7;
                        uint64_t r63; bool o64 = __builtin_mul_overflow(t61, t62, &r63);
                        if (o64) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 390, 46);
                        uint64_t t65 = r63;
                        uint32_t t66 = gm_f_get_usize_5hmm8k3_sso7d0d((void *)NULL, cx, NULL, t59, t60, t65);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        uint64_t t67 = gm_l13;
                        uint64_t t68 = gm_l7;
                        uint64_t r69; bool o70 = __builtin_mul_overflow(t67, t68, &r69);
                        if (o70) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 390, 57);
                        uint64_t t71 = r69;
                        gm_b0_1 t72 = gm_f_set_usize_8qtq7ms_sso7d0d((void *)NULL, cx, NULL, t57, t58, t66, t71);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        void * t73 = F.l0;
                        uint32_t t74 = gm_l10;
                        void * t75 = F.l0;
                        void * t76 = F.l0;
                        uint32_t t77 = gm_l6;
                        uint64_t t78 = gm_l13;
                        uint64_t t79 = gm_l7;
                        uint64_t r80; bool o81 = __builtin_mul_overflow(t78, t79, &r80);
                        if (o81) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 391, 56);
                        uint64_t t82 = r80;
                        gm_t9qkh0rsooc8d t83;
                        GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)7ULL));
                        uint32_t t84 = gm_f_offset_8v9plgf_sso7d0d((void *)NULL, cx, NULL, t76, t77, t82);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        uint64_t t85 = gm_l3;
                        uint32_t t86 = gm_f_get_cap_1o3p8vj_sso7d0d((void *)NULL, cx, NULL, t75, t84, t85);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        uint64_t t87 = gm_l13;
                        uint64_t r88; bool o89 = __builtin_mul_overflow(t87, ((uint64_t)8ULL), &r88);
                        if (o89) gm_trap("integer overflow in `*`", gm_srcmi6k1ff8buo5, 391, 74);
                        uint64_t t90 = r88;
                        gm_b0_1 t91 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t73, t83, t74, t86, t90);
                        if (gm_unw.kind) {
                            goto gm_ll52;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 389, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t92 = gm_l12;
            uint64_t t93 = (uint64_t)((uint64_t)t92 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t93;
        }
    }
    goto gm_ls94;
gm_ll52:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls94:;
gm_lb1:;
    void * t95 = F.l0;
    uint32_t t96 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t95);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t96;
    void * t97 = F.l0;
    uint32_t t98 = gm_l14;
    gm_b0_1 t99 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t97, t98);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t100 = F.l0;
    uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
    gm_b0_1 t102 = gm_f_rarely_j8asek0_sso7d0d((void *)NULL, cx, NULL, t100, t101);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t103 = F.l0;
    void * t104 = F.l0;
    void * t105 = GM_LD(void *, ((uint8_t *)t104));
    uint64_t t106 = F.l4;
    uint64_t t107 = gm_f_with_caps_qi9kdrv(t105, t106);
    uint32_t t108 = gm_f_slot_bytes_lhh2p0m_sso7d0d((void *)NULL, cx, NULL, t103, t107, ((uint64_t)16ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t108;
    void * t109 = F.l0;
    uint32_t t110 = gm_l15;
    uint32_t t111 = gm_l6;
    uint64_t t112 = F.l4;
    gm_b0_1 t113 = gm_f_copy_mem_bs0tmiu_sso7d0d((void *)NULL, cx, NULL, t109, t110, t111, t112);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t114 = F.l0;
    uint32_t t115 = gm_l15;
    uint64_t t116 = F.l4;
    uint32_t t117 = gm_l6;
    uint64_t t118 = gm_l3;
    uint64_t t119 = F.l4;
    gm_b0_1 t120 = gm_f_copy_caps_7nhucp2_sso7d0d((void *)NULL, cx, NULL, t114, t115, t116, t117, t118, t119);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t121 = gm_l5;
    uint32_t t122 = gm_l15;
    uint64_t t123 = F.l4;
    gm_closure t124 = t121;
    gm_node *ccx125 = t124.cx;
    gm_node cn126; { gm_node *f = gm_find(cx, 587034433); if (f) { cn126 = *f; cn126.next = ccx125; ccx125 = &cn126; } }
    void * t127 = t124.code;
    gm_b0_1 t128;
    if (GM_PTR_TAGGED(t127)) {
        ((void (*)(uint32_t, uint64_t))GM_PTR_UNTAG(t127))(t122, t123);
    } else {
        t128 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t))t127)(t124.env, ccx125, NULL, t122, t123);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t129 = F.l0;
    uint32_t t130 = gm_l14;
    gm_b0_1 t131 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t129, t130);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t132 = F.l0;
    gm_f_often_n91btg8(t132);
    void * t133 = F.l0;
    uint32_t t134 = gm_l14;
    gm_b0_1 t135 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t133, t134);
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
inline __attribute__((aligned(4))) uint64_t gm_f_quiet_end_o4nnt3i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_quiet_end_o4nnt3i F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l1; /* xs */
    uint64_t gm_l2; /* a */
    uint64_t gm_l3; /* e */
    GM_STACK_CHECK(&F, 177u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l4;
    uint8_t gm_l5;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 432) + 4));
    uint8_t t11 = (uint8_t)!t10;
    if (t11) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t12 = gm_l0;
        {
            {
                uint8_t t13 = (uint8_t)(GM_LD(void *, (((uint8_t *)t12) + 576)) != 0);
                if (t13) {
                    goto gm_lb2;
                }
                gm_l5 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l5 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 51, 29);
        }
gm_lb1:;
        uint8_t t14 = gm_l5;
        gm_l4 = t14;
    }
    uint8_t t15 = gm_l4;
    if (t15) {
        uint64_t t16 = gm_l2;
        F.ret = t16;
        goto gm_fret;
    }
    uint64_t t17 = gm_l2;
    gm_l3 = t17;
    {
        for (;;) {
            uint64_t t18 = gm_l3;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb4;
            }
            void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint64_t t23 = gm_l3;
            void * t24 = (void *)(((uint8_t *)t21) + (uintptr_t)t23 * 224);
            uint8_t t25 = gm_f_quiet_t6jn2ka((void *)NULL, cx, NULL, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t25) {
                goto gm_lb4;
            }
            {
                uint64_t t26 = gm_l3;
                uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
                if (o28) gm_trap("integer overflow in `+`", gm_srcmi6k1ff8buo5, 53, 46);
                uint64_t t29 = r27;
                gm_l3 = t29;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    uint64_t t30 = gm_l3;
    F.ret = t30;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_quiet_end_o4nnt3i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_quiet_end_o4nnt3i F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l1; /* xs */
    uint64_t gm_l2; /* a */
    uint64_t gm_l3; /* e */
    GM_STACK_CHECK(&F, 177u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l4;
    uint8_t gm_l5;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 432) + 4));
    uint8_t t11 = (uint8_t)!t10;
    if (t11) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t12 = gm_l0;
        {
            {
                uint8_t t13 = (uint8_t)(GM_LD(void *, (((uint8_t *)t12) + 576)) != 0);
                if (t13) {
                    goto gm_lb2;
                }
                gm_l5 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l5 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 51, 29);
        }
gm_lb1:;
        uint8_t t14 = gm_l5;
        gm_l4 = t14;
    }
    uint8_t t15 = gm_l4;
    if (t15) {
        uint64_t t16 = gm_l2;
        F.ret = t16;
        goto gm_fret;
    }
    uint64_t t17 = gm_l2;
    gm_l3 = t17;
    {
        for (;;) {
            uint64_t t18 = gm_l3;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb4;
            }
            void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint64_t t23 = gm_l3;
            void * t24 = (void *)(((uint8_t *)t21) + (uintptr_t)t23 * 224);
            uint8_t t25 = gm_f_quiet_t6jn2ka_s8bq5vr((void *)NULL, cx, NULL, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t25) {
                goto gm_lb4;
            }
            {
                uint64_t t26 = gm_l3;
                uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
                if (o28) gm_trap("integer overflow in `+`", gm_srcmi6k1ff8buo5, 53, 46);
                uint64_t t29 = r27;
                gm_l3 = t29;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    uint64_t t30 = gm_l3;
    F.ret = t30;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_quiet_end_o4nnt3i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_quiet_end_o4nnt3i F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l1; /* xs */
    uint64_t gm_l2; /* a */
    uint64_t gm_l3; /* e */
    GM_STACK_CHECK(&F, 177u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l4;
    uint8_t gm_l5;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 432) + 4));
    uint8_t t11 = (uint8_t)!t10;
    if (t11) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t12 = gm_l0;
        {
            {
                uint8_t t13 = (uint8_t)(GM_LD(void *, (((uint8_t *)t12) + 576)) != 0);
                if (t13) {
                    goto gm_lb2;
                }
                gm_l5 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l5 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 51, 29);
        }
gm_lb1:;
        uint8_t t14 = gm_l5;
        gm_l4 = t14;
    }
    uint8_t t15 = gm_l4;
    if (t15) {
        uint64_t t16 = gm_l2;
        F.ret = t16;
        goto gm_fret;
    }
    uint64_t t17 = gm_l2;
    gm_l3 = t17;
    {
        for (;;) {
            uint64_t t18 = gm_l3;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb4;
            }
            void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint64_t t23 = gm_l3;
            void * t24 = (void *)(((uint8_t *)t21) + (uintptr_t)t23 * 224);
            uint8_t t25 = gm_f_quiet_t6jn2ka_sso7d0d((void *)NULL, cx, NULL, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t25) {
                goto gm_lb4;
            }
            {
                uint64_t t26 = gm_l3;
                uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
                if (o28) gm_trap("integer overflow in `+`", gm_srcmi6k1ff8buo5, 53, 46);
                uint64_t t29 = r27;
                gm_l3 = t29;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    uint64_t t30 = gm_l3;
    F.ret = t30;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_rarely_j8asek0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_rarely_j8asek0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_rarely_j8asek0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_thpdbp3q7rdrc gm_f_reach_muiq3fp(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint8_t a3, uint8_t a4) {
    struct gm_fr_reach_muiq3fp F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    uint64_t gm_l2; /* n */
    uint8_t gm_l3; /* write */
    uint8_t gm_l4; /* word */
    uint32_t gm_l5; /* c */
    uint8_t gm_l6; /* own */
    uint32_t gm_l7; /* raw */
    uint32_t gm_l8; /* slow */
    uint32_t gm_l9; /* rec */
    uint32_t gm_l10; /* lo */
    uint32_t gm_l11; /* size */
    uint32_t gm_l12; /* s */
    uint32_t gm_l13; /* v */
    uint32_t gm_l14; /* have */
    uint32_t gm_l15; /* r */
    uint32_t gm_l16; /* odd */
    gm_tgd79ackp4o1m gm_l17; /* s */
    uint8_t gm_l18; /* shared */
    uint32_t gm_l19; /* start */
    int64_t gm_l20; /* all */
    uint32_t gm_l21; /* off */
    GM_STACK_CHECK(&F, 1419u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t9805qtonbsag gm_l22;
    uint64_t gm_l23;
    uint64_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint64_t gm_l29;
    {
        void * t4 = gm_l0;
        uint32_t t5 = gm_l1;
        uint32_t t6 = gm_f_cap_of_5grgmk5((void *)NULL, cx, NULL, t4, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t6;
        void * t7 = gm_l0;
        uint32_t t8 = gm_l1;
        uint8_t t9 = gm_f_is_own_snp7sgq(t7, t8);
        gm_l6 = t9;
        void * t10 = gm_l0;
        uint32_t t11 = gm_l1;
        uint32_t t12 = gm_f_bare_ffjg4rq((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t12;
        void * t13 = gm_l0;
        uint32_t t14 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t14;
        gm_l9 = ((uint32_t)4294967295ULL);
        gm_l10 = ((uint32_t)4294967295ULL);
        gm_l11 = ((uint32_t)4294967295ULL);
        {
            {
                void * t15 = gm_l0;
                uint32_t t16 = gm_l5;
                gm_t9805qtonbsag t17 = gm_f_view_of_a078il8((void *)NULL, cx, NULL, t15, t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t17;
                uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l22))[4] != 0);
                if (!t18) {
                    goto gm_lb2;
                }
                uint32_t t19 = GM_LD(uint32_t, ((uint8_t *)&gm_l22));
                gm_l12 = t19;
                void * t20 = gm_l0;
                uint32_t t21 = gm_l12;
                uint32_t t22 = gm_f_slot_addr_46umsoc((void *)NULL, cx, NULL, t20, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t22;
                void * t23 = gm_l0;
                uint32_t t24 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l14 = t24;
                void * t25 = gm_l0;
                void * t26 = gm_l0;
                uint32_t t27 = gm_l5;
                void * t28 = gm_l0;
                uint32_t t29 = gm_l13;
                gm_t9qkh0rsooc8d t30;
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)0ULL));
                gm_t9qkh0rsooc8d t31;
                GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)7ULL));
                uint32_t t32 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t28, t31, t29, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t33 = gm_f_cmp_5c1pdns((void *)NULL, cx, NULL, t26, t30, t27, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t34 = gm_l14;
                gm_b0_1 t35 = gm_f_when_true_i5i48vj((void *)NULL, cx, NULL, t25, t33, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t36 = gm_l0;
                uint32_t t37 = gm_l5;
                uint32_t t38 = gm_f_record_of_6emmadd((void *)NULL, cx, NULL, t36, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l15 = t38;
                void * t39 = gm_l0;
                uint32_t t40 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l16 = t40;
                void * t41 = gm_l0;
                uint32_t t42 = gm_l13;
                uint32_t t43 = gm_l5;
                gm_t9qkh0rsooc8d t44;
                GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)7ULL));
                gm_b0_1 t45 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t41, t44, t42, t43, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t46 = gm_l0;
                uint32_t t47 = gm_l5;
                uint32_t t48 = gm_l15;
                uint32_t t49 = gm_l16;
                gm_b0_1 t50 = gm_f_usual_e0bna1d((void *)NULL, cx, NULL, t46, t47, t48, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t51 = gm_l0;
                uint32_t t52 = gm_l13;
                uint32_t t53 = gm_l15;
                gm_t9qkh0rsooc8d t54;
                GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)7ULL));
                gm_b0_1 t55 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t51, t54, t52, t53, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t56 = gm_l0;
                uint32_t t57 = gm_l13;
                void * t58 = gm_l0;
                uint32_t t59 = gm_l15;
                gm_t9qkh0rsooc8d t60;
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)7ULL));
                uint32_t t61 = gm_f_get_usize_5hmm8k3((void *)NULL, cx, NULL, t58, t59, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t62 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t56, t60, t57, t61, ((uint64_t)16ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t63 = gm_l0;
                uint32_t t64 = gm_l13;
                void * t65 = gm_l0;
                uint32_t t66 = gm_l15;
                void * t67 = gm_l0;
                void * t68 = GM_LD(void *, ((uint8_t *)t67));
                uint64_t t69 = GM_LD(uint64_t, ((((uint8_t *)t68) + 496) + 304));
                gm_t9qkh0rsooc8d t70;
                GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)7ULL));
                uint32_t t71 = gm_f_get_usize_5hmm8k3((void *)NULL, cx, NULL, t65, t66, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t72 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t63, t70, t64, t71, ((uint64_t)24ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t73 = gm_l0;
                uint32_t t74 = gm_l13;
                void * t75 = gm_l0;
                uint32_t t76 = gm_l15;
                void * t77 = gm_l0;
                void * t78 = GM_LD(void *, ((uint8_t *)t77));
                uint64_t t79 = GM_LD(uint64_t, ((((uint8_t *)t78) + 496) + 312));
                gm_t9qkh0rsooc8d t80;
                GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)7ULL));
                uint32_t t81 = gm_f_get_usize_5hmm8k3((void *)NULL, cx, NULL, t75, t76, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t82 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t73, t80, t74, t81, ((uint64_t)32ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t83 = gm_l0;
                uint32_t t84 = gm_l14;
                gm_b0_1 t85 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t83, t84);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t86 = gm_l0;
                uint32_t t87 = gm_l16;
                gm_b0_1 t88 = gm_f_rarely_j8asek0((void *)NULL, cx, NULL, t86, t87);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t89 = gm_l0;
                void * t90 = gm_l0;
                uint32_t t91 = gm_l13;
                uint32_t t92 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t90, t91, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t x95 = ((uint64_t)40ULL);
                uint64_t r93 = (uint64_t)(x95 - ((uint64_t)8ULL)); bool o94 = r93 > x95;
                if (o94) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 202, 43);
                uint64_t t96 = r93;
                gm_b0_1 t97 = gm_f_zero_mem_ubjichp((void *)NULL, cx, NULL, t89, t92, t96);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t98 = gm_l0;
                uint32_t t99 = gm_l14;
                gm_b0_1 t100 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t98, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t101 = gm_l0;
                gm_f_often_n91btg8(t101);
                void * t102 = gm_l0;
                uint32_t t103 = gm_l14;
                gm_b0_1 t104 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t102, t103);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t105 = gm_l0;
                uint32_t t106 = gm_l13;
                uint32_t t107 = gm_l5;
                gm_t9qkh0rsooc8d t108;
                GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)7ULL));
                gm_b0_1 t109 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t105, t108, t106, t107, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t110 = gm_l0;
                uint32_t t111 = gm_l13;
                gm_t9qkh0rsooc8d t112;
                GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)7ULL));
                uint32_t t113 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t110, t112, t111, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l9 = t113;
                void * t114 = gm_l0;
                uint32_t t115 = gm_l13;
                gm_t9qkh0rsooc8d t116;
                GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)7ULL));
                uint32_t t117 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t114, t116, t115, ((uint64_t)16ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t117;
                uint8_t t118 = gm_l6;
                if (t118) {
                    void * t119 = gm_l0;
                    uint32_t t120 = gm_l9;
                    uint32_t t121 = gm_l8;
                    gm_b0_1 t122 = gm_f_when_false_b3lgoa0((void *)NULL, cx, NULL, t119, t120, t121);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    void * t123 = gm_l0;
                    uint32_t t124 = gm_l13;
                    uint8_t t125 = gm_l3;
                    gm_t9qkh0rsooc8d t126;
                    GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)7ULL));
                    if (t125) {
                        gm_l23 = ((uint64_t)32ULL);
                    } else {
                        gm_l23 = ((uint64_t)24ULL);
                    }
                    uint64_t t127 = gm_l23;
                    uint32_t t128 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t123, t126, t124, t127);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t128;
                }
                goto gm_lb1;
            }
gm_lb2:;
            void * t129 = gm_l0;
            uint32_t t130 = gm_l5;
            uint32_t t131 = gm_f_record_of_6emmadd((void *)NULL, cx, NULL, t129, t130);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t131;
            uint8_t t132 = gm_l6;
            if (t132) {
                void * t133 = gm_l0;
                void * t134 = gm_l0;
                void * t135 = gm_l0;
                uint32_t t136 = gm_l9;
                gm_t9qkh0rsooc8d t137;
                GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)12ULL));
                gm_t9qkh0rsooc8d t138;
                GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)7ULL));
                uint32_t t139 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t135, t138, t136, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t140 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t134, t137, t139, ((int64_t)2048LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t141 = gm_l8;
                gm_b0_1 t142 = gm_f_when_true_i5i48vj((void *)NULL, cx, NULL, t133, t140, t141);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t143 = gm_l0;
                uint32_t t144 = gm_l9;
                uint32_t t145 = gm_f_get_usize_5hmm8k3((void *)NULL, cx, NULL, t143, t144, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t145;
            } else {
                void * t146 = gm_l0;
                uint32_t t147 = gm_l5;
                uint32_t t148 = gm_l9;
                uint32_t t149 = gm_l8;
                gm_b0_1 t150 = gm_f_usual_e0bna1d((void *)NULL, cx, NULL, t146, t147, t148, t149);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t151 = gm_l0;
                uint32_t t152 = gm_l9;
                uint32_t t153 = gm_f_get_usize_5hmm8k3((void *)NULL, cx, NULL, t151, t152, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t153;
                void * t154 = gm_l0;
                uint32_t t155 = gm_l9;
                uint8_t t156 = gm_l3;
                if (t156) {
                    void * t157 = gm_l0;
                    void * t158 = GM_LD(void *, ((uint8_t *)t157));
                    uint64_t t159 = GM_LD(uint64_t, ((((uint8_t *)t158) + 496) + 312));
                    gm_l24 = t159;
                } else {
                    void * t160 = gm_l0;
                    void * t161 = GM_LD(void *, ((uint8_t *)t160));
                    uint64_t t162 = GM_LD(uint64_t, ((((uint8_t *)t161) + 496) + 304));
                    gm_l24 = t162;
                }
                uint64_t t163 = gm_l24;
                uint32_t t164 = gm_f_get_usize_5hmm8k3((void *)NULL, cx, NULL, t154, t155, t163);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t164;
            }
        }
gm_lb1:;
    }
    {
        uint8_t t165 = gm_l6;
        if (t165) {
            uint32_t t166 = gm_l7;
            uint32_t t167 = gm_l9;
            void * t168 = gm_l0;
            uint32_t t169 = gm_l7;
            uint32_t t170 = gm_l10;
            gm_t9qkh0rsooc8d t171;
            GM_ST(uint8_t, ((uint8_t *)&t171 + 0), ((uint8_t)10ULL));
            uint32_t t172 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t168, t171, t169, t170);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t173 = gm_l8;
            gm_thpdbp3q7rdrc t174;
            GM_ST(uint32_t, ((uint8_t *)&t174 + 0), t166);
            GM_ST(uint32_t, ((uint8_t *)&t174 + 4), t167);
            GM_ST(uint32_t, ((uint8_t *)&t174 + 8), t172);
            GM_ST(uint32_t, ((uint8_t *)&t174 + 12), t173);
            F.ret = t174;
            goto gm_fret;
        }
        void * t175 = gm_l0;
        uint32_t t176 = gm_l1;
        gm_f_spot_of_bu22tqf((void *)&gm_l17, t175, t176);
        uint32_t t177 = GM_LD(uint32_t, (((uint8_t *)&gm_l17) + 4));
        uint8_t t178 = (!(t177 == ((uint32_t)4294967295ULL)));
        if (t178) {
            uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
            uint64_t t180 = gm_l2;
            uint64_t r181; bool o182 = __builtin_add_overflow(t179, t180, &r181);
            if (o182) gm_trap("integer overflow in `+`", gm_srcmi6k1ff8buo5, 224, 38);
            uint64_t t183 = r181;
            uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 16));
            uint8_t t185 = (t183 <= t184);
            gm_l27 = t185;
        } else {
            gm_l27 = ((uint8_t)0);
        }
        uint8_t t186 = gm_l27;
        if (t186) {
            uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 16));
            unsigned __int128 n188 = (unsigned __int128)((uint64_t)31ULL);
            if (n188 >= 64) gm_trap_shift((uint64_t)n188, "u64", gm_srcmi6k1ff8buo5, 224, 70);
            uint64_t r189 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n188);
            bool o190 = (uint64_t)(r189 >> (int)n188) != ((uint64_t)1ULL);
            if (o190) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 224, 70);
            uint64_t t191 = r189;
            uint8_t t192 = (t187 < t191);
            gm_l26 = t192;
        } else {
            gm_l26 = ((uint8_t)0);
        }
        uint8_t t193 = gm_l26;
        if (t193) {
            uint8_t t194 = gm_l4;
            if (t194) {
                uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                void * t196 = gm_l0;
                void * t197 = GM_LD(void *, ((uint8_t *)t196));
                uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)t197) + 496));
                if (t198 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 224, 96);
                uint64_t t199 = (uint64_t)(t195 % t198);
                uint8_t t200 = (!(t199 == ((uint64_t)0ULL)));
                gm_l28 = t200;
            } else {
                gm_l28 = ((uint8_t)0);
            }
            uint8_t t201 = gm_l28;
            uint8_t t202 = (uint8_t)!t201;
            gm_l25 = t202;
        } else {
            gm_l25 = ((uint8_t)0);
        }
        uint8_t t203 = gm_l25;
        gm_l18 = t203;
        uint8_t t204 = gm_l18;
        if (t204) {
            uint32_t t205 = GM_LD(uint32_t, (((uint8_t *)&gm_l17) + 4));
            gm_l19 = t205;
        } else {
            uint32_t t206 = gm_l7;
            gm_l19 = t206;
        }
        uint8_t t207 = gm_l18;
        if (t207) {
            uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 16));
            gm_l29 = t208;
        } else {
            uint64_t t209 = gm_l2;
            gm_l29 = t209;
        }
    }
    {
        uint64_t t210 = gm_l29;
        if (!((uint64_t)(t210) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcmi6k1ff8buo5, 226, 12);
        int64_t t211 = (int64_t)t210;
        gm_l20 = t211;
        void * t212 = gm_l0;
        uint32_t t213 = gm_l19;
        uint32_t t214 = gm_l10;
        gm_t9qkh0rsooc8d t215;
        GM_ST(uint8_t, ((uint8_t *)&t215 + 0), ((uint8_t)10ULL));
        uint32_t t216 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t212, t215, t213, t214);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t216;
        int64_t t217 = gm_l20;
        uint8_t t218 = ((t217 == ((int64_t)1LL)));
        if (t218) {
            void * t219 = gm_l0;
            void * t220 = gm_l0;
            uint32_t t221 = gm_l21;
            uint32_t t222 = gm_l11;
            gm_t9qkh0rsooc8d t223;
            GM_ST(uint8_t, ((uint8_t *)&t223 + 0), ((uint8_t)9ULL));
            uint32_t t224 = gm_f_cmp_5c1pdns((void *)NULL, cx, NULL, t220, t223, t221, t222);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t225 = gm_l8;
            gm_b0_1 t226 = gm_f_when_true_i5i48vj((void *)NULL, cx, NULL, t219, t224, t225);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t227 = gm_l0;
            void * t228 = gm_l0;
            uint32_t t229 = gm_l11;
            int64_t t230 = gm_l20;
            gm_t9qkh0rsooc8d t231;
            GM_ST(uint8_t, ((uint8_t *)&t231 + 0), ((uint8_t)6ULL));
            uint32_t t232 = gm_f_cmp_imm_qaovhot((void *)NULL, cx, NULL, t228, t231, t229, t230);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t233 = gm_l8;
            gm_b0_1 t234 = gm_f_when_true_i5i48vj((void *)NULL, cx, NULL, t227, t232, t233);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t235 = gm_l0;
            void * t236 = gm_l0;
            uint32_t t237 = gm_l21;
            void * t238 = gm_l0;
            uint32_t t239 = gm_l11;
            int64_t t240 = gm_l20;
            gm_t9qkh0rsooc8d t241;
            GM_ST(uint8_t, ((uint8_t *)&t241 + 0), ((uint8_t)8ULL));
            gm_t9qkh0rsooc8d t242;
            GM_ST(uint8_t, ((uint8_t *)&t242 + 0), ((uint8_t)10ULL));
            uint32_t t243 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t238, t242, t239, t240);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t244 = gm_f_cmp_5c1pdns((void *)NULL, cx, NULL, t236, t241, t237, t243);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t245 = gm_l8;
            gm_b0_1 t246 = gm_f_when_true_i5i48vj((void *)NULL, cx, NULL, t235, t244, t245);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t247 = gm_l4;
        if (t247) {
            void * t248 = gm_l0;
            void * t249 = gm_l0;
            void * t250 = gm_l0;
            uint32_t t251 = gm_l19;
            uint32_t t252 = gm_l21;
            gm_t9qkh0rsooc8d t253;
            GM_ST(uint8_t, ((uint8_t *)&t253 + 0), ((uint8_t)12ULL));
            gm_t9qkh0rsooc8d t254;
            GM_ST(uint8_t, ((uint8_t *)&t254 + 0), ((uint8_t)13ULL));
            uint32_t t255 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t250, t254, t251, t252);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t256 = gm_l0;
            void * t257 = GM_LD(void *, ((uint8_t *)t256));
            uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)t257) + 496));
            if (!((uint64_t)(t258) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcmi6k1ff8buo5, 234, 66);
            int64_t t259 = (int64_t)t258;
            int64_t r260; bool o261 = __builtin_sub_overflow(t259, ((int64_t)1LL), &r260);
            if (o261) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 234, 66);
            int64_t t262 = r260;
            uint32_t t263 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t249, t253, t255, t262);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t264 = gm_l8;
            gm_b0_1 t265 = gm_f_when_true_i5i48vj((void *)NULL, cx, NULL, t248, t263, t264);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t266 = gm_l18;
        if (t266) {
            void * t267 = gm_l0;
            uint32_t t268 = gm_l21;
            uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
            uint32_t t270 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t267, t268, t269);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l21 = t270;
        }
    }
    {
        uint32_t t271 = gm_l7;
        uint32_t t272 = gm_l9;
        uint32_t t273 = gm_l21;
        uint32_t t274 = gm_l8;
        gm_thpdbp3q7rdrc t275;
        GM_ST(uint32_t, ((uint8_t *)&t275 + 0), t271);
        GM_ST(uint32_t, ((uint8_t *)&t275 + 4), t272);
        GM_ST(uint32_t, ((uint8_t *)&t275 + 8), t273);
        GM_ST(uint32_t, ((uint8_t *)&t275 + 12), t274);
        F.ret = t275;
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
__attribute__((aligned(4))) gm_thpdbp3q7rdrc gm_f_reach_muiq3fp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint8_t a3, uint8_t a4) {
    struct gm_fr_reach_muiq3fp F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    uint64_t gm_l2; /* n */
    uint8_t gm_l3; /* write */
    uint8_t gm_l4; /* word */
    uint32_t gm_l5; /* c */
    uint8_t gm_l6; /* own */
    uint32_t gm_l7; /* raw */
    uint32_t gm_l8; /* slow */
    uint32_t gm_l9; /* rec */
    uint32_t gm_l10; /* lo */
    uint32_t gm_l11; /* size */
    uint32_t gm_l12; /* s */
    uint32_t gm_l13; /* v */
    uint32_t gm_l14; /* have */
    uint32_t gm_l15; /* r */
    uint32_t gm_l16; /* odd */
    gm_tgd79ackp4o1m gm_l17; /* s */
    uint8_t gm_l18; /* shared */
    uint32_t gm_l19; /* start */
    int64_t gm_l20; /* all */
    uint32_t gm_l21; /* off */
    GM_STACK_CHECK(&F, 1419u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t9805qtonbsag gm_l22;
    uint64_t gm_l23;
    uint64_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint64_t gm_l29;
    {
        void * t4 = gm_l0;
        uint32_t t5 = gm_l1;
        uint32_t t6 = gm_f_cap_of_5grgmk5_s8bq5vr((void *)NULL, cx, NULL, t4, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t6;
        void * t7 = gm_l0;
        uint32_t t8 = gm_l1;
        uint8_t t9 = gm_f_is_own_snp7sgq(t7, t8);
        gm_l6 = t9;
        void * t10 = gm_l0;
        uint32_t t11 = gm_l1;
        uint32_t t12 = gm_f_bare_ffjg4rq_s8bq5vr((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t12;
        void * t13 = gm_l0;
        uint32_t t14 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t14;
        gm_l9 = ((uint32_t)4294967295ULL);
        gm_l10 = ((uint32_t)4294967295ULL);
        gm_l11 = ((uint32_t)4294967295ULL);
        {
            {
                void * t15 = gm_l0;
                uint32_t t16 = gm_l5;
                gm_t9805qtonbsag t17 = gm_f_view_of_a078il8_s8bq5vr((void *)NULL, cx, NULL, t15, t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t17;
                uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l22))[4] != 0);
                if (!t18) {
                    goto gm_lb2;
                }
                uint32_t t19 = GM_LD(uint32_t, ((uint8_t *)&gm_l22));
                gm_l12 = t19;
                void * t20 = gm_l0;
                uint32_t t21 = gm_l12;
                uint32_t t22 = gm_f_slot_addr_46umsoc_s8bq5vr((void *)NULL, cx, NULL, t20, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t22;
                void * t23 = gm_l0;
                uint32_t t24 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l14 = t24;
                void * t25 = gm_l0;
                void * t26 = gm_l0;
                uint32_t t27 = gm_l5;
                void * t28 = gm_l0;
                uint32_t t29 = gm_l13;
                gm_t9qkh0rsooc8d t30;
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)0ULL));
                gm_t9qkh0rsooc8d t31;
                GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)7ULL));
                uint32_t t32 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t28, t31, t29, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t33 = gm_f_cmp_5c1pdns_s8bq5vr((void *)NULL, cx, NULL, t26, t30, t27, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t34 = gm_l14;
                gm_b0_1 t35 = gm_f_when_true_i5i48vj_s8bq5vr((void *)NULL, cx, NULL, t25, t33, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t36 = gm_l0;
                uint32_t t37 = gm_l5;
                uint32_t t38 = gm_f_record_of_6emmadd_s8bq5vr((void *)NULL, cx, NULL, t36, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l15 = t38;
                void * t39 = gm_l0;
                uint32_t t40 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l16 = t40;
                void * t41 = gm_l0;
                uint32_t t42 = gm_l13;
                uint32_t t43 = gm_l5;
                gm_t9qkh0rsooc8d t44;
                GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)7ULL));
                gm_b0_1 t45 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t41, t44, t42, t43, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t46 = gm_l0;
                uint32_t t47 = gm_l5;
                uint32_t t48 = gm_l15;
                uint32_t t49 = gm_l16;
                gm_b0_1 t50 = gm_f_usual_e0bna1d_s8bq5vr((void *)NULL, cx, NULL, t46, t47, t48, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t51 = gm_l0;
                uint32_t t52 = gm_l13;
                uint32_t t53 = gm_l15;
                gm_t9qkh0rsooc8d t54;
                GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)7ULL));
                gm_b0_1 t55 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t51, t54, t52, t53, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t56 = gm_l0;
                uint32_t t57 = gm_l13;
                void * t58 = gm_l0;
                uint32_t t59 = gm_l15;
                gm_t9qkh0rsooc8d t60;
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)7ULL));
                uint32_t t61 = gm_f_get_usize_5hmm8k3_s8bq5vr((void *)NULL, cx, NULL, t58, t59, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t62 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t56, t60, t57, t61, ((uint64_t)16ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t63 = gm_l0;
                uint32_t t64 = gm_l13;
                void * t65 = gm_l0;
                uint32_t t66 = gm_l15;
                void * t67 = gm_l0;
                void * t68 = GM_LD(void *, ((uint8_t *)t67));
                uint64_t t69 = GM_LD(uint64_t, ((((uint8_t *)t68) + 496) + 304));
                gm_t9qkh0rsooc8d t70;
                GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)7ULL));
                uint32_t t71 = gm_f_get_usize_5hmm8k3_s8bq5vr((void *)NULL, cx, NULL, t65, t66, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t72 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t63, t70, t64, t71, ((uint64_t)24ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t73 = gm_l0;
                uint32_t t74 = gm_l13;
                void * t75 = gm_l0;
                uint32_t t76 = gm_l15;
                void * t77 = gm_l0;
                void * t78 = GM_LD(void *, ((uint8_t *)t77));
                uint64_t t79 = GM_LD(uint64_t, ((((uint8_t *)t78) + 496) + 312));
                gm_t9qkh0rsooc8d t80;
                GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)7ULL));
                uint32_t t81 = gm_f_get_usize_5hmm8k3_s8bq5vr((void *)NULL, cx, NULL, t75, t76, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t82 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t73, t80, t74, t81, ((uint64_t)32ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t83 = gm_l0;
                uint32_t t84 = gm_l14;
                gm_b0_1 t85 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t83, t84);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t86 = gm_l0;
                uint32_t t87 = gm_l16;
                gm_b0_1 t88 = gm_f_rarely_j8asek0_s8bq5vr((void *)NULL, cx, NULL, t86, t87);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t89 = gm_l0;
                void * t90 = gm_l0;
                uint32_t t91 = gm_l13;
                uint32_t t92 = gm_f_offset_8v9plgf_s8bq5vr((void *)NULL, cx, NULL, t90, t91, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t x95 = ((uint64_t)40ULL);
                uint64_t r93 = (uint64_t)(x95 - ((uint64_t)8ULL)); bool o94 = r93 > x95;
                if (o94) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 202, 43);
                uint64_t t96 = r93;
                gm_b0_1 t97 = gm_f_zero_mem_ubjichp_s8bq5vr((void *)NULL, cx, NULL, t89, t92, t96);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t98 = gm_l0;
                uint32_t t99 = gm_l14;
                gm_b0_1 t100 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t98, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t101 = gm_l0;
                gm_f_often_n91btg8(t101);
                void * t102 = gm_l0;
                uint32_t t103 = gm_l14;
                gm_b0_1 t104 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t102, t103);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t105 = gm_l0;
                uint32_t t106 = gm_l13;
                uint32_t t107 = gm_l5;
                gm_t9qkh0rsooc8d t108;
                GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)7ULL));
                gm_b0_1 t109 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t105, t108, t106, t107, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t110 = gm_l0;
                uint32_t t111 = gm_l13;
                gm_t9qkh0rsooc8d t112;
                GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)7ULL));
                uint32_t t113 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t110, t112, t111, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l9 = t113;
                void * t114 = gm_l0;
                uint32_t t115 = gm_l13;
                gm_t9qkh0rsooc8d t116;
                GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)7ULL));
                uint32_t t117 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t114, t116, t115, ((uint64_t)16ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t117;
                uint8_t t118 = gm_l6;
                if (t118) {
                    void * t119 = gm_l0;
                    uint32_t t120 = gm_l9;
                    uint32_t t121 = gm_l8;
                    gm_b0_1 t122 = gm_f_when_false_b3lgoa0_s8bq5vr((void *)NULL, cx, NULL, t119, t120, t121);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    void * t123 = gm_l0;
                    uint32_t t124 = gm_l13;
                    uint8_t t125 = gm_l3;
                    gm_t9qkh0rsooc8d t126;
                    GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)7ULL));
                    if (t125) {
                        gm_l23 = ((uint64_t)32ULL);
                    } else {
                        gm_l23 = ((uint64_t)24ULL);
                    }
                    uint64_t t127 = gm_l23;
                    uint32_t t128 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t123, t126, t124, t127);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t128;
                }
                goto gm_lb1;
            }
gm_lb2:;
            void * t129 = gm_l0;
            uint32_t t130 = gm_l5;
            uint32_t t131 = gm_f_record_of_6emmadd_s8bq5vr((void *)NULL, cx, NULL, t129, t130);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t131;
            uint8_t t132 = gm_l6;
            if (t132) {
                void * t133 = gm_l0;
                void * t134 = gm_l0;
                void * t135 = gm_l0;
                uint32_t t136 = gm_l9;
                gm_t9qkh0rsooc8d t137;
                GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)12ULL));
                gm_t9qkh0rsooc8d t138;
                GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)7ULL));
                uint32_t t139 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t135, t138, t136, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t140 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t134, t137, t139, ((int64_t)2048LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t141 = gm_l8;
                gm_b0_1 t142 = gm_f_when_true_i5i48vj_s8bq5vr((void *)NULL, cx, NULL, t133, t140, t141);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t143 = gm_l0;
                uint32_t t144 = gm_l9;
                uint32_t t145 = gm_f_get_usize_5hmm8k3_s8bq5vr((void *)NULL, cx, NULL, t143, t144, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t145;
            } else {
                void * t146 = gm_l0;
                uint32_t t147 = gm_l5;
                uint32_t t148 = gm_l9;
                uint32_t t149 = gm_l8;
                gm_b0_1 t150 = gm_f_usual_e0bna1d_s8bq5vr((void *)NULL, cx, NULL, t146, t147, t148, t149);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t151 = gm_l0;
                uint32_t t152 = gm_l9;
                uint32_t t153 = gm_f_get_usize_5hmm8k3_s8bq5vr((void *)NULL, cx, NULL, t151, t152, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t153;
                void * t154 = gm_l0;
                uint32_t t155 = gm_l9;
                uint8_t t156 = gm_l3;
                if (t156) {
                    void * t157 = gm_l0;
                    void * t158 = GM_LD(void *, ((uint8_t *)t157));
                    uint64_t t159 = GM_LD(uint64_t, ((((uint8_t *)t158) + 496) + 312));
                    gm_l24 = t159;
                } else {
                    void * t160 = gm_l0;
                    void * t161 = GM_LD(void *, ((uint8_t *)t160));
                    uint64_t t162 = GM_LD(uint64_t, ((((uint8_t *)t161) + 496) + 304));
                    gm_l24 = t162;
                }
                uint64_t t163 = gm_l24;
                uint32_t t164 = gm_f_get_usize_5hmm8k3_s8bq5vr((void *)NULL, cx, NULL, t154, t155, t163);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t164;
            }
        }
gm_lb1:;
    }
    {
        uint8_t t165 = gm_l6;
        if (t165) {
            uint32_t t166 = gm_l7;
            uint32_t t167 = gm_l9;
            void * t168 = gm_l0;
            uint32_t t169 = gm_l7;
            uint32_t t170 = gm_l10;
            gm_t9qkh0rsooc8d t171;
            GM_ST(uint8_t, ((uint8_t *)&t171 + 0), ((uint8_t)10ULL));
            uint32_t t172 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t168, t171, t169, t170);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t173 = gm_l8;
            gm_thpdbp3q7rdrc t174;
            GM_ST(uint32_t, ((uint8_t *)&t174 + 0), t166);
            GM_ST(uint32_t, ((uint8_t *)&t174 + 4), t167);
            GM_ST(uint32_t, ((uint8_t *)&t174 + 8), t172);
            GM_ST(uint32_t, ((uint8_t *)&t174 + 12), t173);
            F.ret = t174;
            goto gm_fret;
        }
        void * t175 = gm_l0;
        uint32_t t176 = gm_l1;
        gm_f_spot_of_bu22tqf((void *)&gm_l17, t175, t176);
        uint32_t t177 = GM_LD(uint32_t, (((uint8_t *)&gm_l17) + 4));
        uint8_t t178 = (!(t177 == ((uint32_t)4294967295ULL)));
        if (t178) {
            uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
            uint64_t t180 = gm_l2;
            uint64_t r181; bool o182 = __builtin_add_overflow(t179, t180, &r181);
            if (o182) gm_trap("integer overflow in `+`", gm_srcmi6k1ff8buo5, 224, 38);
            uint64_t t183 = r181;
            uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 16));
            uint8_t t185 = (t183 <= t184);
            gm_l27 = t185;
        } else {
            gm_l27 = ((uint8_t)0);
        }
        uint8_t t186 = gm_l27;
        if (t186) {
            uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 16));
            unsigned __int128 n188 = (unsigned __int128)((uint64_t)31ULL);
            if (n188 >= 64) gm_trap_shift((uint64_t)n188, "u64", gm_srcmi6k1ff8buo5, 224, 70);
            uint64_t r189 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n188);
            bool o190 = (uint64_t)(r189 >> (int)n188) != ((uint64_t)1ULL);
            if (o190) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 224, 70);
            uint64_t t191 = r189;
            uint8_t t192 = (t187 < t191);
            gm_l26 = t192;
        } else {
            gm_l26 = ((uint8_t)0);
        }
        uint8_t t193 = gm_l26;
        if (t193) {
            uint8_t t194 = gm_l4;
            if (t194) {
                uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                void * t196 = gm_l0;
                void * t197 = GM_LD(void *, ((uint8_t *)t196));
                uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)t197) + 496));
                if (t198 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 224, 96);
                uint64_t t199 = (uint64_t)(t195 % t198);
                uint8_t t200 = (!(t199 == ((uint64_t)0ULL)));
                gm_l28 = t200;
            } else {
                gm_l28 = ((uint8_t)0);
            }
            uint8_t t201 = gm_l28;
            uint8_t t202 = (uint8_t)!t201;
            gm_l25 = t202;
        } else {
            gm_l25 = ((uint8_t)0);
        }
        uint8_t t203 = gm_l25;
        gm_l18 = t203;
        uint8_t t204 = gm_l18;
        if (t204) {
            uint32_t t205 = GM_LD(uint32_t, (((uint8_t *)&gm_l17) + 4));
            gm_l19 = t205;
        } else {
            uint32_t t206 = gm_l7;
            gm_l19 = t206;
        }
        uint8_t t207 = gm_l18;
        if (t207) {
            uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 16));
            gm_l29 = t208;
        } else {
            uint64_t t209 = gm_l2;
            gm_l29 = t209;
        }
    }
    {
        uint64_t t210 = gm_l29;
        if (!((uint64_t)(t210) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcmi6k1ff8buo5, 226, 12);
        int64_t t211 = (int64_t)t210;
        gm_l20 = t211;
        void * t212 = gm_l0;
        uint32_t t213 = gm_l19;
        uint32_t t214 = gm_l10;
        gm_t9qkh0rsooc8d t215;
        GM_ST(uint8_t, ((uint8_t *)&t215 + 0), ((uint8_t)10ULL));
        uint32_t t216 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t212, t215, t213, t214);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t216;
        int64_t t217 = gm_l20;
        uint8_t t218 = ((t217 == ((int64_t)1LL)));
        if (t218) {
            void * t219 = gm_l0;
            void * t220 = gm_l0;
            uint32_t t221 = gm_l21;
            uint32_t t222 = gm_l11;
            gm_t9qkh0rsooc8d t223;
            GM_ST(uint8_t, ((uint8_t *)&t223 + 0), ((uint8_t)9ULL));
            uint32_t t224 = gm_f_cmp_5c1pdns_s8bq5vr((void *)NULL, cx, NULL, t220, t223, t221, t222);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t225 = gm_l8;
            gm_b0_1 t226 = gm_f_when_true_i5i48vj_s8bq5vr((void *)NULL, cx, NULL, t219, t224, t225);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t227 = gm_l0;
            void * t228 = gm_l0;
            uint32_t t229 = gm_l11;
            int64_t t230 = gm_l20;
            gm_t9qkh0rsooc8d t231;
            GM_ST(uint8_t, ((uint8_t *)&t231 + 0), ((uint8_t)6ULL));
            uint32_t t232 = gm_f_cmp_imm_qaovhot_s8bq5vr((void *)NULL, cx, NULL, t228, t231, t229, t230);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t233 = gm_l8;
            gm_b0_1 t234 = gm_f_when_true_i5i48vj_s8bq5vr((void *)NULL, cx, NULL, t227, t232, t233);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t235 = gm_l0;
            void * t236 = gm_l0;
            uint32_t t237 = gm_l21;
            void * t238 = gm_l0;
            uint32_t t239 = gm_l11;
            int64_t t240 = gm_l20;
            gm_t9qkh0rsooc8d t241;
            GM_ST(uint8_t, ((uint8_t *)&t241 + 0), ((uint8_t)8ULL));
            gm_t9qkh0rsooc8d t242;
            GM_ST(uint8_t, ((uint8_t *)&t242 + 0), ((uint8_t)10ULL));
            uint32_t t243 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t238, t242, t239, t240);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t244 = gm_f_cmp_5c1pdns_s8bq5vr((void *)NULL, cx, NULL, t236, t241, t237, t243);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t245 = gm_l8;
            gm_b0_1 t246 = gm_f_when_true_i5i48vj_s8bq5vr((void *)NULL, cx, NULL, t235, t244, t245);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t247 = gm_l4;
        if (t247) {
            void * t248 = gm_l0;
            void * t249 = gm_l0;
            void * t250 = gm_l0;
            uint32_t t251 = gm_l19;
            uint32_t t252 = gm_l21;
            gm_t9qkh0rsooc8d t253;
            GM_ST(uint8_t, ((uint8_t *)&t253 + 0), ((uint8_t)12ULL));
            gm_t9qkh0rsooc8d t254;
            GM_ST(uint8_t, ((uint8_t *)&t254 + 0), ((uint8_t)13ULL));
            uint32_t t255 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t250, t254, t251, t252);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t256 = gm_l0;
            void * t257 = GM_LD(void *, ((uint8_t *)t256));
            uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)t257) + 496));
            if (!((uint64_t)(t258) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcmi6k1ff8buo5, 234, 66);
            int64_t t259 = (int64_t)t258;
            int64_t r260; bool o261 = __builtin_sub_overflow(t259, ((int64_t)1LL), &r260);
            if (o261) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 234, 66);
            int64_t t262 = r260;
            uint32_t t263 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t249, t253, t255, t262);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t264 = gm_l8;
            gm_b0_1 t265 = gm_f_when_true_i5i48vj_s8bq5vr((void *)NULL, cx, NULL, t248, t263, t264);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t266 = gm_l18;
        if (t266) {
            void * t267 = gm_l0;
            uint32_t t268 = gm_l21;
            uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
            uint32_t t270 = gm_f_offset_8v9plgf_s8bq5vr((void *)NULL, cx, NULL, t267, t268, t269);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l21 = t270;
        }
    }
    {
        uint32_t t271 = gm_l7;
        uint32_t t272 = gm_l9;
        uint32_t t273 = gm_l21;
        uint32_t t274 = gm_l8;
        gm_thpdbp3q7rdrc t275;
        GM_ST(uint32_t, ((uint8_t *)&t275 + 0), t271);
        GM_ST(uint32_t, ((uint8_t *)&t275 + 4), t272);
        GM_ST(uint32_t, ((uint8_t *)&t275 + 8), t273);
        GM_ST(uint32_t, ((uint8_t *)&t275 + 12), t274);
        F.ret = t275;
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
__attribute__((aligned(4))) gm_thpdbp3q7rdrc gm_f_reach_muiq3fp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, uint8_t a3, uint8_t a4) {
    struct gm_fr_reach_muiq3fp F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    uint64_t gm_l2; /* n */
    uint8_t gm_l3; /* write */
    uint8_t gm_l4; /* word */
    uint32_t gm_l5; /* c */
    uint8_t gm_l6; /* own */
    uint32_t gm_l7; /* raw */
    uint32_t gm_l8; /* slow */
    uint32_t gm_l9; /* rec */
    uint32_t gm_l10; /* lo */
    uint32_t gm_l11; /* size */
    uint32_t gm_l12; /* s */
    uint32_t gm_l13; /* v */
    uint32_t gm_l14; /* have */
    uint32_t gm_l15; /* r */
    uint32_t gm_l16; /* odd */
    gm_tgd79ackp4o1m gm_l17; /* s */
    uint8_t gm_l18; /* shared */
    uint32_t gm_l19; /* start */
    int64_t gm_l20; /* all */
    uint32_t gm_l21; /* off */
    GM_STACK_CHECK(&F, 1419u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t9805qtonbsag gm_l22;
    uint64_t gm_l23;
    uint64_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint64_t gm_l29;
    {
        void * t4 = gm_l0;
        uint32_t t5 = gm_l1;
        uint32_t t6 = gm_f_cap_of_5grgmk5_sso7d0d((void *)NULL, cx, NULL, t4, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t6;
        void * t7 = gm_l0;
        uint32_t t8 = gm_l1;
        uint8_t t9 = gm_f_is_own_snp7sgq(t7, t8);
        gm_l6 = t9;
        void * t10 = gm_l0;
        uint32_t t11 = gm_l1;
        uint32_t t12 = gm_f_bare_ffjg4rq_sso7d0d((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t12;
        void * t13 = gm_l0;
        uint32_t t14 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t14;
        gm_l9 = ((uint32_t)4294967295ULL);
        gm_l10 = ((uint32_t)4294967295ULL);
        gm_l11 = ((uint32_t)4294967295ULL);
        {
            {
                void * t15 = gm_l0;
                uint32_t t16 = gm_l5;
                gm_t9805qtonbsag t17 = gm_f_view_of_a078il8_sso7d0d((void *)NULL, cx, NULL, t15, t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t17;
                uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l22))[4] != 0);
                if (!t18) {
                    goto gm_lb2;
                }
                uint32_t t19 = GM_LD(uint32_t, ((uint8_t *)&gm_l22));
                gm_l12 = t19;
                void * t20 = gm_l0;
                uint32_t t21 = gm_l12;
                uint32_t t22 = gm_f_slot_addr_46umsoc_sso7d0d((void *)NULL, cx, NULL, t20, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t22;
                void * t23 = gm_l0;
                uint32_t t24 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l14 = t24;
                void * t25 = gm_l0;
                void * t26 = gm_l0;
                uint32_t t27 = gm_l5;
                void * t28 = gm_l0;
                uint32_t t29 = gm_l13;
                gm_t9qkh0rsooc8d t30;
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)0ULL));
                gm_t9qkh0rsooc8d t31;
                GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)7ULL));
                uint32_t t32 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t28, t31, t29, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t33 = gm_f_cmp_5c1pdns_sso7d0d((void *)NULL, cx, NULL, t26, t30, t27, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t34 = gm_l14;
                gm_b0_1 t35 = gm_f_when_true_i5i48vj_sso7d0d((void *)NULL, cx, NULL, t25, t33, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t36 = gm_l0;
                uint32_t t37 = gm_l5;
                uint32_t t38 = gm_f_record_of_6emmadd_sso7d0d((void *)NULL, cx, NULL, t36, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l15 = t38;
                void * t39 = gm_l0;
                uint32_t t40 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l16 = t40;
                void * t41 = gm_l0;
                uint32_t t42 = gm_l13;
                uint32_t t43 = gm_l5;
                gm_t9qkh0rsooc8d t44;
                GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)7ULL));
                gm_b0_1 t45 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t41, t44, t42, t43, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t46 = gm_l0;
                uint32_t t47 = gm_l5;
                uint32_t t48 = gm_l15;
                uint32_t t49 = gm_l16;
                gm_b0_1 t50 = gm_f_usual_e0bna1d_sso7d0d((void *)NULL, cx, NULL, t46, t47, t48, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t51 = gm_l0;
                uint32_t t52 = gm_l13;
                uint32_t t53 = gm_l15;
                gm_t9qkh0rsooc8d t54;
                GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)7ULL));
                gm_b0_1 t55 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t51, t54, t52, t53, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t56 = gm_l0;
                uint32_t t57 = gm_l13;
                void * t58 = gm_l0;
                uint32_t t59 = gm_l15;
                gm_t9qkh0rsooc8d t60;
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)7ULL));
                uint32_t t61 = gm_f_get_usize_5hmm8k3_sso7d0d((void *)NULL, cx, NULL, t58, t59, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t62 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t56, t60, t57, t61, ((uint64_t)16ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t63 = gm_l0;
                uint32_t t64 = gm_l13;
                void * t65 = gm_l0;
                uint32_t t66 = gm_l15;
                void * t67 = gm_l0;
                void * t68 = GM_LD(void *, ((uint8_t *)t67));
                uint64_t t69 = GM_LD(uint64_t, ((((uint8_t *)t68) + 496) + 304));
                gm_t9qkh0rsooc8d t70;
                GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)7ULL));
                uint32_t t71 = gm_f_get_usize_5hmm8k3_sso7d0d((void *)NULL, cx, NULL, t65, t66, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t72 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t63, t70, t64, t71, ((uint64_t)24ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t73 = gm_l0;
                uint32_t t74 = gm_l13;
                void * t75 = gm_l0;
                uint32_t t76 = gm_l15;
                void * t77 = gm_l0;
                void * t78 = GM_LD(void *, ((uint8_t *)t77));
                uint64_t t79 = GM_LD(uint64_t, ((((uint8_t *)t78) + 496) + 312));
                gm_t9qkh0rsooc8d t80;
                GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)7ULL));
                uint32_t t81 = gm_f_get_usize_5hmm8k3_sso7d0d((void *)NULL, cx, NULL, t75, t76, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t82 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t73, t80, t74, t81, ((uint64_t)32ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t83 = gm_l0;
                uint32_t t84 = gm_l14;
                gm_b0_1 t85 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t83, t84);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t86 = gm_l0;
                uint32_t t87 = gm_l16;
                gm_b0_1 t88 = gm_f_rarely_j8asek0_sso7d0d((void *)NULL, cx, NULL, t86, t87);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t89 = gm_l0;
                void * t90 = gm_l0;
                uint32_t t91 = gm_l13;
                uint32_t t92 = gm_f_offset_8v9plgf_sso7d0d((void *)NULL, cx, NULL, t90, t91, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t x95 = ((uint64_t)40ULL);
                uint64_t r93 = (uint64_t)(x95 - ((uint64_t)8ULL)); bool o94 = r93 > x95;
                if (o94) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 202, 43);
                uint64_t t96 = r93;
                gm_b0_1 t97 = gm_f_zero_mem_ubjichp_sso7d0d((void *)NULL, cx, NULL, t89, t92, t96);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t98 = gm_l0;
                uint32_t t99 = gm_l14;
                gm_b0_1 t100 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t98, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t101 = gm_l0;
                gm_f_often_n91btg8(t101);
                void * t102 = gm_l0;
                uint32_t t103 = gm_l14;
                gm_b0_1 t104 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t102, t103);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t105 = gm_l0;
                uint32_t t106 = gm_l13;
                uint32_t t107 = gm_l5;
                gm_t9qkh0rsooc8d t108;
                GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)7ULL));
                gm_b0_1 t109 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t105, t108, t106, t107, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t110 = gm_l0;
                uint32_t t111 = gm_l13;
                gm_t9qkh0rsooc8d t112;
                GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)7ULL));
                uint32_t t113 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t110, t112, t111, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l9 = t113;
                void * t114 = gm_l0;
                uint32_t t115 = gm_l13;
                gm_t9qkh0rsooc8d t116;
                GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)7ULL));
                uint32_t t117 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t114, t116, t115, ((uint64_t)16ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t117;
                uint8_t t118 = gm_l6;
                if (t118) {
                    void * t119 = gm_l0;
                    uint32_t t120 = gm_l9;
                    uint32_t t121 = gm_l8;
                    gm_b0_1 t122 = gm_f_when_false_b3lgoa0_sso7d0d((void *)NULL, cx, NULL, t119, t120, t121);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    void * t123 = gm_l0;
                    uint32_t t124 = gm_l13;
                    uint8_t t125 = gm_l3;
                    gm_t9qkh0rsooc8d t126;
                    GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)7ULL));
                    if (t125) {
                        gm_l23 = ((uint64_t)32ULL);
                    } else {
                        gm_l23 = ((uint64_t)24ULL);
                    }
                    uint64_t t127 = gm_l23;
                    uint32_t t128 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t123, t126, t124, t127);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t128;
                }
                goto gm_lb1;
            }
gm_lb2:;
            void * t129 = gm_l0;
            uint32_t t130 = gm_l5;
            uint32_t t131 = gm_f_record_of_6emmadd_sso7d0d((void *)NULL, cx, NULL, t129, t130);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t131;
            uint8_t t132 = gm_l6;
            if (t132) {
                void * t133 = gm_l0;
                void * t134 = gm_l0;
                void * t135 = gm_l0;
                uint32_t t136 = gm_l9;
                gm_t9qkh0rsooc8d t137;
                GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)12ULL));
                gm_t9qkh0rsooc8d t138;
                GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)7ULL));
                uint32_t t139 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t135, t138, t136, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t140 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t134, t137, t139, ((int64_t)2048LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t141 = gm_l8;
                gm_b0_1 t142 = gm_f_when_true_i5i48vj_sso7d0d((void *)NULL, cx, NULL, t133, t140, t141);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t143 = gm_l0;
                uint32_t t144 = gm_l9;
                uint32_t t145 = gm_f_get_usize_5hmm8k3_sso7d0d((void *)NULL, cx, NULL, t143, t144, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t145;
            } else {
                void * t146 = gm_l0;
                uint32_t t147 = gm_l5;
                uint32_t t148 = gm_l9;
                uint32_t t149 = gm_l8;
                gm_b0_1 t150 = gm_f_usual_e0bna1d_sso7d0d((void *)NULL, cx, NULL, t146, t147, t148, t149);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t151 = gm_l0;
                uint32_t t152 = gm_l9;
                uint32_t t153 = gm_f_get_usize_5hmm8k3_sso7d0d((void *)NULL, cx, NULL, t151, t152, ((uint64_t)8ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t153;
                void * t154 = gm_l0;
                uint32_t t155 = gm_l9;
                uint8_t t156 = gm_l3;
                if (t156) {
                    void * t157 = gm_l0;
                    void * t158 = GM_LD(void *, ((uint8_t *)t157));
                    uint64_t t159 = GM_LD(uint64_t, ((((uint8_t *)t158) + 496) + 312));
                    gm_l24 = t159;
                } else {
                    void * t160 = gm_l0;
                    void * t161 = GM_LD(void *, ((uint8_t *)t160));
                    uint64_t t162 = GM_LD(uint64_t, ((((uint8_t *)t161) + 496) + 304));
                    gm_l24 = t162;
                }
                uint64_t t163 = gm_l24;
                uint32_t t164 = gm_f_get_usize_5hmm8k3_sso7d0d((void *)NULL, cx, NULL, t154, t155, t163);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t164;
            }
        }
gm_lb1:;
    }
    {
        uint8_t t165 = gm_l6;
        if (t165) {
            uint32_t t166 = gm_l7;
            uint32_t t167 = gm_l9;
            void * t168 = gm_l0;
            uint32_t t169 = gm_l7;
            uint32_t t170 = gm_l10;
            gm_t9qkh0rsooc8d t171;
            GM_ST(uint8_t, ((uint8_t *)&t171 + 0), ((uint8_t)10ULL));
            uint32_t t172 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t168, t171, t169, t170);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t173 = gm_l8;
            gm_thpdbp3q7rdrc t174;
            GM_ST(uint32_t, ((uint8_t *)&t174 + 0), t166);
            GM_ST(uint32_t, ((uint8_t *)&t174 + 4), t167);
            GM_ST(uint32_t, ((uint8_t *)&t174 + 8), t172);
            GM_ST(uint32_t, ((uint8_t *)&t174 + 12), t173);
            F.ret = t174;
            goto gm_fret;
        }
        void * t175 = gm_l0;
        uint32_t t176 = gm_l1;
        gm_f_spot_of_bu22tqf((void *)&gm_l17, t175, t176);
        uint32_t t177 = GM_LD(uint32_t, (((uint8_t *)&gm_l17) + 4));
        uint8_t t178 = (!(t177 == ((uint32_t)4294967295ULL)));
        if (t178) {
            uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
            uint64_t t180 = gm_l2;
            uint64_t r181; bool o182 = __builtin_add_overflow(t179, t180, &r181);
            if (o182) gm_trap("integer overflow in `+`", gm_srcmi6k1ff8buo5, 224, 38);
            uint64_t t183 = r181;
            uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 16));
            uint8_t t185 = (t183 <= t184);
            gm_l27 = t185;
        } else {
            gm_l27 = ((uint8_t)0);
        }
        uint8_t t186 = gm_l27;
        if (t186) {
            uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 16));
            unsigned __int128 n188 = (unsigned __int128)((uint64_t)31ULL);
            if (n188 >= 64) gm_trap_shift((uint64_t)n188, "u64", gm_srcmi6k1ff8buo5, 224, 70);
            uint64_t r189 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n188);
            bool o190 = (uint64_t)(r189 >> (int)n188) != ((uint64_t)1ULL);
            if (o190) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 224, 70);
            uint64_t t191 = r189;
            uint8_t t192 = (t187 < t191);
            gm_l26 = t192;
        } else {
            gm_l26 = ((uint8_t)0);
        }
        uint8_t t193 = gm_l26;
        if (t193) {
            uint8_t t194 = gm_l4;
            if (t194) {
                uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                void * t196 = gm_l0;
                void * t197 = GM_LD(void *, ((uint8_t *)t196));
                uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)t197) + 496));
                if (t198 == 0) gm_trap("division by zero", gm_srcmi6k1ff8buo5, 224, 96);
                uint64_t t199 = (uint64_t)(t195 % t198);
                uint8_t t200 = (!(t199 == ((uint64_t)0ULL)));
                gm_l28 = t200;
            } else {
                gm_l28 = ((uint8_t)0);
            }
            uint8_t t201 = gm_l28;
            uint8_t t202 = (uint8_t)!t201;
            gm_l25 = t202;
        } else {
            gm_l25 = ((uint8_t)0);
        }
        uint8_t t203 = gm_l25;
        gm_l18 = t203;
        uint8_t t204 = gm_l18;
        if (t204) {
            uint32_t t205 = GM_LD(uint32_t, (((uint8_t *)&gm_l17) + 4));
            gm_l19 = t205;
        } else {
            uint32_t t206 = gm_l7;
            gm_l19 = t206;
        }
        uint8_t t207 = gm_l18;
        if (t207) {
            uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 16));
            gm_l29 = t208;
        } else {
            uint64_t t209 = gm_l2;
            gm_l29 = t209;
        }
    }
    {
        uint64_t t210 = gm_l29;
        if (!((uint64_t)(t210) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcmi6k1ff8buo5, 226, 12);
        int64_t t211 = (int64_t)t210;
        gm_l20 = t211;
        void * t212 = gm_l0;
        uint32_t t213 = gm_l19;
        uint32_t t214 = gm_l10;
        gm_t9qkh0rsooc8d t215;
        GM_ST(uint8_t, ((uint8_t *)&t215 + 0), ((uint8_t)10ULL));
        uint32_t t216 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t212, t215, t213, t214);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t216;
        int64_t t217 = gm_l20;
        uint8_t t218 = ((t217 == ((int64_t)1LL)));
        if (t218) {
            void * t219 = gm_l0;
            void * t220 = gm_l0;
            uint32_t t221 = gm_l21;
            uint32_t t222 = gm_l11;
            gm_t9qkh0rsooc8d t223;
            GM_ST(uint8_t, ((uint8_t *)&t223 + 0), ((uint8_t)9ULL));
            uint32_t t224 = gm_f_cmp_5c1pdns_sso7d0d((void *)NULL, cx, NULL, t220, t223, t221, t222);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t225 = gm_l8;
            gm_b0_1 t226 = gm_f_when_true_i5i48vj_sso7d0d((void *)NULL, cx, NULL, t219, t224, t225);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t227 = gm_l0;
            void * t228 = gm_l0;
            uint32_t t229 = gm_l11;
            int64_t t230 = gm_l20;
            gm_t9qkh0rsooc8d t231;
            GM_ST(uint8_t, ((uint8_t *)&t231 + 0), ((uint8_t)6ULL));
            uint32_t t232 = gm_f_cmp_imm_qaovhot_sso7d0d((void *)NULL, cx, NULL, t228, t231, t229, t230);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t233 = gm_l8;
            gm_b0_1 t234 = gm_f_when_true_i5i48vj_sso7d0d((void *)NULL, cx, NULL, t227, t232, t233);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t235 = gm_l0;
            void * t236 = gm_l0;
            uint32_t t237 = gm_l21;
            void * t238 = gm_l0;
            uint32_t t239 = gm_l11;
            int64_t t240 = gm_l20;
            gm_t9qkh0rsooc8d t241;
            GM_ST(uint8_t, ((uint8_t *)&t241 + 0), ((uint8_t)8ULL));
            gm_t9qkh0rsooc8d t242;
            GM_ST(uint8_t, ((uint8_t *)&t242 + 0), ((uint8_t)10ULL));
            uint32_t t243 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t238, t242, t239, t240);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t244 = gm_f_cmp_5c1pdns_sso7d0d((void *)NULL, cx, NULL, t236, t241, t237, t243);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t245 = gm_l8;
            gm_b0_1 t246 = gm_f_when_true_i5i48vj_sso7d0d((void *)NULL, cx, NULL, t235, t244, t245);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t247 = gm_l4;
        if (t247) {
            void * t248 = gm_l0;
            void * t249 = gm_l0;
            void * t250 = gm_l0;
            uint32_t t251 = gm_l19;
            uint32_t t252 = gm_l21;
            gm_t9qkh0rsooc8d t253;
            GM_ST(uint8_t, ((uint8_t *)&t253 + 0), ((uint8_t)12ULL));
            gm_t9qkh0rsooc8d t254;
            GM_ST(uint8_t, ((uint8_t *)&t254 + 0), ((uint8_t)13ULL));
            uint32_t t255 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t250, t254, t251, t252);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t256 = gm_l0;
            void * t257 = GM_LD(void *, ((uint8_t *)t256));
            uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)t257) + 496));
            if (!((uint64_t)(t258) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcmi6k1ff8buo5, 234, 66);
            int64_t t259 = (int64_t)t258;
            int64_t r260; bool o261 = __builtin_sub_overflow(t259, ((int64_t)1LL), &r260);
            if (o261) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 234, 66);
            int64_t t262 = r260;
            uint32_t t263 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t249, t253, t255, t262);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t264 = gm_l8;
            gm_b0_1 t265 = gm_f_when_true_i5i48vj_sso7d0d((void *)NULL, cx, NULL, t248, t263, t264);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t266 = gm_l18;
        if (t266) {
            void * t267 = gm_l0;
            uint32_t t268 = gm_l21;
            uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
            uint32_t t270 = gm_f_offset_8v9plgf_sso7d0d((void *)NULL, cx, NULL, t267, t268, t269);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l21 = t270;
        }
    }
    {
        uint32_t t271 = gm_l7;
        uint32_t t272 = gm_l9;
        uint32_t t273 = gm_l21;
        uint32_t t274 = gm_l8;
        gm_thpdbp3q7rdrc t275;
        GM_ST(uint32_t, ((uint8_t *)&t275 + 0), t271);
        GM_ST(uint32_t, ((uint8_t *)&t275 + 4), t272);
        GM_ST(uint32_t, ((uint8_t *)&t275 + 8), t273);
        GM_ST(uint32_t, ((uint8_t *)&t275 + 12), t274);
        F.ret = t275;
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
__attribute__((aligned(4))) uint32_t gm_f_record_of_6emmadd(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_record_of_6emmadd F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* c */
    uint32_t gm_l2; /* word */
    uint32_t gm_l3; /* chunk */
    uint64_t gm_l4; /* size */
    uint32_t gm_l5; /* bits */
    uint32_t gm_l6; /* at */
    GM_STACK_CHECK(&F, 441u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 496));
    uint32_t t5 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t4) & (((unsigned __int128)1 << 64) - 1)), 64);
    gm_l2 = t5;
    void * t6 = gm_l0;
    void * t7 = gm_l0;
    uint32_t t8 = gm_l1;
    uint32_t t9 = gm_l2;
    uint32_t x12 = ((uint32_t)14ULL);
    uint32_t r10 = (uint32_t)(x12 - t9); bool o11 = r10 > x12;
    if (o11) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 145, 51);
    uint32_t t13 = r10;
    int64_t t14 = (int64_t)t13;
    gm_t9qkh0rsooc8d t15;
    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)12ULL));
    gm_t9qkh0rsooc8d t16;
    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)16ULL));
    uint32_t t17 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t7, t16, t8, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t x20 = ((uint32_t)28ULL);
    uint32_t r18 = (uint32_t)(x20 - ((uint32_t)14ULL)); bool o19 = r18 > x20;
    if (o19) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 145, 84);
    uint32_t t21 = r18;
    unsigned __int128 n22 = (unsigned __int128)t21;
    if (n22 >= 64) gm_trap_shift((uint64_t)n22, "i64", gm_srcmi6k1ff8buo5, 145, 78);
    int64_t r23 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n22);
    bool o24 = (int64_t)(r23 >> (int)n22) != ((int64_t)1LL);
    if (o24) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 145, 78);
    int64_t t25 = r23;
    int64_t r26; bool o27 = __builtin_sub_overflow(t25, ((int64_t)1LL), &r26);
    if (o27) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 145, 77);
    int64_t t28 = r26;
    uint32_t t29 = gm_l2;
    unsigned __int128 n30 = (unsigned __int128)t29;
    if (n30 >= 64) gm_trap_shift((uint64_t)n30, "i64", gm_srcmi6k1ff8buo5, 145, 76);
    int64_t r31 = (int64_t)((uint64_t)t28 << (int)n30);
    bool o32 = (int64_t)(r31 >> (int)n30) != t28;
    if (o32) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 145, 76);
    int64_t t33 = r31;
    uint32_t t34 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t6, t15, t17, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t34;
    void * t35 = gm_l0;
    void * t36 = GM_LD(void *, ((uint8_t *)t35));
    uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t36) + 496) + 296));
    gm_l4 = t37;
    uint64_t t38 = gm_l4;
    uint32_t t39 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t38) & (((unsigned __int128)1 << 64) - 1)), 64);
    gm_l5 = t39;
    uint64_t t40 = gm_l4;
    uint32_t t41 = gm_l5;
    unsigned __int128 n42 = (unsigned __int128)t41;
    if (n42 >= 64) gm_trap_shift((uint64_t)n42, "u64", gm_srcmi6k1ff8buo5, 148, 22);
    uint64_t r43 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n42);
    bool o44 = (uint64_t)(r43 >> (int)n42) != ((uint64_t)1ULL);
    if (o44) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 148, 22);
    uint64_t t45 = r43;
    uint8_t t46 = ((t40 == t45));
    if (t46) {
        void * t47 = gm_l0;
        void * t48 = gm_l0;
        uint32_t t49 = gm_l1;
        uint32_t t50 = gm_l5;
        int64_t t51 = (int64_t)t50;
        gm_t9qkh0rsooc8d t52;
        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)12ULL));
        gm_t9qkh0rsooc8d t53;
        GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)15ULL));
        uint32_t t54 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t48, t53, t49, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        unsigned __int128 n55 = (unsigned __int128)((uint32_t)14ULL);
        if (n55 >= 64) gm_trap_shift((uint64_t)n55, "i64", gm_srcmi6k1ff8buo5, 148, 87);
        int64_t r56 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n55);
        bool o57 = (int64_t)(r56 >> (int)n55) != ((int64_t)1LL);
        if (o57) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 148, 87);
        int64_t t58 = r56;
        int64_t r59; bool o60 = __builtin_sub_overflow(t58, ((int64_t)1LL), &r59);
        if (o60) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 148, 86);
        int64_t t61 = r59;
        uint32_t t62 = gm_l5;
        unsigned __int128 n63 = (unsigned __int128)t62;
        if (n63 >= 64) gm_trap_shift((uint64_t)n63, "i64", gm_srcmi6k1ff8buo5, 148, 85);
        int64_t r64 = (int64_t)((uint64_t)t61 << (int)n63);
        bool o65 = (int64_t)(r64 >> (int)n63) != t61;
        if (o65) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 148, 85);
        int64_t t66 = r64;
        uint32_t t67 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t47, t52, t54, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t67;
    } else {
        void * t68 = gm_l0;
        void * t69 = gm_l0;
        uint32_t t70 = gm_l1;
        unsigned __int128 n71 = (unsigned __int128)((uint32_t)14ULL);
        if (n71 >= 64) gm_trap_shift((uint64_t)n71, "i64", gm_srcmi6k1ff8buo5, 148, 161);
        int64_t r72 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n71);
        bool o73 = (int64_t)(r72 >> (int)n71) != ((int64_t)1LL);
        if (o73) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 148, 161);
        int64_t t74 = r72;
        int64_t r75; bool o76 = __builtin_sub_overflow(t74, ((int64_t)1LL), &r75);
        if (o76) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 148, 160);
        int64_t t77 = r75;
        gm_t9qkh0rsooc8d t78;
        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)11ULL));
        gm_t9qkh0rsooc8d t79;
        GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)12ULL));
        uint32_t t80 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t69, t79, t70, t77);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t81 = gm_l4;
        if (!((uint64_t)(t81) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcmi6k1ff8buo5, 148, 188);
        int64_t t82 = (int64_t)t81;
        uint32_t t83 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t68, t78, t80, t82);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t83;
    }
    void * t84 = gm_l0;
    void * t85 = gm_l0;
    void * t86 = gm_l0;
    void * t87 = gm_l0;
    void * t88 = gm_l0;
    void * t89 = GM_LD(void *, ((uint8_t *)t88));
    void * t90 = (void *)(((uint8_t *)t89) + 16);
    gm_b16_8 t91;
    GM_ST(void *, (uint8_t *)&t91, (void *)(gm_skdcp7opvjnbt));
    GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(14));
    gm_t9qkh0rsooc8d t92;
    GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)9ULL));
    gm_t9qkh0rsooc8d t93;
    GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)9ULL));
    uint32_t t94 = gm_f_extern_2qrpc5q((void *)NULL, cx, NULL, t90, t91, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t95 = gm_f_sym_addr_mpd3avl((void *)NULL, cx, NULL, t87, t94);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t96 = gm_l3;
    uint32_t t97 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t86, t93, t95, t96);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t98 = gm_f_get_usize_5hmm8k3((void *)NULL, cx, NULL, t85, t97, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t99 = gm_l6;
    uint32_t t100 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t84, t92, t98, t99);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t100;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint32_t gm_f_record_of_6emmadd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_record_of_6emmadd F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* c */
    uint32_t gm_l2; /* word */
    uint32_t gm_l3; /* chunk */
    uint64_t gm_l4; /* size */
    uint32_t gm_l5; /* bits */
    uint32_t gm_l6; /* at */
    GM_STACK_CHECK(&F, 441u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 496));
    uint32_t t5 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t4) & (((unsigned __int128)1 << 64) - 1)), 64);
    gm_l2 = t5;
    void * t6 = gm_l0;
    void * t7 = gm_l0;
    uint32_t t8 = gm_l1;
    uint32_t t9 = gm_l2;
    uint32_t x12 = ((uint32_t)14ULL);
    uint32_t r10 = (uint32_t)(x12 - t9); bool o11 = r10 > x12;
    if (o11) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 145, 51);
    uint32_t t13 = r10;
    int64_t t14 = (int64_t)t13;
    gm_t9qkh0rsooc8d t15;
    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)12ULL));
    gm_t9qkh0rsooc8d t16;
    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)16ULL));
    uint32_t t17 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t7, t16, t8, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t x20 = ((uint32_t)28ULL);
    uint32_t r18 = (uint32_t)(x20 - ((uint32_t)14ULL)); bool o19 = r18 > x20;
    if (o19) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 145, 84);
    uint32_t t21 = r18;
    unsigned __int128 n22 = (unsigned __int128)t21;
    if (n22 >= 64) gm_trap_shift((uint64_t)n22, "i64", gm_srcmi6k1ff8buo5, 145, 78);
    int64_t r23 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n22);
    bool o24 = (int64_t)(r23 >> (int)n22) != ((int64_t)1LL);
    if (o24) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 145, 78);
    int64_t t25 = r23;
    int64_t r26; bool o27 = __builtin_sub_overflow(t25, ((int64_t)1LL), &r26);
    if (o27) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 145, 77);
    int64_t t28 = r26;
    uint32_t t29 = gm_l2;
    unsigned __int128 n30 = (unsigned __int128)t29;
    if (n30 >= 64) gm_trap_shift((uint64_t)n30, "i64", gm_srcmi6k1ff8buo5, 145, 76);
    int64_t r31 = (int64_t)((uint64_t)t28 << (int)n30);
    bool o32 = (int64_t)(r31 >> (int)n30) != t28;
    if (o32) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 145, 76);
    int64_t t33 = r31;
    uint32_t t34 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t6, t15, t17, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t34;
    void * t35 = gm_l0;
    void * t36 = GM_LD(void *, ((uint8_t *)t35));
    uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t36) + 496) + 296));
    gm_l4 = t37;
    uint64_t t38 = gm_l4;
    uint32_t t39 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t38) & (((unsigned __int128)1 << 64) - 1)), 64);
    gm_l5 = t39;
    uint64_t t40 = gm_l4;
    uint32_t t41 = gm_l5;
    unsigned __int128 n42 = (unsigned __int128)t41;
    if (n42 >= 64) gm_trap_shift((uint64_t)n42, "u64", gm_srcmi6k1ff8buo5, 148, 22);
    uint64_t r43 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n42);
    bool o44 = (uint64_t)(r43 >> (int)n42) != ((uint64_t)1ULL);
    if (o44) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 148, 22);
    uint64_t t45 = r43;
    uint8_t t46 = ((t40 == t45));
    if (t46) {
        void * t47 = gm_l0;
        void * t48 = gm_l0;
        uint32_t t49 = gm_l1;
        uint32_t t50 = gm_l5;
        int64_t t51 = (int64_t)t50;
        gm_t9qkh0rsooc8d t52;
        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)12ULL));
        gm_t9qkh0rsooc8d t53;
        GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)15ULL));
        uint32_t t54 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t48, t53, t49, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        unsigned __int128 n55 = (unsigned __int128)((uint32_t)14ULL);
        if (n55 >= 64) gm_trap_shift((uint64_t)n55, "i64", gm_srcmi6k1ff8buo5, 148, 87);
        int64_t r56 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n55);
        bool o57 = (int64_t)(r56 >> (int)n55) != ((int64_t)1LL);
        if (o57) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 148, 87);
        int64_t t58 = r56;
        int64_t r59; bool o60 = __builtin_sub_overflow(t58, ((int64_t)1LL), &r59);
        if (o60) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 148, 86);
        int64_t t61 = r59;
        uint32_t t62 = gm_l5;
        unsigned __int128 n63 = (unsigned __int128)t62;
        if (n63 >= 64) gm_trap_shift((uint64_t)n63, "i64", gm_srcmi6k1ff8buo5, 148, 85);
        int64_t r64 = (int64_t)((uint64_t)t61 << (int)n63);
        bool o65 = (int64_t)(r64 >> (int)n63) != t61;
        if (o65) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 148, 85);
        int64_t t66 = r64;
        uint32_t t67 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t47, t52, t54, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t67;
    } else {
        void * t68 = gm_l0;
        void * t69 = gm_l0;
        uint32_t t70 = gm_l1;
        unsigned __int128 n71 = (unsigned __int128)((uint32_t)14ULL);
        if (n71 >= 64) gm_trap_shift((uint64_t)n71, "i64", gm_srcmi6k1ff8buo5, 148, 161);
        int64_t r72 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n71);
        bool o73 = (int64_t)(r72 >> (int)n71) != ((int64_t)1LL);
        if (o73) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 148, 161);
        int64_t t74 = r72;
        int64_t r75; bool o76 = __builtin_sub_overflow(t74, ((int64_t)1LL), &r75);
        if (o76) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 148, 160);
        int64_t t77 = r75;
        gm_t9qkh0rsooc8d t78;
        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)11ULL));
        gm_t9qkh0rsooc8d t79;
        GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)12ULL));
        uint32_t t80 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t69, t79, t70, t77);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t81 = gm_l4;
        if (!((uint64_t)(t81) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcmi6k1ff8buo5, 148, 188);
        int64_t t82 = (int64_t)t81;
        uint32_t t83 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t68, t78, t80, t82);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t83;
    }
    void * t84 = gm_l0;
    void * t85 = gm_l0;
    void * t86 = gm_l0;
    void * t87 = gm_l0;
    void * t88 = gm_l0;
    void * t89 = GM_LD(void *, ((uint8_t *)t88));
    void * t90 = (void *)(((uint8_t *)t89) + 16);
    gm_b16_8 t91;
    GM_ST(void *, (uint8_t *)&t91, (void *)(gm_skdcp7opvjnbt));
    GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(14));
    gm_t9qkh0rsooc8d t92;
    GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)9ULL));
    gm_t9qkh0rsooc8d t93;
    GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)9ULL));
    uint32_t t94 = gm_f_extern_2qrpc5q_s8bq5vr((void *)NULL, cx, NULL, t90, t91, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t95 = gm_f_sym_addr_mpd3avl_s8bq5vr((void *)NULL, cx, NULL, t87, t94);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t96 = gm_l3;
    uint32_t t97 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t86, t93, t95, t96);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t98 = gm_f_get_usize_5hmm8k3_s8bq5vr((void *)NULL, cx, NULL, t85, t97, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t99 = gm_l6;
    uint32_t t100 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t84, t92, t98, t99);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t100;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint32_t gm_f_record_of_6emmadd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_record_of_6emmadd F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* c */
    uint32_t gm_l2; /* word */
    uint32_t gm_l3; /* chunk */
    uint64_t gm_l4; /* size */
    uint32_t gm_l5; /* bits */
    uint32_t gm_l6; /* at */
    GM_STACK_CHECK(&F, 441u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 496));
    uint32_t t5 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t4) & (((unsigned __int128)1 << 64) - 1)), 64);
    gm_l2 = t5;
    void * t6 = gm_l0;
    void * t7 = gm_l0;
    uint32_t t8 = gm_l1;
    uint32_t t9 = gm_l2;
    uint32_t x12 = ((uint32_t)14ULL);
    uint32_t r10 = (uint32_t)(x12 - t9); bool o11 = r10 > x12;
    if (o11) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 145, 51);
    uint32_t t13 = r10;
    int64_t t14 = (int64_t)t13;
    gm_t9qkh0rsooc8d t15;
    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)12ULL));
    gm_t9qkh0rsooc8d t16;
    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)16ULL));
    uint32_t t17 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t7, t16, t8, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t x20 = ((uint32_t)28ULL);
    uint32_t r18 = (uint32_t)(x20 - ((uint32_t)14ULL)); bool o19 = r18 > x20;
    if (o19) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 145, 84);
    uint32_t t21 = r18;
    unsigned __int128 n22 = (unsigned __int128)t21;
    if (n22 >= 64) gm_trap_shift((uint64_t)n22, "i64", gm_srcmi6k1ff8buo5, 145, 78);
    int64_t r23 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n22);
    bool o24 = (int64_t)(r23 >> (int)n22) != ((int64_t)1LL);
    if (o24) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 145, 78);
    int64_t t25 = r23;
    int64_t r26; bool o27 = __builtin_sub_overflow(t25, ((int64_t)1LL), &r26);
    if (o27) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 145, 77);
    int64_t t28 = r26;
    uint32_t t29 = gm_l2;
    unsigned __int128 n30 = (unsigned __int128)t29;
    if (n30 >= 64) gm_trap_shift((uint64_t)n30, "i64", gm_srcmi6k1ff8buo5, 145, 76);
    int64_t r31 = (int64_t)((uint64_t)t28 << (int)n30);
    bool o32 = (int64_t)(r31 >> (int)n30) != t28;
    if (o32) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 145, 76);
    int64_t t33 = r31;
    uint32_t t34 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t6, t15, t17, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t34;
    void * t35 = gm_l0;
    void * t36 = GM_LD(void *, ((uint8_t *)t35));
    uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t36) + 496) + 296));
    gm_l4 = t37;
    uint64_t t38 = gm_l4;
    uint32_t t39 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t38) & (((unsigned __int128)1 << 64) - 1)), 64);
    gm_l5 = t39;
    uint64_t t40 = gm_l4;
    uint32_t t41 = gm_l5;
    unsigned __int128 n42 = (unsigned __int128)t41;
    if (n42 >= 64) gm_trap_shift((uint64_t)n42, "u64", gm_srcmi6k1ff8buo5, 148, 22);
    uint64_t r43 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n42);
    bool o44 = (uint64_t)(r43 >> (int)n42) != ((uint64_t)1ULL);
    if (o44) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 148, 22);
    uint64_t t45 = r43;
    uint8_t t46 = ((t40 == t45));
    if (t46) {
        void * t47 = gm_l0;
        void * t48 = gm_l0;
        uint32_t t49 = gm_l1;
        uint32_t t50 = gm_l5;
        int64_t t51 = (int64_t)t50;
        gm_t9qkh0rsooc8d t52;
        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)12ULL));
        gm_t9qkh0rsooc8d t53;
        GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)15ULL));
        uint32_t t54 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t48, t53, t49, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        unsigned __int128 n55 = (unsigned __int128)((uint32_t)14ULL);
        if (n55 >= 64) gm_trap_shift((uint64_t)n55, "i64", gm_srcmi6k1ff8buo5, 148, 87);
        int64_t r56 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n55);
        bool o57 = (int64_t)(r56 >> (int)n55) != ((int64_t)1LL);
        if (o57) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 148, 87);
        int64_t t58 = r56;
        int64_t r59; bool o60 = __builtin_sub_overflow(t58, ((int64_t)1LL), &r59);
        if (o60) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 148, 86);
        int64_t t61 = r59;
        uint32_t t62 = gm_l5;
        unsigned __int128 n63 = (unsigned __int128)t62;
        if (n63 >= 64) gm_trap_shift((uint64_t)n63, "i64", gm_srcmi6k1ff8buo5, 148, 85);
        int64_t r64 = (int64_t)((uint64_t)t61 << (int)n63);
        bool o65 = (int64_t)(r64 >> (int)n63) != t61;
        if (o65) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 148, 85);
        int64_t t66 = r64;
        uint32_t t67 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t47, t52, t54, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t67;
    } else {
        void * t68 = gm_l0;
        void * t69 = gm_l0;
        uint32_t t70 = gm_l1;
        unsigned __int128 n71 = (unsigned __int128)((uint32_t)14ULL);
        if (n71 >= 64) gm_trap_shift((uint64_t)n71, "i64", gm_srcmi6k1ff8buo5, 148, 161);
        int64_t r72 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n71);
        bool o73 = (int64_t)(r72 >> (int)n71) != ((int64_t)1LL);
        if (o73) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 148, 161);
        int64_t t74 = r72;
        int64_t r75; bool o76 = __builtin_sub_overflow(t74, ((int64_t)1LL), &r75);
        if (o76) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 148, 160);
        int64_t t77 = r75;
        gm_t9qkh0rsooc8d t78;
        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)11ULL));
        gm_t9qkh0rsooc8d t79;
        GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)12ULL));
        uint32_t t80 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t69, t79, t70, t77);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t81 = gm_l4;
        if (!((uint64_t)(t81) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcmi6k1ff8buo5, 148, 188);
        int64_t t82 = (int64_t)t81;
        uint32_t t83 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t68, t78, t80, t82);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t83;
    }
    void * t84 = gm_l0;
    void * t85 = gm_l0;
    void * t86 = gm_l0;
    void * t87 = gm_l0;
    void * t88 = gm_l0;
    void * t89 = GM_LD(void *, ((uint8_t *)t88));
    void * t90 = (void *)(((uint8_t *)t89) + 16);
    gm_b16_8 t91;
    GM_ST(void *, (uint8_t *)&t91, (void *)(gm_skdcp7opvjnbt));
    GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(14));
    gm_t9qkh0rsooc8d t92;
    GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)9ULL));
    gm_t9qkh0rsooc8d t93;
    GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)9ULL));
    uint32_t t94 = gm_f_extern_2qrpc5q_sso7d0d((void *)NULL, cx, NULL, t90, t91, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t95 = gm_f_sym_addr_mpd3avl_sso7d0d((void *)NULL, cx, NULL, t87, t94);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t96 = gm_l3;
    uint32_t t97 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t86, t93, t95, t96);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t98 = gm_f_get_usize_5hmm8k3_sso7d0d((void *)NULL, cx, NULL, t85, t97, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t99 = gm_l6;
    uint32_t t100 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t84, t92, t98, t99);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t100;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_set_spot_vqjjkja(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_set_spot_vqjjkja F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    gm_tgd79ackp4o1m gm_l2; /* s */
    GM_STACK_CHECK(&F, 165u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_tuae49dkifkg0 gm_l4;
    {
        void * t8 = gm_l0;
        uint32_t t9 = gm_l1;
        gm_f_side_of_jvc0u51((void *)&gm_l4, t8, t9);
    }
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)2ULL));
            if (!t11) {
                goto gm_lb2;
            }
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 121, 8);
    }
gm_lb1:;
    uint8_t t12 = gm_l3;
    if (t12) {
        uint32_t t13 = gm_l1;
        F.ret = t13;
        goto gm_fret;
    }
    {
        for (;;) {
            void * t14 = gm_l0;
            uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t14) + 472) + 8));
            uint32_t t16 = gm_l1;
            uint64_t t17 = (uint64_t)t16;
            uint8_t t18 = (t15 <= t17);
            if (!t18) {
                goto gm_lb4;
            }
            {
                void * t19 = gm_l0;
                void * t20 = (void *)(((uint8_t *)t19) + 472);
                gm_b0_1 t21 = gm_f_push_bukvb3e((void *)NULL, cx, NULL, t20, &(*(gm_tgd79ackp4o1m *)((uint8_t *)gm_kfire8m185v)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb6:;
        }
    }
gm_lb4:;
    {
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 472));
        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 472) + 8));
        uint32_t t25 = gm_l1;
        if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srcmi6k1ff8buo5, 123, 5);
        memmove((((uint8_t *)t23) + (uintptr_t)t25 * 24), ((uint8_t *)a2), 24);
    }
    uint32_t t26 = gm_l1;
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
inline __attribute__((aligned(4))) uint32_t gm_f_set_spot_vqjjkja_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_set_spot_vqjjkja F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    gm_tgd79ackp4o1m gm_l2; /* s */
    GM_STACK_CHECK(&F, 165u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_tuae49dkifkg0 gm_l4;
    {
        void * t8 = gm_l0;
        uint32_t t9 = gm_l1;
        gm_f_side_of_jvc0u51((void *)&gm_l4, t8, t9);
    }
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)2ULL));
            if (!t11) {
                goto gm_lb2;
            }
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 121, 8);
    }
gm_lb1:;
    uint8_t t12 = gm_l3;
    if (t12) {
        uint32_t t13 = gm_l1;
        F.ret = t13;
        goto gm_fret;
    }
    {
        for (;;) {
            void * t14 = gm_l0;
            uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t14) + 472) + 8));
            uint32_t t16 = gm_l1;
            uint64_t t17 = (uint64_t)t16;
            uint8_t t18 = (t15 <= t17);
            if (!t18) {
                goto gm_lb4;
            }
            {
                void * t19 = gm_l0;
                void * t20 = (void *)(((uint8_t *)t19) + 472);
                gm_b0_1 t21 = gm_f_push_bukvb3e_s8bq5vr((void *)NULL, cx, NULL, t20, &(*(gm_tgd79ackp4o1m *)((uint8_t *)gm_kfire8m185v)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb6:;
        }
    }
gm_lb4:;
    {
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 472));
        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 472) + 8));
        uint32_t t25 = gm_l1;
        if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srcmi6k1ff8buo5, 123, 5);
        memmove((((uint8_t *)t23) + (uintptr_t)t25 * 24), ((uint8_t *)a2), 24);
    }
    uint32_t t26 = gm_l1;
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
inline __attribute__((aligned(4))) uint32_t gm_f_set_spot_vqjjkja_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_set_spot_vqjjkja F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    gm_tgd79ackp4o1m gm_l2; /* s */
    GM_STACK_CHECK(&F, 165u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_tuae49dkifkg0 gm_l4;
    {
        void * t8 = gm_l0;
        uint32_t t9 = gm_l1;
        gm_f_side_of_jvc0u51((void *)&gm_l4, t8, t9);
    }
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)2ULL));
            if (!t11) {
                goto gm_lb2;
            }
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 121, 8);
    }
gm_lb1:;
    uint8_t t12 = gm_l3;
    if (t12) {
        uint32_t t13 = gm_l1;
        F.ret = t13;
        goto gm_fret;
    }
    {
        for (;;) {
            void * t14 = gm_l0;
            uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t14) + 472) + 8));
            uint32_t t16 = gm_l1;
            uint64_t t17 = (uint64_t)t16;
            uint8_t t18 = (t15 <= t17);
            if (!t18) {
                goto gm_lb4;
            }
            {
                void * t19 = gm_l0;
                void * t20 = (void *)(((uint8_t *)t19) + 472);
                gm_b0_1 t21 = gm_f_push_bukvb3e_sso7d0d((void *)NULL, cx, NULL, t20, &(*(gm_tgd79ackp4o1m *)((uint8_t *)gm_kfire8m185v)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb6:;
        }
    }
gm_lb4:;
    {
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 472));
        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 472) + 8));
        uint32_t t25 = gm_l1;
        if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srcmi6k1ff8buo5, 123, 5);
        memmove((((uint8_t *)t23) + (uintptr_t)t25 * 24), ((uint8_t *)a2), 24);
    }
    uint32_t t26 = gm_l1;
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
extern __attribute__((aligned(4))) uint32_t gm_f_shadow_s5t16ca(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
extern __attribute__((aligned(4))) uint32_t gm_f_shadow_s5t16ca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
extern __attribute__((aligned(4))) uint32_t gm_f_shadow_s5t16ca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
extern __attribute__((aligned(4))) void gm_f_spot_of_bu22tqf(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_cs2ol0jh1r0gjb gm_f_spot_of_bu22tqf_c(void * a0, uint32_t a1) { gm_tgd79ackp4o1m gm_r; gm_f_spot_of_bu22tqf(&gm_r, a0, a1); return GM_CONV(gm_cs2ol0jh1r0gjb, gm_r); }
__attribute__((aligned(4))) gm_b0_1 gm_f_usual_e0bna1d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_usual_e0bna1d F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* c */
    uint32_t gm_l2; /* rec */
    uint32_t gm_l3; /* odd */
    int64_t gm_l4; /* gen */
    uint8_t gm_l5; /* threads */
    uint32_t gm_l6; /* t */
    uint32_t gm_l7; /* fine */
    uint32_t gm_l8; /* me */
    GM_STACK_CHECK(&F, 471u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    int64_t gm_l9;
    unsigned __int128 n2 = (unsigned __int128)((uint32_t)28ULL);
    if (n2 >= 64) gm_trap_shift((uint64_t)n2, "i64", gm_srcmi6k1ff8buo5, 154, 18);
    int64_t r3 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n2);
    bool o4 = (int64_t)(r3 >> (int)n2) != ((int64_t)1LL);
    if (o4) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 154, 18);
    int64_t t5 = r3;
    if (t5 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 154, 16);
    int64_t t6 = (int64_t)((uint64_t)0 - (uint64_t)t5);
    gm_l4 = t6;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    gm_t9qkh0rsooc8d t9 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t8) + 432));
    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&t9) + 0));
    uint8_t t11 = (uint8_t)(!(t10 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t12;
    GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)2ULL));
    gm_l5 = t11;
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    uint32_t t16 = gm_l2;
    gm_t9qkh0rsooc8d t17;
    GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)12ULL));
    gm_t9qkh0rsooc8d t18;
    GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)14ULL));
    gm_t9qkh0rsooc8d t19;
    GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)7ULL));
    uint32_t t20 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t15, t19, t16, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t21 = gm_l0;
    uint32_t t22 = gm_l1;
    int64_t t23 = gm_l4;
    gm_t9qkh0rsooc8d t24;
    GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)12ULL));
    uint32_t t25 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t21, t24, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t26 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t14, t18, t20, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    int64_t t27 = gm_l4;
    uint8_t t28 = gm_l5;
    if (t28) {
        gm_l9 = ((int64_t)80LL);
    } else {
        gm_l9 = ((int64_t)0LL);
    }
    int64_t t29 = gm_l9;
    int64_t t30 = (int64_t)(t27 | t29);
    int64_t t31 = (int64_t)(t30 | ((int64_t)6528LL));
    uint32_t t32 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t13, t17, t26, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t32;
    uint8_t t33 = gm_l5;
    uint8_t t34 = (uint8_t)!t33;
    if (t34) {
        void * t35 = gm_l0;
        uint32_t t36 = gm_l6;
        uint32_t t37 = gm_l3;
        gm_b0_1 t38 = gm_f_when_true_i5i48vj((void *)NULL, cx, NULL, t35, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t39 = gm_l0;
    uint32_t t40 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t40;
    void * t41 = gm_l0;
    uint32_t t42 = gm_l6;
    uint32_t t43 = gm_l7;
    gm_b0_1 t44 = gm_f_when_false_b3lgoa0((void *)NULL, cx, NULL, t41, t42, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t45 = gm_l0;
    void * t46 = gm_l0;
    uint32_t t47 = gm_l6;
    int64_t t48 = gm_l4;
    int64_t t49 = (int64_t)(t48 | ((int64_t)6528LL));
    gm_t9qkh0rsooc8d t50;
    GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)12ULL));
    uint32_t t51 = gm_f_op_imm_6gjhs1o((void *)NULL, cx, NULL, t46, t50, t47, t49);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t52 = gm_l3;
    gm_b0_1 t53 = gm_f_when_true_i5i48vj((void *)NULL, cx, NULL, t45, t51, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t54 = gm_l0;
    gm_t9qkh0rsooc8d t55 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
    gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t57 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    void * t58 = gm_l0;
    void * t59 = GM_LD(void *, ((uint8_t *)t58));
    void * t60 = (void *)(((uint8_t *)t59) + 16);
    gm_b16_8 t61;
    GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sgh2mqgpmv8vm));
    GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(10));
    gm_t9qkh0rsooc8d t62;
    GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)5ULL));
    uint32_t t63 = gm_f_extern_2qrpc5q((void *)NULL, cx, NULL, t60, t61, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tv02ib90236ti t64;
    GM_ST(uint8_t, (uint8_t *)&t64 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t64 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t64 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 0), t62);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 1), t55);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 2), t56);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 3), t57);
    GM_ST(uint8_t, ((uint8_t *)&t64 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t64 + 8), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t64 + 12), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t64 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t64 + 20), t63);
    GM_ST(uint32_t, ((uint8_t *)&t64 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t64 + 32), ((int64_t)0LL));
    uint32_t t65 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t54, &t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t65;
    void * t66 = gm_l0;
    void * t67 = gm_l0;
    void * t68 = gm_l0;
    uint32_t t69 = gm_l2;
    void * t70 = gm_l0;
    void * t71 = GM_LD(void *, ((uint8_t *)t70));
    uint64_t t72 = GM_LD(uint64_t, ((((uint8_t *)t71) + 496) + 328));
    gm_t9qkh0rsooc8d t73;
    GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)1ULL));
    gm_t9qkh0rsooc8d t74;
    GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)7ULL));
    uint32_t t75 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t68, t74, t69, t72);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t76 = gm_l8;
    uint32_t t77 = gm_f_cmp_5c1pdns((void *)NULL, cx, NULL, t67, t73, t75, t76);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t78 = gm_l3;
    gm_b0_1 t79 = gm_f_when_true_i5i48vj((void *)NULL, cx, NULL, t66, t77, t78);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t80 = gm_l0;
    uint32_t t81 = gm_l7;
    gm_b0_1 t82 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t80, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t83 = gm_l0;
    uint32_t t84 = gm_l7;
    gm_b0_1 t85 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t83, t84);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_usual_e0bna1d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_usual_e0bna1d F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* c */
    uint32_t gm_l2; /* rec */
    uint32_t gm_l3; /* odd */
    int64_t gm_l4; /* gen */
    uint8_t gm_l5; /* threads */
    uint32_t gm_l6; /* t */
    uint32_t gm_l7; /* fine */
    uint32_t gm_l8; /* me */
    GM_STACK_CHECK(&F, 471u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    int64_t gm_l9;
    unsigned __int128 n2 = (unsigned __int128)((uint32_t)28ULL);
    if (n2 >= 64) gm_trap_shift((uint64_t)n2, "i64", gm_srcmi6k1ff8buo5, 154, 18);
    int64_t r3 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n2);
    bool o4 = (int64_t)(r3 >> (int)n2) != ((int64_t)1LL);
    if (o4) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 154, 18);
    int64_t t5 = r3;
    if (t5 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 154, 16);
    int64_t t6 = (int64_t)((uint64_t)0 - (uint64_t)t5);
    gm_l4 = t6;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    gm_t9qkh0rsooc8d t9 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t8) + 432));
    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&t9) + 0));
    uint8_t t11 = (uint8_t)(!(t10 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t12;
    GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)2ULL));
    gm_l5 = t11;
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    uint32_t t16 = gm_l2;
    gm_t9qkh0rsooc8d t17;
    GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)12ULL));
    gm_t9qkh0rsooc8d t18;
    GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)14ULL));
    gm_t9qkh0rsooc8d t19;
    GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)7ULL));
    uint32_t t20 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t15, t19, t16, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t21 = gm_l0;
    uint32_t t22 = gm_l1;
    int64_t t23 = gm_l4;
    gm_t9qkh0rsooc8d t24;
    GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)12ULL));
    uint32_t t25 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t21, t24, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t26 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t14, t18, t20, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    int64_t t27 = gm_l4;
    uint8_t t28 = gm_l5;
    if (t28) {
        gm_l9 = ((int64_t)80LL);
    } else {
        gm_l9 = ((int64_t)0LL);
    }
    int64_t t29 = gm_l9;
    int64_t t30 = (int64_t)(t27 | t29);
    int64_t t31 = (int64_t)(t30 | ((int64_t)6528LL));
    uint32_t t32 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t13, t17, t26, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t32;
    uint8_t t33 = gm_l5;
    uint8_t t34 = (uint8_t)!t33;
    if (t34) {
        void * t35 = gm_l0;
        uint32_t t36 = gm_l6;
        uint32_t t37 = gm_l3;
        gm_b0_1 t38 = gm_f_when_true_i5i48vj_s8bq5vr((void *)NULL, cx, NULL, t35, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t39 = gm_l0;
    uint32_t t40 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t40;
    void * t41 = gm_l0;
    uint32_t t42 = gm_l6;
    uint32_t t43 = gm_l7;
    gm_b0_1 t44 = gm_f_when_false_b3lgoa0_s8bq5vr((void *)NULL, cx, NULL, t41, t42, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t45 = gm_l0;
    void * t46 = gm_l0;
    uint32_t t47 = gm_l6;
    int64_t t48 = gm_l4;
    int64_t t49 = (int64_t)(t48 | ((int64_t)6528LL));
    gm_t9qkh0rsooc8d t50;
    GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)12ULL));
    uint32_t t51 = gm_f_op_imm_6gjhs1o_s8bq5vr((void *)NULL, cx, NULL, t46, t50, t47, t49);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t52 = gm_l3;
    gm_b0_1 t53 = gm_f_when_true_i5i48vj_s8bq5vr((void *)NULL, cx, NULL, t45, t51, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t54 = gm_l0;
    gm_t9qkh0rsooc8d t55 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
    gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t57 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    void * t58 = gm_l0;
    void * t59 = GM_LD(void *, ((uint8_t *)t58));
    void * t60 = (void *)(((uint8_t *)t59) + 16);
    gm_b16_8 t61;
    GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sgh2mqgpmv8vm));
    GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(10));
    gm_t9qkh0rsooc8d t62;
    GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)5ULL));
    uint32_t t63 = gm_f_extern_2qrpc5q_s8bq5vr((void *)NULL, cx, NULL, t60, t61, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tv02ib90236ti t64;
    GM_ST(uint8_t, (uint8_t *)&t64 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t64 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t64 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 0), t62);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 1), t55);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 2), t56);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 3), t57);
    GM_ST(uint8_t, ((uint8_t *)&t64 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t64 + 8), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t64 + 12), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t64 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t64 + 20), t63);
    GM_ST(uint32_t, ((uint8_t *)&t64 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t64 + 32), ((int64_t)0LL));
    uint32_t t65 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t54, &t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t65;
    void * t66 = gm_l0;
    void * t67 = gm_l0;
    void * t68 = gm_l0;
    uint32_t t69 = gm_l2;
    void * t70 = gm_l0;
    void * t71 = GM_LD(void *, ((uint8_t *)t70));
    uint64_t t72 = GM_LD(uint64_t, ((((uint8_t *)t71) + 496) + 328));
    gm_t9qkh0rsooc8d t73;
    GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)1ULL));
    gm_t9qkh0rsooc8d t74;
    GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)7ULL));
    uint32_t t75 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t68, t74, t69, t72);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t76 = gm_l8;
    uint32_t t77 = gm_f_cmp_5c1pdns_s8bq5vr((void *)NULL, cx, NULL, t67, t73, t75, t76);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t78 = gm_l3;
    gm_b0_1 t79 = gm_f_when_true_i5i48vj_s8bq5vr((void *)NULL, cx, NULL, t66, t77, t78);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t80 = gm_l0;
    uint32_t t81 = gm_l7;
    gm_b0_1 t82 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t80, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t83 = gm_l0;
    uint32_t t84 = gm_l7;
    gm_b0_1 t85 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t83, t84);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_usual_e0bna1d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_usual_e0bna1d F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* c */
    uint32_t gm_l2; /* rec */
    uint32_t gm_l3; /* odd */
    int64_t gm_l4; /* gen */
    uint8_t gm_l5; /* threads */
    uint32_t gm_l6; /* t */
    uint32_t gm_l7; /* fine */
    uint32_t gm_l8; /* me */
    GM_STACK_CHECK(&F, 471u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    int64_t gm_l9;
    unsigned __int128 n2 = (unsigned __int128)((uint32_t)28ULL);
    if (n2 >= 64) gm_trap_shift((uint64_t)n2, "i64", gm_srcmi6k1ff8buo5, 154, 18);
    int64_t r3 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n2);
    bool o4 = (int64_t)(r3 >> (int)n2) != ((int64_t)1LL);
    if (o4) gm_trap("integer overflow in `<<`", gm_srcmi6k1ff8buo5, 154, 18);
    int64_t t5 = r3;
    if (t5 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 154, 16);
    int64_t t6 = (int64_t)((uint64_t)0 - (uint64_t)t5);
    gm_l4 = t6;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    gm_t9qkh0rsooc8d t9 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t8) + 432));
    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&t9) + 0));
    uint8_t t11 = (uint8_t)(!(t10 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t12;
    GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)2ULL));
    gm_l5 = t11;
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    uint32_t t16 = gm_l2;
    gm_t9qkh0rsooc8d t17;
    GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)12ULL));
    gm_t9qkh0rsooc8d t18;
    GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)14ULL));
    gm_t9qkh0rsooc8d t19;
    GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)7ULL));
    uint32_t t20 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t15, t19, t16, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t21 = gm_l0;
    uint32_t t22 = gm_l1;
    int64_t t23 = gm_l4;
    gm_t9qkh0rsooc8d t24;
    GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)12ULL));
    uint32_t t25 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t21, t24, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t26 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t14, t18, t20, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    int64_t t27 = gm_l4;
    uint8_t t28 = gm_l5;
    if (t28) {
        gm_l9 = ((int64_t)80LL);
    } else {
        gm_l9 = ((int64_t)0LL);
    }
    int64_t t29 = gm_l9;
    int64_t t30 = (int64_t)(t27 | t29);
    int64_t t31 = (int64_t)(t30 | ((int64_t)6528LL));
    uint32_t t32 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t13, t17, t26, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t32;
    uint8_t t33 = gm_l5;
    uint8_t t34 = (uint8_t)!t33;
    if (t34) {
        void * t35 = gm_l0;
        uint32_t t36 = gm_l6;
        uint32_t t37 = gm_l3;
        gm_b0_1 t38 = gm_f_when_true_i5i48vj_sso7d0d((void *)NULL, cx, NULL, t35, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t39 = gm_l0;
    uint32_t t40 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t40;
    void * t41 = gm_l0;
    uint32_t t42 = gm_l6;
    uint32_t t43 = gm_l7;
    gm_b0_1 t44 = gm_f_when_false_b3lgoa0_sso7d0d((void *)NULL, cx, NULL, t41, t42, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t45 = gm_l0;
    void * t46 = gm_l0;
    uint32_t t47 = gm_l6;
    int64_t t48 = gm_l4;
    int64_t t49 = (int64_t)(t48 | ((int64_t)6528LL));
    gm_t9qkh0rsooc8d t50;
    GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)12ULL));
    uint32_t t51 = gm_f_op_imm_6gjhs1o_sso7d0d((void *)NULL, cx, NULL, t46, t50, t47, t49);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t52 = gm_l3;
    gm_b0_1 t53 = gm_f_when_true_i5i48vj_sso7d0d((void *)NULL, cx, NULL, t45, t51, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t54 = gm_l0;
    gm_t9qkh0rsooc8d t55 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
    gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
    gm_t9qkh0rsooc8d t57 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
    void * t58 = gm_l0;
    void * t59 = GM_LD(void *, ((uint8_t *)t58));
    void * t60 = (void *)(((uint8_t *)t59) + 16);
    gm_b16_8 t61;
    GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sgh2mqgpmv8vm));
    GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(10));
    gm_t9qkh0rsooc8d t62;
    GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)5ULL));
    uint32_t t63 = gm_f_extern_2qrpc5q_sso7d0d((void *)NULL, cx, NULL, t60, t61, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tv02ib90236ti t64;
    GM_ST(uint8_t, (uint8_t *)&t64 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t64 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t64 + 28, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 0), t62);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 1), t55);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 2), t56);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 3), t57);
    GM_ST(uint8_t, ((uint8_t *)&t64 + 4), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t64 + 8), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t64 + 12), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t64 + 16), ((uint32_t)4294967295ULL));
    GM_ST(uint32_t, ((uint8_t *)&t64 + 20), t63);
    GM_ST(uint32_t, ((uint8_t *)&t64 + 24), ((uint32_t)0ULL));
    GM_ST(int64_t, ((uint8_t *)&t64 + 32), ((int64_t)0LL));
    uint32_t t65 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t54, &t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t65;
    void * t66 = gm_l0;
    void * t67 = gm_l0;
    void * t68 = gm_l0;
    uint32_t t69 = gm_l2;
    void * t70 = gm_l0;
    void * t71 = GM_LD(void *, ((uint8_t *)t70));
    uint64_t t72 = GM_LD(uint64_t, ((((uint8_t *)t71) + 496) + 328));
    gm_t9qkh0rsooc8d t73;
    GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)1ULL));
    gm_t9qkh0rsooc8d t74;
    GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)7ULL));
    uint32_t t75 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t68, t74, t69, t72);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t76 = gm_l8;
    uint32_t t77 = gm_f_cmp_5c1pdns_sso7d0d((void *)NULL, cx, NULL, t67, t73, t75, t76);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t78 = gm_l3;
    gm_b0_1 t79 = gm_f_when_true_i5i48vj_sso7d0d((void *)NULL, cx, NULL, t66, t77, t78);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t80 = gm_l0;
    uint32_t t81 = gm_l7;
    gm_b0_1 t82 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t80, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t83 = gm_l0;
    uint32_t t84 = gm_l7;
    gm_b0_1 t85 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t83, t84);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_view_of_a078il8(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_view_of_a078il8 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* c */
    void * gm_l2; /* v */
    uint64_t gm_l3; /* k */
    uint64_t gm_l4; /* at */
    GM_STACK_CHECK(&F, 386u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l5;
    uint8_t gm_l6;
    void * t4 = gm_l0;
    uint8_t t5 = (uint8_t)(GM_LD(void *, (((uint8_t *)t4) + 576)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)t4) + 576));
        gm_l2 = t6;
    } else {
        gm_t9805qtonbsag t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    uint32_t t9 = gm_l1;
    uint64_t t10 = gm_f_cap_key_qnjfna4(t8, t9, ((uint32_t)0ULL));
    gm_l3 = t10;
    {
        {
            void * t11 = gm_l2;
            gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)t11) + 16));
            gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
            uint64_t t14 = gm_l3;
            gm_tf5srh4mp4b3i t15 = gm_f_index_of_otljluv(t13, t14);
            gm_l5 = t15;
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
            if (!t16) {
                goto gm_lb2;
            }
            uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
            gm_l4 = t17;
            void * t18 = gm_l2;
            void * t19 = GM_LD(void *, (((uint8_t *)t18) + 56));
            uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t18) + 56) + 8));
            uint64_t t21 = gm_l4;
            if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srcmi6k1ff8buo5, 100, 48);
            uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)t19) + (uintptr_t)t21 * 4));
            gm_t9805qtonbsag t23;
            GM_ST(uint8_t, (uint8_t *)&t23 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t23 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t23), t22);
            ((uint8_t *)&t23)[4] = 1;
            F.ret = t23;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t24 = gm_l2;
    uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t24) + 16) + 8));
    uint8_t t26 = (t25 >= ((uint64_t)8ULL));
    if (t26) {
        gm_l6 = ((uint8_t)1);
    } else {
        void * t27 = gm_l0;
        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 588));
        gm_l6 = t28;
    }
    uint8_t t29 = gm_l6;
    if (t29) {
        gm_t9805qtonbsag t30;
        memset(&t30, 0, sizeof t30);
        F.ret = t30;
        goto gm_fret;
    }
    void * t31 = gm_l2;
    void * t32 = (void *)(((uint8_t *)t31) + 16);
    uint64_t t33 = gm_l3;
    gm_b0_1 t34 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t32, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t35 = gm_l2;
    void * t36 = (void *)(((uint8_t *)t35) + 56);
    void * t37 = gm_l0;
    void * t38 = (void *)(((uint8_t *)t37) + 8);
    uint32_t t39 = gm_f_new_slot_0agjbb3((void *)NULL, cx, NULL, t38, ((uint64_t)40ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t40 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t36, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t41 = gm_l2;
    void * t42 = GM_LD(void *, (((uint8_t *)t41) + 56));
    uint64_t t43 = GM_LD(uint64_t, ((((uint8_t *)t41) + 56) + 8));
    void * t44 = gm_l2;
    uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t44) + 56) + 8));
    uint64_t x48 = t45;
    uint64_t r46 = (uint64_t)(x48 - ((uint64_t)1ULL)); bool o47 = r46 > x48;
    if (o47) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 104, 13);
    uint64_t t49 = r46;
    if ((uintptr_t)t49 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t49, t43, gm_srcmi6k1ff8buo5, 104, 5);
    uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)t42) + (uintptr_t)t49 * 4));
    gm_t9805qtonbsag t51;
    GM_ST(uint8_t, (uint8_t *)&t51 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t51 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t51), t50);
    ((uint8_t *)&t51)[4] = 1;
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_view_of_a078il8_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_view_of_a078il8 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* c */
    void * gm_l2; /* v */
    uint64_t gm_l3; /* k */
    uint64_t gm_l4; /* at */
    GM_STACK_CHECK(&F, 386u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l5;
    uint8_t gm_l6;
    void * t4 = gm_l0;
    uint8_t t5 = (uint8_t)(GM_LD(void *, (((uint8_t *)t4) + 576)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)t4) + 576));
        gm_l2 = t6;
    } else {
        gm_t9805qtonbsag t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    uint32_t t9 = gm_l1;
    uint64_t t10 = gm_f_cap_key_qnjfna4(t8, t9, ((uint32_t)0ULL));
    gm_l3 = t10;
    {
        {
            void * t11 = gm_l2;
            gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)t11) + 16));
            gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
            uint64_t t14 = gm_l3;
            gm_tf5srh4mp4b3i t15 = gm_f_index_of_otljluv(t13, t14);
            gm_l5 = t15;
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
            if (!t16) {
                goto gm_lb2;
            }
            uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
            gm_l4 = t17;
            void * t18 = gm_l2;
            void * t19 = GM_LD(void *, (((uint8_t *)t18) + 56));
            uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t18) + 56) + 8));
            uint64_t t21 = gm_l4;
            if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srcmi6k1ff8buo5, 100, 48);
            uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)t19) + (uintptr_t)t21 * 4));
            gm_t9805qtonbsag t23;
            GM_ST(uint8_t, (uint8_t *)&t23 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t23 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t23), t22);
            ((uint8_t *)&t23)[4] = 1;
            F.ret = t23;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t24 = gm_l2;
    uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t24) + 16) + 8));
    uint8_t t26 = (t25 >= ((uint64_t)8ULL));
    if (t26) {
        gm_l6 = ((uint8_t)1);
    } else {
        void * t27 = gm_l0;
        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 588));
        gm_l6 = t28;
    }
    uint8_t t29 = gm_l6;
    if (t29) {
        gm_t9805qtonbsag t30;
        memset(&t30, 0, sizeof t30);
        F.ret = t30;
        goto gm_fret;
    }
    void * t31 = gm_l2;
    void * t32 = (void *)(((uint8_t *)t31) + 16);
    uint64_t t33 = gm_l3;
    gm_b0_1 t34 = gm_f_push_7o6oubd_s8bq5vr((void *)NULL, cx, NULL, t32, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t35 = gm_l2;
    void * t36 = (void *)(((uint8_t *)t35) + 56);
    void * t37 = gm_l0;
    void * t38 = (void *)(((uint8_t *)t37) + 8);
    uint32_t t39 = gm_f_new_slot_0agjbb3_s8bq5vr((void *)NULL, cx, NULL, t38, ((uint64_t)40ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t40 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t36, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t41 = gm_l2;
    void * t42 = GM_LD(void *, (((uint8_t *)t41) + 56));
    uint64_t t43 = GM_LD(uint64_t, ((((uint8_t *)t41) + 56) + 8));
    void * t44 = gm_l2;
    uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t44) + 56) + 8));
    uint64_t x48 = t45;
    uint64_t r46 = (uint64_t)(x48 - ((uint64_t)1ULL)); bool o47 = r46 > x48;
    if (o47) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 104, 13);
    uint64_t t49 = r46;
    if ((uintptr_t)t49 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t49, t43, gm_srcmi6k1ff8buo5, 104, 5);
    uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)t42) + (uintptr_t)t49 * 4));
    gm_t9805qtonbsag t51;
    GM_ST(uint8_t, (uint8_t *)&t51 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t51 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t51), t50);
    ((uint8_t *)&t51)[4] = 1;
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_view_of_a078il8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_view_of_a078il8 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* c */
    void * gm_l2; /* v */
    uint64_t gm_l3; /* k */
    uint64_t gm_l4; /* at */
    GM_STACK_CHECK(&F, 386u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l5;
    uint8_t gm_l6;
    void * t4 = gm_l0;
    uint8_t t5 = (uint8_t)(GM_LD(void *, (((uint8_t *)t4) + 576)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)t4) + 576));
        gm_l2 = t6;
    } else {
        gm_t9805qtonbsag t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    uint32_t t9 = gm_l1;
    uint64_t t10 = gm_f_cap_key_qnjfna4(t8, t9, ((uint32_t)0ULL));
    gm_l3 = t10;
    {
        {
            void * t11 = gm_l2;
            gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)t11) + 16));
            gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
            uint64_t t14 = gm_l3;
            gm_tf5srh4mp4b3i t15 = gm_f_index_of_otljluv(t13, t14);
            gm_l5 = t15;
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
            if (!t16) {
                goto gm_lb2;
            }
            uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
            gm_l4 = t17;
            void * t18 = gm_l2;
            void * t19 = GM_LD(void *, (((uint8_t *)t18) + 56));
            uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t18) + 56) + 8));
            uint64_t t21 = gm_l4;
            if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srcmi6k1ff8buo5, 100, 48);
            uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)t19) + (uintptr_t)t21 * 4));
            gm_t9805qtonbsag t23;
            GM_ST(uint8_t, (uint8_t *)&t23 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t23 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t23), t22);
            ((uint8_t *)&t23)[4] = 1;
            F.ret = t23;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t24 = gm_l2;
    uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t24) + 16) + 8));
    uint8_t t26 = (t25 >= ((uint64_t)8ULL));
    if (t26) {
        gm_l6 = ((uint8_t)1);
    } else {
        void * t27 = gm_l0;
        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 588));
        gm_l6 = t28;
    }
    uint8_t t29 = gm_l6;
    if (t29) {
        gm_t9805qtonbsag t30;
        memset(&t30, 0, sizeof t30);
        F.ret = t30;
        goto gm_fret;
    }
    void * t31 = gm_l2;
    void * t32 = (void *)(((uint8_t *)t31) + 16);
    uint64_t t33 = gm_l3;
    gm_b0_1 t34 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t32, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t35 = gm_l2;
    void * t36 = (void *)(((uint8_t *)t35) + 56);
    void * t37 = gm_l0;
    void * t38 = (void *)(((uint8_t *)t37) + 8);
    uint32_t t39 = gm_f_new_slot_0agjbb3_sso7d0d((void *)NULL, cx, NULL, t38, ((uint64_t)40ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t40 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t36, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t41 = gm_l2;
    void * t42 = GM_LD(void *, (((uint8_t *)t41) + 56));
    uint64_t t43 = GM_LD(uint64_t, ((((uint8_t *)t41) + 56) + 8));
    void * t44 = gm_l2;
    uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t44) + 56) + 8));
    uint64_t x48 = t45;
    uint64_t r46 = (uint64_t)(x48 - ((uint64_t)1ULL)); bool o47 = r46 > x48;
    if (o47) gm_trap("integer overflow in `-`", gm_srcmi6k1ff8buo5, 104, 13);
    uint64_t t49 = r46;
    if ((uintptr_t)t49 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t49, t43, gm_srcmi6k1ff8buo5, 104, 5);
    uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)t42) + (uintptr_t)t49 * 4));
    gm_t9805qtonbsag t51;
    GM_ST(uint8_t, (uint8_t *)&t51 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t51 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t51), t50);
    ((uint8_t *)&t51)[4] = 1;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_views_begin_0sjie6k(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_views_begin_0sjie6k F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 256u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 584));
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
        uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
        void * t8 = gm_l0;
        uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
        if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcmi6k1ff8buo5, 58, 43);
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t6) + (uintptr_t)t9 * 88) + 8));
        gm_trqfvmjtt4sij t11;
        gm_f_list_kl0t9m0((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t12;
        gm_f_list_go2qg0b((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttqer3atnsm61 t13;
        GM_ST(uint32_t, (uint8_t *)&t13 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t13 + 0), t4);
        GM_ST(uint64_t, ((uint8_t *)&t13 + 8), t10);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t13 + 16), t11);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t13 + 56), t12);
        void * t14 = gm_f_new_ikg6167((void *)NULL, cx, NULL, &t13, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k9p3mkeb46p)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(void *, (((uint8_t *)t2) + 576), t14);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_views_begin_0sjie6k_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_views_begin_0sjie6k F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 256u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 584));
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
        uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
        void * t8 = gm_l0;
        uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
        if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcmi6k1ff8buo5, 58, 43);
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t6) + (uintptr_t)t9 * 88) + 8));
        gm_trqfvmjtt4sij t11;
        gm_f_list_kl0t9m0_s8bq5vr((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t12;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttqer3atnsm61 t13;
        GM_ST(uint32_t, (uint8_t *)&t13 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t13 + 0), t4);
        GM_ST(uint64_t, ((uint8_t *)&t13 + 8), t10);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t13 + 16), t11);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t13 + 56), t12);
        void * t14 = gm_f_new_ikg6167_s8bq5vr((void *)NULL, cx, NULL, &t13, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k9p3mkeb46p)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(void *, (((uint8_t *)t2) + 576), t14);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_views_begin_0sjie6k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_views_begin_0sjie6k F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 256u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 584));
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
        uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
        void * t8 = gm_l0;
        uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
        if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcmi6k1ff8buo5, 58, 43);
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t6) + (uintptr_t)t9 * 88) + 8));
        gm_trqfvmjtt4sij t11;
        gm_f_list_kl0t9m0_sso7d0d((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t12;
        gm_f_list_go2qg0b_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttqer3atnsm61 t13;
        GM_ST(uint32_t, (uint8_t *)&t13 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t13 + 0), t4);
        GM_ST(uint64_t, ((uint8_t *)&t13 + 8), t10);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t13 + 16), t11);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t13 + 56), t12);
        void * t14 = gm_f_new_ikg6167_sso7d0d((void *)NULL, cx, NULL, &t13, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k9p3mkeb46p)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(void *, (((uint8_t *)t2) + 576), t14);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_views_end_s2e07mf(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_views_end_s2e07mf F;
    void * gm_l0; /* b */
    void * gm_l1; /* v */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* s */
    uint32_t gm_l5; /* a */
    uint32_t gm_l6; /* z */
    GM_STACK_CHECK(&F, 442u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t7 = gm_l0;
    uint8_t t8 = (uint8_t)(GM_LD(void *, (((uint8_t *)t7) + 576)) != 0);
    if (t8) {
        void * t9 = GM_LD(void *, (((uint8_t *)t7) + 576));
        gm_l1 = t9;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t10 = gm_l0;
    GM_ST(void *, (((uint8_t *)t10) + 576), ((void *)0));
    void * t11 = gm_l1;
    gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)t11) + 56));
    gm_l2 = t12;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l3;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t18 = gm_l3;
                {
                    {
                        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
                        gm_l4 = t19;
                        {
                            void * t20 = gm_l0;
                            void * t21 = (void *)(((uint8_t *)t20) + 8);
                            gm_t9qkh0rsooc8d t22 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t23 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t24 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t25 = gm_l4;
                            gm_t9qkh0rsooc8d t26;
                            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)3ULL));
                            gm_tv02ib90236ti t27;
                            GM_ST(uint8_t, (uint8_t *)&t27 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t27 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t27 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27 + 0), t26);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27 + 1), t22);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27 + 2), t23);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27 + 3), t24);
                            GM_ST(uint8_t, ((uint8_t *)&t27 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 8), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 20), t25);
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t27 + 32), ((int64_t)0LL));
                            uint32_t t28 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t21, &t27);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l5 = t28;
                        }
                        {
                            void * t29 = gm_l0;
                            void * t30 = (void *)(((uint8_t *)t29) + 8);
                            gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t32 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t33 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t34 = gm_l5;
                            gm_t9qkh0rsooc8d t35;
                            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)48ULL));
                            if (!((uint64_t)(((uint64_t)40ULL)) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcmi6k1ff8buo5, 67, 55);
                            int64_t t36 = (int64_t)((uint64_t)40ULL);
                            gm_tv02ib90236ti t37;
                            GM_ST(uint8_t, (uint8_t *)&t37 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t37 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t37 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 0), t35);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 1), t31);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 2), t32);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 3), t33);
                            GM_ST(uint8_t, ((uint8_t *)&t37 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 8), t34);
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 20), ((uint32_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t37 + 32), t36);
                            uint32_t t38 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t30, &t37);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l6 = t38;
                        }
                        void * t39 = gm_l0;
                        void * t40 = GM_LD(void *, ((((uint8_t *)t39) + 8) + 88));
                        uint64_t t41 = GM_LD(uint64_t, (((((uint8_t *)t39) + 8) + 88) + 8));
                        void * t42 = gm_l1;
                        uint32_t t43 = GM_LD(uint32_t, ((uint8_t *)t42));
                        if ((uintptr_t)t43 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t43, t41, gm_srcmi6k1ff8buo5, 68, 9);
                        void * t44 = (void *)(((uint8_t *)t40) + (uintptr_t)t43 * 88);
                        void * t45 = gm_l1;
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 8));
                        uint32_t t47 = gm_l5;
                        gm_b0_1 t48 = gm_f_insert_d2f3mei((void *)NULL, cx, NULL, t44, t46, t47);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t49 = gm_l0;
                        void * t50 = GM_LD(void *, ((((uint8_t *)t49) + 8) + 88));
                        uint64_t t51 = GM_LD(uint64_t, (((((uint8_t *)t49) + 8) + 88) + 8));
                        void * t52 = gm_l1;
                        uint32_t t53 = GM_LD(uint32_t, ((uint8_t *)t52));
                        if ((uintptr_t)t53 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t53, t51, gm_srcmi6k1ff8buo5, 69, 9);
                        void * t54 = (void *)(((uint8_t *)t50) + (uintptr_t)t53 * 88);
                        void * t55 = gm_l1;
                        uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
                        uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)1ULL), &r57);
                        if (o58) gm_trap("integer overflow in `+`", gm_srcmi6k1ff8buo5, 69, 40);
                        uint64_t t59 = r57;
                        uint32_t t60 = gm_l6;
                        gm_b0_1 t61 = gm_f_insert_d2f3mei((void *)NULL, cx, NULL, t54, t59, t60);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 65, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t62 = gm_l3;
            uint64_t t63 = (uint64_t)((uint64_t)t62 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t63;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_views_end_s2e07mf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_views_end_s2e07mf F;
    void * gm_l0; /* b */
    void * gm_l1; /* v */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* s */
    uint32_t gm_l5; /* a */
    uint32_t gm_l6; /* z */
    GM_STACK_CHECK(&F, 442u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t7 = gm_l0;
    uint8_t t8 = (uint8_t)(GM_LD(void *, (((uint8_t *)t7) + 576)) != 0);
    if (t8) {
        void * t9 = GM_LD(void *, (((uint8_t *)t7) + 576));
        gm_l1 = t9;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t10 = gm_l0;
    GM_ST(void *, (((uint8_t *)t10) + 576), ((void *)0));
    void * t11 = gm_l1;
    gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)t11) + 56));
    gm_l2 = t12;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l3;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t18 = gm_l3;
                {
                    {
                        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
                        gm_l4 = t19;
                        {
                            void * t20 = gm_l0;
                            void * t21 = (void *)(((uint8_t *)t20) + 8);
                            gm_t9qkh0rsooc8d t22 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t23 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t24 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t25 = gm_l4;
                            gm_t9qkh0rsooc8d t26;
                            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)3ULL));
                            gm_tv02ib90236ti t27;
                            GM_ST(uint8_t, (uint8_t *)&t27 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t27 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t27 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27 + 0), t26);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27 + 1), t22);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27 + 2), t23);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27 + 3), t24);
                            GM_ST(uint8_t, ((uint8_t *)&t27 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 8), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 20), t25);
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t27 + 32), ((int64_t)0LL));
                            uint32_t t28 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t21, &t27);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l5 = t28;
                        }
                        {
                            void * t29 = gm_l0;
                            void * t30 = (void *)(((uint8_t *)t29) + 8);
                            gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t32 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t33 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t34 = gm_l5;
                            gm_t9qkh0rsooc8d t35;
                            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)48ULL));
                            if (!((uint64_t)(((uint64_t)40ULL)) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcmi6k1ff8buo5, 67, 55);
                            int64_t t36 = (int64_t)((uint64_t)40ULL);
                            gm_tv02ib90236ti t37;
                            GM_ST(uint8_t, (uint8_t *)&t37 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t37 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t37 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 0), t35);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 1), t31);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 2), t32);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 3), t33);
                            GM_ST(uint8_t, ((uint8_t *)&t37 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 8), t34);
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 20), ((uint32_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t37 + 32), t36);
                            uint32_t t38 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t30, &t37);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l6 = t38;
                        }
                        void * t39 = gm_l0;
                        void * t40 = GM_LD(void *, ((((uint8_t *)t39) + 8) + 88));
                        uint64_t t41 = GM_LD(uint64_t, (((((uint8_t *)t39) + 8) + 88) + 8));
                        void * t42 = gm_l1;
                        uint32_t t43 = GM_LD(uint32_t, ((uint8_t *)t42));
                        if ((uintptr_t)t43 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t43, t41, gm_srcmi6k1ff8buo5, 68, 9);
                        void * t44 = (void *)(((uint8_t *)t40) + (uintptr_t)t43 * 88);
                        void * t45 = gm_l1;
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 8));
                        uint32_t t47 = gm_l5;
                        gm_b0_1 t48 = gm_f_insert_d2f3mei_s8bq5vr((void *)NULL, cx, NULL, t44, t46, t47);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t49 = gm_l0;
                        void * t50 = GM_LD(void *, ((((uint8_t *)t49) + 8) + 88));
                        uint64_t t51 = GM_LD(uint64_t, (((((uint8_t *)t49) + 8) + 88) + 8));
                        void * t52 = gm_l1;
                        uint32_t t53 = GM_LD(uint32_t, ((uint8_t *)t52));
                        if ((uintptr_t)t53 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t53, t51, gm_srcmi6k1ff8buo5, 69, 9);
                        void * t54 = (void *)(((uint8_t *)t50) + (uintptr_t)t53 * 88);
                        void * t55 = gm_l1;
                        uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
                        uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)1ULL), &r57);
                        if (o58) gm_trap("integer overflow in `+`", gm_srcmi6k1ff8buo5, 69, 40);
                        uint64_t t59 = r57;
                        uint32_t t60 = gm_l6;
                        gm_b0_1 t61 = gm_f_insert_d2f3mei_s8bq5vr((void *)NULL, cx, NULL, t54, t59, t60);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 65, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t62 = gm_l3;
            uint64_t t63 = (uint64_t)((uint64_t)t62 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t63;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_views_end_s2e07mf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_views_end_s2e07mf F;
    void * gm_l0; /* b */
    void * gm_l1; /* v */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* s */
    uint32_t gm_l5; /* a */
    uint32_t gm_l6; /* z */
    GM_STACK_CHECK(&F, 442u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t7 = gm_l0;
    uint8_t t8 = (uint8_t)(GM_LD(void *, (((uint8_t *)t7) + 576)) != 0);
    if (t8) {
        void * t9 = GM_LD(void *, (((uint8_t *)t7) + 576));
        gm_l1 = t9;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t10 = gm_l0;
    GM_ST(void *, (((uint8_t *)t10) + 576), ((void *)0));
    void * t11 = gm_l1;
    gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)t11) + 56));
    gm_l2 = t12;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l3;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t18 = gm_l3;
                {
                    {
                        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
                        gm_l4 = t19;
                        {
                            void * t20 = gm_l0;
                            void * t21 = (void *)(((uint8_t *)t20) + 8);
                            gm_t9qkh0rsooc8d t22 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t23 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t24 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t25 = gm_l4;
                            gm_t9qkh0rsooc8d t26;
                            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)3ULL));
                            gm_tv02ib90236ti t27;
                            GM_ST(uint8_t, (uint8_t *)&t27 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t27 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t27 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27 + 0), t26);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27 + 1), t22);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27 + 2), t23);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27 + 3), t24);
                            GM_ST(uint8_t, ((uint8_t *)&t27 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 8), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 20), t25);
                            GM_ST(uint32_t, ((uint8_t *)&t27 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t27 + 32), ((int64_t)0LL));
                            uint32_t t28 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t21, &t27);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l5 = t28;
                        }
                        {
                            void * t29 = gm_l0;
                            void * t30 = (void *)(((uint8_t *)t29) + 8);
                            gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                            gm_t9qkh0rsooc8d t32 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                            gm_t9qkh0rsooc8d t33 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                            uint32_t t34 = gm_l5;
                            gm_t9qkh0rsooc8d t35;
                            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)48ULL));
                            if (!((uint64_t)(((uint64_t)40ULL)) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcmi6k1ff8buo5, 67, 55);
                            int64_t t36 = (int64_t)((uint64_t)40ULL);
                            gm_tv02ib90236ti t37;
                            GM_ST(uint8_t, (uint8_t *)&t37 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t37 + 6, 0);
                            GM_ST(uint32_t, (uint8_t *)&t37 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 0), t35);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 1), t31);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 2), t32);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 3), t33);
                            GM_ST(uint8_t, ((uint8_t *)&t37 + 4), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 8), t34);
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 12), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 16), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 20), ((uint32_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t37 + 24), ((uint32_t)0ULL));
                            GM_ST(int64_t, ((uint8_t *)&t37 + 32), t36);
                            uint32_t t38 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t30, &t37);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l6 = t38;
                        }
                        void * t39 = gm_l0;
                        void * t40 = GM_LD(void *, ((((uint8_t *)t39) + 8) + 88));
                        uint64_t t41 = GM_LD(uint64_t, (((((uint8_t *)t39) + 8) + 88) + 8));
                        void * t42 = gm_l1;
                        uint32_t t43 = GM_LD(uint32_t, ((uint8_t *)t42));
                        if ((uintptr_t)t43 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t43, t41, gm_srcmi6k1ff8buo5, 68, 9);
                        void * t44 = (void *)(((uint8_t *)t40) + (uintptr_t)t43 * 88);
                        void * t45 = gm_l1;
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 8));
                        uint32_t t47 = gm_l5;
                        gm_b0_1 t48 = gm_f_insert_d2f3mei_sso7d0d((void *)NULL, cx, NULL, t44, t46, t47);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t49 = gm_l0;
                        void * t50 = GM_LD(void *, ((((uint8_t *)t49) + 8) + 88));
                        uint64_t t51 = GM_LD(uint64_t, (((((uint8_t *)t49) + 8) + 88) + 8));
                        void * t52 = gm_l1;
                        uint32_t t53 = GM_LD(uint32_t, ((uint8_t *)t52));
                        if ((uintptr_t)t53 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t53, t51, gm_srcmi6k1ff8buo5, 69, 9);
                        void * t54 = (void *)(((uint8_t *)t50) + (uintptr_t)t53 * 88);
                        void * t55 = gm_l1;
                        uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
                        uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)1ULL), &r57);
                        if (o58) gm_trap("integer overflow in `+`", gm_srcmi6k1ff8buo5, 69, 40);
                        uint64_t t59 = r57;
                        uint32_t t60 = gm_l6;
                        gm_b0_1 t61 = gm_f_insert_d2f3mei_sso7d0d((void *)NULL, cx, NULL, t54, t59, t60);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 65, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t62 = gm_l3;
            uint64_t t63 = (uint64_t)((uint64_t)t62 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t63;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_views_forget_t14o7oq(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_views_forget_t14o7oq F;
    void * gm_l0; /* b */
    void * gm_l1; /* v */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* s */
    GM_STACK_CHECK(&F, 170u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t7 = gm_l0;
    uint8_t t8 = (uint8_t)(GM_LD(void *, (((uint8_t *)t7) + 576)) != 0);
    if (t8) {
        void * t9 = GM_LD(void *, (((uint8_t *)t7) + 576));
        gm_l1 = t9;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t10 = gm_l1;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 56));
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t17 = gm_l3;
                {
                    {
                        uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)t15) + (uintptr_t)t17 * 4));
                        gm_l4 = t18;
                        void * t19 = gm_l0;
                        void * t20 = gm_l0;
                        uint32_t t21 = gm_l4;
                        uint32_t t22 = gm_f_slot_addr_46umsoc((void *)NULL, cx, NULL, t20, t21);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t23 = gm_f_zero_mem_ubjichp((void *)NULL, cx, NULL, t19, t22, ((uint64_t)40ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 76, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l3;
            uint64_t t25 = (uint64_t)((uint64_t)t24 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t25;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_views_forget_t14o7oq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_views_forget_t14o7oq F;
    void * gm_l0; /* b */
    void * gm_l1; /* v */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* s */
    GM_STACK_CHECK(&F, 170u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t7 = gm_l0;
    uint8_t t8 = (uint8_t)(GM_LD(void *, (((uint8_t *)t7) + 576)) != 0);
    if (t8) {
        void * t9 = GM_LD(void *, (((uint8_t *)t7) + 576));
        gm_l1 = t9;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t10 = gm_l1;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 56));
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t17 = gm_l3;
                {
                    {
                        uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)t15) + (uintptr_t)t17 * 4));
                        gm_l4 = t18;
                        void * t19 = gm_l0;
                        void * t20 = gm_l0;
                        uint32_t t21 = gm_l4;
                        uint32_t t22 = gm_f_slot_addr_46umsoc_s8bq5vr((void *)NULL, cx, NULL, t20, t21);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t23 = gm_f_zero_mem_ubjichp_s8bq5vr((void *)NULL, cx, NULL, t19, t22, ((uint64_t)40ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 76, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l3;
            uint64_t t25 = (uint64_t)((uint64_t)t24 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t25;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_views_forget_t14o7oq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_views_forget_t14o7oq F;
    void * gm_l0; /* b */
    void * gm_l1; /* v */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* s */
    GM_STACK_CHECK(&F, 170u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t7 = gm_l0;
    uint8_t t8 = (uint8_t)(GM_LD(void *, (((uint8_t *)t7) + 576)) != 0);
    if (t8) {
        void * t9 = GM_LD(void *, (((uint8_t *)t7) + 576));
        gm_l1 = t9;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t10 = gm_l1;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 56));
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t17 = gm_l3;
                {
                    {
                        uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)t15) + (uintptr_t)t17 * 4));
                        gm_l4 = t18;
                        void * t19 = gm_l0;
                        void * t20 = gm_l0;
                        uint32_t t21 = gm_l4;
                        uint32_t t22 = gm_f_slot_addr_46umsoc_sso7d0d((void *)NULL, cx, NULL, t20, t21);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t23 = gm_f_zero_mem_ubjichp_sso7d0d((void *)NULL, cx, NULL, t19, t22, ((uint64_t)40ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmi6k1ff8buo5, 76, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l3;
            uint64_t t25 = (uint64_t)((uint64_t)t24 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t25;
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
inline __attribute__((aligned(4))) uint32_t gm_f_whole_vtppn5c(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_whole_vtppn5c F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* c */
    gm_t88rcucg1b7uk gm_l4; /* to */
    uint32_t gm_l5; /* x */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l6;
    gm_tuae49dkifkg0 gm_l7;
    uint32_t gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    {
        {
            void * t6 = gm_l0;
            uint32_t t7 = gm_l1;
            gm_f_side_of_jvc0u51((void *)&gm_l7, t6, t7);
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)2ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 8));
            gm_l3 = t10;
            {
                {
                    {
                        void * t11 = gm_l0;
                        void * t12 = GM_LD(void *, ((uint8_t *)t11));
                        gm_t88rcucg1b7uk t13 = gm_l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l9, t12, GM_CONV(gm_csguankko4lmhd, t13));
                    }
                    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)8ULL));
                    if (!t15) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l9) + 8) + 4));
                    gm_l4 = t16;
                    void * t17 = gm_l0;
                    uint32_t t18 = gm_l1;
                    uint32_t t19 = gm_l3;
                    uint32_t t20 = gm_f_pointer_0375rn1((void *)NULL, cx, NULL, t17, t18, t19);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l5 = t20;
                    {
                        void * t21 = gm_l0;
                        uint32_t t22 = gm_l5;
                        void * t23 = gm_l0;
                        uint32_t t24 = gm_l1;
                        uint32_t t25 = gm_f_bare_ffjg4rq((void *)NULL, cx, NULL, t23, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t26 = gm_l0;
                        void * t27 = GM_LD(void *, ((uint8_t *)t26));
                        gm_t88rcucg1b7uk t28 = gm_l4;
                        uint64_t t29 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t27, t28);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tgd79ackp4o1m t30;
                        GM_ST(uint8_t, (uint8_t *)&t30 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t30 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)0));
                        GM_ST(uint32_t, ((uint8_t *)&t30 + 4), t25);
                        GM_ST(uint64_t, ((uint8_t *)&t30 + 8), ((uint64_t)0ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t30 + 16), t29);
                        uint32_t t31 = gm_f_set_spot_vqjjkja((void *)NULL, cx, NULL, t21, t22, &t30);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t31;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                uint32_t t32 = gm_l1;
                F.ret = t32;
                goto gm_fret;
                gm_l8 = ((uint32_t)0);
            }
gm_lb3:;
            uint32_t t33 = gm_l8;
            gm_l6 = t33;
            goto gm_lb1;
        }
gm_lb2:;
        uint32_t t34 = gm_l1;
        F.ret = t34;
        goto gm_fret;
        gm_l6 = ((uint32_t)0);
    }
gm_lb1:;
    uint32_t t35 = gm_l6;
    F.ret = t35;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_whole_vtppn5c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_whole_vtppn5c F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* c */
    gm_t88rcucg1b7uk gm_l4; /* to */
    uint32_t gm_l5; /* x */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l6;
    gm_tuae49dkifkg0 gm_l7;
    uint32_t gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    {
        {
            void * t6 = gm_l0;
            uint32_t t7 = gm_l1;
            gm_f_side_of_jvc0u51((void *)&gm_l7, t6, t7);
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)2ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 8));
            gm_l3 = t10;
            {
                {
                    {
                        void * t11 = gm_l0;
                        void * t12 = GM_LD(void *, ((uint8_t *)t11));
                        gm_t88rcucg1b7uk t13 = gm_l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l9, t12, GM_CONV(gm_csguankko4lmhd, t13));
                    }
                    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)8ULL));
                    if (!t15) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l9) + 8) + 4));
                    gm_l4 = t16;
                    void * t17 = gm_l0;
                    uint32_t t18 = gm_l1;
                    uint32_t t19 = gm_l3;
                    uint32_t t20 = gm_f_pointer_0375rn1_s8bq5vr((void *)NULL, cx, NULL, t17, t18, t19);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l5 = t20;
                    {
                        void * t21 = gm_l0;
                        uint32_t t22 = gm_l5;
                        void * t23 = gm_l0;
                        uint32_t t24 = gm_l1;
                        uint32_t t25 = gm_f_bare_ffjg4rq_s8bq5vr((void *)NULL, cx, NULL, t23, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t26 = gm_l0;
                        void * t27 = GM_LD(void *, ((uint8_t *)t26));
                        gm_t88rcucg1b7uk t28 = gm_l4;
                        uint64_t t29 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t27, t28);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tgd79ackp4o1m t30;
                        GM_ST(uint8_t, (uint8_t *)&t30 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t30 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)0));
                        GM_ST(uint32_t, ((uint8_t *)&t30 + 4), t25);
                        GM_ST(uint64_t, ((uint8_t *)&t30 + 8), ((uint64_t)0ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t30 + 16), t29);
                        uint32_t t31 = gm_f_set_spot_vqjjkja_s8bq5vr((void *)NULL, cx, NULL, t21, t22, &t30);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t31;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                uint32_t t32 = gm_l1;
                F.ret = t32;
                goto gm_fret;
                gm_l8 = ((uint32_t)0);
            }
gm_lb3:;
            uint32_t t33 = gm_l8;
            gm_l6 = t33;
            goto gm_lb1;
        }
gm_lb2:;
        uint32_t t34 = gm_l1;
        F.ret = t34;
        goto gm_fret;
        gm_l6 = ((uint32_t)0);
    }
gm_lb1:;
    uint32_t t35 = gm_l6;
    F.ret = t35;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_whole_vtppn5c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_whole_vtppn5c F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* p */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* c */
    gm_t88rcucg1b7uk gm_l4; /* to */
    uint32_t gm_l5; /* x */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l6;
    gm_tuae49dkifkg0 gm_l7;
    uint32_t gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    {
        {
            void * t6 = gm_l0;
            uint32_t t7 = gm_l1;
            gm_f_side_of_jvc0u51((void *)&gm_l7, t6, t7);
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)2ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 8));
            gm_l3 = t10;
            {
                {
                    {
                        void * t11 = gm_l0;
                        void * t12 = GM_LD(void *, ((uint8_t *)t11));
                        gm_t88rcucg1b7uk t13 = gm_l2;
                        gm_f_kind_of_3jjrs0s((void *)&gm_l9, t12, GM_CONV(gm_csguankko4lmhd, t13));
                    }
                    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)8ULL));
                    if (!t15) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l9) + 8) + 4));
                    gm_l4 = t16;
                    void * t17 = gm_l0;
                    uint32_t t18 = gm_l1;
                    uint32_t t19 = gm_l3;
                    uint32_t t20 = gm_f_pointer_0375rn1_sso7d0d((void *)NULL, cx, NULL, t17, t18, t19);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l5 = t20;
                    {
                        void * t21 = gm_l0;
                        uint32_t t22 = gm_l5;
                        void * t23 = gm_l0;
                        uint32_t t24 = gm_l1;
                        uint32_t t25 = gm_f_bare_ffjg4rq_sso7d0d((void *)NULL, cx, NULL, t23, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t26 = gm_l0;
                        void * t27 = GM_LD(void *, ((uint8_t *)t26));
                        gm_t88rcucg1b7uk t28 = gm_l4;
                        uint64_t t29 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t27, t28);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tgd79ackp4o1m t30;
                        GM_ST(uint8_t, (uint8_t *)&t30 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t30 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)0));
                        GM_ST(uint32_t, ((uint8_t *)&t30 + 4), t25);
                        GM_ST(uint64_t, ((uint8_t *)&t30 + 8), ((uint64_t)0ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t30 + 16), t29);
                        uint32_t t31 = gm_f_set_spot_vqjjkja_sso7d0d((void *)NULL, cx, NULL, t21, t22, &t30);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t31;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                uint32_t t32 = gm_l1;
                F.ret = t32;
                goto gm_fret;
                gm_l8 = ((uint32_t)0);
            }
gm_lb3:;
            uint32_t t33 = gm_l8;
            gm_l6 = t33;
            goto gm_lb1;
        }
gm_lb2:;
        uint32_t t34 = gm_l1;
        F.ret = t34;
        goto gm_fret;
        gm_l6 = ((uint32_t)0);
    }
gm_lb1:;
    uint32_t t35 = gm_l6;
    F.ret = t35;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
