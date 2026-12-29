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
typedef struct gm_cs3cuou245tr5f { _Bool f0; _Bool f1; _Bool f2; } gm_cs3cuou245tr5f;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k5e1r4pi5oj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kgavgn2qgr2_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_khk00gk8s5j_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kvcs84tuhj5_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
_Static_assert(sizeof(gm_cs3cuou245tr5f) == 3 && _Alignof(gm_cs3cuou245tr5f) == 1 && offsetof(gm_cs3cuou245tr5f, f0) == 0 && offsetof(gm_cs3cuou245tr5f, f1) == 1 && offsetof(gm_cs3cuou245tr5f, f2) == 2, "layout of `Restr`");
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tl874t2atnlh3 v1; } f1; } gm_t0u0j6voh3loe;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t f2; uint8_t p3[6]; void * f3; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tf2orqcrphmek;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v1; } f1; } gm_tt7ek1a8bopcl;
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0u0j6voh3loe) == 16 && _Alignof(gm_t0u0j6voh3loe) == 4 && offsetof(gm_t0u0j6voh3loe, f0) == 0 && offsetof(gm_t0u0j6voh3loe, f1) == 4, "layout of `Abort!Span`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t9qkh0rsooc8d v1; void * v2; void * v3; gm_tibupt4dmcqai v4; gm_b16_8 v5; gm_b16_8 v6; gm_t9qkh0rsooc8d v7; } f1; } gm_t3fcbuehh3bs2;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v1; } f1; } gm_t4jn8fl3lmk5k;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf2orqcrphmek v1; } f1; } gm_t8u9q1tmoidhk;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v0; void * v1; } f1; } gm_tapdr2ag17fh7;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tf2orqcrphmek) == 56 && _Alignof(gm_tf2orqcrphmek) == 8 && offsetof(gm_tf2orqcrphmek, f0) == 0 && offsetof(gm_tf2orqcrphmek, f1) == 16 && offsetof(gm_tf2orqcrphmek, f2) == 17 && offsetof(gm_tf2orqcrphmek, f3) == 24 && offsetof(gm_tf2orqcrphmek, f4) == 32 && offsetof(gm_tf2orqcrphmek, f5) == 40, "layout of `Param`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_th2lqbo77pvsc v1; } f1; } gm_thk954m1ol1ig;
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tkacitepg5fk0;
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; } gm_tl7hpf5nlilqq;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; void * f2; gm_th2lqbo77pvsc f3; gm_tl874t2atnlh3 f4; uint8_t pe[4]; } gm_tlivgedjs5ps3;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v1; } f1; } gm_toc4mrkn2e7o9;
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tpv68m88f9lcr;
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tt7ek1a8bopcl) == 24 && _Alignof(gm_tt7ek1a8bopcl) == 8 && offsetof(gm_tt7ek1a8bopcl, f0) == 0 && offsetof(gm_tt7ek1a8bopcl, f1) == 8, "layout of `Abort![]Attribute`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
typedef struct { gm_tlivgedjs5ps3 f0; gm_b16_8 f1; gm_tapdr2ag17fh7 f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t0kv05e068jrn;
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t3fcbuehh3bs2) == 32 && _Alignof(gm_t3fcbuehh3bs2) == 8 && offsetof(gm_t3fcbuehh3bs2, f0) == 0 && offsetof(gm_t3fcbuehh3bs2, f1) == 8, "layout of `TokenKind`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t4jn8fl3lmk5k) == 40 && _Alignof(gm_t4jn8fl3lmk5k) == 8 && offsetof(gm_t4jn8fl3lmk5k, f0) == 0 && offsetof(gm_t4jn8fl3lmk5k, f1) == 8, "layout of `Abort!Ident`");
_Static_assert(sizeof(gm_t8u9q1tmoidhk) == 64 && _Alignof(gm_t8u9q1tmoidhk) == 8 && offsetof(gm_t8u9q1tmoidhk, f0) == 0 && offsetof(gm_t8u9q1tmoidhk, f1) == 8, "layout of `Abort!Param`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_t3fcbuehh3bs2 f1; gm_t3fcbuehh3bs2 f2; gm_t3fcbuehh3bs2 f3; gm_t3fcbuehh3bs2 f4; } gm_tak1k6bk5qcen;
_Static_assert(sizeof(gm_tapdr2ag17fh7) == 48 && _Alignof(gm_tapdr2ag17fh7) == 8 && offsetof(gm_tapdr2ag17fh7, f0) == 0 && offsetof(gm_tapdr2ag17fh7, f1) == 8, "layout of `WhenElse`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tlivgedjs5ps3 v1; } f1; } gm_tdmdfjrg7d59n;
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_thk954m1ol1ig) == 32 && _Alignof(gm_thk954m1ol1ig) == 8 && offsetof(gm_thk954m1ol1ig, f0) == 0 && offsetof(gm_thk954m1ol1ig, f1) == 8, "layout of `Abort!CallArgs`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tapdr2ag17fh7 v1; } f1; } gm_tihhqadak7gf3;
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tkacitepg5fk0) == 72 && _Alignof(gm_tkacitepg5fk0) == 8 && offsetof(gm_tkacitepg5fk0, f0) == 0 && offsetof(gm_tkacitepg5fk0, f1) == 32 && offsetof(gm_tkacitepg5fk0, f2) == 56, "layout of `Attribute`");
_Static_assert(sizeof(gm_tl7hpf5nlilqq) == 56 && _Alignof(gm_tl7hpf5nlilqq) == 8 && offsetof(gm_tl7hpf5nlilqq, f0) == 0 && offsetof(gm_tl7hpf5nlilqq, f1) == 16, "layout of `Fix`");
_Static_assert(sizeof(gm_tlivgedjs5ps3) == 72 && _Alignof(gm_tlivgedjs5ps3) == 8 && offsetof(gm_tlivgedjs5ps3, f0) == 0 && offsetof(gm_tlivgedjs5ps3, f1) == 16 && offsetof(gm_tlivgedjs5ps3, f2) == 24 && offsetof(gm_tlivgedjs5ps3, f3) == 32 && offsetof(gm_tlivgedjs5ps3, f4) == 56, "layout of `FnSig`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tm4pc0emhrv1g;
_Static_assert(sizeof(gm_toc4mrkn2e7o9) == 48 && _Alignof(gm_toc4mrkn2e7o9) == 8 && offsetof(gm_toc4mrkn2e7o9, f0) == 0 && offsetof(gm_toc4mrkn2e7o9, f1) == 8, "layout of `Abort!Block`");
_Static_assert(sizeof(gm_tpv68m88f9lcr) == 56 && _Alignof(gm_tpv68m88f9lcr) == 8 && offsetof(gm_tpv68m88f9lcr, f0) == 0 && offsetof(gm_tpv68m88f9lcr, f1) == 32 && offsetof(gm_tpv68m88f9lcr, f2) == 40, "layout of `Constraint`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_t0kv05e068jrn) == 152 && _Alignof(gm_t0kv05e068jrn) == 8 && offsetof(gm_t0kv05e068jrn, f0) == 0 && offsetof(gm_t0kv05e068jrn, f1) == 72 && offsetof(gm_t0kv05e068jrn, f2) == 88 && offsetof(gm_t0kv05e068jrn, f3) == 136, "layout of `FnLit`");
_Static_assert(sizeof(gm_tak1k6bk5qcen) == 160 && _Alignof(gm_tak1k6bk5qcen) == 8 && offsetof(gm_tak1k6bk5qcen, f0) == 0 && offsetof(gm_tak1k6bk5qcen, f1) == 32 && offsetof(gm_tak1k6bk5qcen, f2) == 64 && offsetof(gm_tak1k6bk5qcen, f3) == 96 && offsetof(gm_tak1k6bk5qcen, f4) == 128, "layout of `(TokenKind, TokenKind, TokenKind, TokenKind, TokenKind)`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tdmdfjrg7d59n) == 80 && _Alignof(gm_tdmdfjrg7d59n) == 8 && offsetof(gm_tdmdfjrg7d59n, f0) == 0 && offsetof(gm_tdmdfjrg7d59n, f1) == 8, "layout of `Abort!FnSig`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tihhqadak7gf3) == 56 && _Alignof(gm_tihhqadak7gf3) == 8 && offsetof(gm_tihhqadak7gf3, f0) == 0 && offsetof(gm_tihhqadak7gf3, f1) == 8, "layout of `Abort!FnBody`");
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tm4pc0emhrv1g) == 48 && _Alignof(gm_tm4pc0emhrv1g) == 8 && offsetof(gm_tm4pc0emhrv1g, f0) == 0 && offsetof(gm_tm4pc0emhrv1g, f1) == 32, "layout of `Token`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v1; } f1; } gm_t5asan7c3lidi;
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
_Static_assert(sizeof(gm_t5asan7c3lidi) == 104 && _Alignof(gm_t5asan7c3lidi) == 8 && offsetof(gm_t5asan7c3lidi, f0) == 0 && offsetof(gm_t5asan7c3lidi, f1) == 8, "layout of `Abort!Expr`");
struct gm_fr_add_fix_edits_em0b48a {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* l */
    gm_b0_1 ret;
};
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_at_54906rm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_kw_p0r3sr9 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_word_18dnh5f {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_box_j4urmed {
    gm_frame h;
    gm_t5si4verbkncp l0; /* e */
    void * ret;
};
struct gm_fr_bump_q2i40re {
    gm_frame h;
    gm_tm4pc0emhrv1g l1; /* t */
    gm_tm4pc0emhrv1g ret;
};
struct gm_fr_check_optional_error_84lvj6v {
    gm_frame h;
    gm_t4gut2c9fj1kt l3; /* d */
    gm_trqfvmjtt4sij l4; /* edits */
    gm_b0_1 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_eat_const_0ntbpcs {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_eat_qmock9g {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_empty_slice_3jt8vgk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_65q32rn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_atlcs4j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dgpnm3t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ito0pap {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s801pu6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_expected_5famfb9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_1eek7pr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fail_e5kqpus {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_sig_to_type_3r7l7ih {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* params */
    gm_tf2orqcrphmek l5; /* param */
    gm_b0_1 ret;
};
struct gm_fr_format_681ria4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_kind_k239kpg {
    gm_frame h;
    gm_t3fcbuehh3bs2 ret;
};
struct gm_fr_leave_rb20u32 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_list_18sm81j {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_3t77g3a {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_5kg5cjm {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_jekodor {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_mho6jfm {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lo_fp82gt4 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_mk_expr_53qj7nd {
    gm_frame h;
    gm_tgred596vnmpr l1; /* k */
    gm_t5si4verbkncp ret;
};
struct gm_fr_next_id_a7upaf4 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_nth_c0r2nvs {
    gm_frame h;
    gm_t3fcbuehh3bs2 ret;
};
struct gm_fr_nth_is_3fgqmcb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_parse_attr_args_16rponu {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* args */
    gm_tt7ek1a8bopcl ret;
};
struct gm_fr_parse_attributed_00u9rjp {
    gm_frame h;
    gm_t5si4verbkncp l4; /* inner */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_attrs_imvfdlq {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* attrs */
    gm_tm4pc0emhrv1g l3; /* t */
    gm_tt7ek1a8bopcl ret;
};
struct gm_fr_parse_cont_type_ljmco4q {
    gm_frame h;
    gm_t5si4verbkncp l2; /* t */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_fn_body_09mp5ir {
    gm_frame h;
    gm_t5si4verbkncp l1; /* body */
    gm_t79rbdv4rafe5 l2; /* b */
    gm_tihhqadak7gf3 ret;
};
struct gm_fr_parse_fn_expr_c9357a4 {
    gm_frame h;
    gm_tlivgedjs5ps3 l2; /* sig */
    gm_tf2orqcrphmek l7; /* param */
    gm_trqfvmjtt4sij l8; /* saved */
    gm_tihhqadak7gf3 l9; /* body */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_fn_sig_fecr4sl {
    gm_frame h;
    gm_tdmdfjrg7d59n ret;
};
struct gm_fr_parse_fn_type_only_0ifghqh {
    gm_frame h;
    gm_tlivgedjs5ps3 l2; /* sig */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_fn_type_sig_jrv5v82 {
    gm_frame h;
    gm_tlivgedjs5ps3 l2; /* sig */
    gm_tdmdfjrg7d59n ret;
};
struct gm_fr_parse_needs_opt_8lp1u45 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* effects */
    gm_thk954m1ol1ig ret;
};
struct gm_fr_parse_param_group_ac8kpvk {
    gm_frame h;
    gm_trqfvmjtt4sij l7; /* names */
    gm_t8u9q1tmoidhk ret;
};
struct gm_fr_parse_params_3g43t5f {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* params */
    gm_thk954m1ol1ig ret;
};
struct gm_fr_parse_prefix_type_1rn6mn8 {
    gm_frame h;
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_type_2m93dtq {
    gm_frame h;
    gm_t5si4verbkncp l1; /* lhs */
    gm_t5si4verbkncp l2; /* ok */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_type_name_d0ioo05 {
    gm_frame h;
    gm_t5si4verbkncp l2; /* e */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_type_operand_7guq29a {
    gm_frame h;
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_type_prefix_kfrfcdd {
    gm_frame h;
    gm_t5si4verbkncp l3; /* inner */
    gm_t5si4verbkncp l5; /* inner */
    gm_t5si4verbkncp l7; /* inner */
    gm_t5si4verbkncp l9; /* inner */
    gm_t5si4verbkncp l10; /* elem */
    gm_t4gut2c9fj1kt l12; /* d */
    gm_t5si4verbkncp l13; /* elem */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_where_opt_a5p2ja6 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_tt7ek1a8bopcl ret;
};
struct gm_fr_push_0o3323p {
    gm_frame h;
    gm_tl7hpf5nlilqq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_9cfi95o {
    gm_frame h;
    gm_tkacitepg5fk0 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_aqjeqnr {
    gm_frame h;
    gm_tpv68m88f9lcr l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp {
    gm_frame h;
    gm_t5si4verbkncp l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_k96mobn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_s5rtia7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vbfukt4 {
    gm_frame h;
    gm_tf2orqcrphmek l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_58vn30g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5u3f7s0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hvlnmhb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_jjvqg83 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ljd0ph4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_urfcki5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_colon_param_ep2mgpv {
    gm_frame h;
    gm_t4gut2c9fj1kt l4; /* d */
    gm_trqfvmjtt4sij l5; /* edits */
    gm_b0_1 ret;
};
struct gm_fr_report_diag_big1nsf {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_report_djvi2hf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_set_restr_p85qqmv {
    gm_frame h;
    gm_toh0ootodhjue ret;
};
struct gm_fr_span_bm4ll8d {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_span_from_1sqap0o {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_tok_ai6sc12 {
    gm_frame h;
    void * ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq2ceic3f8rp(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbdg26q4aml(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbihgc69jv3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqk7n1cdvnss(const uint8_t *a, const uint8_t *b);
inline bool gm_eqpa2btif7eh(const uint8_t *a, const uint8_t *b);
inline bool gm_eqrv7v3j3o54(const uint8_t *a, const uint8_t *b);
inline bool gm_eqt7ftn1841u(const uint8_t *a, const uint8_t *b);
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_at_54906rm(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) uint8_t gm_f_at_kw_p0r3sr9(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) uint8_t gm_f_at_word_18dnh5f(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_bump_q2i40re(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_optional_error_84lvj6v(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_optional_error_84lvj6v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_rhl0asi(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_rhl0asi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_eat_const_0ntbpcs(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_eat_qmock9g(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3jt8vgk(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_65q32rn(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atlcs4j(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dgpnm3t(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ito0pap(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s801pu6(void);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_enter_5bf793b(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_enter_5bf793b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t0u0j6voh3loe gm_f_expect_ijgfrs1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t0u0j6voh3loe gm_f_expect_ijgfrs1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t0u0j6voh3loe gm_f_expect_kw_7kbmp0i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t0u0j6voh3loe gm_f_expect_kw_7kbmp0i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fail_diag_u0q4kp3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fail_diag_u0q4kp3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_sig_to_type_3r7l7ih(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_sig_to_type_3r7l7ih_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_kind_k239kpg(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_leave_rb20u32(void * a0);
inline __attribute__((aligned(4))) void gm_f_list_18sm81j(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_18sm81j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_3t77g3a(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_3t77g3a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5kg5cjm(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5kg5cjm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jekodor(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jekodor_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_mho6jfm(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_mho6jfm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) uint32_t gm_f_lo_fp82gt4(void * a0);
inline __attribute__((aligned(4))) void gm_f_mk_expr_53qj7nd(void *gm_out, void * a0, const void * a1, gm_cseahvg8v7p0vs a2);
__attribute__((aligned(4))) void * gm_f_new_48hbqcm(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_48hbqcm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_cnt7p5u(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_cnt7p5u_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_next_id_a7upaf4(void * a0);
inline __attribute__((aligned(4))) void gm_f_nth_c0r2nvs(void *gm_out, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_3fgqmcb(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) uint8_t gm_f_nth_is_name_oqhoobd(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_parse_attr_args_16rponu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_attr_args_16rponu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_attributed_00u9rjp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_parse_attributed_00u9rjp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_parse_attrs_imvfdlq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_attrs_imvfdlq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_block_tpg3f1i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_block_tpg3f1i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_body_ceee9qv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_body_ceee9qv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_call_args_32e205h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_call_args_32e205h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_cont_type_ljmco4q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_cont_type_ljmco4q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_effect_lit_cqei081(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_effect_lit_cqei081_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_enum_lit_mkbb9c6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_enum_lit_mkbb9c6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_expr_bkb2n6e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_expr_bkb2n6e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_expr_in_45seo3h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_toh0ootodhjue a1);
__attribute__((aligned(4))) void gm_f_parse_expr_in_45seo3h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_toh0ootodhjue a1);
__attribute__((aligned(4))) void gm_f_parse_fn_body_09mp5ir(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_fn_body_09mp5ir_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_fn_expr_c9357a4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_fn_expr_c9357a4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_fn_sig_fecr4sl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_parse_fn_sig_fecr4sl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_parse_fn_type_only_0ifghqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_fn_type_only_0ifghqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_fn_type_sig_jrv5v82(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_parse_fn_type_sig_jrv5v82_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_parse_ident_n2c6b75(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_ident_n2c6b75_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_intrinsic_4ou54h3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_intrinsic_4ou54h3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_name_figjvbe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_name_figjvbe_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_needs_opt_8lp1u45(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_parse_needs_opt_8lp1u45_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_parse_param_group_ac8kpvk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_param_group_ac8kpvk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_params_3g43t5f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_params_3g43t5f_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_paren_sq1guoi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_parse_paren_sq1guoi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_parse_postfix_ao4kstr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_parse_postfix_ao4kstr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_parse_prefix_type_1rn6mn8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_prefix_type_1rn6mn8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_struct_lit_86pp62c(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_struct_lit_86pp62c_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_2m93dtq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_2m93dtq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_in_bvi7uav(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_toh0ootodhjue a1);
__attribute__((aligned(4))) void gm_f_parse_type_in_bvi7uav_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_toh0ootodhjue a1);
__attribute__((aligned(4))) void gm_f_parse_type_name_d0ioo05(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_name_d0ioo05_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_operand_7guq29a(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_parse_type_operand_7guq29a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_parse_type_prefix_kfrfcdd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_parse_type_prefix_kfrfcdd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_parse_untagged_union_6vrru2r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_untagged_union_6vrru2r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_where_opt_a5p2ja6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_where_opt_a5p2ja6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9cfi95o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9cfi95o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_aqjeqnr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_aqjeqnr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5rtia7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5rtia7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vbfukt4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vbfukt4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5u3f7s0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5u3f7s0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvlnmhb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvlnmhb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_jjvqg83(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_jjvqg83_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ljd0ph4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ljd0ph4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_colon_param_ep2mgpv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, uint8_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_colon_param_ep2mgpv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, uint8_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_diag_big1nsf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_diag_big1nsf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_cs3cuou245tr5f gm_f_set_restr_p85qqmv(void * a0, gm_cs3cuou245tr5f a1);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_bm4ll8d(void * a0);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_from_1sqap0o(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_to_c2nvemb(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1);
inline __attribute__((aligned(4))) void * gm_f_tok_ai6sc12(void * a0);
extern const gm_k5e1r4pi5oj_t gm_k5e1r4pi5oj[1] __attribute__((aligned(8)));
extern const gm_kgavgn2qgr2_t gm_kgavgn2qgr2[1] __attribute__((aligned(8)));
extern const gm_khk00gk8s5j_t gm_khk00gk8s5j[1] __attribute__((aligned(8)));
extern const gm_kvcs84tuhj5_t gm_kvcs84tuhj5[1] __attribute__((aligned(8)));
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1pvh8pfrs3ir[7];
extern const uint8_t gm_s35hbb2rhhdvv[33];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s677r76pa1oks[7];
extern const uint8_t gm_s69bsqmeda76v[55];
extern const uint8_t gm_s8dujv4dnroq0[24];
extern const uint8_t gm_s9rm2mbmo3nku[7];
extern const uint8_t gm_s9tr38mqso4n7[93];
extern const uint8_t gm_sa8mtcad5rfmf[26];
extern const uint8_t gm_sandsuergllg3[30];
extern const uint8_t gm_sc71n5mgucblh[50];
extern const uint8_t gm_scj5t5gs5kk59[78];
extern const uint8_t gm_sdfgja91lo79d[116];
extern const uint8_t gm_se7kda46rm021[107];
extern const uint8_t gm_sh7ob55fi0i62[26];
extern const uint8_t gm_shh1o4s8a63l8[59];
extern const uint8_t gm_shv4avtqvfr4p[6];
extern const uint8_t gm_sj12hv62faph5[61];
extern const uint8_t gm_skcto6psrjh96[28];
extern const uint8_t gm_skprsag8qovlp[22];
extern const uint8_t gm_slgf61fmeeof0[28];
extern const uint8_t gm_slogf609ci4ki[19];
extern const uint8_t gm_smglbbtmdmip2[6];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smu66euo8vd0i[78];
extern const uint8_t gm_spferj7kepn49[115];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcp8o48ld4n4jq[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcuiab49hlgv7g[];
extern const uint8_t gm_sri0h4dm5d3ul[17];
extern const uint8_t gm_st2dnokm1h0jd[5];
extern const uint8_t gm_st803nqm7iok0[17];
extern const uint8_t gm_stugmrojdno85[6];
extern const uint8_t gm_suatl193icom4[41];
extern const uint8_t gm_sud6d85d454o1[42];
extern const uint8_t gm_suuv0qpi4v4e4[8];
extern const gm_tmpl gm_tpljtd2ora02kne;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq2ceic3f8rp(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqbdg26q4aml(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqbihgc69jv3(a + 0, b + 0)) return false;
    if (!gm_eqk7n1cdvnss(a + 16, b + 16)) return false;
    return true;
}
inline bool gm_eqbihgc69jv3(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eqk7n1cdvnss(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqpa2btif7eh(const uint8_t *a, const uint8_t *b) {
    return GM_LD(void *, a) == GM_LD(void *, b);
}
inline bool gm_eqrv7v3j3o54(const uint8_t *a, const uint8_t *b) {
    return GM_LD(void *, a) == GM_LD(void *, b);
}
inline bool gm_eqt7ftn1841u(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eq0iqiubfm7e(a + 8, b + 8);
    if (ta == (uint8_t)2) return gm_eq2ceic3f8rp(a + 8, b + 8);
    if (ta == (uint8_t)3) return gm_eqrv7v3j3o54(a + 8, b + 8);
    if (ta == (uint8_t)4) return gm_eqpa2btif7eh(a + 8, b + 8);
    if (ta == (uint8_t)5) return gm_eqbdg26q4aml(a + 8, b + 8);
    if (ta == (uint8_t)6) return gm_eq0iqiubfm7e(a + 8, b + 8);
    if (ta == (uint8_t)7) return gm_eq0iqiubfm7e(a + 8, b + 8);
    if (ta == (uint8_t)8) return gm_eqv3tj1pu43g(a + 8, b + 8);
    return true;
}
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_add_fix_edits_em0b48a F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* message */
    gm_b16_8 gm_l2; /* edits */
    GM_STACK_CHECK(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_jekodor((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t4 = gm_l2;
    gm_b0_1 t5 = gm_f_extend_1eek7pr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 120);
        gm_b16_8 t8 = gm_l1;
        gm_trqfvmjtt4sij t9 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_tl7hpf5nlilqq t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 16), t9);
        gm_b0_1 t11 = gm_f_push_0o3323p((void *)NULL, cx, NULL, t7, &t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_add_fix_edits_em0b48a F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* message */
    gm_b16_8 gm_l2; /* edits */
    GM_STACK_CHECK(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_jekodor_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t4 = gm_l2;
    gm_b0_1 t5 = gm_f_extend_1eek7pr_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 120);
        gm_b16_8 t8 = gm_l1;
        gm_trqfvmjtt4sij t9 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_tl7hpf5nlilqq t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 16), t9);
        gm_b0_1 t11 = gm_f_push_0o3323p_sso7d0d((void *)NULL, cx, NULL, t7, &t10);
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
inline __attribute__((aligned(4))) uint8_t gm_f_at_54906rm(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_54906rm F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t3fcbuehh3bs2 t3;
    gm_f_kind_k239kpg((void *)&t3, t2);
    gm_t9qkh0rsooc8d t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t6 = (uint8_t)(t5 == ((uint8_t)8ULL));
    if (t6) {
        gm_t9qkh0rsooc8d t7 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t3) + 8));
        t6 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t7), ((uint8_t *)&t4));
    }
    uint8_t t8 = (uint8_t)(t6);
    gm_t3fcbuehh3bs2 t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)8ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t9 + 8), t4);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_at_kw_p0r3sr9(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_kw_p0r3sr9 F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t3fcbuehh3bs2 t3;
    gm_f_kind_k239kpg((void *)&t3, t2);
    gm_t9qkh0rsooc8d t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t6 = (uint8_t)(t5 == ((uint8_t)2ULL));
    if (t6) {
        gm_t9qkh0rsooc8d t7 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t3) + 8));
        t6 = (uint8_t)gm_eq2ceic3f8rp(((uint8_t *)&t7), ((uint8_t *)&t4));
    }
    uint8_t t8 = (uint8_t)(t6);
    gm_t3fcbuehh3bs2 t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)2ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t9 + 8), t4);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_at_word_18dnh5f(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_word_18dnh5f F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* word */
    gm_b16_8 gm_l2; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 135u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_t3fcbuehh3bs2 gm_l4;
    void * t5 = gm_l0;
    gm_f_nth_c0r2nvs((void *)&gm_l4, t5, ((uint64_t)0ULL));
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            gm_b16_8 t9 = gm_l2;
            gm_b16_8 t10 = gm_l1;
            uint8_t t11 = (gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
            gm_l3 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcuiab49hlgv7g, 173, 58);
    }
gm_lb1:;
    uint8_t t12 = gm_l3;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_box_j4urmed F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k5e1r4pi5oj)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t2;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_box_j4urmed F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_ve8bb01_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k5e1r4pi5oj)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t2;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_bump_q2i40re(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bump_q2i40re F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = gm_f_tok_ai6sc12(t2);
        memmove(((uint8_t *)&F.l1), ((uint8_t *)t3), 48);
    }
    {
        gm_t3fcbuehh3bs2 t4 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l1));
        uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
        uint8_t t6 = (uint8_t)(!(t5 == ((uint8_t)9ULL)));
        gm_t3fcbuehh3bs2 t7;
        GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)9ULL));
        if (t6) {
            void * t8 = gm_l0;
            void * t9 = gm_l0;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 72));
            uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)1ULL), &r11);
            if (o12) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 141, 9);
            uint64_t t13 = r11;
            GM_ST(uint64_t, (((uint8_t *)t8) + 72), t13);
            void * t14 = gm_l0;
            uint32_t t15 = GM_LD(uint32_t, ((((uint8_t *)&F.l1) + 32) + 8));
            GM_ST(uint32_t, (((uint8_t *)t14) + 80), t15);
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
        goto gm_fdone;
    }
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
inline __attribute__((aligned(4))) uint8_t gm_f_eat_const_0ntbpcs(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eat_const_0ntbpcs F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stugmrojdno85));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    uint8_t t4 = gm_f_at_word_18dnh5f(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    gm_tm4pc0emhrv1g t7;
    gm_f_bump_q2i40re((void *)&t7, t6);
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_eat_qmock9g(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eat_qmock9g F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint8_t t4 = gm_f_at_54906rm(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    gm_tm4pc0emhrv1g t7;
    gm_f_bump_q2i40re((void *)&t7, t6);
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3jt8vgk(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3jt8vgk F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_65q32rn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_65q32rn F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atlcs4j(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_atlcs4j F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 72)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dgpnm3t(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dgpnm3t F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ito0pap(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ito0pap F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s801pu6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s801pu6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_expected_5famfb9 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 188u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        gm_tl874t2atnlh3 t4 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t3));
        gm_b16_8 t5 = gm_l1;
        void * t6 = gm_l0;
        gm_t3fcbuehh3bs2 t7;
        gm_f_kind_k239kpg((void *)&t7, t6);
        gm_b16_8 t8 = gm_f_describe_rhl0asi((void *)NULL, cx, NULL, &t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b16_8 t10 = gm_f_format_681ria4((void *)NULL, cx, NULL, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b0_1 t12 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t2, t4, t11);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_expected_5famfb9 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 188u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        gm_tl874t2atnlh3 t4 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t3));
        gm_b16_8 t5 = gm_l1;
        void * t6 = gm_l0;
        gm_t3fcbuehh3bs2 t7;
        gm_f_kind_k239kpg((void *)&t7, t6);
        gm_b16_8 t8 = gm_f_describe_rhl0asi_sso7d0d((void *)NULL, cx, NULL, &t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b16_8 t10 = gm_f_format_681ria4_sso7d0d((void *)NULL, cx, NULL, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b0_1 t12 = gm_f_fail_e5kqpus_sso7d0d((void *)NULL, cx, NULL, t2, t4, t11);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_1eek7pr F;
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
        gm_b0_1 t16 = gm_f_regrow_urfcki5((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 32);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_1eek7pr F;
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
        gm_b0_1 t16 = gm_f_regrow_urfcki5_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 32);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_fail_e5kqpus F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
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
    gm_b0_1 t6 = gm_f_fail_diag_u0q4kp3((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_fail_e5kqpus F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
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
    gm_b0_1 t6 = gm_f_fail_diag_u0q4kp3_sso7d0d((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_681ria4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skprsag8qovlp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljtd2ora02kne), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_681ria4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skprsag8qovlp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljtd2ora02kne), t2);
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
inline __attribute__((aligned(4))) void gm_f_kind_k239kpg(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_k239kpg F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_f_tok_ai6sc12(t2);
    memmove(gm_out, ((uint8_t *)t3), 32);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_leave_rb20u32(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_leave_rb20u32 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 132));
    uint32_t x7 = t4;
    uint32_t r5 = (uint32_t)(x7 - ((uint32_t)1ULL)); bool o6 = r5 > x7;
    if (o6) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 366, 5);
    uint32_t t8 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 132), t8);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_18sm81j(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_18sm81j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_atlcs4j();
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
inline __attribute__((aligned(4))) void gm_f_list_18sm81j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_18sm81j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_atlcs4j();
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
inline __attribute__((aligned(4))) void gm_f_list_3t77g3a(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_3t77g3a F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ito0pap();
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
inline __attribute__((aligned(4))) void gm_f_list_3t77g3a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_3t77g3a F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ito0pap();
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
inline __attribute__((aligned(4))) void gm_f_list_5kg5cjm(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5kg5cjm F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3jt8vgk();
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
inline __attribute__((aligned(4))) void gm_f_list_5kg5cjm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5kg5cjm F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3jt8vgk();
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
inline __attribute__((aligned(4))) void gm_f_list_jekodor(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jekodor F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s801pu6();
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
inline __attribute__((aligned(4))) void gm_f_list_jekodor_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jekodor F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s801pu6();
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
inline __attribute__((aligned(4))) void gm_f_list_mho6jfm(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_mho6jfm F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_65q32rn();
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
inline __attribute__((aligned(4))) void gm_f_list_mho6jfm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_mho6jfm F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_65q32rn();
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
inline __attribute__((aligned(4))) uint32_t gm_f_lo_fp82gt4(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lo_fp82gt4 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tl874t2atnlh3 gm_l1;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t2));
    gm_l1 = t3;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_mk_expr_53qj7nd(void *gm_out, void * a0, const void * a1, gm_cseahvg8v7p0vs a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mk_expr_53qj7nd F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l2; /* at */
    GM_STACK_CHECK_SHALLOW(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = GM_CONV(gm_tl874t2atnlh3, a2);
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_next_id_a7upaf4(t2);
    gm_tl874t2atnlh3 t4 = gm_l2;
    gm_tgred596vnmpr t5 = GM_LD(gm_tgred596vnmpr, ((uint8_t *)&F.l1));
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 92, 0);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 0), t3);
    GM_ST(gm_tgred596vnmpr, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 8), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 80), t4);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint32_t gm_f_next_id_a7upaf4(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_next_id_a7upaf4 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* id */
    void * gm_l2; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 100u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 56));
    uint32_t t4 = GM_LD(uint32_t, ((uint8_t *)t3));
    gm_l1 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 56));
    void * t7 = (void *)((uint8_t *)t6);
    gm_l2 = t7;
    void * t8 = gm_l2;
    void * t9 = gm_l2;
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)t9));
    uint32_t r11; bool o12 = __builtin_add_overflow(t10, ((uint32_t)1ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 375, 5);
    uint32_t t13 = r11;
    GM_ST(uint32_t, ((uint8_t *)t8), t13);
    uint32_t t14 = gm_l1;
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_nth_c0r2nvs(void *gm_out, void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nth_c0r2nvs F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 72));
    uint64_t t7 = gm_l1;
    uint64_t r8; bool o9 = __builtin_add_overflow(t6, t7, &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 130, 70);
    uint64_t t10 = r8;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 8) + 8));
    uint64_t x15 = t12;
    uint64_t r13 = (uint64_t)(x15 - ((uint64_t)1ULL)); bool o14 = r13 > x15;
    if (o14) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 130, 85);
    uint64_t t16 = r13;
    uint64_t t17 = (t10 < t16 ? t10 : t16);
    if ((uintptr_t)t17 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t17, t4, gm_srcuiab49hlgv7g, 130, 62);
    memmove(gm_out, (((uint8_t *)t3) + (uintptr_t)t17 * 48), 32);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_3fgqmcb(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nth_is_3fgqmcb F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* n */
    gm_t9qkh0rsooc8d gm_l2; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_t3fcbuehh3bs2 t4;
    gm_f_nth_c0r2nvs((void *)&t4, t2, t3);
    gm_t9qkh0rsooc8d t5 = gm_l2;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t7 = (uint8_t)(t6 == ((uint8_t)8ULL));
    if (t7) {
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t4) + 8));
        t7 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t8), ((uint8_t *)&t5));
    }
    uint8_t t9 = (uint8_t)(t7);
    gm_t3fcbuehh3bs2 t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t10 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)8ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t10 + 8), t5);
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0o3323p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dgpnm3t();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_58vn30g((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0o3323p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dgpnm3t();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_58vn30g_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9cfi95o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_9cfi95o F;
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
        gm_b16_8 t9 = gm_f_empty_slice_atlcs4j();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_jjvqg83((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)&F.l1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9cfi95o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_9cfi95o F;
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
        gm_b16_8 t9 = gm_f_empty_slice_atlcs4j();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_jjvqg83_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)&F.l1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_aqjeqnr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_aqjeqnr F;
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
        gm_b16_8 t9 = gm_f_empty_slice_3jt8vgk();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hvlnmhb((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_aqjeqnr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_aqjeqnr F;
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
        gm_b16_8 t9 = gm_f_empty_slice_3jt8vgk();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hvlnmhb_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_k96mobn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s801pu6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_urfcki5((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_k96mobn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s801pu6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_urfcki5_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5rtia7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_s5rtia7 F;
    void * gm_l0; /* l */
    gm_t08olq97rscn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_65q32rn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ljd0ph4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5rtia7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_s5rtia7 F;
    void * gm_l0; /* l */
    gm_t08olq97rscn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_65q32rn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ljd0ph4_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vbfukt4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_vbfukt4 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ito0pap();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5u3f7s0((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)&F.l1), 56);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vbfukt4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_vbfukt4 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ito0pap();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5u3f7s0_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)&F.l1), 56);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_58vn30g F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_58vn30g F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5u3f7s0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5u3f7s0 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5u3f7s0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5u3f7s0 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvlnmhb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hvlnmhb F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvlnmhb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hvlnmhb F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_jjvqg83(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_jjvqg83 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_jjvqg83_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_jjvqg83 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ljd0ph4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ljd0ph4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ljd0ph4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ljd0ph4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_urfcki5 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_urfcki5 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_diag_big1nsf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_report_diag_big1nsf F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 136));
    uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 258, 5);
    uint64_t t7 = r5;
    GM_ST(uint64_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 64));
    gm_b0_1 t10 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t9, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_diag_big1nsf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_report_diag_big1nsf F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 136));
    uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 258, 5);
    uint64_t t7 = r5;
    GM_ST(uint64_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 64));
    gm_b0_1 t10 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t9, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_report_djvi2hf F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 136));
    uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 252, 5);
    uint64_t t7 = r5;
    GM_ST(uint64_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 64));
    gm_tl874t2atnlh3 t10 = gm_l1;
    gm_b16_8 t11 = gm_l2;
    gm_b0_1 t12 = gm_f_report_eardf07((void *)NULL, cx, NULL, t9, t10, t11);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_report_djvi2hf F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 136));
    uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 252, 5);
    uint64_t t7 = r5;
    GM_ST(uint64_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 64));
    gm_tl874t2atnlh3 t10 = gm_l1;
    gm_b16_8 t11 = gm_l2;
    gm_b0_1 t12 = gm_f_report_eardf07_sso7d0d((void *)NULL, cx, NULL, t9, t10, t11);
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
inline __attribute__((aligned(4))) gm_cs3cuou245tr5f gm_f_set_restr_p85qqmv(void * a0, gm_cs3cuou245tr5f a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_set_restr_p85qqmv F;
    void * gm_l0; /* p */
    gm_toh0ootodhjue gm_l1; /* r */
    gm_toh0ootodhjue gm_l2; /* old */
    GM_STACK_CHECK_SHALLOW(&F, 45u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_toh0ootodhjue, a1);
    void * t2 = gm_l0;
    gm_toh0ootodhjue t3 = GM_LD(gm_toh0ootodhjue, (((uint8_t *)t2) + 128));
    gm_l2 = t3;
    void * t4 = gm_l0;
    gm_toh0ootodhjue t5 = gm_l1;
    GM_ST(gm_toh0ootodhjue, (((uint8_t *)t4) + 128), t5);
    gm_toh0ootodhjue t6 = gm_l2;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cs3cuou245tr5f, F.ret);
gm_fprop:
    return GM_CONV(gm_cs3cuou245tr5f, F.ret);
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_bm4ll8d(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_bm4ll8d F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_f_tok_ai6sc12(t2);
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t3) + 32));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_from_1sqap0o(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_from_1sqap0o F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK_SHALLOW(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)t2));
    uint32_t t4 = gm_l1;
    void * t5 = gm_l0;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t5) + 80));
    uint32_t t7 = gm_l1;
    uint32_t t8 = (t6 > t7 ? t6 : t7);
    gm_tl874t2atnlh3 t9;
    GM_ST(uint32_t, ((uint8_t *)&t9 + 0), t3);
    GM_ST(uint32_t, ((uint8_t *)&t9 + 4), t4);
    GM_ST(uint32_t, ((uint8_t *)&t9 + 8), t8);
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
}
inline __attribute__((aligned(4))) void * gm_f_tok_ai6sc12(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tok_ai6sc12 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 72));
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 8) + 8));
    uint64_t x11 = t8;
    uint64_t r9 = (uint64_t)(x11 - ((uint64_t)1ULL)); bool o10 = r9 > x11;
    if (o10) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 126, 73);
    uint64_t t12 = r9;
    uint64_t t13 = (t6 < t12 ? t6 : t12);
    if ((uintptr_t)t13 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t13, t4, gm_srcuiab49hlgv7g, 126, 56);
    void * t14 = (void *)(((uint8_t *)t3) + (uintptr_t)t13 * 48);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_optional_error_84lvj6v(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_check_optional_error_84lvj6v F;
    void * gm_l0; /* p */
    void * gm_l1; /* err */
    void * gm_l2; /* ok */
    GM_STACK_CHECK(&F, 600u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l5;
    void * t5 = gm_l1;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)t5) + 8) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)23ULL));
            if (!t7) {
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
        gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 31, 8);
    }
