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
typedef struct { const void *f0; uint8_t f1[8]; } gm_cp0utnbgndu_t;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint8_t p5[4]; void * f5; } gm_t04llc5uen0qo;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; void * f3; } gm_t08gccnt508jo;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; void * f4; } gm_t0m68qtp7uj1u;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint64_t f4; uint32_t f5; uint32_t f6; void * f7; } gm_t1lvkimu9u0hv;
typedef struct { uint32_t f0; uint32_t f1; uint64_t f2; uint32_t f3; uint32_t f4; } gm_t2uf8lr5ass3i;
typedef struct { uint32_t f0; uint8_t f1; uint8_t p2[3]; void * f2; } gm_t3hcdie243ee3;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; uint32_t f1; uint64_t f2; } gm_t4h1llua034m2;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; uint32_t f2; uint32_t f3; } gm_t51d05oujnurh;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; void * f2; } gm_t5r2drn9pjqkt;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t f3; uint8_t p4[3]; void * f4; } gm_t6cngq8lhim84;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint8_t f5; uint8_t f6; uint8_t p7[2]; uint64_t f7; void * f8; } gm_td7fbab3thbb2;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; uint64_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_tdi0t3ilv4peg;
typedef struct { uint32_t f0; uint32_t f1; uint64_t f2; uint32_t f3; uint32_t f4; uint32_t f5; uint8_t p6[4]; void * f6; } gm_tdqpbd1b4j0lu;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t p3[1]; uint32_t f3; uint32_t f4; uint32_t f5; uint32_t f6; uint8_t p7[4]; void * f7; } gm_te4o1hd8337m3;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; uint64_t f3; uint32_t f4; uint32_t f5; uint32_t f6; uint8_t p7[4]; void * f7; } gm_thbsr19fadfjo;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; } gm_thpdbp3q7rdrc;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t p3[1]; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_ti4ei62u4i1d9;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; uint32_t v1; } f1; } gm_tj2m9dbh1ekv6;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint64_t f2; uint32_t f3; uint8_t pe[4]; } gm_tjqgc9rpvqnkt;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_tn3qmqcq7vsk9;
typedef struct { uint32_t f0; uint32_t f1; void * f2; } gm_to8e1ootf3q7f;
typedef struct { uint8_t f0; uint8_t p1[7]; uint64_t f1; } gm_tphtgnn9vgkcv;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
_Static_assert(sizeof(gm_t04llc5uen0qo) == 32 && _Alignof(gm_t04llc5uen0qo) == 8 && offsetof(gm_t04llc5uen0qo, f0) == 0 && offsetof(gm_t04llc5uen0qo, f1) == 4 && offsetof(gm_t04llc5uen0qo, f2) == 8 && offsetof(gm_t04llc5uen0qo, f3) == 12 && offsetof(gm_t04llc5uen0qo, f4) == 16 && offsetof(gm_t04llc5uen0qo, f5) == 24, "layout of `(base: u32, off: u32, size: u32, align: u32, v: u32, n: ^Node)`");
_Static_assert(sizeof(gm_t08gccnt508jo) == 24 && _Alignof(gm_t08gccnt508jo) == 8 && offsetof(gm_t08gccnt508jo, f0) == 0 && offsetof(gm_t08gccnt508jo, f1) == 4 && offsetof(gm_t08gccnt508jo, f2) == 8 && offsetof(gm_t08gccnt508jo, f3) == 16, "layout of `(r: u32, levels: u32, local: u32, n: ^Node)`");
_Static_assert(sizeof(gm_t0m68qtp7uj1u) == 24 && _Alignof(gm_t0m68qtp7uj1u) == 8 && offsetof(gm_t0m68qtp7uj1u, f0) == 0 && offsetof(gm_t0m68qtp7uj1u, f1) == 4 && offsetof(gm_t0m68qtp7uj1u, f2) == 8 && offsetof(gm_t0m68qtp7uj1u, f3) == 12 && offsetof(gm_t0m68qtp7uj1u, f4) == 16, "layout of `(local: u32, off: u32, size: u32, r: u32, n: ^Node)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t1lvkimu9u0hv) == 40 && _Alignof(gm_t1lvkimu9u0hv) == 8 && offsetof(gm_t1lvkimu9u0hv, f0) == 0 && offsetof(gm_t1lvkimu9u0hv, f1) == 4 && offsetof(gm_t1lvkimu9u0hv, f2) == 8 && offsetof(gm_t1lvkimu9u0hv, f3) == 12 && offsetof(gm_t1lvkimu9u0hv, f4) == 16 && offsetof(gm_t1lvkimu9u0hv, f5) == 24 && offsetof(gm_t1lvkimu9u0hv, f6) == 28 && offsetof(gm_t1lvkimu9u0hv, f7) == 32, "layout of `(r: u32, p: u32, len: u32, i: u32, esz: u64, size: u32, align: u32, n: ^Node)`");
_Static_assert(sizeof(gm_t2uf8lr5ass3i) == 24 && _Alignof(gm_t2uf8lr5ass3i) == 8 && offsetof(gm_t2uf8lr5ass3i, f0) == 0 && offsetof(gm_t2uf8lr5ass3i, f1) == 4 && offsetof(gm_t2uf8lr5ass3i, f2) == 8 && offsetof(gm_t2uf8lr5ass3i, f3) == 16 && offsetof(gm_t2uf8lr5ass3i, f4) == 20, "layout of `(p: u32, i: u32, esz: u64, size: u32, align: u32)`");
_Static_assert(sizeof(gm_t3hcdie243ee3) == 16 && _Alignof(gm_t3hcdie243ee3) == 8 && offsetof(gm_t3hcdie243ee3, f0) == 0 && offsetof(gm_t3hcdie243ee3, f1) == 4 && offsetof(gm_t3hcdie243ee3, f2) == 8, "layout of `(at: u32, has_msg: bool, n: ^Node)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; uint32_t v1; gm_tcc1rq4n1avb2 v2; gm_tb31k5l794t7p v3; gm_t4h1llua034m2 v4; gm_tjqgc9rpvqnkt v5; gm_tb31k5l794t7p v6; } f1; } gm_t42ngc1q1mv6n;
_Static_assert(sizeof(gm_t4h1llua034m2) == 16 && _Alignof(gm_t4h1llua034m2) == 8 && offsetof(gm_t4h1llua034m2, f0) == 0 && offsetof(gm_t4h1llua034m2, f1) == 4 && offsetof(gm_t4h1llua034m2, f2) == 8, "layout of `(u32, u32, usize)`");
typedef struct { gm_ttovhfee8mf28 f0; uint32_t f1; uint32_t f2; } gm_t4t5k7ie8q2ib;
_Static_assert(sizeof(gm_t51d05oujnurh) == 16 && _Alignof(gm_t51d05oujnurh) == 4 && offsetof(gm_t51d05oujnurh, f0) == 0 && offsetof(gm_t51d05oujnurh, f1) == 4 && offsetof(gm_t51d05oujnurh, f2) == 8 && offsetof(gm_t51d05oujnurh, f3) == 12, "layout of `Move`");
_Static_assert(sizeof(gm_t5r2drn9pjqkt) == 24 && _Alignof(gm_t5r2drn9pjqkt) == 8 && offsetof(gm_t5r2drn9pjqkt, f0) == 0 && offsetof(gm_t5r2drn9pjqkt, f1) == 8 && offsetof(gm_t5r2drn9pjqkt, f2) == 16, "layout of `PendingBody`");
_Static_assert(sizeof(gm_t6cngq8lhim84) == 24 && _Alignof(gm_t6cngq8lhim84) == 8 && offsetof(gm_t6cngq8lhim84, f0) == 0 && offsetof(gm_t6cngq8lhim84, f1) == 4 && offsetof(gm_t6cngq8lhim84, f2) == 8 && offsetof(gm_t6cngq8lhim84, f3) == 12 && offsetof(gm_t6cngq8lhim84, f4) == 16, "layout of `(lo: u32, hi: u32, len: u32, inclusive: bool, n: ^Node)`");
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; void * f2; } gm_t6f9getr6gcpr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_t96noogrpespd;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t9htsnnn66pn9;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; gm_b16_8 f2; gm_tj2m9dbh1ekv6 f3; void * f4; } gm_t9ka92sj5labh;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; } f1; } gm_t9rfq1ocel0om;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; uint32_t f3; uint8_t pe[4]; } gm_taohonfcrgrgb;
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { gm_b16_8 f0; gm_tj2m9dbh1ekv6 f1; void * f2; } gm_tbeu0qv6bbs2s;
typedef struct { gm_t2uf8lr5ass3i f0; uint8_t f1; uint8_t pe[7]; } gm_tbf135esvv9ja;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_td7fbab3thbb2) == 40 && _Alignof(gm_td7fbab3thbb2) == 8 && offsetof(gm_td7fbab3thbb2, f0) == 0 && offsetof(gm_td7fbab3thbb2, f1) == 4 && offsetof(gm_td7fbab3thbb2, f2) == 8 && offsetof(gm_td7fbab3thbb2, f3) == 12 && offsetof(gm_td7fbab3thbb2, f4) == 16 && offsetof(gm_td7fbab3thbb2, f5) == 20 && offsetof(gm_td7fbab3thbb2, f6) == 21 && offsetof(gm_td7fbab3thbb2, f7) == 24 && offsetof(gm_td7fbab3thbb2, f8) == 32, "layout of `(at: u32, p: u32, len: u32, lo: u32, hi: u32, has_len: bool, inclusive: bool, esz: u64, n: ^Node)`");
_Static_assert(sizeof(gm_tdi0t3ilv4peg) == 40 && _Alignof(gm_tdi0t3ilv4peg) == 8 && offsetof(gm_tdi0t3ilv4peg, f0) == 0 && offsetof(gm_tdi0t3ilv4peg, f1) == 4 && offsetof(gm_tdi0t3ilv4peg, f2) == 8 && offsetof(gm_tdi0t3ilv4peg, f3) == 16 && offsetof(gm_tdi0t3ilv4peg, f4) == 24 && offsetof(gm_tdi0t3ilv4peg, f5) == 28 && offsetof(gm_tdi0t3ilv4peg, f6) == 32, "layout of `(r: u32, p: u32, i: u32, esz: u64, size: u32, align: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tdqpbd1b4j0lu) == 40 && _Alignof(gm_tdqpbd1b4j0lu) == 8 && offsetof(gm_tdqpbd1b4j0lu, f0) == 0 && offsetof(gm_tdqpbd1b4j0lu, f1) == 4 && offsetof(gm_tdqpbd1b4j0lu, f2) == 8 && offsetof(gm_tdqpbd1b4j0lu, f3) == 16 && offsetof(gm_tdqpbd1b4j0lu, f4) == 20 && offsetof(gm_tdqpbd1b4j0lu, f5) == 24 && offsetof(gm_tdqpbd1b4j0lu, f6) == 32, "layout of `(p: u32, i: u32, esz: u64, size: u32, align: u32, v: u32, n: ^Node)`");
_Static_assert(sizeof(gm_te4o1hd8337m3) == 32 && _Alignof(gm_te4o1hd8337m3) == 8 && offsetof(gm_te4o1hd8337m3, f0) == 0 && offsetof(gm_te4o1hd8337m3, f1) == 1 && offsetof(gm_te4o1hd8337m3, f2) == 2 && offsetof(gm_te4o1hd8337m3, f3) == 4 && offsetof(gm_te4o1hd8337m3, f4) == 8 && offsetof(gm_te4o1hd8337m3, f5) == 12 && offsetof(gm_te4o1hd8337m3, f6) == 16 && offsetof(gm_te4o1hd8337m3, f7) == 24, "layout of `(op: u8, signed: bool, wrap: bool, bits: u32, r: u32, a: u32, b: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tj2m9dbh1ekv6 f2; void * f3; } gm_thaddei6om6bp;
_Static_assert(sizeof(gm_thbsr19fadfjo) == 48 && _Alignof(gm_thbsr19fadfjo) == 8 && offsetof(gm_thbsr19fadfjo, f0) == 0 && offsetof(gm_thbsr19fadfjo, f1) == 4 && offsetof(gm_thbsr19fadfjo, f2) == 8 && offsetof(gm_thbsr19fadfjo, f3) == 16 && offsetof(gm_thbsr19fadfjo, f4) == 24 && offsetof(gm_thbsr19fadfjo, f5) == 28 && offsetof(gm_thbsr19fadfjo, f6) == 32 && offsetof(gm_thbsr19fadfjo, f7) == 40, "layout of `(p: u32, len: u32, i: u32, esz: u64, size: u32, align: u32, v: u32, n: ^Node)`");
typedef struct { gm_ttovhfee8mf28 f0; gm_ttovhfee8mf28 f1; uint8_t f2; uint8_t p3[3]; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_thji9nptko1bl;
_Static_assert(sizeof(gm_thpdbp3q7rdrc) == 16 && _Alignof(gm_thpdbp3q7rdrc) == 4 && offsetof(gm_thpdbp3q7rdrc, f0) == 0 && offsetof(gm_thpdbp3q7rdrc, f1) == 4 && offsetof(gm_thpdbp3q7rdrc, f2) == 8 && offsetof(gm_thpdbp3q7rdrc, f3) == 12, "layout of `(u32, u32, u32, u32)`");
_Static_assert(sizeof(gm_ti4ei62u4i1d9) == 24 && _Alignof(gm_ti4ei62u4i1d9) == 8 && offsetof(gm_ti4ei62u4i1d9, f0) == 0 && offsetof(gm_ti4ei62u4i1d9, f1) == 1 && offsetof(gm_ti4ei62u4i1d9, f2) == 2 && offsetof(gm_ti4ei62u4i1d9, f3) == 4 && offsetof(gm_ti4ei62u4i1d9, f4) == 8 && offsetof(gm_ti4ei62u4i1d9, f5) == 12 && offsetof(gm_ti4ei62u4i1d9, f6) == 16, "layout of `(op: u8, signed: bool, wrap: bool, r: u32, a: u32, b: u32, n: ^Node)`");
typedef struct { gm_ttovhfee8mf28 f0; gm_ttovhfee8mf28 f1; uint32_t f2; uint32_t f3; uint32_t f4; uint8_t p5[4]; void * f5; } gm_tiag95i83438g;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tj2m9dbh1ekv6) == 8 && _Alignof(gm_tj2m9dbh1ekv6) == 4 && offsetof(gm_tj2m9dbh1ekv6, f0) == 0 && offsetof(gm_tj2m9dbh1ekv6, f1) == 4, "layout of `IntSuffix`");
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tjqgc9rpvqnkt) == 24 && _Alignof(gm_tjqgc9rpvqnkt) == 8 && offsetof(gm_tjqgc9rpvqnkt, f0) == 0 && offsetof(gm_tjqgc9rpvqnkt, f1) == 4 && offsetof(gm_tjqgc9rpvqnkt, f2) == 8 && offsetof(gm_tjqgc9rpvqnkt, f3) == 16, "layout of `(u32, u32, u64, u32)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[12]; unsigned __int128 f1; } gm_tl5jbgvjjt15g;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { gm_tmn7n0n9raou5 f0; gm_t88rcucg1b7uk f1; } gm_tm7p68clol9c3;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn3qmqcq7vsk9) == 32 && _Alignof(gm_tn3qmqcq7vsk9) == 8 && offsetof(gm_tn3qmqcq7vsk9, f0) == 0 && offsetof(gm_tn3qmqcq7vsk9, f1) == 4 && offsetof(gm_tn3qmqcq7vsk9, f2) == 8 && offsetof(gm_tn3qmqcq7vsk9, f3) == 12 && offsetof(gm_tn3qmqcq7vsk9, f4) == 16 && offsetof(gm_tn3qmqcq7vsk9, f5) == 20 && offsetof(gm_tn3qmqcq7vsk9, f6) == 24, "layout of `(r: u32, levels: u32, local: u32, rel: u32, size: u32, align: u32, n: ^Node)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_ttovhfee8mf28 f1; uint32_t f2; uint32_t f3; uint8_t p4[4]; void * f4; } gm_to7n9gnqtgp47;
_Static_assert(sizeof(gm_to8e1ootf3q7f) == 16 && _Alignof(gm_to8e1ootf3q7f) == 8 && offsetof(gm_to8e1ootf3q7f, f0) == 0 && offsetof(gm_to8e1ootf3q7f, f1) == 4 && offsetof(gm_to8e1ootf3q7f, f2) == 8, "layout of `(i: u32, len: u32, n: ^Node)`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t p3[7]; void * f3; } gm_tpbd74u9dfumj;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; } gm_tpfol4ocdvoij;
_Static_assert(sizeof(gm_tphtgnn9vgkcv) == 16 && _Alignof(gm_tphtgnn9vgkcv) == 8 && offsetof(gm_tphtgnn9vgkcv, f0) == 0 && offsetof(gm_tphtgnn9vgkcv, f1) == 8, "layout of `(found: bool, at: usize)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tpicomcddikd3;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; } gm_tplpbqf3duvn3;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(u8, u32)`");
typedef struct { gm_tmn7n0n9raou5 f0; uint8_t f1; uint8_t p2[3]; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tufm7evi61pnh;
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[2]; gm_ttovhfee8mf28 f1; gm_ttovhfee8mf28 f2; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_t06kd2nmcgb3u;
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t42ngc1q1mv6n) == 32 && _Alignof(gm_t42ngc1q1mv6n) == 8 && offsetof(gm_t42ngc1q1mv6n, f0) == 0 && offsetof(gm_t42ngc1q1mv6n, f1) == 8, "layout of `LcPlace`");
_Static_assert(sizeof(gm_t4t5k7ie8q2ib) == 16 && _Alignof(gm_t4t5k7ie8q2ib) == 4 && offsetof(gm_t4t5k7ie8q2ib, f0) == 0 && offsetof(gm_t4t5k7ie8q2ib, f1) == 8 && offsetof(gm_t4t5k7ie8q2ib, f2) == 12, "layout of `(from: IntW, r: u32, a: u32)`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[2]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_t5gklsu2t6jdp;
_Static_assert(sizeof(gm_t6f9getr6gcpr) == 24 && _Alignof(gm_t6f9getr6gcpr) == 8 && offsetof(gm_t6f9getr6gcpr, f0) == 0 && offsetof(gm_t6f9getr6gcpr, f1) == 4 && offsetof(gm_t6f9getr6gcpr, f2) == 16, "layout of `Prechecked`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tfbnciphf3261 v1; gm_tl5jbgvjjt15g v2; gm_t88rcucg1b7uk v3; gm_t88rcucg1b7uk v4; } f1; } gm_t7b7esi3n9r90;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_t96noogrpespd) == 12 && _Alignof(gm_t96noogrpespd) == 4 && offsetof(gm_t96noogrpespd, f0) == 0 && offsetof(gm_t96noogrpespd, f1) == 4 && offsetof(gm_t96noogrpespd, f2) == 8, "layout of `(negated: bool, elem: Ty, container: Ty)`");
_Static_assert(sizeof(gm_t9htsnnn66pn9) == 32 && _Alignof(gm_t9htsnnn66pn9) == 8 && offsetof(gm_t9htsnnn66pn9, f0) == 0 && offsetof(gm_t9htsnnn66pn9, f1) == 8 && offsetof(gm_t9htsnnn66pn9, f2) == 16, "layout of `(is_err: bool, code: ^Code, span: Span)`");
_Static_assert(sizeof(gm_t9ka92sj5labh) == 48 && _Alignof(gm_t9ka92sj5labh) == 8 && offsetof(gm_t9ka92sj5labh, f0) == 0 && offsetof(gm_t9ka92sj5labh, f1) == 8 && offsetof(gm_t9ka92sj5labh, f2) == 16 && offsetof(gm_t9ka92sj5labh, f3) == 32 && offsetof(gm_t9ka92sj5labh, f4) == 40, "layout of `(at: u32, callee: ^Node, args: []Arg, dst: Dest, node: ^Node)`");
_Static_assert(sizeof(gm_t9rfq1ocel0om) == 12 && _Alignof(gm_t9rfq1ocel0om) == 4 && offsetof(gm_t9rfq1ocel0om, f0) == 0 && offsetof(gm_t9rfq1ocel0om, f1) == 4, "layout of `Arg`");
_Static_assert(sizeof(gm_taohonfcrgrgb) == 32 && _Alignof(gm_taohonfcrgrgb) == 8 && offsetof(gm_taohonfcrgrgb, f0) == 0 && offsetof(gm_taohonfcrgrgb, f1) == 16 && offsetof(gm_taohonfcrgrgb, f2) == 20 && offsetof(gm_taohonfcrgrgb, f3) == 24, "layout of `(decls: []const u32, at: u32, size: u32, label: u32)`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
_Static_assert(sizeof(gm_tbeu0qv6bbs2s) == 32 && _Alignof(gm_tbeu0qv6bbs2s) == 8 && offsetof(gm_tbeu0qv6bbs2s, f0) == 0 && offsetof(gm_tbeu0qv6bbs2s, f1) == 16 && offsetof(gm_tbeu0qv6bbs2s, f2) == 24, "layout of `(args: []Arg, dst: Dest, node: ^Node)`");
_Static_assert(sizeof(gm_tbf135esvv9ja) == 32 && _Alignof(gm_tbf135esvv9ja) == 8 && offsetof(gm_tbf135esvv9ja, f0) == 0 && offsetof(gm_tbf135esvv9ja, f1) == 24, "layout of `?(p: u32, i: u32, esz: u64, size: u32, align: u32)`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t f1; uint8_t p2[1]; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tfd1kqjeh4les;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thaddei6om6bp) == 40 && _Alignof(gm_thaddei6om6bp) == 8 && offsetof(gm_thaddei6om6bp, f0) == 0 && offsetof(gm_thaddei6om6bp, f1) == 8 && offsetof(gm_thaddei6om6bp, f2) == 24 && offsetof(gm_thaddei6om6bp, f3) == 32, "layout of `(f: u32, args: []Arg, dst: Dest, node: ^Node)`");
_Static_assert(sizeof(gm_thji9nptko1bl) == 40 && _Alignof(gm_thji9nptko1bl) == 8 && offsetof(gm_thji9nptko1bl, f0) == 0 && offsetof(gm_thji9nptko1bl, f1) == 8 && offsetof(gm_thji9nptko1bl, f2) == 16 && offsetof(gm_thji9nptko1bl, f3) == 20 && offsetof(gm_thji9nptko1bl, f4) == 24 && offsetof(gm_thji9nptko1bl, f5) == 28 && offsetof(gm_thji9nptko1bl, f6) == 32, "layout of `(t: IntW, shift: IntW, wrap: bool, r: u32, a: u32, b: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tiag95i83438g) == 40 && _Alignof(gm_tiag95i83438g) == 8 && offsetof(gm_tiag95i83438g, f0) == 0 && offsetof(gm_tiag95i83438g, f1) == 8 && offsetof(gm_tiag95i83438g, f2) == 16 && offsetof(gm_tiag95i83438g, f3) == 20 && offsetof(gm_tiag95i83438g, f4) == 24 && offsetof(gm_tiag95i83438g, f5) == 32, "layout of `(t: IntW, shift: IntW, r: u32, a: u32, b: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_t15hmfia7l7vj f0; gm_ttovhfee8mf28 f1; gm_ttovhfee8mf28 f2; uint32_t f3; uint32_t f4; } gm_tknqtkodnrrqf;
_Static_assert(sizeof(gm_tl5jbgvjjt15g) == 32 && _Alignof(gm_tl5jbgvjjt15g) == 16 && offsetof(gm_tl5jbgvjjt15g, f0) == 0 && offsetof(gm_tl5jbgvjjt15g, f1) == 16, "layout of `(ty: Ty, bits: u128)`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tm7p68clol9c3) == 12 && _Alignof(gm_tm7p68clol9c3) == 4 && offsetof(gm_tm7p68clol9c3, f0) == 0 && offsetof(gm_tm7p68clol9c3, f1) == 8, "layout of `Step`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[2]; gm_tmn7n0n9raou5 f1; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tnkql1rjn1vbj;
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_to7n9gnqtgp47) == 32 && _Alignof(gm_to7n9gnqtgp47) == 8 && offsetof(gm_to7n9gnqtgp47, f0) == 0 && offsetof(gm_to7n9gnqtgp47, f1) == 4 && offsetof(gm_to7n9gnqtgp47, f2) == 12 && offsetof(gm_to7n9gnqtgp47, f3) == 16 && offsetof(gm_to7n9gnqtgp47, f4) == 24, "layout of `(op: UnOp, t: IntW, r: u32, a: u32, n: ^Node)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
_Static_assert(sizeof(gm_tpbd74u9dfumj) == 24 && _Alignof(gm_tpbd74u9dfumj) == 8 && offsetof(gm_tpbd74u9dfumj, f0) == 0 && offsetof(gm_tpbd74u9dfumj, f1) == 4 && offsetof(gm_tpbd74u9dfumj, f2) == 8 && offsetof(gm_tpbd74u9dfumj, f3) == 16, "layout of `(at: u32, ty: Ty, is_result: bool, n: ^Node)`");
_Static_assert(sizeof(gm_tpfol4ocdvoij) == 32 && _Alignof(gm_tpfol4ocdvoij) == 8 && offsetof(gm_tpfol4ocdvoij, f0) == 0 && offsetof(gm_tpfol4ocdvoij, f1) == 16 && offsetof(gm_tpfol4ocdvoij, f2) == 28, "layout of `(name: string, span: Span, ty: Ty)`");
_Static_assert(sizeof(gm_tpicomcddikd3) == 8 && _Alignof(gm_tpicomcddikd3) == 4 && offsetof(gm_tpicomcddikd3, f0) == 0 && offsetof(gm_tpicomcddikd3, f1) == 4, "layout of `(op: UnOp, t: Ty)`");
_Static_assert(sizeof(gm_tplpbqf3duvn3) == 8 && _Alignof(gm_tplpbqf3duvn3) == 4 && offsetof(gm_tplpbqf3duvn3, f0) == 0 && offsetof(gm_tplpbqf3duvn3, f1) == 4, "layout of `WithSlot`");
typedef struct { gm_t42ngc1q1mv6n f0; uint64_t f1; } gm_tqldqrr4q8ulh;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { gm_t15hmfia7l7vj f0; gm_ttovhfee8mf28 f1; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tsgq22mtkrem9;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; uint64_t v2; gm_tpfol4ocdvoij v3; uint32_t v4; } f1; } gm_tu78tssgij60g;
_Static_assert(sizeof(gm_tufm7evi61pnh) == 24 && _Alignof(gm_tufm7evi61pnh) == 4 && offsetof(gm_tufm7evi61pnh, f0) == 0 && offsetof(gm_tufm7evi61pnh, f1) == 8 && offsetof(gm_tufm7evi61pnh, f2) == 12 && offsetof(gm_tufm7evi61pnh, f3) == 16 && offsetof(gm_tufm7evi61pnh, f4) == 20, "layout of `(how: WordCmp, negated: bool, r: u32, a: u32, b: u32)`");
_Static_assert(sizeof(gm_t06kd2nmcgb3u) == 40 && _Alignof(gm_t06kd2nmcgb3u) == 8 && offsetof(gm_t06kd2nmcgb3u, f0) == 0 && offsetof(gm_t06kd2nmcgb3u, f1) == 4 && offsetof(gm_t06kd2nmcgb3u, f2) == 12 && offsetof(gm_t06kd2nmcgb3u, f3) == 20 && offsetof(gm_t06kd2nmcgb3u, f4) == 24 && offsetof(gm_t06kd2nmcgb3u, f5) == 28 && offsetof(gm_t06kd2nmcgb3u, f6) == 32, "layout of `(op: BinOp, t: IntW, shift: IntW, r: u32, a: u32, b: u32, n: ^Node)`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { gm_t7b7esi3n9r90 f0; uint64_t f1; uint8_t pe[8]; } gm_t592joge1j4uv;
_Static_assert(sizeof(gm_t5gklsu2t6jdp) == 12 && _Alignof(gm_t5gklsu2t6jdp) == 4 && offsetof(gm_t5gklsu2t6jdp, f0) == 0 && offsetof(gm_t5gklsu2t6jdp, f1) == 4 && offsetof(gm_t5gklsu2t6jdp, f2) == 8, "layout of `(op: BinOp, lt: Ty, rt: Ty)`");
_Static_assert(sizeof(gm_t7b7esi3n9r90) == 48 && _Alignof(gm_t7b7esi3n9r90) == 16 && offsetof(gm_t7b7esi3n9r90, f0) == 0 && offsetof(gm_t7b7esi3n9r90, f1) == 16, "layout of `Value`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tb31k5l794t7p v0; gm_thpdbp3q7rdrc v1; gm_t0m68qtp7uj1u v2; gm_tl874t2atnlh3 v3; gm_tl874t2atnlh3 v4; gm_tn3qmqcq7vsk9 v5; gm_thpdbp3q7rdrc v6; gm_thpdbp3q7rdrc v7; gm_t51d05oujnurh v8; gm_tiag95i83438g v9; gm_thji9nptko1bl v10; gm_tn3qmqcq7vsk9 v11; gm_t04llc5uen0qo v12; gm_t04llc5uen0qo v13; gm_t1lvkimu9u0hv v14; gm_thbsr19fadfjo v15; gm_tdi0t3ilv4peg v16; gm_tdqpbd1b4j0lu v17; gm_t4h1llua034m2 v18; gm_tb31k5l794t7p v19; gm_t06kd2nmcgb3u v20; gm_ti4ei62u4i1d9 v21; gm_te4o1hd8337m3 v22; gm_to8e1ootf3q7f v23; gm_tnkql1rjn1vbj v24; gm_tufm7evi61pnh v25; gm_tnkql1rjn1vbj v26; gm_tufm7evi61pnh v27; gm_tcc1rq4n1avb2 v28; gm_to7n9gnqtgp47 v29; gm_tknqtkodnrrqf v30; gm_t4t5k7ie8q2ib v31; gm_tsgq22mtkrem9 v32; gm_tfd1kqjeh4les v33; uint32_t v34; gm_tcc1rq4n1avb2 v35; gm_tcc1rq4n1avb2 v36; gm_t04llc5uen0qo v37; gm_t04llc5uen0qo v38; gm_t5r2drn9pjqkt v39; void * v40; void * v41; void * v42; void * v43; gm_t9htsnnn66pn9 v44; gm_thpdbp3q7rdrc v45; gm_thpdbp3q7rdrc v46; gm_tn3qmqcq7vsk9 v47; gm_tn3qmqcq7vsk9 v48; gm_t08gccnt508jo v49; gm_t6cngq8lhim84 v50; gm_t5r2drn9pjqkt v51; gm_t6f9getr6gcpr v52; gm_tpbd74u9dfumj v53; gm_tbeu0qv6bbs2s v54; gm_ttggq7ng4kp3p v55; gm_thaddei6om6bp v56; gm_t9ka92sj5labh v57; gm_t3hcdie243ee3 v58; gm_tbeu0qv6bbs2s v59; gm_tl874t2atnlh3 v60; gm_tl874t2atnlh3 v61; gm_tl874t2atnlh3 v62; gm_tiilmfd16v3fc v63; gm_tcc1rq4n1avb2 v64; gm_td7fbab3thbb2 v65; gm_to8e1ootf3q7f v66; gm_tcc1rq4n1avb2 v67; uint32_t v68; uint32_t v69; void * v70; uint32_t v71; gm_tcc1rq4n1avb2 v72; uint32_t v73; uint32_t v74; uint32_t v75; gm_tl874t2atnlh3 v76; gm_taohonfcrgrgb v77; gm_tcc1rq4n1avb2 v78; } f1; } gm_t8bie9dvdanmj;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; gm_t419mo45g7j0a v1; } f1; } gm_tcgnlqgmuvh2q;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tfd1kqjeh4les) == 16 && _Alignof(gm_tfd1kqjeh4les) == 4 && offsetof(gm_tfd1kqjeh4les, f0) == 0 && offsetof(gm_tfd1kqjeh4les, f1) == 2 && offsetof(gm_tfd1kqjeh4les, f2) == 4 && offsetof(gm_tfd1kqjeh4les, f3) == 8 && offsetof(gm_tfd1kqjeh4les, f4) == 12, "layout of `(op: BinOp, wide: bool, r: u32, a: u32, b: u32)`");
_Static_assert(sizeof(gm_tknqtkodnrrqf) == 36 && _Alignof(gm_tknqtkodnrrqf) == 4 && offsetof(gm_tknqtkodnrrqf, f0) == 0 && offsetof(gm_tknqtkodnrrqf, f1) == 12 && offsetof(gm_tknqtkodnrrqf, f2) == 20 && offsetof(gm_tknqtkodnrrqf, f3) == 28 && offsetof(gm_tknqtkodnrrqf, f4) == 32, "layout of `(op: Builtin, from: IntW, to: IntW, r: u32, a: u32)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
typedef struct { gm_tu78tssgij60g f0; gm_b16_8 f1; } gm_tlg23kb3oj23s;
_Static_assert(sizeof(gm_tnkql1rjn1vbj) == 24 && _Alignof(gm_tnkql1rjn1vbj) == 4 && offsetof(gm_tnkql1rjn1vbj, f0) == 0 && offsetof(gm_tnkql1rjn1vbj, f1) == 4 && offsetof(gm_tnkql1rjn1vbj, f2) == 12 && offsetof(gm_tnkql1rjn1vbj, f3) == 16 && offsetof(gm_tnkql1rjn1vbj, f4) == 20, "layout of `(op: BinOp, how: WordCmp, r: u32, a: u32, b: u32)`");
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tqldqrr4q8ulh) == 40 && _Alignof(gm_tqldqrr4q8ulh) == 8 && offsetof(gm_tqldqrr4q8ulh, f0) == 0 && offsetof(gm_tqldqrr4q8ulh, f1) == 32, "layout of `(where: LcPlace, align: u64)`");
_Static_assert(sizeof(gm_tsgq22mtkrem9) == 32 && _Alignof(gm_tsgq22mtkrem9) == 4 && offsetof(gm_tsgq22mtkrem9, f0) == 0 && offsetof(gm_tsgq22mtkrem9, f1) == 12 && offsetof(gm_tsgq22mtkrem9, f2) == 20 && offsetof(gm_tsgq22mtkrem9, f3) == 24 && offsetof(gm_tsgq22mtkrem9, f4) == 28, "layout of `(op: Builtin, t: IntW, r: u32, a: u32, b: u32)`");
_Static_assert(sizeof(gm_tu78tssgij60g) == 40 && _Alignof(gm_tu78tssgij60g) == 8 && offsetof(gm_tu78tssgij60g, f0) == 0 && offsetof(gm_tu78tssgij60g, f1) == 8, "layout of `Base`");
_Static_assert(sizeof(gm_t592joge1j4uv) == 64 && _Alignof(gm_t592joge1j4uv) == 16 && offsetof(gm_t592joge1j4uv, f0) == 0 && offsetof(gm_t592joge1j4uv, f1) == 48, "layout of `(index: Value, size: u64)`");
_Static_assert(sizeof(gm_t8bie9dvdanmj) == 56 && _Alignof(gm_t8bie9dvdanmj) == 8 && offsetof(gm_t8bie9dvdanmj, f0) == 0 && offsetof(gm_t8bie9dvdanmj, f1) == 8, "layout of `Ins`");
_Static_assert(sizeof(gm_tcgnlqgmuvh2q) == 40 && _Alignof(gm_tcgnlqgmuvh2q) == 8 && offsetof(gm_tcgnlqgmuvh2q, f0) == 0 && offsetof(gm_tcgnlqgmuvh2q, f1) == 8, "layout of `GenSink`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tb31k5l794t7p v0; gm_t592joge1j4uv v1; gm_t592joge1j4uv v2; gm_tlcm4lvu3g1a8 v3; } f1; } gm_tfqmtuprvunod;
typedef struct { gm_tcgnlqgmuvh2q f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; uint8_t f4; uint8_t pe[7]; } gm_th85ofcroahr1;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tlg23kb3oj23s) == 56 && _Alignof(gm_tlg23kb3oj23s) == 8 && offsetof(gm_tlg23kb3oj23s, f0) == 0 && offsetof(gm_tlg23kb3oj23s, f1) == 40, "layout of `Place`");
_Static_assert(sizeof(gm_tfqmtuprvunod) == 80 && _Alignof(gm_tfqmtuprvunod) == 16 && offsetof(gm_tfqmtuprvunod, f0) == 0 && offsetof(gm_tfqmtuprvunod, f1) == 16, "layout of `Proj`");
_Static_assert(sizeof(gm_th85ofcroahr1) == 96 && _Alignof(gm_th85ofcroahr1) == 8 && offsetof(gm_th85ofcroahr1, f0) == 0 && offsetof(gm_th85ofcroahr1, f1) == 40 && offsetof(gm_th85ofcroahr1, f2) == 56 && offsetof(gm_th85ofcroahr1, f3) == 72 && offsetof(gm_th85ofcroahr1, f4) == 88, "layout of `(sink: GenSink, pieces: []const string, specs: []const FmtSpec, tys: []Ty, table: bool)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5gklsu2t6jdp v0; gm_tpicomcddikd3 v1; gm_tbngattl1fo51 v2; gm_t96noogrpespd v3; gm_tm7p68clol9c3 v4; gm_b16_8 v5; gm_tplpbqf3duvn3 v6; gm_tplpbqf3duvn3 v7; uint64_t v8; uint8_t v9; gm_th2lqbo77pvsc v10; gm_t9qkh0rsooc8d v11; uint32_t v12; gm_tphtgnn9vgkcv v13; gm_tqs5p4n2tq19v v14; gm_tplpbqf3duvn3 v15; gm_b16_8 v16; gm_b16_8 v17; gm_th85ofcroahr1 v18; uint32_t v19; gm_t88rcucg1b7uk v20; } f1; } gm_thhc5dhmsi8pk;
_Static_assert(sizeof(gm_thhc5dhmsi8pk) == 104 && _Alignof(gm_thhc5dhmsi8pk) == 8 && offsetof(gm_thhc5dhmsi8pk, f0) == 0 && offsetof(gm_thhc5dhmsi8pk, f1) == 8, "layout of `GenOp`");
struct gm_fr_add_off_cgsio6u {
    gm_frame h;
    gm_t42ngc1q1mv6n ret;
};
struct gm_fr_align_15fjgq1 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fa4sjvq_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_j41rrvu_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_is_packed_8fhislp {
    gm_frame h;
    gm_tpautr4br7h3l l3; /* def */
    uint8_t ret;
};
struct gm_fr_kind_htv6093 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_lc_addr_vu86l1m {
    gm_frame h;
    gm_tlg23kb3oj23s l2; /* pl */
    gm_trqfvmjtt4sij l4; /* scratch */
    gm_tqldqrr4q8ulh l5; /* w */
    gm_b0_1 ret;
};
struct gm_fr_lc_base_chrgrrl {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_lc_emit_nu86r7d {
    gm_frame h;
    gm_t8bie9dvdanmj l1; /* i */
    gm_b0_1 ret;
};
struct gm_fr_lc_get_puerdfi {
    gm_frame h;
    gm_tlg23kb3oj23s l2; /* pl */
    gm_trqfvmjtt4sij l6; /* scratch */
    gm_tqldqrr4q8ulh l7; /* w */
    gm_b0_1 ret;
};
struct gm_fr_lc_give_380a4h8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lc_index_reg_9ddg10q {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* i */
    uint32_t ret;
};
struct gm_fr_lc_load_at_dvvec6c {
    gm_frame h;
    gm_tlg23kb3oj23s l2; /* pl */
    gm_trqfvmjtt4sij l7; /* scratch */
    gm_tqldqrr4q8ulh l8; /* w */
    gm_b0_1 ret;
};
struct gm_fr_lc_load_ubk8r15 {
    gm_frame h;
    gm_tlg23kb3oj23s l2; /* pl */
    gm_trqfvmjtt4sij l6; /* scratch */
    gm_tqldqrr4q8ulh l7; /* w */
    gm_b0_1 ret;
};
struct gm_fr_lc_place_ahqjl0p {
    gm_frame h;
    gm_tlg23kb3oj23s l1; /* pl */
    gm_tlg23kb3oj23s l19; /* gp */
    gm_tfqmtuprvunod l25; /* x */
    gm_t7b7esi3n9r90 l31; /* i */
    gm_t7b7esi3n9r90 l33; /* i */
    gm_tqldqrr4q8ulh ret;
};
struct gm_fr_lc_put_6s63lt6 {
    gm_frame h;
    gm_tlg23kb3oj23s l1; /* pl */
    gm_trqfvmjtt4sij l6; /* scratch */
    gm_tqldqrr4q8ulh l7; /* w */
    gm_b0_1 ret;
};
struct gm_fr_lc_read_njdl4kf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lc_step_5ts5lj2 {
    gm_frame h;
    gm_tlg23kb3oj23s l1; /* pl */
    gm_t7b7esi3n9r90 l4; /* si */
    gm_tbf135esvv9ja ret;
};
struct gm_fr_lc_store_p508g39 {
    gm_frame h;
    gm_tlg23kb3oj23s l1; /* pl */
    gm_t7b7esi3n9r90 l2; /* v */
    gm_trqfvmjtt4sij l7; /* scratch */
    gm_tqldqrr4q8ulh l8; /* w */
    gm_b0_1 ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mask64_vvoc1f6 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_push_7g6eqp6_2 {
    gm_frame h;
    gm_t8bie9dvdanmj l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_80s6ctu_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_uninit_word_mahth3v {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_word_bits_28rat0h {
    gm_frame h;
    uint64_t ret;
};
__attribute__((aligned(4))) void gm_f_add_off_cgsio6u(void *gm_out, const void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_t42ngc1q1mv6n gm_f_add_off_cgsio6u_c(gm_t42ngc1q1mv6n a0, uint64_t a1);
__attribute__((aligned(4))) void * gm_f_adt_of_8k5vqud(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_15fjgq1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_ancestor_o28bfm6(void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_arg_at_q821du9(gm_t9rfq1ocel0om a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fa4sjvq_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_field_type_ph14klv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_packed_8fhislp(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_addr_vu86l1m(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) uint32_t gm_f_lc_alloc_82anfem(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9rfq1ocel0om gm_f_lc_arg_b9sli5p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_lc_base_chrgrrl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2, void * a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_emit_nu86r7d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_gen_jm9tnpn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, gm_tj2m9dbh1ekv6 a3, gm_t88rcucg1b7uk a4, gm_tl874t2atnlh3 a5, uint8_t a6);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_get_puerdfi(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint64_t a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_give_380a4h8(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_lc_in_reg_decu7kf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_lc_index_reg_9ddg10q(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_load_at_dvvec6c(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint64_t a3, uint64_t a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_load_ubk8r15(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_lc_local_reg_73rusr0(void * a0, uint32_t a1);
__attribute__((aligned(4))) void * gm_f_lc_node_mb0pcd1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void gm_f_lc_place_ahqjl0p(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2, void * a3, uint8_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_put_6s63lt6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2, uint64_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_read_njdl4kf(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint32_t a3, uint32_t a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) uint32_t gm_f_lc_scratch_38h6rev(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_lc_step_5ts5lj2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_store_p508g39(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) uint32_t gm_f_lc_val_v92e8mn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t9rfq1ocel0om gm_f_lc_word_bytes_9co1bu3(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_mask64_vvoc1f6(uint32_t a0);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_place_type_5jm3hnm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_pointee_5ui0dk7(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_uninit_word_mahth3v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_value_type_p69quvj(void * a0, const void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_word_bits_28rat0h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2);
extern const gm_cp0utnbgndu_t gm_cp0utnbgndu[1] __attribute__((aligned(8)));
extern const uint8_t gm_sj85nechopaet[54];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srch12rfrebvus5[];
extern const char gm_srcib2fud1eu3hn[];
extern const char gm_srcrgc9bkquf6nr[];
inline __attribute__((aligned(4))) uint64_t gm_f_align_15fjgq1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_15fjgq1 F;
    void * gm_l0; /* m */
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
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fa4sjvq_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fa4sjvq_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_j41rrvu_2 F;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_packed_8fhislp(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_packed_8fhislp F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    void * gm_l2; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * gm_l4;
    uint8_t gm_l5;
    void * t4 = gm_l0;
    gm_t88rcucg1b7uk t5 = gm_l1;
    void * t6 = gm_f_adt_of_8k5vqud(t4, GM_CONV(gm_csguankko4lmhd, t5));
    gm_l4 = t6;
    uint8_t t7 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (t7) {
        void * t8 = GM_LD(void *, ((uint8_t *)&gm_l4));
        gm_l2 = t8;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            void * t9 = gm_l2;
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 24) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t9) + 24) + 8), 48);
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 16));
            gm_l5 = t12;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l5 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t13 = gm_l5;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_htv6093 F;
    void * gm_l0; /* m */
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_emit_nu86r7d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_lc_emit_nu86r7d F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 24);
    gm_b0_1 t4 = gm_f_push_7g6eqp6_2((void *)NULL, cx, NULL, t3, &(*(gm_t8bie9dvdanmj *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_give_380a4h8(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_lc_give_380a4h8 F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* r */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 152);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_mask64_vvoc1f6(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mask64_vvoc1f6 F;
    uint32_t gm_l0; /* bits */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l1;
    uint32_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint32_t)64ULL));
    if (t3) {
        uint64_t t4 = (uint64_t)~((uint64_t)0ULL);
        gm_l1 = t4;
    } else {
        uint32_t t5 = gm_l0;
        uint64_t t6 = (uint64_t)t5;
        unsigned __int128 n7 = (unsigned __int128)t6;
        if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_srch12rfrebvus5, 7, 66);
        uint64_t t8 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n7);
        uint64_t t9 = (uint64_t)((uint64_t)t8 - (uint64_t)((uint64_t)1ULL));
        gm_l1 = t9;
    }
    uint64_t t10 = gm_l1;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu_2 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_uninit_word_mahth3v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_uninit_word_mahth3v F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t2) + 16));
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t5 = (uint8_t)(!(t4 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
    if (t5) {
        F.ret = ((uint64_t)0ULL);
        goto gm_fret;
    }
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l1;
    uint64_t t9 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t r10; bool o11 = __builtin_mul_overflow(((uint64_t)8ULL), t9, &r10);
    if (o11) gm_trap("integer overflow in `*`", gm_srcib2fud1eu3hn, 363, 37);
    uint64_t t12 = r10;
    uint64_t t13 = (t12 < ((uint64_t)64ULL) ? t12 : ((uint64_t)64ULL));
    uint32_t t14 = (uint32_t)t13;
    uint64_t t15 = gm_f_mask64_vvoc1f6(t14);
    uint64_t t16 = (uint64_t)(((uint64_t)12297829382473034410ULL) & t15);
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
inline __attribute__((aligned(4))) uint64_t gm_f_word_bits_28rat0h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2) {
    struct gm_fr_word_bits_28rat0h F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* bits */
    GM_STACK_CHECK(&F, 100u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l2;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint64_t t5 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t r6; bool o7 = __builtin_mul_overflow(((uint64_t)8ULL), t5, &r6);
    if (o7) gm_trap("integer overflow in `*`", gm_srcib2fud1eu3hn, 357, 85);
    uint64_t t8 = r6;
    uint64_t t9 = (t8 < ((uint64_t)64ULL) ? t8 : ((uint64_t)64ULL));
    uint32_t t10 = (uint32_t)t9;
    uint64_t t11 = gm_f_mask64_vvoc1f6(t10);
    uint64_t t12 = (uint64_t)(t2 & t11);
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
__attribute__((aligned(4))) void gm_f_add_off_cgsio6u(void *gm_out, const void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_add_off_cgsio6u F;
    gm_t42ngc1q1mv6n gm_l0; /* w */
    uint64_t gm_l1; /* off */
    uint32_t gm_l2; /* at */
    uint32_t gm_l3; /* at */
    uint32_t gm_l4; /* d */
    uint32_t gm_l5; /* l */
    uint64_t gm_l6; /* o */
    uint32_t gm_l7; /* levels */
    uint32_t gm_l8; /* l */
    uint64_t gm_l9; /* rel */
    uint32_t gm_l10; /* levels */
    uint32_t gm_l11; /* l */
    uint64_t gm_l12; /* rel */
    uint32_t gm_l13; /* d */
    uint32_t gm_l14; /* b */
    uint64_t gm_l15; /* o */
    uint32_t gm_l16; /* r */
    GM_STACK_CHECK_SHALLOW(&F, 490u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    gm_t42ngc1q1mv6n gm_l17;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)1ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)a0) + 8));
            gm_l2 = t12;
            uint32_t t13 = gm_l2;
            uint64_t t14 = gm_l1;
            if (!((uint64_t)(t14) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 169, 25);
            uint32_t t15 = (uint32_t)t14;
            uint32_t r16; bool o17 = __builtin_add_overflow(t13, t15, &r16);
            if (o17) gm_trap("integer overflow in `+`", gm_srcib2fud1eu3hn, 169, 20);
            uint32_t t18 = r16;
            GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l17 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l17 + 0), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&gm_l17 + 8), t18);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)2ULL));
            if (!t20) {
                goto gm_lb3;
            }
            uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)a0) + 8));
            gm_l3 = t21;
            uint32_t t22 = GM_LD(uint32_t, ((((uint8_t *)a0) + 8) + 4));
            gm_l4 = t22;
            uint32_t t23 = gm_l3;
            uint64_t t24 = gm_l1;
            if (!((uint64_t)(t24) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 170, 30);
            uint32_t t25 = (uint32_t)t24;
            uint32_t r26; bool o27 = __builtin_add_overflow(t23, t25, &r26);
            if (o27) gm_trap("integer overflow in `+`", gm_srcib2fud1eu3hn, 170, 25);
            uint32_t t28 = r26;
            uint32_t t29 = gm_l4;
            gm_tcc1rq4n1avb2 t30;
            GM_ST(uint32_t, ((uint8_t *)&t30 + 0), t28);
            GM_ST(uint32_t, ((uint8_t *)&t30 + 4), t29);
            GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l17 + 0), ((uint8_t)2ULL));
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&gm_l17 + 8), t30);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)3ULL));
            if (!t32) {
                goto gm_lb4;
            }
            uint32_t t33 = GM_LD(uint32_t, (((uint8_t *)a0) + 8));
            gm_l5 = t33;
            uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
            gm_l6 = t34;
            uint32_t t35 = gm_l5;
            uint64_t t36 = gm_l6;
            uint64_t t37 = gm_l1;
            uint64_t r38; bool o39 = __builtin_add_overflow(t36, t37, &r38);
            if (o39) gm_trap("integer overflow in `+`", gm_srcib2fud1eu3hn, 171, 31);
            uint64_t t40 = r38;
            gm_tb31k5l794t7p t41;
            GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
            GM_ST(uint32_t, ((uint8_t *)&t41 + 0), t35);
            GM_ST(uint64_t, ((uint8_t *)&t41 + 8), t40);
            GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l17 + 0), ((uint8_t)3ULL));
            GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&gm_l17 + 8), t41);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)4ULL));
            if (!t43) {
                goto gm_lb5;
            }
            uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)a0) + 8));
            gm_l7 = t44;
            uint32_t t45 = GM_LD(uint32_t, ((((uint8_t *)a0) + 8) + 4));
            gm_l8 = t45;
            uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
            gm_l9 = t46;
            uint32_t t47 = gm_l7;
            uint32_t t48 = gm_l8;
            uint64_t t49 = gm_l9;
            uint64_t t50 = gm_l1;
            uint64_t r51; bool o52 = __builtin_add_overflow(t49, t50, &r51);
            if (o52) gm_trap("integer overflow in `+`", gm_srcib2fud1eu3hn, 172, 49);
            uint64_t t53 = r51;
            gm_t4h1llua034m2 t54;
            GM_ST(uint32_t, ((uint8_t *)&t54 + 0), t47);
            GM_ST(uint32_t, ((uint8_t *)&t54 + 4), t48);
            GM_ST(uint64_t, ((uint8_t *)&t54 + 8), t53);
            GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l17 + 0), ((uint8_t)4ULL));
            GM_ST(gm_t4h1llua034m2, ((uint8_t *)&gm_l17 + 8), t54);
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)5ULL));
            if (!t56) {
                goto gm_lb6;
            }
            uint32_t t57 = GM_LD(uint32_t, (((uint8_t *)a0) + 8));
            gm_l10 = t57;
            uint32_t t58 = GM_LD(uint32_t, ((((uint8_t *)a0) + 8) + 4));
            gm_l11 = t58;
            uint64_t t59 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
            gm_l12 = t59;
            uint32_t t60 = GM_LD(uint32_t, ((((uint8_t *)a0) + 8) + 16));
            gm_l13 = t60;
            {
                uint32_t t61 = gm_l10;
                uint32_t t62 = gm_l11;
                uint64_t t63 = gm_l12;
                uint64_t t64 = gm_l1;
                uint64_t r65; bool o66 = __builtin_add_overflow(t63, t64, &r65);
                if (o66) gm_trap("integer overflow in `+`", gm_srcib2fud1eu3hn, 173, 54);
                uint64_t t67 = r65;
                uint32_t t68 = gm_l13;
                gm_tjqgc9rpvqnkt t69;
                GM_ST(uint32_t, (uint8_t *)&t69 + 20, 0);
                GM_ST(uint32_t, ((uint8_t *)&t69 + 0), t61);
                GM_ST(uint32_t, ((uint8_t *)&t69 + 4), t62);
                GM_ST(uint64_t, ((uint8_t *)&t69 + 8), t67);
                GM_ST(uint32_t, ((uint8_t *)&t69 + 16), t68);
                GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&gm_l17 + 0), ((uint8_t)5ULL));
                GM_ST(gm_tjqgc9rpvqnkt, ((uint8_t *)&gm_l17 + 8), t69);
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)6ULL));
            if (!t71) {
                goto gm_lb7;
            }
            uint32_t t72 = GM_LD(uint32_t, (((uint8_t *)a0) + 8));
            gm_l14 = t72;
            uint64_t t73 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
            gm_l15 = t73;
            uint32_t t74 = gm_l14;
            uint64_t t75 = gm_l15;
            uint64_t t76 = gm_l1;
            uint64_t r77; bool o78 = __builtin_add_overflow(t75, t76, &r77);
            if (o78) gm_trap("integer overflow in `+`", gm_srcib2fud1eu3hn, 174, 27);
            uint64_t t79 = r77;
            gm_tb31k5l794t7p t80;
            GM_ST(uint32_t, (uint8_t *)&t80 + 4, 0);
            GM_ST(uint32_t, ((uint8_t *)&t80 + 0), t74);
            GM_ST(uint64_t, ((uint8_t *)&t80 + 8), t79);
            GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l17 + 0), ((uint8_t)6ULL));
            GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&gm_l17 + 8), t80);
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t82 = (uint8_t)(t81 == ((uint8_t)0ULL));
            if (!t82) {
                goto gm_lb8;
            }
            uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)a0) + 8));
            gm_l16 = t83;
            uint32_t t84 = gm_l16;
            GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l17 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l17 + 0), ((uint8_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&gm_l17 + 8), t84);
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 168, 51);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l17), 32);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_t42ngc1q1mv6n gm_f_add_off_cgsio6u_c(gm_t42ngc1q1mv6n a0, uint64_t a1) { gm_t42ngc1q1mv6n gm_r; gm_f_add_off_cgsio6u(&gm_r, &a0, a1); return gm_r; }
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_addr_vu86l1m(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_lc_addr_vu86l1m F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* r */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l6; /* b */
    uint64_t gm_l7; /* off */
    uint32_t gm_l8; /* l */
    uint64_t gm_l9; /* off */
    uint32_t gm_l10; /* levels */
    uint32_t gm_l11; /* l */
    uint64_t gm_l12; /* rel */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint32_t gm_l15; /* x */
    GM_STACK_CHECK(&F, 1259u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_go2qg0b((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t12;
    }
    {
        void * t13 = gm_l0;
        gm_tl874t2atnlh3 t14 = gm_l3;
        void * t15 = (void *)((uint8_t *)&F.l4);
        gm_tlg23kb3oj23s t16 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)a2));
        gm_f_lc_place_ahqjl0p((void *)&F.l5, (void *)NULL, cx, NULL, t13, &t16, t14, t15, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)6ULL));
            if (!t18) {
                goto gm_lb2;
            }
            uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 8));
            gm_l6 = t19;
            uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 8) + 8));
            gm_l7 = t20;
            uint32_t t21 = gm_l6;
            uint32_t t22 = gm_l1;
            uint8_t t23 = (!(t21 == t22));
            if (t23) {
                void * t24 = gm_l0;
                uint32_t t25 = gm_l1;
                uint32_t t26 = gm_l6;
                gm_tcc1rq4n1avb2 t27;
                GM_ST(uint32_t, ((uint8_t *)&t27 + 0), t25);
                GM_ST(uint32_t, ((uint8_t *)&t27 + 4), t26);
                gm_t8bie9dvdanmj t28;
                memset(&t28, 0, sizeof t28);
                GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)67ULL));
                GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t28 + 8), t27);
                gm_b0_1 t29 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t24, &t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint64_t t30 = gm_l7;
            uint8_t t31 = (!(t30 == ((uint64_t)0ULL)));
            if (t31) {
                void * t32 = gm_l0;
                uint32_t t33 = gm_l1;
                uint64_t t34 = gm_l7;
                gm_tb31k5l794t7p t35;
                GM_ST(uint32_t, (uint8_t *)&t35 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t35 + 0), t33);
                GM_ST(uint64_t, ((uint8_t *)&t35 + 8), t34);
                gm_t8bie9dvdanmj t36;
                memset(&t36, 0, sizeof t36);
                GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)19ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t36 + 8), t35);
                gm_b0_1 t37 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t32, &t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)3ULL));
            if (!t39) {
                goto gm_lb3;
            }
            uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 8));
            gm_l8 = t40;
            uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 8) + 8));
            gm_l9 = t41;
            void * t42 = gm_l0;
            uint32_t t43 = gm_l1;
            uint32_t t44 = gm_l8;
            void * t45 = gm_l0;
            void * t46 = gm_l0;
            void * t47 = GM_LD(void *, ((uint8_t *)t46));
            void * t48 = GM_LD(void *, (((uint8_t *)t47) + 8));
            void * t49 = (void *)(((uint8_t *)t48) + 8);
            gm_t88rcucg1b7uk t50 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tl874t2atnlh3 t51 = gm_l3;
            void * t52 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t45, t50, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_to8e1ootf3q7f t53;
            GM_ST(uint32_t, ((uint8_t *)&t53 + 0), t43);
            GM_ST(uint32_t, ((uint8_t *)&t53 + 4), t44);
            GM_ST(void *, ((uint8_t *)&t53 + 8), t52);
            gm_t8bie9dvdanmj t54;
            memset(&t54, 0, sizeof t54);
            GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)66ULL));
            GM_ST(gm_to8e1ootf3q7f, ((uint8_t *)&t54 + 8), t53);
            gm_b0_1 t55 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t42, &t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t56 = gm_l9;
            uint8_t t57 = (!(t56 == ((uint64_t)0ULL)));
            if (t57) {
                void * t58 = gm_l0;
                uint32_t t59 = gm_l1;
                uint64_t t60 = gm_l9;
                gm_tb31k5l794t7p t61;
                GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t61 + 0), t59);
                GM_ST(uint64_t, ((uint8_t *)&t61 + 8), t60);
                gm_t8bie9dvdanmj t62;
                memset(&t62, 0, sizeof t62);
                GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)19ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t62 + 8), t61);
                gm_b0_1 t63 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t58, &t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)4ULL));
            if (!t65) {
                goto gm_lb4;
            }
            uint32_t t66 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 8));
            gm_l10 = t66;
            uint32_t t67 = GM_LD(uint32_t, ((((uint8_t *)&F.l5) + 8) + 4));
            gm_l11 = t67;
            uint64_t t68 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 8) + 8));
            gm_l12 = t68;
            {
                void * t69 = gm_l0;
                uint32_t t70 = gm_l1;
                uint32_t t71 = gm_l10;
                uint32_t t72 = gm_l11;
                void * t73 = gm_l0;
                void * t74 = gm_l0;
                void * t75 = GM_LD(void *, ((uint8_t *)t74));
                void * t76 = GM_LD(void *, (((uint8_t *)t75) + 8));
                void * t77 = (void *)(((uint8_t *)t76) + 8);
                gm_t88rcucg1b7uk t78 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tl874t2atnlh3 t79 = gm_l3;
                void * t80 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t73, t78, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t08gccnt508jo t81;
                GM_ST(uint32_t, (uint8_t *)&t81 + 12, 0);
                GM_ST(uint32_t, ((uint8_t *)&t81 + 0), t70);
                GM_ST(uint32_t, ((uint8_t *)&t81 + 4), t71);
                GM_ST(uint32_t, ((uint8_t *)&t81 + 8), t72);
                GM_ST(void *, ((uint8_t *)&t81 + 16), t80);
                gm_t8bie9dvdanmj t82;
                GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t82 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t82 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t82 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t82 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)49ULL));
                GM_ST(gm_t08gccnt508jo, ((uint8_t *)&t82 + 8), t81);
                gm_b0_1 t83 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t69, &t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint64_t t84 = gm_l12;
            uint8_t t85 = (!(t84 == ((uint64_t)0ULL)));
            if (t85) {
                void * t86 = gm_l0;
                uint32_t t87 = gm_l1;
                uint64_t t88 = gm_l12;
                gm_tb31k5l794t7p t89;
                GM_ST(uint32_t, (uint8_t *)&t89 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t89 + 0), t87);
                GM_ST(uint64_t, ((uint8_t *)&t89 + 8), t88);
                gm_t8bie9dvdanmj t90;
                memset(&t90, 0, sizeof t90);
                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)19ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t90 + 8), t89);
                gm_b0_1 t91 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t86, &t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            void * t92 = gm_l0;
            gm_b16_8 t93;
            GM_ST(void *, (uint8_t *)&t93, (void *)(gm_sj85nechopaet));
            GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(53));
            gm_thhc5dhmsi8pk t94;
            memset(&t94, 0, sizeof t94);
            GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)18ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&t94 + 8), t93);
            gm_b16_8 t95 = gm_f_empty_slice_fa4sjvq_2();
            void * t96 = gm_l0;
            void * t97 = GM_LD(void *, ((uint8_t *)t96));
            void * t98 = GM_LD(void *, (((uint8_t *)t97) + 8));
            void * t99 = (void *)(((uint8_t *)t98) + 8);
            gm_tj2m9dbh1ekv6 t100;
            GM_ST(uint8_t, (uint8_t *)&t100 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t100 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t100 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)0ULL));
            gm_t88rcucg1b7uk t101 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t99);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tl874t2atnlh3 t102 = gm_l3;
            gm_b0_1 t103 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t92, &t94, t95, t100, t101, t102, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 331, 5);
    }