gm_lb1:;
    uint8_t t8 = gm_l5;
    if (t8) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t9 = gm_l1;
        gm_tl874t2atnlh3 t10 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t9) + 80));
        void * t11 = gm_l2;
        gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t11) + 80));
        gm_tl874t2atnlh3 t13 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t10), GM_CONV(gm_cseahvg8v7p0vs, t12)));
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sdfgja91lo79d));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(115));
        gm_t4gut2c9fj1kt t15;
        gm_f_error_s6hn871((void *)&t15, (void *)NULL, cx, NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t15;
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_jekodor((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t16;
    }
    {
        void * t17 = (void *)((uint8_t *)&F.l4);
        void * t18 = gm_l1;
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t18) + 80));
        void * t20 = gm_l1;
        uint32_t t21 = GM_LD(uint32_t, ((((uint8_t *)t20) + 80) + 4));
        void * t22 = gm_l1;
        uint32_t t23 = GM_LD(uint32_t, ((((uint8_t *)t22) + 80) + 4));
        gm_tl874t2atnlh3 t24;
        GM_ST(uint32_t, ((uint8_t *)&t24 + 0), t19);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 4), t21);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 8), t23);
        gm_b16_8 t25;
        GM_ST(void *, (uint8_t *)&t25, (void *)(gm_smooaouqmm8dj));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(1));
        gm_tbgd14esf0jvi t26;
        GM_ST(uint32_t, (uint8_t *)&t26 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t26 + 0), t24);
        GM_ST(gm_b16_8, ((uint8_t *)&t26 + 16), t25);
        gm_b0_1 t27 = gm_f_push_k96mobn((void *)NULL, cx, NULL, t17, &t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t28 = (void *)((uint8_t *)&F.l4);
        void * t29 = gm_l1;
        uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)t29) + 80));
        void * t31 = gm_l1;
        uint32_t t32 = GM_LD(uint32_t, ((((uint8_t *)t31) + 80) + 8));
        void * t33 = gm_l1;
        uint32_t t34 = GM_LD(uint32_t, ((((uint8_t *)t33) + 80) + 8));
        gm_tl874t2atnlh3 t35;
        GM_ST(uint32_t, ((uint8_t *)&t35 + 0), t30);
        GM_ST(uint32_t, ((uint8_t *)&t35 + 4), t32);
        GM_ST(uint32_t, ((uint8_t *)&t35 + 8), t34);
        gm_b16_8 t36;
        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_s1asl1e1tvb0k));
        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(1));
        gm_tbgd14esf0jvi t37;
        GM_ST(uint32_t, (uint8_t *)&t37 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t37 + 0), t35);
        GM_ST(gm_b16_8, ((uint8_t *)&t37 + 16), t36);
        gm_b0_1 t38 = gm_f_push_k96mobn((void *)NULL, cx, NULL, t28, &t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t39 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t40;
    GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sj12hv62faph5));
    GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(60));
    gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
    gm_b0_1 t43 = gm_f_add_fix_edits_em0b48a((void *)NULL, cx, NULL, t39, t40, t42);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t44 = gm_l0;
        gm_b0_1 t45 = gm_f_report_diag_big1nsf((void *)NULL, cx, NULL, t44, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l3)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_optional_error_84lvj6v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_check_optional_error_84lvj6v F;
    void * gm_l0; /* p */
    void * gm_l1; /* err */
    void * gm_l2; /* ok */
    GM_STACK_CHECK(&F, 600u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l5;
    void * t5 = gm_l1;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)t5) + 8) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)23ULL));
            if (!t7) {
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
        gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 31, 8);
    }
gm_lb1:;
    uint8_t t8 = gm_l5;
    if (t8) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t9 = gm_l1;
        gm_tl874t2atnlh3 t10 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t9) + 80));
        void * t11 = gm_l2;
        gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t11) + 80));
        gm_tl874t2atnlh3 t13 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t10), GM_CONV(gm_cseahvg8v7p0vs, t12)));
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sdfgja91lo79d));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(115));
        gm_t4gut2c9fj1kt t15;
        gm_f_error_s6hn871_sso7d0d((void *)&t15, (void *)NULL, cx, NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t15;
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_jekodor_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t16;
    }
    {
        void * t17 = (void *)((uint8_t *)&F.l4);
        void * t18 = gm_l1;
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t18) + 80));
        void * t20 = gm_l1;
        uint32_t t21 = GM_LD(uint32_t, ((((uint8_t *)t20) + 80) + 4));
        void * t22 = gm_l1;
        uint32_t t23 = GM_LD(uint32_t, ((((uint8_t *)t22) + 80) + 4));
        gm_tl874t2atnlh3 t24;
        GM_ST(uint32_t, ((uint8_t *)&t24 + 0), t19);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 4), t21);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 8), t23);
        gm_b16_8 t25;
        GM_ST(void *, (uint8_t *)&t25, (void *)(gm_smooaouqmm8dj));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(1));
        gm_tbgd14esf0jvi t26;
        GM_ST(uint32_t, (uint8_t *)&t26 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t26 + 0), t24);
        GM_ST(gm_b16_8, ((uint8_t *)&t26 + 16), t25);
        gm_b0_1 t27 = gm_f_push_k96mobn_sso7d0d((void *)NULL, cx, NULL, t17, &t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t28 = (void *)((uint8_t *)&F.l4);
        void * t29 = gm_l1;
        uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)t29) + 80));
        void * t31 = gm_l1;
        uint32_t t32 = GM_LD(uint32_t, ((((uint8_t *)t31) + 80) + 8));
        void * t33 = gm_l1;
        uint32_t t34 = GM_LD(uint32_t, ((((uint8_t *)t33) + 80) + 8));
        gm_tl874t2atnlh3 t35;
        GM_ST(uint32_t, ((uint8_t *)&t35 + 0), t30);
        GM_ST(uint32_t, ((uint8_t *)&t35 + 4), t32);
        GM_ST(uint32_t, ((uint8_t *)&t35 + 8), t34);
        gm_b16_8 t36;
        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_s1asl1e1tvb0k));
        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(1));
        gm_tbgd14esf0jvi t37;
        GM_ST(uint32_t, (uint8_t *)&t37 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t37 + 0), t35);
        GM_ST(gm_b16_8, ((uint8_t *)&t37 + 16), t36);
        gm_b0_1 t38 = gm_f_push_k96mobn_sso7d0d((void *)NULL, cx, NULL, t28, &t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t39 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t40;
    GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sj12hv62faph5));
    GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(60));
    gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
    gm_b0_1 t43 = gm_f_add_fix_edits_em0b48a_sso7d0d((void *)NULL, cx, NULL, t39, t40, t42);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t44 = gm_l0;
        gm_b0_1 t45 = gm_f_report_diag_big1nsf_sso7d0d((void *)NULL, cx, NULL, t44, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l3)));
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
extern __attribute__((aligned(4))) uint8_t gm_f_eat_const_0ntbpcs(void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_sig_to_type_3r7l7ih(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fn_sig_to_type_3r7l7ih F;
    void * gm_l0; /* p */
    void * gm_l1; /* sig */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t08olq97rscn3 gm_l8; /* n */
    GM_STACK_CHECK(&F, 657u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_trqfvmjtt4sij t20;
    gm_f_list_3t77g3a((void *)&t20, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t20;
    void * t21 = gm_l1;
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)t21));
    gm_l3 = t22;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t23 = gm_l4;
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t28 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t26) + (uintptr_t)t28 * 56), 56);
                        {
                            {
                                {
                                    {
                                        uint8_t t29 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 24)) != 0);
                                        if (t29) {
                                            goto gm_lb9;
                                        }
                                        gm_l9 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        gm_l9 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 249, 12);
                                }
gm_lb8:;
                                uint8_t t30 = gm_l9;
                                if (!t30) {
                                    goto gm_lb7;
                                }
                                {
                                    {
                                        uint8_t t31 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 32)) != 0);
                                        if (t31) {
                                            goto gm_lb12;
                                        }
                                        gm_l10 = ((uint8_t)1);
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    {
                                        gm_l10 = ((uint8_t)0);
                                        goto gm_lb11;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 249, 33);
                                }
gm_lb11:;
                                uint8_t t32 = gm_l10;
                                if (!t32) {
                                    goto gm_lb7;
                                }
                                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                uint8_t t34 = (t33 > ((uint64_t)0ULL));
                                if (!t34) {
                                    goto gm_lb7;
                                }
                                gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                                gm_l6 = t35;
                                gm_l7 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t36 = gm_l7;
                                        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint8_t t38 = (t36 < t37);
                                        if (!t38) {
                                            goto gm_lb14;
                                        }
                                        {
                                            void * t39 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                            uint64_t t41 = gm_l7;
                                            {
                                                {
                                                    {
                                                        memmove(((uint8_t *)&gm_l8), (((uint8_t *)t39) + (uintptr_t)t41 * 32), 32);
                                                    }
                                                    {
                                                        void * t42 = (void *)((uint8_t *)&F.l2);
                                                        gm_b16_8 t43 = gm_f_empty_slice_65q32rn();
                                                        void * t44 = gm_l0;
                                                        gm_t08olq97rscn3 t45 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l8));
                                                        gm_tl874t2atnlh3 t46 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 16));
                                                        gm_tgred596vnmpr t47;
                                                        memset(&t47, 0, sizeof t47);
                                                        GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)6ULL));
                                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t47 + 8), t45);
                                                        gm_t5si4verbkncp t48;
                                                        gm_f_mk_expr_53qj7nd((void *)&t48, t44, &t47, GM_CONV(gm_cseahvg8v7p0vs, t46));
                                                        void * t49 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &t48);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_tl874t2atnlh3 t50 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 16));
                                                        gm_tf2orqcrphmek t51;
                                                        GM_ST(uint16_t, (uint8_t *)&t51 + 18, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t51 + 20, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t51 + 52, 0);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t43);
                                                        GM_ST(uint8_t, ((uint8_t *)&t51 + 16), ((uint8_t)0));
                                                        GM_ST(uint8_t, ((uint8_t *)&t51 + 17), ((uint8_t)0));
                                                        GM_ST(void *, ((uint8_t *)&t51 + 24), t49);
                                                        GM_ST(void *, ((uint8_t *)&t51 + 32), ((void *)0));
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t51 + 40), t50);
                                                        gm_b0_1 t52 = gm_f_push_vbfukt4((void *)NULL, cx, NULL, t42, &t51);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb17;
                                                }
gm_lb18:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 250, 13);
                                            }
gm_lb17:;
                                        }
gm_lb16:;
                                        uint64_t t53 = gm_l7;
                                        uint64_t t54 = (uint64_t)((uint64_t)t53 + (uint64_t)((uint64_t)1ULL));
                                        gm_l7 = t54;
                                    }
                                }
gm_lb14:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            void * t55 = (void *)((uint8_t *)&F.l2);
                            gm_b0_1 t56 = gm_f_push_vbfukt4((void *)NULL, cx, NULL, t55, &(*(gm_tf2orqcrphmek *)((uint8_t *)&F.l5)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 248, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t57 = gm_l4;
            uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t58;
        }
    }
gm_lb1:;
    void * t59 = gm_l1;
    gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    GM_ST(gm_b16_8, ((uint8_t *)t59), t60);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_sig_to_type_3r7l7ih_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fn_sig_to_type_3r7l7ih F;
    void * gm_l0; /* p */
    void * gm_l1; /* sig */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t08olq97rscn3 gm_l8; /* n */
    GM_STACK_CHECK(&F, 657u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_trqfvmjtt4sij t20;
    gm_f_list_3t77g3a_sso7d0d((void *)&t20, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t20;
    void * t21 = gm_l1;
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)t21));
    gm_l3 = t22;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t23 = gm_l4;
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t28 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t26) + (uintptr_t)t28 * 56), 56);
                        {
                            {
                                {
                                    {
                                        uint8_t t29 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 24)) != 0);
                                        if (t29) {
                                            goto gm_lb9;
                                        }
                                        gm_l9 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        gm_l9 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 249, 12);
                                }
gm_lb8:;
                                uint8_t t30 = gm_l9;
                                if (!t30) {
                                    goto gm_lb7;
                                }
                                {
                                    {
                                        uint8_t t31 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 32)) != 0);
                                        if (t31) {
                                            goto gm_lb12;
                                        }
                                        gm_l10 = ((uint8_t)1);
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    {
                                        gm_l10 = ((uint8_t)0);
                                        goto gm_lb11;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 249, 33);
                                }
gm_lb11:;
                                uint8_t t32 = gm_l10;
                                if (!t32) {
                                    goto gm_lb7;
                                }
                                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                uint8_t t34 = (t33 > ((uint64_t)0ULL));
                                if (!t34) {
                                    goto gm_lb7;
                                }
                                gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                                gm_l6 = t35;
                                gm_l7 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t36 = gm_l7;
                                        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint8_t t38 = (t36 < t37);
                                        if (!t38) {
                                            goto gm_lb14;
                                        }
                                        {
                                            void * t39 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                            uint64_t t41 = gm_l7;
                                            {
                                                {
                                                    {
                                                        memmove(((uint8_t *)&gm_l8), (((uint8_t *)t39) + (uintptr_t)t41 * 32), 32);
                                                    }
                                                    {
                                                        void * t42 = (void *)((uint8_t *)&F.l2);
                                                        gm_b16_8 t43 = gm_f_empty_slice_65q32rn();
                                                        void * t44 = gm_l0;
                                                        gm_t08olq97rscn3 t45 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l8));
                                                        gm_tl874t2atnlh3 t46 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 16));
                                                        gm_tgred596vnmpr t47;
                                                        memset(&t47, 0, sizeof t47);
                                                        GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)6ULL));
                                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t47 + 8), t45);
                                                        gm_t5si4verbkncp t48;
                                                        gm_f_mk_expr_53qj7nd((void *)&t48, t44, &t47, GM_CONV(gm_cseahvg8v7p0vs, t46));
                                                        void * t49 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &t48);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_tl874t2atnlh3 t50 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 16));
                                                        gm_tf2orqcrphmek t51;
                                                        GM_ST(uint16_t, (uint8_t *)&t51 + 18, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t51 + 20, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t51 + 52, 0);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t43);
                                                        GM_ST(uint8_t, ((uint8_t *)&t51 + 16), ((uint8_t)0));
                                                        GM_ST(uint8_t, ((uint8_t *)&t51 + 17), ((uint8_t)0));
                                                        GM_ST(void *, ((uint8_t *)&t51 + 24), t49);
                                                        GM_ST(void *, ((uint8_t *)&t51 + 32), ((void *)0));
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t51 + 40), t50);
                                                        gm_b0_1 t52 = gm_f_push_vbfukt4_sso7d0d((void *)NULL, cx, NULL, t42, &t51);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb17;
                                                }