gm_lb1:;
    gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_l13 = t104;
    gm_l14 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t105 = gm_l14;
            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
            uint8_t t107 = (t105 < t106);
            if (!t107) {
                goto gm_lb6;
            }
            {
                void * t108 = GM_LD(void *, ((uint8_t *)&gm_l13));
                uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                uint64_t t110 = gm_l14;
                {
                    {
                        uint32_t t111 = GM_LD(uint32_t, (((uint8_t *)t108) + (uintptr_t)t110 * 4));
                        gm_l15 = t111;
                        void * t112 = gm_l0;
                        uint32_t t113 = gm_l15;
                        gm_b0_1 t114 = gm_f_lc_give_380a4h8((void *)NULL, cx, NULL, t112, t113);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 346, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t115 = gm_l14;
            uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
            gm_l14 = t116;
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
__attribute__((aligned(4))) uint32_t gm_f_lc_base_chrgrrl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2, void * a3) {
    struct gm_fr_lc_base_chrgrrl F;
    void * gm_l0; /* c */
    gm_t42ngc1q1mv6n gm_l1; /* w */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* scratch */
    uint32_t gm_l4; /* b */
    uint32_t gm_l5; /* r */
    uint64_t gm_l6; /* off */
    uint32_t gm_l7; /* l */
    uint64_t gm_l8; /* off */
    uint32_t gm_l9; /* levels */
    uint32_t gm_l10; /* l */
    uint64_t gm_l11; /* rel */
    GM_STACK_CHECK(&F, 885u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    void * t7 = gm_l0;
    uint32_t t8 = gm_f_lc_alloc_82anfem((void *)NULL, cx, NULL, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t8;
    void * t9 = gm_l3;
    uint32_t t10 = gm_l4;
    gm_b0_1 t11 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)6ULL));
            if (!t13) {
                goto gm_lb2;
            }
            uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
            gm_l5 = t14;
            uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)&gm_l1) + 8) + 8));
            gm_l6 = t15;
            void * t16 = gm_l0;
            uint32_t t17 = gm_l4;
            uint32_t t18 = gm_l5;
            gm_tcc1rq4n1avb2 t19;
            GM_ST(uint32_t, ((uint8_t *)&t19 + 0), t17);
            GM_ST(uint32_t, ((uint8_t *)&t19 + 4), t18);
            gm_t8bie9dvdanmj t20;
            memset(&t20, 0, sizeof t20);
            GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)67ULL));
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t20 + 8), t19);
            gm_b0_1 t21 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t16, &t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t22 = gm_l6;
            uint8_t t23 = (!(t22 == ((uint64_t)0ULL)));
            if (t23) {
                void * t24 = gm_l0;
                uint32_t t25 = gm_l4;
                uint64_t t26 = gm_l6;
                gm_tb31k5l794t7p t27;
                GM_ST(uint32_t, (uint8_t *)&t27 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t27 + 0), t25);
                GM_ST(uint64_t, ((uint8_t *)&t27 + 8), t26);
                gm_t8bie9dvdanmj t28;
                memset(&t28, 0, sizeof t28);
                GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)19ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t28 + 8), t27);
                gm_b0_1 t29 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t24, &t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)3ULL));
            if (!t31) {
                goto gm_lb3;
            }
            uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
            gm_l7 = t32;
            uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)&gm_l1) + 8) + 8));
            gm_l8 = t33;
            void * t34 = gm_l0;
            uint32_t t35 = gm_l4;
            uint32_t t36 = gm_l7;
            void * t37 = gm_l0;
            void * t38 = gm_l0;
            void * t39 = GM_LD(void *, ((uint8_t *)t38));
            void * t40 = GM_LD(void *, (((uint8_t *)t39) + 8));
            void * t41 = (void *)(((uint8_t *)t40) + 8);
            gm_t88rcucg1b7uk t42 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tl874t2atnlh3 t43 = gm_l2;
            void * t44 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t37, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_to8e1ootf3q7f t45;
            GM_ST(uint32_t, ((uint8_t *)&t45 + 0), t35);
            GM_ST(uint32_t, ((uint8_t *)&t45 + 4), t36);
            GM_ST(void *, ((uint8_t *)&t45 + 8), t44);
            gm_t8bie9dvdanmj t46;
            memset(&t46, 0, sizeof t46);
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)66ULL));
            GM_ST(gm_to8e1ootf3q7f, ((uint8_t *)&t46 + 8), t45);
            gm_b0_1 t47 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t34, &t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t48 = gm_l8;
            uint8_t t49 = (!(t48 == ((uint64_t)0ULL)));
            if (t49) {
                void * t50 = gm_l0;
                uint32_t t51 = gm_l4;
                uint64_t t52 = gm_l8;
                gm_tb31k5l794t7p t53;
                GM_ST(uint32_t, (uint8_t *)&t53 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t53 + 0), t51);
                GM_ST(uint64_t, ((uint8_t *)&t53 + 8), t52);
                gm_t8bie9dvdanmj t54;
                memset(&t54, 0, sizeof t54);
                GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)19ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t54 + 8), t53);
                gm_b0_1 t55 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t50, &t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)4ULL));
            if (!t57) {
                goto gm_lb4;
            }
            uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
            gm_l9 = t58;
            uint32_t t59 = GM_LD(uint32_t, ((((uint8_t *)&gm_l1) + 8) + 4));
            gm_l10 = t59;
            uint64_t t60 = GM_LD(uint64_t, ((((uint8_t *)&gm_l1) + 8) + 8));
            gm_l11 = t60;
            {
                void * t61 = gm_l0;
                uint32_t t62 = gm_l4;
                uint32_t t63 = gm_l9;
                uint32_t t64 = gm_l10;
                void * t65 = gm_l0;
                void * t66 = gm_l0;
                void * t67 = GM_LD(void *, ((uint8_t *)t66));
                void * t68 = GM_LD(void *, (((uint8_t *)t67) + 8));
                void * t69 = (void *)(((uint8_t *)t68) + 8);
                gm_t88rcucg1b7uk t70 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tl874t2atnlh3 t71 = gm_l2;
                void * t72 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t65, t70, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t08gccnt508jo t73;
                GM_ST(uint32_t, (uint8_t *)&t73 + 12, 0);
                GM_ST(uint32_t, ((uint8_t *)&t73 + 0), t62);
                GM_ST(uint32_t, ((uint8_t *)&t73 + 4), t63);
                GM_ST(uint32_t, ((uint8_t *)&t73 + 8), t64);
                GM_ST(void *, ((uint8_t *)&t73 + 16), t72);
                gm_t8bie9dvdanmj t74;
                GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t74 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t74 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t74 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)49ULL));
                GM_ST(gm_t08gccnt508jo, ((uint8_t *)&t74 + 8), t73);
                gm_b0_1 t75 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t61, &t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint64_t t76 = gm_l11;
            uint8_t t77 = (!(t76 == ((uint64_t)0ULL)));
            if (t77) {
                void * t78 = gm_l0;
                uint32_t t79 = gm_l4;
                uint64_t t80 = gm_l11;
                gm_tb31k5l794t7p t81;
                GM_ST(uint32_t, (uint8_t *)&t81 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t81 + 0), t79);
                GM_ST(uint64_t, ((uint8_t *)&t81 + 8), t80);
                gm_t8bie9dvdanmj t82;
                memset(&t82, 0, sizeof t82);
                GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)19ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t82 + 8), t81);
                gm_b0_1 t83 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t78, &t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 183, 5);
    }
gm_lb1:;
    uint32_t t84 = gm_l4;
    F.ret = t84;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_get_puerdfi(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint64_t a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_lc_get_puerdfi F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* at */
    uint64_t gm_l3; /* size */
    gm_tl874t2atnlh3 gm_l4; /* span */
    uint32_t gm_l5; /* n */
    void * gm_l8; /* node */
    uint32_t gm_l9; /* x */
    uint32_t gm_l10; /* a */
    uint32_t gm_l11; /* a */
    uint32_t gm_l12; /* d */
    uint32_t gm_l13; /* levels */
    uint32_t gm_l14; /* l */
    uint64_t gm_l15; /* rel */
    uint32_t gm_l16; /* levels */
    uint32_t gm_l17; /* l */
    uint64_t gm_l18; /* rel */
    uint32_t gm_l19; /* d */
    uint32_t gm_l20; /* b */
    uint64_t gm_l21; /* off */
    uint32_t gm_l22; /* b */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint32_t gm_l25; /* x */
    GM_STACK_CHECK(&F, 1356u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    gm_l4 = a4;
    uint64_t t15 = gm_l3;
    uint8_t t16 = ((t15 == ((uint64_t)0ULL)));
    if (t16) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t17 = gm_l3;
    if (!((uint64_t)(t17) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 287, 10);
    uint32_t t18 = (uint32_t)t17;
    gm_l5 = t18;
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_go2qg0b((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t19;
    }
    {
        void * t20 = gm_l0;
        gm_tl874t2atnlh3 t21 = gm_l4;
        void * t22 = (void *)((uint8_t *)&F.l6);
        gm_tlg23kb3oj23s t23 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l2));
        gm_f_lc_place_ahqjl0p((void *)&F.l7, (void *)NULL, cx, NULL, t20, &t23, t21, t22, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t24 = gm_l0;
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, ((uint8_t *)t25));
    void * t27 = GM_LD(void *, (((uint8_t *)t26) + 8));
    void * t28 = (void *)(((uint8_t *)t27) + 8);
    gm_t88rcucg1b7uk t29 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t30 = gm_l4;
    void * t31 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t24, t29, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t31;
    {
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)0ULL));
            if (!t33) {
                goto gm_lb2;
            }
            uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)&F.l7) + 8));
            gm_l9 = t34;
            void * t35 = gm_l0;
            uint32_t t36 = gm_l1;
            uint32_t t37 = gm_l5;
            uint32_t t38 = gm_l9;
            gm_tl874t2atnlh3 t39;
            GM_ST(uint32_t, ((uint8_t *)&t39 + 0), t36);
            GM_ST(uint32_t, ((uint8_t *)&t39 + 4), t37);
            GM_ST(uint32_t, ((uint8_t *)&t39 + 8), t38);
            gm_t8bie9dvdanmj t40;
            memset(&t40, 0, sizeof t40);
            GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)62ULL));
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t40 + 8), t39);
            gm_b0_1 t41 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t35, &t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)1ULL));
            if (!t43) {
                goto gm_lb3;
            }
            uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)&F.l7) + 8));
            gm_l10 = t44;
            void * t45 = gm_l0;
            uint32_t t46 = gm_l1;
            uint32_t t47 = gm_l10;
            uint32_t t48 = gm_l5;
            gm_tl874t2atnlh3 t49;
            GM_ST(uint32_t, ((uint8_t *)&t49 + 0), t46);
            GM_ST(uint32_t, ((uint8_t *)&t49 + 4), t47);
            GM_ST(uint32_t, ((uint8_t *)&t49 + 8), t48);
            gm_t8bie9dvdanmj t50;
            memset(&t50, 0, sizeof t50);
            GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)60ULL));
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t50 + 8), t49);
            gm_b0_1 t51 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t45, &t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)2ULL));
            if (!t53) {
                goto gm_lb4;
            }
            uint32_t t54 = GM_LD(uint32_t, (((uint8_t *)&F.l7) + 8));
            gm_l11 = t54;
            uint32_t t55 = GM_LD(uint32_t, ((((uint8_t *)&F.l7) + 8) + 4));
            gm_l12 = t55;
            void * t56 = gm_l0;
            uint32_t t57 = gm_l1;
            uint32_t t58 = gm_l11;
            uint32_t t59 = gm_l12;
            uint32_t t60 = gm_l5;
            gm_thpdbp3q7rdrc t61;
            GM_ST(uint32_t, ((uint8_t *)&t61 + 0), t57);
            GM_ST(uint32_t, ((uint8_t *)&t61 + 4), t58);
            GM_ST(uint32_t, ((uint8_t *)&t61 + 8), t59);
            GM_ST(uint32_t, ((uint8_t *)&t61 + 12), t60);
            gm_t8bie9dvdanmj t62;
            memset(&t62, 0, sizeof t62);
            GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)45ULL));
            GM_ST(gm_thpdbp3q7rdrc, ((uint8_t *)&t62 + 8), t61);
            gm_b0_1 t63 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t56, &t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)4ULL));
            if (!t65) {
                goto gm_lb5;
            }
            uint32_t t66 = GM_LD(uint32_t, (((uint8_t *)&F.l7) + 8));
            gm_l13 = t66;
            uint32_t t67 = GM_LD(uint32_t, ((((uint8_t *)&F.l7) + 8) + 4));
            gm_l14 = t67;
            uint64_t t68 = GM_LD(uint64_t, ((((uint8_t *)&F.l7) + 8) + 8));
            gm_l15 = t68;
            {
                void * t69 = gm_l0;
                uint32_t t70 = gm_l1;
                uint32_t t71 = gm_l13;
                uint32_t t72 = gm_l14;
                uint64_t t73 = gm_l15;
                if (!((uint64_t)(t73) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 295, 70);
                uint32_t t74 = (uint32_t)t73;
                uint32_t t75 = gm_l5;
                void * t76 = gm_l8;
                gm_tn3qmqcq7vsk9 t77;
                GM_ST(uint32_t, ((uint8_t *)&t77 + 0), t70);
                GM_ST(uint32_t, ((uint8_t *)&t77 + 4), t71);
                GM_ST(uint32_t, ((uint8_t *)&t77 + 8), t72);
                GM_ST(uint32_t, ((uint8_t *)&t77 + 12), t74);
                GM_ST(uint32_t, ((uint8_t *)&t77 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t77 + 20), t75);
                GM_ST(void *, ((uint8_t *)&t77 + 24), t76);
                gm_t8bie9dvdanmj t78;
                GM_ST(uint8_t, (uint8_t *)&t78 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t78 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t78 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t78 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t78 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)47ULL));
                GM_ST(gm_tn3qmqcq7vsk9, ((uint8_t *)&t78 + 8), t77);
                gm_b0_1 t79 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t69, &t78);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)5ULL));
            if (!t81) {
                goto gm_lb6;
            }
            uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)&F.l7) + 8));
            gm_l16 = t82;
            uint32_t t83 = GM_LD(uint32_t, ((((uint8_t *)&F.l7) + 8) + 4));
            gm_l17 = t83;
            uint64_t t84 = GM_LD(uint64_t, ((((uint8_t *)&F.l7) + 8) + 8));
            gm_l18 = t84;
            uint32_t t85 = GM_LD(uint32_t, ((((uint8_t *)&F.l7) + 8) + 16));
            gm_l19 = t85;
            {
                void * t86 = gm_l0;
                uint32_t t87 = gm_l1;
                uint32_t t88 = gm_l16;
                uint32_t t89 = gm_l17;
                uint64_t t90 = gm_l18;
                if (!((uint64_t)(t90) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 296, 74);
                uint32_t t91 = (uint32_t)t90;
                uint32_t t92 = gm_l19;
                uint32_t t93 = gm_l5;
                void * t94 = gm_l8;
                gm_tn3qmqcq7vsk9 t95;
                GM_ST(uint32_t, ((uint8_t *)&t95 + 0), t87);
                GM_ST(uint32_t, ((uint8_t *)&t95 + 4), t88);
                GM_ST(uint32_t, ((uint8_t *)&t95 + 8), t89);
                GM_ST(uint32_t, ((uint8_t *)&t95 + 12), t91);
                GM_ST(uint32_t, ((uint8_t *)&t95 + 16), t92);
                GM_ST(uint32_t, ((uint8_t *)&t95 + 20), t93);
                GM_ST(void *, ((uint8_t *)&t95 + 24), t94);
                gm_t8bie9dvdanmj t96;
                GM_ST(uint8_t, (uint8_t *)&t96 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t96 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t96 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t96 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)47ULL));
                GM_ST(gm_tn3qmqcq7vsk9, ((uint8_t *)&t96 + 8), t95);
                gm_b0_1 t97 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t86, &t96);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
            uint8_t t99 = (uint8_t)(t98 == ((uint8_t)6ULL));
            if (!t99) {
                goto gm_lb7;
            }
            uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)&F.l7) + 8));
            gm_l20 = t100;
            uint64_t t101 = GM_LD(uint64_t, ((((uint8_t *)&F.l7) + 8) + 8));
            gm_l21 = t101;
            {
                void * t102 = gm_l0;
                uint32_t t103 = gm_l1;
                uint32_t t104 = gm_l20;
                uint64_t t105 = gm_l21;
                if (!((uint64_t)(t105) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 297, 50);
                uint32_t t106 = (uint32_t)t105;
                uint32_t t107 = gm_l5;
                uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 32));
                if (!((uint64_t)(t108) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 297, 66);
                uint32_t t109 = (uint32_t)t108;
                void * t110 = gm_l8;
                gm_t04llc5uen0qo t111;
                GM_ST(uint32_t, (uint8_t *)&t111 + 20, 0);
                GM_ST(uint32_t, ((uint8_t *)&t111 + 0), t103);
                GM_ST(uint32_t, ((uint8_t *)&t111 + 4), t104);
                GM_ST(uint32_t, ((uint8_t *)&t111 + 8), t106);
                GM_ST(uint32_t, ((uint8_t *)&t111 + 12), t107);
                GM_ST(uint32_t, ((uint8_t *)&t111 + 16), t109);
                GM_ST(void *, ((uint8_t *)&t111 + 24), t110);
                gm_t8bie9dvdanmj t112;
                GM_ST(uint8_t, (uint8_t *)&t112 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t112 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t112 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t112 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)37ULL));
                GM_ST(gm_t04llc5uen0qo, ((uint8_t *)&t112 + 8), t111);
                gm_b0_1 t113 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t102, &t112);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)3ULL));
            if (!t115) {
                goto gm_lb8;
            }
            {
                void * t116 = gm_l0;
                gm_tl874t2atnlh3 t117 = gm_l4;
                void * t118 = (void *)((uint8_t *)&F.l6);
                uint32_t t119 = gm_f_lc_base_chrgrrl((void *)NULL, cx, NULL, t116, &(*(gm_t42ngc1q1mv6n *)((uint8_t *)&F.l7)), t117, t118);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t119;
            }
            {
                void * t120 = gm_l0;
                uint32_t t121 = gm_l1;
                uint32_t t122 = gm_l22;
                uint32_t t123 = gm_l5;
                uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 32));
                if (!((uint64_t)(t124) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 300, 44);
                uint32_t t125 = (uint32_t)t124;
                void * t126 = gm_l8;
                gm_t04llc5uen0qo t127;
                GM_ST(uint32_t, (uint8_t *)&t127 + 20, 0);
                GM_ST(uint32_t, ((uint8_t *)&t127 + 0), t121);
                GM_ST(uint32_t, ((uint8_t *)&t127 + 4), t122);
                GM_ST(uint32_t, ((uint8_t *)&t127 + 8), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t127 + 12), t123);
                GM_ST(uint32_t, ((uint8_t *)&t127 + 16), t125);
                GM_ST(void *, ((uint8_t *)&t127 + 24), t126);
                gm_t8bie9dvdanmj t128;
                GM_ST(uint8_t, (uint8_t *)&t128 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t128 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t128 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t128 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t128 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)37ULL));
                GM_ST(gm_t04llc5uen0qo, ((uint8_t *)&t128 + 8), t127);
                gm_b0_1 t129 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t120, &t128);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 291, 5);
    }