gm_lb18:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 250, 13);
                                            }
gm_lb17:;
                                        }
gm_lb16:;
                                        uint64_t t53 = gm_l7;
                                        uint64_t t54 = (uint64_t)((uint64_t)t53 + (uint64_t)((uint64_t)1ULL));
                                        gm_l7 = t54;
                                    }
                                }
gm_lb14:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            void * t55 = (void *)((uint8_t *)&F.l2);
                            gm_b0_1 t56 = gm_f_push_vbfukt4_sso7d0d((void *)NULL, cx, NULL, t55, &(*(gm_tf2orqcrphmek *)((uint8_t *)&F.l5)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 248, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t57 = gm_l4;
            uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t58;
        }
    }
gm_lb1:;
    void * t59 = gm_l1;
    gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    GM_ST(gm_b16_8, ((uint8_t *)t59), t60);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_parse_attr_args_16rponu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_attr_args_16rponu F;
    void * gm_l0; /* p */
    gm_toh0ootodhjue gm_l1; /* old */
    GM_STACK_CHECK(&F, 418u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l3;
    gm_t0u0j6voh3loe gm_l4;
    gm_t5asan7c3lidi gm_l5;
    gm_t0u0j6voh3loe gm_l6;
    {
        void * t7 = gm_l0;
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(0));
        gm_t9qkh0rsooc8d t9;
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)62ULL));
        gm_t0u0j6voh3loe t10 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t7, t9, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t10;
        uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
        if (t11) {
        } else {
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
            ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 4));
        void * t13 = gm_l0;
        gm_toh0ootodhjue t14;
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t14 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t14 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t15 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t13, GM_CONV(gm_cs3cuou245tr5f, t14)));
        gm_l1 = t15;
        gm_trqfvmjtt4sij t16;
        gm_f_list_vp1djv1((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_ld6_1;
        }
        F.l2 = t16;
        {
            for (;;) {
                void * t17 = gm_l0;
                gm_t9qkh0rsooc8d t18;
                GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)63ULL));
                uint8_t t19 = gm_f_at_54906rm(t17, t18);
                uint8_t t20 = (uint8_t)!t19;
                if (!t20) {
                    goto gm_lb2;
                }
                {
                    {
                        void * t21 = (void *)((uint8_t *)&F.l2);
                        void * t22 = gm_l0;
                        gm_f_parse_expr_bkb2n6e((void *)&gm_l5, (void *)NULL, cx, NULL, t22);
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                        uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                        if (t23) {
                        } else {
                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld6_1;
                        }
                        gm_b0_1 t24 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t21, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l5) + 8)));
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                    }
                    void * t25 = gm_l0;
                    gm_t9qkh0rsooc8d t26;
                    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)57ULL));
                    uint8_t t27 = gm_f_eat_qmock9g(t25, t26);
                    uint8_t t28 = (uint8_t)!t27;
                    if (t28) {
                        goto gm_lb2;
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
        void * t29 = gm_l0;
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s35hbb2rhhdvv));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(32));
        gm_t9qkh0rsooc8d t31;
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)63ULL));
        gm_t0u0j6voh3loe t32 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t29, t31, t30);
        if (gm_unw.kind) {
            goto gm_ld6_1;
        }
        gm_l6 = t32;
        uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t33) {
        } else {
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld6_1;
        }
        gm_tl874t2atnlh3 t34 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 4));
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_l3 = t35;
    }
    {
        void * t37 = gm_l0;
        gm_toh0ootodhjue t38 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t37) + 128), t38);
    }
    goto gm_ls39;
gm_ld6_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t41 = gm_l0;
        gm_toh0ootodhjue t42 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t41) + 128), t42);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls39:;
gm_lb1:;
    gm_b16_8 t43 = gm_l3;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
    ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 0;
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), t43);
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
inline __attribute__((aligned(4))) void gm_f_parse_attr_args_16rponu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_attr_args_16rponu F;
    void * gm_l0; /* p */
    gm_toh0ootodhjue gm_l1; /* old */
    GM_STACK_CHECK(&F, 418u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l3;
    gm_t0u0j6voh3loe gm_l4;
    gm_t5asan7c3lidi gm_l5;
    gm_t0u0j6voh3loe gm_l6;
    {
        void * t7 = gm_l0;
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(0));
        gm_t9qkh0rsooc8d t9;
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)62ULL));
        gm_t0u0j6voh3loe t10 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t7, t9, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t10;
        uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
        if (t11) {
        } else {
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
            ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 4));
        void * t13 = gm_l0;
        gm_toh0ootodhjue t14;
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t14 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t14 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t15 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t13, GM_CONV(gm_cs3cuou245tr5f, t14)));
        gm_l1 = t15;
        gm_trqfvmjtt4sij t16;
        gm_f_list_vp1djv1_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_ld6_1;
        }
        F.l2 = t16;
        {
            for (;;) {
                void * t17 = gm_l0;
                gm_t9qkh0rsooc8d t18;
                GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)63ULL));
                uint8_t t19 = gm_f_at_54906rm(t17, t18);
                uint8_t t20 = (uint8_t)!t19;
                if (!t20) {
                    goto gm_lb2;
                }
                {
                    {
                        void * t21 = (void *)((uint8_t *)&F.l2);
                        void * t22 = gm_l0;
                        gm_f_parse_expr_bkb2n6e_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t22);
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                        uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                        if (t23) {
                        } else {
                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld6_1;
                        }
                        gm_b0_1 t24 = gm_f_push_d943vgp_sso7d0d((void *)NULL, cx, NULL, t21, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l5) + 8)));
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                    }
                    void * t25 = gm_l0;
                    gm_t9qkh0rsooc8d t26;
                    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)57ULL));
                    uint8_t t27 = gm_f_eat_qmock9g(t25, t26);
                    uint8_t t28 = (uint8_t)!t27;
                    if (t28) {
                        goto gm_lb2;
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
        void * t29 = gm_l0;
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s35hbb2rhhdvv));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(32));
        gm_t9qkh0rsooc8d t31;
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)63ULL));
        gm_t0u0j6voh3loe t32 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t29, t31, t30);
        if (gm_unw.kind) {
            goto gm_ld6_1;
        }
        gm_l6 = t32;
        uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t33) {
        } else {
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld6_1;
        }
        gm_tl874t2atnlh3 t34 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 4));
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_l3 = t35;
    }
    {
        void * t37 = gm_l0;
        gm_toh0ootodhjue t38 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t37) + 128), t38);
    }
    goto gm_ls39;
gm_ld6_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t41 = gm_l0;
        gm_toh0ootodhjue t42 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t41) + 128), t42);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls39:;
gm_lb1:;
    gm_b16_8 t43 = gm_l3;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
    ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 0;
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), t43);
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
inline __attribute__((aligned(4))) void gm_f_parse_attributed_00u9rjp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_parse_attributed_00u9rjp F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* mode */
    uint32_t gm_l2; /* start */
    gm_b16_8 gm_l3; /* attrs */
    GM_STACK_CHECK(&F, 452u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tt7ek1a8bopcl gm_l5;
    gm_t5asan7c3lidi gm_l6;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l2 = t3;
    {
        void * t4 = gm_l0;
        gm_f_parse_attrs_imvfdlq((void *)&gm_l5, (void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t5) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
    gm_l3 = t6;
    {
        void * t7 = gm_l0;
        gm_t9qkh0rsooc8d t8 = gm_l1;
        gm_f_parse_type_operand_7guq29a((void *)&gm_l6, (void *)NULL, cx, NULL, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t9) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l6) + 8), 96);
    }
    {
        void * t10 = gm_l0;
        gm_b16_8 t11 = gm_l3;
        void * t12 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tpe1hv3fekn05 t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t11);
        GM_ST(void *, ((uint8_t *)&t13 + 16), t12);
        void * t14 = gm_l0;
        uint32_t t15 = gm_l2;
        gm_tgred596vnmpr t16;
        memset(&t16, 0, sizeof t16);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)34ULL));
        GM_ST(gm_tpe1hv3fekn05, ((uint8_t *)&t16 + 8), t13);
        gm_tl874t2atnlh3 t17 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t14, t15));
        gm_t5si4verbkncp t18;
        gm_f_mk_expr_53qj7nd((void *)&t18, t10, &t16, GM_CONV(gm_cseahvg8v7p0vs, t17));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t18);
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
inline __attribute__((aligned(4))) void gm_f_parse_attributed_00u9rjp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_parse_attributed_00u9rjp F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* mode */
    uint32_t gm_l2; /* start */
    gm_b16_8 gm_l3; /* attrs */
    GM_STACK_CHECK(&F, 452u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tt7ek1a8bopcl gm_l5;
    gm_t5asan7c3lidi gm_l6;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l2 = t3;
    {
        void * t4 = gm_l0;
        gm_f_parse_attrs_imvfdlq_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t5) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
    gm_l3 = t6;
    {
        void * t7 = gm_l0;
        gm_t9qkh0rsooc8d t8 = gm_l1;
        gm_f_parse_type_operand_7guq29a_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t9) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l6) + 8), 96);
    }
    {
        void * t10 = gm_l0;
        gm_b16_8 t11 = gm_l3;
        void * t12 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tpe1hv3fekn05 t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t11);
        GM_ST(void *, ((uint8_t *)&t13 + 16), t12);
        void * t14 = gm_l0;
        uint32_t t15 = gm_l2;
        gm_tgred596vnmpr t16;
        memset(&t16, 0, sizeof t16);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)34ULL));
        GM_ST(gm_tpe1hv3fekn05, ((uint8_t *)&t16 + 8), t13);
        gm_tl874t2atnlh3 t17 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t14, t15));
        gm_t5si4verbkncp t18;
        gm_f_mk_expr_53qj7nd((void *)&t18, t10, &t16, GM_CONV(gm_cseahvg8v7p0vs, t17));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t18);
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
inline __attribute__((aligned(4))) void gm_f_parse_attrs_imvfdlq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_attrs_imvfdlq F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l2; /* sym */
    gm_th2lqbo77pvsc gm_l4; /* args */
    GM_STACK_CHECK(&F, 486u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3fcbuehh3bs2 gm_l5;
    gm_tt7ek1a8bopcl gm_l6;
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_18sm81j((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t5;
    }
    {
        for (;;) {
            void * t6 = gm_l0;
            gm_f_kind_k239kpg((void *)&gm_l5, t6);
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)7ULL));
            if (!t8) {
                goto gm_lb1;
            }
            gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
            gm_l2 = t9;
            {
                {
                    void * t10 = gm_l0;
                    gm_f_bump_q2i40re((void *)&F.l3, t10);
                }
                gm_b16_8 t11 = gm_l2;
                gm_b16_8 t12;
                GM_ST(void *, (uint8_t *)&t12, (void *)(gm_suuv0qpi4v4e4));
                GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(7));
                uint8_t t13 = (gm_eq0iqiubfm7e(((uint8_t *)&t11), ((uint8_t *)&t12)));
                if (t13) {
                    void * t14 = gm_l0;
                    gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l3) + 32));
                    gm_b16_8 t16;
                    GM_ST(void *, (uint8_t *)&t16, (void *)(gm_scj5t5gs5kk59));
                    GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(77));
                    gm_b0_1 t17 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t14, t15, t16);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    memset(&gm_l4, 0, sizeof gm_l4);
                }
                void * t18 = gm_l0;
                gm_t9qkh0rsooc8d t19;
                GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)62ULL));
                uint8_t t20 = gm_f_at_54906rm(t18, t19);
                if (t20) {
                    {
                        void * t21 = gm_l0;
                        gm_f_parse_attr_args_16rponu((void *)&gm_l6, (void *)NULL, cx, NULL, t21);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t22 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                    if (t22) {
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
                        ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 8));
                        GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l4), t23);
                        ((uint8_t *)&gm_l4)[16] = 1;
                    }
                }
                {
                    void * t24 = (void *)((uint8_t *)&F.l1);
                    gm_b16_8 t25 = gm_l2;
                    gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l3) + 32));
                    gm_t08olq97rscn3 t27;
                    GM_ST(uint32_t, (uint8_t *)&t27 + 28, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t25);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t27 + 16), t26);
                    void * t28 = gm_l0;
                    uint32_t t29 = GM_LD(uint32_t, ((((uint8_t *)&F.l3) + 32) + 4));
                    gm_th2lqbo77pvsc t30 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l4));
                    gm_tl874t2atnlh3 t31 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t28, t29));
                    gm_tkacitepg5fk0 t32;
                    GM_ST(uint32_t, (uint8_t *)&t32 + 68, 0);
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t32 + 0), t27);
                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t32 + 32), t30);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t32 + 56), t31);
                    gm_b0_1 t33 = gm_f_push_9cfi95o((void *)NULL, cx, NULL, t24, &t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), t34);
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
inline __attribute__((aligned(4))) void gm_f_parse_attrs_imvfdlq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_attrs_imvfdlq F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l2; /* sym */
    gm_th2lqbo77pvsc gm_l4; /* args */
    GM_STACK_CHECK(&F, 486u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3fcbuehh3bs2 gm_l5;
    gm_tt7ek1a8bopcl gm_l6;
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_18sm81j_sso7d0d((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t5;
    }
    {
        for (;;) {
            void * t6 = gm_l0;
            gm_f_kind_k239kpg((void *)&gm_l5, t6);
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)7ULL));
            if (!t8) {
                goto gm_lb1;
            }
            gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
            gm_l2 = t9;
            {
                {
                    void * t10 = gm_l0;
                    gm_f_bump_q2i40re((void *)&F.l3, t10);
                }
                gm_b16_8 t11 = gm_l2;
                gm_b16_8 t12;
                GM_ST(void *, (uint8_t *)&t12, (void *)(gm_suuv0qpi4v4e4));
                GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(7));
                uint8_t t13 = (gm_eq0iqiubfm7e(((uint8_t *)&t11), ((uint8_t *)&t12)));
                if (t13) {
                    void * t14 = gm_l0;
                    gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l3) + 32));
                    gm_b16_8 t16;
                    GM_ST(void *, (uint8_t *)&t16, (void *)(gm_scj5t5gs5kk59));
                    GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(77));
                    gm_b0_1 t17 = gm_f_report_djvi2hf_sso7d0d((void *)NULL, cx, NULL, t14, t15, t16);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    memset(&gm_l4, 0, sizeof gm_l4);
                }
                void * t18 = gm_l0;
                gm_t9qkh0rsooc8d t19;
                GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)62ULL));
                uint8_t t20 = gm_f_at_54906rm(t18, t19);
                if (t20) {
                    {
                        void * t21 = gm_l0;
                        gm_f_parse_attr_args_16rponu_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t21);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t22 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                    if (t22) {
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
                        ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 8));
                        GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l4), t23);
                        ((uint8_t *)&gm_l4)[16] = 1;
                    }
                }
                {
                    void * t24 = (void *)((uint8_t *)&F.l1);
                    gm_b16_8 t25 = gm_l2;
                    gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l3) + 32));
                    gm_t08olq97rscn3 t27;
                    GM_ST(uint32_t, (uint8_t *)&t27 + 28, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t25);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t27 + 16), t26);
                    void * t28 = gm_l0;
                    uint32_t t29 = GM_LD(uint32_t, ((((uint8_t *)&F.l3) + 32) + 4));
                    gm_th2lqbo77pvsc t30 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l4));
                    gm_tl874t2atnlh3 t31 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t28, t29));
                    gm_tkacitepg5fk0 t32;
                    GM_ST(uint32_t, (uint8_t *)&t32 + 68, 0);
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t32 + 0), t27);
                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t32 + 32), t30);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t32 + 56), t31);
                    gm_b0_1 t33 = gm_f_push_9cfi95o_sso7d0d((void *)NULL, cx, NULL, t24, &t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), t34);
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
inline __attribute__((aligned(4))) void gm_f_parse_cont_type_ljmco4q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_cont_type_ljmco4q F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK(&F, 530u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l3;
    gm_t0u0j6voh3loe gm_l4;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    {
        void * t4 = gm_l0;
        gm_tm4pc0emhrv1g t5;
        gm_f_bump_q2i40re((void *)&t5, t4);
    }
    {
        void * t6 = gm_l0;
        gm_tm4pc0emhrv1g t7;
        gm_f_bump_q2i40re((void *)&t7, t6);
    }
    {
        void * t8 = gm_l0;
        gm_toh0ootodhjue t9;
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t9 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t9 + 2), ((uint8_t)0));
        gm_f_parse_type_in_bvi7uav((void *)&gm_l3, (void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t10) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 8), 96);
    }
    void * t11 = gm_l0;
    gm_b16_8 t12;
    GM_ST(void *, (uint8_t *)&t12, (void *)(gm_st803nqm7iok0));
    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(16));
    gm_t9qkh0rsooc8d t13;
    GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)63ULL));
    gm_t0u0j6voh3loe t14 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t11, t13, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t14;
    uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t15) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t16 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 4));
    {
        void * t17 = gm_l0;
        void * t18 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t19 = gm_l0;
        uint32_t t20 = gm_l1;
        gm_tgred596vnmpr t21;
        memset(&t21, 0, sizeof t21);
        GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)30ULL));
        GM_ST(void *, ((uint8_t *)&t21 + 8), t18);
        gm_tl874t2atnlh3 t22 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t19, t20));
        gm_t5si4verbkncp t23;
        gm_f_mk_expr_53qj7nd((void *)&t23, t17, &t21, GM_CONV(gm_cseahvg8v7p0vs, t22));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t23);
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
inline __attribute__((aligned(4))) void gm_f_parse_cont_type_ljmco4q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_cont_type_ljmco4q F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK(&F, 530u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l3;
    gm_t0u0j6voh3loe gm_l4;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    {
        void * t4 = gm_l0;
        gm_tm4pc0emhrv1g t5;
        gm_f_bump_q2i40re((void *)&t5, t4);
    }
    {
        void * t6 = gm_l0;
        gm_tm4pc0emhrv1g t7;
        gm_f_bump_q2i40re((void *)&t7, t6);
    }
    {
        void * t8 = gm_l0;
        gm_toh0ootodhjue t9;
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t9 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t9 + 2), ((uint8_t)0));
        gm_f_parse_type_in_bvi7uav_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t10) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 8), 96);
    }
    void * t11 = gm_l0;
    gm_b16_8 t12;
    GM_ST(void *, (uint8_t *)&t12, (void *)(gm_st803nqm7iok0));
    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(16));
    gm_t9qkh0rsooc8d t13;
    GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)63ULL));
    gm_t0u0j6voh3loe t14 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t11, t13, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t14;
    uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t15) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t16 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 4));
    {
        void * t17 = gm_l0;
        void * t18 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t19 = gm_l0;
        uint32_t t20 = gm_l1;
        gm_tgred596vnmpr t21;
        memset(&t21, 0, sizeof t21);
        GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)30ULL));
        GM_ST(void *, ((uint8_t *)&t21 + 8), t18);
        gm_tl874t2atnlh3 t22 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t19, t20));
        gm_t5si4verbkncp t23;
        gm_f_mk_expr_53qj7nd((void *)&t23, t17, &t21, GM_CONV(gm_cseahvg8v7p0vs, t22));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t23);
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
inline __attribute__((aligned(4))) void gm_f_parse_fn_body_09mp5ir(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_fn_body_09mp5ir F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 423u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toc4mrkn2e7o9 gm_l3;
    gm_t5asan7c3lidi gm_l4;
    void * t4 = gm_l0;
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)60ULL));
    uint8_t t6 = gm_f_eat_qmock9g(t4, t5);
    uint8_t t7 = (uint8_t)!t6;
    if (t7) {
        {
            void * t8 = gm_l0;
            gm_f_parse_block_tpg3f1i((void *)&gm_l3, (void *)NULL, cx, NULL, t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t9) {
        } else {
            memset(&(*(gm_tihhqadak7gf3 *)gm_out), 0, sizeof (*(gm_tihhqadak7gf3 *)gm_out));
            ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            gm_t79rbdv4rafe5 t10 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l3) + 8));
            gm_tapdr2ag17fh7 t11;
            GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t11 + 8), t10);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out))[0] = 0;
            GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 8), t11);
            goto gm_fdone;
        }
    }
    {
        void * t12 = gm_l0;
        gm_f_parse_body_ceee9qv((void *)&gm_l4, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t13) {
    } else {
        memset(&(*(gm_tihhqadak7gf3 *)gm_out), 0, sizeof (*(gm_tihhqadak7gf3 *)gm_out));
        ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l1), (((uint8_t *)&gm_l4) + 8), 96);
    }
    {
        {
            uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)&F.l1) + 8) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)43ULL));
            if (!t15) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((((uint8_t *)&F.l1) + 8) + 8), 40);
            }
            {
                gm_t79rbdv4rafe5 t16 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l2));
                gm_tapdr2ag17fh7 t17;
                GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t17 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)0ULL));
                GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t17 + 8), t16);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out))[0] = 0;
                GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 8), t17);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t18 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tapdr2ag17fh7 t19;
        memset(&t19, 0, sizeof t19);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t19 + 8), t18);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out))[0] = 0;
        GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 8), t19);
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
inline __attribute__((aligned(4))) void gm_f_parse_fn_body_09mp5ir_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_fn_body_09mp5ir F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 423u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toc4mrkn2e7o9 gm_l3;
    gm_t5asan7c3lidi gm_l4;
    void * t4 = gm_l0;
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)60ULL));
    uint8_t t6 = gm_f_eat_qmock9g(t4, t5);
    uint8_t t7 = (uint8_t)!t6;
    if (t7) {
        {
            void * t8 = gm_l0;
            gm_f_parse_block_tpg3f1i_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t9) {
        } else {
            memset(&(*(gm_tihhqadak7gf3 *)gm_out), 0, sizeof (*(gm_tihhqadak7gf3 *)gm_out));
            ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            gm_t79rbdv4rafe5 t10 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l3) + 8));
            gm_tapdr2ag17fh7 t11;
            GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t11 + 8), t10);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out))[0] = 0;
            GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 8), t11);
            goto gm_fdone;
        }
    }
    {
        void * t12 = gm_l0;
        gm_f_parse_body_ceee9qv_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t13) {
    } else {
        memset(&(*(gm_tihhqadak7gf3 *)gm_out), 0, sizeof (*(gm_tihhqadak7gf3 *)gm_out));
        ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l1), (((uint8_t *)&gm_l4) + 8), 96);
    }
    {
        {
            uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)&F.l1) + 8) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)43ULL));
            if (!t15) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((((uint8_t *)&F.l1) + 8) + 8), 40);
            }
            {
                gm_t79rbdv4rafe5 t16 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l2));
                gm_tapdr2ag17fh7 t17;
                GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t17 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)0ULL));
                GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t17 + 8), t16);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out))[0] = 0;
                GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 8), t17);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t18 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tapdr2ag17fh7 t19;
        memset(&t19, 0, sizeof t19);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t19 + 8), t18);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out))[0] = 0;
        GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&(*(gm_tihhqadak7gf3 *)gm_out) + 8), t19);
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
__attribute__((aligned(4))) void gm_f_parse_fn_expr_c9357a4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_fn_expr_c9357a4 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_b16_8 gm_l3; /* where_ */
    uint8_t gm_l4; /* is_lit */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_tl874t2atnlh3 gm_l10; /* whole */
    GM_STACK_CHECK(&F, 1219u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdmdfjrg7d59n gm_l11;
    gm_tt7ek1a8bopcl gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    void * t7 = gm_l0;
    uint32_t t8 = gm_f_lo_fp82gt4(t7);
    gm_l1 = t8;
    {
        void * t9 = gm_l0;
        gm_f_parse_fn_sig_fecr4sl((void *)&gm_l11, (void *)NULL, cx, NULL, t9, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t10) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l11) + 8), 72);
    }
    {
        void * t11 = gm_l0;
        gm_f_parse_where_opt_a5p2ja6((void *)&gm_l12, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t12) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
    gm_l3 = t13;
    void * t14 = gm_l0;
    gm_t9qkh0rsooc8d t15;
    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)60ULL));
    uint8_t t16 = gm_f_at_54906rm(t14, t15);
    if (t16) {
        gm_l13 = ((uint8_t)1);
    } else {
        void * t17 = gm_l0;
        gm_t9qkh0rsooc8d t18;
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)66ULL));
        uint8_t t19 = gm_f_at_54906rm(t17, t18);
        if (t19) {
            void * t20 = gm_l0;
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t20) + 128));
            uint8_t t22 = (uint8_t)!t21;
            gm_l14 = t22;
        } else {
            gm_l14 = ((uint8_t)0);
        }
        uint8_t t23 = gm_l14;
        gm_l13 = t23;
    }
    uint8_t t24 = gm_l13;
    gm_l4 = t24;
    uint8_t t25 = gm_l4;
    uint8_t t26 = (uint8_t)!t25;
    if (t26) {
        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t28 = (t27 > ((uint64_t)0ULL));
        if (t28) {
            void * t29 = gm_l0;
            gm_b16_8 t30;
            GM_ST(void *, (uint8_t *)&t30, (void *)(gm_suatl193icom4));
            GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(40));
            gm_b0_1 t31 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t29, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        void * t32 = gm_l0;
        void * t33 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t34 = gm_f_fn_sig_to_type_3r7l7ih((void *)NULL, cx, NULL, t32, t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t35 = gm_l0;
            void * t36 = gm_f_new_48hbqcm((void *)NULL, cx, NULL, &(*(gm_tlivgedjs5ps3 *)((uint8_t *)&F.l2)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kgavgn2qgr2)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t37 = gm_l0;
            uint32_t t38 = gm_l1;
            gm_tgred596vnmpr t39;
            memset(&t39, 0, sizeof t39);
            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)29ULL));
            GM_ST(void *, ((uint8_t *)&t39 + 8), t36);
            gm_tl874t2atnlh3 t40 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t37, t38));
            gm_t5si4verbkncp t41;
            gm_f_mk_expr_53qj7nd((void *)&t41, t35, &t39, GM_CONV(gm_cseahvg8v7p0vs, t40));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t41);
            goto gm_fdone;
        }
    }
    gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_l5 = t42;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t43 = gm_l6;
            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t45 = (t43 < t44);
            if (!t45) {
                goto gm_lb1;
            }
            {
                void * t46 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t48 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)t46) + (uintptr_t)t48 * 56), 56);
                        uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                        uint8_t t50 = ((t49 == ((uint64_t)0ULL)));
                        if (t50) {
                            void * t51 = gm_l0;
                            gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l7) + 40));
                            gm_b16_8 t53;
                            GM_ST(void *, (uint8_t *)&t53, (void *)(gm_sud6d85d454o1));
                            GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(41));
                            gm_b0_1 t54 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t51, t52, t53);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 225, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t55 = gm_l6;
            uint64_t t56 = (uint64_t)((uint64_t)t55 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t56;
        }
    }
gm_lb1:;
    {
        void * t57 = gm_l0;
        memmove(((uint8_t *)&F.l8), (((uint8_t *)t57) + 88), 40);
    }
    {
        void * t58 = gm_l0;
        gm_trqfvmjtt4sij t59;
        gm_f_list_epvducg((void *)&t59, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t58) + 88), t59);
    }
    {
        void * t60 = gm_l0;
        gm_f_parse_fn_body_09mp5ir((void *)&F.l9, (void *)NULL, cx, NULL, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t61 = gm_l0;
        memmove((((uint8_t *)t61) + 88), ((uint8_t *)&F.l8), 40);
    }
    void * t62 = gm_l0;
    uint32_t t63 = gm_l1;
    gm_tl874t2atnlh3 t64 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t62, t63));
    gm_l10 = t64;
    {
        void * t65 = gm_l0;
        gm_b16_8 t66 = gm_l3;
        uint8_t t67 = (uint8_t)!((((uint8_t *)&F.l9))[0] != 0);
        gm_tlivgedjs5ps3 t68 = GM_LD(gm_tlivgedjs5ps3, ((uint8_t *)&F.l2));
        if (t67) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_tl874t2atnlh3 t69 = gm_l10;
        gm_tapdr2ag17fh7 t70 = GM_LD(gm_tapdr2ag17fh7, (((uint8_t *)&F.l9) + 8));
        gm_t0kv05e068jrn t71;
        GM_ST(uint32_t, (uint8_t *)&t71 + 148, 0);
        GM_ST(gm_tlivgedjs5ps3, ((uint8_t *)&t71 + 0), t68);
        GM_ST(gm_b16_8, ((uint8_t *)&t71 + 72), t66);
        GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&t71 + 88), t70);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t71 + 136), t69);
        void * t72 = gm_f_new_cnt7p5u((void *)NULL, cx, NULL, &t71, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kvcs84tuhj5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t73 = gm_l10;
        gm_tgred596vnmpr t74;
        memset(&t74, 0, sizeof t74);
        GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)35ULL));
        GM_ST(void *, ((uint8_t *)&t74 + 8), t72);
        gm_t5si4verbkncp t75;
        gm_f_mk_expr_53qj7nd((void *)&t75, t65, &t74, GM_CONV(gm_cseahvg8v7p0vs, t73));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t75);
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
__attribute__((aligned(4))) void gm_f_parse_fn_expr_c9357a4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_fn_expr_c9357a4 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_b16_8 gm_l3; /* where_ */
    uint8_t gm_l4; /* is_lit */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_tl874t2atnlh3 gm_l10; /* whole */
    GM_STACK_CHECK(&F, 1219u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdmdfjrg7d59n gm_l11;
    gm_tt7ek1a8bopcl gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    void * t7 = gm_l0;
    uint32_t t8 = gm_f_lo_fp82gt4(t7);
    gm_l1 = t8;
    {
        void * t9 = gm_l0;
        gm_f_parse_fn_sig_fecr4sl_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t9, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t10) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l11) + 8), 72);
    }
    {
        void * t11 = gm_l0;
        gm_f_parse_where_opt_a5p2ja6_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t12) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
    gm_l3 = t13;
    void * t14 = gm_l0;
    gm_t9qkh0rsooc8d t15;
    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)60ULL));
    uint8_t t16 = gm_f_at_54906rm(t14, t15);
    if (t16) {
        gm_l13 = ((uint8_t)1);
    } else {
        void * t17 = gm_l0;
        gm_t9qkh0rsooc8d t18;
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)66ULL));
        uint8_t t19 = gm_f_at_54906rm(t17, t18);
        if (t19) {
            void * t20 = gm_l0;
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t20) + 128));
            uint8_t t22 = (uint8_t)!t21;
            gm_l14 = t22;
        } else {
            gm_l14 = ((uint8_t)0);
        }
        uint8_t t23 = gm_l14;
        gm_l13 = t23;
    }
    uint8_t t24 = gm_l13;
    gm_l4 = t24;
    uint8_t t25 = gm_l4;
    uint8_t t26 = (uint8_t)!t25;
    if (t26) {
        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t28 = (t27 > ((uint64_t)0ULL));
        if (t28) {
            void * t29 = gm_l0;
            gm_b16_8 t30;
            GM_ST(void *, (uint8_t *)&t30, (void *)(gm_suatl193icom4));
            GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(40));
            gm_b0_1 t31 = gm_f_expected_5famfb9_sso7d0d((void *)NULL, cx, NULL, t29, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        void * t32 = gm_l0;
        void * t33 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t34 = gm_f_fn_sig_to_type_3r7l7ih_sso7d0d((void *)NULL, cx, NULL, t32, t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t35 = gm_l0;
            void * t36 = gm_f_new_48hbqcm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tlivgedjs5ps3 *)((uint8_t *)&F.l2)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kgavgn2qgr2)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t37 = gm_l0;
            uint32_t t38 = gm_l1;
            gm_tgred596vnmpr t39;
            memset(&t39, 0, sizeof t39);
            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)29ULL));
            GM_ST(void *, ((uint8_t *)&t39 + 8), t36);
            gm_tl874t2atnlh3 t40 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t37, t38));
            gm_t5si4verbkncp t41;
            gm_f_mk_expr_53qj7nd((void *)&t41, t35, &t39, GM_CONV(gm_cseahvg8v7p0vs, t40));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t41);
            goto gm_fdone;
        }
    }
    gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_l5 = t42;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t43 = gm_l6;
            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t45 = (t43 < t44);
            if (!t45) {
                goto gm_lb1;
            }
            {
                void * t46 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t48 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)t46) + (uintptr_t)t48 * 56), 56);
                        uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                        uint8_t t50 = ((t49 == ((uint64_t)0ULL)));
                        if (t50) {
                            void * t51 = gm_l0;
                            gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l7) + 40));
                            gm_b16_8 t53;
                            GM_ST(void *, (uint8_t *)&t53, (void *)(gm_sud6d85d454o1));
                            GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(41));
                            gm_b0_1 t54 = gm_f_report_djvi2hf_sso7d0d((void *)NULL, cx, NULL, t51, t52, t53);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 225, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t55 = gm_l6;
            uint64_t t56 = (uint64_t)((uint64_t)t55 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t56;
        }
    }
gm_lb1:;
    {
        void * t57 = gm_l0;
        memmove(((uint8_t *)&F.l8), (((uint8_t *)t57) + 88), 40);
    }
    {
        void * t58 = gm_l0;
        gm_trqfvmjtt4sij t59;
        gm_f_list_epvducg_sso7d0d((void *)&t59, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t58) + 88), t59);
    }
    {
        void * t60 = gm_l0;
        gm_f_parse_fn_body_09mp5ir_sso7d0d((void *)&F.l9, (void *)NULL, cx, NULL, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t61 = gm_l0;
        memmove((((uint8_t *)t61) + 88), ((uint8_t *)&F.l8), 40);
    }
    void * t62 = gm_l0;
    uint32_t t63 = gm_l1;
    gm_tl874t2atnlh3 t64 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t62, t63));
    gm_l10 = t64;
    {
        void * t65 = gm_l0;
        gm_b16_8 t66 = gm_l3;
        uint8_t t67 = (uint8_t)!((((uint8_t *)&F.l9))[0] != 0);
        gm_tlivgedjs5ps3 t68 = GM_LD(gm_tlivgedjs5ps3, ((uint8_t *)&F.l2));
        if (t67) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_tl874t2atnlh3 t69 = gm_l10;
        gm_tapdr2ag17fh7 t70 = GM_LD(gm_tapdr2ag17fh7, (((uint8_t *)&F.l9) + 8));
        gm_t0kv05e068jrn t71;
        GM_ST(uint32_t, (uint8_t *)&t71 + 148, 0);
        GM_ST(gm_tlivgedjs5ps3, ((uint8_t *)&t71 + 0), t68);
        GM_ST(gm_b16_8, ((uint8_t *)&t71 + 72), t66);
        GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&t71 + 88), t70);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t71 + 136), t69);
        void * t72 = gm_f_new_cnt7p5u_sso7d0d((void *)NULL, cx, NULL, &t71, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kvcs84tuhj5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t73 = gm_l10;
        gm_tgred596vnmpr t74;
        memset(&t74, 0, sizeof t74);
        GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)35ULL));
        GM_ST(void *, ((uint8_t *)&t74 + 8), t72);
        gm_t5si4verbkncp t75;
        gm_f_mk_expr_53qj7nd((void *)&t75, t65, &t74, GM_CONV(gm_cseahvg8v7p0vs, t73));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t75);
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
inline __attribute__((aligned(4))) void gm_f_parse_fn_sig_fecr4sl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_parse_fn_sig_fecr4sl F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* is_foreign */
    uint32_t gm_l2; /* start */
    gm_th2lqbo77pvsc gm_l3; /* params */
    void * gm_l4; /* ret */
    gm_th2lqbo77pvsc gm_l5; /* effects */
    GM_STACK_CHECK(&F, 580u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t0u0j6voh3loe gm_l6;
    gm_t0u0j6voh3loe gm_l7;
    gm_thk954m1ol1ig gm_l8;
    gm_t5asan7c3lidi gm_l9;
    gm_thk954m1ol1ig gm_l10;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l2 = t3;
    void * t4 = gm_l0;
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(0));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)11ULL));
    gm_t0u0j6voh3loe t7 = gm_f_expect_kw_7kbmp0i((void *)NULL, cx, NULL, t4, t6, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t7;
    uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t8) {
    } else {
        memset(&(*(gm_tdmdfjrg7d59n *)gm_out), 0, sizeof (*(gm_tdmdfjrg7d59n *)gm_out));
        ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t9 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 4));
    void * t10 = gm_l0;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_slgf61fmeeof0));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(27));
    gm_t9qkh0rsooc8d t12;
    GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)62ULL));
    gm_t0u0j6voh3loe t13 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t10, t12, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t13;
    uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t14) {
    } else {
        memset(&(*(gm_tdmdfjrg7d59n *)gm_out), 0, sizeof (*(gm_tdmdfjrg7d59n *)gm_out));
        ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 4));
    {
        void * t16 = gm_l0;
        gm_f_parse_params_3g43t5f((void *)&gm_l8, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t17) {
    } else {
        memset(&(*(gm_tdmdfjrg7d59n *)gm_out), 0, sizeof (*(gm_tdmdfjrg7d59n *)gm_out));
        ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l8) + 8), 24);
    }
    gm_l4 = ((void *)0);
    void * t18 = gm_l0;
    gm_t9qkh0rsooc8d t19;
    GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)61ULL));
    uint8_t t20 = gm_f_eat_qmock9g(t18, t19);
    if (t20) {
        {
            void * t21 = gm_l0;
            gm_f_parse_type_2m93dtq((void *)&gm_l9, (void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t22 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
        if (t22) {
        } else {
            memset(&(*(gm_tdmdfjrg7d59n *)gm_out), 0, sizeof (*(gm_tdmdfjrg7d59n *)gm_out));
            ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t23 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l9) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t23;
        }
    }
    {
        void * t24 = gm_l0;
        uint8_t t25 = gm_l1;
        gm_f_parse_needs_opt_8lp1u45((void *)&gm_l10, (void *)NULL, cx, NULL, t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t26 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t26) {
    } else {
        memset(&(*(gm_tdmdfjrg7d59n *)gm_out), 0, sizeof (*(gm_tdmdfjrg7d59n *)gm_out));
        ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l5), (((uint8_t *)&gm_l10) + 8), 24);
    }
    {
        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
        void * t29 = gm_l4;
        void * t30 = gm_l0;
        uint32_t t31 = gm_l2;
        gm_th2lqbo77pvsc t32 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l5));
        gm_tl874t2atnlh3 t33 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t30, t31));
        gm_tlivgedjs5ps3 t34;
        GM_ST(uint8_t, (uint8_t *)&t34 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t34 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t34 + 20, 0);
        GM_ST(uint32_t, (uint8_t *)&t34 + 68, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t27);
        GM_ST(uint8_t, ((uint8_t *)&t34 + 16), t28);
        GM_ST(void *, ((uint8_t *)&t34 + 24), t29);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t34 + 32), t32);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t34 + 56), t33);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 0;
        GM_ST(gm_tlivgedjs5ps3, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), t34);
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
inline __attribute__((aligned(4))) void gm_f_parse_fn_sig_fecr4sl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_parse_fn_sig_fecr4sl F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* is_foreign */
    uint32_t gm_l2; /* start */
    gm_th2lqbo77pvsc gm_l3; /* params */
    void * gm_l4; /* ret */
    gm_th2lqbo77pvsc gm_l5; /* effects */
    GM_STACK_CHECK(&F, 580u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t0u0j6voh3loe gm_l6;
    gm_t0u0j6voh3loe gm_l7;
    gm_thk954m1ol1ig gm_l8;
    gm_t5asan7c3lidi gm_l9;
    gm_thk954m1ol1ig gm_l10;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l2 = t3;
    void * t4 = gm_l0;
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(0));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)11ULL));
    gm_t0u0j6voh3loe t7 = gm_f_expect_kw_7kbmp0i_sso7d0d((void *)NULL, cx, NULL, t4, t6, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t7;
    uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t8) {
    } else {
        memset(&(*(gm_tdmdfjrg7d59n *)gm_out), 0, sizeof (*(gm_tdmdfjrg7d59n *)gm_out));
        ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t9 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 4));
    void * t10 = gm_l0;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_slgf61fmeeof0));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(27));
    gm_t9qkh0rsooc8d t12;
    GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)62ULL));
    gm_t0u0j6voh3loe t13 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t10, t12, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t13;
    uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t14) {
    } else {
        memset(&(*(gm_tdmdfjrg7d59n *)gm_out), 0, sizeof (*(gm_tdmdfjrg7d59n *)gm_out));
        ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 4));
    {
        void * t16 = gm_l0;
        gm_f_parse_params_3g43t5f_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t17) {
    } else {
        memset(&(*(gm_tdmdfjrg7d59n *)gm_out), 0, sizeof (*(gm_tdmdfjrg7d59n *)gm_out));
        ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l8) + 8), 24);
    }
    gm_l4 = ((void *)0);
    void * t18 = gm_l0;
    gm_t9qkh0rsooc8d t19;
    GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)61ULL));
    uint8_t t20 = gm_f_eat_qmock9g(t18, t19);
    if (t20) {
        {
            void * t21 = gm_l0;
            gm_f_parse_type_2m93dtq_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t22 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
        if (t22) {
        } else {
            memset(&(*(gm_tdmdfjrg7d59n *)gm_out), 0, sizeof (*(gm_tdmdfjrg7d59n *)gm_out));
            ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t23 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l9) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t23;
        }
    }
    {
        void * t24 = gm_l0;
        uint8_t t25 = gm_l1;
        gm_f_parse_needs_opt_8lp1u45_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t26 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t26) {
    } else {
        memset(&(*(gm_tdmdfjrg7d59n *)gm_out), 0, sizeof (*(gm_tdmdfjrg7d59n *)gm_out));
        ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l5), (((uint8_t *)&gm_l10) + 8), 24);
    }
    {
        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
        void * t29 = gm_l4;
        void * t30 = gm_l0;
        uint32_t t31 = gm_l2;
        gm_th2lqbo77pvsc t32 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l5));
        gm_tl874t2atnlh3 t33 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t30, t31));
        gm_tlivgedjs5ps3 t34;
        GM_ST(uint8_t, (uint8_t *)&t34 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t34 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t34 + 20, 0);
        GM_ST(uint32_t, (uint8_t *)&t34 + 68, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t27);
        GM_ST(uint8_t, ((uint8_t *)&t34 + 16), t28);
        GM_ST(void *, ((uint8_t *)&t34 + 24), t29);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t34 + 32), t32);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t34 + 56), t33);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 0;
        GM_ST(gm_tlivgedjs5ps3, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), t34);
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
inline __attribute__((aligned(4))) void gm_f_parse_fn_type_only_0ifghqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_fn_type_only_0ifghqh F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK(&F, 321u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdmdfjrg7d59n gm_l3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    {
        void * t4 = gm_l0;
        gm_f_parse_fn_type_sig_jrv5v82((void *)&gm_l3, (void *)NULL, cx, NULL, t4, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t5) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 8), 72);
    }
    {
        void * t6 = gm_l0;
        void * t7 = gm_f_new_48hbqcm((void *)NULL, cx, NULL, &(*(gm_tlivgedjs5ps3 *)((uint8_t *)&F.l2)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_khk00gk8s5j)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t8 = gm_l0;
        uint32_t t9 = gm_l1;
        gm_tgred596vnmpr t10;
        memset(&t10, 0, sizeof t10);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)29ULL));
        GM_ST(void *, ((uint8_t *)&t10 + 8), t7);
        gm_tl874t2atnlh3 t11 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t8, t9));
        gm_t5si4verbkncp t12;
        gm_f_mk_expr_53qj7nd((void *)&t12, t6, &t10, GM_CONV(gm_cseahvg8v7p0vs, t11));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t12);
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
inline __attribute__((aligned(4))) void gm_f_parse_fn_type_only_0ifghqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_fn_type_only_0ifghqh F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK(&F, 321u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdmdfjrg7d59n gm_l3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    {
        void * t4 = gm_l0;
        gm_f_parse_fn_type_sig_jrv5v82_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t4, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t5) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 8), 72);
    }
    {
        void * t6 = gm_l0;
        void * t7 = gm_f_new_48hbqcm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tlivgedjs5ps3 *)((uint8_t *)&F.l2)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_khk00gk8s5j)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t8 = gm_l0;
        uint32_t t9 = gm_l1;
        gm_tgred596vnmpr t10;
        memset(&t10, 0, sizeof t10);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)29ULL));
        GM_ST(void *, ((uint8_t *)&t10 + 8), t7);
        gm_tl874t2atnlh3 t11 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t8, t9));
        gm_t5si4verbkncp t12;
        gm_f_mk_expr_53qj7nd((void *)&t12, t6, &t10, GM_CONV(gm_cseahvg8v7p0vs, t11));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t12);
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
inline __attribute__((aligned(4))) void gm_f_parse_fn_type_sig_jrv5v82(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_parse_fn_type_sig_jrv5v82 F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* is_foreign */
    GM_STACK_CHECK(&F, 187u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdmdfjrg7d59n gm_l3;
    {
        void * t2 = gm_l0;
        uint8_t t3 = gm_l1;
        gm_f_parse_fn_sig_fecr4sl((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t4 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t4) {
    } else {
        memset(&(*(gm_tdmdfjrg7d59n *)gm_out), 0, sizeof (*(gm_tdmdfjrg7d59n *)gm_out));
        ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 8), 72);
    }
    void * t5 = gm_l0;
    void * t6 = (void *)((uint8_t *)&F.l2);
    gm_b0_1 t7 = gm_f_fn_sig_to_type_3r7l7ih((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_tlivgedjs5ps3 t8 = GM_LD(gm_tlivgedjs5ps3, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 0;
        GM_ST(gm_tlivgedjs5ps3, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), t8);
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
inline __attribute__((aligned(4))) void gm_f_parse_fn_type_sig_jrv5v82_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_parse_fn_type_sig_jrv5v82 F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* is_foreign */
    GM_STACK_CHECK(&F, 187u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdmdfjrg7d59n gm_l3;
    {
        void * t2 = gm_l0;
        uint8_t t3 = gm_l1;
        gm_f_parse_fn_sig_fecr4sl_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t4 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t4) {
    } else {
        memset(&(*(gm_tdmdfjrg7d59n *)gm_out), 0, sizeof (*(gm_tdmdfjrg7d59n *)gm_out));
        ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 8), 72);
    }
    void * t5 = gm_l0;
    void * t6 = (void *)((uint8_t *)&F.l2);
    gm_b0_1 t7 = gm_f_fn_sig_to_type_3r7l7ih_sso7d0d((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_tlivgedjs5ps3 t8 = GM_LD(gm_tlivgedjs5ps3, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out))[0] = 0;
        GM_ST(gm_tlivgedjs5ps3, ((uint8_t *)&(*(gm_tdmdfjrg7d59n *)gm_out) + 8), t8);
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
inline __attribute__((aligned(4))) void gm_f_parse_needs_opt_8lp1u45(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_parse_needs_opt_8lp1u45 F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* is_foreign */
    gm_tl874t2atnlh3 gm_l2; /* at */
    GM_STACK_CHECK(&F, 605u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    gm_t3fcbuehh3bs2 gm_l5;
    gm_t5asan7c3lidi gm_l6;
    void * t10 = gm_l0;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_shv4avtqvfr4p));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(5));
    uint8_t t12 = gm_f_at_word_18dnh5f(t10, t11);
    uint8_t t13 = (uint8_t)!t12;
    if (t13) {
        gm_th2lqbo77pvsc t14;
        memset(&t14, 0, sizeof t14);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), t14);
        goto gm_fdone;
    }
    {
        void * t15 = gm_l0;
        gm_tm4pc0emhrv1g t16;
        gm_f_bump_q2i40re((void *)&t16, t15);
    }
    void * t17 = gm_l0;
    gm_t9qkh0rsooc8d t18;
    GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)18ULL));
    uint8_t t19 = gm_f_at_kw_p0r3sr9(t17, t18);
    if (t19) {
        void * t20 = gm_l0;
        gm_tl874t2atnlh3 t21 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t20));
        gm_l2 = t21;
        {
            void * t22 = gm_l0;
            gm_tm4pc0emhrv1g t23;
            gm_f_bump_q2i40re((void *)&t23, t22);
        }
        uint8_t t24 = gm_l1;
        uint8_t t25 = (uint8_t)!t24;
        if (t25) {
            void * t26 = gm_l0;
            gm_tl874t2atnlh3 t27 = gm_l2;
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_se7kda46rm021));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(106));
            gm_b0_1 t29 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t26, t27, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 24, 0);
            ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            {
                {
                    void * t30 = gm_l0;
                    gm_f_kind_k239kpg((void *)&gm_l5, t30);
                }
                {
                    {
                        uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t32 = (uint8_t)(t31 == ((uint8_t)0ULL));
                        if (!t32) {
                            goto gm_lb4;
                        }
                        gm_l4 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l4 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 365, 12);
                }
gm_lb3:;
                uint8_t t33 = gm_l4;
                if (!t33) {
                    goto gm_lb2;
                }
                void * t34 = gm_l0;
                gm_t9qkh0rsooc8d t35;
                GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)54ULL));
                uint8_t t36 = gm_f_nth_is_3fgqmcb(t34, ((uint64_t)1ULL), t35);
                uint8_t t37 = (uint8_t)!t36;
                if (!t37) {
                    goto gm_lb2;
                }
                void * t38 = gm_l0;
                void * t39 = gm_l0;
                gm_tl874t2atnlh3 t40 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t39));
                gm_b16_8 t41;
                GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s9tr38mqso4n7));
                GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(92));
                gm_b0_1 t42 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t38, t40, t41);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 24, 0);
                    ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
        {
            gm_b16_8 t43 = gm_f_empty_slice_g3tddrb();
            gm_th2lqbo77pvsc t44;
            GM_ST(uint8_t, (uint8_t *)&t44 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t44 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t44 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t44), t43);
            ((uint8_t *)&t44)[16] = 1;
            GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 0;
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), t44);
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t45;
        gm_f_list_vp1djv1((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t45;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb6;
            }
            {
                {
                    void * t46 = (void *)((uint8_t *)&F.l3);
                    void * t47 = gm_l0;
                    gm_toh0ootodhjue t48;
                    GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)1));
                    GM_ST(uint8_t, ((uint8_t *)&t48 + 1), ((uint8_t)0));
                    GM_ST(uint8_t, ((uint8_t *)&t48 + 2), ((uint8_t)0));
                    gm_f_parse_type_in_bvi7uav((void *)&gm_l6, (void *)NULL, cx, NULL, t47, t48);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t49 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                    if (t49) {
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b0_1 t50 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t46, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l6) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t51 = gm_l0;
                gm_t9qkh0rsooc8d t52;
                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)0ULL));
                uint8_t t53 = gm_f_eat_qmock9g(t51, t52);
                uint8_t t54 = (uint8_t)!t53;
                if (t54) {
                    goto gm_lb6;
                }
            }
gm_lb8:;
        }
    }
gm_lb6:;
    {
        gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_th2lqbo77pvsc t56;
        GM_ST(uint8_t, (uint8_t *)&t56 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t56 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t56 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t56), t55);
        ((uint8_t *)&t56)[16] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), t56);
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
inline __attribute__((aligned(4))) void gm_f_parse_needs_opt_8lp1u45_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_parse_needs_opt_8lp1u45 F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* is_foreign */
    gm_tl874t2atnlh3 gm_l2; /* at */
    GM_STACK_CHECK(&F, 605u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    gm_t3fcbuehh3bs2 gm_l5;
    gm_t5asan7c3lidi gm_l6;
    void * t10 = gm_l0;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_shv4avtqvfr4p));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(5));
    uint8_t t12 = gm_f_at_word_18dnh5f(t10, t11);
    uint8_t t13 = (uint8_t)!t12;
    if (t13) {
        gm_th2lqbo77pvsc t14;
        memset(&t14, 0, sizeof t14);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), t14);
        goto gm_fdone;
    }
    {
        void * t15 = gm_l0;
        gm_tm4pc0emhrv1g t16;
        gm_f_bump_q2i40re((void *)&t16, t15);
    }
    void * t17 = gm_l0;
    gm_t9qkh0rsooc8d t18;
    GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)18ULL));
    uint8_t t19 = gm_f_at_kw_p0r3sr9(t17, t18);
    if (t19) {
        void * t20 = gm_l0;
        gm_tl874t2atnlh3 t21 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t20));
        gm_l2 = t21;
        {
            void * t22 = gm_l0;
            gm_tm4pc0emhrv1g t23;
            gm_f_bump_q2i40re((void *)&t23, t22);
        }
        uint8_t t24 = gm_l1;
        uint8_t t25 = (uint8_t)!t24;
        if (t25) {
            void * t26 = gm_l0;
            gm_tl874t2atnlh3 t27 = gm_l2;
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_se7kda46rm021));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(106));
            gm_b0_1 t29 = gm_f_fail_e5kqpus_sso7d0d((void *)NULL, cx, NULL, t26, t27, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 24, 0);
            ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            {
                {
                    void * t30 = gm_l0;
                    gm_f_kind_k239kpg((void *)&gm_l5, t30);
                }
                {
                    {
                        uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t32 = (uint8_t)(t31 == ((uint8_t)0ULL));
                        if (!t32) {
                            goto gm_lb4;
                        }
                        gm_l4 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l4 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 365, 12);
                }
gm_lb3:;
                uint8_t t33 = gm_l4;
                if (!t33) {
                    goto gm_lb2;
                }
                void * t34 = gm_l0;
                gm_t9qkh0rsooc8d t35;
                GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)54ULL));
                uint8_t t36 = gm_f_nth_is_3fgqmcb(t34, ((uint64_t)1ULL), t35);
                uint8_t t37 = (uint8_t)!t36;
                if (!t37) {
                    goto gm_lb2;
                }
                void * t38 = gm_l0;
                void * t39 = gm_l0;
                gm_tl874t2atnlh3 t40 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t39));
                gm_b16_8 t41;
                GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s9tr38mqso4n7));
                GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(92));
                gm_b0_1 t42 = gm_f_fail_e5kqpus_sso7d0d((void *)NULL, cx, NULL, t38, t40, t41);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 24, 0);
                    ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
        {
            gm_b16_8 t43 = gm_f_empty_slice_g3tddrb();
            gm_th2lqbo77pvsc t44;
            GM_ST(uint8_t, (uint8_t *)&t44 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t44 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t44 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t44), t43);
            ((uint8_t *)&t44)[16] = 1;
            GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 0;
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), t44);
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t45;
        gm_f_list_vp1djv1_sso7d0d((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t45;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb6;
            }
            {
                {
                    void * t46 = (void *)((uint8_t *)&F.l3);
                    void * t47 = gm_l0;
                    gm_toh0ootodhjue t48;
                    GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)1));
                    GM_ST(uint8_t, ((uint8_t *)&t48 + 1), ((uint8_t)0));
                    GM_ST(uint8_t, ((uint8_t *)&t48 + 2), ((uint8_t)0));
                    gm_f_parse_type_in_bvi7uav_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t47, t48);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t49 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                    if (t49) {
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b0_1 t50 = gm_f_push_d943vgp_sso7d0d((void *)NULL, cx, NULL, t46, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l6) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t51 = gm_l0;
                gm_t9qkh0rsooc8d t52;
                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)0ULL));
                uint8_t t53 = gm_f_eat_qmock9g(t51, t52);
                uint8_t t54 = (uint8_t)!t53;
                if (t54) {
                    goto gm_lb6;
                }
            }