gm_lb1:;
    gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    gm_l23 = t130;
    gm_l24 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t131 = gm_l24;
            uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
            uint8_t t133 = (t131 < t132);
            if (!t133) {
                goto gm_lb9;
            }
            {
                void * t134 = GM_LD(void *, ((uint8_t *)&gm_l23));
                uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                uint64_t t136 = gm_l24;
                {
                    {
                        uint32_t t137 = GM_LD(uint32_t, (((uint8_t *)t134) + (uintptr_t)t136 * 4));
                        gm_l25 = t137;
                        void * t138 = gm_l0;
                        uint32_t t139 = gm_l25;
                        gm_b0_1 t140 = gm_f_lc_give_380a4h8((void *)NULL, cx, NULL, t138, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 303, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t141 = gm_l24;
            uint64_t t142 = (uint64_t)((uint64_t)t141 + (uint64_t)((uint64_t)1ULL));
            gm_l24 = t142;
        }
    }
gm_lb9:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_lc_index_reg_9ddg10q(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2) {
    struct gm_fr_lc_index_reg_9ddg10q F;
    void * gm_l0; /* c */
    void * gm_l2; /* scratch */
    gm_t9rfq1ocel0om gm_l3; /* a */
    uint32_t gm_l4; /* r */
    GM_STACK_CHECK(&F, 234u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    uint32_t gm_l5;
    {
        void * t2 = gm_l0;
        uint8_t t3 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t2, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (t3) {
            void * t4 = gm_l0;
            uint32_t t5 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t4, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)a1)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t5;
            goto gm_fret;
        }
    }
    {
        void * t6 = gm_l0;
        gm_t9rfq1ocel0om t7 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t6, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t7;
    }
    void * t8 = gm_l0;
    uint32_t t9 = gm_f_lc_alloc_82anfem((void *)NULL, cx, NULL, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t9;
    void * t10 = gm_l2;
    uint32_t t11 = gm_l4;
    gm_b0_1 t12 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t13 = gm_l0;
        uint32_t t14 = gm_l4;
        gm_t9rfq1ocel0om t15 = gm_l3;
        uint32_t t16 = gm_f_arg_at_q821du9(t15);
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t18) + 17));
        if (t19) {
            gm_l5 = ((uint32_t)0ULL);
        } else {
            gm_l5 = ((uint32_t)8ULL);
        }
        uint32_t t20 = gm_l5;
        uint32_t r21; bool o22 = __builtin_add_overflow(t16, t20, &r21);
        if (o22) gm_trap("integer overflow in `+`", gm_srcib2fud1eu3hn, 163, 25);
        uint32_t t23 = r21;
        gm_tl874t2atnlh3 t24;
        GM_ST(uint32_t, ((uint8_t *)&t24 + 0), t14);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 4), t23);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 8), ((uint32_t)8ULL));
        gm_t8bie9dvdanmj t25;
        memset(&t25, 0, sizeof t25);
        GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)61ULL));
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t25 + 8), t24);
        gm_b0_1 t26 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t13, &t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t27 = gm_l4;
    F.ret = t27;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_load_at_dvvec6c(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint64_t a3, uint64_t a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_lc_load_at_dvvec6c F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* r */
    uint64_t gm_l3; /* off */
    uint64_t gm_l4; /* size */
    gm_t88rcucg1b7uk gm_l5; /* t */
    gm_tl874t2atnlh3 gm_l6; /* span */
    uint64_t gm_l9; /* align */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint32_t gm_l12; /* x */
    GM_STACK_CHECK(&F, 426u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t7;
    }
    {
        void * t8 = gm_l0;
        gm_tl874t2atnlh3 t9 = gm_l6;
        void * t10 = (void *)((uint8_t *)&F.l7);
        gm_tlg23kb3oj23s t11 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l2));
        gm_f_lc_place_ahqjl0p((void *)&F.l8, (void *)NULL, cx, NULL, t8, &t11, t9, t10, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t12 = gm_l3;
    uint8_t t13 = ((t12 == ((uint64_t)0ULL)));
    if (t13) {
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 32));
        uint64_t t15 = gm_l4;
        uint64_t t16 = (t14 < t15 ? t14 : t15);
        gm_l9 = t16;
    } else {
        gm_l9 = ((uint64_t)1ULL);
    }
    {
        void * t17 = gm_l0;
        uint32_t t18 = gm_l1;
        uint64_t t19 = gm_l3;
        gm_t42ngc1q1mv6n t20;
        gm_f_add_off_cgsio6u((void *)&t20, &(*(gm_t42ngc1q1mv6n *)((uint8_t *)&F.l8)), t19);
        uint64_t t21 = gm_l4;
        if (!((uint64_t)(t21) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 239, 41);
        uint32_t t22 = (uint32_t)t21;
        uint64_t t23 = gm_l9;
        uint64_t t24 = (t23 > ((uint64_t)1ULL) ? t23 : ((uint64_t)1ULL));
        if (!((uint64_t)(t24) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 239, 55);
        uint32_t t25 = (uint32_t)t24;
        gm_t88rcucg1b7uk t26 = gm_l5;
        gm_tl874t2atnlh3 t27 = gm_l6;
        gm_b0_1 t28 = gm_f_lc_read_njdl4kf((void *)NULL, cx, NULL, t17, t18, &t20, t22, t25, t26, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
    gm_l10 = t29;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l11;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t35 = gm_l11;
                {
                    {
                        uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)t33) + (uintptr_t)t35 * 4));
                        gm_l12 = t36;
                        void * t37 = gm_l0;
                        uint32_t t38 = gm_l12;
                        gm_b0_1 t39 = gm_f_lc_give_380a4h8((void *)NULL, cx, NULL, t37, t38);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 240, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l11;
            uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t41;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_load_ubk8r15(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_lc_load_ubk8r15 F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* r */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_t2uf8lr5ass3i gm_l5; /* s */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint32_t gm_l10; /* x */
    GM_STACK_CHECK(&F, 662u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tbf135esvv9ja gm_l11;
    {
        {
            {
                void * t9 = gm_l0;
                gm_t88rcucg1b7uk t10 = gm_l3;
                gm_tlg23kb3oj23s t11 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l2));
                gm_f_lc_step_5ts5lj2((void *)&gm_l11, (void *)NULL, cx, NULL, t9, &t11, t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l11))[24] != 0);
            if (!t12) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l11), 24);
            }
            {
                void * t13 = gm_l0;
                uint32_t t14 = gm_l1;
                uint32_t t15 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
                uint32_t t16 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 16));
                uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 20));
                void * t20 = gm_l0;
                gm_t88rcucg1b7uk t21 = gm_l3;
                gm_tl874t2atnlh3 t22 = gm_l4;
                void * t23 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t20, t21, t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tdi0t3ilv4peg t24;
                GM_ST(uint32_t, (uint8_t *)&t24 + 12, 0);
                GM_ST(uint32_t, ((uint8_t *)&t24 + 0), t14);
                GM_ST(uint32_t, ((uint8_t *)&t24 + 4), t15);
                GM_ST(uint32_t, ((uint8_t *)&t24 + 8), t16);
                GM_ST(uint64_t, ((uint8_t *)&t24 + 16), t17);
                GM_ST(uint32_t, ((uint8_t *)&t24 + 24), t18);
                GM_ST(uint32_t, ((uint8_t *)&t24 + 28), t19);
                GM_ST(void *, ((uint8_t *)&t24 + 32), t23);
                gm_t8bie9dvdanmj t25;
                GM_ST(uint8_t, (uint8_t *)&t25 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t25 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t25 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t25 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)16ULL));
                GM_ST(gm_tdi0t3ilv4peg, ((uint8_t *)&t25 + 8), t24);
                gm_b0_1 t26 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t13, &t25);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t27;
        gm_f_list_go2qg0b((void *)&t27, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t27;
    }
    {
        void * t28 = gm_l0;
        gm_tl874t2atnlh3 t29 = gm_l4;
        void * t30 = (void *)((uint8_t *)&F.l6);
        gm_tlg23kb3oj23s t31 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l2));
        gm_f_lc_place_ahqjl0p((void *)&F.l7, (void *)NULL, cx, NULL, t28, &t31, t29, t30, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t32 = gm_l0;
        uint32_t t33 = gm_l1;
        void * t34 = gm_l0;
        void * t35 = GM_LD(void *, ((uint8_t *)t34));
        gm_t88rcucg1b7uk t36 = gm_l3;
        gm_t42ngc1q1mv6n t37 = GM_LD(gm_t42ngc1q1mv6n, ((uint8_t *)&F.l7));
        uint64_t t38 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t35, t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (!((uint64_t)(t38) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 230, 27);
        uint32_t t39 = (uint32_t)t38;
        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 32));
        if (!((uint64_t)(t40) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 230, 48);
        uint32_t t41 = (uint32_t)t40;
        gm_t88rcucg1b7uk t42 = gm_l3;
        gm_tl874t2atnlh3 t43 = gm_l4;
        gm_b0_1 t44 = gm_f_lc_read_njdl4kf((void *)NULL, cx, NULL, t32, t33, &t37, t39, t41, t42, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    gm_l8 = t45;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t46 = gm_l9;
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t48 = (t46 < t47);
            if (!t48) {
                goto gm_lb3;
            }
            {
                void * t49 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t51 = gm_l9;
                {
                    {
                        uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t49) + (uintptr_t)t51 * 4));
                        gm_l10 = t52;
                        void * t53 = gm_l0;
                        uint32_t t54 = gm_l10;
                        gm_b0_1 t55 = gm_f_lc_give_380a4h8((void *)NULL, cx, NULL, t53, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 231, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t56 = gm_l9;
            uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t57;
        }
    }
gm_lb3:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_lc_place_ahqjl0p(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2, void * a3, uint8_t a4) {
    struct gm_fr_lc_place_ahqjl0p F;
    void * gm_l0; /* c */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* scratch */
    uint8_t gm_l4; /* regs */
    void * gm_l5; /* m */
    gm_tkn42u7na3t81 gm_l6; /* ty */
    uint8_t gm_l7; /* packed */
    gm_t42ngc1q1mv6n gm_l8; /* where */
    uint32_t gm_l9; /* l */
    uint32_t gm_l10; /* r */
    uint32_t gm_l11; /* levels */
    uint32_t gm_l12; /* l */
    uint32_t gm_l13; /* outer */
    gm_b16_8 gm_l14; /* locals */
    void * gm_l15; /* oi */
    uint32_t gm_l16; /* t */
    uint64_t gm_l17; /* decl */
    uint32_t gm_l18; /* b */
    gm_tl874t2atnlh3 gm_l20; /* cspan */
    gm_t88rcucg1b7uk gm_l21; /* ct */
    uint32_t gm_l22; /* b */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint32_t gm_l26; /* index */
    uint64_t gm_l27; /* off */
    gm_t88rcucg1b7uk gm_l28; /* t */
    uint64_t gm_l29; /* off */
    gm_t88rcucg1b7uk gm_l30; /* pt */
    uint64_t gm_l32; /* size */
    uint64_t gm_l34; /* size */
    gm_t88rcucg1b7uk gm_l35; /* t */
    gm_t88rcucg1b7uk gm_l36; /* elem */
    uint64_t gm_l37; /* bits */
    uint32_t gm_l38; /* ri */
    uint32_t gm_l39; /* at */
    uint32_t gm_l40; /* d */
    uint32_t gm_l41; /* d */
    uint32_t gm_l42; /* d */
    uint32_t gm_l43; /* levels */
    uint32_t gm_l44; /* l */
    uint64_t gm_l45; /* rel */
    uint32_t gm_l46; /* d */
    uint32_t gm_l47; /* b */
    uint32_t gm_l48; /* b */
    uint64_t gm_l49; /* pb */
    gm_t88rcucg1b7uk gm_l50; /* t */
    uint64_t gm_l51; /* align */
    gm_t88rcucg1b7uk gm_l52; /* t */
    uint32_t gm_l53; /* at */
    gm_t88rcucg1b7uk gm_l54; /* t */
    GM_STACK_CHECK(&F, 3335u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t9805qtonbsag gm_l55;
    gm_t9805qtonbsag gm_l56;
    uint8_t gm_l57;
    gm_tlehlk3mrhb8h gm_l58;
    {
        void * t58 = gm_l0;
        void * t59 = GM_LD(void *, ((uint8_t *)t58));
        gm_l5 = t59;
        gm_tkn42u7na3t81 t60;
        memset(&t60, 0, sizeof t60);
        gm_l6 = t60;
        gm_l7 = ((uint8_t)0);
        GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&gm_l8 + 8), ((uint32_t)0ULL));
        {
            {
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)0ULL));
                    if (!t62) {
                        goto gm_lb2;
                    }
                    uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
                    gm_l9 = t63;
                    void * t64 = gm_l0;
                    void * t65 = GM_LD(void *, (((uint8_t *)t64) + 16));
                    void * t66 = GM_LD(void *, (((uint8_t *)t65) + 8));
                    uint64_t t67 = GM_LD(uint64_t, ((((uint8_t *)t65) + 8) + 8));
                    uint32_t t68 = gm_l9;
                    if ((uintptr_t)t68 >= (uintptr_t)(t67)) gm_trap_index((uintptr_t)t68, t67, gm_srcib2fud1eu3hn, 36, 18);
                    gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t66) + (uintptr_t)t68 * 32));
                    gm_tkn42u7na3t81 t70;
                    GM_ST(uint8_t, (uint8_t *)&t70 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t70 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t70), t69);
                    ((uint8_t *)&t70)[4] = 1;
                    gm_l6 = t70;
                    {
                        {
                            uint64_t t71 = GM_LD(uint64_t, ((((uint8_t *)a1) + 40) + 8));
                            uint8_t t72 = ((t71 == ((uint64_t)0ULL)));
                            if (!t72) {
                                goto gm_lb4;
                            }
                            uint8_t t73 = gm_l4;
                            if (!t73) {
                                goto gm_lb4;
                            }
                            {
                                {
                                    void * t74 = gm_l0;
                                    uint32_t t75 = gm_l9;
                                    gm_t9805qtonbsag t76 = gm_f_lc_local_reg_73rusr0(t74, t75);
                                    gm_l55 = t76;
                                    uint8_t t77 = (uint8_t)((((uint8_t *)&gm_l55))[4] != 0);
                                    if (!t77) {
                                        goto gm_lb6;
                                    }
                                    uint32_t t78 = GM_LD(uint32_t, ((uint8_t *)&gm_l55));
                                    gm_l10 = t78;
                                    {
                                        uint32_t t79 = gm_l10;
                                        gm_t42ngc1q1mv6n t80;
                                        GM_ST(uint8_t, (uint8_t *)&t80 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t80 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t80 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t80 + 12, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t80 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t80 + 24, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)0ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t80 + 8), t79);
                                        GM_ST(gm_t42ngc1q1mv6n, ((uint8_t *)&(*(gm_tqldqrr4q8ulh *)gm_out) + 0), t80);
                                        GM_ST(uint64_t, ((uint8_t *)&(*(gm_tqldqrr4q8ulh *)gm_out) + 32), ((uint64_t)8ULL));
                                        goto gm_fdone;
                                    }
                                }
gm_lb6:;
                            }