gm_lb8:;
        }
    }
gm_lb6:;
    {
        gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_th2lqbo77pvsc t56;
        GM_ST(uint8_t, (uint8_t *)&t56 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t56 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t56 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t56), t55);
        ((uint8_t *)&t56)[16] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), t56);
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
__attribute__((aligned(4))) void gm_f_parse_param_group_ac8kpvk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_param_group_ac8kpvk F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    uint8_t gm_l2; /* marked */
    uint64_t gm_l3; /* k */
    uint64_t gm_l4; /* names_found */
    uint8_t gm_l5; /* named */
    void * gm_l6; /* ty */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    uint8_t gm_l11; /* comptime */
    uint8_t gm_l12; /* rest */
    void * gm_l13; /* ty */
    void * gm_l14; /* default */
    GM_STACK_CHECK(&F, 1764u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_t5asan7c3lidi gm_l19;
    gm_t4jn8fl3lmk5k gm_l20;
    uint8_t gm_l21;
    gm_t5asan7c3lidi gm_l22;
    gm_t5asan7c3lidi gm_l23;
    void * t14 = gm_l0;
    uint32_t t15 = gm_f_lo_fp82gt4(t14);
    gm_l1 = t15;
    void * t16 = gm_l0;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_stugmrojdno85));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(5));
    uint8_t t18 = gm_f_at_word_18dnh5f(t16, t17);
    if (t18) {
        void * t19 = gm_l0;
        uint8_t t20 = gm_f_nth_is_name_oqhoobd(t19, ((uint64_t)1ULL));
        gm_l15 = t20;
    } else {
        gm_l15 = ((uint8_t)0);
    }
    uint8_t t21 = gm_l15;
    gm_l2 = t21;
    uint8_t t22 = gm_l2;
    if (t22) {
        void * t23 = gm_l0;
        gm_tm4pc0emhrv1g t24;
        gm_f_bump_q2i40re((void *)&t24, t23);
    }
    gm_l3 = ((uint64_t)0ULL);
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            void * t25 = gm_l0;
            uint64_t t26 = gm_l3;
            uint8_t t27 = gm_f_nth_is_name_oqhoobd(t25, t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                uint64_t t28 = gm_l4;
                uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)1ULL), &r29);
                if (o30) gm_trap("integer overflow in `+`", gm_srcp8o48ld4n4jq, 303, 9);
                uint64_t t31 = r29;
                gm_l4 = t31;
                uint64_t t32 = gm_l3;
                uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                if (o34) gm_trap("integer overflow in `+`", gm_srcp8o48ld4n4jq, 304, 9);
                uint64_t t35 = r33;
                gm_l3 = t35;
                void * t36 = gm_l0;
                uint64_t t37 = gm_l3;
                gm_t9qkh0rsooc8d t38;
                GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)57ULL));
                uint8_t t39 = gm_f_nth_is_3fgqmcb(t36, t37, t38);
                if (t39) {
                    void * t40 = gm_l0;
                    uint64_t t41 = gm_l3;
                    uint64_t r42; bool o43 = __builtin_add_overflow(t41, ((uint64_t)1ULL), &r42);
                    if (o43) gm_trap("integer overflow in `+`", gm_srcp8o48ld4n4jq, 305, 55);
                    uint64_t t44 = r42;
                    uint8_t t45 = gm_f_nth_is_name_oqhoobd(t40, t44);
                    gm_l16 = t45;
                } else {
                    gm_l16 = ((uint8_t)0);
                }
                uint8_t t46 = gm_l16;
                uint8_t t47 = (uint8_t)!t46;
                if (t47) {
                    goto gm_lb1;
                }
                uint64_t t48 = gm_l3;
                uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                if (o50) gm_trap("integer overflow in `+`", gm_srcp8o48ld4n4jq, 306, 9);
                uint64_t t51 = r49;
                gm_l3 = t51;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t52 = gm_l4;
    uint8_t t53 = (t52 > ((uint64_t)0ULL));
    if (t53) {
        void * t54 = gm_l0;
        uint64_t t55 = gm_l3;
        gm_t3fcbuehh3bs2 t56;
        gm_f_nth_c0r2nvs((void *)&t56, t54, t55);
        gm_t9qkh0rsooc8d t57;
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)56ULL));
        gm_t9qkh0rsooc8d t58;
        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)54ULL));
        gm_t9qkh0rsooc8d t59;
        GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)57ULL));
        gm_t9qkh0rsooc8d t60;
        GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)63ULL));
        gm_t9qkh0rsooc8d t61;
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)22ULL));
        gm_t3fcbuehh3bs2 t62;
        GM_ST(uint8_t, (uint8_t *)&t62 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t62 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t62 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t62 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t62 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t62 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t62 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t62 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t62 + 8), t57);
        gm_t3fcbuehh3bs2 t63;
        GM_ST(uint8_t, (uint8_t *)&t63 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t63 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t63 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t63 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t63 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t63 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t63 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t63 + 8), t58);
        gm_t3fcbuehh3bs2 t64;
        GM_ST(uint8_t, (uint8_t *)&t64 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t64 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t64 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t64 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t64 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t64 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t64 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t64 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 8), t59);
        gm_t3fcbuehh3bs2 t65;
        GM_ST(uint8_t, (uint8_t *)&t65 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t65 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t65 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t65 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t65 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t65 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t65 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t65 + 8), t60);
        gm_t3fcbuehh3bs2 t66;
        GM_ST(uint8_t, (uint8_t *)&t66 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t66 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t66 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t66 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t66 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t66 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t66 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t66 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t66 + 8), t61);
        gm_tak1k6bk5qcen t67;
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t67 + 0), t62);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t67 + 32), t63);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t67 + 64), t64);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t67 + 96), t65);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t67 + 128), t66);
        uint8_t t68 = 0;
        if (gm_eqt7ftn1841u(((uint8_t *)&t67) + 0, ((uint8_t *)&t56))) t68 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t67) + 32, ((uint8_t *)&t56))) t68 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t67) + 64, ((uint8_t *)&t56))) t68 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t67) + 96, ((uint8_t *)&t56))) t68 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t67) + 128, ((uint8_t *)&t56))) t68 = 1;
        uint8_t t69 = (uint8_t)(t68);
        gm_l17 = t69;
    } else {
        gm_l17 = ((uint8_t)0);
    }
    uint8_t t70 = gm_l17;
    gm_l5 = t70;
    {
        {
            uint8_t t71 = gm_l2;
            if (!t71) {
                goto gm_lb5;
            }
            uint8_t t72 = gm_l5;
            if (t72) {
                void * t73 = gm_l0;
                uint64_t t74 = gm_l3;
                gm_t9qkh0rsooc8d t75;
                GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)56ULL));
                uint8_t t76 = gm_f_nth_is_3fgqmcb(t73, t74, t75);
                gm_l18 = t76;
            } else {
                gm_l18 = ((uint8_t)0);
            }
            uint8_t t77 = gm_l18;
            uint8_t t78 = (uint8_t)!t77;
            if (!t78) {
                goto gm_lb5;
            }
            void * t79 = gm_l0;
            gm_b16_8 t80;
            GM_ST(void *, (uint8_t *)&t80, (void *)(gm_s69bsqmeda76v));
            GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(54));
            gm_b0_1 t81 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t79, t80);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            memset(&(*(gm_t8u9q1tmoidhk *)gm_out), 0, sizeof (*(gm_t8u9q1tmoidhk *)gm_out));
            ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
gm_lb5:;
    }
gm_lb4:;
    uint8_t t82 = gm_l5;
    uint8_t t83 = (uint8_t)!t82;
    if (t83) {
        {
            void * t84 = gm_l0;
            gm_f_parse_type_2m93dtq((void *)&gm_l19, (void *)NULL, cx, NULL, t84);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t85 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
        if (t85) {
        } else {
            memset(&(*(gm_t8u9q1tmoidhk *)gm_out), 0, sizeof (*(gm_t8u9q1tmoidhk *)gm_out));
            ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t86 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l19) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t86;
        }
        {
            gm_b16_8 t87 = gm_f_empty_slice_65q32rn();
            void * t88 = gm_l6;
            void * t89 = gm_l0;
            uint32_t t90 = gm_l1;
            gm_tl874t2atnlh3 t91 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t89, t90));
            gm_tf2orqcrphmek t92;
            GM_ST(uint16_t, (uint8_t *)&t92 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t92 + 20, 0);
            GM_ST(uint32_t, (uint8_t *)&t92 + 52, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t92 + 0), t87);
            GM_ST(uint8_t, ((uint8_t *)&t92 + 16), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t92 + 17), ((uint8_t)0));
            GM_ST(void *, ((uint8_t *)&t92 + 24), t88);
            GM_ST(void *, ((uint8_t *)&t92 + 32), ((void *)0));
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t92 + 40), t91);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out))[0] = 0;
            GM_ST(gm_tf2orqcrphmek, ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 8), t92);
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t93;
        gm_f_list_mho6jfm((void *)&t93, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t93;
    }
    gm_l9 = ((uint64_t)0ULL);
    uint64_t t94 = gm_l4;
    gm_l8 = t94;
    {
        for (;;) {
            uint64_t t95 = gm_l9;
            uint64_t t96 = gm_l8;
            uint8_t t97 = (t95 < t96);
            if (!t97) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t98 = gm_l9;
                        gm_l10 = t98;
                        uint64_t t99 = gm_l10;
                        uint8_t t100 = (t99 > ((uint64_t)0ULL));
                        if (t100) {
                            void * t101 = gm_l0;
                            gm_tm4pc0emhrv1g t102;
                            gm_f_bump_q2i40re((void *)&t102, t101);
                        }
                        {
                            void * t103 = (void *)((uint8_t *)&F.l7);
                            void * t104 = gm_l0;
                            gm_b16_8 t105;
                            GM_ST(void *, (uint8_t *)&t105, (void *)(gm_sri0h4dm5d3ul));
                            GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(16));
                            gm_f_parse_name_figjvbe((void *)&gm_l20, (void *)NULL, cx, NULL, t104, t105);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t106 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                            if (t106) {
                            } else {
                                memset(&(*(gm_t8u9q1tmoidhk *)gm_out), 0, sizeof (*(gm_t8u9q1tmoidhk *)gm_out));
                                ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            gm_b0_1 t107 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t103, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l20) + 8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 317, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t108 = gm_l9;
            uint64_t t109 = (uint64_t)((uint64_t)t108 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t109;
        }
    }
gm_lb6:;
    uint8_t t110 = gm_l2;
    gm_l11 = t110;
    gm_l12 = ((uint8_t)0);
    gm_l13 = ((void *)0);
    void * t111 = gm_l0;
    gm_t9qkh0rsooc8d t112;
    GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)56ULL));
    uint8_t t113 = gm_f_at_54906rm(t111, t112);
    if (t113) {
        gm_l21 = ((uint8_t)1);
    } else {
        void * t114 = gm_l0;
        gm_t9qkh0rsooc8d t115;
        GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)54ULL));
        uint8_t t116 = gm_f_at_54906rm(t114, t115);
        gm_l21 = t116;
    }
    uint8_t t117 = gm_l21;
    if (t117) {
        void * t118 = gm_l0;
        gm_t9qkh0rsooc8d t119;
        GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)54ULL));
        uint8_t t120 = gm_f_at_54906rm(t118, t119);
        if (t120) {
            gm_l11 = ((uint8_t)1);
            void * t121 = gm_l0;
            gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
            gm_b16_8 t123 = GM_LD(gm_b16_8, ((uint8_t *)&t122));
            void * t124 = gm_l0;
            gm_tl874t2atnlh3 t125 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t124));
            uint8_t t126 = gm_l2;
            gm_b0_1 t127 = gm_f_report_colon_param_ep2mgpv((void *)NULL, cx, NULL, t121, t123, t125, t126);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t128 = gm_l0;
            gm_tm4pc0emhrv1g t129;
            gm_f_bump_q2i40re((void *)&t129, t128);
        }
        {
            {
                void * t130 = gm_l0;
                gm_t9qkh0rsooc8d t131;
                GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)50ULL));
                uint8_t t132 = gm_f_at_54906rm(t130, t131);
                if (!t132) {
                    goto gm_lb12;
                }
                uint8_t t133 = gm_l11;
                if (!t133) {
                    goto gm_lb12;
                }
                void * t134 = gm_l0;
                void * t135 = gm_l0;
                gm_tl874t2atnlh3 t136 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t135));
                gm_b16_8 t137;
                GM_ST(void *, (uint8_t *)&t137, (void *)(gm_shh1o4s8a63l8));
                GM_ST(uintptr_t, (uint8_t *)&t137 + 8, (uintptr_t)(58));
                gm_b0_1 t138 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t134, t136, t137);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb11;
            }
gm_lb12:;
        }
gm_lb11:;
        void * t139 = gm_l0;
        gm_t9qkh0rsooc8d t140;
        GM_ST(uint8_t, ((uint8_t *)&t140 + 0), ((uint8_t)50ULL));
        uint8_t t141 = gm_f_eat_qmock9g(t139, t140);
        if (t141) {
            gm_l12 = ((uint8_t)1);
        }
        {
            void * t142 = gm_l0;
            gm_f_parse_type_2m93dtq((void *)&gm_l22, (void *)NULL, cx, NULL, t142);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t143 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
        if (t143) {
        } else {
            memset(&(*(gm_t8u9q1tmoidhk *)gm_out), 0, sizeof (*(gm_t8u9q1tmoidhk *)gm_out));
            ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t144 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l22) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t144;
        }
    }
    gm_l14 = ((void *)0);
    void * t145 = gm_l0;
    gm_t9qkh0rsooc8d t146;
    GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)22ULL));
    uint8_t t147 = gm_f_eat_qmock9g(t145, t146);
    if (t147) {
        {
            void * t148 = gm_l0;
            gm_f_parse_expr_bkb2n6e((void *)&gm_l23, (void *)NULL, cx, NULL, t148);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t149 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
        if (t149) {
        } else {
            memset(&(*(gm_t8u9q1tmoidhk *)gm_out), 0, sizeof (*(gm_t8u9q1tmoidhk *)gm_out));
            ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t150 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l23) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l14 = t150;
        }
    }
    {
        gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        uint8_t t152 = gm_l11;
        uint8_t t153 = gm_l12;
        void * t154 = gm_l13;
        void * t155 = gm_l14;
        void * t156 = gm_l0;
        uint32_t t157 = gm_l1;
        gm_tl874t2atnlh3 t158 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t156, t157));
        gm_tf2orqcrphmek t159;
        GM_ST(uint16_t, (uint8_t *)&t159 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t159 + 20, 0);
        GM_ST(uint32_t, (uint8_t *)&t159 + 52, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t159 + 0), t151);
        GM_ST(uint8_t, ((uint8_t *)&t159 + 16), t152);
        GM_ST(uint8_t, ((uint8_t *)&t159 + 17), t153);
        GM_ST(void *, ((uint8_t *)&t159 + 24), t154);
        GM_ST(void *, ((uint8_t *)&t159 + 32), t155);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t159 + 40), t158);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out))[0] = 0;
        GM_ST(gm_tf2orqcrphmek, ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 8), t159);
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
__attribute__((aligned(4))) void gm_f_parse_param_group_ac8kpvk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_param_group_ac8kpvk F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    uint8_t gm_l2; /* marked */
    uint64_t gm_l3; /* k */
    uint64_t gm_l4; /* names_found */
    uint8_t gm_l5; /* named */
    void * gm_l6; /* ty */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    uint8_t gm_l11; /* comptime */
    uint8_t gm_l12; /* rest */
    void * gm_l13; /* ty */
    void * gm_l14; /* default */
    GM_STACK_CHECK(&F, 1764u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_t5asan7c3lidi gm_l19;
    gm_t4jn8fl3lmk5k gm_l20;
    uint8_t gm_l21;
    gm_t5asan7c3lidi gm_l22;
    gm_t5asan7c3lidi gm_l23;
    void * t14 = gm_l0;
    uint32_t t15 = gm_f_lo_fp82gt4(t14);
    gm_l1 = t15;
    void * t16 = gm_l0;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_stugmrojdno85));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(5));
    uint8_t t18 = gm_f_at_word_18dnh5f(t16, t17);
    if (t18) {
        void * t19 = gm_l0;
        uint8_t t20 = gm_f_nth_is_name_oqhoobd(t19, ((uint64_t)1ULL));
        gm_l15 = t20;
    } else {
        gm_l15 = ((uint8_t)0);
    }
    uint8_t t21 = gm_l15;
    gm_l2 = t21;
    uint8_t t22 = gm_l2;
    if (t22) {
        void * t23 = gm_l0;
        gm_tm4pc0emhrv1g t24;
        gm_f_bump_q2i40re((void *)&t24, t23);
    }
    gm_l3 = ((uint64_t)0ULL);
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            void * t25 = gm_l0;
            uint64_t t26 = gm_l3;
            uint8_t t27 = gm_f_nth_is_name_oqhoobd(t25, t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                uint64_t t28 = gm_l4;
                uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)1ULL), &r29);
                if (o30) gm_trap("integer overflow in `+`", gm_srcp8o48ld4n4jq, 303, 9);
                uint64_t t31 = r29;
                gm_l4 = t31;
                uint64_t t32 = gm_l3;
                uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                if (o34) gm_trap("integer overflow in `+`", gm_srcp8o48ld4n4jq, 304, 9);
                uint64_t t35 = r33;
                gm_l3 = t35;
                void * t36 = gm_l0;
                uint64_t t37 = gm_l3;
                gm_t9qkh0rsooc8d t38;
                GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)57ULL));
                uint8_t t39 = gm_f_nth_is_3fgqmcb(t36, t37, t38);
                if (t39) {
                    void * t40 = gm_l0;
                    uint64_t t41 = gm_l3;
                    uint64_t r42; bool o43 = __builtin_add_overflow(t41, ((uint64_t)1ULL), &r42);
                    if (o43) gm_trap("integer overflow in `+`", gm_srcp8o48ld4n4jq, 305, 55);
                    uint64_t t44 = r42;
                    uint8_t t45 = gm_f_nth_is_name_oqhoobd(t40, t44);
                    gm_l16 = t45;
                } else {
                    gm_l16 = ((uint8_t)0);
                }
                uint8_t t46 = gm_l16;
                uint8_t t47 = (uint8_t)!t46;
                if (t47) {
                    goto gm_lb1;
                }
                uint64_t t48 = gm_l3;
                uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                if (o50) gm_trap("integer overflow in `+`", gm_srcp8o48ld4n4jq, 306, 9);
                uint64_t t51 = r49;
                gm_l3 = t51;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t52 = gm_l4;
    uint8_t t53 = (t52 > ((uint64_t)0ULL));
    if (t53) {
        void * t54 = gm_l0;
        uint64_t t55 = gm_l3;
        gm_t3fcbuehh3bs2 t56;
        gm_f_nth_c0r2nvs((void *)&t56, t54, t55);
        gm_t9qkh0rsooc8d t57;
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)56ULL));
        gm_t9qkh0rsooc8d t58;
        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)54ULL));
        gm_t9qkh0rsooc8d t59;
        GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)57ULL));
        gm_t9qkh0rsooc8d t60;
        GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)63ULL));
        gm_t9qkh0rsooc8d t61;
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)22ULL));
        gm_t3fcbuehh3bs2 t62;
        GM_ST(uint8_t, (uint8_t *)&t62 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t62 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t62 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t62 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t62 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t62 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t62 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t62 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t62 + 8), t57);
        gm_t3fcbuehh3bs2 t63;
        GM_ST(uint8_t, (uint8_t *)&t63 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t63 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t63 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t63 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t63 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t63 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t63 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t63 + 8), t58);
        gm_t3fcbuehh3bs2 t64;
        GM_ST(uint8_t, (uint8_t *)&t64 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t64 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t64 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t64 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t64 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t64 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t64 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t64 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 8), t59);
        gm_t3fcbuehh3bs2 t65;
        GM_ST(uint8_t, (uint8_t *)&t65 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t65 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t65 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t65 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t65 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t65 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t65 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t65 + 8), t60);
        gm_t3fcbuehh3bs2 t66;
        GM_ST(uint8_t, (uint8_t *)&t66 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t66 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t66 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t66 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t66 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t66 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t66 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t66 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t66 + 8), t61);
        gm_tak1k6bk5qcen t67;
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t67 + 0), t62);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t67 + 32), t63);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t67 + 64), t64);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t67 + 96), t65);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t67 + 128), t66);
        uint8_t t68 = 0;
        if (gm_eqt7ftn1841u(((uint8_t *)&t67) + 0, ((uint8_t *)&t56))) t68 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t67) + 32, ((uint8_t *)&t56))) t68 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t67) + 64, ((uint8_t *)&t56))) t68 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t67) + 96, ((uint8_t *)&t56))) t68 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t67) + 128, ((uint8_t *)&t56))) t68 = 1;
        uint8_t t69 = (uint8_t)(t68);
        gm_l17 = t69;
    } else {
        gm_l17 = ((uint8_t)0);
    }
    uint8_t t70 = gm_l17;
    gm_l5 = t70;
    {
        {
            uint8_t t71 = gm_l2;
            if (!t71) {
                goto gm_lb5;
            }
            uint8_t t72 = gm_l5;
            if (t72) {
                void * t73 = gm_l0;
                uint64_t t74 = gm_l3;
                gm_t9qkh0rsooc8d t75;
                GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)56ULL));
                uint8_t t76 = gm_f_nth_is_3fgqmcb(t73, t74, t75);
                gm_l18 = t76;
            } else {
                gm_l18 = ((uint8_t)0);
            }
            uint8_t t77 = gm_l18;
            uint8_t t78 = (uint8_t)!t77;
            if (!t78) {
                goto gm_lb5;
            }
            void * t79 = gm_l0;
            gm_b16_8 t80;
            GM_ST(void *, (uint8_t *)&t80, (void *)(gm_s69bsqmeda76v));
            GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(54));
            gm_b0_1 t81 = gm_f_expected_5famfb9_sso7d0d((void *)NULL, cx, NULL, t79, t80);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            memset(&(*(gm_t8u9q1tmoidhk *)gm_out), 0, sizeof (*(gm_t8u9q1tmoidhk *)gm_out));
            ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
gm_lb5:;
    }
gm_lb4:;
    uint8_t t82 = gm_l5;
    uint8_t t83 = (uint8_t)!t82;
    if (t83) {
        {
            void * t84 = gm_l0;
            gm_f_parse_type_2m93dtq_sso7d0d((void *)&gm_l19, (void *)NULL, cx, NULL, t84);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t85 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
        if (t85) {
        } else {
            memset(&(*(gm_t8u9q1tmoidhk *)gm_out), 0, sizeof (*(gm_t8u9q1tmoidhk *)gm_out));
            ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t86 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l19) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t86;
        }
        {
            gm_b16_8 t87 = gm_f_empty_slice_65q32rn();
            void * t88 = gm_l6;
            void * t89 = gm_l0;
            uint32_t t90 = gm_l1;
            gm_tl874t2atnlh3 t91 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t89, t90));
            gm_tf2orqcrphmek t92;
            GM_ST(uint16_t, (uint8_t *)&t92 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t92 + 20, 0);
            GM_ST(uint32_t, (uint8_t *)&t92 + 52, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t92 + 0), t87);
            GM_ST(uint8_t, ((uint8_t *)&t92 + 16), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t92 + 17), ((uint8_t)0));
            GM_ST(void *, ((uint8_t *)&t92 + 24), t88);
            GM_ST(void *, ((uint8_t *)&t92 + 32), ((void *)0));
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t92 + 40), t91);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out))[0] = 0;
            GM_ST(gm_tf2orqcrphmek, ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 8), t92);
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t93;
        gm_f_list_mho6jfm_sso7d0d((void *)&t93, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t93;
    }
    gm_l9 = ((uint64_t)0ULL);
    uint64_t t94 = gm_l4;
    gm_l8 = t94;
    {
        for (;;) {
            uint64_t t95 = gm_l9;
            uint64_t t96 = gm_l8;
            uint8_t t97 = (t95 < t96);
            if (!t97) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t98 = gm_l9;
                        gm_l10 = t98;
                        uint64_t t99 = gm_l10;
                        uint8_t t100 = (t99 > ((uint64_t)0ULL));
                        if (t100) {
                            void * t101 = gm_l0;
                            gm_tm4pc0emhrv1g t102;
                            gm_f_bump_q2i40re((void *)&t102, t101);
                        }
                        {
                            void * t103 = (void *)((uint8_t *)&F.l7);
                            void * t104 = gm_l0;
                            gm_b16_8 t105;
                            GM_ST(void *, (uint8_t *)&t105, (void *)(gm_sri0h4dm5d3ul));
                            GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(16));
                            gm_f_parse_name_figjvbe_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t104, t105);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t106 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                            if (t106) {
                            } else {
                                memset(&(*(gm_t8u9q1tmoidhk *)gm_out), 0, sizeof (*(gm_t8u9q1tmoidhk *)gm_out));
                                ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            gm_b0_1 t107 = gm_f_push_s5rtia7_sso7d0d((void *)NULL, cx, NULL, t103, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l20) + 8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 317, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t108 = gm_l9;
            uint64_t t109 = (uint64_t)((uint64_t)t108 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t109;
        }
    }
gm_lb6:;
    uint8_t t110 = gm_l2;
    gm_l11 = t110;
    gm_l12 = ((uint8_t)0);
    gm_l13 = ((void *)0);
    void * t111 = gm_l0;
    gm_t9qkh0rsooc8d t112;
    GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)56ULL));
    uint8_t t113 = gm_f_at_54906rm(t111, t112);
    if (t113) {
        gm_l21 = ((uint8_t)1);
    } else {
        void * t114 = gm_l0;
        gm_t9qkh0rsooc8d t115;
        GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)54ULL));
        uint8_t t116 = gm_f_at_54906rm(t114, t115);
        gm_l21 = t116;
    }
    uint8_t t117 = gm_l21;
    if (t117) {
        void * t118 = gm_l0;
        gm_t9qkh0rsooc8d t119;
        GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)54ULL));
        uint8_t t120 = gm_f_at_54906rm(t118, t119);
        if (t120) {
            gm_l11 = ((uint8_t)1);
            void * t121 = gm_l0;
            gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
            gm_b16_8 t123 = GM_LD(gm_b16_8, ((uint8_t *)&t122));
            void * t124 = gm_l0;
            gm_tl874t2atnlh3 t125 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t124));
            uint8_t t126 = gm_l2;
            gm_b0_1 t127 = gm_f_report_colon_param_ep2mgpv_sso7d0d((void *)NULL, cx, NULL, t121, t123, t125, t126);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t128 = gm_l0;
            gm_tm4pc0emhrv1g t129;
            gm_f_bump_q2i40re((void *)&t129, t128);
        }
        {
            {
                void * t130 = gm_l0;
                gm_t9qkh0rsooc8d t131;
                GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)50ULL));
                uint8_t t132 = gm_f_at_54906rm(t130, t131);
                if (!t132) {
                    goto gm_lb12;
                }
                uint8_t t133 = gm_l11;
                if (!t133) {
                    goto gm_lb12;
                }
                void * t134 = gm_l0;
                void * t135 = gm_l0;
                gm_tl874t2atnlh3 t136 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t135));
                gm_b16_8 t137;
                GM_ST(void *, (uint8_t *)&t137, (void *)(gm_shh1o4s8a63l8));
                GM_ST(uintptr_t, (uint8_t *)&t137 + 8, (uintptr_t)(58));
                gm_b0_1 t138 = gm_f_report_djvi2hf_sso7d0d((void *)NULL, cx, NULL, t134, t136, t137);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb11;
            }