gm_lb5:;
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    void * t81 = gm_l0;
                    void * t82 = GM_LD(void *, (((uint8_t *)t81) + 8));
                    void * t83 = GM_LD(void *, (((uint8_t *)t82) + 112));
                    uint64_t t84 = GM_LD(uint64_t, ((((uint8_t *)t82) + 112) + 8));
                    uint32_t t85 = gm_l9;
                    if ((uintptr_t)t85 >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)t85, t84, gm_srcib2fud1eu3hn, 40, 16);
                    uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)t83) + (uintptr_t)t85 * 1));
                    if (t86) {
                        void * t87 = gm_l0;
                        uint32_t t88 = gm_l9;
                        gm_tb31k5l794t7p t89;
                        GM_ST(uint32_t, (uint8_t *)&t89 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t89 + 0), t88);
                        GM_ST(uint64_t, ((uint8_t *)&t89 + 8), ((uint64_t)0ULL));
                        gm_tl874t2atnlh3 t90 = gm_l2;
                        void * t91 = gm_l3;
                        gm_t42ngc1q1mv6n t92;
                        GM_ST(uint8_t, (uint8_t *)&t92 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t92 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t92 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t92 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t92 + 8), t89);
                        uint32_t t93 = gm_f_lc_base_chrgrrl((void *)NULL, cx, NULL, t87, &t92, t90, t91);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tb31k5l794t7p t94;
                        GM_ST(uint32_t, (uint8_t *)&t94 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t94 + 0), t93);
                        GM_ST(uint64_t, ((uint8_t *)&t94 + 8), ((uint64_t)0ULL));
                        GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)6ULL));
                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&gm_l8 + 8), t94);
                    } else {
                        void * t95 = gm_l0;
                        void * t96 = GM_LD(void *, (((uint8_t *)t95) + 8));
                        void * t97 = GM_LD(void *, (((uint8_t *)t96) + 64));
                        uint64_t t98 = GM_LD(uint64_t, ((((uint8_t *)t96) + 64) + 8));
                        uint32_t t99 = gm_l9;
                        if ((uintptr_t)t99 >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)t99, t98, gm_srcib2fud1eu3hn, 44, 29);
                        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)t97) + (uintptr_t)t99 * 8));
                        if (!((uint64_t)(t100) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 44, 29);
                        uint32_t t101 = (uint32_t)t100;
                        GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)1ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l8 + 8), t101);
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t103 = (uint8_t)(t102 == ((uint8_t)1ULL));
                    if (!t103) {
                        goto gm_lb7;
                    }
                    uint32_t t104 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
                    gm_l11 = t104;
                    uint32_t t105 = GM_LD(uint32_t, ((((uint8_t *)a1) + 8) + 4));
                    gm_l12 = t105;
                    uint32_t t106 = gm_l11;
                    uint32_t t107 = gm_l12;
                    gm_t4h1llua034m2 t108;
                    GM_ST(uint32_t, ((uint8_t *)&t108 + 0), t106);
                    GM_ST(uint32_t, ((uint8_t *)&t108 + 4), t107);
                    GM_ST(uint64_t, ((uint8_t *)&t108 + 8), ((uint64_t)0ULL));
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)4ULL));
                    GM_ST(gm_t4h1llua034m2, ((uint8_t *)&gm_l8 + 8), t108);
                    {
                        {
                            void * t109 = gm_l5;
                            void * t110 = GM_LD(void *, (((uint8_t *)t109) + 8));
                            void * t111 = gm_l0;
                            void * t112 = GM_LD(void *, (((uint8_t *)t111) + 16));
                            uint32_t t113 = GM_LD(uint32_t, ((uint8_t *)t112));
                            uint32_t t114 = gm_l11;
                            gm_t9805qtonbsag t115 = gm_f_ancestor_o28bfm6(t110, t113, t114);
                            gm_l56 = t115;
                            uint8_t t116 = (uint8_t)((((uint8_t *)&gm_l56))[4] != 0);
                            if (!t116) {
                                goto gm_lb9;
                            }
                            uint32_t t117 = GM_LD(uint32_t, ((uint8_t *)&gm_l56));
                            gm_l13 = t117;
                            void * t118 = gm_l5;
                            void * t119 = GM_LD(void *, (((uint8_t *)t118) + 8));
                            void * t120 = GM_LD(void *, (((uint8_t *)t119) + 496));
                            uint64_t t121 = GM_LD(uint64_t, ((((uint8_t *)t119) + 496) + 8));
                            uint32_t t122 = gm_l13;
                            if ((uintptr_t)t122 >= (uintptr_t)(t121)) gm_trap_index((uintptr_t)t122, t121, gm_srcib2fud1eu3hn, 50, 27);
                            gm_b16_8 t123 = GM_LD(gm_b16_8, ((((uint8_t *)t120) + (uintptr_t)t122 * 64) + 24));
                            gm_l14 = t123;
                            uint32_t t124 = gm_l12;
                            uint64_t t125 = (uint64_t)t124;
                            uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                            uint8_t t127 = (t125 < t126);
                            if (t127) {
                                void * t128 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                uint32_t t130 = gm_l12;
                                if ((uintptr_t)t130 >= (uintptr_t)(t129)) gm_trap_index((uintptr_t)t130, t129, gm_srcib2fud1eu3hn, 51, 49);
                                gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t128) + (uintptr_t)t130 * 40) + 16));
                                gm_tkn42u7na3t81 t132;
                                GM_ST(uint8_t, (uint8_t *)&t132 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t132 + 6, 0);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t132), t131);
                                ((uint8_t *)&t132)[4] = 1;
                                gm_l6 = t132;
                            }
                            uint32_t t133 = gm_l13;
                            uint64_t t134 = (uint64_t)t133;
                            uint64_t t135 = gm_f_us_cuv01fp(t134);
                            void * t136 = gm_l5;
                            uint64_t t137 = GM_LD(uint64_t, ((((uint8_t *)t136) + 608) + 8));
                            uint8_t t138 = (t135 < t137);
                            if (t138) {
                                {
                                    {
                                        void * t139 = gm_l5;
                                        void * t140 = GM_LD(void *, (((uint8_t *)t139) + 608));
                                        uint64_t t141 = GM_LD(uint64_t, ((((uint8_t *)t139) + 608) + 8));
                                        uint32_t t142 = gm_l13;
                                        uint64_t t143 = (uint64_t)t142;
                                        uint64_t t144 = gm_f_us_cuv01fp(t143);
                                        if ((uintptr_t)t144 >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)t144, t141, gm_srcib2fud1eu3hn, 54, 30);
                                        uint8_t t145 = (uint8_t)(GM_LD(void *, (((uint8_t *)t140) + (uintptr_t)t144 * 8)) != 0);
                                        if (!t145) {
                                            goto gm_lb11;
                                        }
                                        void * t146 = GM_LD(void *, (((uint8_t *)t140) + (uintptr_t)t144 * 8));
                                        gm_l15 = t146;
                                        {
                                            {
                                                uint32_t t147 = gm_l12;
                                                uint64_t t148 = (uint64_t)t147;
                                                void * t149 = gm_l15;
                                                uint64_t t150 = GM_LD(uint64_t, ((((uint8_t *)t149) + 112) + 8));
                                                uint8_t t151 = (t148 < t150);
                                                if (!t151) {
                                                    goto gm_lb13;
                                                }
                                                void * t152 = gm_l15;
                                                void * t153 = GM_LD(void *, (((uint8_t *)t152) + 112));
                                                uint64_t t154 = GM_LD(uint64_t, ((((uint8_t *)t152) + 112) + 8));
                                                uint32_t t155 = gm_l12;
                                                if ((uintptr_t)t155 >= (uintptr_t)(t154)) gm_trap_index((uintptr_t)t155, t154, gm_srcib2fud1eu3hn, 55, 60);
                                                uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)t153) + (uintptr_t)t155 * 1));
                                                if (!t156) {
                                                    goto gm_lb13;
                                                }
                                                {
                                                    void * t157 = gm_l0;
                                                    gm_tl874t2atnlh3 t158 = gm_l2;
                                                    void * t159 = gm_l3;
                                                    uint32_t t160 = gm_f_lc_base_chrgrrl((void *)NULL, cx, NULL, t157, &(*(gm_t42ngc1q1mv6n *)((uint8_t *)&gm_l8)), t158, t159);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tb31k5l794t7p t161;
                                                    GM_ST(uint32_t, (uint8_t *)&t161 + 4, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&t161 + 0), t160);
                                                    GM_ST(uint64_t, ((uint8_t *)&t161 + 8), ((uint64_t)0ULL));
                                                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)6ULL));
                                                    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&gm_l8 + 8), t161);
                                                }
                                                goto gm_lb12;
                                            }
gm_lb13:;
                                        }
gm_lb12:;
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                }
gm_lb10:;
                            }
                            goto gm_lb8;
                        }
gm_lb9:;
                    }
gm_lb8:;
                    goto gm_lb1;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t163 = (uint8_t)(t162 == ((uint8_t)4ULL));
                    if (!t163) {
                        goto gm_lb14;
                    }
                    uint32_t t164 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
                    gm_l16 = t164;
                    void * t165 = gm_l0;
                    void * t166 = GM_LD(void *, (((uint8_t *)t165) + 64));
                    uint64_t t167 = GM_LD(uint64_t, ((((uint8_t *)t165) + 64) + 8));
                    uint32_t t168 = gm_l16;
                    if ((uintptr_t)t168 >= (uintptr_t)(t167)) gm_trap_index((uintptr_t)t168, t167, gm_srcib2fud1eu3hn, 61, 26);
                    uint32_t t169 = GM_LD(uint32_t, (((uint8_t *)t166) + (uintptr_t)t168 * 4));
                    gm_tb31k5l794t7p t170;
                    GM_ST(uint32_t, (uint8_t *)&t170 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t170 + 0), t169);
                    GM_ST(uint64_t, ((uint8_t *)&t170 + 8), ((uint64_t)0ULL));
                    GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)6ULL));
                    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&gm_l8 + 8), t170);
                    void * t171 = gm_l5;
                    void * t172 = GM_LD(void *, (((uint8_t *)t171) + 8));
                    void * t173 = gm_l0;
                    void * t174 = GM_LD(void *, (((uint8_t *)t173) + 16));
                    void * t175 = GM_LD(void *, (((uint8_t *)t174) + 24));
                    uint64_t t176 = GM_LD(uint64_t, ((((uint8_t *)t174) + 24) + 8));
                    uint32_t t177 = gm_l16;
                    if ((uintptr_t)t177 >= (uintptr_t)(t176)) gm_trap_index((uintptr_t)t177, t176, gm_srcib2fud1eu3hn, 62, 35);
                    gm_t88rcucg1b7uk t178 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t175) + (uintptr_t)t177 * 4));
                    gm_tkn42u7na3t81 t179 = gm_f_pointee_5ui0dk7(t172, GM_CONV(gm_csguankko4lmhd, t178));
                    gm_l6 = t179;
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t181 = (uint8_t)(t180 == ((uint8_t)2ULL));
                    if (!t181) {
                        goto gm_lb15;
                    }
                    uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
                    gm_l17 = t182;
                    void * t183 = gm_l0;
                    uint32_t t184 = gm_f_lc_alloc_82anfem((void *)NULL, cx, NULL, t183);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t184;
                    void * t185 = gm_l3;
                    uint32_t t186 = gm_l18;
                    gm_b0_1 t187 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t185, t186);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t188 = gm_l0;
                        uint32_t t189 = gm_l18;
                        uint64_t t190 = gm_l17;
                        void * t191 = gm_l0;
                        void * t192 = gm_l5;
                        void * t193 = GM_LD(void *, (((uint8_t *)t192) + 8));
                        void * t194 = (void *)(((uint8_t *)t193) + 8);
                        gm_t88rcucg1b7uk t195 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t194);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t196 = gm_l2;
                        void * t197 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t191, t195, t196);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t5r2drn9pjqkt t198;
                        GM_ST(uint32_t, (uint8_t *)&t198 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t198 + 0), t189);
                        GM_ST(uint64_t, ((uint8_t *)&t198 + 8), t190);
                        GM_ST(void *, ((uint8_t *)&t198 + 16), t197);
                        gm_t8bie9dvdanmj t199;
                        GM_ST(uint8_t, (uint8_t *)&t199 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t199 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t199 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t199 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t199 + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&t199 + 48, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t199 + 0), ((uint8_t)51ULL));
                        GM_ST(gm_t5r2drn9pjqkt, ((uint8_t *)&t199 + 8), t198);
                        gm_b0_1 t200 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t188, &t199);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t201 = gm_l18;
                        gm_tb31k5l794t7p t202;
                        GM_ST(uint32_t, (uint8_t *)&t202 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t202 + 0), t201);
                        GM_ST(uint64_t, ((uint8_t *)&t202 + 8), ((uint64_t)0ULL));
                        GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)6ULL));
                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&gm_l8 + 8), t202);
                    }
                    {
                        gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                        gm_tu78tssgij60g t204 = GM_LD(gm_tu78tssgij60g, ((uint8_t *)a1));
                        gm_tlg23kb3oj23s t205;
                        GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t205 + 0), t204);
                        GM_ST(gm_b16_8, ((uint8_t *)&t205 + 40), t203);
                        F.l19 = t205;
                    }
                    void * t206 = gm_l5;
                    void * t207 = GM_LD(void *, (((uint8_t *)t206) + 8));
                    void * t208 = gm_l0;
                    void * t209 = GM_LD(void *, (((uint8_t *)t208) + 16));
                    void * t210 = (void *)((uint8_t *)&F.l19);
                    gm_tkn42u7na3t81 t211 = gm_f_place_type_5jm3hnm((void *)NULL, cx, NULL, t207, t209, t210);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l6 = t211;
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t213 = (uint8_t)(t212 == ((uint8_t)3ULL));
                    if (!t213) {
                        goto gm_lb16;
                    }
                    gm_tl874t2atnlh3 t214 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)a1) + 8) + 16));
                    gm_l20 = t214;
                    gm_t88rcucg1b7uk t215 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)a1) + 8) + 28));
                    gm_l21 = t215;
                    void * t216 = gm_l0;
                    uint32_t t217 = gm_f_lc_alloc_82anfem((void *)NULL, cx, NULL, t216);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t217;
                    void * t218 = gm_l3;
                    uint32_t t219 = gm_l22;
                    gm_b0_1 t220 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t218, t219);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t221 = gm_l0;
                        uint32_t t222 = gm_l22;
                        gm_tl874t2atnlh3 t223 = gm_l20;
                        void * t224 = gm_l0;
                        gm_t88rcucg1b7uk t225 = gm_l21;
                        gm_tl874t2atnlh3 t226 = gm_l2;
                        void * t227 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t224, t225, t226);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6f9getr6gcpr t228;
                        GM_ST(uint32_t, ((uint8_t *)&t228 + 0), t222);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t228 + 4), t223);
                        GM_ST(void *, ((uint8_t *)&t228 + 16), t227);
                        gm_t8bie9dvdanmj t229;
                        GM_ST(uint8_t, (uint8_t *)&t229 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t229 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t229 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t229 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t229 + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&t229 + 48, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t229 + 0), ((uint8_t)52ULL));
                        GM_ST(gm_t6f9getr6gcpr, ((uint8_t *)&t229 + 8), t228);
                        gm_b0_1 t230 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t221, &t229);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t231 = gm_l22;
                        gm_tb31k5l794t7p t232;
                        GM_ST(uint32_t, (uint8_t *)&t232 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t232 + 0), t231);
                        GM_ST(uint64_t, ((uint8_t *)&t232 + 8), ((uint64_t)0ULL));
                        GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)6ULL));
                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&gm_l8 + 8), t232);
                    }
                    gm_t88rcucg1b7uk t233 = gm_l21;
                    gm_tkn42u7na3t81 t234;
                    GM_ST(uint8_t, (uint8_t *)&t234 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t234 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t234), t233);
                    ((uint8_t *)&t234)[4] = 1;
                    gm_l6 = t234;
                    goto gm_lb1;
                }
gm_lb16:;
                gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 34, 5);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t235 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 40));
        gm_l23 = t235;
        gm_l24 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t236 = gm_l24;
                    uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                    uint8_t t238 = (t236 < t237);
                    if (!t238) {
                        goto gm_lb17;
                    }
                    {
                        {
                            void * t239 = GM_LD(void *, ((uint8_t *)&gm_l23));
                            uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                            uint64_t t241 = gm_l24;
                            {
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l25), (((uint8_t *)t239) + (uintptr_t)t241 * 80), 80);
                                            {
                                                {
                                                    {
                                                        uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)&F.l25) + 0));
                                                        uint8_t t243 = (uint8_t)(t242 == ((uint8_t)0ULL));
                                                        if (!t243) {
                                                            goto gm_lb23;
                                                        }
                                                        uint32_t t244 = GM_LD(uint32_t, (((uint8_t *)&F.l25) + 16));
                                                        gm_l26 = t244;
                                                        uint64_t t245 = GM_LD(uint64_t, ((((uint8_t *)&F.l25) + 16) + 8));
                                                        gm_l27 = t245;
                                                        {
                                                            {
                                                                uint8_t t246 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
                                                                if (!t246) {
                                                                    goto gm_lb25;
                                                                }
                                                                gm_t88rcucg1b7uk t247 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l6));
                                                                gm_l28 = t247;
                                                                void * t248 = gm_l5;
                                                                gm_t88rcucg1b7uk t249 = gm_l28;
                                                                uint8_t t250 = gm_f_is_packed_8fhislp(t248, GM_CONV(gm_csguankko4lmhd, t249));
                                                                if (t250) {
                                                                    gm_l7 = ((uint8_t)1);
                                                                }
                                                                void * t251 = gm_l5;
                                                                void * t252 = GM_LD(void *, (((uint8_t *)t251) + 8));
                                                                gm_t88rcucg1b7uk t253 = gm_l28;
                                                                uint32_t t254 = gm_l26;
                                                                gm_tkn42u7na3t81 t255 = gm_f_field_type_ph14klv((void *)NULL, cx, NULL, t252, t253, t254);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_l6 = t255;
                                                                goto gm_lb24;
                                                            }
gm_lb25:;
                                                        }
gm_lb24:;
                                                        {
                                                            uint64_t t256 = gm_l27;
                                                            gm_t42ngc1q1mv6n t257 = GM_LD(gm_t42ngc1q1mv6n, ((uint8_t *)&gm_l8));
                                                            gm_f_add_off_cgsio6u((void *)&gm_l8, &t257, t256);
                                                        }
                                                        goto gm_lb22;
                                                    }
gm_lb23:;
                                                    {
                                                        uint8_t t258 = GM_LD(uint8_t, (((uint8_t *)&F.l25) + 0));
                                                        uint8_t t259 = (uint8_t)(t258 == ((uint8_t)4ULL));
                                                        if (!t259) {
                                                            goto gm_lb26;
                                                        }
                                                        uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 16));
                                                        gm_l29 = t260;
                                                        gm_t88rcucg1b7uk t261 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l25) + 16) + 8));
                                                        gm_l30 = t261;
                                                        gm_t88rcucg1b7uk t262 = gm_l30;
                                                        gm_tkn42u7na3t81 t263;
                                                        GM_ST(uint8_t, (uint8_t *)&t263 + 5, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t263 + 6, 0);
                                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t263), t262);
                                                        ((uint8_t *)&t263)[4] = 1;
                                                        gm_l6 = t263;
                                                        {
                                                            uint64_t t264 = gm_l29;
                                                            gm_t42ngc1q1mv6n t265 = GM_LD(gm_t42ngc1q1mv6n, ((uint8_t *)&gm_l8));
                                                            gm_f_add_off_cgsio6u((void *)&gm_l8, &t265, t264);
                                                        }
                                                        goto gm_lb22;
                                                    }
gm_lb26:;
                                                    {
                                                        {
                                                            {
                                                                uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)&F.l25) + 0));
                                                                uint8_t t267 = (uint8_t)(t266 == ((uint8_t)1ULL));
                                                                if (!t267) {
                                                                    goto gm_lb29;
                                                                }
                                                                memmove(((uint8_t *)&F.l31), (((uint8_t *)&F.l25) + 16), 48);
                                                                uint64_t t268 = GM_LD(uint64_t, ((((uint8_t *)&F.l25) + 16) + 48));
                                                                gm_l32 = t268;
                                                                goto gm_lb28;
                                                            }
gm_lb29:;
                                                            {
                                                                uint8_t t269 = GM_LD(uint8_t, (((uint8_t *)&F.l25) + 0));
                                                                uint8_t t270 = (uint8_t)(t269 == ((uint8_t)2ULL));
                                                                if (!t270) {
                                                                    goto gm_lb30;
                                                                }
                                                                memmove(((uint8_t *)&F.l31), (((uint8_t *)&F.l25) + 16), 48);
                                                                uint64_t t271 = GM_LD(uint64_t, ((((uint8_t *)&F.l25) + 16) + 48));
                                                                gm_l32 = t271;
                                                                goto gm_lb28;
                                                            }
gm_lb30:;
                                                            goto gm_lb27;
                                                        }
gm_lb28:;
                                                        {
                                                            {
                                                                uint8_t t272 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
                                                                if (!t272) {
                                                                    goto gm_lb32;
                                                                }
                                                                gm_t88rcucg1b7uk t273 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l6));
                                                                gm_l35 = t273;
                                                                {
                                                                    {
                                                                        uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)&F.l25) + 0));
                                                                        uint8_t t275 = (uint8_t)(t274 == ((uint8_t)1ULL));
                                                                        if (!t275) {
                                                                            goto gm_lb34;
                                                                        }
                                                                        gm_l57 = ((uint8_t)1);
                                                                        goto gm_lb33;
                                                                    }
gm_lb34:;
                                                                    {
                                                                        gm_l57 = ((uint8_t)0);
                                                                        goto gm_lb33;
                                                                    }
gm_lb35:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 95, 24);
                                                                }
gm_lb33:;
                                                                uint8_t t276 = gm_l57;
                                                                if (t276) {
                                                                    {
                                                                        {
                                                                            void * t277 = gm_l5;
                                                                            gm_t88rcucg1b7uk t278 = gm_l35;
                                                                            gm_f_kind_htv6093((void *)&gm_l58, t277, GM_CONV(gm_csguankko4lmhd, t278));
                                                                            uint8_t t279 = GM_LD(uint8_t, (((uint8_t *)&gm_l58) + 0));
                                                                            uint8_t t280 = (uint8_t)(t279 == ((uint8_t)11ULL));
                                                                            if (!t280) {
                                                                                goto gm_lb37;
                                                                            }
                                                                            gm_t88rcucg1b7uk t281 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l58) + 8) + 8));
                                                                            gm_l36 = t281;
                                                                            gm_t88rcucg1b7uk t282 = gm_l36;
                                                                            gm_tkn42u7na3t81 t283;
                                                                            GM_ST(uint8_t, (uint8_t *)&t283 + 5, 0);
                                                                            GM_ST(uint16_t, (uint8_t *)&t283 + 6, 0);
                                                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t283), t282);
                                                                            ((uint8_t *)&t283)[4] = 1;
                                                                            gm_l6 = t283;
                                                                            goto gm_lb36;
                                                                        }
gm_lb37:;
                                                                        gm_tkn42u7na3t81 t284;
                                                                        memset(&t284, 0, sizeof t284);
                                                                        gm_l6 = t284;
                                                                    }
gm_lb36:;
                                                                }
                                                                goto gm_lb31;
                                                            }
gm_lb32:;
                                                        }
gm_lb31:;
                                                        {
                                                            {
                                                                uint8_t t285 = GM_LD(uint8_t, (((uint8_t *)&F.l31) + 0));
                                                                uint8_t t286 = (uint8_t)(t285 == ((uint8_t)1ULL));
                                                                if (!t286) {
                                                                    goto gm_lb39;
                                                                }
                                                                uint64_t t287 = GM_LD(uint64_t, ((((uint8_t *)&F.l31) + 16) + 8));
                                                                gm_l37 = t287;
                                                                {
                                                                    uint64_t t288 = gm_l37;
                                                                    uint64_t t289 = gm_l32;
                                                                    uint64_t t290 = (uint64_t)((uint64_t)t288 * (uint64_t)t289);
                                                                    gm_t42ngc1q1mv6n t291 = GM_LD(gm_t42ngc1q1mv6n, ((uint8_t *)&gm_l8));
                                                                    gm_f_add_off_cgsio6u((void *)&gm_l8, &t291, t290);
                                                                }
                                                                goto gm_lb38;
                                                            }
gm_lb39:;
                                                            void * t292 = gm_l0;
                                                            void * t293 = gm_l3;
                                                            uint32_t t294 = gm_f_lc_index_reg_9ddg10q((void *)NULL, cx, NULL, t292, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l31)), t293);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_l38 = t294;
                                                            {
                                                                {
                                                                    uint8_t t295 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                                                    uint8_t t296 = (uint8_t)(t295 == ((uint8_t)1ULL));
                                                                    if (!t296) {
                                                                        goto gm_lb41;
                                                                    }
                                                                    uint32_t t297 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
                                                                    gm_l39 = t297;
                                                                    void * t298 = gm_l0;
                                                                    uint32_t t299 = gm_f_lc_alloc_82anfem((void *)NULL, cx, NULL, t298);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l40 = t299;
                                                                    void * t300 = gm_l3;
                                                                    uint32_t t301 = gm_l40;
                                                                    gm_b0_1 t302 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t300, t301);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    {
                                                                        void * t303 = gm_l0;
                                                                        uint32_t t304 = gm_l40;
                                                                        gm_tb31k5l794t7p t305;
                                                                        GM_ST(uint32_t, (uint8_t *)&t305 + 4, 0);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t305 + 0), t304);
                                                                        GM_ST(uint64_t, ((uint8_t *)&t305 + 8), ((uint64_t)0ULL));
                                                                        gm_t8bie9dvdanmj t306;
                                                                        memset(&t306, 0, sizeof t306);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t306 + 0), ((uint8_t)0ULL));
                                                                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t306 + 8), t305);
                                                                        gm_b0_1 t307 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t303, &t306);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    {
                                                                        void * t308 = gm_l0;
                                                                        uint32_t t309 = gm_l40;
                                                                        uint32_t t310 = gm_l38;
                                                                        uint64_t t311 = gm_l32;
                                                                        gm_t4h1llua034m2 t312;
                                                                        GM_ST(uint32_t, ((uint8_t *)&t312 + 0), t309);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t312 + 4), t310);
                                                                        GM_ST(uint64_t, ((uint8_t *)&t312 + 8), t311);
                                                                        gm_t8bie9dvdanmj t313;
                                                                        memset(&t313, 0, sizeof t313);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t313 + 0), ((uint8_t)18ULL));
                                                                        GM_ST(gm_t4h1llua034m2, ((uint8_t *)&t313 + 8), t312);
                                                                        gm_b0_1 t314 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t308, &t313);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    {
                                                                        uint32_t t315 = gm_l39;
                                                                        uint32_t t316 = gm_l40;
                                                                        gm_tcc1rq4n1avb2 t317;
                                                                        GM_ST(uint32_t, ((uint8_t *)&t317 + 0), t315);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t317 + 4), t316);
                                                                        GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                                                                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 16, 0);
                                                                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                                                                        GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)2ULL));
                                                                        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&gm_l8 + 8), t317);
                                                                    }
                                                                    goto gm_lb40;
                                                                }
gm_lb41:;
                                                                {
                                                                    {
                                                                        {
                                                                            uint8_t t318 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                                                            uint8_t t319 = (uint8_t)(t318 == ((uint8_t)2ULL));
                                                                            if (!t319) {
                                                                                goto gm_lb44;
                                                                            }
                                                                            uint32_t t320 = GM_LD(uint32_t, ((((uint8_t *)&gm_l8) + 8) + 4));
                                                                            gm_l41 = t320;
                                                                            goto gm_lb43;
                                                                        }
gm_lb44:;
                                                                        {
                                                                            uint8_t t321 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                                                            uint8_t t322 = (uint8_t)(t321 == ((uint8_t)5ULL));
                                                                            if (!t322) {
                                                                                goto gm_lb45;
                                                                            }
                                                                            uint32_t t323 = GM_LD(uint32_t, ((((uint8_t *)&gm_l8) + 8) + 16));
                                                                            gm_l41 = t323;
                                                                            goto gm_lb43;
                                                                        }
gm_lb45:;
                                                                        goto gm_lb42;
                                                                    }
gm_lb43:;
                                                                    void * t324 = gm_l0;
                                                                    uint32_t t325 = gm_l41;
                                                                    uint32_t t326 = gm_l38;
                                                                    uint64_t t327 = gm_l32;
                                                                    gm_t4h1llua034m2 t328;
                                                                    GM_ST(uint32_t, ((uint8_t *)&t328 + 0), t325);
                                                                    GM_ST(uint32_t, ((uint8_t *)&t328 + 4), t326);
                                                                    GM_ST(uint64_t, ((uint8_t *)&t328 + 8), t327);
                                                                    gm_t8bie9dvdanmj t329;
                                                                    memset(&t329, 0, sizeof t329);
                                                                    GM_ST(uint8_t, ((uint8_t *)&t329 + 0), ((uint8_t)18ULL));
                                                                    GM_ST(gm_t4h1llua034m2, ((uint8_t *)&t329 + 8), t328);
                                                                    gm_b0_1 t330 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t324, &t329);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    goto gm_lb40;
                                                                }
gm_lb42:;
                                                                {
                                                                    uint8_t t331 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                                                    uint8_t t332 = (uint8_t)(t331 == ((uint8_t)4ULL));
                                                                    if (!t332) {
                                                                        goto gm_lb46;
                                                                    }
                                                                    uint32_t t333 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
                                                                    gm_l43 = t333;
                                                                    uint32_t t334 = GM_LD(uint32_t, ((((uint8_t *)&gm_l8) + 8) + 4));
                                                                    gm_l44 = t334;
                                                                    uint64_t t335 = GM_LD(uint64_t, ((((uint8_t *)&gm_l8) + 8) + 8));
                                                                    gm_l45 = t335;
                                                                    void * t336 = gm_l0;
                                                                    uint32_t t337 = gm_f_lc_alloc_82anfem((void *)NULL, cx, NULL, t336);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l46 = t337;
                                                                    void * t338 = gm_l3;
                                                                    uint32_t t339 = gm_l46;
                                                                    gm_b0_1 t340 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t338, t339);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    {
                                                                        void * t341 = gm_l0;
                                                                        uint32_t t342 = gm_l46;
                                                                        gm_tb31k5l794t7p t343;
                                                                        GM_ST(uint32_t, (uint8_t *)&t343 + 4, 0);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t343 + 0), t342);
                                                                        GM_ST(uint64_t, ((uint8_t *)&t343 + 8), ((uint64_t)0ULL));
                                                                        gm_t8bie9dvdanmj t344;
                                                                        memset(&t344, 0, sizeof t344);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t344 + 0), ((uint8_t)0ULL));
                                                                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t344 + 8), t343);
                                                                        gm_b0_1 t345 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t341, &t344);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    {
                                                                        void * t346 = gm_l0;
                                                                        uint32_t t347 = gm_l46;
                                                                        uint32_t t348 = gm_l38;
                                                                        uint64_t t349 = gm_l32;
                                                                        gm_t4h1llua034m2 t350;
                                                                        GM_ST(uint32_t, ((uint8_t *)&t350 + 0), t347);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t350 + 4), t348);
                                                                        GM_ST(uint64_t, ((uint8_t *)&t350 + 8), t349);
                                                                        gm_t8bie9dvdanmj t351;
                                                                        memset(&t351, 0, sizeof t351);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t351 + 0), ((uint8_t)18ULL));
                                                                        GM_ST(gm_t4h1llua034m2, ((uint8_t *)&t351 + 8), t350);
                                                                        gm_b0_1 t352 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t346, &t351);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    {
                                                                        uint32_t t353 = gm_l43;
                                                                        uint32_t t354 = gm_l44;
                                                                        uint64_t t355 = gm_l45;
                                                                        uint32_t t356 = gm_l46;
                                                                        gm_tjqgc9rpvqnkt t357;
                                                                        GM_ST(uint32_t, (uint8_t *)&t357 + 20, 0);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t357 + 0), t353);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t357 + 4), t354);
                                                                        GM_ST(uint64_t, ((uint8_t *)&t357 + 8), t355);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t357 + 16), t356);
                                                                        GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                                                                        GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)5ULL));
                                                                        GM_ST(gm_tjqgc9rpvqnkt, ((uint8_t *)&gm_l8 + 8), t357);
                                                                    }
                                                                    goto gm_lb40;
                                                                }
gm_lb46:;
                                                                {
                                                                    {
                                                                        void * t358 = gm_l0;
                                                                        gm_tl874t2atnlh3 t359 = gm_l2;
                                                                        void * t360 = gm_l3;
                                                                        uint32_t t361 = gm_f_lc_base_chrgrrl((void *)NULL, cx, NULL, t358, &(*(gm_t42ngc1q1mv6n *)((uint8_t *)&gm_l8)), t359, t360);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l47 = t361;
                                                                    }
                                                                    {
                                                                        void * t362 = gm_l0;
                                                                        uint32_t t363 = gm_l47;
                                                                        uint32_t t364 = gm_l38;
                                                                        uint64_t t365 = gm_l32;
                                                                        gm_t4h1llua034m2 t366;
                                                                        GM_ST(uint32_t, ((uint8_t *)&t366 + 0), t363);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t366 + 4), t364);
                                                                        GM_ST(uint64_t, ((uint8_t *)&t366 + 8), t365);
                                                                        gm_t8bie9dvdanmj t367;
                                                                        memset(&t367, 0, sizeof t367);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t367 + 0), ((uint8_t)18ULL));
                                                                        GM_ST(gm_t4h1llua034m2, ((uint8_t *)&t367 + 8), t366);
                                                                        gm_b0_1 t368 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t362, &t367);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    {
                                                                        uint32_t t369 = gm_l47;
                                                                        gm_tb31k5l794t7p t370;
                                                                        GM_ST(uint32_t, (uint8_t *)&t370 + 4, 0);
                                                                        GM_ST(uint32_t, ((uint8_t *)&t370 + 0), t369);
                                                                        GM_ST(uint64_t, ((uint8_t *)&t370 + 8), ((uint64_t)0ULL));
                                                                        GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                                                                        GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                                                                        GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)6ULL));
                                                                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&gm_l8 + 8), t370);
                                                                    }
                                                                    goto gm_lb40;
                                                                }
gm_lb47:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 103, 21);
                                                            }
gm_lb40:;
                                                        }
gm_lb38:;
                                                        goto gm_lb22;
                                                    }
gm_lb27:;
                                                }
                                                {
                                                    {
                                                        uint8_t t371 = GM_LD(uint8_t, (((uint8_t *)&F.l25) + 0));
                                                        uint8_t t372 = (uint8_t)(t371 == ((uint8_t)3ULL));
                                                        if (!t372) {
                                                            goto gm_lb48;
                                                        }
                                                        void * t373 = gm_l0;
                                                        uint32_t t374 = gm_f_lc_alloc_82anfem((void *)NULL, cx, NULL, t373);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l48 = t374;
                                                        void * t375 = gm_l3;
                                                        uint32_t t376 = gm_l48;
                                                        gm_b0_1 t377 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t375, t376);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t378 = gm_l5;
                                                        uint64_t t379 = GM_LD(uint64_t, (((uint8_t *)t378) + 104));
                                                        gm_l49 = t379;
                                                        {
                                                            void * t380 = gm_l0;
                                                            uint32_t t381 = gm_l48;
                                                            uint64_t t382 = gm_l49;
                                                            gm_t42ngc1q1mv6n t383 = GM_LD(gm_t42ngc1q1mv6n, ((uint8_t *)&gm_l8));
                                                            if (!((uint64_t)(t382) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 133, 37);
                                                            uint32_t t384 = (uint32_t)t382;
                                                            uint64_t t385 = gm_l49;
                                                            if (!((uint64_t)(t385) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 133, 49);
                                                            uint32_t t386 = (uint32_t)t385;
                                                            void * t387 = gm_l5;
                                                            void * t388 = GM_LD(void *, (((uint8_t *)t387) + 8));
                                                            void * t389 = (void *)(((uint8_t *)t388) + 8);
                                                            gm_t88rcucg1b7uk t390 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t389);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_tl874t2atnlh3 t391 = gm_l2;
                                                            gm_b0_1 t392 = gm_f_lc_read_njdl4kf((void *)NULL, cx, NULL, t380, t381, &t383, t384, t386, t390, t391);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            uint32_t t393 = gm_l48;
                                                            gm_tb31k5l794t7p t394;
                                                            GM_ST(uint32_t, (uint8_t *)&t394 + 4, 0);
                                                            GM_ST(uint32_t, ((uint8_t *)&t394 + 0), t393);
                                                            GM_ST(uint64_t, ((uint8_t *)&t394 + 8), ((uint64_t)0ULL));
                                                            GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)6ULL));
                                                            GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&gm_l8 + 8), t394);
                                                        }
                                                        {
                                                            {
                                                                uint8_t t395 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
                                                                if (!t395) {
                                                                    goto gm_lb50;
                                                                }
                                                                gm_t88rcucg1b7uk t396 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l6));
                                                                gm_l50 = t396;
                                                                void * t397 = gm_l5;
                                                                void * t398 = GM_LD(void *, (((uint8_t *)t397) + 8));
                                                                gm_t88rcucg1b7uk t399 = gm_l50;
                                                                gm_tkn42u7na3t81 t400 = gm_f_pointee_5ui0dk7(t398, GM_CONV(gm_csguankko4lmhd, t399));
                                                                gm_l6 = t400;
                                                                goto gm_lb49;
                                                            }
gm_lb50:;
                                                        }
gm_lb49:;
                                                        gm_l7 = ((uint8_t)0);
                                                        goto gm_lb22;
                                                    }
gm_lb48:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 81, 9);
                                                }
                                            }
gm_lb22:;
                                        }
                                        {
                                            goto gm_lb20;
                                        }
                                    }
gm_lb21:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 80, 5);
                                }
                            }
gm_lb20:;
                        }
                    }
gm_lb19:;
                }
                {
                    uint64_t t401 = gm_l24;
                    uint64_t t402 = (uint64_t)((uint64_t)t401 + (uint64_t)((uint64_t)1ULL));
                    gm_l24 = t402;
                }
            }
        }
gm_lb17:;
    }
    {
        gm_l51 = ((uint64_t)1ULL);
        uint8_t t403 = gm_l7;
        uint8_t t404 = (uint8_t)!t403;
        if (t404) {
            {
                {
                    uint8_t t405 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
                    if (!t405) {
                        goto gm_lb52;
                    }
                    gm_t88rcucg1b7uk t406 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l6));
                    gm_l52 = t406;
                    void * t407 = gm_l5;
                    gm_t88rcucg1b7uk t408 = gm_l52;
                    uint64_t t409 = gm_f_align_15fjgq1((void *)NULL, cx, NULL, t407, t408);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t410 = (t409 > ((uint64_t)1ULL) ? t409 : ((uint64_t)1ULL));
                    gm_l51 = t410;
                    goto gm_lb51;
                }
gm_lb52:;
            }
gm_lb51:;
        }
        uint8_t t411 = gm_l4;
        if (t411) {
            {
                {
                    uint8_t t412 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t413 = (uint8_t)(t412 == ((uint8_t)1ULL));
                    if (!t413) {
                        goto gm_lb54;
                    }
                    uint32_t t414 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
                    gm_l53 = t414;
                    uint32_t t415 = gm_l53;
                    if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcib2fud1eu3hn, 146, 32);
                    uint32_t t416 = (uint32_t)(t415 % ((uint32_t)8ULL));
                    uint8_t t417 = ((t416 == ((uint32_t)0ULL)));
                    if (!t417) {
                        goto gm_lb54;
                    }
                    void * t418 = gm_l5;
                    uint8_t t419 = GM_LD(uint8_t, (((uint8_t *)t418) + 18));
                    if (!t419) {
                        goto gm_lb54;
                    }
                    {
                        {
                            uint8_t t420 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
                            if (!t420) {
                                goto gm_lb56;
                            }
                            gm_t88rcucg1b7uk t421 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l6));
                            gm_l54 = t421;
                            void * t422 = gm_l5;
                            gm_t88rcucg1b7uk t423 = gm_l54;
                            uint64_t t424 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t422, t423);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t425 = ((t424 == ((uint64_t)8ULL)));
                            if (t425) {
                                uint32_t t426 = gm_l53;
                                if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcib2fud1eu3hn, 148, 57);
                                uint32_t t427 = (uint32_t)(t426 / ((uint32_t)8ULL));
                                uint64_t t428 = gm_l51;
                                gm_t42ngc1q1mv6n t429;
                                GM_ST(uint8_t, (uint8_t *)&t429 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t429 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t429 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t429 + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&t429 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&t429 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t429 + 0), ((uint8_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t429 + 8), t427);
                                GM_ST(gm_t42ngc1q1mv6n, ((uint8_t *)&(*(gm_tqldqrr4q8ulh *)gm_out) + 0), t429);
                                GM_ST(uint64_t, ((uint8_t *)&(*(gm_tqldqrr4q8ulh *)gm_out) + 32), t428);
                                goto gm_fdone;
                            }
                            goto gm_lb55;
                        }
gm_lb56:;
                    }
gm_lb55:;
                    goto gm_lb53;
                }
gm_lb54:;
            }