gm_lb12:;
        }
gm_lb11:;
        void * t139 = gm_l0;
        gm_t9qkh0rsooc8d t140;
        GM_ST(uint8_t, ((uint8_t *)&t140 + 0), ((uint8_t)50ULL));
        uint8_t t141 = gm_f_eat_qmock9g(t139, t140);
        if (t141) {
            gm_l12 = ((uint8_t)1);
        }
        {
            void * t142 = gm_l0;
            gm_f_parse_type_2m93dtq_sso7d0d((void *)&gm_l22, (void *)NULL, cx, NULL, t142);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t143 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
        if (t143) {
        } else {
            memset(&(*(gm_t8u9q1tmoidhk *)gm_out), 0, sizeof (*(gm_t8u9q1tmoidhk *)gm_out));
            ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t144 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l22) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t144;
        }
    }
    gm_l14 = ((void *)0);
    void * t145 = gm_l0;
    gm_t9qkh0rsooc8d t146;
    GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)22ULL));
    uint8_t t147 = gm_f_eat_qmock9g(t145, t146);
    if (t147) {
        {
            void * t148 = gm_l0;
            gm_f_parse_expr_bkb2n6e_sso7d0d((void *)&gm_l23, (void *)NULL, cx, NULL, t148);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t149 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
        if (t149) {
        } else {
            memset(&(*(gm_t8u9q1tmoidhk *)gm_out), 0, sizeof (*(gm_t8u9q1tmoidhk *)gm_out));
            ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t150 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l23) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l14 = t150;
        }
    }
    {
        gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        uint8_t t152 = gm_l11;
        uint8_t t153 = gm_l12;
        void * t154 = gm_l13;
        void * t155 = gm_l14;
        void * t156 = gm_l0;
        uint32_t t157 = gm_l1;
        gm_tl874t2atnlh3 t158 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t156, t157));
        gm_tf2orqcrphmek t159;
        GM_ST(uint16_t, (uint8_t *)&t159 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t159 + 20, 0);
        GM_ST(uint32_t, (uint8_t *)&t159 + 52, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t159 + 0), t151);
        GM_ST(uint8_t, ((uint8_t *)&t159 + 16), t152);
        GM_ST(uint8_t, ((uint8_t *)&t159 + 17), t153);
        GM_ST(void *, ((uint8_t *)&t159 + 24), t154);
        GM_ST(void *, ((uint8_t *)&t159 + 32), t155);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t159 + 40), t158);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out))[0] = 0;
        GM_ST(gm_tf2orqcrphmek, ((uint8_t *)&(*(gm_t8u9q1tmoidhk *)gm_out) + 8), t159);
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
inline __attribute__((aligned(4))) void gm_f_parse_params_3g43t5f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_params_3g43t5f F;
    void * gm_l0; /* p */
    gm_toh0ootodhjue gm_l1; /* old */
    uint8_t gm_l3; /* variadic */
    GM_STACK_CHECK(&F, 346u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l4;
    gm_t8u9q1tmoidhk gm_l5;
    gm_t0u0j6voh3loe gm_l6;
    {
        void * t7 = gm_l0;
        gm_toh0ootodhjue t8;
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t8 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t8 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t9 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t7, GM_CONV(gm_cs3cuou245tr5f, t8)));
        gm_l1 = t9;
        {
            gm_trqfvmjtt4sij t10;
            gm_f_list_3t77g3a((void *)&t10, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_ld6_1;
            }
            F.l2 = t10;
        }
        gm_l3 = ((uint8_t)0);
        {
            for (;;) {
                void * t11 = gm_l0;
                gm_t9qkh0rsooc8d t12;
                GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)63ULL));
                uint8_t t13 = gm_f_at_54906rm(t11, t12);
                uint8_t t14 = (uint8_t)!t13;
                if (!t14) {
                    goto gm_lb2;
                }
                {
                    void * t15 = gm_l0;
                    gm_t9qkh0rsooc8d t16;
                    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)52ULL));
                    uint8_t t17 = gm_f_eat_qmock9g(t15, t16);
                    if (t17) {
                        gm_l3 = ((uint8_t)1);
                        void * t18 = gm_l0;
                        gm_t9qkh0rsooc8d t19;
                        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)57ULL));
                        uint8_t t20 = gm_f_eat_qmock9g(t18, t19);
                        goto gm_lb2;
                    }
                    {
                        void * t21 = (void *)((uint8_t *)&F.l2);
                        void * t22 = gm_l0;
                        gm_f_parse_param_group_ac8kpvk((void *)&gm_l5, (void *)NULL, cx, NULL, t22);
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                        uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                        if (t23) {
                        } else {
                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 24, 0);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld6_1;
                        }
                        gm_b0_1 t24 = gm_f_push_vbfukt4((void *)NULL, cx, NULL, t21, &(*(gm_tf2orqcrphmek *)(((uint8_t *)&gm_l5) + 8)));
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                    }
                    void * t25 = gm_l0;
                    gm_t9qkh0rsooc8d t26;
                    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)57ULL));
                    uint8_t t27 = gm_f_eat_qmock9g(t25, t26);
                    uint8_t t28 = (uint8_t)!t27;
                    if (t28) {
                        goto gm_lb2;
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
        void * t29 = gm_l0;
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(gm_skcto6psrjh96));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(27));
        gm_t9qkh0rsooc8d t31;
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)63ULL));
        gm_t0u0j6voh3loe t32 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t29, t31, t30);
        if (gm_unw.kind) {
            goto gm_ld6_1;
        }
        gm_l6 = t32;
        uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t33) {
        } else {
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&F.ret + 24, 0);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld6_1;
        }
        gm_tl874t2atnlh3 t34 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 4));
        {
            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
            uint8_t t36 = gm_l3;
            GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l4 + 0), t35);
            GM_ST(uint8_t, ((uint8_t *)&gm_l4 + 16), t36);
        }
    }
    {
        void * t38 = gm_l0;
        gm_toh0ootodhjue t39 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t38) + 128), t39);
    }
    goto gm_ls40;
gm_ld6_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t42 = gm_l0;
        gm_toh0ootodhjue t43 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t42) + 128), t43);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls40:;
gm_lb1:;
    {
        gm_th2lqbo77pvsc t44 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l4));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), t44);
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
inline __attribute__((aligned(4))) void gm_f_parse_params_3g43t5f_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_params_3g43t5f F;
    void * gm_l0; /* p */
    gm_toh0ootodhjue gm_l1; /* old */
    uint8_t gm_l3; /* variadic */
    GM_STACK_CHECK(&F, 346u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l4;
    gm_t8u9q1tmoidhk gm_l5;
    gm_t0u0j6voh3loe gm_l6;
    {
        void * t7 = gm_l0;
        gm_toh0ootodhjue t8;
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t8 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t8 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t9 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t7, GM_CONV(gm_cs3cuou245tr5f, t8)));
        gm_l1 = t9;
        {
            gm_trqfvmjtt4sij t10;
            gm_f_list_3t77g3a_sso7d0d((void *)&t10, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_ld6_1;
            }
            F.l2 = t10;
        }
        gm_l3 = ((uint8_t)0);
        {
            for (;;) {
                void * t11 = gm_l0;
                gm_t9qkh0rsooc8d t12;
                GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)63ULL));
                uint8_t t13 = gm_f_at_54906rm(t11, t12);
                uint8_t t14 = (uint8_t)!t13;
                if (!t14) {
                    goto gm_lb2;
                }
                {
                    void * t15 = gm_l0;
                    gm_t9qkh0rsooc8d t16;
                    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)52ULL));
                    uint8_t t17 = gm_f_eat_qmock9g(t15, t16);
                    if (t17) {
                        gm_l3 = ((uint8_t)1);
                        void * t18 = gm_l0;
                        gm_t9qkh0rsooc8d t19;
                        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)57ULL));
                        uint8_t t20 = gm_f_eat_qmock9g(t18, t19);
                        goto gm_lb2;
                    }
                    {
                        void * t21 = (void *)((uint8_t *)&F.l2);
                        void * t22 = gm_l0;
                        gm_f_parse_param_group_ac8kpvk_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t22);
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                        uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                        if (t23) {
                        } else {
                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 24, 0);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld6_1;
                        }
                        gm_b0_1 t24 = gm_f_push_vbfukt4_sso7d0d((void *)NULL, cx, NULL, t21, &(*(gm_tf2orqcrphmek *)(((uint8_t *)&gm_l5) + 8)));
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                    }
                    void * t25 = gm_l0;
                    gm_t9qkh0rsooc8d t26;
                    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)57ULL));
                    uint8_t t27 = gm_f_eat_qmock9g(t25, t26);
                    uint8_t t28 = (uint8_t)!t27;
                    if (t28) {
                        goto gm_lb2;
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
        void * t29 = gm_l0;
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(gm_skcto6psrjh96));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(27));
        gm_t9qkh0rsooc8d t31;
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)63ULL));
        gm_t0u0j6voh3loe t32 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t29, t31, t30);
        if (gm_unw.kind) {
            goto gm_ld6_1;
        }
        gm_l6 = t32;
        uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t33) {
        } else {
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&F.ret + 24, 0);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld6_1;
        }
        gm_tl874t2atnlh3 t34 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 4));
        {
            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
            uint8_t t36 = gm_l3;
            GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l4 + 0), t35);
            GM_ST(uint8_t, ((uint8_t *)&gm_l4 + 16), t36);
        }
    }
    {
        void * t38 = gm_l0;
        gm_toh0ootodhjue t39 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t38) + 128), t39);
    }
    goto gm_ls40;
gm_ld6_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t42 = gm_l0;
        gm_toh0ootodhjue t43 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t42) + 128), t43);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls40:;
gm_lb1:;
    {
        gm_th2lqbo77pvsc t44 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l4));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), t44);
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
__attribute__((aligned(4))) void gm_f_parse_prefix_type_1rn6mn8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_prefix_type_1rn6mn8 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* name */
    GM_STACK_CHECK(&F, 384u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l2;
    gm_t3fcbuehh3bs2 gm_l3;
    {
        void * t20 = gm_l0;
        gm_f_kind_k239kpg((void *)&gm_l3, t20);
    }
    {
        {
            {
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)8ULL));
                    if (!t22) {
                        goto gm_lb4;
                    }
                    uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)45ULL));
                    if (!t24) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)8ULL));
                    if (!t26) {
                        goto gm_lb5;
                    }
                    uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)47ULL));
                    if (!t28) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)8ULL));
                    if (!t30) {
                        goto gm_lb6;
                    }
                    uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)64ULL));
                    if (!t32) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            void * t33 = gm_l0;
            gm_t9qkh0rsooc8d t34;
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)1ULL));
            gm_f_parse_type_prefix_kfrfcdd((void *)&gm_l2, (void *)NULL, cx, NULL, t33, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)2ULL));
            if (!t36) {
                goto gm_lb7;
            }
            uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)11ULL));
            if (!t38) {
                goto gm_lb7;
            }
            void * t39 = gm_l0;
            gm_f_parse_fn_type_only_0ifghqh((void *)&gm_l2, (void *)NULL, cx, NULL, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)8ULL));
            if (!t41) {
                goto gm_lb8;
            }
            uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)62ULL));
            if (!t43) {
                goto gm_lb8;
            }
            void * t44 = gm_l0;
            gm_t9qkh0rsooc8d t45;
            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)1ULL));
            gm_f_parse_paren_sq1guoi((void *)&gm_l2, (void *)NULL, cx, NULL, t44, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)2ULL));
            if (!t47) {
                goto gm_lb9;
            }
            uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)24ULL));
            if (!t49) {
                goto gm_lb9;
            }
            void * t50 = gm_l0;
            gm_f_parse_struct_lit_86pp62c((void *)&gm_l2, (void *)NULL, cx, NULL, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)2ULL));
            if (!t52) {
                goto gm_lb10;
            }
            uint8_t t53 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)27ULL));
            if (!t54) {
                goto gm_lb10;
            }
            void * t55 = gm_l0;
            gm_f_parse_untagged_union_6vrru2r((void *)&gm_l2, (void *)NULL, cx, NULL, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)2ULL));
            if (!t57) {
                goto gm_lb11;
            }
            uint8_t t58 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)7ULL));
            if (!t59) {
                goto gm_lb11;
            }
            void * t60 = gm_l0;
            gm_f_parse_enum_lit_mkbb9c6((void *)&gm_l2, (void *)NULL, cx, NULL, t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t62 = (uint8_t)(t61 == ((uint8_t)2ULL));
            if (!t62) {
                goto gm_lb12;
            }
            uint8_t t63 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
            uint8_t t64 = (uint8_t)(t63 == ((uint8_t)5ULL));
            if (!t64) {
                goto gm_lb12;
            }
            void * t65 = gm_l0;
            gm_f_parse_effect_lit_cqei081((void *)&gm_l2, (void *)NULL, cx, NULL, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t67 = (uint8_t)(t66 == ((uint8_t)7ULL));
            if (!t67) {
                goto gm_lb13;
            }
            void * t68 = gm_l0;
            gm_t9qkh0rsooc8d t69;
            GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)1ULL));
            gm_f_parse_attributed_00u9rjp((void *)&gm_l2, (void *)NULL, cx, NULL, t68, t69);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb13:;
        {
            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)6ULL));
            if (!t71) {
                goto gm_lb14;
            }
            void * t72 = gm_l0;
            gm_f_parse_intrinsic_4ou54h3((void *)&gm_l2, (void *)NULL, cx, NULL, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t74 = (uint8_t)(t73 == ((uint8_t)0ULL));
            if (!t74) {
                goto gm_lb15;
            }
            gm_b16_8 t75 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
            gm_l1 = t75;
            {
                {
                    gm_b16_8 t76 = gm_l1;
                    gm_b16_8 t77;
                    GM_ST(void *, (uint8_t *)&t77, (void *)(gm_st2dnokm1h0jd));
                    GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(4));
                    uint8_t t78 = (gm_eq0iqiubfm7e(((uint8_t *)&t76), ((uint8_t *)&t77)));
                    if (!t78) {
                        goto gm_lb17;
                    }
                    void * t79 = gm_l0;
                    gm_t9qkh0rsooc8d t80;
                    GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)62ULL));
                    uint8_t t81 = gm_f_nth_is_3fgqmcb(t79, ((uint64_t)1ULL), t80);
                    if (!t81) {
                        goto gm_lb17;
                    }
                    void * t82 = gm_l0;
                    gm_f_parse_cont_type_ljmco4q((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t82);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb17:;
            }
gm_lb16:;
            void * t83 = gm_l0;
            gm_f_parse_type_name_d0ioo05((void *)&gm_l2, (void *)NULL, cx, NULL, t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb15:;
        {
            void * t84 = gm_l0;
            gm_b16_8 t85;
            GM_ST(void *, (uint8_t *)&t85, (void *)(gm_s9rm2mbmo3nku));
            GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(6));
            gm_b0_1 t86 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t84, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            memset(&gm_l2, 0, sizeof gm_l2);
            ((uint8_t *)&gm_l2)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&gm_l2 + 8), GM_ZERO(gm_b0_1));
            goto gm_lb1;
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 41, 70);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l2), 104);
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
__attribute__((aligned(4))) void gm_f_parse_prefix_type_1rn6mn8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_prefix_type_1rn6mn8 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* name */
    GM_STACK_CHECK(&F, 384u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l2;
    gm_t3fcbuehh3bs2 gm_l3;
    {
        void * t20 = gm_l0;
        gm_f_kind_k239kpg((void *)&gm_l3, t20);
    }
    {
        {
            {
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)8ULL));
                    if (!t22) {
                        goto gm_lb4;
                    }
                    uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)45ULL));
                    if (!t24) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)8ULL));
                    if (!t26) {
                        goto gm_lb5;
                    }
                    uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)47ULL));
                    if (!t28) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)8ULL));
                    if (!t30) {
                        goto gm_lb6;
                    }
                    uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)64ULL));
                    if (!t32) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            void * t33 = gm_l0;
            gm_t9qkh0rsooc8d t34;
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)1ULL));
            gm_f_parse_type_prefix_kfrfcdd_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t33, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)2ULL));
            if (!t36) {
                goto gm_lb7;
            }
            uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)11ULL));
            if (!t38) {
                goto gm_lb7;
            }
            void * t39 = gm_l0;
            gm_f_parse_fn_type_only_0ifghqh_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)8ULL));
            if (!t41) {
                goto gm_lb8;
            }
            uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)62ULL));
            if (!t43) {
                goto gm_lb8;
            }
            void * t44 = gm_l0;
            gm_t9qkh0rsooc8d t45;
            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)1ULL));
            gm_f_parse_paren_sq1guoi_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t44, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)2ULL));
            if (!t47) {
                goto gm_lb9;
            }
            uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)24ULL));
            if (!t49) {
                goto gm_lb9;
            }
            void * t50 = gm_l0;
            gm_f_parse_struct_lit_86pp62c_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)2ULL));
            if (!t52) {
                goto gm_lb10;
            }
            uint8_t t53 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)27ULL));
            if (!t54) {
                goto gm_lb10;
            }
            void * t55 = gm_l0;
            gm_f_parse_untagged_union_6vrru2r_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)2ULL));
            if (!t57) {
                goto gm_lb11;
            }
            uint8_t t58 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)7ULL));
            if (!t59) {
                goto gm_lb11;
            }
            void * t60 = gm_l0;
            gm_f_parse_enum_lit_mkbb9c6_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t62 = (uint8_t)(t61 == ((uint8_t)2ULL));
            if (!t62) {
                goto gm_lb12;
            }
            uint8_t t63 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
            uint8_t t64 = (uint8_t)(t63 == ((uint8_t)5ULL));
            if (!t64) {
                goto gm_lb12;
            }
            void * t65 = gm_l0;
            gm_f_parse_effect_lit_cqei081_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t67 = (uint8_t)(t66 == ((uint8_t)7ULL));
            if (!t67) {
                goto gm_lb13;
            }
            void * t68 = gm_l0;
            gm_t9qkh0rsooc8d t69;
            GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)1ULL));
            gm_f_parse_attributed_00u9rjp_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t68, t69);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb13:;
        {
            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)6ULL));
            if (!t71) {
                goto gm_lb14;
            }
            void * t72 = gm_l0;
            gm_f_parse_intrinsic_4ou54h3_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t74 = (uint8_t)(t73 == ((uint8_t)0ULL));
            if (!t74) {
                goto gm_lb15;
            }
            gm_b16_8 t75 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
            gm_l1 = t75;
            {
                {
                    gm_b16_8 t76 = gm_l1;
                    gm_b16_8 t77;
                    GM_ST(void *, (uint8_t *)&t77, (void *)(gm_st2dnokm1h0jd));
                    GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(4));
                    uint8_t t78 = (gm_eq0iqiubfm7e(((uint8_t *)&t76), ((uint8_t *)&t77)));
                    if (!t78) {
                        goto gm_lb17;
                    }
                    void * t79 = gm_l0;
                    gm_t9qkh0rsooc8d t80;
                    GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)62ULL));
                    uint8_t t81 = gm_f_nth_is_3fgqmcb(t79, ((uint64_t)1ULL), t80);
                    if (!t81) {
                        goto gm_lb17;
                    }
                    void * t82 = gm_l0;
                    gm_f_parse_cont_type_ljmco4q_sso7d0d((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t82);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb17:;
            }
gm_lb16:;
            void * t83 = gm_l0;
            gm_f_parse_type_name_d0ioo05_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb15:;
        {
            void * t84 = gm_l0;
            gm_b16_8 t85;
            GM_ST(void *, (uint8_t *)&t85, (void *)(gm_s9rm2mbmo3nku));
            GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(6));
            gm_b0_1 t86 = gm_f_expected_5famfb9_sso7d0d((void *)NULL, cx, NULL, t84, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            memset(&gm_l2, 0, sizeof gm_l2);
            ((uint8_t *)&gm_l2)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&gm_l2 + 8), GM_ZERO(gm_b0_1));
            goto gm_lb1;
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 41, 70);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l2), 104);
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
inline __attribute__((aligned(4))) void gm_f_parse_type_2m93dtq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_type_2m93dtq F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 732u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5si4verbkncp gm_l3;
    gm_t9qkh0rsooc8d gm_l4;
    gm_t5asan7c3lidi gm_l5;
    gm_t5asan7c3lidi gm_l6;
    {
        void * t4 = gm_l0;
        gm_t9qkh0rsooc8d t5 = gm_f_enter_5bf793b((void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t5;
        uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
        if (t6) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t7 = gm_l0;
            gm_f_parse_prefix_type_1rn6mn8((void *)&gm_l5, (void *)NULL, cx, NULL, t7);
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
        }
        uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
        if (t8) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l1), (((uint8_t *)&gm_l5) + 8), 96);
        }
        void * t9 = gm_l0;
        gm_t9qkh0rsooc8d t10;
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)46ULL));
        uint8_t t11 = gm_f_eat_qmock9g(t9, t10);
        uint8_t t12 = (uint8_t)!t11;
        if (t12) {
            gm_t5si4verbkncp t13 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l1));
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.ret + 8), t13);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
        {
            void * t14 = gm_l0;
            gm_f_parse_type_2m93dtq((void *)&gm_l6, (void *)NULL, cx, NULL, t14);
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
        }
        uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t15) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l6) + 8), 96);
        }
        void * t16 = gm_l0;
        void * t17 = (void *)((uint8_t *)&F.l1);
        void * t18 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t19 = gm_f_check_optional_error_84lvj6v((void *)NULL, cx, NULL, t16, t17, t18);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            void * t20 = gm_l0;
            void * t21 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l1)));
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
            void * t22 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l2)));
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
            gm_t3mf58gv9kf3n t23;
            GM_ST(void *, ((uint8_t *)&t23 + 0), t21);
            GM_ST(void *, ((uint8_t *)&t23 + 8), t22);
            gm_tl874t2atnlh3 t24 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 80));
            gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 80));
            gm_tgred596vnmpr t26;
            memset(&t26, 0, sizeof t26);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)28ULL));
            GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t26 + 8), t23);
            gm_tl874t2atnlh3 t27 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t24), GM_CONV(gm_cseahvg8v7p0vs, t25)));
            gm_f_mk_expr_53qj7nd((void *)&gm_l3, t20, &t26, GM_CONV(gm_cseahvg8v7p0vs, t27));
        }
    }
    {
        void * t29 = gm_l0;
        gm_f_leave_rb20u32(t29);
    }
    goto gm_ls30;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t32 = gm_l0;
        gm_f_leave_rb20u32(t32);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls30:;
gm_lb1:;
    {
        gm_t5si4verbkncp t33 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&gm_l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t33);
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
inline __attribute__((aligned(4))) void gm_f_parse_type_2m93dtq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_type_2m93dtq F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 732u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5si4verbkncp gm_l3;
    gm_t9qkh0rsooc8d gm_l4;
    gm_t5asan7c3lidi gm_l5;
    gm_t5asan7c3lidi gm_l6;
    {
        void * t4 = gm_l0;
        gm_t9qkh0rsooc8d t5 = gm_f_enter_5bf793b_sso7d0d((void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t5;
        uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
        if (t6) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t7 = gm_l0;
            gm_f_parse_prefix_type_1rn6mn8_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t7);
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
        }
        uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
        if (t8) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l1), (((uint8_t *)&gm_l5) + 8), 96);
        }
        void * t9 = gm_l0;
        gm_t9qkh0rsooc8d t10;
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)46ULL));
        uint8_t t11 = gm_f_eat_qmock9g(t9, t10);
        uint8_t t12 = (uint8_t)!t11;
        if (t12) {
            gm_t5si4verbkncp t13 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l1));
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.ret + 8), t13);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
        {
            void * t14 = gm_l0;
            gm_f_parse_type_2m93dtq_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t14);
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
        }
        uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t15) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l6) + 8), 96);
        }
        void * t16 = gm_l0;
        void * t17 = (void *)((uint8_t *)&F.l1);
        void * t18 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t19 = gm_f_check_optional_error_84lvj6v_sso7d0d((void *)NULL, cx, NULL, t16, t17, t18);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            void * t20 = gm_l0;
            void * t21 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l1)));
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
            void * t22 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l2)));
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
            gm_t3mf58gv9kf3n t23;
            GM_ST(void *, ((uint8_t *)&t23 + 0), t21);
            GM_ST(void *, ((uint8_t *)&t23 + 8), t22);
            gm_tl874t2atnlh3 t24 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 80));
            gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 80));
            gm_tgred596vnmpr t26;
            memset(&t26, 0, sizeof t26);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)28ULL));
            GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t26 + 8), t23);
            gm_tl874t2atnlh3 t27 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t24), GM_CONV(gm_cseahvg8v7p0vs, t25)));
            gm_f_mk_expr_53qj7nd((void *)&gm_l3, t20, &t26, GM_CONV(gm_cseahvg8v7p0vs, t27));
        }
    }
    {
        void * t29 = gm_l0;
        gm_f_leave_rb20u32(t29);
    }
    goto gm_ls30;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t32 = gm_l0;
        gm_f_leave_rb20u32(t32);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls30:;
gm_lb1:;
    {
        gm_t5si4verbkncp t33 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&gm_l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t33);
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
inline __attribute__((aligned(4))) void gm_f_parse_type_name_d0ioo05(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_type_name_d0ioo05 F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l1; /* id */
    uint32_t gm_l3; /* start */
    gm_t08olq97rscn3 gm_l4; /* name */
    gm_th2lqbo77pvsc gm_l5; /* args */
    GM_STACK_CHECK(&F, 960u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4jn8fl3lmk5k gm_l6;
    uint8_t gm_l7;
    gm_t3fcbuehh3bs2 gm_l8;
    gm_t4jn8fl3lmk5k gm_l9;
    gm_thk954m1ol1ig gm_l10;
    {
        void * t10 = gm_l0;
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_s9rm2mbmo3nku));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(6));
        gm_f_parse_ident_n2c6b75((void *)&gm_l6, (void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t12) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l6) + 8), 32);
    }
    {
        void * t13 = gm_l0;
        gm_t08olq97rscn3 t14 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l1));
        gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l1) + 16));
        gm_tgred596vnmpr t16;
        memset(&t16, 0, sizeof t16);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)6ULL));
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t16 + 8), t14);
        gm_f_mk_expr_53qj7nd((void *)&F.l2, t13, &t16, GM_CONV(gm_cseahvg8v7p0vs, t15));
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                uint32_t t17 = GM_LD(uint32_t, ((((uint8_t *)&F.l2) + 80) + 4));
                gm_l3 = t17;
                {
                    {
                        void * t18 = gm_l0;
                        gm_t9qkh0rsooc8d t19;
                        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)59ULL));
                        uint8_t t20 = gm_f_at_54906rm(t18, t19);
                        if (!t20) {
                            goto gm_lb5;
                        }
                        {
                            void * t21 = gm_l0;
                            gm_f_nth_c0r2nvs((void *)&gm_l8, t21, ((uint64_t)1ULL));
                        }
                        {
                            {
                                uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                uint8_t t23 = (uint8_t)(t22 == ((uint8_t)0ULL));
                                if (!t23) {
                                    goto gm_lb7;
                                }
                                gm_l7 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l7 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 64, 27);
                        }