gm_lb53:;
        }
        uint64_t t430 = gm_l51;
        gm_t42ngc1q1mv6n t431 = GM_LD(gm_t42ngc1q1mv6n, ((uint8_t *)&gm_l8));
        GM_ST(gm_t42ngc1q1mv6n, ((uint8_t *)&(*(gm_tqldqrr4q8ulh *)gm_out) + 0), t431);
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_tqldqrr4q8ulh *)gm_out) + 32), t430);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_put_6s63lt6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2, uint64_t a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_lc_put_6s63lt6 F;
    void * gm_l0; /* c */
    uint32_t gm_l2; /* src */
    uint64_t gm_l3; /* size */
    gm_tl874t2atnlh3 gm_l4; /* span */
    uint32_t gm_l5; /* n */
    void * gm_l8; /* node */
    uint32_t gm_l9; /* x */
    uint32_t gm_l10; /* a */
    uint32_t gm_l11; /* a */
    uint32_t gm_l12; /* d */
    uint32_t gm_l13; /* levels */
    uint32_t gm_l14; /* l */
    uint64_t gm_l15; /* rel */
    uint32_t gm_l16; /* levels */
    uint32_t gm_l17; /* l */
    uint64_t gm_l18; /* rel */
    uint32_t gm_l19; /* d */
    uint32_t gm_l20; /* b */
    uint64_t gm_l21; /* off */
    uint32_t gm_l22; /* b */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint32_t gm_l25; /* x */
    GM_STACK_CHECK(&F, 1356u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint64_t t15 = gm_l3;
    uint8_t t16 = ((t15 == ((uint64_t)0ULL)));
    if (t16) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t17 = gm_l3;
    if (!((uint64_t)(t17) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 309, 10);
    uint32_t t18 = (uint32_t)t17;
    gm_l5 = t18;
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_go2qg0b((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t19;
    }
    {
        void * t20 = gm_l0;
        gm_tl874t2atnlh3 t21 = gm_l4;
        void * t22 = (void *)((uint8_t *)&F.l6);
        gm_tlg23kb3oj23s t23 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)a1));
        gm_f_lc_place_ahqjl0p((void *)&F.l7, (void *)NULL, cx, NULL, t20, &t23, t21, t22, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t24 = gm_l0;
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, ((uint8_t *)t25));
    void * t27 = GM_LD(void *, (((uint8_t *)t26) + 8));
    void * t28 = (void *)(((uint8_t *)t27) + 8);
    gm_t88rcucg1b7uk t29 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t30 = gm_l4;
    void * t31 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t24, t29, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t31;
    {
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)0ULL));
            if (!t33) {
                goto gm_lb2;
            }
            uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)&F.l7) + 8));
            gm_l9 = t34;
            void * t35 = gm_l0;
            uint32_t t36 = gm_l9;
            uint32_t t37 = gm_l2;
            uint32_t t38 = gm_l5;
            gm_tl874t2atnlh3 t39;
            GM_ST(uint32_t, ((uint8_t *)&t39 + 0), t36);
            GM_ST(uint32_t, ((uint8_t *)&t39 + 4), t37);
            GM_ST(uint32_t, ((uint8_t *)&t39 + 8), t38);
            gm_t8bie9dvdanmj t40;
            memset(&t40, 0, sizeof t40);
            GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)61ULL));
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t40 + 8), t39);
            gm_b0_1 t41 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t35, &t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)1ULL));
            if (!t43) {
                goto gm_lb3;
            }
            uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)&F.l7) + 8));
            gm_l10 = t44;
            void * t45 = gm_l0;
            uint32_t t46 = gm_l10;
            uint32_t t47 = gm_l2;
            uint32_t t48 = gm_l5;
            gm_tl874t2atnlh3 t49;
            GM_ST(uint32_t, ((uint8_t *)&t49 + 0), t46);
            GM_ST(uint32_t, ((uint8_t *)&t49 + 4), t47);
            GM_ST(uint32_t, ((uint8_t *)&t49 + 8), t48);
            gm_t8bie9dvdanmj t50;
            memset(&t50, 0, sizeof t50);
            GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)60ULL));
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t50 + 8), t49);
            gm_b0_1 t51 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t45, &t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)2ULL));
            if (!t53) {
                goto gm_lb4;
            }
            uint32_t t54 = GM_LD(uint32_t, (((uint8_t *)&F.l7) + 8));
            gm_l11 = t54;
            uint32_t t55 = GM_LD(uint32_t, ((((uint8_t *)&F.l7) + 8) + 4));
            gm_l12 = t55;
            void * t56 = gm_l0;
            uint32_t t57 = gm_l11;
            uint32_t t58 = gm_l12;
            uint32_t t59 = gm_l2;
            uint32_t t60 = gm_l5;
            gm_thpdbp3q7rdrc t61;
            GM_ST(uint32_t, ((uint8_t *)&t61 + 0), t57);
            GM_ST(uint32_t, ((uint8_t *)&t61 + 4), t58);
            GM_ST(uint32_t, ((uint8_t *)&t61 + 8), t59);
            GM_ST(uint32_t, ((uint8_t *)&t61 + 12), t60);
            gm_t8bie9dvdanmj t62;
            memset(&t62, 0, sizeof t62);
            GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)46ULL));
            GM_ST(gm_thpdbp3q7rdrc, ((uint8_t *)&t62 + 8), t61);
            gm_b0_1 t63 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t56, &t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)4ULL));
            if (!t65) {
                goto gm_lb5;
            }
            uint32_t t66 = GM_LD(uint32_t, (((uint8_t *)&F.l7) + 8));
            gm_l13 = t66;
            uint32_t t67 = GM_LD(uint32_t, ((((uint8_t *)&F.l7) + 8) + 4));
            gm_l14 = t67;
            uint64_t t68 = GM_LD(uint64_t, ((((uint8_t *)&F.l7) + 8) + 8));
            gm_l15 = t68;
            {
                void * t69 = gm_l0;
                uint32_t t70 = gm_l13;
                uint32_t t71 = gm_l14;
                uint64_t t72 = gm_l15;
                if (!((uint64_t)(t72) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 317, 66);
                uint32_t t73 = (uint32_t)t72;
                uint32_t t74 = gm_l5;
                uint32_t t75 = gm_l2;
                void * t76 = gm_l8;
                gm_tn3qmqcq7vsk9 t77;
                GM_ST(uint32_t, ((uint8_t *)&t77 + 0), t70);
                GM_ST(uint32_t, ((uint8_t *)&t77 + 4), t71);
                GM_ST(uint32_t, ((uint8_t *)&t77 + 8), t73);
                GM_ST(uint32_t, ((uint8_t *)&t77 + 12), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t77 + 16), t74);
                GM_ST(uint32_t, ((uint8_t *)&t77 + 20), t75);
                GM_ST(void *, ((uint8_t *)&t77 + 24), t76);
                gm_t8bie9dvdanmj t78;
                GM_ST(uint8_t, (uint8_t *)&t78 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t78 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t78 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t78 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t78 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)48ULL));
                GM_ST(gm_tn3qmqcq7vsk9, ((uint8_t *)&t78 + 8), t77);
                gm_b0_1 t79 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t69, &t78);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)5ULL));
            if (!t81) {
                goto gm_lb6;
            }
            uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)&F.l7) + 8));
            gm_l16 = t82;
            uint32_t t83 = GM_LD(uint32_t, ((((uint8_t *)&F.l7) + 8) + 4));
            gm_l17 = t83;
            uint64_t t84 = GM_LD(uint64_t, ((((uint8_t *)&F.l7) + 8) + 8));
            gm_l18 = t84;
            uint32_t t85 = GM_LD(uint32_t, ((((uint8_t *)&F.l7) + 8) + 16));
            gm_l19 = t85;
            {
                void * t86 = gm_l0;
                uint32_t t87 = gm_l16;
                uint32_t t88 = gm_l17;
                uint64_t t89 = gm_l18;
                if (!((uint64_t)(t89) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 318, 70);
                uint32_t t90 = (uint32_t)t89;
                uint32_t t91 = gm_l19;
                uint32_t t92 = gm_l5;
                uint32_t t93 = gm_l2;
                void * t94 = gm_l8;
                gm_tn3qmqcq7vsk9 t95;
                GM_ST(uint32_t, ((uint8_t *)&t95 + 0), t87);
                GM_ST(uint32_t, ((uint8_t *)&t95 + 4), t88);
                GM_ST(uint32_t, ((uint8_t *)&t95 + 8), t90);
                GM_ST(uint32_t, ((uint8_t *)&t95 + 12), t91);
                GM_ST(uint32_t, ((uint8_t *)&t95 + 16), t92);
                GM_ST(uint32_t, ((uint8_t *)&t95 + 20), t93);
                GM_ST(void *, ((uint8_t *)&t95 + 24), t94);
                gm_t8bie9dvdanmj t96;
                GM_ST(uint8_t, (uint8_t *)&t96 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t96 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t96 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t96 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)48ULL));
                GM_ST(gm_tn3qmqcq7vsk9, ((uint8_t *)&t96 + 8), t95);
                gm_b0_1 t97 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t86, &t96);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
            uint8_t t99 = (uint8_t)(t98 == ((uint8_t)6ULL));
            if (!t99) {
                goto gm_lb7;
            }
            uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)&F.l7) + 8));
            gm_l20 = t100;
            uint64_t t101 = GM_LD(uint64_t, ((((uint8_t *)&F.l7) + 8) + 8));
            gm_l21 = t101;
            {
                void * t102 = gm_l0;
                uint32_t t103 = gm_l20;
                uint64_t t104 = gm_l21;
                if (!((uint64_t)(t104) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 319, 46);
                uint32_t t105 = (uint32_t)t104;
                uint32_t t106 = gm_l2;
                uint32_t t107 = gm_l5;
                uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 32));
                if (!((uint64_t)(t108) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 319, 67);
                uint32_t t109 = (uint32_t)t108;
                void * t110 = gm_l8;
                gm_t04llc5uen0qo t111;
                GM_ST(uint32_t, (uint8_t *)&t111 + 20, 0);
                GM_ST(uint32_t, ((uint8_t *)&t111 + 0), t103);
                GM_ST(uint32_t, ((uint8_t *)&t111 + 4), t105);
                GM_ST(uint32_t, ((uint8_t *)&t111 + 8), t106);
                GM_ST(uint32_t, ((uint8_t *)&t111 + 12), t107);
                GM_ST(uint32_t, ((uint8_t *)&t111 + 16), t109);
                GM_ST(void *, ((uint8_t *)&t111 + 24), t110);
                gm_t8bie9dvdanmj t112;
                GM_ST(uint8_t, (uint8_t *)&t112 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t112 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t112 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t112 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)38ULL));
                GM_ST(gm_t04llc5uen0qo, ((uint8_t *)&t112 + 8), t111);
                gm_b0_1 t113 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t102, &t112);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)3ULL));
            if (!t115) {
                goto gm_lb8;
            }
            {
                void * t116 = gm_l0;
                gm_tl874t2atnlh3 t117 = gm_l4;
                void * t118 = (void *)((uint8_t *)&F.l6);
                uint32_t t119 = gm_f_lc_base_chrgrrl((void *)NULL, cx, NULL, t116, &(*(gm_t42ngc1q1mv6n *)((uint8_t *)&F.l7)), t117, t118);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t119;
            }
            {
                void * t120 = gm_l0;
                uint32_t t121 = gm_l22;
                uint32_t t122 = gm_l2;
                uint32_t t123 = gm_l5;
                uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 32));
                if (!((uint64_t)(t124) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 322, 45);
                uint32_t t125 = (uint32_t)t124;
                void * t126 = gm_l8;
                gm_t04llc5uen0qo t127;
                GM_ST(uint32_t, (uint8_t *)&t127 + 20, 0);
                GM_ST(uint32_t, ((uint8_t *)&t127 + 0), t121);
                GM_ST(uint32_t, ((uint8_t *)&t127 + 4), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t127 + 8), t122);
                GM_ST(uint32_t, ((uint8_t *)&t127 + 12), t123);
                GM_ST(uint32_t, ((uint8_t *)&t127 + 16), t125);
                GM_ST(void *, ((uint8_t *)&t127 + 24), t126);
                gm_t8bie9dvdanmj t128;
                GM_ST(uint8_t, (uint8_t *)&t128 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t128 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t128 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t128 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t128 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)38ULL));
                GM_ST(gm_t04llc5uen0qo, ((uint8_t *)&t128 + 8), t127);
                gm_b0_1 t129 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t120, &t128);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 313, 5);
    }
gm_lb1:;
    gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    gm_l23 = t130;
    gm_l24 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t131 = gm_l24;
            uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
            uint8_t t133 = (t131 < t132);
            if (!t133) {
                goto gm_lb9;
            }
            {
                void * t134 = GM_LD(void *, ((uint8_t *)&gm_l23));
                uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                uint64_t t136 = gm_l24;
                {
                    {
                        uint32_t t137 = GM_LD(uint32_t, (((uint8_t *)t134) + (uintptr_t)t136 * 4));
                        gm_l25 = t137;
                        void * t138 = gm_l0;
                        uint32_t t139 = gm_l25;
                        gm_b0_1 t140 = gm_f_lc_give_380a4h8((void *)NULL, cx, NULL, t138, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 325, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t141 = gm_l24;
            uint64_t t142 = (uint64_t)((uint64_t)t141 + (uint64_t)((uint64_t)1ULL));
            gm_l24 = t142;
        }
    }
gm_lb9:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_read_njdl4kf(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint32_t a3, uint32_t a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_lc_read_njdl4kf F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* r */
    gm_t42ngc1q1mv6n gm_l2; /* w */
    uint32_t gm_l3; /* size */
    uint32_t gm_l4; /* align */
    gm_t88rcucg1b7uk gm_l5; /* t */
    gm_tl874t2atnlh3 gm_l6; /* span */
    uint32_t gm_l7; /* x */
    uint32_t gm_l8; /* at */
    uint32_t gm_l9; /* at */
    uint32_t gm_l10; /* d */
    uint32_t gm_l11; /* l */
    uint64_t gm_l12; /* off */
    uint32_t gm_l13; /* levels */
    uint32_t gm_l14; /* l */
    uint64_t gm_l15; /* rel */
    uint32_t gm_l16; /* levels */
    uint32_t gm_l17; /* l */
    uint64_t gm_l18; /* rel */
    uint32_t gm_l19; /* d */
    uint32_t gm_l20; /* at */
    uint32_t gm_l21; /* b */
    uint64_t gm_l22; /* off */
    GM_STACK_CHECK(&F, 1456u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_l7 = t12;
            uint32_t t13 = gm_l7;
            uint32_t t14 = gm_l1;
            uint8_t t15 = (!(t13 == t14));
            if (t15) {
                void * t16 = gm_l0;
                uint32_t t17 = gm_l1;
                uint32_t t18 = gm_l7;
                gm_tcc1rq4n1avb2 t19;
                GM_ST(uint32_t, ((uint8_t *)&t19 + 0), t17);
                GM_ST(uint32_t, ((uint8_t *)&t19 + 4), t18);
                gm_t8bie9dvdanmj t20;
                memset(&t20, 0, sizeof t20);
                GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)67ULL));
                GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t20 + 8), t19);
                gm_b0_1 t21 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t16, &t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)1ULL));
            if (!t23) {
                goto gm_lb3;
            }
            uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_l8 = t24;
            void * t25 = gm_l0;
            uint32_t t26 = gm_l1;
            uint32_t t27 = gm_l8;
            uint32_t t28 = gm_l3;
            gm_tl874t2atnlh3 t29;
            GM_ST(uint32_t, ((uint8_t *)&t29 + 0), t26);
            GM_ST(uint32_t, ((uint8_t *)&t29 + 4), t27);
            GM_ST(uint32_t, ((uint8_t *)&t29 + 8), t28);
            gm_t8bie9dvdanmj t30;
            memset(&t30, 0, sizeof t30);
            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)3ULL));
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t30 + 8), t29);
            gm_b0_1 t31 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t25, &t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)2ULL));
            if (!t33) {
                goto gm_lb4;
            }
            uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_l9 = t34;
            uint32_t t35 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 8) + 4));
            gm_l10 = t35;
            void * t36 = gm_l0;
            uint32_t t37 = gm_l1;
            uint32_t t38 = gm_l9;
            uint32_t t39 = gm_l10;
            uint32_t t40 = gm_l3;
            gm_thpdbp3q7rdrc t41;
            GM_ST(uint32_t, ((uint8_t *)&t41 + 0), t37);
            GM_ST(uint32_t, ((uint8_t *)&t41 + 4), t38);
            GM_ST(uint32_t, ((uint8_t *)&t41 + 8), t39);
            GM_ST(uint32_t, ((uint8_t *)&t41 + 12), t40);
            gm_t8bie9dvdanmj t42;
            memset(&t42, 0, sizeof t42);
            GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)6ULL));
            GM_ST(gm_thpdbp3q7rdrc, ((uint8_t *)&t42 + 8), t41);
            gm_b0_1 t43 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t36, &t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)3ULL));
            if (!t45) {
                goto gm_lb5;
            }
            uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_l11 = t46;
            uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)&gm_l2) + 8) + 8));
            gm_l12 = t47;
            void * t48 = gm_l0;
            uint32_t t49 = gm_l1;
            uint32_t t50 = gm_l11;
            uint64_t t51 = gm_l12;
            if (!((uint64_t)(t51) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 207, 50);
            uint32_t t52 = (uint32_t)t51;
            uint32_t t53 = gm_l3;
            gm_thpdbp3q7rdrc t54;
            GM_ST(uint32_t, ((uint8_t *)&t54 + 0), t49);
            GM_ST(uint32_t, ((uint8_t *)&t54 + 4), t50);
            GM_ST(uint32_t, ((uint8_t *)&t54 + 8), t52);
            GM_ST(uint32_t, ((uint8_t *)&t54 + 12), t53);
            gm_t8bie9dvdanmj t55;
            memset(&t55, 0, sizeof t55);
            GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)1ULL));
            GM_ST(gm_thpdbp3q7rdrc, ((uint8_t *)&t55 + 8), t54);
            gm_b0_1 t56 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t48, &t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)4ULL));
            if (!t58) {
                goto gm_lb6;
            }
            uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_l13 = t59;
            uint32_t t60 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 8) + 4));
            gm_l14 = t60;
            uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)&gm_l2) + 8) + 8));
            gm_l15 = t61;
            {
                void * t62 = gm_l0;
                uint32_t t63 = gm_l1;
                uint32_t t64 = gm_l13;
                uint32_t t65 = gm_l14;
                uint64_t t66 = gm_l15;
                if (!((uint64_t)(t66) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 208, 68);
                uint32_t t67 = (uint32_t)t66;
                uint32_t t68 = gm_l3;
                uint32_t t69 = gm_l4;
                void * t70 = gm_l0;
                gm_t88rcucg1b7uk t71 = gm_l5;
                gm_tl874t2atnlh3 t72 = gm_l6;
                void * t73 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t70, t71, t72);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tn3qmqcq7vsk9 t74;
                GM_ST(uint32_t, ((uint8_t *)&t74 + 0), t63);
                GM_ST(uint32_t, ((uint8_t *)&t74 + 4), t64);
                GM_ST(uint32_t, ((uint8_t *)&t74 + 8), t65);
                GM_ST(uint32_t, ((uint8_t *)&t74 + 12), t67);
                GM_ST(uint32_t, ((uint8_t *)&t74 + 16), t68);
                GM_ST(uint32_t, ((uint8_t *)&t74 + 20), t69);
                GM_ST(void *, ((uint8_t *)&t74 + 24), t73);
                gm_t8bie9dvdanmj t75;
                GM_ST(uint8_t, (uint8_t *)&t75 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t75 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t75 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t75 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t75 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)5ULL));
                GM_ST(gm_tn3qmqcq7vsk9, ((uint8_t *)&t75 + 8), t74);
                gm_b0_1 t76 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t62, &t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)5ULL));
            if (!t78) {
                goto gm_lb7;
            }
            uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_l16 = t79;
            uint32_t t80 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 8) + 4));
            gm_l17 = t80;
            uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)&gm_l2) + 8) + 8));
            gm_l18 = t81;
            uint32_t t82 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 8) + 16));
            gm_l19 = t82;
            void * t83 = gm_l0;
            void * t84 = GM_LD(void *, ((uint8_t *)t83));
            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)t84) + 18));
            if (t85) {
                {
                    void * t86 = gm_l0;
                    uint32_t t87 = gm_l1;
                    gm_tb31k5l794t7p t88;
                    GM_ST(uint32_t, (uint8_t *)&t88 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t88 + 0), t87);
                    GM_ST(uint64_t, ((uint8_t *)&t88 + 8), ((uint64_t)0ULL));
                    gm_t8bie9dvdanmj t89;
                    memset(&t89, 0, sizeof t89);
                    GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t89 + 8), t88);
                    gm_b0_1 t90 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t86, &t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t91 = gm_l0;
                    uint32_t t92 = gm_l1;
                    uint32_t r93; bool o94 = __builtin_mul_overflow(t92, ((uint32_t)8ULL), &r93);
                    if (o94) gm_trap("integer overflow in `*`", gm_srcib2fud1eu3hn, 212, 37);
                    uint32_t t95 = r93;
                    uint32_t t96 = gm_l16;
                    uint32_t t97 = gm_l17;
                    uint64_t t98 = gm_l18;
                    if (!((uint64_t)(t98) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 212, 55);
                    uint32_t t99 = (uint32_t)t98;
                    uint32_t t100 = gm_l19;
                    uint32_t t101 = gm_l3;
                    void * t102 = gm_l0;
                    gm_t88rcucg1b7uk t103 = gm_l5;
                    gm_tl874t2atnlh3 t104 = gm_l6;
                    void * t105 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t102, t103, t104);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tn3qmqcq7vsk9 t106;
                    GM_ST(uint32_t, ((uint8_t *)&t106 + 0), t95);
                    GM_ST(uint32_t, ((uint8_t *)&t106 + 4), t96);
                    GM_ST(uint32_t, ((uint8_t *)&t106 + 8), t97);
                    GM_ST(uint32_t, ((uint8_t *)&t106 + 12), t99);
                    GM_ST(uint32_t, ((uint8_t *)&t106 + 16), t100);
                    GM_ST(uint32_t, ((uint8_t *)&t106 + 20), t101);
                    GM_ST(void *, ((uint8_t *)&t106 + 24), t105);
                    gm_t8bie9dvdanmj t107;
                    GM_ST(uint8_t, (uint8_t *)&t107 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t107 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t107 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t107 + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&t107 + 48, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)47ULL));
                    GM_ST(gm_tn3qmqcq7vsk9, ((uint8_t *)&t107 + 8), t106);
                    gm_b0_1 t108 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t91, &t107);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            } else {
                void * t109 = gm_l0;
                uint32_t t110 = gm_f_lc_scratch_38h6rev(t109, ((uint64_t)8ULL));
                gm_l20 = t110;
                {
                    void * t111 = gm_l0;
                    uint32_t t112 = gm_l20;
                    uint32_t t113 = gm_l16;
                    uint32_t t114 = gm_l17;
                    uint64_t t115 = gm_l18;
                    if (!((uint64_t)(t115) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 215, 52);
                    uint32_t t116 = (uint32_t)t115;
                    uint32_t t117 = gm_l19;
                    uint32_t t118 = gm_l3;
                    void * t119 = gm_l0;
                    gm_t88rcucg1b7uk t120 = gm_l5;
                    gm_tl874t2atnlh3 t121 = gm_l6;
                    void * t122 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t119, t120, t121);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tn3qmqcq7vsk9 t123;
                    GM_ST(uint32_t, ((uint8_t *)&t123 + 0), t112);
                    GM_ST(uint32_t, ((uint8_t *)&t123 + 4), t113);
                    GM_ST(uint32_t, ((uint8_t *)&t123 + 8), t114);
                    GM_ST(uint32_t, ((uint8_t *)&t123 + 12), t116);
                    GM_ST(uint32_t, ((uint8_t *)&t123 + 16), t117);
                    GM_ST(uint32_t, ((uint8_t *)&t123 + 20), t118);
                    GM_ST(void *, ((uint8_t *)&t123 + 24), t122);
                    gm_t8bie9dvdanmj t124;
                    GM_ST(uint8_t, (uint8_t *)&t124 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t124 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t124 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t124 + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&t124 + 48, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)47ULL));
                    GM_ST(gm_tn3qmqcq7vsk9, ((uint8_t *)&t124 + 8), t123);
                    gm_b0_1 t125 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t111, &t124);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t126 = gm_l0;
                    uint32_t t127 = gm_l1;
                    uint32_t t128 = gm_l20;
                    uint32_t t129 = gm_l3;
                    gm_tl874t2atnlh3 t130;
                    GM_ST(uint32_t, ((uint8_t *)&t130 + 0), t127);
                    GM_ST(uint32_t, ((uint8_t *)&t130 + 4), t128);
                    GM_ST(uint32_t, ((uint8_t *)&t130 + 8), t129);
                    gm_t8bie9dvdanmj t131;
                    memset(&t131, 0, sizeof t131);
                    GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)61ULL));
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t131 + 8), t130);
                    gm_b0_1 t132 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t126, &t131);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t134 = (uint8_t)(t133 == ((uint8_t)6ULL));
            if (!t134) {
                goto gm_lb8;
            }
            uint32_t t135 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_l21 = t135;
            uint64_t t136 = GM_LD(uint64_t, ((((uint8_t *)&gm_l2) + 8) + 8));
            gm_l22 = t136;
            {
                void * t137 = gm_l0;
                uint32_t t138 = gm_l1;
                uint32_t t139 = gm_l21;
                uint64_t t140 = gm_l22;
                if (!((uint64_t)(t140) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 219, 47);
                uint32_t t141 = (uint32_t)t140;
                uint32_t t142 = gm_l3;
                uint32_t t143 = gm_l4;
                void * t144 = gm_l0;
                gm_t88rcucg1b7uk t145 = gm_l5;
                gm_tl874t2atnlh3 t146 = gm_l6;
                void * t147 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t144, t145, t146);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t04llc5uen0qo t148;
                GM_ST(uint32_t, (uint8_t *)&t148 + 20, 0);
                GM_ST(uint32_t, ((uint8_t *)&t148 + 0), t138);
                GM_ST(uint32_t, ((uint8_t *)&t148 + 4), t139);
                GM_ST(uint32_t, ((uint8_t *)&t148 + 8), t141);
                GM_ST(uint32_t, ((uint8_t *)&t148 + 12), t142);
                GM_ST(uint32_t, ((uint8_t *)&t148 + 16), t143);
                GM_ST(void *, ((uint8_t *)&t148 + 24), t147);
                gm_t8bie9dvdanmj t149;
                GM_ST(uint8_t, (uint8_t *)&t149 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t149 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t149 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t149 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t149 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)12ULL));
                GM_ST(gm_t04llc5uen0qo, ((uint8_t *)&t149 + 8), t148);
                gm_b0_1 t150 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t137, &t149);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 203, 5);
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
inline __attribute__((aligned(4))) void gm_f_lc_step_5ts5lj2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_lc_step_5ts5lj2 F;
    void * gm_l0; /* c */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* pt */
    uint64_t gm_l5; /* esz */
    void * gm_l6; /* m */
    uint64_t gm_l7; /* size */
    GM_STACK_CHECK(&F, 344u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_tbf135esvv9ja gm_l8;
    gm_tbf135esvv9ja gm_l9;
    uint8_t gm_l10;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)4ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
            gm_l3 = t8;
            uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)a1) + 40) + 8));
            uint8_t t10 = (!(t9 == ((uint64_t)1ULL)));
            if (t10) {
                memset(&(*(gm_tbf135esvv9ja *)gm_out), 0, sizeof (*(gm_tbf135esvv9ja *)gm_out));
                goto gm_fdone;
            }
            {
                {
                    {
                        void * t11 = GM_LD(void *, (((uint8_t *)a1) + 40));
                        uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)a1) + 40) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t12, gm_srcib2fud1eu3hn, 275, 22);
                        uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t11) + (uintptr_t)((uint64_t)0ULL) * 80) + 0));
                        uint8_t t14 = (uint8_t)(t13 == ((uint8_t)2ULL));
                        if (!t14) {
                            goto gm_lb4;
                        }
                        memmove(((uint8_t *)&F.l4), ((((uint8_t *)t11) + (uintptr_t)((uint64_t)0ULL) * 80) + 16), 48);
                        uint64_t t15 = GM_LD(uint64_t, (((((uint8_t *)t11) + (uintptr_t)((uint64_t)0ULL) * 80) + 16) + 48));
                        gm_l5 = t15;
                    }
                    {
                        void * t16 = gm_l0;
                        uint8_t t17 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t16, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l4)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t18 = (uint8_t)!t17;
                        if (t18) {
                            memset(&(*(gm_tbf135esvv9ja *)gm_out), 0, sizeof (*(gm_tbf135esvv9ja *)gm_out));
                            goto gm_fdone;
                        }
                    }
                    void * t19 = gm_l0;
                    void * t20 = GM_LD(void *, ((uint8_t *)t19));
                    gm_l6 = t20;
                    void * t21 = gm_l6;
                    gm_t88rcucg1b7uk t22 = gm_l2;
                    uint8_t t23 = gm_f_is_packed_8fhislp(t21, GM_CONV(gm_csguankko4lmhd, t22));
                    if (t23) {
                        memset(&(*(gm_tbf135esvv9ja *)gm_out), 0, sizeof (*(gm_tbf135esvv9ja *)gm_out));
                        goto gm_fdone;
                    }
                    void * t24 = gm_l6;
                    gm_t88rcucg1b7uk t25 = gm_l2;
                    uint64_t t26 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t24, t25);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l7 = t26;
                    uint64_t t27 = gm_l7;
                    uint8_t t28 = ((t27 == ((uint64_t)0ULL)));
                    if (t28) {
                        gm_l10 = ((uint8_t)1);
                    } else {
                        uint64_t t29 = gm_l7;
                        uint8_t t30 = (t29 > ((uint64_t)8ULL));
                        gm_l10 = t30;
                    }
                    uint8_t t31 = gm_l10;
                    if (t31) {
                        memset(&(*(gm_tbf135esvv9ja *)gm_out), 0, sizeof (*(gm_tbf135esvv9ja *)gm_out));
                        goto gm_fdone;
                    }
                    {
                        void * t32 = gm_l0;
                        void * t33 = GM_LD(void *, (((uint8_t *)t32) + 64));
                        uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t32) + 64) + 8));
                        uint32_t t35 = gm_l3;
                        if ((uintptr_t)t35 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t35, t34, gm_srcib2fud1eu3hn, 281, 9);
                        uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)t33) + (uintptr_t)t35 * 4));
                        void * t37 = gm_l0;
                        uint32_t t38 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t37, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l4)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t39 = gm_l5;
                        uint64_t t40 = gm_l7;
                        if (!((uint64_t)(t40) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 281, 53);
                        uint32_t t41 = (uint32_t)t40;
                        void * t42 = gm_l6;
                        gm_t88rcucg1b7uk t43 = gm_l2;
                        uint64_t t44 = gm_f_align_15fjgq1((void *)NULL, cx, NULL, t42, t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t45 = (t44 > ((uint64_t)1ULL) ? t44 : ((uint64_t)1ULL));
                        if (!((uint64_t)(t45) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 281, 74);
                        uint32_t t46 = (uint32_t)t45;
                        gm_t2uf8lr5ass3i t47;
                        GM_ST(uint32_t, ((uint8_t *)&t47 + 0), t36);
                        GM_ST(uint32_t, ((uint8_t *)&t47 + 4), t38);
                        GM_ST(uint64_t, ((uint8_t *)&t47 + 8), t39);
                        GM_ST(uint32_t, ((uint8_t *)&t47 + 16), t41);
                        GM_ST(uint32_t, ((uint8_t *)&t47 + 20), t46);
                        GM_ST(uint8_t, (uint8_t *)&gm_l9 + 25, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l9 + 26, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l9 + 28, 0);
                        GM_ST(gm_t2uf8lr5ass3i, ((uint8_t *)&gm_l9), t47);
                        ((uint8_t *)&gm_l9)[24] = 1;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                memset(&(*(gm_tbf135esvv9ja *)gm_out), 0, sizeof (*(gm_tbf135esvv9ja *)gm_out));
                goto gm_fdone;
                gm_l9 = GM_ZERO(gm_tbf135esvv9ja);
            }
gm_lb3:;
            memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l9), 32);
            goto gm_lb1;
        }