gm_lb6:;
                        uint8_t t24 = gm_l7;
                        if (!t24) {
                            goto gm_lb5;
                        }
                        {
                            void * t25 = gm_l0;
                            gm_tm4pc0emhrv1g t26;
                            gm_f_bump_q2i40re((void *)&t26, t25);
                        }
                        {
                            void * t27 = gm_l0;
                            gm_b16_8 t28;
                            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_s1pvh8pfrs3ir));
                            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(6));
                            gm_f_parse_ident_n2c6b75((void *)&gm_l9, (void *)NULL, cx, NULL, t27, t28);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                        if (t29) {
                        } else {
                            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l4), (((uint8_t *)&gm_l9) + 8), 32);
                        }
                        {
                            void * t30 = gm_l0;
                            void * t31 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l2)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t08olq97rscn3 t32 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
                            gm_tioie2ju3q4ul t33;
                            GM_ST(void *, ((uint8_t *)&t33 + 0), t31);
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t33 + 8), t32);
                            void * t34 = gm_l0;
                            uint32_t t35 = gm_l3;
                            gm_tgred596vnmpr t36;
                            GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t36 + 48, 0);
                            GM_ST(uint64_t, (uint8_t *)&t36 + 56, 0);
                            GM_ST(uint64_t, (uint8_t *)&t36 + 64, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)21ULL));
                            GM_ST(gm_tioie2ju3q4ul, ((uint8_t *)&t36 + 8), t33);
                            gm_tl874t2atnlh3 t37 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t34, t35));
                            gm_f_mk_expr_53qj7nd((void *)&F.l2, t30, &t36, GM_CONV(gm_cseahvg8v7p0vs, t37));
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t38 = gm_l0;
                    gm_t9qkh0rsooc8d t39;
                    GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)62ULL));
                    uint8_t t40 = gm_f_at_54906rm(t38, t39);
                    if (t40) {
                        {
                            void * t41 = gm_l0;
                            gm_f_parse_call_args_32e205h((void *)&gm_l10, (void *)NULL, cx, NULL, t41);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t42 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                        if (t42) {
                        } else {
                            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l5), (((uint8_t *)&gm_l10) + 8), 24);
                        }
                        {
                            void * t43 = gm_l0;
                            void * t44 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l2)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 16));
                            gm_tlljg61a2ctgq t47;
                            GM_ST(uint8_t, (uint8_t *)&t47 + 25, 0);
                            GM_ST(uint16_t, (uint8_t *)&t47 + 26, 0);
                            GM_ST(uint32_t, (uint8_t *)&t47 + 28, 0);
                            GM_ST(void *, ((uint8_t *)&t47 + 0), t44);
                            GM_ST(gm_b16_8, ((uint8_t *)&t47 + 8), t45);
                            GM_ST(uint8_t, ((uint8_t *)&t47 + 24), t46);
                            void * t48 = gm_l0;
                            uint32_t t49 = gm_l3;
                            gm_tgred596vnmpr t50;
                            memset(&t50, 0, sizeof t50);
                            GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)18ULL));
                            GM_ST(gm_tlljg61a2ctgq, ((uint8_t *)&t50 + 8), t47);
                            gm_tl874t2atnlh3 t51 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t48, t49));
                            gm_f_mk_expr_53qj7nd((void *)&F.l2, t43, &t50, GM_CONV(gm_cseahvg8v7p0vs, t51));
                        }
                    } else {
                        goto gm_lb1;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_t5si4verbkncp t52 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t52);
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
inline __attribute__((aligned(4))) void gm_f_parse_type_name_d0ioo05_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_type_name_d0ioo05 F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l1; /* id */
    uint32_t gm_l3; /* start */
    gm_t08olq97rscn3 gm_l4; /* name */
    gm_th2lqbo77pvsc gm_l5; /* args */
    GM_STACK_CHECK(&F, 960u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4jn8fl3lmk5k gm_l6;
    uint8_t gm_l7;
    gm_t3fcbuehh3bs2 gm_l8;
    gm_t4jn8fl3lmk5k gm_l9;
    gm_thk954m1ol1ig gm_l10;
    {
        void * t10 = gm_l0;
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_s9rm2mbmo3nku));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(6));
        gm_f_parse_ident_n2c6b75_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t12) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l6) + 8), 32);
    }
    {
        void * t13 = gm_l0;
        gm_t08olq97rscn3 t14 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l1));
        gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l1) + 16));
        gm_tgred596vnmpr t16;
        memset(&t16, 0, sizeof t16);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)6ULL));
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t16 + 8), t14);
        gm_f_mk_expr_53qj7nd((void *)&F.l2, t13, &t16, GM_CONV(gm_cseahvg8v7p0vs, t15));
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                uint32_t t17 = GM_LD(uint32_t, ((((uint8_t *)&F.l2) + 80) + 4));
                gm_l3 = t17;
                {
                    {
                        void * t18 = gm_l0;
                        gm_t9qkh0rsooc8d t19;
                        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)59ULL));
                        uint8_t t20 = gm_f_at_54906rm(t18, t19);
                        if (!t20) {
                            goto gm_lb5;
                        }
                        {
                            void * t21 = gm_l0;
                            gm_f_nth_c0r2nvs((void *)&gm_l8, t21, ((uint64_t)1ULL));
                        }
                        {
                            {
                                uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                uint8_t t23 = (uint8_t)(t22 == ((uint8_t)0ULL));
                                if (!t23) {
                                    goto gm_lb7;
                                }
                                gm_l7 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l7 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 64, 27);
                        }
gm_lb6:;
                        uint8_t t24 = gm_l7;
                        if (!t24) {
                            goto gm_lb5;
                        }
                        {
                            void * t25 = gm_l0;
                            gm_tm4pc0emhrv1g t26;
                            gm_f_bump_q2i40re((void *)&t26, t25);
                        }
                        {
                            void * t27 = gm_l0;
                            gm_b16_8 t28;
                            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_s1pvh8pfrs3ir));
                            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(6));
                            gm_f_parse_ident_n2c6b75_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t27, t28);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                        if (t29) {
                        } else {
                            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l4), (((uint8_t *)&gm_l9) + 8), 32);
                        }
                        {
                            void * t30 = gm_l0;
                            void * t31 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l2)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t08olq97rscn3 t32 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
                            gm_tioie2ju3q4ul t33;
                            GM_ST(void *, ((uint8_t *)&t33 + 0), t31);
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t33 + 8), t32);
                            void * t34 = gm_l0;
                            uint32_t t35 = gm_l3;
                            gm_tgred596vnmpr t36;
                            GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t36 + 48, 0);
                            GM_ST(uint64_t, (uint8_t *)&t36 + 56, 0);
                            GM_ST(uint64_t, (uint8_t *)&t36 + 64, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)21ULL));
                            GM_ST(gm_tioie2ju3q4ul, ((uint8_t *)&t36 + 8), t33);
                            gm_tl874t2atnlh3 t37 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t34, t35));
                            gm_f_mk_expr_53qj7nd((void *)&F.l2, t30, &t36, GM_CONV(gm_cseahvg8v7p0vs, t37));
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t38 = gm_l0;
                    gm_t9qkh0rsooc8d t39;
                    GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)62ULL));
                    uint8_t t40 = gm_f_at_54906rm(t38, t39);
                    if (t40) {
                        {
                            void * t41 = gm_l0;
                            gm_f_parse_call_args_32e205h_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t41);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t42 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                        if (t42) {
                        } else {
                            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l5), (((uint8_t *)&gm_l10) + 8), 24);
                        }
                        {
                            void * t43 = gm_l0;
                            void * t44 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l2)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 16));
                            gm_tlljg61a2ctgq t47;
                            GM_ST(uint8_t, (uint8_t *)&t47 + 25, 0);
                            GM_ST(uint16_t, (uint8_t *)&t47 + 26, 0);
                            GM_ST(uint32_t, (uint8_t *)&t47 + 28, 0);
                            GM_ST(void *, ((uint8_t *)&t47 + 0), t44);
                            GM_ST(gm_b16_8, ((uint8_t *)&t47 + 8), t45);
                            GM_ST(uint8_t, ((uint8_t *)&t47 + 24), t46);
                            void * t48 = gm_l0;
                            uint32_t t49 = gm_l3;
                            gm_tgred596vnmpr t50;
                            memset(&t50, 0, sizeof t50);
                            GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)18ULL));
                            GM_ST(gm_tlljg61a2ctgq, ((uint8_t *)&t50 + 8), t47);
                            gm_tl874t2atnlh3 t51 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t48, t49));
                            gm_f_mk_expr_53qj7nd((void *)&F.l2, t43, &t50, GM_CONV(gm_cseahvg8v7p0vs, t51));
                        }
                    } else {
                        goto gm_lb1;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_t5si4verbkncp t52 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t52);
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
inline __attribute__((aligned(4))) void gm_f_parse_type_operand_7guq29a(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_parse_type_operand_7guq29a F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* mode */
    GM_STACK_CHECK(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t5asan7c3lidi gm_l2;
    gm_t9qkh0rsooc8d gm_l3;
    {
        void * t4 = gm_l0;
        gm_t9qkh0rsooc8d t5 = gm_f_enter_5bf793b((void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t5;
        uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t6) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_t9qkh0rsooc8d t7 = gm_l1;
        uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&t7) + 0));
        uint8_t t9 = (uint8_t)((t8 == ((uint8_t)1ULL)));
        gm_t9qkh0rsooc8d t10;
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)1ULL));
        if (t9) {
            void * t11 = gm_l0;
            gm_f_parse_prefix_type_1rn6mn8((void *)&F.ret, (void *)NULL, cx, NULL, t11);
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
        void * t12 = gm_l0;
        gm_f_parse_postfix_ao4kstr((void *)&gm_l2, (void *)NULL, cx, NULL, t12, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
    }
    {
        void * t14 = gm_l0;
        gm_f_leave_rb20u32(t14);
    }
    goto gm_ls15;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t17 = gm_l0;
        gm_f_leave_rb20u32(t17);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls15:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 104);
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
inline __attribute__((aligned(4))) void gm_f_parse_type_operand_7guq29a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_parse_type_operand_7guq29a F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* mode */
    GM_STACK_CHECK(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t5asan7c3lidi gm_l2;
    gm_t9qkh0rsooc8d gm_l3;
    {
        void * t4 = gm_l0;
        gm_t9qkh0rsooc8d t5 = gm_f_enter_5bf793b_sso7d0d((void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t5;
        uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t6) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_t9qkh0rsooc8d t7 = gm_l1;
        uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&t7) + 0));
        uint8_t t9 = (uint8_t)((t8 == ((uint8_t)1ULL)));
        gm_t9qkh0rsooc8d t10;
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)1ULL));
        if (t9) {
            void * t11 = gm_l0;
            gm_f_parse_prefix_type_1rn6mn8_sso7d0d((void *)&F.ret, (void *)NULL, cx, NULL, t11);
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
        void * t12 = gm_l0;
        gm_f_parse_postfix_ao4kstr_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t12, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
    }
    {
        void * t14 = gm_l0;
        gm_f_leave_rb20u32(t14);
    }
    goto gm_ls15;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t17 = gm_l0;
        gm_f_leave_rb20u32(t17);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls15:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 104);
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
__attribute__((aligned(4))) void gm_f_parse_type_prefix_kfrfcdd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_parse_type_prefix_kfrfcdd F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* mode */
    uint32_t gm_l2; /* start */
    uint8_t gm_l4; /* is_const */
    uint8_t gm_l6; /* is_const */
    uint8_t gm_l8; /* is_const */
    void * gm_l11; /* length */
    GM_STACK_CHECK(&F, 2903u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t5asan7c3lidi gm_l14;
    gm_t5asan7c3lidi gm_l15;
    gm_t5asan7c3lidi gm_l16;
    gm_t5asan7c3lidi gm_l17;
    gm_t5asan7c3lidi gm_l18;
    gm_t5asan7c3lidi gm_l19;
    gm_t0u0j6voh3loe gm_l20;
    gm_t5asan7c3lidi gm_l21;
    void * t6 = gm_l0;
    uint32_t t7 = gm_f_lo_fp82gt4(t6);
    gm_l2 = t7;
    void * t8 = gm_l0;
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)45ULL));
    uint8_t t10 = gm_f_eat_qmock9g(t8, t9);
    if (t10) {
        {
            void * t11 = gm_l0;
            gm_t9qkh0rsooc8d t12 = gm_l1;
            gm_f_parse_type_operand_7guq29a((void *)&gm_l14, (void *)NULL, cx, NULL, t11, t12);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
        if (t13) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l14) + 8), 96);
        }
        {
            void * t14 = gm_l0;
            void * t15 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t16 = gm_l0;
            uint32_t t17 = gm_l2;
            gm_tgred596vnmpr t18;
            memset(&t18, 0, sizeof t18);
            GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)23ULL));
            GM_ST(void *, ((uint8_t *)&t18 + 8), t15);
            gm_tl874t2atnlh3 t19 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t16, t17));
            gm_t5si4verbkncp t20;
            gm_f_mk_expr_53qj7nd((void *)&t20, t14, &t18, GM_CONV(gm_cseahvg8v7p0vs, t19));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t20);
            goto gm_fdone;
        }
    }
    void * t21 = gm_l0;
    gm_t9qkh0rsooc8d t22;
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)47ULL));
    uint8_t t23 = gm_f_eat_qmock9g(t21, t22);
    if (t23) {
        void * t24 = gm_l0;
        uint8_t t25 = gm_f_eat_const_0ntbpcs(t24);
        gm_l4 = t25;
        {
            void * t26 = gm_l0;
            gm_t9qkh0rsooc8d t27 = gm_l1;
            gm_f_parse_type_operand_7guq29a((void *)&gm_l15, (void *)NULL, cx, NULL, t26, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t28 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
        if (t28) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l15) + 8), 96);
        }
        {
            void * t29 = gm_l0;
            uint8_t t30 = gm_l4;
            void * t31 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l5)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tgtub0v94d5u5 t32;
            GM_ST(uint8_t, (uint8_t *)&t32 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t32 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t32 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t32 + 0), t30);
            GM_ST(void *, ((uint8_t *)&t32 + 8), t31);
            void * t33 = gm_l0;
            uint32_t t34 = gm_l2;
            gm_tgred596vnmpr t35;
            memset(&t35, 0, sizeof t35);
            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)24ULL));
            GM_ST(gm_tgtub0v94d5u5, ((uint8_t *)&t35 + 8), t32);
            gm_tl874t2atnlh3 t36 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t33, t34));
            gm_t5si4verbkncp t37;
            gm_f_mk_expr_53qj7nd((void *)&t37, t29, &t35, GM_CONV(gm_cseahvg8v7p0vs, t36));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t37);
            goto gm_fdone;
        }
    }
    void * t38 = gm_l0;
    gm_t9qkh0rsooc8d t39;
    GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)64ULL));
    uint8_t t40 = gm_f_eat_qmock9g(t38, t39);
    uint8_t t41 = (uint8_t)!t40;
    if (t41) {
        void * t42 = gm_l0;
        gm_b16_8 t43;
        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s9rm2mbmo3nku));
        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(6));
        gm_b0_1 t44 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t42, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t45 = gm_l0;
    gm_t9qkh0rsooc8d t46;
    GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)65ULL));
    uint8_t t47 = gm_f_eat_qmock9g(t45, t46);
    if (t47) {
        void * t48 = gm_l0;
        uint8_t t49 = gm_f_eat_const_0ntbpcs(t48);
        gm_l6 = t49;
        {
            void * t50 = gm_l0;
            gm_t9qkh0rsooc8d t51 = gm_l1;
            gm_f_parse_type_operand_7guq29a((void *)&gm_l16, (void *)NULL, cx, NULL, t50, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t52 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
        if (t52) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l16) + 8), 96);
        }
        {
            void * t53 = gm_l0;
            uint8_t t54 = gm_l6;
            void * t55 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l7)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tgtub0v94d5u5 t56;
            GM_ST(uint8_t, (uint8_t *)&t56 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t56 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t56 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t56 + 0), t54);
            GM_ST(void *, ((uint8_t *)&t56 + 8), t55);
            void * t57 = gm_l0;
            uint32_t t58 = gm_l2;
            gm_tgred596vnmpr t59;
            memset(&t59, 0, sizeof t59);
            GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)25ULL));
            GM_ST(gm_tgtub0v94d5u5, ((uint8_t *)&t59 + 8), t56);
            gm_tl874t2atnlh3 t60 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t57, t58));
            gm_t5si4verbkncp t61;
            gm_f_mk_expr_53qj7nd((void *)&t61, t53, &t59, GM_CONV(gm_cseahvg8v7p0vs, t60));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t61);
            goto gm_fdone;
        }
    }
    {
        {
            void * t62 = gm_l0;
            gm_t9qkh0rsooc8d t63;
            GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)47ULL));
            uint8_t t64 = gm_f_at_54906rm(t62, t63);
            if (!t64) {
                goto gm_lb2;
            }
            void * t65 = gm_l0;
            gm_t9qkh0rsooc8d t66;
            GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)65ULL));
            uint8_t t67 = gm_f_nth_is_3fgqmcb(t65, ((uint64_t)1ULL), t66);
            if (!t67) {
                goto gm_lb2;
            }
            {
                void * t68 = gm_l0;
                gm_tm4pc0emhrv1g t69;
                gm_f_bump_q2i40re((void *)&t69, t68);
            }
            {
                void * t70 = gm_l0;
                gm_tm4pc0emhrv1g t71;
                gm_f_bump_q2i40re((void *)&t71, t70);
            }
            void * t72 = gm_l0;
            uint8_t t73 = gm_f_eat_const_0ntbpcs(t72);
            gm_l8 = t73;
            {
                void * t74 = gm_l0;
                gm_t9qkh0rsooc8d t75 = gm_l1;
                gm_f_parse_type_operand_7guq29a((void *)&gm_l17, (void *)NULL, cx, NULL, t74, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t76 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
            if (t76) {
            } else {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                memmove(((uint8_t *)&F.l9), (((uint8_t *)&gm_l17) + 8), 96);
            }
            {
                void * t77 = gm_l0;
                uint8_t t78 = gm_l8;
                void * t79 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l9)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tgtub0v94d5u5 t80;
                GM_ST(uint8_t, (uint8_t *)&t80 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t80 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t80 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t80 + 0), t78);
                GM_ST(void *, ((uint8_t *)&t80 + 8), t79);
                void * t81 = gm_l0;
                uint32_t t82 = gm_l2;
                gm_tgred596vnmpr t83;
                memset(&t83, 0, sizeof t83);
                GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)26ULL));
                GM_ST(gm_tgtub0v94d5u5, ((uint8_t *)&t83 + 8), t80);
                gm_tl874t2atnlh3 t84 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t81, t82));
                gm_t5si4verbkncp t85;
                gm_f_mk_expr_53qj7nd((void *)&t85, t77, &t83, GM_CONV(gm_cseahvg8v7p0vs, t84));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t85);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            {
                void * t86 = gm_l0;
                gm_t3fcbuehh3bs2 t87;
                gm_f_kind_k239kpg((void *)&t87, t86);
                uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&t87) + 0));
                uint8_t t89 = (uint8_t)((t88 == ((uint8_t)1ULL)));
                if (!t89) {
                    goto gm_lb4;
                }
            }
            void * t90 = gm_l0;
            gm_t9qkh0rsooc8d t91;
            GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)65ULL));
            uint8_t t92 = gm_f_nth_is_3fgqmcb(t90, ((uint64_t)1ULL), t91);
            if (!t92) {
                goto gm_lb4;
            }
            {
                void * t93 = gm_l0;
                gm_tm4pc0emhrv1g t94;
                gm_f_bump_q2i40re((void *)&t94, t93);
            }
            {
                void * t95 = gm_l0;
                gm_tm4pc0emhrv1g t96;
                gm_f_bump_q2i40re((void *)&t96, t95);
            }
            {
                void * t97 = gm_l0;
                gm_t9qkh0rsooc8d t98 = gm_l1;
                gm_f_parse_type_operand_7guq29a((void *)&gm_l18, (void *)NULL, cx, NULL, t97, t98);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t99 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
            if (t99) {
            } else {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l18) + 8), 96);
            }
            {
                void * t100 = gm_l0;
                void * t101 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l10)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t3mf58gv9kf3n t102;
                GM_ST(void *, ((uint8_t *)&t102 + 0), ((void *)0));
                GM_ST(void *, ((uint8_t *)&t102 + 8), t101);
                void * t103 = gm_l0;
                uint32_t t104 = gm_l2;
                gm_tgred596vnmpr t105;
                memset(&t105, 0, sizeof t105);
                GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)27ULL));
                GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t105 + 8), t102);
                gm_tl874t2atnlh3 t106 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t103, t104));
                gm_t5si4verbkncp t107;
                gm_f_mk_expr_53qj7nd((void *)&t107, t100, &t105, GM_CONV(gm_cseahvg8v7p0vs, t106));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t107);
                goto gm_fdone;
            }
        }
gm_lb4:;
    }