gm_lb2:;
        memset(&(*(gm_tbf135esvv9ja *)gm_out), 0, sizeof (*(gm_tbf135esvv9ja *)gm_out));
        goto gm_fdone;
        gm_l8 = GM_ZERO(gm_tbf135esvv9ja);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l8), 32);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_store_p508g39(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_lc_store_p508g39 F;
    void * gm_l0; /* c */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_t88rcucg1b7uk gm_l4; /* t */
    uint32_t gm_l5; /* size */
    gm_t2uf8lr5ass3i gm_l6; /* s */
    uint32_t gm_l9; /* rv */
    uint32_t gm_l10; /* x */
    gm_t88rcucg1b7uk gm_l11; /* ty */
    uint64_t gm_l12; /* bits */
    uint32_t gm_l13; /* at */
    uint32_t gm_l14; /* at */
    uint32_t gm_l15; /* d */
    uint32_t gm_l16; /* l */
    uint64_t gm_l17; /* off */
    uint32_t gm_l18; /* levels */
    uint32_t gm_l19; /* l */
    uint64_t gm_l20; /* rel */
    uint32_t gm_l21; /* levels */
    uint32_t gm_l22; /* l */
    uint64_t gm_l23; /* rel */
    uint32_t gm_l24; /* d */
    uint32_t gm_l25; /* b */
    uint64_t gm_l26; /* off */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint32_t gm_l29; /* x */
    GM_STACK_CHECK(&F, 1896u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l3 = a3;
    gm_tbf135esvv9ja gm_l30;
    {
        void * t20 = gm_l0;
        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 16));
        gm_t88rcucg1b7uk t22 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t21, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)a2))));
        gm_l4 = t22;
    }
    void * t23 = gm_l0;
    void * t24 = GM_LD(void *, ((uint8_t *)t23));
    gm_t88rcucg1b7uk t25 = gm_l4;
    uint64_t t26 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (!((uint64_t)(t26) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 245, 13);
    uint32_t t27 = (uint32_t)t26;
    gm_l5 = t27;
    uint32_t t28 = gm_l5;
    uint8_t t29 = ((t28 == ((uint32_t)0ULL)));
    if (t29) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            {
                void * t30 = gm_l0;
                gm_t88rcucg1b7uk t31 = gm_l4;
                gm_tlg23kb3oj23s t32 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)a1));
                gm_f_lc_step_5ts5lj2((void *)&gm_l30, (void *)NULL, cx, NULL, t30, &t32, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t33 = (uint8_t)((((uint8_t *)&gm_l30))[24] != 0);
            if (!t33) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l30), 24);
            }
            {
                void * t34 = gm_l0;
                uint32_t t35 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 4));
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 16));
                uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 20));
                void * t40 = gm_l0;
                uint32_t t41 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t40, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)a2)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t42 = gm_l0;
                gm_t88rcucg1b7uk t43 = gm_l4;
                gm_tl874t2atnlh3 t44 = gm_l3;
                void * t45 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t42, t43, t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tdqpbd1b4j0lu t46;
                GM_ST(uint32_t, (uint8_t *)&t46 + 28, 0);
                GM_ST(uint32_t, ((uint8_t *)&t46 + 0), t35);
                GM_ST(uint32_t, ((uint8_t *)&t46 + 4), t36);
                GM_ST(uint64_t, ((uint8_t *)&t46 + 8), t37);
                GM_ST(uint32_t, ((uint8_t *)&t46 + 16), t38);
                GM_ST(uint32_t, ((uint8_t *)&t46 + 20), t39);
                GM_ST(uint32_t, ((uint8_t *)&t46 + 24), t41);
                GM_ST(void *, ((uint8_t *)&t46 + 32), t45);
                gm_t8bie9dvdanmj t47;
                GM_ST(uint8_t, (uint8_t *)&t47 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t47 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t47 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)17ULL));
                GM_ST(gm_tdqpbd1b4j0lu, ((uint8_t *)&t47 + 8), t46);
                gm_b0_1 t48 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t34, &t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t49;
        gm_f_list_go2qg0b((void *)&t49, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t49;
    }
    {
        void * t50 = gm_l0;
        gm_tl874t2atnlh3 t51 = gm_l3;
        void * t52 = (void *)((uint8_t *)&F.l7);
        gm_tlg23kb3oj23s t53 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)a1));
        gm_f_lc_place_ahqjl0p((void *)&F.l8, (void *)NULL, cx, NULL, t50, &t53, t51, t52, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t54 = gm_l0;
        uint32_t t55 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t54, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)a2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t55;
    }
    {
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)0ULL));
            if (!t57) {
                goto gm_lb4;
            }
            uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
            gm_l10 = t58;
            {
                {
                    uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t60 = (uint8_t)(t59 == ((uint8_t)1ULL));
                    if (!t60) {
                        goto gm_lb6;
                    }
                    gm_t88rcucg1b7uk t61 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a2) + 16));
                    gm_l11 = t61;
                    uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)a2) + 16) + 8));
                    gm_l12 = t62;
                    void * t63 = gm_l0;
                    uint32_t t64 = gm_l10;
                    void * t65 = gm_l0;
                    void * t66 = GM_LD(void *, ((uint8_t *)t65));
                    gm_t88rcucg1b7uk t67 = gm_l11;
                    uint64_t t68 = gm_l12;
                    uint64_t t69 = gm_f_word_bits_28rat0h((void *)NULL, cx, NULL, t66, t67, t68);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tb31k5l794t7p t70;
                    GM_ST(uint32_t, (uint8_t *)&t70 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t70 + 0), t64);
                    GM_ST(uint64_t, ((uint8_t *)&t70 + 8), t69);
                    gm_t8bie9dvdanmj t71;
                    memset(&t71, 0, sizeof t71);
                    GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t71 + 8), t70);
                    gm_b0_1 t72 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t63, &t71);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint32_t t73 = gm_l9;
                    uint32_t t74 = gm_l10;
                    uint8_t t75 = (!(t73 == t74));
                    if (t75) {
                        void * t76 = gm_l0;
                        uint32_t t77 = gm_l10;
                        uint32_t t78 = gm_l9;
                        gm_tcc1rq4n1avb2 t79;
                        GM_ST(uint32_t, ((uint8_t *)&t79 + 0), t77);
                        GM_ST(uint32_t, ((uint8_t *)&t79 + 4), t78);
                        gm_t8bie9dvdanmj t80;
                        memset(&t80, 0, sizeof t80);
                        GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)67ULL));
                        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t80 + 8), t79);
                        gm_b0_1 t81 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t76, &t80);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb5;
                }
gm_lb7:;
                gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 255, 20);
            }
gm_lb5:;
            goto gm_lb3;
        }
gm_lb4:;
        {
            uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
            uint8_t t83 = (uint8_t)(t82 == ((uint8_t)1ULL));
            if (!t83) {
                goto gm_lb8;
            }
            uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
            gm_l13 = t84;
            void * t85 = gm_l0;
            uint32_t t86 = gm_l13;
            uint32_t t87 = gm_l5;
            uint32_t t88 = gm_l9;
            gm_tl874t2atnlh3 t89;
            GM_ST(uint32_t, ((uint8_t *)&t89 + 0), t86);
            GM_ST(uint32_t, ((uint8_t *)&t89 + 4), t87);
            GM_ST(uint32_t, ((uint8_t *)&t89 + 8), t88);
            gm_t8bie9dvdanmj t90;
            memset(&t90, 0, sizeof t90);
            GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)4ULL));
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t90 + 8), t89);
            gm_b0_1 t91 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t85, &t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb8:;
        {
            uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
            uint8_t t93 = (uint8_t)(t92 == ((uint8_t)2ULL));
            if (!t93) {
                goto gm_lb9;
            }
            uint32_t t94 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
            gm_l14 = t94;
            uint32_t t95 = GM_LD(uint32_t, ((((uint8_t *)&F.l8) + 8) + 4));
            gm_l15 = t95;
            void * t96 = gm_l0;
            uint32_t t97 = gm_l14;
            uint32_t t98 = gm_l15;
            uint32_t t99 = gm_l5;
            uint32_t t100 = gm_l9;
            gm_thpdbp3q7rdrc t101;
            GM_ST(uint32_t, ((uint8_t *)&t101 + 0), t97);
            GM_ST(uint32_t, ((uint8_t *)&t101 + 4), t98);
            GM_ST(uint32_t, ((uint8_t *)&t101 + 8), t99);
            GM_ST(uint32_t, ((uint8_t *)&t101 + 12), t100);
            gm_t8bie9dvdanmj t102;
            memset(&t102, 0, sizeof t102);
            GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)7ULL));
            GM_ST(gm_thpdbp3q7rdrc, ((uint8_t *)&t102 + 8), t101);
            gm_b0_1 t103 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t96, &t102);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb9:;
        {
            uint8_t t104 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
            uint8_t t105 = (uint8_t)(t104 == ((uint8_t)3ULL));
            if (!t105) {
                goto gm_lb10;
            }
            uint32_t t106 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
            gm_l16 = t106;
            uint64_t t107 = GM_LD(uint64_t, ((((uint8_t *)&F.l8) + 8) + 8));
            gm_l17 = t107;
            {
                void * t108 = gm_l0;
                uint32_t t109 = gm_l16;
                uint64_t t110 = gm_l17;
                if (!((uint64_t)(t110) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 261, 50);
                uint32_t t111 = (uint32_t)t110;
                uint32_t t112 = gm_l5;
                uint32_t t113 = gm_l9;
                void * t114 = gm_l0;
                gm_t88rcucg1b7uk t115 = gm_l4;
                gm_tl874t2atnlh3 t116 = gm_l3;
                void * t117 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t114, t115, t116);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t0m68qtp7uj1u t118;
                GM_ST(uint32_t, ((uint8_t *)&t118 + 0), t109);
                GM_ST(uint32_t, ((uint8_t *)&t118 + 4), t111);
                GM_ST(uint32_t, ((uint8_t *)&t118 + 8), t112);
                GM_ST(uint32_t, ((uint8_t *)&t118 + 12), t113);
                GM_ST(void *, ((uint8_t *)&t118 + 16), t117);
                gm_t8bie9dvdanmj t119;
                GM_ST(uint8_t, (uint8_t *)&t119 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t119 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t119 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t119 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t119 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t119 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t0m68qtp7uj1u, ((uint8_t *)&t119 + 8), t118);
                gm_b0_1 t120 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t108, &t119);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb10:;
        {
            uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
            uint8_t t122 = (uint8_t)(t121 == ((uint8_t)4ULL));
            if (!t122) {
                goto gm_lb11;
            }
            uint32_t t123 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
            gm_l18 = t123;
            uint32_t t124 = GM_LD(uint32_t, ((((uint8_t *)&F.l8) + 8) + 4));
            gm_l19 = t124;
            uint64_t t125 = GM_LD(uint64_t, ((((uint8_t *)&F.l8) + 8) + 8));
            gm_l20 = t125;
            {
                void * t126 = gm_l0;
                uint32_t t127 = gm_l18;
                uint32_t t128 = gm_l19;
                uint64_t t129 = gm_l20;
                if (!((uint64_t)(t129) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 262, 68);
                uint32_t t130 = (uint32_t)t129;
                uint32_t t131 = gm_l5;
                uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 32));
                if (!((uint64_t)(t132) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 262, 87);
                uint32_t t133 = (uint32_t)t132;
                uint32_t t134 = gm_l9;
                void * t135 = gm_l0;
                gm_t88rcucg1b7uk t136 = gm_l4;
                gm_tl874t2atnlh3 t137 = gm_l3;
                void * t138 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t135, t136, t137);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tn3qmqcq7vsk9 t139;
                GM_ST(uint32_t, ((uint8_t *)&t139 + 0), t127);
                GM_ST(uint32_t, ((uint8_t *)&t139 + 4), t128);
                GM_ST(uint32_t, ((uint8_t *)&t139 + 8), t130);
                GM_ST(uint32_t, ((uint8_t *)&t139 + 12), t131);
                GM_ST(uint32_t, ((uint8_t *)&t139 + 16), t133);
                GM_ST(uint32_t, ((uint8_t *)&t139 + 20), t134);
                GM_ST(void *, ((uint8_t *)&t139 + 24), t138);
                gm_t8bie9dvdanmj t140;
                GM_ST(uint8_t, (uint8_t *)&t140 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t140 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t140 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t140 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t140 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t140 + 0), ((uint8_t)11ULL));
                GM_ST(gm_tn3qmqcq7vsk9, ((uint8_t *)&t140 + 8), t139);
                gm_b0_1 t141 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t126, &t140);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb11:;
        {
            uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
            uint8_t t143 = (uint8_t)(t142 == ((uint8_t)5ULL));
            if (!t143) {
                goto gm_lb12;
            }
            uint32_t t144 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
            gm_l21 = t144;
            uint32_t t145 = GM_LD(uint32_t, ((((uint8_t *)&F.l8) + 8) + 4));
            gm_l22 = t145;
            uint64_t t146 = GM_LD(uint64_t, ((((uint8_t *)&F.l8) + 8) + 8));
            gm_l23 = t146;
            uint32_t t147 = GM_LD(uint32_t, ((((uint8_t *)&F.l8) + 8) + 16));
            gm_l24 = t147;
            {
                void * t148 = gm_l0;
                uint32_t t149 = gm_l21;
                uint32_t t150 = gm_l22;
                uint64_t t151 = gm_l23;
                if (!((uint64_t)(t151) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 263, 70);
                uint32_t t152 = (uint32_t)t151;
                uint32_t t153 = gm_l24;
                uint32_t t154 = gm_l5;
                void * t155 = gm_l0;
                uint32_t t156 = gm_l9;
                uint32_t t157 = gm_l5;
                uint64_t t158 = (uint64_t)t157;
                gm_t9rfq1ocel0om t159 = gm_f_lc_word_bytes_9co1bu3((void *)NULL, cx, NULL, t155, t156, t158);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t160 = gm_f_arg_at_q821du9(t159);
                void * t161 = gm_l0;
                gm_t88rcucg1b7uk t162 = gm_l4;
                gm_tl874t2atnlh3 t163 = gm_l3;
                void * t164 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t161, t162, t163);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tn3qmqcq7vsk9 t165;
                GM_ST(uint32_t, ((uint8_t *)&t165 + 0), t149);
                GM_ST(uint32_t, ((uint8_t *)&t165 + 4), t150);
                GM_ST(uint32_t, ((uint8_t *)&t165 + 8), t152);
                GM_ST(uint32_t, ((uint8_t *)&t165 + 12), t153);
                GM_ST(uint32_t, ((uint8_t *)&t165 + 16), t154);
                GM_ST(uint32_t, ((uint8_t *)&t165 + 20), t160);
                GM_ST(void *, ((uint8_t *)&t165 + 24), t164);
                gm_t8bie9dvdanmj t166;
                GM_ST(uint8_t, (uint8_t *)&t166 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t166 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t166 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t166 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t166 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t166 + 0), ((uint8_t)48ULL));
                GM_ST(gm_tn3qmqcq7vsk9, ((uint8_t *)&t166 + 8), t165);
                gm_b0_1 t167 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t148, &t166);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb12:;
        {
            uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
            uint8_t t169 = (uint8_t)(t168 == ((uint8_t)6ULL));
            if (!t169) {
                goto gm_lb13;
            }
            uint32_t t170 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
            gm_l25 = t170;
            uint64_t t171 = GM_LD(uint64_t, ((((uint8_t *)&F.l8) + 8) + 8));
            gm_l26 = t171;
            {
                void * t172 = gm_l0;
                uint32_t t173 = gm_l25;
                uint64_t t174 = gm_l26;
                if (!((uint64_t)(t174) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 264, 45);
                uint32_t t175 = (uint32_t)t174;
                uint32_t t176 = gm_l5;
                uint64_t t177 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 32));
                if (!((uint64_t)(t177) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcib2fud1eu3hn, 264, 64);
                uint32_t t178 = (uint32_t)t177;
                uint32_t t179 = gm_l9;
                void * t180 = gm_l0;
                gm_t88rcucg1b7uk t181 = gm_l4;
                gm_tl874t2atnlh3 t182 = gm_l3;
                void * t183 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t180, t181, t182);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t04llc5uen0qo t184;
                GM_ST(uint32_t, (uint8_t *)&t184 + 20, 0);
                GM_ST(uint32_t, ((uint8_t *)&t184 + 0), t173);
                GM_ST(uint32_t, ((uint8_t *)&t184 + 4), t175);
                GM_ST(uint32_t, ((uint8_t *)&t184 + 8), t176);
                GM_ST(uint32_t, ((uint8_t *)&t184 + 12), t178);
                GM_ST(uint32_t, ((uint8_t *)&t184 + 16), t179);
                GM_ST(void *, ((uint8_t *)&t184 + 24), t183);
                gm_t8bie9dvdanmj t185;
                GM_ST(uint8_t, (uint8_t *)&t185 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t185 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t185 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t185 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t185 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t185 + 0), ((uint8_t)13ULL));
                GM_ST(gm_t04llc5uen0qo, ((uint8_t *)&t185 + 8), t184);
                gm_b0_1 t186 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t172, &t185);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 254, 5);
    }
gm_lb3:;
    gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
    gm_l27 = t187;
    gm_l28 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t188 = gm_l28;
            uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
            uint8_t t190 = (t188 < t189);
            if (!t190) {
                goto gm_lb14;
            }
            {
                void * t191 = GM_LD(void *, ((uint8_t *)&gm_l27));
                uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                uint64_t t193 = gm_l28;
                {
                    {
                        uint32_t t194 = GM_LD(uint32_t, (((uint8_t *)t191) + (uintptr_t)t193 * 4));
                        gm_l29 = t194;
                        void * t195 = gm_l0;
                        uint32_t t196 = gm_l29;
                        gm_b0_1 t197 = gm_f_lc_give_380a4h8((void *)NULL, cx, NULL, t195, t196);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb17;
                    }
gm_lb18:;
                    gm_trap("no match arm matched the scrutinee", gm_srcib2fud1eu3hn, 266, 5);
                }
gm_lb17:;
            }
gm_lb16:;
            uint64_t t198 = gm_l28;
            uint64_t t199 = (uint64_t)((uint64_t)t198 + (uint64_t)((uint64_t)1ULL));
            gm_l28 = t199;
        }
    }
gm_lb14:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint64_t gm_f_uninit_word_mahth3v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) uint64_t gm_f_word_bits_28rat0h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2);