gm_lb3:;
    {
        void * t108 = gm_l0;
        gm_toh0ootodhjue t109;
        GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t109 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t109 + 2), ((uint8_t)0));
        gm_f_parse_expr_in_45seo3h((void *)&gm_l19, (void *)NULL, cx, NULL, t108, t109);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t110 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
    if (t110) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t111 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l19) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t111;
    }
    void * t112 = gm_l0;
    gm_t9qkh0rsooc8d t113;
    GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)57ULL));
    uint8_t t114 = gm_f_at_54906rm(t112, t113);
    if (t114) {
        {
            void * t115 = gm_l0;
            gm_tl874t2atnlh3 t116 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t115));
            gm_b16_8 t117;
            GM_ST(void *, (uint8_t *)&t117, (void *)(gm_sc71n5mgucblh));
            GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(49));
            gm_t4gut2c9fj1kt t118;
            gm_f_error_s6hn871((void *)&t118, (void *)NULL, cx, NULL, t116, t117);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l12 = t118;
        }
        void * t119 = (void *)((uint8_t *)&F.l12);
        gm_b16_8 t120;
        GM_ST(void *, (uint8_t *)&t120, (void *)(gm_spferj7kepn49));
        GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(114));
        gm_b0_1 t121 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t119, t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t122 = gm_l0;
            gm_b0_1 t123 = gm_f_fail_diag_u0q4kp3((void *)NULL, cx, NULL, t122, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l12)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
    }
    void * t124 = gm_l0;
    gm_b16_8 t125;
    GM_ST(void *, (uint8_t *)&t125, (void *)(gm_sh7ob55fi0i62));
    GM_ST(uintptr_t, (uint8_t *)&t125 + 8, (uintptr_t)(25));
    gm_t9qkh0rsooc8d t126;
    GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)65ULL));
    gm_t0u0j6voh3loe t127 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t124, t126, t125);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l20 = t127;
    uint8_t t128 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
    if (t128) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t129 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l20) + 4));
    {
        void * t130 = gm_l0;
        gm_t9qkh0rsooc8d t131 = gm_l1;
        gm_f_parse_type_operand_7guq29a((void *)&gm_l21, (void *)NULL, cx, NULL, t130, t131);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t132 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
    if (t132) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l13), (((uint8_t *)&gm_l21) + 8), 96);
    }
    {
        void * t133 = gm_l0;
        void * t134 = gm_l11;
        void * t135 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l13)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t3mf58gv9kf3n t136;
        GM_ST(void *, ((uint8_t *)&t136 + 0), t134);
        GM_ST(void *, ((uint8_t *)&t136 + 8), t135);
        void * t137 = gm_l0;
        uint32_t t138 = gm_l2;
        gm_tgred596vnmpr t139;
        memset(&t139, 0, sizeof t139);
        GM_ST(uint8_t, ((uint8_t *)&t139 + 0), ((uint8_t)27ULL));
        GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t139 + 8), t136);
        gm_tl874t2atnlh3 t140 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t137, t138));
        gm_t5si4verbkncp t141;
        gm_f_mk_expr_53qj7nd((void *)&t141, t133, &t139, GM_CONV(gm_cseahvg8v7p0vs, t140));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t141);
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
__attribute__((aligned(4))) void gm_f_parse_type_prefix_kfrfcdd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_parse_type_prefix_kfrfcdd F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* mode */
    uint32_t gm_l2; /* start */
    uint8_t gm_l4; /* is_const */
    uint8_t gm_l6; /* is_const */
    uint8_t gm_l8; /* is_const */
    void * gm_l11; /* length */
    GM_STACK_CHECK(&F, 2903u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t5asan7c3lidi gm_l14;
    gm_t5asan7c3lidi gm_l15;
    gm_t5asan7c3lidi gm_l16;
    gm_t5asan7c3lidi gm_l17;
    gm_t5asan7c3lidi gm_l18;
    gm_t5asan7c3lidi gm_l19;
    gm_t0u0j6voh3loe gm_l20;
    gm_t5asan7c3lidi gm_l21;
    void * t6 = gm_l0;
    uint32_t t7 = gm_f_lo_fp82gt4(t6);
    gm_l2 = t7;
    void * t8 = gm_l0;
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)45ULL));
    uint8_t t10 = gm_f_eat_qmock9g(t8, t9);
    if (t10) {
        {
            void * t11 = gm_l0;
            gm_t9qkh0rsooc8d t12 = gm_l1;
            gm_f_parse_type_operand_7guq29a_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t11, t12);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
        if (t13) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l14) + 8), 96);
        }
        {
            void * t14 = gm_l0;
            void * t15 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t16 = gm_l0;
            uint32_t t17 = gm_l2;
            gm_tgred596vnmpr t18;
            memset(&t18, 0, sizeof t18);
            GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)23ULL));
            GM_ST(void *, ((uint8_t *)&t18 + 8), t15);
            gm_tl874t2atnlh3 t19 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t16, t17));
            gm_t5si4verbkncp t20;
            gm_f_mk_expr_53qj7nd((void *)&t20, t14, &t18, GM_CONV(gm_cseahvg8v7p0vs, t19));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t20);
            goto gm_fdone;
        }
    }
    void * t21 = gm_l0;
    gm_t9qkh0rsooc8d t22;
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)47ULL));
    uint8_t t23 = gm_f_eat_qmock9g(t21, t22);
    if (t23) {
        void * t24 = gm_l0;
        uint8_t t25 = gm_f_eat_const_0ntbpcs(t24);
        gm_l4 = t25;
        {
            void * t26 = gm_l0;
            gm_t9qkh0rsooc8d t27 = gm_l1;
            gm_f_parse_type_operand_7guq29a_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t26, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t28 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
        if (t28) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l15) + 8), 96);
        }
        {
            void * t29 = gm_l0;
            uint8_t t30 = gm_l4;
            void * t31 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l5)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tgtub0v94d5u5 t32;
            GM_ST(uint8_t, (uint8_t *)&t32 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t32 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t32 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t32 + 0), t30);
            GM_ST(void *, ((uint8_t *)&t32 + 8), t31);
            void * t33 = gm_l0;
            uint32_t t34 = gm_l2;
            gm_tgred596vnmpr t35;
            memset(&t35, 0, sizeof t35);
            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)24ULL));
            GM_ST(gm_tgtub0v94d5u5, ((uint8_t *)&t35 + 8), t32);
            gm_tl874t2atnlh3 t36 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t33, t34));
            gm_t5si4verbkncp t37;
            gm_f_mk_expr_53qj7nd((void *)&t37, t29, &t35, GM_CONV(gm_cseahvg8v7p0vs, t36));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t37);
            goto gm_fdone;
        }
    }
    void * t38 = gm_l0;
    gm_t9qkh0rsooc8d t39;
    GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)64ULL));
    uint8_t t40 = gm_f_eat_qmock9g(t38, t39);
    uint8_t t41 = (uint8_t)!t40;
    if (t41) {
        void * t42 = gm_l0;
        gm_b16_8 t43;
        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s9rm2mbmo3nku));
        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(6));
        gm_b0_1 t44 = gm_f_expected_5famfb9_sso7d0d((void *)NULL, cx, NULL, t42, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t45 = gm_l0;
    gm_t9qkh0rsooc8d t46;
    GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)65ULL));
    uint8_t t47 = gm_f_eat_qmock9g(t45, t46);
    if (t47) {
        void * t48 = gm_l0;
        uint8_t t49 = gm_f_eat_const_0ntbpcs(t48);
        gm_l6 = t49;
        {
            void * t50 = gm_l0;
            gm_t9qkh0rsooc8d t51 = gm_l1;
            gm_f_parse_type_operand_7guq29a_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t50, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t52 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
        if (t52) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l16) + 8), 96);
        }
        {
            void * t53 = gm_l0;
            uint8_t t54 = gm_l6;
            void * t55 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l7)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tgtub0v94d5u5 t56;
            GM_ST(uint8_t, (uint8_t *)&t56 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t56 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t56 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t56 + 0), t54);
            GM_ST(void *, ((uint8_t *)&t56 + 8), t55);
            void * t57 = gm_l0;
            uint32_t t58 = gm_l2;
            gm_tgred596vnmpr t59;
            memset(&t59, 0, sizeof t59);
            GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)25ULL));
            GM_ST(gm_tgtub0v94d5u5, ((uint8_t *)&t59 + 8), t56);
            gm_tl874t2atnlh3 t60 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t57, t58));
            gm_t5si4verbkncp t61;
            gm_f_mk_expr_53qj7nd((void *)&t61, t53, &t59, GM_CONV(gm_cseahvg8v7p0vs, t60));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t61);
            goto gm_fdone;
        }
    }
    {
        {
            void * t62 = gm_l0;
            gm_t9qkh0rsooc8d t63;
            GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)47ULL));
            uint8_t t64 = gm_f_at_54906rm(t62, t63);
            if (!t64) {
                goto gm_lb2;
            }
            void * t65 = gm_l0;
            gm_t9qkh0rsooc8d t66;
            GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)65ULL));
            uint8_t t67 = gm_f_nth_is_3fgqmcb(t65, ((uint64_t)1ULL), t66);
            if (!t67) {
                goto gm_lb2;
            }
            {
                void * t68 = gm_l0;
                gm_tm4pc0emhrv1g t69;
                gm_f_bump_q2i40re((void *)&t69, t68);
            }
            {
                void * t70 = gm_l0;
                gm_tm4pc0emhrv1g t71;
                gm_f_bump_q2i40re((void *)&t71, t70);
            }
            void * t72 = gm_l0;
            uint8_t t73 = gm_f_eat_const_0ntbpcs(t72);
            gm_l8 = t73;
            {
                void * t74 = gm_l0;
                gm_t9qkh0rsooc8d t75 = gm_l1;
                gm_f_parse_type_operand_7guq29a_sso7d0d((void *)&gm_l17, (void *)NULL, cx, NULL, t74, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t76 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
            if (t76) {
            } else {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                memmove(((uint8_t *)&F.l9), (((uint8_t *)&gm_l17) + 8), 96);
            }
            {
                void * t77 = gm_l0;
                uint8_t t78 = gm_l8;
                void * t79 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l9)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tgtub0v94d5u5 t80;
                GM_ST(uint8_t, (uint8_t *)&t80 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t80 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t80 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t80 + 0), t78);
                GM_ST(void *, ((uint8_t *)&t80 + 8), t79);
                void * t81 = gm_l0;
                uint32_t t82 = gm_l2;
                gm_tgred596vnmpr t83;
                memset(&t83, 0, sizeof t83);
                GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)26ULL));
                GM_ST(gm_tgtub0v94d5u5, ((uint8_t *)&t83 + 8), t80);
                gm_tl874t2atnlh3 t84 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t81, t82));
                gm_t5si4verbkncp t85;
                gm_f_mk_expr_53qj7nd((void *)&t85, t77, &t83, GM_CONV(gm_cseahvg8v7p0vs, t84));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t85);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            {
                void * t86 = gm_l0;
                gm_t3fcbuehh3bs2 t87;
                gm_f_kind_k239kpg((void *)&t87, t86);
                uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&t87) + 0));
                uint8_t t89 = (uint8_t)((t88 == ((uint8_t)1ULL)));
                if (!t89) {
                    goto gm_lb4;
                }
            }
            void * t90 = gm_l0;
            gm_t9qkh0rsooc8d t91;
            GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)65ULL));
            uint8_t t92 = gm_f_nth_is_3fgqmcb(t90, ((uint64_t)1ULL), t91);
            if (!t92) {
                goto gm_lb4;
            }
            {
                void * t93 = gm_l0;
                gm_tm4pc0emhrv1g t94;
                gm_f_bump_q2i40re((void *)&t94, t93);
            }
            {
                void * t95 = gm_l0;
                gm_tm4pc0emhrv1g t96;
                gm_f_bump_q2i40re((void *)&t96, t95);
            }
            {
                void * t97 = gm_l0;
                gm_t9qkh0rsooc8d t98 = gm_l1;
                gm_f_parse_type_operand_7guq29a_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t97, t98);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t99 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
            if (t99) {
            } else {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l18) + 8), 96);
            }
            {
                void * t100 = gm_l0;
                void * t101 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l10)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t3mf58gv9kf3n t102;
                GM_ST(void *, ((uint8_t *)&t102 + 0), ((void *)0));
                GM_ST(void *, ((uint8_t *)&t102 + 8), t101);
                void * t103 = gm_l0;
                uint32_t t104 = gm_l2;
                gm_tgred596vnmpr t105;
                memset(&t105, 0, sizeof t105);
                GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)27ULL));
                GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t105 + 8), t102);
                gm_tl874t2atnlh3 t106 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t103, t104));
                gm_t5si4verbkncp t107;
                gm_f_mk_expr_53qj7nd((void *)&t107, t100, &t105, GM_CONV(gm_cseahvg8v7p0vs, t106));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t107);
                goto gm_fdone;
            }
        }
gm_lb4:;
    }
gm_lb3:;
    {
        void * t108 = gm_l0;
        gm_toh0ootodhjue t109;
        GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t109 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t109 + 2), ((uint8_t)0));
        gm_f_parse_expr_in_45seo3h_sso7d0d((void *)&gm_l19, (void *)NULL, cx, NULL, t108, t109);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t110 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
    if (t110) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t111 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l19) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t111;
    }
    void * t112 = gm_l0;
    gm_t9qkh0rsooc8d t113;
    GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)57ULL));
    uint8_t t114 = gm_f_at_54906rm(t112, t113);
    if (t114) {
        {
            void * t115 = gm_l0;
            gm_tl874t2atnlh3 t116 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t115));
            gm_b16_8 t117;
            GM_ST(void *, (uint8_t *)&t117, (void *)(gm_sc71n5mgucblh));
            GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(49));
            gm_t4gut2c9fj1kt t118;
            gm_f_error_s6hn871_sso7d0d((void *)&t118, (void *)NULL, cx, NULL, t116, t117);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l12 = t118;
        }
        void * t119 = (void *)((uint8_t *)&F.l12);
        gm_b16_8 t120;
        GM_ST(void *, (uint8_t *)&t120, (void *)(gm_spferj7kepn49));
        GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(114));
        gm_b0_1 t121 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t119, t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t122 = gm_l0;
            gm_b0_1 t123 = gm_f_fail_diag_u0q4kp3_sso7d0d((void *)NULL, cx, NULL, t122, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l12)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
    }
    void * t124 = gm_l0;
    gm_b16_8 t125;
    GM_ST(void *, (uint8_t *)&t125, (void *)(gm_sh7ob55fi0i62));
    GM_ST(uintptr_t, (uint8_t *)&t125 + 8, (uintptr_t)(25));
    gm_t9qkh0rsooc8d t126;
    GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)65ULL));
    gm_t0u0j6voh3loe t127 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t124, t126, t125);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l20 = t127;
    uint8_t t128 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
    if (t128) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t129 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l20) + 4));
    {
        void * t130 = gm_l0;
        gm_t9qkh0rsooc8d t131 = gm_l1;
        gm_f_parse_type_operand_7guq29a_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t130, t131);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t132 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
    if (t132) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l13), (((uint8_t *)&gm_l21) + 8), 96);
    }
    {
        void * t133 = gm_l0;
        void * t134 = gm_l11;
        void * t135 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l13)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t3mf58gv9kf3n t136;
        GM_ST(void *, ((uint8_t *)&t136 + 0), t134);
        GM_ST(void *, ((uint8_t *)&t136 + 8), t135);
        void * t137 = gm_l0;
        uint32_t t138 = gm_l2;
        gm_tgred596vnmpr t139;
        memset(&t139, 0, sizeof t139);
        GM_ST(uint8_t, ((uint8_t *)&t139 + 0), ((uint8_t)27ULL));
        GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t139 + 8), t136);
        gm_tl874t2atnlh3 t140 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t137, t138));
        gm_t5si4verbkncp t141;
        gm_f_mk_expr_53qj7nd((void *)&t141, t133, &t139, GM_CONV(gm_cseahvg8v7p0vs, t140));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t141);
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
inline __attribute__((aligned(4))) void gm_f_parse_where_opt_a5p2ja6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_where_opt_a5p2ja6 F;
    void * gm_l0; /* p */
    uint32_t gm_l2; /* start */
    gm_t08olq97rscn3 gm_l3; /* name */
    void * gm_l4; /* t */
    GM_STACK_CHECK(&F, 744u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4jn8fl3lmk5k gm_l5;
    gm_t0u0j6voh3loe gm_l6;
    gm_t5asan7c3lidi gm_l7;
    gm_t0u0j6voh3loe gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    gm_t3fcbuehh3bs2 gm_l12;
    {
        gm_trqfvmjtt4sij t8;
        gm_f_list_5kg5cjm((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t8;
    }
    void * t9 = gm_l0;
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_smglbbtmdmip2));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(5));
    uint8_t t11 = gm_f_at_word_18dnh5f(t9, t10);
    uint8_t t12 = (uint8_t)!t11;
    if (t12) {
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), t13);
        goto gm_fdone;
    }
    {
        void * t14 = gm_l0;
        gm_tm4pc0emhrv1g t15;
        gm_f_bump_q2i40re((void *)&t15, t14);
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t16 = gm_l0;
                uint32_t t17 = gm_f_lo_fp82gt4(t16);
                gm_l2 = t17;
                {
                    void * t18 = gm_l0;
                    gm_b16_8 t19;
                    GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sandsuergllg3));
                    GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(29));
                    gm_f_parse_ident_n2c6b75((void *)&gm_l5, (void *)NULL, cx, NULL, t18, t19);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                if (t20) {
                } else {
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l5) + 8), 32);
                }
                void * t21 = gm_l0;
                gm_b16_8 t22;
                GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sa8mtcad5rfmf));
                GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(25));
                gm_t9qkh0rsooc8d t23;
                GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)62ULL));
                gm_t0u0j6voh3loe t24 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t21, t23, t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t24;
                uint8_t t25 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                if (t25) {
                } else {
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 4));
                {
                    void * t27 = gm_l0;
                    gm_toh0ootodhjue t28;
                    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)0));
                    GM_ST(uint8_t, ((uint8_t *)&t28 + 1), ((uint8_t)0));
                    GM_ST(uint8_t, ((uint8_t *)&t28 + 2), ((uint8_t)0));
                    gm_f_parse_type_in_bvi7uav((void *)&gm_l7, (void *)NULL, cx, NULL, t27, t28);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t29) {
                } else {
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t30 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l7) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l4 = t30;
                }
                void * t31 = gm_l0;
                gm_b16_8 t32;
                GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s8dujv4dnroq0));
                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(23));
                gm_t9qkh0rsooc8d t33;
                GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)63ULL));
                gm_t0u0j6voh3loe t34 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t31, t33, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t34;
                uint8_t t35 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                if (t35) {
                } else {
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 4));
                {
                    void * t37 = (void *)((uint8_t *)&F.l1);
                    void * t38 = gm_l4;
                    void * t39 = gm_l0;
                    uint32_t t40 = gm_l2;
                    gm_t08olq97rscn3 t41 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l3));
                    gm_tl874t2atnlh3 t42 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t39, t40));
                    gm_tpv68m88f9lcr t43;
                    GM_ST(uint32_t, (uint8_t *)&t43 + 52, 0);
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t43 + 0), t41);
                    GM_ST(void *, ((uint8_t *)&t43 + 32), t38);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t43 + 40), t42);
                    gm_b0_1 t44 = gm_f_push_aqjeqnr((void *)NULL, cx, NULL, t37, &t43);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t45 = gm_l0;
                gm_t9qkh0rsooc8d t46;
                GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)57ULL));
                uint8_t t47 = gm_f_eat_qmock9g(t45, t46);
                if (t47) {
                    void * t48 = gm_l0;
                    gm_f_kind_k239kpg((void *)&gm_l12, t48);
                    {
                        {
                            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                            uint8_t t50 = (uint8_t)(t49 == ((uint8_t)0ULL));
                            if (!t50) {
                                goto gm_lb5;
                            }
                            gm_l11 = ((uint8_t)1);
                            goto gm_lb4;
                        }
gm_lb5:;
                        {
                            gm_l11 = ((uint8_t)0);
                            goto gm_lb4;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 390, 35);
                    }
gm_lb4:;
                    uint8_t t51 = gm_l11;
                    gm_l10 = t51;
                } else {
                    gm_l10 = ((uint8_t)0);
                }
                uint8_t t52 = gm_l10;
                if (t52) {
                    void * t53 = gm_l0;
                    gm_t9qkh0rsooc8d t54;
                    GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)62ULL));
                    uint8_t t55 = gm_f_nth_is_3fgqmcb(t53, ((uint64_t)1ULL), t54);
                    gm_l9 = t55;
                } else {
                    gm_l9 = ((uint8_t)0);
                }
                uint8_t t56 = gm_l9;
                uint8_t t57 = (uint8_t)!t56;
                if (t57) {
                    goto gm_lb1;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), t58);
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
inline __attribute__((aligned(4))) void gm_f_parse_where_opt_a5p2ja6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_where_opt_a5p2ja6 F;
    void * gm_l0; /* p */
    uint32_t gm_l2; /* start */
    gm_t08olq97rscn3 gm_l3; /* name */
    void * gm_l4; /* t */
    GM_STACK_CHECK(&F, 744u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4jn8fl3lmk5k gm_l5;
    gm_t0u0j6voh3loe gm_l6;
    gm_t5asan7c3lidi gm_l7;
    gm_t0u0j6voh3loe gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    gm_t3fcbuehh3bs2 gm_l12;
    {
        gm_trqfvmjtt4sij t8;
        gm_f_list_5kg5cjm_sso7d0d((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t8;
    }
    void * t9 = gm_l0;
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_smglbbtmdmip2));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(5));
    uint8_t t11 = gm_f_at_word_18dnh5f(t9, t10);
    uint8_t t12 = (uint8_t)!t11;
    if (t12) {
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), t13);
        goto gm_fdone;
    }
    {
        void * t14 = gm_l0;
        gm_tm4pc0emhrv1g t15;
        gm_f_bump_q2i40re((void *)&t15, t14);
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t16 = gm_l0;
                uint32_t t17 = gm_f_lo_fp82gt4(t16);
                gm_l2 = t17;
                {
                    void * t18 = gm_l0;
                    gm_b16_8 t19;
                    GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sandsuergllg3));
                    GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(29));
                    gm_f_parse_ident_n2c6b75_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t18, t19);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                if (t20) {
                } else {
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l5) + 8), 32);
                }
                void * t21 = gm_l0;
                gm_b16_8 t22;
                GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sa8mtcad5rfmf));
                GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(25));
                gm_t9qkh0rsooc8d t23;
                GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)62ULL));
                gm_t0u0j6voh3loe t24 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t21, t23, t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t24;
                uint8_t t25 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                if (t25) {
                } else {
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 4));
                {
                    void * t27 = gm_l0;
                    gm_toh0ootodhjue t28;
                    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)0));
                    GM_ST(uint8_t, ((uint8_t *)&t28 + 1), ((uint8_t)0));
                    GM_ST(uint8_t, ((uint8_t *)&t28 + 2), ((uint8_t)0));
                    gm_f_parse_type_in_bvi7uav_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t27, t28);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t29) {
                } else {
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t30 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l7) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l4 = t30;
                }
                void * t31 = gm_l0;
                gm_b16_8 t32;
                GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s8dujv4dnroq0));
                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(23));
                gm_t9qkh0rsooc8d t33;
                GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)63ULL));
                gm_t0u0j6voh3loe t34 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t31, t33, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t34;
                uint8_t t35 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                if (t35) {
                } else {
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 4));
                {
                    void * t37 = (void *)((uint8_t *)&F.l1);
                    void * t38 = gm_l4;
                    void * t39 = gm_l0;
                    uint32_t t40 = gm_l2;
                    gm_t08olq97rscn3 t41 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l3));
                    gm_tl874t2atnlh3 t42 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t39, t40));
                    gm_tpv68m88f9lcr t43;
                    GM_ST(uint32_t, (uint8_t *)&t43 + 52, 0);
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t43 + 0), t41);
                    GM_ST(void *, ((uint8_t *)&t43 + 32), t38);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t43 + 40), t42);
                    gm_b0_1 t44 = gm_f_push_aqjeqnr_sso7d0d((void *)NULL, cx, NULL, t37, &t43);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t45 = gm_l0;
                gm_t9qkh0rsooc8d t46;
                GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)57ULL));
                uint8_t t47 = gm_f_eat_qmock9g(t45, t46);
                if (t47) {
                    void * t48 = gm_l0;
                    gm_f_kind_k239kpg((void *)&gm_l12, t48);
                    {
                        {
                            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                            uint8_t t50 = (uint8_t)(t49 == ((uint8_t)0ULL));
                            if (!t50) {
                                goto gm_lb5;
                            }
                            gm_l11 = ((uint8_t)1);
                            goto gm_lb4;
                        }
gm_lb5:;
                        {
                            gm_l11 = ((uint8_t)0);
                            goto gm_lb4;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp8o48ld4n4jq, 390, 35);
                    }
gm_lb4:;
                    uint8_t t51 = gm_l11;
                    gm_l10 = t51;
                } else {
                    gm_l10 = ((uint8_t)0);
                }
                uint8_t t52 = gm_l10;
                if (t52) {
                    void * t53 = gm_l0;
                    gm_t9qkh0rsooc8d t54;
                    GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)62ULL));
                    uint8_t t55 = gm_f_nth_is_3fgqmcb(t53, ((uint64_t)1ULL), t54);
                    gm_l9 = t55;
                } else {
                    gm_l9 = ((uint8_t)0);
                }
                uint8_t t56 = gm_l9;
                uint8_t t57 = (uint8_t)!t56;
                if (t57) {
                    goto gm_lb1;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), t58);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_colon_param_ep2mgpv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, uint8_t a3) {
    struct gm_fr_report_colon_param_ep2mgpv F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* names */
    gm_tl874t2atnlh3 gm_l2; /* colons */
    uint8_t gm_l3; /* marked */
    GM_STACK_CHECK(&F, 579u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        gm_tl874t2atnlh3 t2 = gm_l2;
        gm_b16_8 t3;
        GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smu66euo8vd0i));
        GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(77));
        gm_t4gut2c9fj1kt t4;
        gm_f_error_s6hn871((void *)&t4, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t4;
    }
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_jekodor((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t5;
    }
    uint8_t t6 = gm_l3;
    uint8_t t7 = (uint8_t)!t6;
    if (t7) {
        void * t8 = (void *)((uint8_t *)&F.l5);
        uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
        void * t10 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t11, gm_srcp8o48ld4n4jq, 347, 83);
        uint32_t t12 = GM_LD(uint32_t, (((((uint8_t *)t10) + (uintptr_t)((uint64_t)0ULL) * 32) + 16) + 4));
        void * t13 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t14, gm_srcp8o48ld4n4jq, 347, 105);
        uint32_t t15 = GM_LD(uint32_t, (((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 32) + 16) + 4));
        gm_tl874t2atnlh3 t16;
        GM_ST(uint32_t, ((uint8_t *)&t16 + 0), t9);
        GM_ST(uint32_t, ((uint8_t *)&t16 + 4), t12);
        GM_ST(uint32_t, ((uint8_t *)&t16 + 8), t15);
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_s677r76pa1oks));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(6));
        gm_tbgd14esf0jvi t18;
        GM_ST(uint32_t, (uint8_t *)&t18 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t18 + 0), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 16), t17);
        gm_b0_1 t19 = gm_f_push_k96mobn((void *)NULL, cx, NULL, t8, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t20 = (void *)((uint8_t *)&F.l5);
        uint32_t t21 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
        void * t22 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t x27 = t24;
        uint64_t r25 = (uint64_t)(x27 - ((uint64_t)1ULL)); bool o26 = r25 > x27;
        if (o26) gm_trap("integer overflow in `-`", gm_srcp8o48ld4n4jq, 348, 73);
        uint64_t t28 = r25;
        if ((uintptr_t)t28 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t28, t23, gm_srcp8o48ld4n4jq, 348, 67);
        uint32_t t29 = GM_LD(uint32_t, (((((uint8_t *)t22) + (uintptr_t)t28 * 32) + 16) + 8));
        uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
        gm_tl874t2atnlh3 t31;
        GM_ST(uint32_t, ((uint8_t *)&t31 + 0), t21);
        GM_ST(uint32_t, ((uint8_t *)&t31 + 4), t29);
        GM_ST(uint32_t, ((uint8_t *)&t31 + 8), t30);
        gm_b16_8 t32;
        GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s39mljh669qgl));
        GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(1));
        gm_tbgd14esf0jvi t33;
        GM_ST(uint32_t, (uint8_t *)&t33 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t33 + 0), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 16), t32);
        gm_b0_1 t34 = gm_f_push_k96mobn((void *)NULL, cx, NULL, t20, &t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t35 = (void *)((uint8_t *)&F.l4);
    gm_b16_8 t36;
    GM_ST(void *, (uint8_t *)&t36, (void *)(gm_slogf609ci4ki));
    GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(18));
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
    gm_b0_1 t39 = gm_f_add_fix_edits_em0b48a((void *)NULL, cx, NULL, t35, t36, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t40 = gm_l0;
        gm_b0_1 t41 = gm_f_report_diag_big1nsf((void *)NULL, cx, NULL, t40, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l4)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_colon_param_ep2mgpv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, uint8_t a3) {
    struct gm_fr_report_colon_param_ep2mgpv F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* names */
    gm_tl874t2atnlh3 gm_l2; /* colons */
    uint8_t gm_l3; /* marked */
    GM_STACK_CHECK(&F, 579u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        gm_tl874t2atnlh3 t2 = gm_l2;
        gm_b16_8 t3;
        GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smu66euo8vd0i));
        GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(77));
        gm_t4gut2c9fj1kt t4;
        gm_f_error_s6hn871_sso7d0d((void *)&t4, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t4;
    }
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_jekodor_sso7d0d((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t5;
    }
    uint8_t t6 = gm_l3;
    uint8_t t7 = (uint8_t)!t6;
    if (t7) {
        void * t8 = (void *)((uint8_t *)&F.l5);
        uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
        void * t10 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t11, gm_srcp8o48ld4n4jq, 347, 83);
        uint32_t t12 = GM_LD(uint32_t, (((((uint8_t *)t10) + (uintptr_t)((uint64_t)0ULL) * 32) + 16) + 4));
        void * t13 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t14, gm_srcp8o48ld4n4jq, 347, 105);
        uint32_t t15 = GM_LD(uint32_t, (((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 32) + 16) + 4));
        gm_tl874t2atnlh3 t16;
        GM_ST(uint32_t, ((uint8_t *)&t16 + 0), t9);
        GM_ST(uint32_t, ((uint8_t *)&t16 + 4), t12);
        GM_ST(uint32_t, ((uint8_t *)&t16 + 8), t15);
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_s677r76pa1oks));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(6));
        gm_tbgd14esf0jvi t18;
        GM_ST(uint32_t, (uint8_t *)&t18 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t18 + 0), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 16), t17);
        gm_b0_1 t19 = gm_f_push_k96mobn_sso7d0d((void *)NULL, cx, NULL, t8, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t20 = (void *)((uint8_t *)&F.l5);
        uint32_t t21 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
        void * t22 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t x27 = t24;
        uint64_t r25 = (uint64_t)(x27 - ((uint64_t)1ULL)); bool o26 = r25 > x27;
        if (o26) gm_trap("integer overflow in `-`", gm_srcp8o48ld4n4jq, 348, 73);
        uint64_t t28 = r25;
        if ((uintptr_t)t28 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t28, t23, gm_srcp8o48ld4n4jq, 348, 67);
        uint32_t t29 = GM_LD(uint32_t, (((((uint8_t *)t22) + (uintptr_t)t28 * 32) + 16) + 8));
        uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
        gm_tl874t2atnlh3 t31;
        GM_ST(uint32_t, ((uint8_t *)&t31 + 0), t21);
        GM_ST(uint32_t, ((uint8_t *)&t31 + 4), t29);
        GM_ST(uint32_t, ((uint8_t *)&t31 + 8), t30);
        gm_b16_8 t32;
        GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s39mljh669qgl));
        GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(1));
        gm_tbgd14esf0jvi t33;
        GM_ST(uint32_t, (uint8_t *)&t33 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t33 + 0), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 16), t32);
        gm_b0_1 t34 = gm_f_push_k96mobn_sso7d0d((void *)NULL, cx, NULL, t20, &t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t35 = (void *)((uint8_t *)&F.l4);
    gm_b16_8 t36;
    GM_ST(void *, (uint8_t *)&t36, (void *)(gm_slogf609ci4ki));
    GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(18));
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
    gm_b0_1 t39 = gm_f_add_fix_edits_em0b48a_sso7d0d((void *)NULL, cx, NULL, t35, t36, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t40 = gm_l0;
        gm_b0_1 t41 = gm_f_report_diag_big1nsf_sso7d0d((void *)NULL, cx, NULL, t40, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l4)));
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
