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
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; uint64_t f2; } gm_tuglhjjmj2g58;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tuglhjjmj2g58 v0; uint16_t v1; } f1; } gm_t5v8n6qrn4rh4;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; uint64_t f3; gm_b16_8 f4; gm_b16_8 f5; uint64_t f6; } gm_t6c76nbhjmr4q;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; uint64_t f5; } gm_tb25k8sv3k7o0;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; } gm_tftksr4op114e;
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; } gm_tgbgti82mf879;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; uint64_t f3; } gm_thddbqb6snabm;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; } gm_tif3elqk01bdl;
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
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; } gm_tq3m5qgvkpje8;
typedef struct { uint64_t f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_tqf6mlug120km;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; gm_b16_8 f6; gm_b16_8 f7; } gm_tqlnn8huvv6vj;
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; gm_b16_8 f3; uint64_t f4; uint64_t f5; } gm_tr4ummvbupakb;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; uint64_t f3; } gm_tttl9nsdo1iu6;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
_Static_assert(sizeof(gm_tuglhjjmj2g58) == 16 && _Alignof(gm_tuglhjjmj2g58) == 8 && offsetof(gm_tuglhjjmj2g58, f0) == 0 && offsetof(gm_tuglhjjmj2g58, f1) == 4 && offsetof(gm_tuglhjjmj2g58, f2) == 8, "layout of `(signed: bool, bits: u32, storage: u64)`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t5v8n6qrn4rh4) == 24 && _Alignof(gm_t5v8n6qrn4rh4) == 8 && offsetof(gm_t5v8n6qrn4rh4, f0) == 0 && offsetof(gm_t5v8n6qrn4rh4, f1) == 8, "layout of `Repr`");
_Static_assert(sizeof(gm_t6c76nbhjmr4q) == 96 && _Alignof(gm_t6c76nbhjmr4q) == 8 && offsetof(gm_t6c76nbhjmr4q, f0) == 0 && offsetof(gm_t6c76nbhjmr4q, f1) == 16 && offsetof(gm_t6c76nbhjmr4q, f2) == 32 && offsetof(gm_t6c76nbhjmr4q, f3) == 48 && offsetof(gm_t6c76nbhjmr4q, f4) == 56 && offsetof(gm_t6c76nbhjmr4q, f5) == 72 && offsetof(gm_t6c76nbhjmr4q, f6) == 88, "layout of `(string, string, string, u64, string, string, u64)`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { uint64_t f0; gm_t0mglksrkfa5e f1; } gm_t8ta482bl6be0;
_Static_assert(sizeof(gm_tb25k8sv3k7o0) == 80 && _Alignof(gm_tb25k8sv3k7o0) == 8 && offsetof(gm_tb25k8sv3k7o0, f0) == 0 && offsetof(gm_tb25k8sv3k7o0, f1) == 16 && offsetof(gm_tb25k8sv3k7o0, f2) == 32 && offsetof(gm_tb25k8sv3k7o0, f3) == 40 && offsetof(gm_tb25k8sv3k7o0, f4) == 56 && offsetof(gm_tb25k8sv3k7o0, f5) == 72, "layout of `(string, string, u64, string, string, u64)`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
typedef struct { gm_ti1pf1a08scv7 f0; } gm_tfelsjno68fuc;
_Static_assert(sizeof(gm_tftksr4op114e) == 40 && _Alignof(gm_tftksr4op114e) == 8 && offsetof(gm_tftksr4op114e, f0) == 0 && offsetof(gm_tftksr4op114e, f1) == 16 && offsetof(gm_tftksr4op114e, f2) == 32, "layout of `(string, string, usize)`");
_Static_assert(sizeof(gm_tgbgti82mf879) == 32 && _Alignof(gm_tgbgti82mf879) == 8 && offsetof(gm_tgbgti82mf879, f0) == 0 && offsetof(gm_tgbgti82mf879, f1) == 16 && offsetof(gm_tgbgti82mf879, f2) == 24, "layout of `PayloadUnion`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thddbqb6snabm) == 48 && _Alignof(gm_thddbqb6snabm) == 8 && offsetof(gm_thddbqb6snabm, f0) == 0 && offsetof(gm_thddbqb6snabm, f1) == 16 && offsetof(gm_thddbqb6snabm, f2) == 24 && offsetof(gm_thddbqb6snabm, f3) == 40, "layout of `(string, u64, string, u64)`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tif3elqk01bdl) == 96 && _Alignof(gm_tif3elqk01bdl) == 8 && offsetof(gm_tif3elqk01bdl, f0) == 0 && offsetof(gm_tif3elqk01bdl, f1) == 16 && offsetof(gm_tif3elqk01bdl, f2) == 32 && offsetof(gm_tif3elqk01bdl, f3) == 48 && offsetof(gm_tif3elqk01bdl, f4) == 64 && offsetof(gm_tif3elqk01bdl, f5) == 80, "layout of `(string, string, string, string, string, string)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
_Static_assert(sizeof(gm_tq3m5qgvkpje8) == 40 && _Alignof(gm_tq3m5qgvkpje8) == 8 && offsetof(gm_tq3m5qgvkpje8, f0) == 0 && offsetof(gm_tq3m5qgvkpje8, f1) == 16 && offsetof(gm_tq3m5qgvkpje8, f2) == 24, "layout of `(string, usize, string)`");
_Static_assert(sizeof(gm_tqf6mlug120km) == 56 && _Alignof(gm_tqf6mlug120km) == 8 && offsetof(gm_tqf6mlug120km, f0) == 0 && offsetof(gm_tqf6mlug120km, f1) == 8 && offsetof(gm_tqf6mlug120km, f2) == 24 && offsetof(gm_tqf6mlug120km, f3) == 40, "layout of `(u64, string, string, string)`");
_Static_assert(sizeof(gm_tqlnn8huvv6vj) == 120 && _Alignof(gm_tqlnn8huvv6vj) == 8 && offsetof(gm_tqlnn8huvv6vj, f0) == 0 && offsetof(gm_tqlnn8huvv6vj, f1) == 16 && offsetof(gm_tqlnn8huvv6vj, f2) == 24 && offsetof(gm_tqlnn8huvv6vj, f3) == 40 && offsetof(gm_tqlnn8huvv6vj, f4) == 56 && offsetof(gm_tqlnn8huvv6vj, f5) == 72 && offsetof(gm_tqlnn8huvv6vj, f6) == 88 && offsetof(gm_tqlnn8huvv6vj, f7) == 104, "layout of `(string, u64, string, string, string, string, string, string)`");
_Static_assert(sizeof(gm_tr4ummvbupakb) == 64 && _Alignof(gm_tr4ummvbupakb) == 8 && offsetof(gm_tr4ummvbupakb, f0) == 0 && offsetof(gm_tr4ummvbupakb, f1) == 16 && offsetof(gm_tr4ummvbupakb, f2) == 24 && offsetof(gm_tr4ummvbupakb, f3) == 32 && offsetof(gm_tr4ummvbupakb, f4) == 48 && offsetof(gm_tr4ummvbupakb, f5) == 56, "layout of `(string, u64, u64, string, u64, u64)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tttl9nsdo1iu6) == 56 && _Alignof(gm_tttl9nsdo1iu6) == 8 && offsetof(gm_tttl9nsdo1iu6, f0) == 0 && offsetof(gm_tttl9nsdo1iu6, f1) == 16 && offsetof(gm_tttl9nsdo1iu6, f2) == 32 && offsetof(gm_tttl9nsdo1iu6, f3) == 48, "layout of `(string, string, string, u64)`");
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_ti1pf1a08scv7 f2; gm_ti1pf1a08scv7 f3; gm_ti1pf1a08scv7 f4; gm_tfelsjno68fuc f5; } gm_t05a3p88ke8rv;
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t8ta482bl6be0) == 48 && _Alignof(gm_t8ta482bl6be0) == 8 && offsetof(gm_t8ta482bl6be0, f0) == 0 && offsetof(gm_t8ta482bl6be0, f1) == 8, "layout of `(usize, FieldDef)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tfelsjno68fuc) == 64 && _Alignof(gm_tfelsjno68fuc) == 8 && offsetof(gm_tfelsjno68fuc, f0) == 0, "layout of `Namer`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_t05a3p88ke8rv) == 336 && _Alignof(gm_t05a3p88ke8rv) == 8 && offsetof(gm_t05a3p88ke8rv, f0) == 0 && offsetof(gm_t05a3p88ke8rv, f1) == 40 && offsetof(gm_t05a3p88ke8rv, f2) == 80 && offsetof(gm_t05a3p88ke8rv, f3) == 144 && offsetof(gm_t05a3p88ke8rv, f4) == 208 && offsetof(gm_t05a3p88ke8rv, f5) == 272, "layout of `Helpers`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbil905j7kv47 f2; } gm_tn8h8p6g79tcs;
_Static_assert(sizeof(gm_tn8h8p6g79tcs) == 72 && _Alignof(gm_tn8h8p6g79tcs) == 8 && offsetof(gm_tn8h8p6g79tcs, f0) == 0 && offsetof(gm_tn8h8p6g79tcs, f1) == 16 && offsetof(gm_tn8h8p6g79tcs, f2) == 24, "layout of `VariantDef`");
typedef struct { uint64_t f0; gm_tn8h8p6g79tcs f1; } gm_tr07c0cocqm1g;
_Static_assert(sizeof(gm_tr07c0cocqm1g) == 80 && _Alignof(gm_tr07c0cocqm1g) == 8 && offsetof(gm_tr07c0cocqm1g, f0) == 0 && offsetof(gm_tr07c0cocqm1g, f1) == 8, "layout of `(usize, VariantDef)`");
struct gm_fr_bytewise_eq_e8jgutj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_declare_helper_k8mi0a4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_define_helper_c1utd1n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jckt05t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qsq36pn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_6fpg3f1 {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_eq_fn_5udvcnu {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* b */
    gm_tpautr4br7h3l l39; /* sd */
    gm_t0mglksrkfa5e l46; /* fd */
    gm_tn8h8p6g79tcs l55; /* v */
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_hashed_q7ujvr3 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_b1hf3tu_5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_format_1amnh72 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_39snre1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4hhihlj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4vhei55 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5f2vpdc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8n626pi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8nj2557 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8to6k7q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9m5qmr2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_edav5jt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gb99gk9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ktdadb7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l1ii34d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lovbvbi {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_me0dr2l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pkralb0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_spqp8qq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_ho247d9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_elems_7gnr39c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_hash_fn_nlk82uj {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* b */
    gm_tpautr4br7h3l l26; /* sd */
    gm_t0mglksrkfa5e l32; /* fd */
    gm_tn8h8p6g79tcs l40; /* var */
    gm_b16_8 ret;
};
struct gm_fr_hash_map_m04clhi {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_tl7apid {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_scalar_pt0pjre {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_hash_step_ari7fns {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_hat_v2ribpn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_helper_name_fob48de {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_hptr_pggno2s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_key_eq_td9pjmr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_nkn0rq8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_keyed_h72lrop {
    gm_frame h;
    gm_b16_8 ret;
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
struct gm_fr_less_fn_64um0ab {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* b */
    gm_tpautr4br7h3l l38; /* sd */
    gm_b16_8 ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_new_helpers_4q783cn {
    gm_frame h;
    gm_t05a3p88ke8rv ret;
};
struct gm_fr_new_namer_5q88o9g {
    gm_frame h;
    gm_tfelsjno68fuc ret;
};
struct gm_fr_offsets_eh6vfle {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_put_po09vud {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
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
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_write_02vfkkj {
    gm_frame h;
    gm_tqf6mlug120km l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_1nu8a92 {
    gm_frame h;
    gm_tb25k8sv3k7o0 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_1rmqphg {
    gm_frame h;
    gm_tqlnn8huvv6vj l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_2tci68e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_3dt57mn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_3hhkjr4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_4hbbgbv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_58o65pm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_5ahb23t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_6kr13cv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_6mf68dr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_73v5eq2 {
    gm_frame h;
    gm_t0uuhaljsf410 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_7ac1l11 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_8tfqc0p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_96p75mj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_9miuese {
    gm_frame h;
    gm_tud7oovfvnf43 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_aakaioo {
    gm_frame h;
    gm_tr4ummvbupakb l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_aaqg4k2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_b408i1i {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_bjaiklv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_decimal_ke367ab {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_b0_1 ret;
};
struct gm_fr_write_g8s807k {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_hdvvjbk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_ho6u1fd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_jfl63ic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_jrf40pg {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_k3rmfu9 {
    gm_frame h;
    gm_tif3elqk01bdl l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_k88klp2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_k9lbjqb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_kr2ul8v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_leijs0t {
    gm_frame h;
    gm_thddbqb6snabm l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_lsehbqb {
    gm_frame h;
    gm_t0uuhaljsf410 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_ltl9pvt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_mqnjq6o {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_nh6cujt {
    gm_frame h;
    gm_tftksr4op114e l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_nicu7f6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_nohcb2r {
    gm_frame h;
    gm_tq3m5qgvkpje8 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_obt166k {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_ofdklj8 {
    gm_frame h;
    gm_t6c76nbhjmr4q l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_ohsle4r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_q1ni37m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_qemkfgh {
    gm_frame h;
    gm_tr4ummvbupakb l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_qvj9qj9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_rda2bcd {
    gm_frame h;
    gm_thddbqb6snabm l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_rv5erhl {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_sbsltkj {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_smkeprb {
    gm_frame h;
    gm_tttl9nsdo1iu6 l1; /* args */
    gm_b0_1 ret;
};
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb2nno7n67r(const uint8_t *a, const uint8_t *b);
inline bool gm_eqvs1pd373b1(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void * gm_f_adt_of_gej99vn(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_bytewise_eq_e8jgutj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_bytewise_eq_e8jgutj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_declare_helper_k8mi0a4(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) gm_b16_8 gm_f_declare_helper_k8mi0a4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) gm_b0_1 gm_f_define_helper_c1utd1n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_define_helper_c1utd1n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jckt05t(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qsq36pn(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_6fpg3f1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_6fpg3f1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_eq_fn_5udvcnu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_eq_fn_5udvcnu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_q7ujvr3(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_5(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1amnh72(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1amnh72_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_39snre1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_39snre1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4hhihlj(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4hhihlj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4vhei55(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4vhei55_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5f2vpdc(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5f2vpdc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8nj2557(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8nj2557_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8to6k7q(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8to6k7q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9m5qmr2(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9m5qmr2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_edav5jt(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_edav5jt_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gb99gk9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gb99gk9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktdadb7(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktdadb7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l1ii34d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l1ii34d_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lovbvbi(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lovbvbi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_me0dr2l(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_me0dr2l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkralb0(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkralb0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_spqp8qq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_spqp8qq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_get_gnmase9(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ho247d9(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ho247d9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_elems_7gnr39c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_elems_7gnr39c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_fn_nlk82uj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_fn_nlk82uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_hash_map_m04clhi(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_m04clhi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_tl7apid(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_tl7apid_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_scalar_pt0pjre(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_hash_scalar_pt0pjre_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_step_ari7fns(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_step_ari7fns_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_text_4aekv10(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_text_4aekv10_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_hat_v2ribpn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_hat_v2ribpn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_helper_name_fob48de(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_helper_name_fob48de_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hptr_pggno2s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hptr_pggno2s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_keyed_h72lrop(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_keyed_h72lrop_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_kind_ghvav22(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_less_fn_64um0ab(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_less_fn_64um0ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) void gm_f_new_helpers_4q783cn(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_new_helpers_4q783cn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_namer_5q88o9g(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_namer_5q88o9g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_po09vud(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_po09vud_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) void gm_f_repr_53quqki(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_repr_53quqki_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_unique_fba8sj3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_unique_fba8sj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_02vfkkj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_02vfkkj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_1nu8a92(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_1nu8a92_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_1rmqphg(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_1rmqphg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_244mpa1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_244mpa1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2tci68e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2tci68e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_2venbiq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_2venbiq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3dt57mn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3dt57mn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3hhkjr4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3hhkjr4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_4hbbgbv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_4hbbgbv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_58o65pm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_58o65pm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5ahb23t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5ahb23t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_5qef5td(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_5qef5td_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6kr13cv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6kr13cv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6mf68dr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6mf68dr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_73v5eq2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_73v5eq2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_7ac1l11(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_7ac1l11_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_8tfqc0p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_8tfqc0p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_96p75mj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_96p75mj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_9bp3v08(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_9bp3v08_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_9miuese(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_9miuese_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_aakaioo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_aakaioo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_aaqg4k2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_aaqg4k2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_b408i1i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_b408i1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_bjaiklv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_bjaiklv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_f98j2rj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_f98j2rj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_fileu9p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_fileu9p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_fm93v7a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_fm93v7a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_fp54odu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_fp54odu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g8s807k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g8s807k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_gep7hou(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_gep7hou_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_h5odjfj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_h5odjfj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hcqbjle(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hcqbjle_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_hdvvjbk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_hdvvjbk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hndtg2g(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hndtg2g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ho6u1fd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ho6u1fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hqo1u7h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hqo1u7h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jfl63ic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jfl63ic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jrf40pg(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jrf40pg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_k3rmfu9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_k3rmfu9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_k88klp2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_k88klp2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_k9lbjqb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_k9lbjqb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kr2ul8v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kr2ul8v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_leijs0t(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_leijs0t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_lsehbqb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_lsehbqb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ltl9pvt(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ltl9pvt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mqnjq6o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mqnjq6o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nh6cujt(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nh6cujt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nicu7f6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nicu7f6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nohcb2r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nohcb2r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_obt166k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_obt166k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oepvt6a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oepvt6a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ofdklj8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ofdklj8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ohsle4r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ohsle4r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_p233iie(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_p233iie_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_pnupeh3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_pnupeh3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_q1ni37m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_q1ni37m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qemkfgh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qemkfgh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qvj9qj9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qvj9qj9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rda2bcd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rda2bcd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rv5erhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rv5erhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_s3v41br(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_s3v41br_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_sbsltkj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_sbsltkj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_smkeprb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_smkeprb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_tcum69p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_tcum69p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_utv5vam(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_utv5vam_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h);
extern const uint8_t gm_s0si75ormd2gn[15];
extern const uint8_t gm_s1g2rkhcikvcj[26];
extern const uint8_t gm_s1jaan454qth6[19];
extern const uint8_t gm_s2dqrde139lmj[116];
extern const uint8_t gm_s2gasbe9l6j77[33];
extern const uint8_t gm_s2gc3ifijtskd[70];
extern const uint8_t gm_s2gckjtbn826k[7];
extern const uint8_t gm_s44ek1gecbajs[7];
extern const uint8_t gm_s4dkg167psqqv[46];
extern const uint8_t gm_s4fips0vo4jt3[8];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s50pmptf3idds[2];
extern const uint8_t gm_s5a75jn8pgi3q[115];
extern const uint8_t gm_s6l05ht8j7sia[50];
extern const uint8_t gm_s81r46mpa8ra9[29];
extern const uint8_t gm_s8lcpo4j0pfs1[5];
extern const uint8_t gm_s8o02uqif44j4[112];
extern const uint8_t gm_s929lennfd3g6[5];
extern const uint8_t gm_s99clmuhr185q[115];
extern const uint8_t gm_s9hf7095lm0g2[46];
extern const uint8_t gm_s9iu5gsqog7uc[5];
extern const uint8_t gm_s9qv939r7cv21[88];
extern const uint8_t gm_sa6br7uea4stj[69];
extern const uint8_t gm_sa8vf0vlkso00[30];
extern const uint8_t gm_sabb7bj5mv3n1[55];
extern const uint8_t gm_saboia5lj6k59[43];
extern const uint8_t gm_sb1skofqksjcc[16];
extern const uint8_t gm_sbbd5pf6q1pg0[36];
extern const uint8_t gm_sc2vklhcn26s8[20];
extern const uint8_t gm_sc758i4r41ge5[128];
extern const uint8_t gm_sciq0a78hirud[25];
extern const uint8_t gm_sd667aplubiqu[34];
extern const uint8_t gm_sd9rifcbfjeai[23];
extern const uint8_t gm_sdori1qhqiv1t[42];
extern const uint8_t gm_sdtg1f90mb3ek[44];
extern const uint8_t gm_sdvlseva8qvl4[77];
extern const uint8_t gm_seb1p7qlbq9p0[39];
extern const uint8_t gm_seefsbidjvdu0[37];
extern const uint8_t gm_sel1fj24qk32p[15];
extern const uint8_t gm_sfftb05vrc1qn[81];
extern const uint8_t gm_sfirulsohnj91[41];
extern const uint8_t gm_sfm0hseeqersg[25];
extern const uint8_t gm_sfocmetde6c9f[26];
extern const uint8_t gm_sfpbhobv3f9e4[23];
extern const uint8_t gm_sgdvb6gobbii2[8];
extern const uint8_t gm_sge6a56sqn6kj[21];
extern const uint8_t gm_sgp994oe5b2ne[123];
extern const uint8_t gm_sgrtfciq340r4[42];
extern const uint8_t gm_shm5oj4temhh6[33];
extern const uint8_t gm_shmmkvp83pr05[18];
extern const uint8_t gm_shn8mjp9kc2n2[9];
extern const uint8_t gm_siblunnp4nahm[10];
extern const uint8_t gm_sihsae37m31pr[15];
extern const uint8_t gm_sikpqtja8pqpv[3];
extern const uint8_t gm_sjkh8tfs2ljr9[33];
extern const uint8_t gm_skets70bmo3ur[176];
extern const uint8_t gm_skqca6hfr9kpi[30];
extern const uint8_t gm_sl5h9isb3bijl[5];
extern const uint8_t gm_sl6pi8la5phb6[20];
extern const uint8_t gm_slq0l63qf1dvs[11];
extern const uint8_t gm_smnfu5n5pum1l[2];
extern const uint8_t gm_sn87kk18o0rc0[53];
extern const uint8_t gm_snh4bqal7ilnv[55];
extern const uint8_t gm_snst06bp2i1vp[23];
extern const uint8_t gm_so0fjssal2up1[45];
extern const uint8_t gm_so78814tnt5g5[2];
extern const uint8_t gm_sog2vuuvk361m[22];
extern const uint8_t gm_sopln0aep28du[47];
extern const uint8_t gm_sor8flejv9lfq[67];
extern const uint8_t gm_sorc6ciip4ja7[51];
extern const uint8_t gm_sp2m434o2c1ha[3];
extern const uint8_t gm_sp8h6qkr4b6hg[12];
extern const uint8_t gm_spk7me42st6ce[44];
extern const uint8_t gm_spqsghvh824ch[50];
extern const uint8_t gm_sqerh8lgnvhfj[58];
extern const uint8_t gm_sqg1k42secsds[29];
extern const uint8_t gm_sqg70d5uem21e[35];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srckg9scnip7e8g[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ss7r3ipjqt74o[62];
extern const uint8_t gm_ssdi9g220if8h[2];
extern const uint8_t gm_ssgtj603shv6h[46];
extern const uint8_t gm_ssq6je69stptv[114];
extern const uint8_t gm_stafskn6bv24f[2];
extern const uint8_t gm_statg339o37k1[42];
extern const uint8_t gm_sttjufsdc5704[7];
extern const uint8_t gm_sud3q9fhrtrgs[116];
extern const uint8_t gm_sud4o49sgtb17[28];
extern const uint8_t gm_sueu6j10ivm5f[41];
extern const uint8_t gm_sug64ltbhov0m[19];
extern const uint8_t gm_sup5ecv5jiqbn[119];
extern const uint8_t gm_suqqp23fdh2ff[6];
extern const uint8_t gm_surrjo1qo53mh[3];
extern const uint8_t gm_sv44jtv8t2k3l[81];
extern const uint8_t gm_svkrgqfhch293[8];
extern const gm_tmpl gm_tpl0djpliea0o38;
extern const gm_tmpl gm_tpl0s5pedus6lo1;
extern const gm_tmpl gm_tpl1jgkoe8u9299;
extern const gm_tmpl gm_tpl2aofg9dsfuds;
extern const gm_tmpl gm_tpl2fh423sp4pd0;
extern const gm_tmpl gm_tpl3kt8q9c3ih5v;
extern const gm_tmpl gm_tpl3n4tjpl0d8tk;
extern const gm_tmpl gm_tpl3ttr7njhqa54;
extern const gm_tmpl gm_tpl444untmuvpno;
extern const gm_tmpl gm_tpl4da5g6o10ghc;
extern const gm_tmpl gm_tpl4dq73nmettt5;
extern const gm_tmpl gm_tpl4q85bhnvebi6;
extern const gm_tmpl gm_tpl59iq1fkasntv;
extern const gm_tmpl gm_tpl5bktimg3r1ni;
extern const gm_tmpl gm_tpl5svfna5ij5ui;
extern const gm_tmpl gm_tpl8f6cfe0d46ku;
extern const gm_tmpl gm_tpl9s09hqjpb581;
extern const gm_tmpl gm_tplakqm038i3loo;
extern const gm_tmpl gm_tplaljstchd88ft;
extern const gm_tmpl gm_tplbhr53qk9g6ch;
extern const gm_tmpl gm_tplc5cre0uqposd;
extern const gm_tmpl gm_tplcqfaq9vjn7hh;
extern const gm_tmpl gm_tpld6misug1qmlv;
extern const gm_tmpl gm_tpldmf341p6a4v3;
extern const gm_tmpl gm_tpleb7ph7fjnlbm;
extern const gm_tmpl gm_tplei8v65ors6jc;
extern const gm_tmpl gm_tplfc7pk3lpk6ih;
extern const gm_tmpl gm_tplfeqb8rpdovoi;
extern const gm_tmpl gm_tplg21rd4as3ph6;
extern const gm_tmpl gm_tplg9fiebfrg07k;
extern const gm_tmpl gm_tplh0kdp5708tgq;
extern const gm_tmpl gm_tplhq496kul059l;
extern const gm_tmpl gm_tplhrko1gs9n6tk;
extern const gm_tmpl gm_tpljepepmhj12uk;
extern const gm_tmpl gm_tpljp04bm7luf3o;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplkg3pomogcrsa;
extern const gm_tmpl gm_tplm511o9lpn0tb;
extern const gm_tmpl gm_tplm6qp3tlbq28j;
extern const gm_tmpl gm_tplmh3jfplam66u;
extern const gm_tmpl gm_tplmo458jpb0n1e;
extern const gm_tmpl gm_tplmurfi7rvdamc;
extern const gm_tmpl gm_tpln8ual3f7nvfq;
extern const gm_tmpl gm_tplncqge1lihp58;
extern const gm_tmpl gm_tplne0l0lciidvr;
extern const gm_tmpl gm_tplp7r8om0fn81o;
extern const gm_tmpl gm_tplprl3f63vi5u6;
extern const gm_tmpl gm_tplqd2g84l5ne39;
extern const gm_tmpl gm_tplr9mrmvfj4528;
extern const gm_tmpl gm_tplrfgga66o3g9j;
extern const gm_tmpl gm_tplsfvmvc84j85p;
extern const gm_tmpl gm_tplshk2l4vr6fa3;
extern const gm_tmpl gm_tplsprcf029gsqc;
extern const gm_tmpl gm_tplstvathjp5opl;
extern const gm_tmpl gm_tpltj7umjd53udq;
extern const gm_tmpl gm_tplu03n8r1ga123;
extern const gm_tmpl gm_tplu0rdj3ds7u0l;
extern const gm_tmpl gm_tpluc8r0n3peqad;
extern const gm_tmpl gm_tplujib2v17rmil;
extern const gm_tmpl gm_tplv5b4msneucvg;
extern const gm_tmpl gm_tplver5rcnpckae;
extern const gm_tmpl gm_tplvm3qupt9dved;
extern const gm_tmpl gm_tplvq03d5skib28;
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b) {
    return (a[0] != 0) == (b[0] != 0);
}
inline bool gm_eqb2nno7n67r(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eqvs1pd373b1(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq929lennfd3(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eqb2nno7n67r(a + 8, b + 8)) return false;
    return true;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jckt05t(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jckt05t F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qsq36pn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qsq36pn F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_6fpg3f1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_entry_6fpg3f1 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_b16_8 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 557u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_q7ujvr3(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 24) + 8);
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
        gm_b0_1 t29 = gm_f_grow_ho247d9((void *)NULL, cx, NULL, t28);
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
        uint32_t t63 = gm_l1;
        gm_b16_8 t64 = gm_l2;
        gm_tiilmfd16v3fc t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_6fpg3f1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_entry_6fpg3f1 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_b16_8 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 557u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_q7ujvr3(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 24) + 8);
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
        gm_b0_1 t29 = gm_f_grow_ho247d9_sso7d0d((void *)NULL, cx, NULL, t28);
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
        uint32_t t63 = gm_l1;
        gm_b16_8 t64 = gm_l2;
        gm_tiilmfd16v3fc t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_q7ujvr3(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_q7ujvr3 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_5(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_5 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_39snre1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_39snre1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_suqqp23fdh2ff));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3ttr7njhqa54), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_39snre1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_39snre1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_suqqp23fdh2ff));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3ttr7njhqa54), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4hhihlj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4hhihlj F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_seb1p7qlbq9p0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpleb7ph7fjnlbm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4hhihlj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4hhihlj F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_seb1p7qlbq9p0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpleb7ph7fjnlbm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4vhei55(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_4vhei55 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8lcpo4j0pfs1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpld6misug1qmlv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4vhei55_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_4vhei55 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8lcpo4j0pfs1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpld6misug1qmlv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5f2vpdc(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5f2vpdc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sopln0aep28du));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(46));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpluc8r0n3peqad), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5f2vpdc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5f2vpdc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sopln0aep28du));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(46));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpluc8r0n3peqad), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_8n626pi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(4));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplei8v65ors6jc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_8n626pi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(4));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplei8v65ors6jc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8nj2557(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8nj2557 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4fips0vo4jt3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4dq73nmettt5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8nj2557_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8nj2557 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4fips0vo4jt3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4dq73nmettt5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8to6k7q(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_8to6k7q F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdori1qhqiv1t));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplu0rdj3ds7u0l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8to6k7q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_8to6k7q F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdori1qhqiv1t));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplu0rdj3ds7u0l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9m5qmr2(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9m5qmr2 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svkrgqfhch293));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsfvmvc84j85p), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9m5qmr2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9m5qmr2 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svkrgqfhch293));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsfvmvc84j85p), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_edav5jt(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_edav5jt F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sihsae37m31pr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqd2g84l5ne39), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_edav5jt_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_edav5jt F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sihsae37m31pr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqd2g84l5ne39), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gb99gk9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gb99gk9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sttjufsdc5704));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl444untmuvpno), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gb99gk9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gb99gk9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sttjufsdc5704));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl444untmuvpno), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktdadb7(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ktdadb7 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sc2vklhcn26s8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsprcf029gsqc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktdadb7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ktdadb7 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sc2vklhcn26s8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsprcf029gsqc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l1ii34d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l1ii34d F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sd667aplubiqu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplc5cre0uqposd), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l1ii34d_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l1ii34d F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sd667aplubiqu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplc5cre0uqposd), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lovbvbi(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lovbvbi F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqg1k42secsds));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(28));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplg21rd4as3ph6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lovbvbi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lovbvbi F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqg1k42secsds));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(28));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplg21rd4as3ph6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_me0dr2l(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_me0dr2l F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfocmetde6c9f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplr9mrmvfj4528), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_me0dr2l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_me0dr2l F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfocmetde6c9f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplr9mrmvfj4528), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkralb0(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_pkralb0 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2gckjtbn826k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4da5g6o10ghc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pkralb0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_pkralb0 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2gckjtbn826k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4da5g6o10ghc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_spqp8qq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_spqp8qq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spk7me42st6ce));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(43));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu03n8r1ga123), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_spqp8qq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_spqp8qq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spk7me42st6ce));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(43));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu03n8r1ga123), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ho247d9(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_ho247d9 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_5));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ho247d9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_ho247d9 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_5));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_m04clhi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_m04clhi F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_jckt05t();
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
inline __attribute__((aligned(4))) void gm_f_hash_map_tl7apid_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_tl7apid F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_qsq36pn();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_helper_name_fob48de(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_helper_name_fob48de F;
    void * gm_l0; /* h */
    void * gm_l1; /* ty */
    gm_b16_8 gm_l2; /* kind */
    gm_t88rcucg1b7uk gm_l3; /* t */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 272);
    gm_b16_8 t4 = gm_l2;
    gm_tnpifv20irnph t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
    gm_b16_8 t6 = gm_f_format_39snre1((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    void * t8 = gm_l1;
    gm_t88rcucg1b7uk t9 = gm_l3;
    gm_b16_8 t10 = gm_f_show_5qbi623((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t11 = gm_f_keyed_h72lrop((void *)NULL, cx, NULL, t3, t7, t10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_helper_name_fob48de_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_helper_name_fob48de F;
    void * gm_l0; /* h */
    void * gm_l1; /* ty */
    gm_b16_8 gm_l2; /* kind */
    gm_t88rcucg1b7uk gm_l3; /* t */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 272);
    gm_b16_8 t4 = gm_l2;
    gm_tnpifv20irnph t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
    gm_b16_8 t6 = gm_f_format_39snre1_sso7d0d((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    void * t8 = gm_l1;
    gm_t88rcucg1b7uk t9 = gm_l3;
    gm_b16_8 t10 = gm_f_show_5qbi623_sso7d0d((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t11 = gm_f_keyed_h72lrop_sso7d0d((void *)NULL, cx, NULL, t3, t7, t10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hptr_pggno2s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_hptr_pggno2s F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l1; /* v */
    GM_STACK_CHECK(&F, 177u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l2;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 1224));
    if (t3) {
        gm_b16_8 t4 = gm_l1;
        gm_tnpifv20irnph t5;
        GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
        gm_b16_8 t6 = gm_f_format_4vhei55((void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
        gm_l2 = t7;
    } else {
        gm_b16_8 t8 = gm_l1;
        gm_l2 = t8;
    }
    gm_b16_8 t9 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hptr_pggno2s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_hptr_pggno2s F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l1; /* v */
    GM_STACK_CHECK(&F, 177u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l2;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 1224));
    if (t3) {
        gm_b16_8 t4 = gm_l1;
        gm_tnpifv20irnph t5;
        GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
        gm_b16_8 t6 = gm_f_format_4vhei55_sso7d0d((void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
        gm_l2 = t7;
    } else {
        gm_b16_8 t8 = gm_l1;
        gm_l2 = t8;
    }
    gm_b16_8 t9 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_keyed_h72lrop(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_keyed_h72lrop F;
    void * gm_l0; /* n */
    gm_b16_8 gm_l1; /* prefix */
    gm_b16_8 gm_l2; /* key */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_b16_8 t5 = gm_f_hash_text_4aekv10((void *)NULL, cx, NULL, t4, ((uint64_t)10ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b16_8 t7 = gm_f_format_8n626pi((void *)NULL, cx, NULL, &t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b16_8 t9 = gm_f_unique_fba8sj3((void *)NULL, cx, NULL, t2, t8);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_keyed_h72lrop_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_keyed_h72lrop F;
    void * gm_l0; /* n */
    gm_b16_8 gm_l1; /* prefix */
    gm_b16_8 gm_l2; /* key */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_b16_8 t5 = gm_f_hash_text_4aekv10_sso7d0d((void *)NULL, cx, NULL, t4, ((uint64_t)10ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b16_8 t7 = gm_f_format_8n626pi_sso7d0d((void *)NULL, cx, NULL, &t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b16_8 t9 = gm_f_unique_fba8sj3_sso7d0d((void *)NULL, cx, NULL, t2, t8);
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
inline __attribute__((aligned(4))) void gm_f_new_namer_5q88o9g(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_namer_5q88o9g F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_ti1pf1a08scv7 t2;
    gm_f_hash_map_m04clhi((void *)&t2, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tfelsjno68fuc *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_new_namer_5q88o9g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_namer_5q88o9g F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_ti1pf1a08scv7 t2;
    gm_f_hash_map_m04clhi_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tfelsjno68fuc *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_po09vud(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_put_po09vud F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_b16_8 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_f_entry_6fpg3f1((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_b16_8 t7 = gm_l2;
        GM_ST(gm_b16_8, ((uint8_t *)t6), t7);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_po09vud_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_put_po09vud F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_b16_8 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_f_entry_6fpg3f1_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_b16_8 t7 = gm_l2;
        GM_ST(gm_b16_8, ((uint8_t *)t6), t7);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_02vfkkj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_02vfkkj F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2gc3ifijtskd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(69));
    gm_b0_1 t4 = gm_f_write_gep7hou((void *)NULL, cx, NULL, t2, &(*(gm_tqf6mlug120km *)((uint8_t *)a1)), ((void *)&gm_tplg9fiebfrg07k), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_02vfkkj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_02vfkkj F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2gc3ifijtskd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(69));
    gm_b0_1 t4 = gm_f_write_gep7hou_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tqf6mlug120km *)((uint8_t *)a1)), ((void *)&gm_tplg9fiebfrg07k), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_1nu8a92(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_1nu8a92 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn87kk18o0rc0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b0_1 t4 = gm_f_write_utv5vam((void *)NULL, cx, NULL, t2, &(*(gm_tb25k8sv3k7o0 *)((uint8_t *)a1)), ((void *)&gm_tplkg3pomogcrsa), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_1nu8a92_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_1nu8a92 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn87kk18o0rc0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b0_1 t4 = gm_f_write_utv5vam_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tb25k8sv3k7o0 *)((uint8_t *)a1)), ((void *)&gm_tplkg3pomogcrsa), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_1rmqphg(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_1rmqphg F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9hf7095lm0g2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b0_1 t4 = gm_f_write_hcqbjle((void *)NULL, cx, NULL, t2, &(*(gm_tqlnn8huvv6vj *)((uint8_t *)a1)), ((void *)&gm_tpl59iq1fkasntv), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_1rmqphg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_1rmqphg F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9hf7095lm0g2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b0_1 t4 = gm_f_write_hcqbjle_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tqlnn8huvv6vj *)((uint8_t *)a1)), ((void *)&gm_tpl59iq1fkasntv), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2tci68e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_2tci68e F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1g2rkhcikvcj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b0_1 t4 = gm_f_write_2venbiq((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl2aofg9dsfuds), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2tci68e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_2tci68e F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1g2rkhcikvcj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b0_1 t4 = gm_f_write_2venbiq_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl2aofg9dsfuds), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3dt57mn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_write_3dt57mn F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ss7r3ipjqt74o));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(61));
    gm_b0_1 t5 = gm_f_write_fileu9p((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplfc7pk3lpk6ih), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3dt57mn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_write_3dt57mn F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ss7r3ipjqt74o));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(61));
    gm_b0_1 t5 = gm_f_write_fileu9p_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplfc7pk3lpk6ih), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3hhkjr4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_3hhkjr4 F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spqsghvh824ch));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_b0_1 t4 = gm_f_write_oepvt6a((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplakqm038i3loo), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3hhkjr4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_3hhkjr4 F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spqsghvh824ch));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_b0_1 t4 = gm_f_write_oepvt6a_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplakqm038i3loo), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_4hbbgbv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_4hbbgbv F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s5a75jn8pgi3q));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(114));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl3n4tjpl0d8tk), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_4hbbgbv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_4hbbgbv F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s5a75jn8pgi3q));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(114));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl3n4tjpl0d8tk), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_58o65pm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_58o65pm F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ssq6je69stptv));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(113));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl5bktimg3r1ni), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_58o65pm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_58o65pm F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ssq6je69stptv));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(113));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl5bktimg3r1ni), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5ahb23t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_5ahb23t F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sb1skofqksjcc));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(15));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplh0kdp5708tgq), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5ahb23t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_5ahb23t F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sb1skofqksjcc));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(15));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplh0kdp5708tgq), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6kr13cv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_6kr13cv F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s99clmuhr185q));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(114));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplv5b4msneucvg), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6kr13cv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_6kr13cv F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s99clmuhr185q));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(114));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplv5b4msneucvg), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6mf68dr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_6mf68dr F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s2dqrde139lmj));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(115));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpljepepmhj12uk), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6mf68dr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_6mf68dr F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s2dqrde139lmj));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(115));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpljepepmhj12uk), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_73v5eq2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_73v5eq2 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdtg1f90mb3ek));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(43));
    gm_b0_1 t4 = gm_f_write_tcum69p((void *)NULL, cx, NULL, t2, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a1)), ((void *)&gm_tpljp04bm7luf3o), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_73v5eq2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_73v5eq2 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdtg1f90mb3ek));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(43));
    gm_b0_1 t4 = gm_f_write_tcum69p_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a1)), ((void *)&gm_tpljp04bm7luf3o), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_7ac1l11(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_7ac1l11 F;
    void * gm_l0; /* l */
    gm_tgbgti82mf879 gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8o02uqif44j4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(111));
    gm_b0_1 t4 = gm_f_write_hndtg2g((void *)NULL, cx, NULL, t2, &(*(gm_tgbgti82mf879 *)((uint8_t *)a1)), ((void *)&gm_tpl8f6cfe0d46ku), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_7ac1l11_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_7ac1l11 F;
    void * gm_l0; /* l */
    gm_tgbgti82mf879 gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8o02uqif44j4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(111));
    gm_b0_1 t4 = gm_f_write_hndtg2g_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tgbgti82mf879 *)((uint8_t *)a1)), ((void *)&gm_tpl8f6cfe0d46ku), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_8tfqc0p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_write_8tfqc0p F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sa6br7uea4stj));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(68));
    gm_b0_1 t5 = gm_f_write_fileu9p((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplshk2l4vr6fa3), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_8tfqc0p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_write_8tfqc0p F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sa6br7uea4stj));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(68));
    gm_b0_1 t5 = gm_f_write_fileu9p_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplshk2l4vr6fa3), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_96p75mj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_96p75mj F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sog2vuuvk361m));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(21));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl2fh423sp4pd0), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_96p75mj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_96p75mj F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sog2vuuvk361m));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(21));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl2fh423sp4pd0), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_9miuese(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_9miuese F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgrtfciq340r4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(41));
    gm_b0_1 t4 = gm_f_write_fm93v7a((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tplfeqb8rpdovoi), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_9miuese_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_9miuese F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgrtfciq340r4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(41));
    gm_b0_1 t4 = gm_f_write_fm93v7a_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tplfeqb8rpdovoi), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_aakaioo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_aakaioo F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc758i4r41ge5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(127));
    gm_b0_1 t4 = gm_f_write_fp54odu((void *)NULL, cx, NULL, t2, &(*(gm_tr4ummvbupakb *)((uint8_t *)a1)), ((void *)&gm_tpl9s09hqjpb581), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_aakaioo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_aakaioo F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc758i4r41ge5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(127));
    gm_b0_1 t4 = gm_f_write_fp54odu_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tr4ummvbupakb *)((uint8_t *)a1)), ((void *)&gm_tpl9s09hqjpb581), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_aaqg4k2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_aaqg4k2 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sgdvb6gobbii2));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(7));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplmurfi7rvdamc), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_aaqg4k2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_aaqg4k2 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sgdvb6gobbii2));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(7));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplmurfi7rvdamc), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_b408i1i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_b408i1i F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ssgtj603shv6h));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(45));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplver5rcnpckae), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_b408i1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_b408i1i F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ssgtj603shv6h));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(45));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplver5rcnpckae), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_bjaiklv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_bjaiklv F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sa8vf0vlkso00));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(29));
    gm_b0_1 t5 = gm_f_write_5qef5td((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplhrko1gs9n6tk), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_bjaiklv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_bjaiklv F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sa8vf0vlkso00));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(29));
    gm_b0_1 t5 = gm_f_write_5qef5td_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplhrko1gs9n6tk), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g8s807k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_g8s807k F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snh4bqal7ilnv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b0_1 t4 = gm_f_write_oepvt6a((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tpl0s5pedus6lo1), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g8s807k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_g8s807k F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snh4bqal7ilnv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b0_1 t4 = gm_f_write_oepvt6a_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tpl0s5pedus6lo1), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_hdvvjbk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_hdvvjbk F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4dkg167psqqv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b0_1 t4 = gm_f_write_oepvt6a((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplaljstchd88ft), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_hdvvjbk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_hdvvjbk F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4dkg167psqqv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b0_1 t4 = gm_f_write_oepvt6a_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplaljstchd88ft), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ho6u1fd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_ho6u1fd F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sorc6ciip4ja7));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(50));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpltj7umjd53udq), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ho6u1fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_ho6u1fd F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sorc6ciip4ja7));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(50));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpltj7umjd53udq), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jfl63ic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_jfl63ic F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s0si75ormd2gn));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(14));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplvm3qupt9dved), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jfl63ic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_jfl63ic F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s0si75ormd2gn));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(14));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplvm3qupt9dved), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jrf40pg(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_jrf40pg F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sud4o49sgtb17));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b0_1 t4 = gm_f_write_s3v41br((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpl5svfna5ij5ui), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jrf40pg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_jrf40pg F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sud4o49sgtb17));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b0_1 t4 = gm_f_write_s3v41br_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpl5svfna5ij5ui), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_k3rmfu9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_k3rmfu9 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfirulsohnj91));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b0_1 t4 = gm_f_write_h5odjfj((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tpl1jgkoe8u9299), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_k3rmfu9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_k3rmfu9 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfirulsohnj91));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b0_1 t4 = gm_f_write_h5odjfj_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tpl1jgkoe8u9299), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_k88klp2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_write_k88klp2 F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sdvlseva8qvl4));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(76));
    gm_b0_1 t5 = gm_f_write_fileu9p((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplcqfaq9vjn7hh), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_k88klp2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_write_k88klp2 F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sdvlseva8qvl4));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(76));
    gm_b0_1 t5 = gm_f_write_fileu9p_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplcqfaq9vjn7hh), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_k9lbjqb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_k9lbjqb F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sfftb05vrc1qn));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(80));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplvq03d5skib28), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_k9lbjqb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_k9lbjqb F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sfftb05vrc1qn));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(80));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplvq03d5skib28), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kr2ul8v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_kr2ul8v F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sud3q9fhrtrgs));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(115));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplp7r8om0fn81o), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kr2ul8v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_kr2ul8v F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sud3q9fhrtrgs));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(115));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplp7r8om0fn81o), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_leijs0t(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_leijs0t F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sueu6j10ivm5f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b0_1 t4 = gm_f_write_f98j2rj((void *)NULL, cx, NULL, t2, &(*(gm_thddbqb6snabm *)((uint8_t *)a1)), ((void *)&gm_tpl4q85bhnvebi6), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_leijs0t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_leijs0t F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sueu6j10ivm5f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b0_1 t4 = gm_f_write_f98j2rj_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_thddbqb6snabm *)((uint8_t *)a1)), ((void *)&gm_tpl4q85bhnvebi6), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_lsehbqb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_lsehbqb F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_saboia5lj6k59));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(42));
    gm_b0_1 t4 = gm_f_write_tcum69p((void *)NULL, cx, NULL, t2, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a1)), ((void *)&gm_tplbhr53qk9g6ch), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_lsehbqb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_lsehbqb F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_saboia5lj6k59));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(42));
    gm_b0_1 t4 = gm_f_write_tcum69p_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a1)), ((void *)&gm_tplbhr53qk9g6ch), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ltl9pvt(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_ltl9pvt F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snst06bp2i1vp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b0_1 t4 = gm_f_write_2venbiq((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplne0l0lciidvr), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ltl9pvt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_ltl9pvt F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snst06bp2i1vp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b0_1 t4 = gm_f_write_2venbiq_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplne0l0lciidvr), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mqnjq6o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_mqnjq6o F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6l05ht8j7sia));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_b0_1 t4 = gm_f_write_oepvt6a((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplmh3jfplam66u), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mqnjq6o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_mqnjq6o F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6l05ht8j7sia));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_b0_1 t4 = gm_f_write_oepvt6a_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplmh3jfplam66u), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nh6cujt(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_nh6cujt F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_seefsbidjvdu0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(36));
    gm_b0_1 t4 = gm_f_write_9bp3v08((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tplujib2v17rmil), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nh6cujt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_nh6cujt F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_seefsbidjvdu0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(36));
    gm_b0_1 t4 = gm_f_write_9bp3v08_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tplujib2v17rmil), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nicu7f6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_write_nicu7f6 F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sv44jtv8t2k3l));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(80));
    gm_b0_1 t5 = gm_f_write_fileu9p((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplrfgga66o3g9j), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nicu7f6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_write_nicu7f6 F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sv44jtv8t2k3l));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(80));
    gm_b0_1 t5 = gm_f_write_fileu9p_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplrfgga66o3g9j), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nohcb2r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_nohcb2r F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2gasbe9l6j77));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_b0_1 t4 = gm_f_write_pnupeh3((void *)NULL, cx, NULL, t2, &(*(gm_tq3m5qgvkpje8 *)((uint8_t *)a1)), ((void *)&gm_tplhq496kul059l), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_nohcb2r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_nohcb2r F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2gasbe9l6j77));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_b0_1 t4 = gm_f_write_pnupeh3_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tq3m5qgvkpje8 *)((uint8_t *)a1)), ((void *)&gm_tplhq496kul059l), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_obt166k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_obt166k F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_statg339o37k1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(41));
    gm_b0_1 t4 = gm_f_write_2venbiq((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplncqge1lihp58), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_obt166k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_obt166k F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_statg339o37k1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(41));
    gm_b0_1 t4 = gm_f_write_2venbiq_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplncqge1lihp58), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ofdklj8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_ofdklj8 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqerh8lgnvhfj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(57));
    gm_b0_1 t4 = gm_f_write_244mpa1((void *)NULL, cx, NULL, t2, &(*(gm_t6c76nbhjmr4q *)((uint8_t *)a1)), ((void *)&gm_tpl0djpliea0o38), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ofdklj8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_ofdklj8 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqerh8lgnvhfj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(57));
    gm_b0_1 t4 = gm_f_write_244mpa1_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6c76nbhjmr4q *)((uint8_t *)a1)), ((void *)&gm_tpl0djpliea0o38), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ohsle4r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_ohsle4r F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_so0fjssal2up1));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(44));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpln8ual3f7nvfq), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ohsle4r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_ohsle4r F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_so0fjssal2up1));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(44));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpln8ual3f7nvfq), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_q1ni37m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_q1ni37m F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sp8h6qkr4b6hg));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(11));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplm6qp3tlbq28j), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_q1ni37m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_q1ni37m F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sp8h6qkr4b6hg));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(11));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplm6qp3tlbq28j), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qemkfgh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_qemkfgh F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skets70bmo3ur));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(175));
    gm_b0_1 t4 = gm_f_write_fp54odu((void *)NULL, cx, NULL, t2, &(*(gm_tr4ummvbupakb *)((uint8_t *)a1)), ((void *)&gm_tpldmf341p6a4v3), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qemkfgh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_qemkfgh F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skets70bmo3ur));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(175));
    gm_b0_1 t4 = gm_f_write_fp54odu_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tr4ummvbupakb *)((uint8_t *)a1)), ((void *)&gm_tpldmf341p6a4v3), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qvj9qj9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_qvj9qj9 F;
    void * gm_l0; /* l */
    gm_tgbgti82mf879 gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9qv939r7cv21));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(87));
    gm_b0_1 t4 = gm_f_write_hndtg2g((void *)NULL, cx, NULL, t2, &(*(gm_tgbgti82mf879 *)((uint8_t *)a1)), ((void *)&gm_tplmo458jpb0n1e), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qvj9qj9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_qvj9qj9 F;
    void * gm_l0; /* l */
    gm_tgbgti82mf879 gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9qv939r7cv21));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(87));
    gm_b0_1 t4 = gm_f_write_hndtg2g_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tgbgti82mf879 *)((uint8_t *)a1)), ((void *)&gm_tplmo458jpb0n1e), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rda2bcd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_rda2bcd F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sabb7bj5mv3n1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b0_1 t4 = gm_f_write_f98j2rj((void *)NULL, cx, NULL, t2, &(*(gm_thddbqb6snabm *)((uint8_t *)a1)), ((void *)&gm_tplm511o9lpn0tb), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rda2bcd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_rda2bcd F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sabb7bj5mv3n1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b0_1 t4 = gm_f_write_f98j2rj_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_thddbqb6snabm *)((uint8_t *)a1)), ((void *)&gm_tplm511o9lpn0tb), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rv5erhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_rv5erhl F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbbd5pf6q1pg0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(35));
    gm_b0_1 t4 = gm_f_write_s3v41br((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplprl3f63vi5u6), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rv5erhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_rv5erhl F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbbd5pf6q1pg0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(35));
    gm_b0_1 t4 = gm_f_write_s3v41br_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplprl3f63vi5u6), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_sbsltkj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_sbsltkj F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1jaan454qth6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b0_1 t4 = gm_f_write_s3v41br((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpl3kt8q9c3ih5v), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_sbsltkj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_sbsltkj F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1jaan454qth6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b0_1 t4 = gm_f_write_s3v41br_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpl3kt8q9c3ih5v), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_smkeprb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_smkeprb F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjkh8tfs2ljr9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_b0_1 t4 = gm_f_write_p233iie((void *)NULL, cx, NULL, t2, &(*(gm_tttl9nsdo1iu6 *)((uint8_t *)a1)), ((void *)&gm_tplstvathjp5opl), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_smkeprb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_smkeprb F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjkh8tfs2ljr9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_b0_1 t4 = gm_f_write_p233iie_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tttl9nsdo1iu6 *)((uint8_t *)a1)), ((void *)&gm_tplstvathjp5opl), t3);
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
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint32_t, v));
}
inline __attribute__((aligned(4))) uint8_t gm_f_bytewise_eq_e8jgutj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_bytewise_eq_e8jgutj F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* bits */
    uint64_t gm_l3; /* storage */
    GM_STACK_CHECK(&F, 107u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    gm_t5v8n6qrn4rh4 gm_l5;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_f_repr_53quqki((void *)&gm_l5, (void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)0ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint32_t t9 = GM_LD(uint32_t, ((((uint8_t *)&gm_l5) + 8) + 4));
            gm_l2 = t9;
            uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)&gm_l5) + 8) + 8));
            gm_l3 = t10;
            uint32_t t11 = gm_l2;
            uint64_t t12 = (uint64_t)t11;
            uint64_t t13 = gm_l3;
            uint64_t r14; bool o15 = __builtin_mul_overflow(t13, ((uint64_t)8ULL), &r14);
            if (o15) gm_trap("integer overflow in `*`", gm_srckg9scnip7e8g, 178, 44);
            uint64_t t16 = r14;
            uint8_t t17 = ((t12 == t16));
            gm_l4 = t17;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 177, 62);
    }
gm_lb1:;
    uint8_t t18 = gm_l4;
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
inline __attribute__((aligned(4))) uint8_t gm_f_bytewise_eq_e8jgutj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_bytewise_eq_e8jgutj F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* bits */
    uint64_t gm_l3; /* storage */
    GM_STACK_CHECK(&F, 107u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    gm_t5v8n6qrn4rh4 gm_l5;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_f_repr_53quqki_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)0ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint32_t t9 = GM_LD(uint32_t, ((((uint8_t *)&gm_l5) + 8) + 4));
            gm_l2 = t9;
            uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)&gm_l5) + 8) + 8));
            gm_l3 = t10;
            uint32_t t11 = gm_l2;
            uint64_t t12 = (uint64_t)t11;
            uint64_t t13 = gm_l3;
            uint64_t r14; bool o15 = __builtin_mul_overflow(t13, ((uint64_t)8ULL), &r14);
            if (o15) gm_trap("integer overflow in `*`", gm_srckg9scnip7e8g, 178, 44);
            uint64_t t16 = r14;
            uint8_t t17 = ((t12 == t16));
            gm_l4 = t17;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 177, 62);
    }
gm_lb1:;
    uint8_t t18 = gm_l4;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_declare_helper_k8mi0a4(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6) {
    struct gm_fr_declare_helper_k8mi0a4 F;
    void * gm_l0; /* h */
    void * gm_l1; /* ty */
    void * gm_l2; /* memo */
    gm_b16_8 gm_l3; /* kind */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_b16_8 gm_l5; /* ret */
    gm_b16_8 gm_l6; /* params */
    gm_b16_8 gm_l7; /* name */
    GM_STACK_CHECK(&F, 332u);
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
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    gm_b16_8 t4 = gm_l3;
    gm_t88rcucg1b7uk t5 = gm_l4;
    gm_b16_8 t6 = gm_f_helper_name_fob48de((void *)NULL, cx, NULL, t2, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t6;
    void * t7 = gm_l2;
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    gm_b16_8 t9 = gm_l7;
    gm_b0_1 t10 = gm_f_put_po09vud((void *)NULL, cx, NULL, t7, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = gm_l0;
    void * t12 = (void *)((uint8_t *)t11);
    gm_b16_8 t13 = gm_l5;
    gm_b16_8 t14 = gm_l7;
    gm_b16_8 t15 = gm_l6;
    gm_tfeab279c16rr t16;
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t13);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 16), t14);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 32), t15);
    gm_b0_1 t17 = gm_f_write_sbsltkj((void *)NULL, cx, NULL, t12, &t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t18 = gm_l7;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_declare_helper_k8mi0a4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6) {
    struct gm_fr_declare_helper_k8mi0a4 F;
    void * gm_l0; /* h */
    void * gm_l1; /* ty */
    void * gm_l2; /* memo */
    gm_b16_8 gm_l3; /* kind */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_b16_8 gm_l5; /* ret */
    gm_b16_8 gm_l6; /* params */
    gm_b16_8 gm_l7; /* name */
    GM_STACK_CHECK(&F, 332u);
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
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    gm_b16_8 t4 = gm_l3;
    gm_t88rcucg1b7uk t5 = gm_l4;
    gm_b16_8 t6 = gm_f_helper_name_fob48de_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t6;
    void * t7 = gm_l2;
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    gm_b16_8 t9 = gm_l7;
    gm_b0_1 t10 = gm_f_put_po09vud_sso7d0d((void *)NULL, cx, NULL, t7, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = gm_l0;
    void * t12 = (void *)((uint8_t *)t11);
    gm_b16_8 t13 = gm_l5;
    gm_b16_8 t14 = gm_l7;
    gm_b16_8 t15 = gm_l6;
    gm_tfeab279c16rr t16;
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t13);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 16), t14);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 32), t15);
    gm_b0_1 t17 = gm_f_write_sbsltkj_sso7d0d((void *)NULL, cx, NULL, t12, &t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t18 = gm_l7;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_define_helper_c1utd1n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_define_helper_c1utd1n F;
    void * gm_l0; /* h */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* ret */
    gm_b16_8 gm_l3; /* params */
    gm_b16_8 gm_l4; /* body */
    GM_STACK_CHECK(&F, 248u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 40);
    gm_b16_8 t4 = gm_l2;
    gm_b16_8 t5 = gm_l1;
    gm_b16_8 t6 = gm_l3;
    gm_tfeab279c16rr t7;
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 16), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 32), t6);
    gm_b0_1 t8 = gm_f_write_jrf40pg((void *)NULL, cx, NULL, t3, &t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = gm_l0;
    void * t10 = (void *)(((uint8_t *)t9) + 40);
    gm_b16_8 t11 = gm_l4;
    gm_b0_1 t12 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 40);
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sikpqtja8pqpv));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(2));
    gm_b0_1 t16 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t14, t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_define_helper_c1utd1n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_define_helper_c1utd1n F;
    void * gm_l0; /* h */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* ret */
    gm_b16_8 gm_l3; /* params */
    gm_b16_8 gm_l4; /* body */
    GM_STACK_CHECK(&F, 248u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 40);
    gm_b16_8 t4 = gm_l2;
    gm_b16_8 t5 = gm_l1;
    gm_b16_8 t6 = gm_l3;
    gm_tfeab279c16rr t7;
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 16), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 32), t6);
    gm_b0_1 t8 = gm_f_write_jrf40pg_sso7d0d((void *)NULL, cx, NULL, t3, &t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = gm_l0;
    void * t10 = (void *)(((uint8_t *)t9) + 40);
    gm_b16_8 t11 = gm_l4;
    gm_b0_1 t12 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 40);
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sikpqtja8pqpv));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(2));
    gm_b0_1 t16 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t14, t15);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_eq_fn_5udvcnu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_eq_fn_5udvcnu F;
    void * gm_l0; /* h */
    void * gm_l1; /* ty */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* n */
    gm_b16_8 gm_l4; /* params */
    gm_b16_8 gm_l5; /* name */
    uint64_t gm_l7; /* p */
    gm_b16_8 gm_l8; /* ap */
    gm_b16_8 gm_l9; /* bp */
    gm_b16_8 gm_l10; /* c */
    gm_b16_8 gm_l11; /* c */
    gm_b16_8 gm_l12; /* elems */
    gm_b16_8 gm_l13; /* offs */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    gm_t88rcucg1b7uk gm_l17; /* et */
    gm_b16_8 gm_l18; /* f */
    gm_b16_8 gm_l19; /* os */
    uint64_t gm_l20; /* len */
    gm_t88rcucg1b7uk gm_l21; /* elem */
    uint64_t gm_l22; /* esz */
    gm_b16_8 gm_l23; /* f */
    gm_b16_8 gm_l24; /* os */
    gm_t88rcucg1b7uk gm_l25; /* elem */
    uint64_t gm_l26; /* esz */
    gm_b16_8 gm_l27; /* f */
    gm_b16_8 gm_l28; /* f */
    gm_t88rcucg1b7uk gm_l29; /* inner */
    gm_b16_8 gm_l30; /* f */
    uint64_t gm_l31; /* flag */
    gm_t88rcucg1b7uk gm_l32; /* err */
    gm_t88rcucg1b7uk gm_l33; /* ok */
    gm_b16_8 gm_l34; /* fe */
    gm_b16_8 gm_l35; /* fo */
    gm_b16_8 gm_l36; /* offs */
    uint64_t gm_l37; /* tg */
    gm_b16_8 gm_l38; /* pl */
    gm_t88rcucg1b7uk gm_l40; /* u */
    gm_b16_8 gm_l41; /* f */
    gm_b16_8 gm_l42; /* offs */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* i */
    gm_b16_8 gm_l47; /* f */
    gm_b16_8 gm_l48; /* os */
    gm_t88rcucg1b7uk gm_l49; /* tag */
    gm_b16_8 gm_l50; /* variants */
    gm_b16_8 gm_l51; /* offs */
    gm_b16_8 gm_l52; /* tc */
    gm_b16_8 gm_l53; /* <tmp> */
    uint64_t gm_l54; /* <tmp> */
    gm_t88rcucg1b7uk gm_l56; /* pt */
    gm_b16_8 gm_l57; /* f */
    gm_b16_8 gm_l58; /* os */
    GM_STACK_CHECK(&F, 5818u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l59;
    gm_t5v8n6qrn4rh4 gm_l60;
    gm_tlehlk3mrhb8h gm_l61;
    gm_tlcm4lvu3g1a8 gm_l62;
    gm_b16_8 gm_l63;
    gm_t8ta482bl6be0 gm_l64;
    {
        {
            {
                void * t43 = gm_l0;
                void * t44 = (void *)(((uint8_t *)t43) + 80);
                uint32_t t45 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                gm_f_get_gnmase9((void *)&gm_l59, t44, t45);
                uint8_t t46 = (uint8_t)((((uint8_t *)&gm_l59))[16] != 0);
                if (!t46) {
                    goto gm_lb2;
                }
                gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l59));
                gm_l3 = t47;
                gm_b16_8 t48 = gm_l3;
                F.ret = t48;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t49 = gm_l1;
        uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t49) + 1224));
        if (t50) {
            gm_b16_8 t51;
            GM_ST(void *, (uint8_t *)&t51, (void *)(gm_sfpbhobv3f9e4));
            GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(22));
            gm_l4 = t51;
        } else {
            gm_b16_8 t52;
            GM_ST(void *, (uint8_t *)&t52, (void *)(gm_sqg70d5uem21e));
            GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(34));
            gm_l4 = t52;
        }
        void * t53 = gm_l0;
        void * t54 = gm_l1;
        void * t55 = gm_l0;
        void * t56 = (void *)(((uint8_t *)t55) + 80);
        gm_b16_8 t57;
        GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sp2m434o2c1ha));
        GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(2));
        gm_t88rcucg1b7uk t58 = gm_l2;
        gm_b16_8 t59;
        GM_ST(void *, (uint8_t *)&t59, (void *)(gm_s929lennfd3g6));
        GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(4));
        gm_b16_8 t60 = gm_l4;
        gm_b16_8 t61 = gm_f_declare_helper_k8mi0a4((void *)NULL, cx, NULL, t53, t54, t56, t57, t58, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t61;
        gm_trqfvmjtt4sij t62;
        gm_f_list_uvfu1k1((void *)&t62, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t62;
        void * t63 = gm_l1;
        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t63) + 8));
        gm_l7 = t64;
        void * t65 = gm_l1;
        gm_b16_8 t66;
        GM_ST(void *, (uint8_t *)&t66, (void *)(gm_so78814tnt5g5));
        GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(1));
        gm_b16_8 t67 = gm_f_hptr_pggno2s((void *)NULL, cx, NULL, t65, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t67;
        void * t68 = gm_l1;
        gm_b16_8 t69;
        GM_ST(void *, (uint8_t *)&t69, (void *)(gm_s50pmptf3idds));
        GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(1));
        gm_b16_8 t70 = gm_f_hptr_pggno2s((void *)NULL, cx, NULL, t68, t69);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t70;
        void * t71 = gm_l1;
        gm_t88rcucg1b7uk t72 = gm_l2;
        gm_f_repr_53quqki((void *)&gm_l60, (void *)NULL, cx, NULL, t71, t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                {
                    {
                        {
                            uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t74 = (uint8_t)(t73 == ((uint8_t)0ULL));
                            if (!t74) {
                                goto gm_lb6;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t76 = (uint8_t)(t75 == ((uint8_t)1ULL));
                            if (!t76) {
                                goto gm_lb7;
                            }
                            goto gm_lb5;
                        }
gm_lb7:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t77 = gm_l1;
                    gm_t88rcucg1b7uk t78 = gm_l2;
                    gm_b16_8 t79 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t77, t78);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t79;
                    void * t80 = (void *)((uint8_t *)&F.l6);
                    gm_b16_8 t81 = gm_l10;
                    gm_b16_8 t82 = gm_l8;
                    gm_b16_8 t83 = gm_l10;
                    gm_b16_8 t84 = gm_l9;
                    gm_t0uuhaljsf410 t85;
                    GM_ST(gm_b16_8, ((uint8_t *)&t85 + 0), t81);
                    GM_ST(gm_b16_8, ((uint8_t *)&t85 + 16), t82);
                    GM_ST(gm_b16_8, ((uint8_t *)&t85 + 32), t83);
                    GM_ST(gm_b16_8, ((uint8_t *)&t85 + 48), t84);
                    gm_b0_1 t86 = gm_f_write_73v5eq2((void *)NULL, cx, NULL, t80, &t85);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t88 = (uint8_t)(t87 == ((uint8_t)3ULL));
                    if (!t88) {
                        goto gm_lb8;
                    }
                    void * t89 = gm_l1;
                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t89) + 1224));
                    if (t90) {
                        gm_b16_8 t91;
                        GM_ST(void *, (uint8_t *)&t91, (void *)(gm_siblunnp4nahm));
                        GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(9));
                        gm_l11 = t91;
                    } else {
                        gm_b16_8 t92;
                        GM_ST(void *, (uint8_t *)&t92, (void *)(gm_s44ek1gecbajs));
                        GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(6));
                        gm_l11 = t92;
                    }
                    void * t93 = (void *)((uint8_t *)&F.l6);
                    gm_b16_8 t94 = gm_l11;
                    gm_b16_8 t95 = gm_l8;
                    gm_b16_8 t96 = gm_l11;
                    gm_b16_8 t97 = gm_l9;
                    gm_t0uuhaljsf410 t98;
                    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t94);
                    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 16), t95);
                    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 32), t96);
                    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 48), t97);
                    gm_b0_1 t99 = gm_f_write_73v5eq2((void *)NULL, cx, NULL, t93, &t98);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb8:;
                {
                    uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t101 = (uint8_t)(t100 == ((uint8_t)2ULL));
                    if (!t101) {
                        goto gm_lb9;
                    }
                    void * t102 = (void *)((uint8_t *)&F.l6);
                    gm_b16_8 t103 = gm_l8;
                    gm_b16_8 t104 = gm_l9;
                    gm_t6j6smj7qoctu t105;
                    GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t103);
                    GM_ST(gm_b16_8, ((uint8_t *)&t105 + 16), t104);
                    gm_b0_1 t106 = gm_f_write_obt166k((void *)NULL, cx, NULL, t102, &t105);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb9:;
                {
                    {
                        void * t107 = gm_l1;
                        gm_t88rcucg1b7uk t108 = gm_l2;
                        gm_f_kind_ghvav22((void *)&gm_l61, t107, GM_CONV(gm_csguankko4lmhd, t108));
                        {
                            {
                                {
                                    uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t110 = (uint8_t)(t109 == ((uint8_t)12ULL));
                                    if (!t110) {
                                        goto gm_lb12;
                                    }
                                    gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l61) + 8));
                                    gm_l12 = t111;
                                    void * t112 = gm_l1;
                                    gm_t88rcucg1b7uk t113 = gm_l2;
                                    gm_b16_8 t114 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t112, t113);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l13 = t114;
                                    gm_b16_8 t115 = gm_l12;
                                    gm_l14 = t115;
                                    gm_l15 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t116 = gm_l15;
                                            uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                            uint8_t t118 = (t116 < t117);
                                            if (!t118) {
                                                goto gm_lb13;
                                            }
                                            {
                                                uint64_t t119 = gm_l15;
                                                void * t120 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                uint64_t t122 = gm_l15;
                                                gm_t88rcucg1b7uk t123 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t120) + (uintptr_t)t122 * 4));
                                                gm_tlcm4lvu3g1a8 t124;
                                                GM_ST(uint32_t, (uint8_t *)&t124 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t124 + 0), t119);
                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t124 + 8), t123);
                                                gm_l62 = t124;
                                                {
                                                    {
                                                        uint64_t t125 = GM_LD(uint64_t, ((uint8_t *)&gm_l62));
                                                        gm_l16 = t125;
                                                        gm_t88rcucg1b7uk t126 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l62) + 8));
                                                        gm_l17 = t126;
                                                        void * t127 = gm_l0;
                                                        void * t128 = gm_l1;
                                                        gm_t88rcucg1b7uk t129 = gm_l17;
                                                        gm_b16_8 t130 = gm_f_eq_fn_5udvcnu((void *)NULL, cx, NULL, t127, t128, t129);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l18 = t130;
                                                        void * t131 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                                        uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                                        uint64_t t133 = gm_l16;
                                                        if ((uintptr_t)t133 >= (uintptr_t)(t132)) gm_trap_index((uintptr_t)t133, t132, gm_srckg9scnip7e8g, 80, 44);
                                                        uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)t131) + (uintptr_t)t133 * 8));
                                                        gm_t4ce0jd3tdro4 t135;
                                                        GM_ST(uint64_t, ((uint8_t *)&t135 + 0), t134);
                                                        gm_b16_8 t136 = gm_f_format_1amnh72((void *)NULL, cx, NULL, t135);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l19 = t136;
                                                        void * t137 = (void *)((uint8_t *)&F.l6);
                                                        gm_b16_8 t138 = gm_l18;
                                                        void * t139 = gm_l1;
                                                        gm_b16_8 t140;
                                                        GM_ST(void *, (uint8_t *)&t140, (void *)(gm_so78814tnt5g5));
                                                        GM_ST(uintptr_t, (uint8_t *)&t140 + 8, (uintptr_t)(1));
                                                        gm_b16_8 t141 = gm_l19;
                                                        gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&t141));
                                                        gm_b16_8 t143 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t139, t140, t142);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t144 = gm_l1;
                                                        gm_b16_8 t145;
                                                        GM_ST(void *, (uint8_t *)&t145, (void *)(gm_s50pmptf3idds));
                                                        GM_ST(uintptr_t, (uint8_t *)&t145 + 8, (uintptr_t)(1));
                                                        gm_b16_8 t146 = gm_l19;
                                                        gm_b16_8 t147 = GM_LD(gm_b16_8, ((uint8_t *)&t146));
                                                        gm_b16_8 t148 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t144, t145, t147);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_tfeab279c16rr t149;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 0), t138);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 16), t143);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 32), t148);
                                                        gm_b0_1 t150 = gm_f_write_rv5erhl((void *)NULL, cx, NULL, t137, &t149);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb16;
                                                    }
gm_lb17:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 78, 17);
                                                }
gm_lb16:;
                                            }
gm_lb15:;
                                            uint64_t t151 = gm_l15;
                                            uint64_t t152 = (uint64_t)((uint64_t)t151 + (uint64_t)((uint64_t)1ULL));
                                            gm_l15 = t152;
                                        }
                                    }
gm_lb13:;
                                    void * t153 = (void *)((uint8_t *)&F.l6);
                                    gm_b16_8 t154;
                                    GM_ST(void *, (uint8_t *)&t154, (void *)(gm_shmmkvp83pr05));
                                    GM_ST(uintptr_t, (uint8_t *)&t154 + 8, (uintptr_t)(17));
                                    gm_b0_1 t155 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t153, t154);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb11;
                                }
gm_lb12:;
                            }
                            {
                                {
                                    uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t157 = (uint8_t)(t156 == ((uint8_t)11ULL));
                                    if (!t157) {
                                        goto gm_lb18;
                                    }
                                    uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l61) + 8));
                                    gm_l20 = t158;
                                    gm_t88rcucg1b7uk t159 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l61) + 8) + 8));
                                    gm_l21 = t159;
                                    void * t160 = gm_l1;
                                    gm_t88rcucg1b7uk t161 = gm_l21;
                                    uint64_t t162 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t160, t161);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l22 = t162;
                                    void * t163 = gm_l1;
                                    gm_t88rcucg1b7uk t164 = gm_l21;
                                    uint8_t t165 = gm_f_bytewise_eq_e8jgutj((void *)NULL, cx, NULL, t163, t164);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    if (t165) {
                                        void * t166 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t167 = gm_l8;
                                        gm_b16_8 t168 = gm_l9;
                                        uint64_t t169 = gm_l20;
                                        uint64_t t170 = gm_l22;
                                        uint64_t r171; bool o172 = __builtin_mul_overflow(t169, t170, &r171);
                                        if (o172) gm_trap("integer overflow in `*`", gm_srckg9scnip7e8g, 88, 78);
                                        uint64_t t173 = r171;
                                        gm_tftksr4op114e t174;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t174 + 0), t167);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t174 + 16), t168);
                                        GM_ST(uint64_t, ((uint8_t *)&t174 + 32), t173);
                                        gm_b0_1 t175 = gm_f_write_nh6cujt((void *)NULL, cx, NULL, t166, &t174);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    } else {
                                        void * t176 = gm_l0;
                                        void * t177 = gm_l1;
                                        gm_t88rcucg1b7uk t178 = gm_l21;
                                        gm_b16_8 t179 = gm_f_eq_fn_5udvcnu((void *)NULL, cx, NULL, t176, t177, t178);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l23 = t179;
                                        uint64_t t180 = gm_l22;
                                        gm_t4ce0jd3tdro4 t181;
                                        GM_ST(uint64_t, ((uint8_t *)&t181 + 0), t180);
                                        gm_b16_8 t182 = gm_f_format_pkralb0((void *)NULL, cx, NULL, t181);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l24 = t182;
                                        void * t183 = (void *)((uint8_t *)&F.l6);
                                        uint64_t t184 = gm_l20;
                                        gm_b16_8 t185 = gm_l23;
                                        void * t186 = gm_l1;
                                        gm_b16_8 t187;
                                        GM_ST(void *, (uint8_t *)&t187, (void *)(gm_so78814tnt5g5));
                                        GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(1));
                                        gm_b16_8 t188 = gm_l24;
                                        gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&t188));
                                        gm_b16_8 t190 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t186, t187, t189);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t191 = gm_l1;
                                        gm_b16_8 t192;
                                        GM_ST(void *, (uint8_t *)&t192, (void *)(gm_s50pmptf3idds));
                                        GM_ST(uintptr_t, (uint8_t *)&t192 + 8, (uintptr_t)(1));
                                        gm_b16_8 t193 = gm_l24;
                                        gm_b16_8 t194 = GM_LD(gm_b16_8, ((uint8_t *)&t193));
                                        gm_b16_8 t195 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t191, t192, t194);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tqf6mlug120km t196;
                                        GM_ST(uint64_t, ((uint8_t *)&t196 + 0), t184);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t196 + 8), t185);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t196 + 24), t190);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t196 + 40), t195);
                                        gm_b0_1 t197 = gm_f_write_02vfkkj((void *)NULL, cx, NULL, t183, &t196);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t198 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t199;
                                        GM_ST(void *, (uint8_t *)&t199, (void *)(gm_shmmkvp83pr05));
                                        GM_ST(uintptr_t, (uint8_t *)&t199 + 8, (uintptr_t)(17));
                                        gm_b0_1 t200 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t198, t199);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb11;
                                }
gm_lb18:;
                                {
                                    uint8_t t201 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t202 = (uint8_t)(t201 == ((uint8_t)10ULL));
                                    if (!t202) {
                                        goto gm_lb19;
                                    }
                                    gm_t88rcucg1b7uk t203 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l61) + 8) + 4));
                                    gm_l25 = t203;
                                    void * t204 = gm_l1;
                                    gm_t88rcucg1b7uk t205 = gm_l25;
                                    uint64_t t206 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t204, t205);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l26 = t206;
                                    {
                                        void * t207 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t208 = gm_l8;
                                        uint64_t t209 = gm_l7;
                                        gm_t3877pk7lv748 t210;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 0), t208);
                                        GM_ST(uint64_t, ((uint8_t *)&t210 + 16), t209);
                                        gm_b0_1 t211 = gm_f_write_hdvvjbk((void *)NULL, cx, NULL, t207, &t210);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    {
                                        void * t212 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t213 = gm_l9;
                                        uint64_t t214 = gm_l7;
                                        gm_t3877pk7lv748 t215;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t215 + 0), t213);
                                        GM_ST(uint64_t, ((uint8_t *)&t215 + 16), t214);
                                        gm_b0_1 t216 = gm_f_write_g8s807k((void *)NULL, cx, NULL, t212, &t215);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t217 = gm_l1;
                                    uint8_t t218 = GM_LD(uint8_t, (((uint8_t *)t217) + 1224));
                                    if (t218) {
                                        void * t219 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t220;
                                        GM_ST(void *, (uint8_t *)&t220, (void *)(gm_skqca6hfr9kpi));
                                        GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(29));
                                        gm_b0_1 t221 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t219, t220);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t222 = (void *)((uint8_t *)&F.l6);
                                        uint64_t t223 = gm_l26;
                                        gm_t4ce0jd3tdro4 t224;
                                        GM_ST(uint64_t, ((uint8_t *)&t224 + 0), t223);
                                        gm_b0_1 t225 = gm_f_write_4hbbgbv((void *)NULL, cx, NULL, t222, t224);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t226 = (void *)((uint8_t *)&F.l6);
                                        uint64_t t227 = gm_l26;
                                        gm_t4ce0jd3tdro4 t228;
                                        GM_ST(uint64_t, ((uint8_t *)&t228 + 0), t227);
                                        gm_b0_1 t229 = gm_f_write_6kr13cv((void *)NULL, cx, NULL, t226, t228);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t230 = gm_l1;
                                        gm_t88rcucg1b7uk t231 = gm_l25;
                                        uint8_t t232 = gm_f_bytewise_eq_e8jgutj((void *)NULL, cx, NULL, t230, t231);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        if (t232) {
                                            void * t233 = (void *)((uint8_t *)&F.l6);
                                            uint64_t t234 = gm_l26;
                                            gm_t4ce0jd3tdro4 t235;
                                            GM_ST(uint64_t, ((uint8_t *)&t235 + 0), t234);
                                            gm_b0_1 t236 = gm_f_write_ohsle4r((void *)NULL, cx, NULL, t233, t235);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        } else {
                                            void * t237 = gm_l0;
                                            void * t238 = gm_l1;
                                            gm_t88rcucg1b7uk t239 = gm_l25;
                                            gm_b16_8 t240 = gm_f_eq_fn_5udvcnu((void *)NULL, cx, NULL, t237, t238, t239);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l27 = t240;
                                            void * t241 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t242 = gm_l27;
                                            uint64_t t243 = gm_l26;
                                            uint64_t t244 = gm_l26;
                                            gm_tgbgti82mf879 t245;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t245 + 0), t242);
                                            GM_ST(uint64_t, ((uint8_t *)&t245 + 16), t243);
                                            GM_ST(uint64_t, ((uint8_t *)&t245 + 24), t244);
                                            gm_b0_1 t246 = gm_f_write_7ac1l11((void *)NULL, cx, NULL, t241, &t245);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t247 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t248;
                                            GM_ST(void *, (uint8_t *)&t248, (void *)(gm_shmmkvp83pr05));
                                            GM_ST(uintptr_t, (uint8_t *)&t248 + 8, (uintptr_t)(17));
                                            gm_b0_1 t249 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t247, t248);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                    } else {
                                        void * t250 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t251;
                                        GM_ST(void *, (uint8_t *)&t251, (void *)(gm_sor8flejv9lfq));
                                        GM_ST(uintptr_t, (uint8_t *)&t251 + 8, (uintptr_t)(66));
                                        gm_b0_1 t252 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t250, t251);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t253 = gm_l1;
                                        gm_t88rcucg1b7uk t254 = gm_l25;
                                        uint8_t t255 = gm_f_bytewise_eq_e8jgutj((void *)NULL, cx, NULL, t253, t254);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        if (t255) {
                                            void * t256 = (void *)((uint8_t *)&F.l6);
                                            uint64_t t257 = gm_l26;
                                            gm_t4ce0jd3tdro4 t258;
                                            GM_ST(uint64_t, ((uint8_t *)&t258 + 0), t257);
                                            gm_b0_1 t259 = gm_f_write_ho6u1fd((void *)NULL, cx, NULL, t256, t258);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        } else {
                                            void * t260 = gm_l0;
                                            void * t261 = gm_l1;
                                            gm_t88rcucg1b7uk t262 = gm_l25;
                                            gm_b16_8 t263 = gm_f_eq_fn_5udvcnu((void *)NULL, cx, NULL, t260, t261, t262);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l28 = t263;
                                            void * t264 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t265 = gm_l28;
                                            uint64_t t266 = gm_l26;
                                            uint64_t t267 = gm_l26;
                                            gm_tgbgti82mf879 t268;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t268 + 0), t265);
                                            GM_ST(uint64_t, ((uint8_t *)&t268 + 16), t266);
                                            GM_ST(uint64_t, ((uint8_t *)&t268 + 24), t267);
                                            gm_b0_1 t269 = gm_f_write_qvj9qj9((void *)NULL, cx, NULL, t264, &t268);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t270 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t271;
                                            GM_ST(void *, (uint8_t *)&t271, (void *)(gm_shmmkvp83pr05));
                                            GM_ST(uintptr_t, (uint8_t *)&t271 + 8, (uintptr_t)(17));
                                            gm_b0_1 t272 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t270, t271);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                    }
                                    goto gm_lb11;
                                }
gm_lb19:;
                            }
                            {
                                {
                                    uint8_t t273 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t274 = (uint8_t)(t273 == ((uint8_t)13ULL));
                                    if (!t274) {
                                        goto gm_lb20;
                                    }
                                    gm_t88rcucg1b7uk t275 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l61) + 8));
                                    gm_l29 = t275;
                                    void * t276 = gm_l0;
                                    void * t277 = gm_l1;
                                    gm_t88rcucg1b7uk t278 = gm_l29;
                                    gm_b16_8 t279 = gm_f_eq_fn_5udvcnu((void *)NULL, cx, NULL, t276, t277, t278);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l30 = t279;
                                    void * t280 = gm_l1;
                                    gm_t88rcucg1b7uk t281 = gm_l2;
                                    gm_b16_8 t282 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t280, t281);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l63 = t282;
                                    void * t283 = GM_LD(void *, ((uint8_t *)&gm_l63));
                                    uint64_t t284 = GM_LD(uint64_t, (((uint8_t *)&gm_l63) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t284)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t284, gm_srckg9scnip7e8g, 124, 25);
                                    uint64_t t285 = GM_LD(uint64_t, (((uint8_t *)t283) + (uintptr_t)((uint64_t)1ULL) * 8));
                                    gm_l31 = t285;
                                    {
                                        void * t286 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t287 = gm_l8;
                                        uint64_t t288 = gm_l31;
                                        gm_b16_8 t289 = gm_l9;
                                        uint64_t t290 = gm_l31;
                                        gm_thddbqb6snabm t291;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t291 + 0), t287);
                                        GM_ST(uint64_t, ((uint8_t *)&t291 + 16), t288);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t291 + 24), t289);
                                        GM_ST(uint64_t, ((uint8_t *)&t291 + 40), t290);
                                        gm_b0_1 t292 = gm_f_write_leijs0t((void *)NULL, cx, NULL, t286, &t291);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    {
                                        void * t293 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t294 = gm_l8;
                                        uint64_t t295 = gm_l31;
                                        gm_b16_8 t296 = gm_l30;
                                        gm_tq3m5qgvkpje8 t297;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t297 + 0), t294);
                                        GM_ST(uint64_t, ((uint8_t *)&t297 + 16), t295);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t297 + 24), t296);
                                        gm_b0_1 t298 = gm_f_write_nohcb2r((void *)NULL, cx, NULL, t293, &t297);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb11;
                                }
gm_lb20:;
                                {
                                    uint8_t t299 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t300 = (uint8_t)(t299 == ((uint8_t)14ULL));
                                    if (!t300) {
                                        goto gm_lb21;
                                    }
                                    gm_t88rcucg1b7uk t301 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l61) + 8));
                                    gm_l32 = t301;
                                    gm_t88rcucg1b7uk t302 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l61) + 8) + 4));
                                    gm_l33 = t302;
                                    void * t303 = gm_l0;
                                    void * t304 = gm_l1;
                                    gm_t88rcucg1b7uk t305 = gm_l32;
                                    gm_b16_8 t306 = gm_f_eq_fn_5udvcnu((void *)NULL, cx, NULL, t303, t304, t305);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l34 = t306;
                                    void * t307 = gm_l0;
                                    void * t308 = gm_l1;
                                    gm_t88rcucg1b7uk t309 = gm_l33;
                                    gm_b16_8 t310 = gm_f_eq_fn_5udvcnu((void *)NULL, cx, NULL, t307, t308, t309);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l35 = t310;
                                    void * t311 = gm_l1;
                                    gm_t88rcucg1b7uk t312 = gm_l2;
                                    gm_b16_8 t313 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t311, t312);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l36 = t313;
                                    void * t314 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                    uint64_t t315 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t315)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t315, gm_srckg9scnip7e8g, 132, 23);
                                    uint64_t t316 = GM_LD(uint64_t, (((uint8_t *)t314) + (uintptr_t)((uint64_t)0ULL) * 8));
                                    gm_l37 = t316;
                                    void * t317 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                    uint64_t t318 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t318)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t318, gm_srckg9scnip7e8g, 133, 40);
                                    uint64_t t319 = GM_LD(uint64_t, (((uint8_t *)t317) + (uintptr_t)((uint64_t)1ULL) * 8));
                                    gm_t4ce0jd3tdro4 t320;
                                    GM_ST(uint64_t, ((uint8_t *)&t320 + 0), t319);
                                    gm_b16_8 t321 = gm_f_format_1amnh72((void *)NULL, cx, NULL, t320);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l38 = t321;
                                    {
                                        void * t322 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t323 = gm_l8;
                                        uint64_t t324 = gm_l37;
                                        gm_b16_8 t325 = gm_l9;
                                        uint64_t t326 = gm_l37;
                                        gm_thddbqb6snabm t327;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t327 + 0), t323);
                                        GM_ST(uint64_t, ((uint8_t *)&t327 + 16), t324);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t327 + 24), t325);
                                        GM_ST(uint64_t, ((uint8_t *)&t327 + 40), t326);
                                        gm_b0_1 t328 = gm_f_write_rda2bcd((void *)NULL, cx, NULL, t322, &t327);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    {
                                        void * t329 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t330 = gm_l8;
                                        uint64_t t331 = gm_l37;
                                        gm_b16_8 t332 = gm_l34;
                                        void * t333 = gm_l1;
                                        gm_b16_8 t334;
                                        GM_ST(void *, (uint8_t *)&t334, (void *)(gm_so78814tnt5g5));
                                        GM_ST(uintptr_t, (uint8_t *)&t334 + 8, (uintptr_t)(1));
                                        gm_b16_8 t335 = gm_l38;
                                        gm_b16_8 t336 = GM_LD(gm_b16_8, ((uint8_t *)&t335));
                                        gm_b16_8 t337 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t333, t334, t336);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t338 = gm_l1;
                                        gm_b16_8 t339;
                                        GM_ST(void *, (uint8_t *)&t339, (void *)(gm_s50pmptf3idds));
                                        GM_ST(uintptr_t, (uint8_t *)&t339 + 8, (uintptr_t)(1));
                                        gm_b16_8 t340 = gm_l38;
                                        gm_b16_8 t341 = GM_LD(gm_b16_8, ((uint8_t *)&t340));
                                        gm_b16_8 t342 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t338, t339, t341);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t343 = gm_l35;
                                        void * t344 = gm_l1;
                                        gm_b16_8 t345;
                                        GM_ST(void *, (uint8_t *)&t345, (void *)(gm_so78814tnt5g5));
                                        GM_ST(uintptr_t, (uint8_t *)&t345 + 8, (uintptr_t)(1));
                                        gm_b16_8 t346 = gm_l38;
                                        gm_b16_8 t347 = GM_LD(gm_b16_8, ((uint8_t *)&t346));
                                        gm_b16_8 t348 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t344, t345, t347);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t349 = gm_l1;
                                        gm_b16_8 t350;
                                        GM_ST(void *, (uint8_t *)&t350, (void *)(gm_s50pmptf3idds));
                                        GM_ST(uintptr_t, (uint8_t *)&t350 + 8, (uintptr_t)(1));
                                        gm_b16_8 t351 = gm_l38;
                                        gm_b16_8 t352 = GM_LD(gm_b16_8, ((uint8_t *)&t351));
                                        gm_b16_8 t353 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t349, t350, t352);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tqlnn8huvv6vj t354;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 0), t330);
                                        GM_ST(uint64_t, ((uint8_t *)&t354 + 16), t331);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 24), t332);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 40), t337);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 56), t342);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 72), t343);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 88), t348);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 104), t353);
                                        gm_b0_1 t355 = gm_f_write_1rmqphg((void *)NULL, cx, NULL, t329, &t354);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb11;
                                }
gm_lb21:;
                            }
                            {
                                {
                                    uint8_t t356 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t357 = (uint8_t)(t356 == ((uint8_t)17ULL));
                                    if (!t357) {
                                        goto gm_lb22;
                                    }
                                    void * t358 = gm_l1;
                                    gm_t88rcucg1b7uk t359 = gm_l2;
                                    void * t360 = gm_f_adt_of_gej99vn(t358, GM_CONV(gm_csguankko4lmhd, t359));
                                    {
                                        {
                                            uint8_t t361 = GM_LD(uint8_t, ((((uint8_t *)t360) + 24) + 0));
                                            uint8_t t362 = (uint8_t)(t361 == ((uint8_t)0ULL));
                                            if (!t362) {
                                                goto gm_lb24;
                                            }
                                            memmove(((uint8_t *)&F.l39), ((((uint8_t *)t360) + 24) + 8), 48);
                                            {
                                                {
                                                    uint8_t t363 = (uint8_t)(((((uint8_t *)&F.l39) + 40))[4] != 0);
                                                    if (!t363) {
                                                        goto gm_lb26;
                                                    }
                                                    gm_t88rcucg1b7uk t364 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l39) + 40));
                                                    gm_l40 = t364;
                                                    void * t365 = gm_l0;
                                                    void * t366 = gm_l1;
                                                    gm_t88rcucg1b7uk t367 = gm_l40;
                                                    gm_b16_8 t368 = gm_f_eq_fn_5udvcnu((void *)NULL, cx, NULL, t365, t366, t367);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l41 = t368;
                                                    void * t369 = (void *)((uint8_t *)&F.l6);
                                                    gm_b16_8 t370 = gm_l41;
                                                    gm_tnpifv20irnph t371;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t371 + 0), t370);
                                                    gm_b0_1 t372 = gm_f_write_96p75mj((void *)NULL, cx, NULL, t369, t371);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb25;
                                                }
gm_lb26:;
                                                void * t373 = gm_l1;
                                                gm_t88rcucg1b7uk t374 = gm_l2;
                                                gm_b16_8 t375 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t373, t374);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l42 = t375;
                                                gm_b16_8 t376 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
                                                gm_b16_8 t377 = GM_LD(gm_b16_8, ((uint8_t *)&t376));
                                                gm_l43 = t377;
                                                gm_l44 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t378 = gm_l44;
                                                        uint64_t t379 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                                        uint8_t t380 = (t378 < t379);
                                                        if (!t380) {
                                                            goto gm_lb27;
                                                        }
                                                        {
                                                            {
                                                                uint64_t t381 = gm_l44;
                                                                void * t382 = GM_LD(void *, ((uint8_t *)&gm_l43));
                                                                uint64_t t383 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                                                uint64_t t384 = gm_l44;
                                                                gm_t0mglksrkfa5e t385 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t382) + (uintptr_t)t384 * 40));
                                                                GM_ST(uint64_t, ((uint8_t *)&gm_l64 + 0), t381);
                                                                GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l64 + 8), t385);
                                                            }
                                                            {
                                                                {
                                                                    uint64_t t386 = GM_LD(uint64_t, ((uint8_t *)&gm_l64));
                                                                    gm_l45 = t386;
                                                                    {
                                                                        memmove(((uint8_t *)&F.l46), (((uint8_t *)&gm_l64) + 8), 40);
                                                                    }
                                                                    void * t387 = gm_l0;
                                                                    void * t388 = gm_l1;
                                                                    gm_t88rcucg1b7uk t389 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l46) + 16));
                                                                    gm_b16_8 t390 = gm_f_eq_fn_5udvcnu((void *)NULL, cx, NULL, t387, t388, t389);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l47 = t390;
                                                                    void * t391 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                                                    uint64_t t392 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                    uint64_t t393 = gm_l45;
                                                                    if ((uintptr_t)t393 >= (uintptr_t)(t392)) gm_trap_index((uintptr_t)t393, t392, gm_srckg9scnip7e8g, 146, 52);
                                                                    uint64_t t394 = GM_LD(uint64_t, (((uint8_t *)t391) + (uintptr_t)t393 * 8));
                                                                    gm_t4ce0jd3tdro4 t395;
                                                                    GM_ST(uint64_t, ((uint8_t *)&t395 + 0), t394);
                                                                    gm_b16_8 t396 = gm_f_format_1amnh72((void *)NULL, cx, NULL, t395);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l48 = t396;
                                                                    {
                                                                        void * t397 = (void *)((uint8_t *)&F.l6);
                                                                        gm_b16_8 t398 = gm_l47;
                                                                        void * t399 = gm_l1;
                                                                        gm_b16_8 t400;
                                                                        GM_ST(void *, (uint8_t *)&t400, (void *)(gm_so78814tnt5g5));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t400 + 8, (uintptr_t)(1));
                                                                        gm_b16_8 t401 = gm_l48;
                                                                        gm_b16_8 t402 = GM_LD(gm_b16_8, ((uint8_t *)&t401));
                                                                        gm_b16_8 t403 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t399, t400, t402);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        void * t404 = gm_l1;
                                                                        gm_b16_8 t405;
                                                                        GM_ST(void *, (uint8_t *)&t405, (void *)(gm_s50pmptf3idds));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t405 + 8, (uintptr_t)(1));
                                                                        gm_b16_8 t406 = gm_l48;
                                                                        gm_b16_8 t407 = GM_LD(gm_b16_8, ((uint8_t *)&t406));
                                                                        gm_b16_8 t408 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t404, t405, t407);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tfeab279c16rr t409;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t409 + 0), t398);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t409 + 16), t403);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t409 + 32), t408);
                                                                        gm_b0_1 t410 = gm_f_write_rv5erhl((void *)NULL, cx, NULL, t397, &t409);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    goto gm_lb30;
                                                                }
gm_lb31:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 144, 25);
                                                            }
gm_lb30:;
                                                        }
gm_lb29:;
                                                        uint64_t t411 = gm_l44;
                                                        uint64_t t412 = (uint64_t)((uint64_t)t411 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l44 = t412;
                                                    }
                                                }
gm_lb27:;
                                                void * t413 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t414;
                                                GM_ST(void *, (uint8_t *)&t414, (void *)(gm_shmmkvp83pr05));
                                                GM_ST(uintptr_t, (uint8_t *)&t414 + 8, (uintptr_t)(17));
                                                gm_b0_1 t415 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t413, t414);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
gm_lb25:;
                                            goto gm_lb23;
                                        }
gm_lb24:;
                                        {
                                            uint8_t t416 = GM_LD(uint8_t, ((((uint8_t *)t360) + 24) + 0));
                                            uint8_t t417 = (uint8_t)(t416 == ((uint8_t)1ULL));
                                            if (!t417) {
                                                goto gm_lb32;
                                            }
                                            gm_t88rcucg1b7uk t418 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t360) + 24) + 8));
                                            gm_l49 = t418;
                                            gm_b16_8 t419 = GM_LD(gm_b16_8, (((((uint8_t *)t360) + 24) + 8) + 8));
                                            gm_l50 = t419;
                                            void * t420 = gm_l1;
                                            gm_t88rcucg1b7uk t421 = gm_l2;
                                            gm_b16_8 t422 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t420, t421);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l51 = t422;
                                            void * t423 = gm_l1;
                                            gm_t88rcucg1b7uk t424 = gm_l49;
                                            gm_b16_8 t425 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t423, t424);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l52 = t425;
                                            void * t426 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t427 = gm_l52;
                                            gm_b16_8 t428 = gm_l52;
                                            gm_b16_8 t429 = gm_l8;
                                            void * t430 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                            uint64_t t431 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t431)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t431, gm_srckg9scnip7e8g, 155, 103);
                                            uint64_t t432 = GM_LD(uint64_t, (((uint8_t *)t430) + (uintptr_t)((uint64_t)0ULL) * 8));
                                            gm_b16_8 t433 = gm_l52;
                                            gm_b16_8 t434 = gm_l9;
                                            void * t435 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                            uint64_t t436 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t436)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t436, gm_srckg9scnip7e8g, 155, 120);
                                            uint64_t t437 = GM_LD(uint64_t, (((uint8_t *)t435) + (uintptr_t)((uint64_t)0ULL) * 8));
                                            gm_t6c76nbhjmr4q t438;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t438 + 0), t427);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t438 + 16), t428);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t438 + 32), t429);
                                            GM_ST(uint64_t, ((uint8_t *)&t438 + 48), t432);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t438 + 56), t433);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t438 + 72), t434);
                                            GM_ST(uint64_t, ((uint8_t *)&t438 + 88), t437);
                                            gm_b0_1 t439 = gm_f_write_ofdklj8((void *)NULL, cx, NULL, t426, &t438);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t440 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t441;
                                            GM_ST(void *, (uint8_t *)&t441, (void *)(gm_shm5oj4temhh6));
                                            GM_ST(uintptr_t, (uint8_t *)&t441 + 8, (uintptr_t)(32));
                                            gm_b0_1 t442 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t440, t441);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t443 = gm_l50;
                                            gm_l53 = t443;
                                            gm_l54 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t444 = gm_l54;
                                                    uint64_t t445 = GM_LD(uint64_t, (((uint8_t *)&gm_l53) + 8));
                                                    uint8_t t446 = (t444 < t445);
                                                    if (!t446) {
                                                        goto gm_lb33;
                                                    }
                                                    {
                                                        void * t447 = GM_LD(void *, ((uint8_t *)&gm_l53));
                                                        uint64_t t448 = GM_LD(uint64_t, (((uint8_t *)&gm_l53) + 8));
                                                        uint64_t t449 = gm_l54;
                                                        {
                                                            {
                                                                memmove(((uint8_t *)&F.l55), (((uint8_t *)t447) + (uintptr_t)t449 * 72), 72);
                                                                {
                                                                    {
                                                                        uint8_t t450 = (uint8_t)(((((uint8_t *)&F.l55) + 16))[4] != 0);
                                                                        if (!t450) {
                                                                            goto gm_lb39;
                                                                        }
                                                                        gm_t88rcucg1b7uk t451 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l55) + 16));
                                                                        gm_l56 = t451;
                                                                        void * t452 = gm_l0;
                                                                        void * t453 = gm_l1;
                                                                        gm_t88rcucg1b7uk t454 = gm_l56;
                                                                        gm_b16_8 t455 = gm_f_eq_fn_5udvcnu((void *)NULL, cx, NULL, t452, t453, t454);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l57 = t455;
                                                                        void * t456 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                                                        uint64_t t457 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t457)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t457, gm_srckg9scnip7e8g, 160, 52);
                                                                        uint64_t t458 = GM_LD(uint64_t, (((uint8_t *)t456) + (uintptr_t)((uint64_t)1ULL) * 8));
                                                                        gm_t4ce0jd3tdro4 t459;
                                                                        GM_ST(uint64_t, ((uint8_t *)&t459 + 0), t458);
                                                                        gm_b16_8 t460 = gm_f_format_1amnh72((void *)NULL, cx, NULL, t459);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l58 = t460;
                                                                        {
                                                                            void * t461 = (void *)((uint8_t *)&F.l6);
                                                                            gm_b16_8 t462 = gm_l52;
                                                                            gm_b16_8 t463 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l55) + 24)));
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t464 = GM_LD(gm_b16_8, ((uint8_t *)&t463));
                                                                            gm_b16_8 t465 = gm_l57;
                                                                            void * t466 = gm_l1;
                                                                            gm_b16_8 t467;
                                                                            GM_ST(void *, (uint8_t *)&t467, (void *)(gm_so78814tnt5g5));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t467 + 8, (uintptr_t)(1));
                                                                            gm_b16_8 t468 = gm_l58;
                                                                            gm_b16_8 t469 = GM_LD(gm_b16_8, ((uint8_t *)&t468));
                                                                            gm_b16_8 t470 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t466, t467, t469);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            void * t471 = gm_l1;
                                                                            gm_b16_8 t472;
                                                                            GM_ST(void *, (uint8_t *)&t472, (void *)(gm_s50pmptf3idds));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t472 + 8, (uintptr_t)(1));
                                                                            gm_b16_8 t473 = gm_l58;
                                                                            gm_b16_8 t474 = GM_LD(gm_b16_8, ((uint8_t *)&t473));
                                                                            gm_b16_8 t475 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t471, t472, t474);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_tud7oovfvnf43 t476;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t476 + 0), t462);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t476 + 16), t464);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t476 + 32), t465);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t476 + 48), t470);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t476 + 64), t475);
                                                                            gm_b0_1 t477 = gm_f_write_9miuese((void *)NULL, cx, NULL, t461, &t476);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        goto gm_lb38;
                                                                    }
gm_lb39:;
                                                                }
gm_lb38:;
                                                                goto gm_lb36;
                                                            }
gm_lb37:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 157, 21);
                                                        }
gm_lb36:;
                                                    }
gm_lb35:;
                                                    uint64_t t478 = gm_l54;
                                                    uint64_t t479 = (uint64_t)((uint64_t)t478 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l54 = t479;
                                                }
                                            }
gm_lb33:;
                                            void * t480 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t481;
                                            GM_ST(void *, (uint8_t *)&t481, (void *)(gm_shmmkvp83pr05));
                                            GM_ST(uintptr_t, (uint8_t *)&t481 + 8, (uintptr_t)(17));
                                            gm_b0_1 t482 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t480, t481);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb23;
                                        }
gm_lb32:;
                                        {
                                            uint8_t t483 = GM_LD(uint8_t, ((((uint8_t *)t360) + 24) + 0));
                                            uint8_t t484 = (uint8_t)(t483 == ((uint8_t)2ULL));
                                            if (!t484) {
                                                goto gm_lb40;
                                            }
                                            void * t485 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t486;
                                            GM_ST(void *, (uint8_t *)&t486, (void *)(gm_sug64ltbhov0m));
                                            GM_ST(uintptr_t, (uint8_t *)&t486 + 8, (uintptr_t)(18));
                                            gm_b0_1 t487 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t485, t486);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb23;
                                        }
gm_lb40:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 137, 27);
                                    }
gm_lb23:;
                                    goto gm_lb11;
                                }
gm_lb22:;
                            }
                            {
                                {
                                    void * t488 = (void *)((uint8_t *)&F.l6);
                                    gm_b16_8 t489;
                                    GM_ST(void *, (uint8_t *)&t489, (void *)(gm_shmmkvp83pr05));
                                    GM_ST(uintptr_t, (uint8_t *)&t489 + 8, (uintptr_t)(17));
                                    gm_b0_1 t490 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t488, t489);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb11;
                                }
gm_lb41:;
                                gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 75, 14);
                            }
                        }
gm_lb11:;
                    }
                    {
                        goto gm_lb3;
                    }
                }
gm_lb10:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 65, 5);
            }
        }
gm_lb3:;
    }
    {
        void * t491 = gm_l0;
        gm_b16_8 t492 = gm_l5;
        gm_b16_8 t493;
        GM_ST(void *, (uint8_t *)&t493, (void *)(gm_s929lennfd3g6));
        GM_ST(uintptr_t, (uint8_t *)&t493 + 8, (uintptr_t)(4));
        gm_b16_8 t494 = gm_l4;
        gm_b16_8 t495 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t496 = GM_LD(gm_b16_8, ((uint8_t *)&t495));
        gm_b0_1 t497 = gm_f_define_helper_c1utd1n((void *)NULL, cx, NULL, t491, t492, t493, t494, t496);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t498 = gm_l5;
        F.ret = t498;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_eq_fn_5udvcnu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_eq_fn_5udvcnu F;
    void * gm_l0; /* h */
    void * gm_l1; /* ty */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* n */
    gm_b16_8 gm_l4; /* params */
    gm_b16_8 gm_l5; /* name */
    uint64_t gm_l7; /* p */
    gm_b16_8 gm_l8; /* ap */
    gm_b16_8 gm_l9; /* bp */
    gm_b16_8 gm_l10; /* c */
    gm_b16_8 gm_l11; /* c */
    gm_b16_8 gm_l12; /* elems */
    gm_b16_8 gm_l13; /* offs */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    gm_t88rcucg1b7uk gm_l17; /* et */
    gm_b16_8 gm_l18; /* f */
    gm_b16_8 gm_l19; /* os */
    uint64_t gm_l20; /* len */
    gm_t88rcucg1b7uk gm_l21; /* elem */
    uint64_t gm_l22; /* esz */
    gm_b16_8 gm_l23; /* f */
    gm_b16_8 gm_l24; /* os */
    gm_t88rcucg1b7uk gm_l25; /* elem */
    uint64_t gm_l26; /* esz */
    gm_b16_8 gm_l27; /* f */
    gm_b16_8 gm_l28; /* f */
    gm_t88rcucg1b7uk gm_l29; /* inner */
    gm_b16_8 gm_l30; /* f */
    uint64_t gm_l31; /* flag */
    gm_t88rcucg1b7uk gm_l32; /* err */
    gm_t88rcucg1b7uk gm_l33; /* ok */
    gm_b16_8 gm_l34; /* fe */
    gm_b16_8 gm_l35; /* fo */
    gm_b16_8 gm_l36; /* offs */
    uint64_t gm_l37; /* tg */
    gm_b16_8 gm_l38; /* pl */
    gm_t88rcucg1b7uk gm_l40; /* u */
    gm_b16_8 gm_l41; /* f */
    gm_b16_8 gm_l42; /* offs */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* i */
    gm_b16_8 gm_l47; /* f */
    gm_b16_8 gm_l48; /* os */
    gm_t88rcucg1b7uk gm_l49; /* tag */
    gm_b16_8 gm_l50; /* variants */
    gm_b16_8 gm_l51; /* offs */
    gm_b16_8 gm_l52; /* tc */
    gm_b16_8 gm_l53; /* <tmp> */
    uint64_t gm_l54; /* <tmp> */
    gm_t88rcucg1b7uk gm_l56; /* pt */
    gm_b16_8 gm_l57; /* f */
    gm_b16_8 gm_l58; /* os */
    GM_STACK_CHECK(&F, 5818u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l59;
    gm_t5v8n6qrn4rh4 gm_l60;
    gm_tlehlk3mrhb8h gm_l61;
    gm_tlcm4lvu3g1a8 gm_l62;
    gm_b16_8 gm_l63;
    gm_t8ta482bl6be0 gm_l64;
    {
        {
            {
                void * t43 = gm_l0;
                void * t44 = (void *)(((uint8_t *)t43) + 80);
                uint32_t t45 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                gm_f_get_gnmase9((void *)&gm_l59, t44, t45);
                uint8_t t46 = (uint8_t)((((uint8_t *)&gm_l59))[16] != 0);
                if (!t46) {
                    goto gm_lb2;
                }
                gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l59));
                gm_l3 = t47;
                gm_b16_8 t48 = gm_l3;
                F.ret = t48;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t49 = gm_l1;
        uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t49) + 1224));
        if (t50) {
            gm_b16_8 t51;
            GM_ST(void *, (uint8_t *)&t51, (void *)(gm_sfpbhobv3f9e4));
            GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(22));
            gm_l4 = t51;
        } else {
            gm_b16_8 t52;
            GM_ST(void *, (uint8_t *)&t52, (void *)(gm_sqg70d5uem21e));
            GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(34));
            gm_l4 = t52;
        }
        void * t53 = gm_l0;
        void * t54 = gm_l1;
        void * t55 = gm_l0;
        void * t56 = (void *)(((uint8_t *)t55) + 80);
        gm_b16_8 t57;
        GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sp2m434o2c1ha));
        GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(2));
        gm_t88rcucg1b7uk t58 = gm_l2;
        gm_b16_8 t59;
        GM_ST(void *, (uint8_t *)&t59, (void *)(gm_s929lennfd3g6));
        GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(4));
        gm_b16_8 t60 = gm_l4;
        gm_b16_8 t61 = gm_f_declare_helper_k8mi0a4_sso7d0d((void *)NULL, cx, NULL, t53, t54, t56, t57, t58, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t61;
        gm_trqfvmjtt4sij t62;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t62, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t62;
        void * t63 = gm_l1;
        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t63) + 8));
        gm_l7 = t64;
        void * t65 = gm_l1;
        gm_b16_8 t66;
        GM_ST(void *, (uint8_t *)&t66, (void *)(gm_so78814tnt5g5));
        GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(1));
        gm_b16_8 t67 = gm_f_hptr_pggno2s_sso7d0d((void *)NULL, cx, NULL, t65, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t67;
        void * t68 = gm_l1;
        gm_b16_8 t69;
        GM_ST(void *, (uint8_t *)&t69, (void *)(gm_s50pmptf3idds));
        GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(1));
        gm_b16_8 t70 = gm_f_hptr_pggno2s_sso7d0d((void *)NULL, cx, NULL, t68, t69);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t70;
        void * t71 = gm_l1;
        gm_t88rcucg1b7uk t72 = gm_l2;
        gm_f_repr_53quqki_sso7d0d((void *)&gm_l60, (void *)NULL, cx, NULL, t71, t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                {
                    {
                        {
                            uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t74 = (uint8_t)(t73 == ((uint8_t)0ULL));
                            if (!t74) {
                                goto gm_lb6;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t76 = (uint8_t)(t75 == ((uint8_t)1ULL));
                            if (!t76) {
                                goto gm_lb7;
                            }
                            goto gm_lb5;
                        }
gm_lb7:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t77 = gm_l1;
                    gm_t88rcucg1b7uk t78 = gm_l2;
                    gm_b16_8 t79 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t77, t78);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t79;
                    void * t80 = (void *)((uint8_t *)&F.l6);
                    gm_b16_8 t81 = gm_l10;
                    gm_b16_8 t82 = gm_l8;
                    gm_b16_8 t83 = gm_l10;
                    gm_b16_8 t84 = gm_l9;
                    gm_t0uuhaljsf410 t85;
                    GM_ST(gm_b16_8, ((uint8_t *)&t85 + 0), t81);
                    GM_ST(gm_b16_8, ((uint8_t *)&t85 + 16), t82);
                    GM_ST(gm_b16_8, ((uint8_t *)&t85 + 32), t83);
                    GM_ST(gm_b16_8, ((uint8_t *)&t85 + 48), t84);
                    gm_b0_1 t86 = gm_f_write_73v5eq2_sso7d0d((void *)NULL, cx, NULL, t80, &t85);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t88 = (uint8_t)(t87 == ((uint8_t)3ULL));
                    if (!t88) {
                        goto gm_lb8;
                    }
                    void * t89 = gm_l1;
                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t89) + 1224));
                    if (t90) {
                        gm_b16_8 t91;
                        GM_ST(void *, (uint8_t *)&t91, (void *)(gm_siblunnp4nahm));
                        GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(9));
                        gm_l11 = t91;
                    } else {
                        gm_b16_8 t92;
                        GM_ST(void *, (uint8_t *)&t92, (void *)(gm_s44ek1gecbajs));
                        GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(6));
                        gm_l11 = t92;
                    }
                    void * t93 = (void *)((uint8_t *)&F.l6);
                    gm_b16_8 t94 = gm_l11;
                    gm_b16_8 t95 = gm_l8;
                    gm_b16_8 t96 = gm_l11;
                    gm_b16_8 t97 = gm_l9;
                    gm_t0uuhaljsf410 t98;
                    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t94);
                    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 16), t95);
                    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 32), t96);
                    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 48), t97);
                    gm_b0_1 t99 = gm_f_write_73v5eq2_sso7d0d((void *)NULL, cx, NULL, t93, &t98);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb8:;
                {
                    uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t101 = (uint8_t)(t100 == ((uint8_t)2ULL));
                    if (!t101) {
                        goto gm_lb9;
                    }
                    void * t102 = (void *)((uint8_t *)&F.l6);
                    gm_b16_8 t103 = gm_l8;
                    gm_b16_8 t104 = gm_l9;
                    gm_t6j6smj7qoctu t105;
                    GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t103);
                    GM_ST(gm_b16_8, ((uint8_t *)&t105 + 16), t104);
                    gm_b0_1 t106 = gm_f_write_obt166k_sso7d0d((void *)NULL, cx, NULL, t102, &t105);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb9:;
                {
                    {
                        void * t107 = gm_l1;
                        gm_t88rcucg1b7uk t108 = gm_l2;
                        gm_f_kind_ghvav22((void *)&gm_l61, t107, GM_CONV(gm_csguankko4lmhd, t108));
                        {
                            {
                                {
                                    uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t110 = (uint8_t)(t109 == ((uint8_t)12ULL));
                                    if (!t110) {
                                        goto gm_lb12;
                                    }
                                    gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l61) + 8));
                                    gm_l12 = t111;
                                    void * t112 = gm_l1;
                                    gm_t88rcucg1b7uk t113 = gm_l2;
                                    gm_b16_8 t114 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t112, t113);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l13 = t114;
                                    gm_b16_8 t115 = gm_l12;
                                    gm_l14 = t115;
                                    gm_l15 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t116 = gm_l15;
                                            uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                            uint8_t t118 = (t116 < t117);
                                            if (!t118) {
                                                goto gm_lb13;
                                            }
                                            {
                                                uint64_t t119 = gm_l15;
                                                void * t120 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                uint64_t t122 = gm_l15;
                                                gm_t88rcucg1b7uk t123 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t120) + (uintptr_t)t122 * 4));
                                                gm_tlcm4lvu3g1a8 t124;
                                                GM_ST(uint32_t, (uint8_t *)&t124 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t124 + 0), t119);
                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t124 + 8), t123);
                                                gm_l62 = t124;
                                                {
                                                    {
                                                        uint64_t t125 = GM_LD(uint64_t, ((uint8_t *)&gm_l62));
                                                        gm_l16 = t125;
                                                        gm_t88rcucg1b7uk t126 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l62) + 8));
                                                        gm_l17 = t126;
                                                        void * t127 = gm_l0;
                                                        void * t128 = gm_l1;
                                                        gm_t88rcucg1b7uk t129 = gm_l17;
                                                        gm_b16_8 t130 = gm_f_eq_fn_5udvcnu_sso7d0d((void *)NULL, cx, NULL, t127, t128, t129);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l18 = t130;
                                                        void * t131 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                                        uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                                        uint64_t t133 = gm_l16;
                                                        if ((uintptr_t)t133 >= (uintptr_t)(t132)) gm_trap_index((uintptr_t)t133, t132, gm_srckg9scnip7e8g, 80, 44);
                                                        uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)t131) + (uintptr_t)t133 * 8));
                                                        gm_t4ce0jd3tdro4 t135;
                                                        GM_ST(uint64_t, ((uint8_t *)&t135 + 0), t134);
                                                        gm_b16_8 t136 = gm_f_format_1amnh72_sso7d0d((void *)NULL, cx, NULL, t135);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l19 = t136;
                                                        void * t137 = (void *)((uint8_t *)&F.l6);
                                                        gm_b16_8 t138 = gm_l18;
                                                        void * t139 = gm_l1;
                                                        gm_b16_8 t140;
                                                        GM_ST(void *, (uint8_t *)&t140, (void *)(gm_so78814tnt5g5));
                                                        GM_ST(uintptr_t, (uint8_t *)&t140 + 8, (uintptr_t)(1));
                                                        gm_b16_8 t141 = gm_l19;
                                                        gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&t141));
                                                        gm_b16_8 t143 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t139, t140, t142);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t144 = gm_l1;
                                                        gm_b16_8 t145;
                                                        GM_ST(void *, (uint8_t *)&t145, (void *)(gm_s50pmptf3idds));
                                                        GM_ST(uintptr_t, (uint8_t *)&t145 + 8, (uintptr_t)(1));
                                                        gm_b16_8 t146 = gm_l19;
                                                        gm_b16_8 t147 = GM_LD(gm_b16_8, ((uint8_t *)&t146));
                                                        gm_b16_8 t148 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t144, t145, t147);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_tfeab279c16rr t149;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 0), t138);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 16), t143);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 32), t148);
                                                        gm_b0_1 t150 = gm_f_write_rv5erhl_sso7d0d((void *)NULL, cx, NULL, t137, &t149);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb16;
                                                    }
gm_lb17:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 78, 17);
                                                }
gm_lb16:;
                                            }
gm_lb15:;
                                            uint64_t t151 = gm_l15;
                                            uint64_t t152 = (uint64_t)((uint64_t)t151 + (uint64_t)((uint64_t)1ULL));
                                            gm_l15 = t152;
                                        }
                                    }
gm_lb13:;
                                    void * t153 = (void *)((uint8_t *)&F.l6);
                                    gm_b16_8 t154;
                                    GM_ST(void *, (uint8_t *)&t154, (void *)(gm_shmmkvp83pr05));
                                    GM_ST(uintptr_t, (uint8_t *)&t154 + 8, (uintptr_t)(17));
                                    gm_b0_1 t155 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t153, t154);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb11;
                                }
gm_lb12:;
                            }
                            {
                                {
                                    uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t157 = (uint8_t)(t156 == ((uint8_t)11ULL));
                                    if (!t157) {
                                        goto gm_lb18;
                                    }
                                    uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l61) + 8));
                                    gm_l20 = t158;
                                    gm_t88rcucg1b7uk t159 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l61) + 8) + 8));
                                    gm_l21 = t159;
                                    void * t160 = gm_l1;
                                    gm_t88rcucg1b7uk t161 = gm_l21;
                                    uint64_t t162 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t160, t161);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l22 = t162;
                                    void * t163 = gm_l1;
                                    gm_t88rcucg1b7uk t164 = gm_l21;
                                    uint8_t t165 = gm_f_bytewise_eq_e8jgutj_sso7d0d((void *)NULL, cx, NULL, t163, t164);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    if (t165) {
                                        void * t166 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t167 = gm_l8;
                                        gm_b16_8 t168 = gm_l9;
                                        uint64_t t169 = gm_l20;
                                        uint64_t t170 = gm_l22;
                                        uint64_t r171; bool o172 = __builtin_mul_overflow(t169, t170, &r171);
                                        if (o172) gm_trap("integer overflow in `*`", gm_srckg9scnip7e8g, 88, 78);
                                        uint64_t t173 = r171;
                                        gm_tftksr4op114e t174;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t174 + 0), t167);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t174 + 16), t168);
                                        GM_ST(uint64_t, ((uint8_t *)&t174 + 32), t173);
                                        gm_b0_1 t175 = gm_f_write_nh6cujt_sso7d0d((void *)NULL, cx, NULL, t166, &t174);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    } else {
                                        void * t176 = gm_l0;
                                        void * t177 = gm_l1;
                                        gm_t88rcucg1b7uk t178 = gm_l21;
                                        gm_b16_8 t179 = gm_f_eq_fn_5udvcnu_sso7d0d((void *)NULL, cx, NULL, t176, t177, t178);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l23 = t179;
                                        uint64_t t180 = gm_l22;
                                        gm_t4ce0jd3tdro4 t181;
                                        GM_ST(uint64_t, ((uint8_t *)&t181 + 0), t180);
                                        gm_b16_8 t182 = gm_f_format_pkralb0_sso7d0d((void *)NULL, cx, NULL, t181);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l24 = t182;
                                        void * t183 = (void *)((uint8_t *)&F.l6);
                                        uint64_t t184 = gm_l20;
                                        gm_b16_8 t185 = gm_l23;
                                        void * t186 = gm_l1;
                                        gm_b16_8 t187;
                                        GM_ST(void *, (uint8_t *)&t187, (void *)(gm_so78814tnt5g5));
                                        GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(1));
                                        gm_b16_8 t188 = gm_l24;
                                        gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&t188));
                                        gm_b16_8 t190 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t186, t187, t189);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t191 = gm_l1;
                                        gm_b16_8 t192;
                                        GM_ST(void *, (uint8_t *)&t192, (void *)(gm_s50pmptf3idds));
                                        GM_ST(uintptr_t, (uint8_t *)&t192 + 8, (uintptr_t)(1));
                                        gm_b16_8 t193 = gm_l24;
                                        gm_b16_8 t194 = GM_LD(gm_b16_8, ((uint8_t *)&t193));
                                        gm_b16_8 t195 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t191, t192, t194);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tqf6mlug120km t196;
                                        GM_ST(uint64_t, ((uint8_t *)&t196 + 0), t184);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t196 + 8), t185);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t196 + 24), t190);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t196 + 40), t195);
                                        gm_b0_1 t197 = gm_f_write_02vfkkj_sso7d0d((void *)NULL, cx, NULL, t183, &t196);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t198 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t199;
                                        GM_ST(void *, (uint8_t *)&t199, (void *)(gm_shmmkvp83pr05));
                                        GM_ST(uintptr_t, (uint8_t *)&t199 + 8, (uintptr_t)(17));
                                        gm_b0_1 t200 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t198, t199);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb11;
                                }
gm_lb18:;
                                {
                                    uint8_t t201 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t202 = (uint8_t)(t201 == ((uint8_t)10ULL));
                                    if (!t202) {
                                        goto gm_lb19;
                                    }
                                    gm_t88rcucg1b7uk t203 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l61) + 8) + 4));
                                    gm_l25 = t203;
                                    void * t204 = gm_l1;
                                    gm_t88rcucg1b7uk t205 = gm_l25;
                                    uint64_t t206 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t204, t205);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l26 = t206;
                                    {
                                        void * t207 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t208 = gm_l8;
                                        uint64_t t209 = gm_l7;
                                        gm_t3877pk7lv748 t210;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 0), t208);
                                        GM_ST(uint64_t, ((uint8_t *)&t210 + 16), t209);
                                        gm_b0_1 t211 = gm_f_write_hdvvjbk_sso7d0d((void *)NULL, cx, NULL, t207, &t210);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    {
                                        void * t212 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t213 = gm_l9;
                                        uint64_t t214 = gm_l7;
                                        gm_t3877pk7lv748 t215;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t215 + 0), t213);
                                        GM_ST(uint64_t, ((uint8_t *)&t215 + 16), t214);
                                        gm_b0_1 t216 = gm_f_write_g8s807k_sso7d0d((void *)NULL, cx, NULL, t212, &t215);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t217 = gm_l1;
                                    uint8_t t218 = GM_LD(uint8_t, (((uint8_t *)t217) + 1224));
                                    if (t218) {
                                        void * t219 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t220;
                                        GM_ST(void *, (uint8_t *)&t220, (void *)(gm_skqca6hfr9kpi));
                                        GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(29));
                                        gm_b0_1 t221 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t219, t220);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t222 = (void *)((uint8_t *)&F.l6);
                                        uint64_t t223 = gm_l26;
                                        gm_t4ce0jd3tdro4 t224;
                                        GM_ST(uint64_t, ((uint8_t *)&t224 + 0), t223);
                                        gm_b0_1 t225 = gm_f_write_4hbbgbv_sso7d0d((void *)NULL, cx, NULL, t222, t224);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t226 = (void *)((uint8_t *)&F.l6);
                                        uint64_t t227 = gm_l26;
                                        gm_t4ce0jd3tdro4 t228;
                                        GM_ST(uint64_t, ((uint8_t *)&t228 + 0), t227);
                                        gm_b0_1 t229 = gm_f_write_6kr13cv_sso7d0d((void *)NULL, cx, NULL, t226, t228);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t230 = gm_l1;
                                        gm_t88rcucg1b7uk t231 = gm_l25;
                                        uint8_t t232 = gm_f_bytewise_eq_e8jgutj_sso7d0d((void *)NULL, cx, NULL, t230, t231);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        if (t232) {
                                            void * t233 = (void *)((uint8_t *)&F.l6);
                                            uint64_t t234 = gm_l26;
                                            gm_t4ce0jd3tdro4 t235;
                                            GM_ST(uint64_t, ((uint8_t *)&t235 + 0), t234);
                                            gm_b0_1 t236 = gm_f_write_ohsle4r_sso7d0d((void *)NULL, cx, NULL, t233, t235);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        } else {
                                            void * t237 = gm_l0;
                                            void * t238 = gm_l1;
                                            gm_t88rcucg1b7uk t239 = gm_l25;
                                            gm_b16_8 t240 = gm_f_eq_fn_5udvcnu_sso7d0d((void *)NULL, cx, NULL, t237, t238, t239);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l27 = t240;
                                            void * t241 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t242 = gm_l27;
                                            uint64_t t243 = gm_l26;
                                            uint64_t t244 = gm_l26;
                                            gm_tgbgti82mf879 t245;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t245 + 0), t242);
                                            GM_ST(uint64_t, ((uint8_t *)&t245 + 16), t243);
                                            GM_ST(uint64_t, ((uint8_t *)&t245 + 24), t244);
                                            gm_b0_1 t246 = gm_f_write_7ac1l11_sso7d0d((void *)NULL, cx, NULL, t241, &t245);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t247 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t248;
                                            GM_ST(void *, (uint8_t *)&t248, (void *)(gm_shmmkvp83pr05));
                                            GM_ST(uintptr_t, (uint8_t *)&t248 + 8, (uintptr_t)(17));
                                            gm_b0_1 t249 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t247, t248);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                    } else {
                                        void * t250 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t251;
                                        GM_ST(void *, (uint8_t *)&t251, (void *)(gm_sor8flejv9lfq));
                                        GM_ST(uintptr_t, (uint8_t *)&t251 + 8, (uintptr_t)(66));
                                        gm_b0_1 t252 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t250, t251);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t253 = gm_l1;
                                        gm_t88rcucg1b7uk t254 = gm_l25;
                                        uint8_t t255 = gm_f_bytewise_eq_e8jgutj_sso7d0d((void *)NULL, cx, NULL, t253, t254);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        if (t255) {
                                            void * t256 = (void *)((uint8_t *)&F.l6);
                                            uint64_t t257 = gm_l26;
                                            gm_t4ce0jd3tdro4 t258;
                                            GM_ST(uint64_t, ((uint8_t *)&t258 + 0), t257);
                                            gm_b0_1 t259 = gm_f_write_ho6u1fd_sso7d0d((void *)NULL, cx, NULL, t256, t258);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        } else {
                                            void * t260 = gm_l0;
                                            void * t261 = gm_l1;
                                            gm_t88rcucg1b7uk t262 = gm_l25;
                                            gm_b16_8 t263 = gm_f_eq_fn_5udvcnu_sso7d0d((void *)NULL, cx, NULL, t260, t261, t262);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l28 = t263;
                                            void * t264 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t265 = gm_l28;
                                            uint64_t t266 = gm_l26;
                                            uint64_t t267 = gm_l26;
                                            gm_tgbgti82mf879 t268;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t268 + 0), t265);
                                            GM_ST(uint64_t, ((uint8_t *)&t268 + 16), t266);
                                            GM_ST(uint64_t, ((uint8_t *)&t268 + 24), t267);
                                            gm_b0_1 t269 = gm_f_write_qvj9qj9_sso7d0d((void *)NULL, cx, NULL, t264, &t268);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t270 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t271;
                                            GM_ST(void *, (uint8_t *)&t271, (void *)(gm_shmmkvp83pr05));
                                            GM_ST(uintptr_t, (uint8_t *)&t271 + 8, (uintptr_t)(17));
                                            gm_b0_1 t272 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t270, t271);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                    }
                                    goto gm_lb11;
                                }
gm_lb19:;
                            }
                            {
                                {
                                    uint8_t t273 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t274 = (uint8_t)(t273 == ((uint8_t)13ULL));
                                    if (!t274) {
                                        goto gm_lb20;
                                    }
                                    gm_t88rcucg1b7uk t275 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l61) + 8));
                                    gm_l29 = t275;
                                    void * t276 = gm_l0;
                                    void * t277 = gm_l1;
                                    gm_t88rcucg1b7uk t278 = gm_l29;
                                    gm_b16_8 t279 = gm_f_eq_fn_5udvcnu_sso7d0d((void *)NULL, cx, NULL, t276, t277, t278);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l30 = t279;
                                    void * t280 = gm_l1;
                                    gm_t88rcucg1b7uk t281 = gm_l2;
                                    gm_b16_8 t282 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t280, t281);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l63 = t282;
                                    void * t283 = GM_LD(void *, ((uint8_t *)&gm_l63));
                                    uint64_t t284 = GM_LD(uint64_t, (((uint8_t *)&gm_l63) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t284)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t284, gm_srckg9scnip7e8g, 124, 25);
                                    uint64_t t285 = GM_LD(uint64_t, (((uint8_t *)t283) + (uintptr_t)((uint64_t)1ULL) * 8));
                                    gm_l31 = t285;
                                    {
                                        void * t286 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t287 = gm_l8;
                                        uint64_t t288 = gm_l31;
                                        gm_b16_8 t289 = gm_l9;
                                        uint64_t t290 = gm_l31;
                                        gm_thddbqb6snabm t291;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t291 + 0), t287);
                                        GM_ST(uint64_t, ((uint8_t *)&t291 + 16), t288);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t291 + 24), t289);
                                        GM_ST(uint64_t, ((uint8_t *)&t291 + 40), t290);
                                        gm_b0_1 t292 = gm_f_write_leijs0t_sso7d0d((void *)NULL, cx, NULL, t286, &t291);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    {
                                        void * t293 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t294 = gm_l8;
                                        uint64_t t295 = gm_l31;
                                        gm_b16_8 t296 = gm_l30;
                                        gm_tq3m5qgvkpje8 t297;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t297 + 0), t294);
                                        GM_ST(uint64_t, ((uint8_t *)&t297 + 16), t295);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t297 + 24), t296);
                                        gm_b0_1 t298 = gm_f_write_nohcb2r_sso7d0d((void *)NULL, cx, NULL, t293, &t297);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb11;
                                }
gm_lb20:;
                                {
                                    uint8_t t299 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t300 = (uint8_t)(t299 == ((uint8_t)14ULL));
                                    if (!t300) {
                                        goto gm_lb21;
                                    }
                                    gm_t88rcucg1b7uk t301 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l61) + 8));
                                    gm_l32 = t301;
                                    gm_t88rcucg1b7uk t302 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l61) + 8) + 4));
                                    gm_l33 = t302;
                                    void * t303 = gm_l0;
                                    void * t304 = gm_l1;
                                    gm_t88rcucg1b7uk t305 = gm_l32;
                                    gm_b16_8 t306 = gm_f_eq_fn_5udvcnu_sso7d0d((void *)NULL, cx, NULL, t303, t304, t305);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l34 = t306;
                                    void * t307 = gm_l0;
                                    void * t308 = gm_l1;
                                    gm_t88rcucg1b7uk t309 = gm_l33;
                                    gm_b16_8 t310 = gm_f_eq_fn_5udvcnu_sso7d0d((void *)NULL, cx, NULL, t307, t308, t309);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l35 = t310;
                                    void * t311 = gm_l1;
                                    gm_t88rcucg1b7uk t312 = gm_l2;
                                    gm_b16_8 t313 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t311, t312);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l36 = t313;
                                    void * t314 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                    uint64_t t315 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t315)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t315, gm_srckg9scnip7e8g, 132, 23);
                                    uint64_t t316 = GM_LD(uint64_t, (((uint8_t *)t314) + (uintptr_t)((uint64_t)0ULL) * 8));
                                    gm_l37 = t316;
                                    void * t317 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                    uint64_t t318 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t318)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t318, gm_srckg9scnip7e8g, 133, 40);
                                    uint64_t t319 = GM_LD(uint64_t, (((uint8_t *)t317) + (uintptr_t)((uint64_t)1ULL) * 8));
                                    gm_t4ce0jd3tdro4 t320;
                                    GM_ST(uint64_t, ((uint8_t *)&t320 + 0), t319);
                                    gm_b16_8 t321 = gm_f_format_1amnh72_sso7d0d((void *)NULL, cx, NULL, t320);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l38 = t321;
                                    {
                                        void * t322 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t323 = gm_l8;
                                        uint64_t t324 = gm_l37;
                                        gm_b16_8 t325 = gm_l9;
                                        uint64_t t326 = gm_l37;
                                        gm_thddbqb6snabm t327;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t327 + 0), t323);
                                        GM_ST(uint64_t, ((uint8_t *)&t327 + 16), t324);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t327 + 24), t325);
                                        GM_ST(uint64_t, ((uint8_t *)&t327 + 40), t326);
                                        gm_b0_1 t328 = gm_f_write_rda2bcd_sso7d0d((void *)NULL, cx, NULL, t322, &t327);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    {
                                        void * t329 = (void *)((uint8_t *)&F.l6);
                                        gm_b16_8 t330 = gm_l8;
                                        uint64_t t331 = gm_l37;
                                        gm_b16_8 t332 = gm_l34;
                                        void * t333 = gm_l1;
                                        gm_b16_8 t334;
                                        GM_ST(void *, (uint8_t *)&t334, (void *)(gm_so78814tnt5g5));
                                        GM_ST(uintptr_t, (uint8_t *)&t334 + 8, (uintptr_t)(1));
                                        gm_b16_8 t335 = gm_l38;
                                        gm_b16_8 t336 = GM_LD(gm_b16_8, ((uint8_t *)&t335));
                                        gm_b16_8 t337 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t333, t334, t336);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t338 = gm_l1;
                                        gm_b16_8 t339;
                                        GM_ST(void *, (uint8_t *)&t339, (void *)(gm_s50pmptf3idds));
                                        GM_ST(uintptr_t, (uint8_t *)&t339 + 8, (uintptr_t)(1));
                                        gm_b16_8 t340 = gm_l38;
                                        gm_b16_8 t341 = GM_LD(gm_b16_8, ((uint8_t *)&t340));
                                        gm_b16_8 t342 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t338, t339, t341);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t343 = gm_l35;
                                        void * t344 = gm_l1;
                                        gm_b16_8 t345;
                                        GM_ST(void *, (uint8_t *)&t345, (void *)(gm_so78814tnt5g5));
                                        GM_ST(uintptr_t, (uint8_t *)&t345 + 8, (uintptr_t)(1));
                                        gm_b16_8 t346 = gm_l38;
                                        gm_b16_8 t347 = GM_LD(gm_b16_8, ((uint8_t *)&t346));
                                        gm_b16_8 t348 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t344, t345, t347);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t349 = gm_l1;
                                        gm_b16_8 t350;
                                        GM_ST(void *, (uint8_t *)&t350, (void *)(gm_s50pmptf3idds));
                                        GM_ST(uintptr_t, (uint8_t *)&t350 + 8, (uintptr_t)(1));
                                        gm_b16_8 t351 = gm_l38;
                                        gm_b16_8 t352 = GM_LD(gm_b16_8, ((uint8_t *)&t351));
                                        gm_b16_8 t353 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t349, t350, t352);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tqlnn8huvv6vj t354;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 0), t330);
                                        GM_ST(uint64_t, ((uint8_t *)&t354 + 16), t331);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 24), t332);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 40), t337);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 56), t342);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 72), t343);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 88), t348);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t354 + 104), t353);
                                        gm_b0_1 t355 = gm_f_write_1rmqphg_sso7d0d((void *)NULL, cx, NULL, t329, &t354);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb11;
                                }
gm_lb21:;
                            }
                            {
                                {
                                    uint8_t t356 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t357 = (uint8_t)(t356 == ((uint8_t)17ULL));
                                    if (!t357) {
                                        goto gm_lb22;
                                    }
                                    void * t358 = gm_l1;
                                    gm_t88rcucg1b7uk t359 = gm_l2;
                                    void * t360 = gm_f_adt_of_gej99vn(t358, GM_CONV(gm_csguankko4lmhd, t359));
                                    {
                                        {
                                            uint8_t t361 = GM_LD(uint8_t, ((((uint8_t *)t360) + 24) + 0));
                                            uint8_t t362 = (uint8_t)(t361 == ((uint8_t)0ULL));
                                            if (!t362) {
                                                goto gm_lb24;
                                            }
                                            memmove(((uint8_t *)&F.l39), ((((uint8_t *)t360) + 24) + 8), 48);
                                            {
                                                {
                                                    uint8_t t363 = (uint8_t)(((((uint8_t *)&F.l39) + 40))[4] != 0);
                                                    if (!t363) {
                                                        goto gm_lb26;
                                                    }
                                                    gm_t88rcucg1b7uk t364 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l39) + 40));
                                                    gm_l40 = t364;
                                                    void * t365 = gm_l0;
                                                    void * t366 = gm_l1;
                                                    gm_t88rcucg1b7uk t367 = gm_l40;
                                                    gm_b16_8 t368 = gm_f_eq_fn_5udvcnu_sso7d0d((void *)NULL, cx, NULL, t365, t366, t367);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l41 = t368;
                                                    void * t369 = (void *)((uint8_t *)&F.l6);
                                                    gm_b16_8 t370 = gm_l41;
                                                    gm_tnpifv20irnph t371;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t371 + 0), t370);
                                                    gm_b0_1 t372 = gm_f_write_96p75mj_sso7d0d((void *)NULL, cx, NULL, t369, t371);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb25;
                                                }
gm_lb26:;
                                                void * t373 = gm_l1;
                                                gm_t88rcucg1b7uk t374 = gm_l2;
                                                gm_b16_8 t375 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t373, t374);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l42 = t375;
                                                gm_b16_8 t376 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
                                                gm_b16_8 t377 = GM_LD(gm_b16_8, ((uint8_t *)&t376));
                                                gm_l43 = t377;
                                                gm_l44 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t378 = gm_l44;
                                                        uint64_t t379 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                                        uint8_t t380 = (t378 < t379);
                                                        if (!t380) {
                                                            goto gm_lb27;
                                                        }
                                                        {
                                                            {
                                                                uint64_t t381 = gm_l44;
                                                                void * t382 = GM_LD(void *, ((uint8_t *)&gm_l43));
                                                                uint64_t t383 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                                                uint64_t t384 = gm_l44;
                                                                gm_t0mglksrkfa5e t385 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t382) + (uintptr_t)t384 * 40));
                                                                GM_ST(uint64_t, ((uint8_t *)&gm_l64 + 0), t381);
                                                                GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l64 + 8), t385);
                                                            }
                                                            {
                                                                {
                                                                    uint64_t t386 = GM_LD(uint64_t, ((uint8_t *)&gm_l64));
                                                                    gm_l45 = t386;
                                                                    {
                                                                        memmove(((uint8_t *)&F.l46), (((uint8_t *)&gm_l64) + 8), 40);
                                                                    }
                                                                    void * t387 = gm_l0;
                                                                    void * t388 = gm_l1;
                                                                    gm_t88rcucg1b7uk t389 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l46) + 16));
                                                                    gm_b16_8 t390 = gm_f_eq_fn_5udvcnu_sso7d0d((void *)NULL, cx, NULL, t387, t388, t389);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l47 = t390;
                                                                    void * t391 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                                                    uint64_t t392 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                    uint64_t t393 = gm_l45;
                                                                    if ((uintptr_t)t393 >= (uintptr_t)(t392)) gm_trap_index((uintptr_t)t393, t392, gm_srckg9scnip7e8g, 146, 52);
                                                                    uint64_t t394 = GM_LD(uint64_t, (((uint8_t *)t391) + (uintptr_t)t393 * 8));
                                                                    gm_t4ce0jd3tdro4 t395;
                                                                    GM_ST(uint64_t, ((uint8_t *)&t395 + 0), t394);
                                                                    gm_b16_8 t396 = gm_f_format_1amnh72_sso7d0d((void *)NULL, cx, NULL, t395);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l48 = t396;
                                                                    {
                                                                        void * t397 = (void *)((uint8_t *)&F.l6);
                                                                        gm_b16_8 t398 = gm_l47;
                                                                        void * t399 = gm_l1;
                                                                        gm_b16_8 t400;
                                                                        GM_ST(void *, (uint8_t *)&t400, (void *)(gm_so78814tnt5g5));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t400 + 8, (uintptr_t)(1));
                                                                        gm_b16_8 t401 = gm_l48;
                                                                        gm_b16_8 t402 = GM_LD(gm_b16_8, ((uint8_t *)&t401));
                                                                        gm_b16_8 t403 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t399, t400, t402);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        void * t404 = gm_l1;
                                                                        gm_b16_8 t405;
                                                                        GM_ST(void *, (uint8_t *)&t405, (void *)(gm_s50pmptf3idds));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t405 + 8, (uintptr_t)(1));
                                                                        gm_b16_8 t406 = gm_l48;
                                                                        gm_b16_8 t407 = GM_LD(gm_b16_8, ((uint8_t *)&t406));
                                                                        gm_b16_8 t408 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t404, t405, t407);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tfeab279c16rr t409;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t409 + 0), t398);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t409 + 16), t403);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t409 + 32), t408);
                                                                        gm_b0_1 t410 = gm_f_write_rv5erhl_sso7d0d((void *)NULL, cx, NULL, t397, &t409);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    goto gm_lb30;
                                                                }
gm_lb31:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 144, 25);
                                                            }
gm_lb30:;
                                                        }
gm_lb29:;
                                                        uint64_t t411 = gm_l44;
                                                        uint64_t t412 = (uint64_t)((uint64_t)t411 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l44 = t412;
                                                    }
                                                }
gm_lb27:;
                                                void * t413 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t414;
                                                GM_ST(void *, (uint8_t *)&t414, (void *)(gm_shmmkvp83pr05));
                                                GM_ST(uintptr_t, (uint8_t *)&t414 + 8, (uintptr_t)(17));
                                                gm_b0_1 t415 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t413, t414);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
gm_lb25:;
                                            goto gm_lb23;
                                        }
gm_lb24:;
                                        {
                                            uint8_t t416 = GM_LD(uint8_t, ((((uint8_t *)t360) + 24) + 0));
                                            uint8_t t417 = (uint8_t)(t416 == ((uint8_t)1ULL));
                                            if (!t417) {
                                                goto gm_lb32;
                                            }
                                            gm_t88rcucg1b7uk t418 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t360) + 24) + 8));
                                            gm_l49 = t418;
                                            gm_b16_8 t419 = GM_LD(gm_b16_8, (((((uint8_t *)t360) + 24) + 8) + 8));
                                            gm_l50 = t419;
                                            void * t420 = gm_l1;
                                            gm_t88rcucg1b7uk t421 = gm_l2;
                                            gm_b16_8 t422 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t420, t421);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l51 = t422;
                                            void * t423 = gm_l1;
                                            gm_t88rcucg1b7uk t424 = gm_l49;
                                            gm_b16_8 t425 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t423, t424);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l52 = t425;
                                            void * t426 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t427 = gm_l52;
                                            gm_b16_8 t428 = gm_l52;
                                            gm_b16_8 t429 = gm_l8;
                                            void * t430 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                            uint64_t t431 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t431)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t431, gm_srckg9scnip7e8g, 155, 103);
                                            uint64_t t432 = GM_LD(uint64_t, (((uint8_t *)t430) + (uintptr_t)((uint64_t)0ULL) * 8));
                                            gm_b16_8 t433 = gm_l52;
                                            gm_b16_8 t434 = gm_l9;
                                            void * t435 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                            uint64_t t436 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t436)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t436, gm_srckg9scnip7e8g, 155, 120);
                                            uint64_t t437 = GM_LD(uint64_t, (((uint8_t *)t435) + (uintptr_t)((uint64_t)0ULL) * 8));
                                            gm_t6c76nbhjmr4q t438;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t438 + 0), t427);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t438 + 16), t428);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t438 + 32), t429);
                                            GM_ST(uint64_t, ((uint8_t *)&t438 + 48), t432);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t438 + 56), t433);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t438 + 72), t434);
                                            GM_ST(uint64_t, ((uint8_t *)&t438 + 88), t437);
                                            gm_b0_1 t439 = gm_f_write_ofdklj8_sso7d0d((void *)NULL, cx, NULL, t426, &t438);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t440 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t441;
                                            GM_ST(void *, (uint8_t *)&t441, (void *)(gm_shm5oj4temhh6));
                                            GM_ST(uintptr_t, (uint8_t *)&t441 + 8, (uintptr_t)(32));
                                            gm_b0_1 t442 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t440, t441);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t443 = gm_l50;
                                            gm_l53 = t443;
                                            gm_l54 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t444 = gm_l54;
                                                    uint64_t t445 = GM_LD(uint64_t, (((uint8_t *)&gm_l53) + 8));
                                                    uint8_t t446 = (t444 < t445);
                                                    if (!t446) {
                                                        goto gm_lb33;
                                                    }
                                                    {
                                                        void * t447 = GM_LD(void *, ((uint8_t *)&gm_l53));
                                                        uint64_t t448 = GM_LD(uint64_t, (((uint8_t *)&gm_l53) + 8));
                                                        uint64_t t449 = gm_l54;
                                                        {
                                                            {
                                                                memmove(((uint8_t *)&F.l55), (((uint8_t *)t447) + (uintptr_t)t449 * 72), 72);
                                                                {
                                                                    {
                                                                        uint8_t t450 = (uint8_t)(((((uint8_t *)&F.l55) + 16))[4] != 0);
                                                                        if (!t450) {
                                                                            goto gm_lb39;
                                                                        }
                                                                        gm_t88rcucg1b7uk t451 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l55) + 16));
                                                                        gm_l56 = t451;
                                                                        void * t452 = gm_l0;
                                                                        void * t453 = gm_l1;
                                                                        gm_t88rcucg1b7uk t454 = gm_l56;
                                                                        gm_b16_8 t455 = gm_f_eq_fn_5udvcnu_sso7d0d((void *)NULL, cx, NULL, t452, t453, t454);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l57 = t455;
                                                                        void * t456 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                                                        uint64_t t457 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t457)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t457, gm_srckg9scnip7e8g, 160, 52);
                                                                        uint64_t t458 = GM_LD(uint64_t, (((uint8_t *)t456) + (uintptr_t)((uint64_t)1ULL) * 8));
                                                                        gm_t4ce0jd3tdro4 t459;
                                                                        GM_ST(uint64_t, ((uint8_t *)&t459 + 0), t458);
                                                                        gm_b16_8 t460 = gm_f_format_1amnh72_sso7d0d((void *)NULL, cx, NULL, t459);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l58 = t460;
                                                                        {
                                                                            void * t461 = (void *)((uint8_t *)&F.l6);
                                                                            gm_b16_8 t462 = gm_l52;
                                                                            gm_b16_8 t463 = gm_f_to_decimal_8bshn5b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l55) + 24)));
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t464 = GM_LD(gm_b16_8, ((uint8_t *)&t463));
                                                                            gm_b16_8 t465 = gm_l57;
                                                                            void * t466 = gm_l1;
                                                                            gm_b16_8 t467;
                                                                            GM_ST(void *, (uint8_t *)&t467, (void *)(gm_so78814tnt5g5));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t467 + 8, (uintptr_t)(1));
                                                                            gm_b16_8 t468 = gm_l58;
                                                                            gm_b16_8 t469 = GM_LD(gm_b16_8, ((uint8_t *)&t468));
                                                                            gm_b16_8 t470 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t466, t467, t469);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            void * t471 = gm_l1;
                                                                            gm_b16_8 t472;
                                                                            GM_ST(void *, (uint8_t *)&t472, (void *)(gm_s50pmptf3idds));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t472 + 8, (uintptr_t)(1));
                                                                            gm_b16_8 t473 = gm_l58;
                                                                            gm_b16_8 t474 = GM_LD(gm_b16_8, ((uint8_t *)&t473));
                                                                            gm_b16_8 t475 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t471, t472, t474);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_tud7oovfvnf43 t476;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t476 + 0), t462);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t476 + 16), t464);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t476 + 32), t465);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t476 + 48), t470);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t476 + 64), t475);
                                                                            gm_b0_1 t477 = gm_f_write_9miuese_sso7d0d((void *)NULL, cx, NULL, t461, &t476);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        goto gm_lb38;
                                                                    }
gm_lb39:;
                                                                }
gm_lb38:;
                                                                goto gm_lb36;
                                                            }
gm_lb37:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 157, 21);
                                                        }
gm_lb36:;
                                                    }
gm_lb35:;
                                                    uint64_t t478 = gm_l54;
                                                    uint64_t t479 = (uint64_t)((uint64_t)t478 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l54 = t479;
                                                }
                                            }
gm_lb33:;
                                            void * t480 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t481;
                                            GM_ST(void *, (uint8_t *)&t481, (void *)(gm_shmmkvp83pr05));
                                            GM_ST(uintptr_t, (uint8_t *)&t481 + 8, (uintptr_t)(17));
                                            gm_b0_1 t482 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t480, t481);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb23;
                                        }
gm_lb32:;
                                        {
                                            uint8_t t483 = GM_LD(uint8_t, ((((uint8_t *)t360) + 24) + 0));
                                            uint8_t t484 = (uint8_t)(t483 == ((uint8_t)2ULL));
                                            if (!t484) {
                                                goto gm_lb40;
                                            }
                                            void * t485 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t486;
                                            GM_ST(void *, (uint8_t *)&t486, (void *)(gm_sug64ltbhov0m));
                                            GM_ST(uintptr_t, (uint8_t *)&t486 + 8, (uintptr_t)(18));
                                            gm_b0_1 t487 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t485, t486);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb23;
                                        }
gm_lb40:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 137, 27);
                                    }
gm_lb23:;
                                    goto gm_lb11;
                                }
gm_lb22:;
                            }
                            {
                                {
                                    void * t488 = (void *)((uint8_t *)&F.l6);
                                    gm_b16_8 t489;
                                    GM_ST(void *, (uint8_t *)&t489, (void *)(gm_shmmkvp83pr05));
                                    GM_ST(uintptr_t, (uint8_t *)&t489 + 8, (uintptr_t)(17));
                                    gm_b0_1 t490 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t488, t489);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb11;
                                }
gm_lb41:;
                                gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 75, 14);
                            }
                        }
gm_lb11:;
                    }
                    {
                        goto gm_lb3;
                    }
                }
gm_lb10:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 65, 5);
            }
        }
gm_lb3:;
    }
    {
        void * t491 = gm_l0;
        gm_b16_8 t492 = gm_l5;
        gm_b16_8 t493;
        GM_ST(void *, (uint8_t *)&t493, (void *)(gm_s929lennfd3g6));
        GM_ST(uintptr_t, (uint8_t *)&t493 + 8, (uintptr_t)(4));
        gm_b16_8 t494 = gm_l4;
        gm_b16_8 t495 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t496 = GM_LD(gm_b16_8, ((uint8_t *)&t495));
        gm_b0_1 t497 = gm_f_define_helper_c1utd1n_sso7d0d((void *)NULL, cx, NULL, t491, t492, t493, t494, t496);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t498 = gm_l5;
        F.ret = t498;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hash_elems_7gnr39c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_hash_elems_7gnr39c F;
    void * gm_l0; /* h */
    void * gm_l1; /* ty */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    gm_b16_8 gm_l3; /* data */
    gm_b16_8 gm_l4; /* count */
    uint8_t gm_l5; /* signed */
    uint32_t gm_l6; /* bits */
    gm_b16_8 gm_l7; /* dp */
    gm_b16_8 gm_l8; /* at */
    gm_b16_8 gm_l9; /* step */
    GM_STACK_CHECK(&F, 620u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t5v8n6qrn4rh4 gm_l10;
    {
        {
            {
                void * t4 = gm_l1;
                gm_t88rcucg1b7uk t5 = gm_l2;
                gm_f_repr_53quqki((void *)&gm_l10, (void *)NULL, cx, NULL, t4, t5);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 8));
            gm_l5 = t8;
            uint32_t t9 = GM_LD(uint32_t, ((((uint8_t *)&gm_l10) + 8) + 4));
            gm_l6 = t9;
            uint8_t t10 = gm_l5;
            uint8_t t11 = (uint8_t)!t10;
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = gm_l6;
            uint8_t t13 = ((t12 == ((uint32_t)8ULL)));
            if (!t13) {
                goto gm_lb2;
            }
            void * t14 = gm_l1;
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t14) + 1224));
            if (t15) {
                gm_b16_8 t16 = gm_l3;
                gm_tnpifv20irnph t17;
                GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t16);
                gm_b16_8 t18 = gm_f_format_4vhei55((void *)NULL, cx, NULL, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
                gm_l7 = t19;
            } else {
                gm_b16_8 t20 = gm_l3;
                gm_l7 = t20;
            }
            {
                gm_b16_8 t21 = gm_l7;
                gm_b16_8 t22 = gm_l4;
                gm_t6j6smj7qoctu t23;
                GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t21);
                GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t22);
                gm_b16_8 t24 = gm_f_format_l1ii34d((void *)NULL, cx, NULL, &t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
                F.ret = t25;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t26 = gm_l1;
    gm_b16_8 t27 = gm_l3;
    void * t28 = gm_l1;
    gm_t88rcucg1b7uk t29 = gm_l2;
    uint64_t t30 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t28, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t4ce0jd3tdro4 t31;
    GM_ST(uint64_t, ((uint8_t *)&t31 + 0), t30);
    gm_b16_8 t32 = gm_f_format_pkralb0((void *)NULL, cx, NULL, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
    gm_b16_8 t34 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t26, t27, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t34;
    void * t35 = gm_l0;
    void * t36 = gm_l1;
    gm_t88rcucg1b7uk t37 = gm_l2;
    gm_b16_8 t38 = gm_l8;
    gm_b16_8 t39 = gm_f_hash_step_ari7fns((void *)NULL, cx, NULL, t35, t36, t37, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t39;
    gm_b16_8 t40 = gm_l4;
    gm_b16_8 t41 = gm_l9;
    gm_t6j6smj7qoctu t42;
    GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t40);
    GM_ST(gm_b16_8, ((uint8_t *)&t42 + 16), t41);
    gm_b16_8 t43 = gm_f_format_8to6k7q((void *)NULL, cx, NULL, &t42);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hash_elems_7gnr39c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_hash_elems_7gnr39c F;
    void * gm_l0; /* h */
    void * gm_l1; /* ty */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    gm_b16_8 gm_l3; /* data */
    gm_b16_8 gm_l4; /* count */
    uint8_t gm_l5; /* signed */
    uint32_t gm_l6; /* bits */
    gm_b16_8 gm_l7; /* dp */
    gm_b16_8 gm_l8; /* at */
    gm_b16_8 gm_l9; /* step */
    GM_STACK_CHECK(&F, 620u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t5v8n6qrn4rh4 gm_l10;
    {
        {
            {
                void * t4 = gm_l1;
                gm_t88rcucg1b7uk t5 = gm_l2;
                gm_f_repr_53quqki_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t4, t5);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 8));
            gm_l5 = t8;
            uint32_t t9 = GM_LD(uint32_t, ((((uint8_t *)&gm_l10) + 8) + 4));
            gm_l6 = t9;
            uint8_t t10 = gm_l5;
            uint8_t t11 = (uint8_t)!t10;
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = gm_l6;
            uint8_t t13 = ((t12 == ((uint32_t)8ULL)));
            if (!t13) {
                goto gm_lb2;
            }
            void * t14 = gm_l1;
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t14) + 1224));
            if (t15) {
                gm_b16_8 t16 = gm_l3;
                gm_tnpifv20irnph t17;
                GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t16);
                gm_b16_8 t18 = gm_f_format_4vhei55_sso7d0d((void *)NULL, cx, NULL, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
                gm_l7 = t19;
            } else {
                gm_b16_8 t20 = gm_l3;
                gm_l7 = t20;
            }
            {
                gm_b16_8 t21 = gm_l7;
                gm_b16_8 t22 = gm_l4;
                gm_t6j6smj7qoctu t23;
                GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t21);
                GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t22);
                gm_b16_8 t24 = gm_f_format_l1ii34d_sso7d0d((void *)NULL, cx, NULL, &t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
                F.ret = t25;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t26 = gm_l1;
    gm_b16_8 t27 = gm_l3;
    void * t28 = gm_l1;
    gm_t88rcucg1b7uk t29 = gm_l2;
    uint64_t t30 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t28, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t4ce0jd3tdro4 t31;
    GM_ST(uint64_t, ((uint8_t *)&t31 + 0), t30);
    gm_b16_8 t32 = gm_f_format_pkralb0_sso7d0d((void *)NULL, cx, NULL, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
    gm_b16_8 t34 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t26, t27, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t34;
    void * t35 = gm_l0;
    void * t36 = gm_l1;
    gm_t88rcucg1b7uk t37 = gm_l2;
    gm_b16_8 t38 = gm_l8;
    gm_b16_8 t39 = gm_f_hash_step_ari7fns_sso7d0d((void *)NULL, cx, NULL, t35, t36, t37, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t39;
    gm_b16_8 t40 = gm_l4;
    gm_b16_8 t41 = gm_l9;
    gm_t6j6smj7qoctu t42;
    GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t40);
    GM_ST(gm_b16_8, ((uint8_t *)&t42 + 16), t41);
    gm_b16_8 t43 = gm_f_format_8to6k7q_sso7d0d((void *)NULL, cx, NULL, &t42);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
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
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_fn_nlk82uj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_hash_fn_nlk82uj F;
    void * gm_l0; /* h */
    void * gm_l1; /* ty */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* n */
    gm_b16_8 gm_l4; /* params */
    gm_b16_8 gm_l5; /* name */
    uint64_t gm_l7; /* p */
    gm_b16_8 gm_l8; /* vp */
    gm_b16_8 gm_l9; /* e */
    gm_b16_8 gm_l10; /* elems */
    gm_b16_8 gm_l11; /* offs */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    gm_t88rcucg1b7uk gm_l15; /* et */
    uint64_t gm_l16; /* len */
    gm_t88rcucg1b7uk gm_l17; /* elem */
    gm_t88rcucg1b7uk gm_l18; /* elem */
    uint64_t gm_l19; /* esz */
    gm_t88rcucg1b7uk gm_l20; /* inner */
    uint64_t gm_l21; /* flag */
    gm_t88rcucg1b7uk gm_l22; /* err */
    gm_t88rcucg1b7uk gm_l23; /* ok */
    gm_b16_8 gm_l24; /* offs */
    gm_b16_8 gm_l25; /* at */
    gm_t88rcucg1b7uk gm_l27; /* u */
    gm_b16_8 gm_l28; /* offs */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* i */
    gm_t88rcucg1b7uk gm_l33; /* tag */
    gm_b16_8 gm_l34; /* variants */
    gm_b16_8 gm_l35; /* offs */
    gm_b16_8 gm_l36; /* tc */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* i */
    gm_t88rcucg1b7uk gm_l41; /* pt */
    GM_STACK_CHECK(&F, 3763u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l42;
    gm_th2lqbo77pvsc gm_l43;
    gm_tlehlk3mrhb8h gm_l44;
    gm_tlcm4lvu3g1a8 gm_l45;
    gm_b16_8 gm_l46;
    gm_t8ta482bl6be0 gm_l47;
    gm_tr07c0cocqm1g gm_l48;
    {
        {
            {
                void * t37 = gm_l0;
                void * t38 = (void *)(((uint8_t *)t37) + 208);
                uint32_t t39 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                gm_f_get_gnmase9((void *)&gm_l42, t38, t39);
                uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l42))[16] != 0);
                if (!t40) {
                    goto gm_lb2;
                }
                gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l42));
                gm_l3 = t41;
                gm_b16_8 t42 = gm_l3;
                F.ret = t42;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t43 = gm_l1;
        uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)t43) + 1224));
        if (t44) {
            gm_b16_8 t45;
            GM_ST(void *, (uint8_t *)&t45, (void *)(gm_sd9rifcbfjeai));
            GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(22));
            gm_l4 = t45;
        } else {
            gm_b16_8 t46;
            GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s81r46mpa8ra9));
            GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(28));
            gm_l4 = t46;
        }
        void * t47 = gm_l0;
        void * t48 = gm_l1;
        void * t49 = gm_l0;
        void * t50 = (void *)(((uint8_t *)t49) + 208);
        gm_b16_8 t51;
        GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s9iu5gsqog7uc));
        GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(4));
        gm_t88rcucg1b7uk t52 = gm_l2;
        gm_b16_8 t53;
        GM_ST(void *, (uint8_t *)&t53, (void *)(gm_shn8mjp9kc2n2));
        GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(8));
        gm_b16_8 t54 = gm_l4;
        gm_b16_8 t55 = gm_f_declare_helper_k8mi0a4((void *)NULL, cx, NULL, t47, t48, t50, t51, t52, t53, t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t55;
        gm_trqfvmjtt4sij t56;
        gm_f_list_uvfu1k1((void *)&t56, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t56;
        void * t57 = gm_l1;
        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)t57) + 8));
        gm_l7 = t58;
        void * t59 = gm_l1;
        gm_b16_8 t60;
        GM_ST(void *, (uint8_t *)&t60, (void *)(gm_ssdi9g220if8h));
        GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(1));
        gm_b16_8 t61 = gm_f_hptr_pggno2s((void *)NULL, cx, NULL, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t61;
        {
            {
                void * t62 = gm_l1;
                gm_t88rcucg1b7uk t63 = gm_l2;
                gm_b16_8 t64 = gm_l8;
                gm_f_hash_scalar_pt0pjre((void *)&gm_l43, (void *)NULL, cx, NULL, t62, t63, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t65 = (uint8_t)((((uint8_t *)&gm_l43))[16] != 0);
                if (!t65) {
                    goto gm_lb4;
                }
                gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l43));
                gm_l9 = t66;
                void * t67 = (void *)((uint8_t *)&F.l6);
                gm_b16_8 t68 = gm_l9;
                gm_tnpifv20irnph t69;
                GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t68);
                gm_b0_1 t70 = gm_f_write_5ahb23t((void *)NULL, cx, NULL, t67, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t71 = gm_l0;
                gm_b16_8 t72 = gm_l5;
                gm_b16_8 t73;
                GM_ST(void *, (uint8_t *)&t73, (void *)(gm_shn8mjp9kc2n2));
                GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(8));
                gm_b16_8 t74 = gm_l4;
                gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                gm_b0_1 t77 = gm_f_define_helper_c1utd1n((void *)NULL, cx, NULL, t71, t72, t73, t74, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t78 = gm_l5;
                F.ret = t78;
                goto gm_fret;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        void * t79 = gm_l1;
        gm_t88rcucg1b7uk t80 = gm_l2;
        gm_f_kind_ghvav22((void *)&gm_l44, t79, GM_CONV(gm_csguankko4lmhd, t80));
        {
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)12ULL));
                    if (!t82) {
                        goto gm_lb6;
                    }
                    gm_b16_8 t83 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l44) + 8));
                    gm_l10 = t83;
                    void * t84 = gm_l1;
                    gm_t88rcucg1b7uk t85 = gm_l2;
                    gm_b16_8 t86 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t84, t85);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t86;
                    gm_b16_8 t87 = gm_l10;
                    gm_l12 = t87;
                    gm_l13 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t88 = gm_l13;
                            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint8_t t90 = (t88 < t89);
                            if (!t90) {
                                goto gm_lb7;
                            }
                            {
                                uint64_t t91 = gm_l13;
                                void * t92 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint64_t t94 = gm_l13;
                                gm_t88rcucg1b7uk t95 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t92) + (uintptr_t)t94 * 4));
                                gm_tlcm4lvu3g1a8 t96;
                                GM_ST(uint32_t, (uint8_t *)&t96 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t96 + 0), t91);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t96 + 8), t95);
                                gm_l45 = t96;
                                {
                                    {
                                        uint64_t t97 = GM_LD(uint64_t, ((uint8_t *)&gm_l45));
                                        gm_l14 = t97;
                                        gm_t88rcucg1b7uk t98 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l45) + 8));
                                        gm_l15 = t98;
                                        void * t99 = (void *)((uint8_t *)&F.l6);
                                        void * t100 = gm_l0;
                                        void * t101 = gm_l1;
                                        gm_t88rcucg1b7uk t102 = gm_l15;
                                        void * t103 = gm_l1;
                                        gm_b16_8 t104;
                                        GM_ST(void *, (uint8_t *)&t104, (void *)(gm_ssdi9g220if8h));
                                        GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(1));
                                        void * t105 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                        uint64_t t107 = gm_l14;
                                        if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_srckg9scnip7e8g, 337, 87);
                                        uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)t105) + (uintptr_t)t107 * 8));
                                        gm_t4ce0jd3tdro4 t109;
                                        GM_ST(uint64_t, ((uint8_t *)&t109 + 0), t108);
                                        gm_b16_8 t110 = gm_f_format_1amnh72((void *)NULL, cx, NULL, t109);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
                                        gm_b16_8 t112 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t103, t104, t111);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t113 = gm_f_hash_step_ari7fns((void *)NULL, cx, NULL, t100, t101, t102, t112);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tnpifv20irnph t114;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t114 + 0), t113);
                                        gm_b0_1 t115 = gm_f_write_aaqg4k2((void *)NULL, cx, NULL, t99, t114);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 336, 13);
                                }
gm_lb10:;
                            }
gm_lb9:;
                            uint64_t t116 = gm_l13;
                            uint64_t t117 = (uint64_t)((uint64_t)t116 + (uint64_t)((uint64_t)1ULL));
                            gm_l13 = t117;
                        }
                    }
gm_lb7:;
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                    uint8_t t119 = (uint8_t)(t118 == ((uint8_t)11ULL));
                    if (!t119) {
                        goto gm_lb12;
                    }
                    uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                    gm_l16 = t120;
                    gm_t88rcucg1b7uk t121 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l44) + 8) + 8));
                    gm_l17 = t121;
                    void * t122 = (void *)((uint8_t *)&F.l6);
                    void * t123 = gm_l0;
                    void * t124 = gm_l1;
                    gm_t88rcucg1b7uk t125 = gm_l17;
                    gm_b16_8 t126;
                    GM_ST(void *, (uint8_t *)&t126, (void *)(gm_ssdi9g220if8h));
                    GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(1));
                    uint64_t t127 = gm_l16;
                    gm_t4ce0jd3tdro4 t128;
                    GM_ST(uint64_t, ((uint8_t *)&t128 + 0), t127);
                    gm_b16_8 t129 = gm_f_format_1amnh72((void *)NULL, cx, NULL, t128);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&t129));
                    gm_b16_8 t131 = gm_f_hash_elems_7gnr39c((void *)NULL, cx, NULL, t123, t124, t125, t126, t130);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t132 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t122, t131);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb5;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                    uint8_t t134 = (uint8_t)(t133 == ((uint8_t)10ULL));
                    if (!t134) {
                        goto gm_lb13;
                    }
                    gm_t88rcucg1b7uk t135 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l44) + 8) + 4));
                    gm_l18 = t135;
                    void * t136 = gm_l1;
                    uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)t136) + 1224));
                    if (t137) {
                        void * t138 = gm_l1;
                        gm_t88rcucg1b7uk t139 = gm_l18;
                        uint64_t t140 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t138, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l19 = t140;
                        void * t141 = (void *)((uint8_t *)&F.l6);
                        uint64_t t142 = gm_l7;
                        gm_t4ce0jd3tdro4 t143;
                        GM_ST(uint64_t, ((uint8_t *)&t143 + 0), t142);
                        gm_b0_1 t144 = gm_f_write_b408i1i((void *)NULL, cx, NULL, t141, t143);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t145 = (void *)((uint8_t *)&F.l6);
                        uint64_t t146 = gm_l19;
                        gm_t4ce0jd3tdro4 t147;
                        GM_ST(uint64_t, ((uint8_t *)&t147 + 0), t146);
                        gm_b0_1 t148 = gm_f_write_58o65pm((void *)NULL, cx, NULL, t145, t147);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t149 = (void *)((uint8_t *)&F.l6);
                        gm_b16_8 t150;
                        GM_ST(void *, (uint8_t *)&t150, (void *)(gm_sfm0hseeqersg));
                        GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(24));
                        gm_b0_1 t151 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t149, t150);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t152 = (void *)((uint8_t *)&F.l6);
                        void * t153 = gm_l0;
                        void * t154 = gm_l1;
                        gm_t88rcucg1b7uk t155 = gm_l18;
                        gm_b16_8 t156;
                        GM_ST(void *, (uint8_t *)&t156, (void *)(gm_stafskn6bv24f));
                        GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(1));
                        gm_b16_8 t157;
                        GM_ST(void *, (uint8_t *)&t157, (void *)(gm_smnfu5n5pum1l));
                        GM_ST(uintptr_t, (uint8_t *)&t157 + 8, (uintptr_t)(1));
                        gm_b16_8 t158 = gm_f_hash_elems_7gnr39c((void *)NULL, cx, NULL, t153, t154, t155, t156, t157);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t159 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t152, t158);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        void * t160 = (void *)((uint8_t *)&F.l6);
                        uint64_t t161 = gm_l7;
                        gm_t4ce0jd3tdro4 t162;
                        GM_ST(uint64_t, ((uint8_t *)&t162 + 0), t161);
                        gm_b0_1 t163 = gm_f_write_k9lbjqb((void *)NULL, cx, NULL, t160, t162);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t164 = (void *)((uint8_t *)&F.l6);
                        gm_b16_8 t165;
                        GM_ST(void *, (uint8_t *)&t165, (void *)(gm_sfm0hseeqersg));
                        GM_ST(uintptr_t, (uint8_t *)&t165 + 8, (uintptr_t)(24));
                        gm_b0_1 t166 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t164, t165);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t167 = (void *)((uint8_t *)&F.l6);
                        void * t168 = gm_l0;
                        void * t169 = gm_l1;
                        gm_t88rcucg1b7uk t170 = gm_l18;
                        gm_b16_8 t171;
                        GM_ST(void *, (uint8_t *)&t171, (void *)(gm_stafskn6bv24f));
                        GM_ST(uintptr_t, (uint8_t *)&t171 + 8, (uintptr_t)(1));
                        gm_b16_8 t172;
                        GM_ST(void *, (uint8_t *)&t172, (void *)(gm_smnfu5n5pum1l));
                        GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(1));
                        gm_b16_8 t173 = gm_f_hash_elems_7gnr39c((void *)NULL, cx, NULL, t168, t169, t170, t171, t172);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t174 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t167, t173);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb5;
                }
gm_lb13:;
                {
                    uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                    uint8_t t176 = (uint8_t)(t175 == ((uint8_t)13ULL));
                    if (!t176) {
                        goto gm_lb14;
                    }
                    gm_t88rcucg1b7uk t177 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l44) + 8));
                    gm_l20 = t177;
                    void * t178 = gm_l1;
                    gm_t88rcucg1b7uk t179 = gm_l2;
                    gm_b16_8 t180 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t178, t179);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l46 = t180;
                    void * t181 = GM_LD(void *, ((uint8_t *)&gm_l46));
                    uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t182)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t182, gm_srckg9scnip7e8g, 355, 21);
                    uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)t181) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_l21 = t183;
                    void * t184 = (void *)((uint8_t *)&F.l6);
                    gm_b16_8 t185 = gm_l8;
                    uint64_t t186 = gm_l21;
                    gm_t3877pk7lv748 t187;
                    GM_ST(gm_b16_8, ((uint8_t *)&t187 + 0), t185);
                    GM_ST(uint64_t, ((uint8_t *)&t187 + 16), t186);
                    gm_b0_1 t188 = gm_f_write_3hhkjr4((void *)NULL, cx, NULL, t184, &t187);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t189 = (void *)((uint8_t *)&F.l6);
                    void * t190 = gm_l0;
                    void * t191 = gm_l1;
                    gm_t88rcucg1b7uk t192 = gm_l20;
                    gm_b16_8 t193;
                    GM_ST(void *, (uint8_t *)&t193, (void *)(gm_ssdi9g220if8h));
                    GM_ST(uintptr_t, (uint8_t *)&t193 + 8, (uintptr_t)(1));
                    gm_b16_8 t194 = gm_f_hash_step_ari7fns((void *)NULL, cx, NULL, t190, t191, t192, t193);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t195;
                    GM_ST(gm_b16_8, ((uint8_t *)&t195 + 0), t194);
                    gm_b0_1 t196 = gm_f_write_jfl63ic((void *)NULL, cx, NULL, t189, t195);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb5;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t197 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                    uint8_t t198 = (uint8_t)(t197 == ((uint8_t)14ULL));
                    if (!t198) {
                        goto gm_lb15;
                    }
                    gm_t88rcucg1b7uk t199 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l44) + 8));
                    gm_l22 = t199;
                    gm_t88rcucg1b7uk t200 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l44) + 8) + 4));
                    gm_l23 = t200;
                    void * t201 = gm_l1;
                    gm_t88rcucg1b7uk t202 = gm_l2;
                    gm_b16_8 t203 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t201, t202);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l24 = t203;
                    {
                        void * t204 = (void *)((uint8_t *)&F.l6);
                        gm_b16_8 t205 = gm_l8;
                        void * t206 = GM_LD(void *, ((uint8_t *)&gm_l24));
                        uint64_t t207 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t207)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t207, gm_srckg9scnip7e8g, 361, 79);
                        uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)t206) + (uintptr_t)((uint64_t)0ULL) * 8));
                        gm_t3877pk7lv748 t209;
                        GM_ST(gm_b16_8, ((uint8_t *)&t209 + 0), t205);
                        GM_ST(uint64_t, ((uint8_t *)&t209 + 16), t208);
                        gm_b0_1 t210 = gm_f_write_mqnjq6o((void *)NULL, cx, NULL, t204, &t209);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t211 = gm_l1;
                    gm_b16_8 t212;
                    GM_ST(void *, (uint8_t *)&t212, (void *)(gm_ssdi9g220if8h));
                    GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(1));
                    void * t213 = GM_LD(void *, ((uint8_t *)&gm_l24));
                    uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t214)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t214, gm_srckg9scnip7e8g, 362, 49);
                    uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)t213) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_t4ce0jd3tdro4 t216;
                    GM_ST(uint64_t, ((uint8_t *)&t216 + 0), t215);
                    gm_b16_8 t217 = gm_f_format_1amnh72((void *)NULL, cx, NULL, t216);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t218 = GM_LD(gm_b16_8, ((uint8_t *)&t217));
                    gm_b16_8 t219 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t211, t212, t218);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l25 = t219;
                    {
                        void * t220 = (void *)((uint8_t *)&F.l6);
                        void * t221 = gm_l0;
                        void * t222 = gm_l1;
                        gm_t88rcucg1b7uk t223 = gm_l22;
                        gm_b16_8 t224 = gm_l25;
                        gm_b16_8 t225 = gm_f_hash_step_ari7fns((void *)NULL, cx, NULL, t221, t222, t223, t224);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t226 = gm_l0;
                        void * t227 = gm_l1;
                        gm_t88rcucg1b7uk t228 = gm_l23;
                        gm_b16_8 t229 = gm_l25;
                        gm_b16_8 t230 = gm_f_hash_step_ari7fns((void *)NULL, cx, NULL, t226, t227, t228, t229);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t231;
                        GM_ST(gm_b16_8, ((uint8_t *)&t231 + 0), t225);
                        GM_ST(gm_b16_8, ((uint8_t *)&t231 + 16), t230);
                        gm_b0_1 t232 = gm_f_write_ltl9pvt((void *)NULL, cx, NULL, t220, &t231);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb5;
                }
gm_lb15:;
                {
                    uint8_t t233 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                    uint8_t t234 = (uint8_t)(t233 == ((uint8_t)17ULL));
                    if (!t234) {
                        goto gm_lb16;
                    }
                    void * t235 = gm_l1;
                    gm_t88rcucg1b7uk t236 = gm_l2;
                    void * t237 = gm_f_adt_of_gej99vn(t235, GM_CONV(gm_csguankko4lmhd, t236));
                    {
                        {
                            uint8_t t238 = GM_LD(uint8_t, ((((uint8_t *)t237) + 24) + 0));
                            uint8_t t239 = (uint8_t)(t238 == ((uint8_t)0ULL));
                            if (!t239) {
                                goto gm_lb18;
                            }
                            memmove(((uint8_t *)&F.l26), ((((uint8_t *)t237) + 24) + 8), 48);
                            {
                                {
                                    uint8_t t240 = (uint8_t)(((((uint8_t *)&F.l26) + 40))[4] != 0);
                                    if (!t240) {
                                        goto gm_lb20;
                                    }
                                    gm_t88rcucg1b7uk t241 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l26) + 40));
                                    gm_l27 = t241;
                                    void * t242 = (void *)((uint8_t *)&F.l6);
                                    void * t243 = gm_l0;
                                    void * t244 = gm_l1;
                                    gm_t88rcucg1b7uk t245 = gm_l27;
                                    gm_b16_8 t246;
                                    GM_ST(void *, (uint8_t *)&t246, (void *)(gm_ssdi9g220if8h));
                                    GM_ST(uintptr_t, (uint8_t *)&t246 + 8, (uintptr_t)(1));
                                    gm_b16_8 t247 = gm_f_hash_step_ari7fns((void *)NULL, cx, NULL, t243, t244, t245, t246);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tnpifv20irnph t248;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t248 + 0), t247);
                                    gm_b0_1 t249 = gm_f_write_aaqg4k2((void *)NULL, cx, NULL, t242, t248);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb19;
                                }
gm_lb20:;
                                void * t250 = gm_l1;
                                gm_t88rcucg1b7uk t251 = gm_l2;
                                gm_b16_8 t252 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t250, t251);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l28 = t252;
                                gm_b16_8 t253 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&t253));
                                gm_l29 = t254;
                                gm_l30 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t255 = gm_l30;
                                        uint64_t t256 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                        uint8_t t257 = (t255 < t256);
                                        if (!t257) {
                                            goto gm_lb21;
                                        }
                                        {
                                            {
                                                uint64_t t258 = gm_l30;
                                                void * t259 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                                uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                uint64_t t261 = gm_l30;
                                                gm_t0mglksrkfa5e t262 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t259) + (uintptr_t)t261 * 40));
                                                GM_ST(uint64_t, ((uint8_t *)&gm_l47 + 0), t258);
                                                GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l47 + 8), t262);
                                            }
                                            {
                                                {
                                                    uint64_t t263 = GM_LD(uint64_t, ((uint8_t *)&gm_l47));
                                                    gm_l31 = t263;
                                                    memmove(((uint8_t *)&F.l32), (((uint8_t *)&gm_l47) + 8), 40);
                                                    void * t264 = (void *)((uint8_t *)&F.l6);
                                                    void * t265 = gm_l0;
                                                    void * t266 = gm_l1;
                                                    gm_t88rcucg1b7uk t267 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l32) + 16));
                                                    void * t268 = gm_l1;
                                                    gm_b16_8 t269;
                                                    GM_ST(void *, (uint8_t *)&t269, (void *)(gm_ssdi9g220if8h));
                                                    GM_ST(uintptr_t, (uint8_t *)&t269 + 8, (uintptr_t)(1));
                                                    void * t270 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                                    uint64_t t271 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                    uint64_t t272 = gm_l31;
                                                    if ((uintptr_t)t272 >= (uintptr_t)(t271)) gm_trap_index((uintptr_t)t272, t271, gm_srckg9scnip7e8g, 372, 98);
                                                    uint64_t t273 = GM_LD(uint64_t, (((uint8_t *)t270) + (uintptr_t)t272 * 8));
                                                    gm_t4ce0jd3tdro4 t274;
                                                    GM_ST(uint64_t, ((uint8_t *)&t274 + 0), t273);
                                                    gm_b16_8 t275 = gm_f_format_1amnh72((void *)NULL, cx, NULL, t274);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t276 = GM_LD(gm_b16_8, ((uint8_t *)&t275));
                                                    gm_b16_8 t277 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t268, t269, t276);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t278 = gm_f_hash_step_ari7fns((void *)NULL, cx, NULL, t265, t266, t267, t277);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tnpifv20irnph t279;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t279 + 0), t278);
                                                    gm_b0_1 t280 = gm_f_write_aaqg4k2((void *)NULL, cx, NULL, t264, t279);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb24;
                                                }
gm_lb25:;
                                                gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 371, 21);
                                            }
gm_lb24:;
                                        }
gm_lb23:;
                                        uint64_t t281 = gm_l30;
                                        uint64_t t282 = (uint64_t)((uint64_t)t281 + (uint64_t)((uint64_t)1ULL));
                                        gm_l30 = t282;
                                    }
                                }
gm_lb21:;
                            }
gm_lb19:;
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            uint8_t t283 = GM_LD(uint8_t, ((((uint8_t *)t237) + 24) + 0));
                            uint8_t t284 = (uint8_t)(t283 == ((uint8_t)1ULL));
                            if (!t284) {
                                goto gm_lb26;
                            }
                            gm_t88rcucg1b7uk t285 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t237) + 24) + 8));
                            gm_l33 = t285;
                            gm_b16_8 t286 = GM_LD(gm_b16_8, (((((uint8_t *)t237) + 24) + 8) + 8));
                            gm_l34 = t286;
                            void * t287 = gm_l1;
                            gm_t88rcucg1b7uk t288 = gm_l2;
                            gm_b16_8 t289 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t287, t288);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l35 = t289;
                            void * t290 = gm_l1;
                            gm_t88rcucg1b7uk t291 = gm_l33;
                            gm_b16_8 t292 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t290, t291);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l36 = t292;
                            void * t293 = (void *)((uint8_t *)&F.l6);
                            gm_b16_8 t294 = gm_l36;
                            gm_b16_8 t295 = gm_l36;
                            gm_b16_8 t296 = gm_l8;
                            void * t297 = GM_LD(void *, ((uint8_t *)&gm_l35));
                            uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t298)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t298, gm_srckg9scnip7e8g, 379, 74);
                            uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)t297) + (uintptr_t)((uint64_t)0ULL) * 8));
                            gm_tttl9nsdo1iu6 t300;
                            GM_ST(gm_b16_8, ((uint8_t *)&t300 + 0), t294);
                            GM_ST(gm_b16_8, ((uint8_t *)&t300 + 16), t295);
                            GM_ST(gm_b16_8, ((uint8_t *)&t300 + 32), t296);
                            GM_ST(uint64_t, ((uint8_t *)&t300 + 48), t299);
                            gm_b0_1 t301 = gm_f_write_smkeprb((void *)NULL, cx, NULL, t293, &t300);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t302 = gm_l34;
                            gm_b16_8 t303 = GM_LD(gm_b16_8, ((uint8_t *)&t302));
                            gm_l37 = t303;
                            gm_l38 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t304 = gm_l38;
                                    uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                    uint8_t t306 = (t304 < t305);
                                    if (!t306) {
                                        goto gm_lb27;
                                    }
                                    {
                                        {
                                            uint64_t t307 = gm_l38;
                                            void * t308 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                            uint64_t t309 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                            uint64_t t310 = gm_l38;
                                            gm_tn8h8p6g79tcs t311 = GM_LD(gm_tn8h8p6g79tcs, (((uint8_t *)t308) + (uintptr_t)t310 * 72));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l48 + 0), t307);
                                            GM_ST(gm_tn8h8p6g79tcs, ((uint8_t *)&gm_l48 + 8), t311);
                                        }
                                        {
                                            {
                                                uint64_t t312 = GM_LD(uint64_t, ((uint8_t *)&gm_l48));
                                                gm_l39 = t312;
                                                {
                                                    memmove(((uint8_t *)&F.l40), (((uint8_t *)&gm_l48) + 8), 72);
                                                }
                                                {
                                                    void * t313 = (void *)((uint8_t *)&F.l6);
                                                    gm_b16_8 t314 = gm_l36;
                                                    gm_b16_8 t315 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l40) + 24)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t316 = GM_LD(gm_b16_8, ((uint8_t *)&t315));
                                                    gm_t6j6smj7qoctu t317;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t317 + 0), t314);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t317 + 16), t316);
                                                    gm_b0_1 t318 = gm_f_write_2tci68e((void *)NULL, cx, NULL, t313, &t317);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                void * t319 = (void *)((uint8_t *)&F.l6);
                                                uint64_t t320 = gm_l39;
                                                gm_t4ce0jd3tdro4 t321;
                                                GM_ST(uint64_t, ((uint8_t *)&t321 + 0), t320);
                                                gm_b0_1 t322 = gm_f_write_bjaiklv((void *)NULL, cx, NULL, t319, t321);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                {
                                                    {
                                                        uint8_t t323 = (uint8_t)(((((uint8_t *)&F.l40) + 16))[4] != 0);
                                                        if (!t323) {
                                                            goto gm_lb33;
                                                        }
                                                        gm_t88rcucg1b7uk t324 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l40) + 16));
                                                        gm_l41 = t324;
                                                        void * t325 = (void *)((uint8_t *)&F.l6);
                                                        void * t326 = gm_l0;
                                                        void * t327 = gm_l1;
                                                        gm_t88rcucg1b7uk t328 = gm_l41;
                                                        void * t329 = gm_l1;
                                                        gm_b16_8 t330;
                                                        GM_ST(void *, (uint8_t *)&t330, (void *)(gm_ssdi9g220if8h));
                                                        GM_ST(uintptr_t, (uint8_t *)&t330 + 8, (uintptr_t)(1));
                                                        void * t331 = GM_LD(void *, ((uint8_t *)&gm_l35));
                                                        uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t332)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t332, gm_srckg9scnip7e8g, 384, 99);
                                                        uint64_t t333 = GM_LD(uint64_t, (((uint8_t *)t331) + (uintptr_t)((uint64_t)1ULL) * 8));
                                                        gm_t4ce0jd3tdro4 t334;
                                                        GM_ST(uint64_t, ((uint8_t *)&t334 + 0), t333);
                                                        gm_b16_8 t335 = gm_f_format_1amnh72((void *)NULL, cx, NULL, t334);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t336 = GM_LD(gm_b16_8, ((uint8_t *)&t335));
                                                        gm_b16_8 t337 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t329, t330, t336);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t338 = gm_f_hash_step_ari7fns((void *)NULL, cx, NULL, t326, t327, t328, t337);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_tnpifv20irnph t339;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t339 + 0), t338);
                                                        gm_b0_1 t340 = gm_f_write_q1ni37m((void *)NULL, cx, NULL, t325, t339);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb32;
                                                    }
gm_lb33:;
                                                }
gm_lb32:;
                                                void * t341 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t342;
                                                GM_ST(void *, (uint8_t *)&t342, (void *)(gm_sciq0a78hirud));
                                                GM_ST(uintptr_t, (uint8_t *)&t342 + 8, (uintptr_t)(24));
                                                gm_b0_1 t343 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t341, t342);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb30;
                                            }
gm_lb31:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 380, 17);
                                        }
gm_lb30:;
                                    }
gm_lb29:;
                                    uint64_t t344 = gm_l38;
                                    uint64_t t345 = (uint64_t)((uint64_t)t344 + (uint64_t)((uint64_t)1ULL));
                                    gm_l38 = t345;
                                }
                            }
gm_lb27:;
                            goto gm_lb17;
                        }
gm_lb26:;
                        {
                            uint8_t t346 = GM_LD(uint8_t, ((((uint8_t *)t237) + 24) + 0));
                            uint8_t t347 = (uint8_t)(t346 == ((uint8_t)2ULL));
                            if (!t347) {
                                goto gm_lb34;
                            }
                            goto gm_lb17;
                        }
gm_lb34:;
                        gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 365, 23);
                    }
gm_lb17:;
                    goto gm_lb5;
                }
gm_lb16:;
            }
            {
                {
                    goto gm_lb5;
                }
gm_lb35:;
                gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 333, 5);
            }
        }
gm_lb5:;
    }
    {
        void * t348 = (void *)((uint8_t *)&F.l6);
        gm_b16_8 t349;
        GM_ST(void *, (uint8_t *)&t349, (void *)(gm_sel1fj24qk32p));
        GM_ST(uintptr_t, (uint8_t *)&t349 + 8, (uintptr_t)(14));
        gm_b0_1 t350 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t348, t349);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t351 = gm_l0;
        gm_b16_8 t352 = gm_l5;
        gm_b16_8 t353;
        GM_ST(void *, (uint8_t *)&t353, (void *)(gm_shn8mjp9kc2n2));
        GM_ST(uintptr_t, (uint8_t *)&t353 + 8, (uintptr_t)(8));
        gm_b16_8 t354 = gm_l4;
        gm_b16_8 t355 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t356 = GM_LD(gm_b16_8, ((uint8_t *)&t355));
        gm_b0_1 t357 = gm_f_define_helper_c1utd1n((void *)NULL, cx, NULL, t351, t352, t353, t354, t356);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t358 = gm_l5;
        F.ret = t358;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_fn_nlk82uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_hash_fn_nlk82uj F;
    void * gm_l0; /* h */
    void * gm_l1; /* ty */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* n */
    gm_b16_8 gm_l4; /* params */
    gm_b16_8 gm_l5; /* name */
    uint64_t gm_l7; /* p */
    gm_b16_8 gm_l8; /* vp */
    gm_b16_8 gm_l9; /* e */
    gm_b16_8 gm_l10; /* elems */
    gm_b16_8 gm_l11; /* offs */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    gm_t88rcucg1b7uk gm_l15; /* et */
    uint64_t gm_l16; /* len */
    gm_t88rcucg1b7uk gm_l17; /* elem */
    gm_t88rcucg1b7uk gm_l18; /* elem */
    uint64_t gm_l19; /* esz */
    gm_t88rcucg1b7uk gm_l20; /* inner */
    uint64_t gm_l21; /* flag */
    gm_t88rcucg1b7uk gm_l22; /* err */
    gm_t88rcucg1b7uk gm_l23; /* ok */
    gm_b16_8 gm_l24; /* offs */
    gm_b16_8 gm_l25; /* at */
    gm_t88rcucg1b7uk gm_l27; /* u */
    gm_b16_8 gm_l28; /* offs */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* i */
    gm_t88rcucg1b7uk gm_l33; /* tag */
    gm_b16_8 gm_l34; /* variants */
    gm_b16_8 gm_l35; /* offs */
    gm_b16_8 gm_l36; /* tc */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* i */
    gm_t88rcucg1b7uk gm_l41; /* pt */
    GM_STACK_CHECK(&F, 3763u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l42;
    gm_th2lqbo77pvsc gm_l43;
    gm_tlehlk3mrhb8h gm_l44;
    gm_tlcm4lvu3g1a8 gm_l45;
    gm_b16_8 gm_l46;
    gm_t8ta482bl6be0 gm_l47;
    gm_tr07c0cocqm1g gm_l48;
    {
        {
            {
                void * t37 = gm_l0;
                void * t38 = (void *)(((uint8_t *)t37) + 208);
                uint32_t t39 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                gm_f_get_gnmase9((void *)&gm_l42, t38, t39);
                uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l42))[16] != 0);
                if (!t40) {
                    goto gm_lb2;
                }
                gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l42));
                gm_l3 = t41;
                gm_b16_8 t42 = gm_l3;
                F.ret = t42;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t43 = gm_l1;
        uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)t43) + 1224));
        if (t44) {
            gm_b16_8 t45;
            GM_ST(void *, (uint8_t *)&t45, (void *)(gm_sd9rifcbfjeai));
            GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(22));
            gm_l4 = t45;
        } else {
            gm_b16_8 t46;
            GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s81r46mpa8ra9));
            GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(28));
            gm_l4 = t46;
        }
        void * t47 = gm_l0;
        void * t48 = gm_l1;
        void * t49 = gm_l0;
        void * t50 = (void *)(((uint8_t *)t49) + 208);
        gm_b16_8 t51;
        GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s9iu5gsqog7uc));
        GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(4));
        gm_t88rcucg1b7uk t52 = gm_l2;
        gm_b16_8 t53;
        GM_ST(void *, (uint8_t *)&t53, (void *)(gm_shn8mjp9kc2n2));
        GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(8));
        gm_b16_8 t54 = gm_l4;
        gm_b16_8 t55 = gm_f_declare_helper_k8mi0a4_sso7d0d((void *)NULL, cx, NULL, t47, t48, t50, t51, t52, t53, t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t55;
        gm_trqfvmjtt4sij t56;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t56, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t56;
        void * t57 = gm_l1;
        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)t57) + 8));
        gm_l7 = t58;
        void * t59 = gm_l1;
        gm_b16_8 t60;
        GM_ST(void *, (uint8_t *)&t60, (void *)(gm_ssdi9g220if8h));
        GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(1));
        gm_b16_8 t61 = gm_f_hptr_pggno2s_sso7d0d((void *)NULL, cx, NULL, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t61;
        {
            {
                void * t62 = gm_l1;
                gm_t88rcucg1b7uk t63 = gm_l2;
                gm_b16_8 t64 = gm_l8;
                gm_f_hash_scalar_pt0pjre_sso7d0d((void *)&gm_l43, (void *)NULL, cx, NULL, t62, t63, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t65 = (uint8_t)((((uint8_t *)&gm_l43))[16] != 0);
                if (!t65) {
                    goto gm_lb4;
                }
                gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l43));
                gm_l9 = t66;
                void * t67 = (void *)((uint8_t *)&F.l6);
                gm_b16_8 t68 = gm_l9;
                gm_tnpifv20irnph t69;
                GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t68);
                gm_b0_1 t70 = gm_f_write_5ahb23t_sso7d0d((void *)NULL, cx, NULL, t67, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t71 = gm_l0;
                gm_b16_8 t72 = gm_l5;
                gm_b16_8 t73;
                GM_ST(void *, (uint8_t *)&t73, (void *)(gm_shn8mjp9kc2n2));
                GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(8));
                gm_b16_8 t74 = gm_l4;
                gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                gm_b0_1 t77 = gm_f_define_helper_c1utd1n_sso7d0d((void *)NULL, cx, NULL, t71, t72, t73, t74, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t78 = gm_l5;
                F.ret = t78;
                goto gm_fret;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        void * t79 = gm_l1;
        gm_t88rcucg1b7uk t80 = gm_l2;
        gm_f_kind_ghvav22((void *)&gm_l44, t79, GM_CONV(gm_csguankko4lmhd, t80));
        {
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)12ULL));
                    if (!t82) {
                        goto gm_lb6;
                    }
                    gm_b16_8 t83 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l44) + 8));
                    gm_l10 = t83;
                    void * t84 = gm_l1;
                    gm_t88rcucg1b7uk t85 = gm_l2;
                    gm_b16_8 t86 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t84, t85);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t86;
                    gm_b16_8 t87 = gm_l10;
                    gm_l12 = t87;
                    gm_l13 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t88 = gm_l13;
                            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint8_t t90 = (t88 < t89);
                            if (!t90) {
                                goto gm_lb7;
                            }
                            {
                                uint64_t t91 = gm_l13;
                                void * t92 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint64_t t94 = gm_l13;
                                gm_t88rcucg1b7uk t95 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t92) + (uintptr_t)t94 * 4));
                                gm_tlcm4lvu3g1a8 t96;
                                GM_ST(uint32_t, (uint8_t *)&t96 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t96 + 0), t91);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t96 + 8), t95);
                                gm_l45 = t96;
                                {
                                    {
                                        uint64_t t97 = GM_LD(uint64_t, ((uint8_t *)&gm_l45));
                                        gm_l14 = t97;
                                        gm_t88rcucg1b7uk t98 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l45) + 8));
                                        gm_l15 = t98;
                                        void * t99 = (void *)((uint8_t *)&F.l6);
                                        void * t100 = gm_l0;
                                        void * t101 = gm_l1;
                                        gm_t88rcucg1b7uk t102 = gm_l15;
                                        void * t103 = gm_l1;
                                        gm_b16_8 t104;
                                        GM_ST(void *, (uint8_t *)&t104, (void *)(gm_ssdi9g220if8h));
                                        GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(1));
                                        void * t105 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                        uint64_t t107 = gm_l14;
                                        if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_srckg9scnip7e8g, 337, 87);
                                        uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)t105) + (uintptr_t)t107 * 8));
                                        gm_t4ce0jd3tdro4 t109;
                                        GM_ST(uint64_t, ((uint8_t *)&t109 + 0), t108);
                                        gm_b16_8 t110 = gm_f_format_1amnh72_sso7d0d((void *)NULL, cx, NULL, t109);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
                                        gm_b16_8 t112 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t103, t104, t111);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t113 = gm_f_hash_step_ari7fns_sso7d0d((void *)NULL, cx, NULL, t100, t101, t102, t112);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tnpifv20irnph t114;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t114 + 0), t113);
                                        gm_b0_1 t115 = gm_f_write_aaqg4k2_sso7d0d((void *)NULL, cx, NULL, t99, t114);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 336, 13);
                                }
gm_lb10:;
                            }
gm_lb9:;
                            uint64_t t116 = gm_l13;
                            uint64_t t117 = (uint64_t)((uint64_t)t116 + (uint64_t)((uint64_t)1ULL));
                            gm_l13 = t117;
                        }
                    }
gm_lb7:;
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                    uint8_t t119 = (uint8_t)(t118 == ((uint8_t)11ULL));
                    if (!t119) {
                        goto gm_lb12;
                    }
                    uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                    gm_l16 = t120;
                    gm_t88rcucg1b7uk t121 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l44) + 8) + 8));
                    gm_l17 = t121;
                    void * t122 = (void *)((uint8_t *)&F.l6);
                    void * t123 = gm_l0;
                    void * t124 = gm_l1;
                    gm_t88rcucg1b7uk t125 = gm_l17;
                    gm_b16_8 t126;
                    GM_ST(void *, (uint8_t *)&t126, (void *)(gm_ssdi9g220if8h));
                    GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(1));
                    uint64_t t127 = gm_l16;
                    gm_t4ce0jd3tdro4 t128;
                    GM_ST(uint64_t, ((uint8_t *)&t128 + 0), t127);
                    gm_b16_8 t129 = gm_f_format_1amnh72_sso7d0d((void *)NULL, cx, NULL, t128);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&t129));
                    gm_b16_8 t131 = gm_f_hash_elems_7gnr39c_sso7d0d((void *)NULL, cx, NULL, t123, t124, t125, t126, t130);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t132 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t122, t131);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb5;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                    uint8_t t134 = (uint8_t)(t133 == ((uint8_t)10ULL));
                    if (!t134) {
                        goto gm_lb13;
                    }
                    gm_t88rcucg1b7uk t135 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l44) + 8) + 4));
                    gm_l18 = t135;
                    void * t136 = gm_l1;
                    uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)t136) + 1224));
                    if (t137) {
                        void * t138 = gm_l1;
                        gm_t88rcucg1b7uk t139 = gm_l18;
                        uint64_t t140 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t138, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l19 = t140;
                        void * t141 = (void *)((uint8_t *)&F.l6);
                        uint64_t t142 = gm_l7;
                        gm_t4ce0jd3tdro4 t143;
                        GM_ST(uint64_t, ((uint8_t *)&t143 + 0), t142);
                        gm_b0_1 t144 = gm_f_write_b408i1i_sso7d0d((void *)NULL, cx, NULL, t141, t143);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t145 = (void *)((uint8_t *)&F.l6);
                        uint64_t t146 = gm_l19;
                        gm_t4ce0jd3tdro4 t147;
                        GM_ST(uint64_t, ((uint8_t *)&t147 + 0), t146);
                        gm_b0_1 t148 = gm_f_write_58o65pm_sso7d0d((void *)NULL, cx, NULL, t145, t147);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t149 = (void *)((uint8_t *)&F.l6);
                        gm_b16_8 t150;
                        GM_ST(void *, (uint8_t *)&t150, (void *)(gm_sfm0hseeqersg));
                        GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(24));
                        gm_b0_1 t151 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t149, t150);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t152 = (void *)((uint8_t *)&F.l6);
                        void * t153 = gm_l0;
                        void * t154 = gm_l1;
                        gm_t88rcucg1b7uk t155 = gm_l18;
                        gm_b16_8 t156;
                        GM_ST(void *, (uint8_t *)&t156, (void *)(gm_stafskn6bv24f));
                        GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(1));
                        gm_b16_8 t157;
                        GM_ST(void *, (uint8_t *)&t157, (void *)(gm_smnfu5n5pum1l));
                        GM_ST(uintptr_t, (uint8_t *)&t157 + 8, (uintptr_t)(1));
                        gm_b16_8 t158 = gm_f_hash_elems_7gnr39c_sso7d0d((void *)NULL, cx, NULL, t153, t154, t155, t156, t157);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t159 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t152, t158);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        void * t160 = (void *)((uint8_t *)&F.l6);
                        uint64_t t161 = gm_l7;
                        gm_t4ce0jd3tdro4 t162;
                        GM_ST(uint64_t, ((uint8_t *)&t162 + 0), t161);
                        gm_b0_1 t163 = gm_f_write_k9lbjqb_sso7d0d((void *)NULL, cx, NULL, t160, t162);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t164 = (void *)((uint8_t *)&F.l6);
                        gm_b16_8 t165;
                        GM_ST(void *, (uint8_t *)&t165, (void *)(gm_sfm0hseeqersg));
                        GM_ST(uintptr_t, (uint8_t *)&t165 + 8, (uintptr_t)(24));
                        gm_b0_1 t166 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t164, t165);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t167 = (void *)((uint8_t *)&F.l6);
                        void * t168 = gm_l0;
                        void * t169 = gm_l1;
                        gm_t88rcucg1b7uk t170 = gm_l18;
                        gm_b16_8 t171;
                        GM_ST(void *, (uint8_t *)&t171, (void *)(gm_stafskn6bv24f));
                        GM_ST(uintptr_t, (uint8_t *)&t171 + 8, (uintptr_t)(1));
                        gm_b16_8 t172;
                        GM_ST(void *, (uint8_t *)&t172, (void *)(gm_smnfu5n5pum1l));
                        GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(1));
                        gm_b16_8 t173 = gm_f_hash_elems_7gnr39c_sso7d0d((void *)NULL, cx, NULL, t168, t169, t170, t171, t172);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t174 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t167, t173);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb5;
                }
gm_lb13:;
                {
                    uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                    uint8_t t176 = (uint8_t)(t175 == ((uint8_t)13ULL));
                    if (!t176) {
                        goto gm_lb14;
                    }
                    gm_t88rcucg1b7uk t177 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l44) + 8));
                    gm_l20 = t177;
                    void * t178 = gm_l1;
                    gm_t88rcucg1b7uk t179 = gm_l2;
                    gm_b16_8 t180 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t178, t179);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l46 = t180;
                    void * t181 = GM_LD(void *, ((uint8_t *)&gm_l46));
                    uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t182)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t182, gm_srckg9scnip7e8g, 355, 21);
                    uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)t181) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_l21 = t183;
                    void * t184 = (void *)((uint8_t *)&F.l6);
                    gm_b16_8 t185 = gm_l8;
                    uint64_t t186 = gm_l21;
                    gm_t3877pk7lv748 t187;
                    GM_ST(gm_b16_8, ((uint8_t *)&t187 + 0), t185);
                    GM_ST(uint64_t, ((uint8_t *)&t187 + 16), t186);
                    gm_b0_1 t188 = gm_f_write_3hhkjr4_sso7d0d((void *)NULL, cx, NULL, t184, &t187);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t189 = (void *)((uint8_t *)&F.l6);
                    void * t190 = gm_l0;
                    void * t191 = gm_l1;
                    gm_t88rcucg1b7uk t192 = gm_l20;
                    gm_b16_8 t193;
                    GM_ST(void *, (uint8_t *)&t193, (void *)(gm_ssdi9g220if8h));
                    GM_ST(uintptr_t, (uint8_t *)&t193 + 8, (uintptr_t)(1));
                    gm_b16_8 t194 = gm_f_hash_step_ari7fns_sso7d0d((void *)NULL, cx, NULL, t190, t191, t192, t193);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t195;
                    GM_ST(gm_b16_8, ((uint8_t *)&t195 + 0), t194);
                    gm_b0_1 t196 = gm_f_write_jfl63ic_sso7d0d((void *)NULL, cx, NULL, t189, t195);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb5;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t197 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                    uint8_t t198 = (uint8_t)(t197 == ((uint8_t)14ULL));
                    if (!t198) {
                        goto gm_lb15;
                    }
                    gm_t88rcucg1b7uk t199 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l44) + 8));
                    gm_l22 = t199;
                    gm_t88rcucg1b7uk t200 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l44) + 8) + 4));
                    gm_l23 = t200;
                    void * t201 = gm_l1;
                    gm_t88rcucg1b7uk t202 = gm_l2;
                    gm_b16_8 t203 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t201, t202);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l24 = t203;
                    {
                        void * t204 = (void *)((uint8_t *)&F.l6);
                        gm_b16_8 t205 = gm_l8;
                        void * t206 = GM_LD(void *, ((uint8_t *)&gm_l24));
                        uint64_t t207 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t207)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t207, gm_srckg9scnip7e8g, 361, 79);
                        uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)t206) + (uintptr_t)((uint64_t)0ULL) * 8));
                        gm_t3877pk7lv748 t209;
                        GM_ST(gm_b16_8, ((uint8_t *)&t209 + 0), t205);
                        GM_ST(uint64_t, ((uint8_t *)&t209 + 16), t208);
                        gm_b0_1 t210 = gm_f_write_mqnjq6o_sso7d0d((void *)NULL, cx, NULL, t204, &t209);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t211 = gm_l1;
                    gm_b16_8 t212;
                    GM_ST(void *, (uint8_t *)&t212, (void *)(gm_ssdi9g220if8h));
                    GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(1));
                    void * t213 = GM_LD(void *, ((uint8_t *)&gm_l24));
                    uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t214)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t214, gm_srckg9scnip7e8g, 362, 49);
                    uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)t213) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_t4ce0jd3tdro4 t216;
                    GM_ST(uint64_t, ((uint8_t *)&t216 + 0), t215);
                    gm_b16_8 t217 = gm_f_format_1amnh72_sso7d0d((void *)NULL, cx, NULL, t216);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t218 = GM_LD(gm_b16_8, ((uint8_t *)&t217));
                    gm_b16_8 t219 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t211, t212, t218);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l25 = t219;
                    {
                        void * t220 = (void *)((uint8_t *)&F.l6);
                        void * t221 = gm_l0;
                        void * t222 = gm_l1;
                        gm_t88rcucg1b7uk t223 = gm_l22;
                        gm_b16_8 t224 = gm_l25;
                        gm_b16_8 t225 = gm_f_hash_step_ari7fns_sso7d0d((void *)NULL, cx, NULL, t221, t222, t223, t224);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t226 = gm_l0;
                        void * t227 = gm_l1;
                        gm_t88rcucg1b7uk t228 = gm_l23;
                        gm_b16_8 t229 = gm_l25;
                        gm_b16_8 t230 = gm_f_hash_step_ari7fns_sso7d0d((void *)NULL, cx, NULL, t226, t227, t228, t229);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t231;
                        GM_ST(gm_b16_8, ((uint8_t *)&t231 + 0), t225);
                        GM_ST(gm_b16_8, ((uint8_t *)&t231 + 16), t230);
                        gm_b0_1 t232 = gm_f_write_ltl9pvt_sso7d0d((void *)NULL, cx, NULL, t220, &t231);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb5;
                }
gm_lb15:;
                {
                    uint8_t t233 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                    uint8_t t234 = (uint8_t)(t233 == ((uint8_t)17ULL));
                    if (!t234) {
                        goto gm_lb16;
                    }
                    void * t235 = gm_l1;
                    gm_t88rcucg1b7uk t236 = gm_l2;
                    void * t237 = gm_f_adt_of_gej99vn(t235, GM_CONV(gm_csguankko4lmhd, t236));
                    {
                        {
                            uint8_t t238 = GM_LD(uint8_t, ((((uint8_t *)t237) + 24) + 0));
                            uint8_t t239 = (uint8_t)(t238 == ((uint8_t)0ULL));
                            if (!t239) {
                                goto gm_lb18;
                            }
                            memmove(((uint8_t *)&F.l26), ((((uint8_t *)t237) + 24) + 8), 48);
                            {
                                {
                                    uint8_t t240 = (uint8_t)(((((uint8_t *)&F.l26) + 40))[4] != 0);
                                    if (!t240) {
                                        goto gm_lb20;
                                    }
                                    gm_t88rcucg1b7uk t241 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l26) + 40));
                                    gm_l27 = t241;
                                    void * t242 = (void *)((uint8_t *)&F.l6);
                                    void * t243 = gm_l0;
                                    void * t244 = gm_l1;
                                    gm_t88rcucg1b7uk t245 = gm_l27;
                                    gm_b16_8 t246;
                                    GM_ST(void *, (uint8_t *)&t246, (void *)(gm_ssdi9g220if8h));
                                    GM_ST(uintptr_t, (uint8_t *)&t246 + 8, (uintptr_t)(1));
                                    gm_b16_8 t247 = gm_f_hash_step_ari7fns_sso7d0d((void *)NULL, cx, NULL, t243, t244, t245, t246);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tnpifv20irnph t248;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t248 + 0), t247);
                                    gm_b0_1 t249 = gm_f_write_aaqg4k2_sso7d0d((void *)NULL, cx, NULL, t242, t248);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb19;
                                }
gm_lb20:;
                                void * t250 = gm_l1;
                                gm_t88rcucg1b7uk t251 = gm_l2;
                                gm_b16_8 t252 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t250, t251);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l28 = t252;
                                gm_b16_8 t253 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&t253));
                                gm_l29 = t254;
                                gm_l30 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t255 = gm_l30;
                                        uint64_t t256 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                        uint8_t t257 = (t255 < t256);
                                        if (!t257) {
                                            goto gm_lb21;
                                        }
                                        {
                                            {
                                                uint64_t t258 = gm_l30;
                                                void * t259 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                                uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                uint64_t t261 = gm_l30;
                                                gm_t0mglksrkfa5e t262 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t259) + (uintptr_t)t261 * 40));
                                                GM_ST(uint64_t, ((uint8_t *)&gm_l47 + 0), t258);
                                                GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l47 + 8), t262);
                                            }
                                            {
                                                {
                                                    uint64_t t263 = GM_LD(uint64_t, ((uint8_t *)&gm_l47));
                                                    gm_l31 = t263;
                                                    memmove(((uint8_t *)&F.l32), (((uint8_t *)&gm_l47) + 8), 40);
                                                    void * t264 = (void *)((uint8_t *)&F.l6);
                                                    void * t265 = gm_l0;
                                                    void * t266 = gm_l1;
                                                    gm_t88rcucg1b7uk t267 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l32) + 16));
                                                    void * t268 = gm_l1;
                                                    gm_b16_8 t269;
                                                    GM_ST(void *, (uint8_t *)&t269, (void *)(gm_ssdi9g220if8h));
                                                    GM_ST(uintptr_t, (uint8_t *)&t269 + 8, (uintptr_t)(1));
                                                    void * t270 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                                    uint64_t t271 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                    uint64_t t272 = gm_l31;
                                                    if ((uintptr_t)t272 >= (uintptr_t)(t271)) gm_trap_index((uintptr_t)t272, t271, gm_srckg9scnip7e8g, 372, 98);
                                                    uint64_t t273 = GM_LD(uint64_t, (((uint8_t *)t270) + (uintptr_t)t272 * 8));
                                                    gm_t4ce0jd3tdro4 t274;
                                                    GM_ST(uint64_t, ((uint8_t *)&t274 + 0), t273);
                                                    gm_b16_8 t275 = gm_f_format_1amnh72_sso7d0d((void *)NULL, cx, NULL, t274);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t276 = GM_LD(gm_b16_8, ((uint8_t *)&t275));
                                                    gm_b16_8 t277 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t268, t269, t276);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t278 = gm_f_hash_step_ari7fns_sso7d0d((void *)NULL, cx, NULL, t265, t266, t267, t277);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tnpifv20irnph t279;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t279 + 0), t278);
                                                    gm_b0_1 t280 = gm_f_write_aaqg4k2_sso7d0d((void *)NULL, cx, NULL, t264, t279);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb24;
                                                }
gm_lb25:;
                                                gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 371, 21);
                                            }
gm_lb24:;
                                        }
gm_lb23:;
                                        uint64_t t281 = gm_l30;
                                        uint64_t t282 = (uint64_t)((uint64_t)t281 + (uint64_t)((uint64_t)1ULL));
                                        gm_l30 = t282;
                                    }
                                }
gm_lb21:;
                            }
gm_lb19:;
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            uint8_t t283 = GM_LD(uint8_t, ((((uint8_t *)t237) + 24) + 0));
                            uint8_t t284 = (uint8_t)(t283 == ((uint8_t)1ULL));
                            if (!t284) {
                                goto gm_lb26;
                            }
                            gm_t88rcucg1b7uk t285 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t237) + 24) + 8));
                            gm_l33 = t285;
                            gm_b16_8 t286 = GM_LD(gm_b16_8, (((((uint8_t *)t237) + 24) + 8) + 8));
                            gm_l34 = t286;
                            void * t287 = gm_l1;
                            gm_t88rcucg1b7uk t288 = gm_l2;
                            gm_b16_8 t289 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t287, t288);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l35 = t289;
                            void * t290 = gm_l1;
                            gm_t88rcucg1b7uk t291 = gm_l33;
                            gm_b16_8 t292 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t290, t291);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l36 = t292;
                            void * t293 = (void *)((uint8_t *)&F.l6);
                            gm_b16_8 t294 = gm_l36;
                            gm_b16_8 t295 = gm_l36;
                            gm_b16_8 t296 = gm_l8;
                            void * t297 = GM_LD(void *, ((uint8_t *)&gm_l35));
                            uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t298)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t298, gm_srckg9scnip7e8g, 379, 74);
                            uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)t297) + (uintptr_t)((uint64_t)0ULL) * 8));
                            gm_tttl9nsdo1iu6 t300;
                            GM_ST(gm_b16_8, ((uint8_t *)&t300 + 0), t294);
                            GM_ST(gm_b16_8, ((uint8_t *)&t300 + 16), t295);
                            GM_ST(gm_b16_8, ((uint8_t *)&t300 + 32), t296);
                            GM_ST(uint64_t, ((uint8_t *)&t300 + 48), t299);
                            gm_b0_1 t301 = gm_f_write_smkeprb_sso7d0d((void *)NULL, cx, NULL, t293, &t300);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t302 = gm_l34;
                            gm_b16_8 t303 = GM_LD(gm_b16_8, ((uint8_t *)&t302));
                            gm_l37 = t303;
                            gm_l38 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t304 = gm_l38;
                                    uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                    uint8_t t306 = (t304 < t305);
                                    if (!t306) {
                                        goto gm_lb27;
                                    }
                                    {
                                        {
                                            uint64_t t307 = gm_l38;
                                            void * t308 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                            uint64_t t309 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                            uint64_t t310 = gm_l38;
                                            gm_tn8h8p6g79tcs t311 = GM_LD(gm_tn8h8p6g79tcs, (((uint8_t *)t308) + (uintptr_t)t310 * 72));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l48 + 0), t307);
                                            GM_ST(gm_tn8h8p6g79tcs, ((uint8_t *)&gm_l48 + 8), t311);
                                        }
                                        {
                                            {
                                                uint64_t t312 = GM_LD(uint64_t, ((uint8_t *)&gm_l48));
                                                gm_l39 = t312;
                                                {
                                                    memmove(((uint8_t *)&F.l40), (((uint8_t *)&gm_l48) + 8), 72);
                                                }
                                                {
                                                    void * t313 = (void *)((uint8_t *)&F.l6);
                                                    gm_b16_8 t314 = gm_l36;
                                                    gm_b16_8 t315 = gm_f_to_decimal_8bshn5b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l40) + 24)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t316 = GM_LD(gm_b16_8, ((uint8_t *)&t315));
                                                    gm_t6j6smj7qoctu t317;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t317 + 0), t314);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t317 + 16), t316);
                                                    gm_b0_1 t318 = gm_f_write_2tci68e_sso7d0d((void *)NULL, cx, NULL, t313, &t317);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                void * t319 = (void *)((uint8_t *)&F.l6);
                                                uint64_t t320 = gm_l39;
                                                gm_t4ce0jd3tdro4 t321;
                                                GM_ST(uint64_t, ((uint8_t *)&t321 + 0), t320);
                                                gm_b0_1 t322 = gm_f_write_bjaiklv_sso7d0d((void *)NULL, cx, NULL, t319, t321);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                {
                                                    {
                                                        uint8_t t323 = (uint8_t)(((((uint8_t *)&F.l40) + 16))[4] != 0);
                                                        if (!t323) {
                                                            goto gm_lb33;
                                                        }
                                                        gm_t88rcucg1b7uk t324 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l40) + 16));
                                                        gm_l41 = t324;
                                                        void * t325 = (void *)((uint8_t *)&F.l6);
                                                        void * t326 = gm_l0;
                                                        void * t327 = gm_l1;
                                                        gm_t88rcucg1b7uk t328 = gm_l41;
                                                        void * t329 = gm_l1;
                                                        gm_b16_8 t330;
                                                        GM_ST(void *, (uint8_t *)&t330, (void *)(gm_ssdi9g220if8h));
                                                        GM_ST(uintptr_t, (uint8_t *)&t330 + 8, (uintptr_t)(1));
                                                        void * t331 = GM_LD(void *, ((uint8_t *)&gm_l35));
                                                        uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t332)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t332, gm_srckg9scnip7e8g, 384, 99);
                                                        uint64_t t333 = GM_LD(uint64_t, (((uint8_t *)t331) + (uintptr_t)((uint64_t)1ULL) * 8));
                                                        gm_t4ce0jd3tdro4 t334;
                                                        GM_ST(uint64_t, ((uint8_t *)&t334 + 0), t333);
                                                        gm_b16_8 t335 = gm_f_format_1amnh72_sso7d0d((void *)NULL, cx, NULL, t334);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t336 = GM_LD(gm_b16_8, ((uint8_t *)&t335));
                                                        gm_b16_8 t337 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t329, t330, t336);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t338 = gm_f_hash_step_ari7fns_sso7d0d((void *)NULL, cx, NULL, t326, t327, t328, t337);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_tnpifv20irnph t339;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t339 + 0), t338);
                                                        gm_b0_1 t340 = gm_f_write_q1ni37m_sso7d0d((void *)NULL, cx, NULL, t325, t339);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb32;
                                                    }
gm_lb33:;
                                                }
gm_lb32:;
                                                void * t341 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t342;
                                                GM_ST(void *, (uint8_t *)&t342, (void *)(gm_sciq0a78hirud));
                                                GM_ST(uintptr_t, (uint8_t *)&t342 + 8, (uintptr_t)(24));
                                                gm_b0_1 t343 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t341, t342);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb30;
                                            }
gm_lb31:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 380, 17);
                                        }
gm_lb30:;
                                    }
gm_lb29:;
                                    uint64_t t344 = gm_l38;
                                    uint64_t t345 = (uint64_t)((uint64_t)t344 + (uint64_t)((uint64_t)1ULL));
                                    gm_l38 = t345;
                                }
                            }
gm_lb27:;
                            goto gm_lb17;
                        }
gm_lb26:;
                        {
                            uint8_t t346 = GM_LD(uint8_t, ((((uint8_t *)t237) + 24) + 0));
                            uint8_t t347 = (uint8_t)(t346 == ((uint8_t)2ULL));
                            if (!t347) {
                                goto gm_lb34;
                            }
                            goto gm_lb17;
                        }
gm_lb34:;
                        gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 365, 23);
                    }
gm_lb17:;
                    goto gm_lb5;
                }
gm_lb16:;
            }
            {
                {
                    goto gm_lb5;
                }
gm_lb35:;
                gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 333, 5);
            }
        }
gm_lb5:;
    }
    {
        void * t348 = (void *)((uint8_t *)&F.l6);
        gm_b16_8 t349;
        GM_ST(void *, (uint8_t *)&t349, (void *)(gm_sel1fj24qk32p));
        GM_ST(uintptr_t, (uint8_t *)&t349 + 8, (uintptr_t)(14));
        gm_b0_1 t350 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t348, t349);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t351 = gm_l0;
        gm_b16_8 t352 = gm_l5;
        gm_b16_8 t353;
        GM_ST(void *, (uint8_t *)&t353, (void *)(gm_shn8mjp9kc2n2));
        GM_ST(uintptr_t, (uint8_t *)&t353 + 8, (uintptr_t)(8));
        gm_b16_8 t354 = gm_l4;
        gm_b16_8 t355 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t356 = GM_LD(gm_b16_8, ((uint8_t *)&t355));
        gm_b0_1 t357 = gm_f_define_helper_c1utd1n_sso7d0d((void *)NULL, cx, NULL, t351, t352, t353, t354, t356);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t358 = gm_l5;
        F.ret = t358;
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
inline __attribute__((aligned(4))) void gm_f_hash_scalar_pt0pjre(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_hash_scalar_pt0pjre F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* at */
    uint8_t gm_l3; /* signed */
    uint64_t gm_l4; /* storage */
    gm_b16_8 gm_l5; /* c */
    gm_b16_8 gm_l6; /* wide */
    GM_STACK_CHECK(&F, 676u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l7;
    gm_t5v8n6qrn4rh4 gm_l8;
    {
        void * t8 = gm_l0;
        gm_t88rcucg1b7uk t9 = gm_l1;
        gm_f_repr_53quqki((void *)&gm_l8, (void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 8));
            gm_l3 = t12;
            uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)&gm_l8) + 8) + 8));
            gm_l4 = t13;
            void * t14 = gm_l0;
            gm_t88rcucg1b7uk t15 = gm_l1;
            gm_b16_8 t16 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t14, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t16;
            uint64_t t17 = gm_l4;
            uint8_t t18 = (t17 > ((uint64_t)8ULL));
            if (t18) {
                gm_b16_8 t19 = gm_l5;
                gm_b16_8 t20 = gm_l2;
                gm_t6j6smj7qoctu t21;
                GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t19);
                GM_ST(gm_b16_8, ((uint8_t *)&t21 + 16), t20);
                gm_b16_8 t22 = gm_f_format_5f2vpdc((void *)NULL, cx, NULL, &t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t23);
                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                goto gm_fdone;
            }
            uint8_t t24 = gm_l3;
            if (t24) {
                gm_b16_8 t25;
                GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sl6pi8la5phb6));
                GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(19));
                gm_l6 = t25;
            } else {
                gm_b16_8 t26;
                GM_ST(void *, (uint8_t *)&t26, (void *)(gm_slq0l63qf1dvs));
                GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(10));
                gm_l6 = t26;
            }
            {
                gm_b16_8 t27 = gm_l6;
                gm_b16_8 t28 = gm_l5;
                gm_b16_8 t29 = gm_l2;
                gm_tfeab279c16rr t30;
                GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t27);
                GM_ST(gm_b16_8, ((uint8_t *)&t30 + 16), t28);
                GM_ST(gm_b16_8, ((uint8_t *)&t30 + 32), t29);
                gm_b16_8 t31 = gm_f_format_lovbvbi((void *)NULL, cx, NULL, &t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t32);
                ((uint8_t *)&gm_l7)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)1ULL));
            if (!t34) {
                goto gm_lb3;
            }
            {
                void * t35 = gm_l0;
                gm_t88rcucg1b7uk t36 = gm_l1;
                gm_b16_8 t37 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t35, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t38 = gm_l2;
                gm_t6j6smj7qoctu t39;
                GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t37);
                GM_ST(gm_b16_8, ((uint8_t *)&t39 + 16), t38);
                gm_b16_8 t40 = gm_f_format_4hhihlj((void *)NULL, cx, NULL, &t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t41);
                ((uint8_t *)&gm_l7)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)2ULL));
            if (!t43) {
                goto gm_lb4;
            }
            gm_b16_8 t44 = gm_l2;
            gm_tnpifv20irnph t45;
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t44);
            gm_b16_8 t46 = gm_f_format_me0dr2l((void *)NULL, cx, NULL, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
            GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t47);
            ((uint8_t *)&gm_l7)[16] = 1;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)3ULL));
            if (!t49) {
                goto gm_lb5;
            }
            gm_b16_8 t50 = gm_l2;
            gm_tnpifv20irnph t51;
            GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t50);
            gm_b16_8 t52 = gm_f_format_spqp8qq((void *)NULL, cx, NULL, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
            GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t53);
            ((uint8_t *)&gm_l7)[16] = 1;
            goto gm_lb1;
        }
gm_lb5:;
        {
            memset(&gm_l7, 0, sizeof gm_l7);
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 288, 77);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l7), 24);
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
inline __attribute__((aligned(4))) void gm_f_hash_scalar_pt0pjre_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_hash_scalar_pt0pjre F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* at */
    uint8_t gm_l3; /* signed */
    uint64_t gm_l4; /* storage */
    gm_b16_8 gm_l5; /* c */
    gm_b16_8 gm_l6; /* wide */
    GM_STACK_CHECK(&F, 676u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l7;
    gm_t5v8n6qrn4rh4 gm_l8;
    {
        void * t8 = gm_l0;
        gm_t88rcucg1b7uk t9 = gm_l1;
        gm_f_repr_53quqki_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 8));
            gm_l3 = t12;
            uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)&gm_l8) + 8) + 8));
            gm_l4 = t13;
            void * t14 = gm_l0;
            gm_t88rcucg1b7uk t15 = gm_l1;
            gm_b16_8 t16 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t14, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t16;
            uint64_t t17 = gm_l4;
            uint8_t t18 = (t17 > ((uint64_t)8ULL));
            if (t18) {
                gm_b16_8 t19 = gm_l5;
                gm_b16_8 t20 = gm_l2;
                gm_t6j6smj7qoctu t21;
                GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t19);
                GM_ST(gm_b16_8, ((uint8_t *)&t21 + 16), t20);
                gm_b16_8 t22 = gm_f_format_5f2vpdc_sso7d0d((void *)NULL, cx, NULL, &t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t23);
                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                goto gm_fdone;
            }
            uint8_t t24 = gm_l3;
            if (t24) {
                gm_b16_8 t25;
                GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sl6pi8la5phb6));
                GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(19));
                gm_l6 = t25;
            } else {
                gm_b16_8 t26;
                GM_ST(void *, (uint8_t *)&t26, (void *)(gm_slq0l63qf1dvs));
                GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(10));
                gm_l6 = t26;
            }
            {
                gm_b16_8 t27 = gm_l6;
                gm_b16_8 t28 = gm_l5;
                gm_b16_8 t29 = gm_l2;
                gm_tfeab279c16rr t30;
                GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t27);
                GM_ST(gm_b16_8, ((uint8_t *)&t30 + 16), t28);
                GM_ST(gm_b16_8, ((uint8_t *)&t30 + 32), t29);
                gm_b16_8 t31 = gm_f_format_lovbvbi_sso7d0d((void *)NULL, cx, NULL, &t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t32);
                ((uint8_t *)&gm_l7)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)1ULL));
            if (!t34) {
                goto gm_lb3;
            }
            {
                void * t35 = gm_l0;
                gm_t88rcucg1b7uk t36 = gm_l1;
                gm_b16_8 t37 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t35, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t38 = gm_l2;
                gm_t6j6smj7qoctu t39;
                GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t37);
                GM_ST(gm_b16_8, ((uint8_t *)&t39 + 16), t38);
                gm_b16_8 t40 = gm_f_format_4hhihlj_sso7d0d((void *)NULL, cx, NULL, &t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t41);
                ((uint8_t *)&gm_l7)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)2ULL));
            if (!t43) {
                goto gm_lb4;
            }
            gm_b16_8 t44 = gm_l2;
            gm_tnpifv20irnph t45;
            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t44);
            gm_b16_8 t46 = gm_f_format_me0dr2l_sso7d0d((void *)NULL, cx, NULL, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
            GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t47);
            ((uint8_t *)&gm_l7)[16] = 1;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)3ULL));
            if (!t49) {
                goto gm_lb5;
            }
            gm_b16_8 t50 = gm_l2;
            gm_tnpifv20irnph t51;
            GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t50);
            gm_b16_8 t52 = gm_f_format_spqp8qq_sso7d0d((void *)NULL, cx, NULL, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
            GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t53);
            ((uint8_t *)&gm_l7)[16] = 1;
            goto gm_lb1;
        }
gm_lb5:;
        {
            memset(&gm_l7, 0, sizeof gm_l7);
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 288, 77);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l7), 24);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hash_step_ari7fns(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_hash_step_ari7fns F;
    void * gm_l0; /* h */
    void * gm_l1; /* ty */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* at */
    gm_b16_8 gm_l4; /* ap */
    gm_b16_8 gm_l5; /* e */
    GM_STACK_CHECK(&F, 438u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_th2lqbo77pvsc gm_l6;
    void * t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)t4) + 1224));
    if (t5) {
        gm_b16_8 t6 = gm_l3;
        gm_tnpifv20irnph t7;
        GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t6);
        gm_b16_8 t8 = gm_f_format_gb99gk9((void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        gm_l4 = t9;
    } else {
        gm_b16_8 t10 = gm_l3;
        gm_l4 = t10;
    }
    {
        {
            void * t11 = gm_l1;
            gm_t88rcucg1b7uk t12 = gm_l2;
            gm_b16_8 t13 = gm_l4;
            gm_f_hash_scalar_pt0pjre((void *)&gm_l6, (void *)NULL, cx, NULL, t11, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
            if (!t14) {
                goto gm_lb2;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
            gm_l5 = t15;
            gm_b16_8 t16 = gm_l5;
            gm_tnpifv20irnph t17;
            GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t16);
            gm_b16_8 t18 = gm_f_format_8nj2557((void *)NULL, cx, NULL, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
            F.ret = t19;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t20 = gm_l0;
    void * t21 = gm_l1;
    gm_t88rcucg1b7uk t22 = gm_l2;
    gm_b16_8 t23 = gm_f_hash_fn_nlk82uj((void *)NULL, cx, NULL, t20, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t24 = gm_l3;
    gm_t6j6smj7qoctu t25;
    GM_ST(gm_b16_8, ((uint8_t *)&t25 + 0), t23);
    GM_ST(gm_b16_8, ((uint8_t *)&t25 + 16), t24);
    gm_b16_8 t26 = gm_f_format_edav5jt((void *)NULL, cx, NULL, &t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hash_step_ari7fns_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_hash_step_ari7fns F;
    void * gm_l0; /* h */
    void * gm_l1; /* ty */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* at */
    gm_b16_8 gm_l4; /* ap */
    gm_b16_8 gm_l5; /* e */
    GM_STACK_CHECK(&F, 438u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_th2lqbo77pvsc gm_l6;
    void * t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)t4) + 1224));
    if (t5) {
        gm_b16_8 t6 = gm_l3;
        gm_tnpifv20irnph t7;
        GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t6);
        gm_b16_8 t8 = gm_f_format_gb99gk9_sso7d0d((void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        gm_l4 = t9;
    } else {
        gm_b16_8 t10 = gm_l3;
        gm_l4 = t10;
    }
    {
        {
            void * t11 = gm_l1;
            gm_t88rcucg1b7uk t12 = gm_l2;
            gm_b16_8 t13 = gm_l4;
            gm_f_hash_scalar_pt0pjre_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t11, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
            if (!t14) {
                goto gm_lb2;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
            gm_l5 = t15;
            gm_b16_8 t16 = gm_l5;
            gm_tnpifv20irnph t17;
            GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t16);
            gm_b16_8 t18 = gm_f_format_8nj2557_sso7d0d((void *)NULL, cx, NULL, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
            F.ret = t19;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t20 = gm_l0;
    void * t21 = gm_l1;
    gm_t88rcucg1b7uk t22 = gm_l2;
    gm_b16_8 t23 = gm_f_hash_fn_nlk82uj_sso7d0d((void *)NULL, cx, NULL, t20, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t24 = gm_l3;
    gm_t6j6smj7qoctu t25;
    GM_ST(gm_b16_8, ((uint8_t *)&t25 + 0), t23);
    GM_ST(gm_b16_8, ((uint8_t *)&t25 + 16), t24);
    gm_b16_8 t26 = gm_f_format_edav5jt_sso7d0d((void *)NULL, cx, NULL, &t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hat_v2ribpn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_hat_v2ribpn F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l1; /* v */
    gm_b16_8 gm_l2; /* off */
    GM_STACK_CHECK(&F, 305u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l3;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 1224));
    if (t3) {
        gm_b16_8 t4 = gm_l1;
        gm_b16_8 t5 = gm_l2;
        gm_t6j6smj7qoctu t6;
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t4);
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
        gm_b16_8 t7 = gm_f_format_ktdadb7((void *)NULL, cx, NULL, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
        gm_l3 = t8;
    } else {
        gm_b16_8 t9 = gm_l1;
        gm_b16_8 t10 = gm_l2;
        gm_t6j6smj7qoctu t11;
        GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t9);
        GM_ST(gm_b16_8, ((uint8_t *)&t11 + 16), t10);
        gm_b16_8 t12 = gm_f_format_9m5qmr2((void *)NULL, cx, NULL, &t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
        gm_l3 = t13;
    }
    gm_b16_8 t14 = gm_l3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hat_v2ribpn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_hat_v2ribpn F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l1; /* v */
    gm_b16_8 gm_l2; /* off */
    GM_STACK_CHECK(&F, 305u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l3;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 1224));
    if (t3) {
        gm_b16_8 t4 = gm_l1;
        gm_b16_8 t5 = gm_l2;
        gm_t6j6smj7qoctu t6;
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t4);
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
        gm_b16_8 t7 = gm_f_format_ktdadb7_sso7d0d((void *)NULL, cx, NULL, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
        gm_l3 = t8;
    } else {
        gm_b16_8 t9 = gm_l1;
        gm_b16_8 t10 = gm_l2;
        gm_t6j6smj7qoctu t11;
        GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t9);
        GM_ST(gm_b16_8, ((uint8_t *)&t11 + 16), t10);
        gm_b16_8 t12 = gm_f_format_9m5qmr2_sso7d0d((void *)NULL, cx, NULL, &t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
        gm_l3 = t13;
    }
    gm_b16_8 t14 = gm_l3;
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_helper_name_fob48de(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_t88rcucg1b7uk a3);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_helper_name_fob48de_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_t88rcucg1b7uk a3);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_hptr_pggno2s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_hptr_pggno2s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_less_fn_64um0ab(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_less_fn_64um0ab F;
    void * gm_l0; /* h */
    void * gm_l1; /* ty */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* n */
    gm_b16_8 gm_l4; /* params */
    gm_b16_8 gm_l5; /* name */
    uint64_t gm_l7; /* p */
    gm_b16_8 gm_l8; /* ap */
    gm_b16_8 gm_l9; /* bp */
    gm_b16_8 gm_l10; /* c */
    gm_b16_8 gm_l11; /* c */
    gm_b16_8 gm_l12; /* elems */
    gm_b16_8 gm_l13; /* offs */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    gm_t88rcucg1b7uk gm_l17; /* et */
    gm_b16_8 gm_l18; /* fe */
    gm_b16_8 gm_l19; /* fl */
    gm_b16_8 gm_l20; /* os */
    gm_b16_8 gm_l21; /* aa */
    gm_b16_8 gm_l22; /* bb */
    gm_t88rcucg1b7uk gm_l23; /* elem */
    gm_tf5srh4mp4b3i gm_l24; /* array_len */
    uint64_t gm_l25; /* len */
    gm_t88rcucg1b7uk gm_l26; /* el */
    gm_t88rcucg1b7uk gm_l27; /* el */
    uint64_t gm_l28; /* esz */
    uint64_t gm_l29; /* n */
    gm_b16_8 gm_l30; /* fe */
    gm_b16_8 gm_l31; /* fl */
    uint64_t gm_l32; /* n */
    gm_b16_8 gm_l33; /* fe */
    gm_b16_8 gm_l34; /* fl */
    gm_t88rcucg1b7uk gm_l35; /* tag */
    gm_b16_8 gm_l36; /* tc */
    uint64_t gm_l37; /* o */
    gm_t88rcucg1b7uk gm_l39; /* u */
    gm_b16_8 gm_l40; /* f */
    GM_STACK_CHECK(&F, 3646u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l41;
    gm_t5v8n6qrn4rh4 gm_l42;
    gm_tlehlk3mrhb8h gm_l43;
    gm_tlcm4lvu3g1a8 gm_l44;
    gm_tlehlk3mrhb8h gm_l45;
    gm_b16_8 gm_l46;
    {
        {
            {
                void * t39 = gm_l0;
                void * t40 = (void *)(((uint8_t *)t39) + 144);
                uint32_t t41 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                gm_f_get_gnmase9((void *)&gm_l41, t40, t41);
                uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l41))[16] != 0);
                if (!t42) {
                    goto gm_lb2;
                }
                gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                gm_l3 = t43;
                gm_b16_8 t44 = gm_l3;
                F.ret = t44;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t45 = gm_l1;
        uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)t45) + 1224));
        if (t46) {
            gm_b16_8 t47;
            GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sfpbhobv3f9e4));
            GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(22));
            gm_l4 = t47;
        } else {
            gm_b16_8 t48;
            GM_ST(void *, (uint8_t *)&t48, (void *)(gm_sqg70d5uem21e));
            GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(34));
            gm_l4 = t48;
        }
        void * t49 = gm_l0;
        void * t50 = gm_l1;
        void * t51 = gm_l0;
        void * t52 = (void *)(((uint8_t *)t51) + 144);
        gm_b16_8 t53;
        GM_ST(void *, (uint8_t *)&t53, (void *)(gm_surrjo1qo53mh));
        GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(2));
        gm_t88rcucg1b7uk t54 = gm_l2;
        gm_b16_8 t55;
        GM_ST(void *, (uint8_t *)&t55, (void *)(gm_s929lennfd3g6));
        GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(4));
        gm_b16_8 t56 = gm_l4;
        gm_b16_8 t57 = gm_f_declare_helper_k8mi0a4((void *)NULL, cx, NULL, t49, t50, t52, t53, t54, t55, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t57;
        gm_trqfvmjtt4sij t58;
        gm_f_list_uvfu1k1((void *)&t58, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t58;
        void * t59 = gm_l1;
        uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)t59) + 8));
        gm_l7 = t60;
        void * t61 = gm_l1;
        gm_b16_8 t62;
        GM_ST(void *, (uint8_t *)&t62, (void *)(gm_so78814tnt5g5));
        GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(1));
        gm_b16_8 t63 = gm_f_hptr_pggno2s((void *)NULL, cx, NULL, t61, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t63;
        void * t64 = gm_l1;
        gm_b16_8 t65;
        GM_ST(void *, (uint8_t *)&t65, (void *)(gm_s50pmptf3idds));
        GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(1));
        gm_b16_8 t66 = gm_f_hptr_pggno2s((void *)NULL, cx, NULL, t64, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t66;
        void * t67 = gm_l1;
        gm_t88rcucg1b7uk t68 = gm_l2;
        gm_f_repr_53quqki((void *)&gm_l42, (void *)NULL, cx, NULL, t67, t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                {
                    {
                        {
                            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)0ULL));
                            if (!t70) {
                                goto gm_lb6;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                            uint8_t t72 = (uint8_t)(t71 == ((uint8_t)1ULL));
                            if (!t72) {
                                goto gm_lb7;
                            }
                            goto gm_lb5;
                        }
gm_lb7:;
                        {
                            uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                            uint8_t t74 = (uint8_t)(t73 == ((uint8_t)2ULL));
                            if (!t74) {
                                goto gm_lb8;
                            }
                            goto gm_lb5;
                        }
gm_lb8:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t75 = gm_l1;
                    gm_t88rcucg1b7uk t76 = gm_l2;
                    gm_b16_8 t77 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t75, t76);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t77;
                    void * t78 = (void *)((uint8_t *)&F.l6);
                    gm_b16_8 t79 = gm_l10;
                    gm_b16_8 t80 = gm_l8;
                    gm_b16_8 t81 = gm_l10;
                    gm_b16_8 t82 = gm_l9;
                    gm_t0uuhaljsf410 t83;
                    GM_ST(gm_b16_8, ((uint8_t *)&t83 + 0), t79);
                    GM_ST(gm_b16_8, ((uint8_t *)&t83 + 16), t80);
                    GM_ST(gm_b16_8, ((uint8_t *)&t83 + 32), t81);
                    GM_ST(gm_b16_8, ((uint8_t *)&t83 + 48), t82);
                    gm_b0_1 t84 = gm_f_write_lsehbqb((void *)NULL, cx, NULL, t78, &t83);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)3ULL));
                    if (!t86) {
                        goto gm_lb9;
                    }
                    void * t87 = gm_l1;
                    uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)t87) + 1224));
                    if (t88) {
                        gm_b16_8 t89;
                        GM_ST(void *, (uint8_t *)&t89, (void *)(gm_siblunnp4nahm));
                        GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(9));
                        gm_l11 = t89;
                    } else {
                        gm_b16_8 t90;
                        GM_ST(void *, (uint8_t *)&t90, (void *)(gm_s44ek1gecbajs));
                        GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(6));
                        gm_l11 = t90;
                    }
                    void * t91 = (void *)((uint8_t *)&F.l6);
                    gm_b16_8 t92 = gm_l11;
                    gm_b16_8 t93 = gm_l8;
                    gm_b16_8 t94 = gm_l11;
                    gm_b16_8 t95 = gm_l9;
                    gm_t0uuhaljsf410 t96;
                    GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t92);
                    GM_ST(gm_b16_8, ((uint8_t *)&t96 + 16), t93);
                    GM_ST(gm_b16_8, ((uint8_t *)&t96 + 32), t94);
                    GM_ST(gm_b16_8, ((uint8_t *)&t96 + 48), t95);
                    gm_b0_1 t97 = gm_f_write_lsehbqb((void *)NULL, cx, NULL, t91, &t96);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb9:;
                {
                    {
                        void * t98 = gm_l1;
                        gm_t88rcucg1b7uk t99 = gm_l2;
                        gm_f_kind_ghvav22((void *)&gm_l43, t98, GM_CONV(gm_csguankko4lmhd, t99));
                        {
                            {
                                {
                                    uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                    uint8_t t101 = (uint8_t)(t100 == ((uint8_t)12ULL));
                                    if (!t101) {
                                        goto gm_lb12;
                                    }
                                    gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l43) + 8));
                                    gm_l12 = t102;
                                    void * t103 = gm_l1;
                                    gm_t88rcucg1b7uk t104 = gm_l2;
                                    gm_b16_8 t105 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t103, t104);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l13 = t105;
                                    gm_b16_8 t106 = gm_l12;
                                    gm_l14 = t106;
                                    gm_l15 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t107 = gm_l15;
                                            uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                            uint8_t t109 = (t107 < t108);
                                            if (!t109) {
                                                goto gm_lb13;
                                            }
                                            {
                                                uint64_t t110 = gm_l15;
                                                void * t111 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                uint64_t t113 = gm_l15;
                                                gm_t88rcucg1b7uk t114 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t111) + (uintptr_t)t113 * 4));
                                                gm_tlcm4lvu3g1a8 t115;
                                                GM_ST(uint32_t, (uint8_t *)&t115 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t115 + 0), t110);
                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t115 + 8), t114);
                                                gm_l44 = t115;
                                                {
                                                    {
                                                        uint64_t t116 = GM_LD(uint64_t, ((uint8_t *)&gm_l44));
                                                        gm_l16 = t116;
                                                        gm_t88rcucg1b7uk t117 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l44) + 8));
                                                        gm_l17 = t117;
                                                        void * t118 = gm_l0;
                                                        void * t119 = gm_l1;
                                                        gm_t88rcucg1b7uk t120 = gm_l17;
                                                        gm_b16_8 t121 = gm_f_eq_fn_5udvcnu((void *)NULL, cx, NULL, t118, t119, t120);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l18 = t121;
                                                        void * t122 = gm_l0;
                                                        void * t123 = gm_l1;
                                                        gm_t88rcucg1b7uk t124 = gm_l17;
                                                        gm_b16_8 t125 = gm_f_less_fn_64um0ab((void *)NULL, cx, NULL, t122, t123, t124);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l19 = t125;
                                                        void * t126 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                                        uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                                        uint64_t t128 = gm_l16;
                                                        if ((uintptr_t)t128 >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)t128, t127, gm_srckg9scnip7e8g, 206, 44);
                                                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t126) + (uintptr_t)t128 * 8));
                                                        gm_t4ce0jd3tdro4 t130;
                                                        GM_ST(uint64_t, ((uint8_t *)&t130 + 0), t129);
                                                        gm_b16_8 t131 = gm_f_format_1amnh72((void *)NULL, cx, NULL, t130);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l20 = t131;
                                                        void * t132 = gm_l1;
                                                        gm_b16_8 t133;
                                                        GM_ST(void *, (uint8_t *)&t133, (void *)(gm_so78814tnt5g5));
                                                        GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(1));
                                                        gm_b16_8 t134 = gm_l20;
                                                        gm_b16_8 t135 = GM_LD(gm_b16_8, ((uint8_t *)&t134));
                                                        gm_b16_8 t136 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t132, t133, t135);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l21 = t136;
                                                        void * t137 = gm_l1;
                                                        gm_b16_8 t138;
                                                        GM_ST(void *, (uint8_t *)&t138, (void *)(gm_s50pmptf3idds));
                                                        GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(1));
                                                        gm_b16_8 t139 = gm_l20;
                                                        gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&t139));
                                                        gm_b16_8 t141 = gm_f_hat_v2ribpn((void *)NULL, cx, NULL, t137, t138, t140);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l22 = t141;
                                                        void * t142 = (void *)((uint8_t *)&F.l6);
                                                        gm_b16_8 t143 = gm_l18;
                                                        gm_b16_8 t144 = gm_l21;
                                                        gm_b16_8 t145 = gm_l22;
                                                        gm_b16_8 t146 = gm_l19;
                                                        gm_b16_8 t147 = gm_l21;
                                                        gm_b16_8 t148 = gm_l22;
                                                        gm_tif3elqk01bdl t149;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 0), t143);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 16), t144);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 32), t145);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 48), t146);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 64), t147);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 80), t148);
                                                        gm_b0_1 t150 = gm_f_write_k3rmfu9((void *)NULL, cx, NULL, t142, &t149);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb16;
                                                    }
gm_lb17:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 203, 17);
                                                }
gm_lb16:;
                                            }
gm_lb15:;
                                            uint64_t t151 = gm_l15;
                                            uint64_t t152 = (uint64_t)((uint64_t)t151 + (uint64_t)((uint64_t)1ULL));
                                            gm_l15 = t152;
                                        }
                                    }
gm_lb13:;
                                    void * t153 = (void *)((uint8_t *)&F.l6);
                                    gm_b16_8 t154;
                                    GM_ST(void *, (uint8_t *)&t154, (void *)(gm_sug64ltbhov0m));
                                    GM_ST(uintptr_t, (uint8_t *)&t154 + 8, (uintptr_t)(18));
                                    gm_b0_1 t155 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t153, t154);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb11;
                                }
gm_lb12:;
                            }
                            {
                                {
                                    {
                                        {
                                            uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                            uint8_t t157 = (uint8_t)(t156 == ((uint8_t)11ULL));
                                            if (!t157) {
                                                goto gm_lb20;
                                            }
                                            goto gm_lb19;
                                        }
gm_lb20:;
                                        {
                                            uint8_t t158 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                            uint8_t t159 = (uint8_t)(t158 == ((uint8_t)10ULL));
                                            if (!t159) {
                                                goto gm_lb21;
                                            }
                                            goto gm_lb19;
                                        }
gm_lb21:;
                                        goto gm_lb18;
                                    }
gm_lb19:;
                                    gm_t88rcucg1b7uk t160 = gm_l2;
                                    gm_l23 = t160;
                                    gm_tf5srh4mp4b3i t161;
                                    memset(&t161, 0, sizeof t161);
                                    gm_l24 = t161;
                                    void * t162 = gm_l1;
                                    gm_t88rcucg1b7uk t163 = gm_l2;
                                    gm_f_kind_ghvav22((void *)&gm_l45, t162, GM_CONV(gm_csguankko4lmhd, t163));
                                    {
                                        {
                                            uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                                            uint8_t t165 = (uint8_t)(t164 == ((uint8_t)11ULL));
                                            if (!t165) {
                                                goto gm_lb23;
                                            }
                                            uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            gm_l25 = t166;
                                            gm_t88rcucg1b7uk t167 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l45) + 8) + 8));
                                            gm_l26 = t167;
                                            gm_t88rcucg1b7uk t168 = gm_l26;
                                            gm_l23 = t168;
                                            uint64_t t169 = gm_l25;
                                            gm_tf5srh4mp4b3i t170;
                                            GM_ST(uint8_t, (uint8_t *)&t170 + 9, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t170 + 10, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t170 + 12, 0);
                                            GM_ST(uint64_t, ((uint8_t *)&t170), t169);
                                            ((uint8_t *)&t170)[8] = 1;
                                            gm_l24 = t170;
                                            goto gm_lb22;
                                        }
gm_lb23:;
                                        {
                                            uint8_t t171 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                                            uint8_t t172 = (uint8_t)(t171 == ((uint8_t)10ULL));
                                            if (!t172) {
                                                goto gm_lb24;
                                            }
                                            gm_t88rcucg1b7uk t173 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l45) + 8) + 4));
                                            gm_l27 = t173;
                                            gm_t88rcucg1b7uk t174 = gm_l27;
                                            gm_l23 = t174;
                                            goto gm_lb22;
                                        }
gm_lb24:;
                                        {
                                            gm_trap("reached `@unreachable()`", gm_srckg9scnip7e8g, 222, 26);
                                        }
gm_lb25:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 216, 17);
                                    }
gm_lb22:;
                                    void * t175 = gm_l1;
                                    gm_t88rcucg1b7uk t176 = gm_l23;
                                    uint64_t t177 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t175, t176);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l28 = t177;
                                    void * t178 = gm_l1;
                                    uint8_t t179 = GM_LD(uint8_t, (((uint8_t *)t178) + 1224));
                                    if (t179) {
                                        {
                                            {
                                                uint8_t t180 = (uint8_t)((((uint8_t *)&gm_l24))[8] != 0);
                                                if (!t180) {
                                                    goto gm_lb27;
                                                }
                                                uint64_t t181 = GM_LD(uint64_t, ((uint8_t *)&gm_l24));
                                                gm_l29 = t181;
                                                void * t182 = (void *)((uint8_t *)&F.l6);
                                                uint64_t t183 = gm_l29;
                                                uint64_t t184 = gm_l29;
                                                gm_t2lqu8jsj511d t185;
                                                GM_ST(uint64_t, ((uint8_t *)&t185 + 0), t183);
                                                GM_ST(uint64_t, ((uint8_t *)&t185 + 8), t184);
                                                gm_b0_1 t186 = gm_f_write_3dt57mn((void *)NULL, cx, NULL, t182, t185);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb26;
                                            }
gm_lb27:;
                                            void * t187 = (void *)((uint8_t *)&F.l6);
                                            uint64_t t188 = gm_l7;
                                            uint64_t t189 = gm_l7;
                                            gm_t2lqu8jsj511d t190;
                                            GM_ST(uint64_t, ((uint8_t *)&t190 + 0), t188);
                                            GM_ST(uint64_t, ((uint8_t *)&t190 + 8), t189);
                                            gm_b0_1 t191 = gm_f_write_nicu7f6((void *)NULL, cx, NULL, t187, t190);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t192 = (void *)((uint8_t *)&F.l6);
                                            uint64_t t193 = gm_l28;
                                            gm_t4ce0jd3tdro4 t194;
                                            GM_ST(uint64_t, ((uint8_t *)&t194 + 0), t193);
                                            gm_b0_1 t195 = gm_f_write_6mf68dr((void *)NULL, cx, NULL, t192, t194);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t196 = (void *)((uint8_t *)&F.l6);
                                            uint64_t t197 = gm_l28;
                                            gm_t4ce0jd3tdro4 t198;
                                            GM_ST(uint64_t, ((uint8_t *)&t198 + 0), t197);
                                            gm_b0_1 t199 = gm_f_write_kr2ul8v((void *)NULL, cx, NULL, t196, t198);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
gm_lb26:;
                                        {
                                            void * t200 = gm_l1;
                                            gm_t88rcucg1b7uk t201 = gm_l23;
                                            gm_t5v8n6qrn4rh4 t202;
                                            gm_f_repr_53quqki((void *)&t202, (void *)NULL, cx, NULL, t200, t201);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tuglhjjmj2g58 t203;
                                            GM_ST(uint8_t, (uint8_t *)&t203 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t203 + 2, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t203 + 0), ((uint8_t)0));
                                            GM_ST(uint32_t, ((uint8_t *)&t203 + 4), ((uint32_t)8ULL));
                                            GM_ST(uint64_t, ((uint8_t *)&t203 + 8), ((uint64_t)1ULL));
                                            uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&t202) + 0));
                                            uint8_t t205 = (uint8_t)(t204 == ((uint8_t)0ULL));
                                            if (t205) {
                                                gm_tuglhjjmj2g58 t206 = GM_LD(gm_tuglhjjmj2g58, (((uint8_t *)&t202) + 8));
                                                t205 = (uint8_t)gm_eqvs1pd373b1(((uint8_t *)&t206), ((uint8_t *)&t203));
                                            }
                                            uint8_t t207 = (uint8_t)(t205);
                                            gm_t5v8n6qrn4rh4 t208;
                                            GM_ST(uint8_t, (uint8_t *)&t208 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t208 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t208 + 4, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t208 + 0), ((uint8_t)0ULL));
                                            GM_ST(gm_tuglhjjmj2g58, ((uint8_t *)&t208 + 8), t203);
                                            if (t207) {
                                                void * t209 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t210;
                                                GM_ST(void *, (uint8_t *)&t210, (void *)(gm_sgp994oe5b2ne));
                                                GM_ST(uintptr_t, (uint8_t *)&t210 + 8, (uintptr_t)(122));
                                                gm_b0_1 t211 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t209, t210);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            } else {
                                                void * t212 = gm_l0;
                                                void * t213 = gm_l1;
                                                gm_t88rcucg1b7uk t214 = gm_l23;
                                                gm_b16_8 t215 = gm_f_eq_fn_5udvcnu((void *)NULL, cx, NULL, t212, t213, t214);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l30 = t215;
                                                void * t216 = gm_l0;
                                                void * t217 = gm_l1;
                                                gm_t88rcucg1b7uk t218 = gm_l23;
                                                gm_b16_8 t219 = gm_f_less_fn_64um0ab((void *)NULL, cx, NULL, t216, t217, t218);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l31 = t219;
                                                void * t220 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t221 = gm_l30;
                                                uint64_t t222 = gm_l28;
                                                uint64_t t223 = gm_l28;
                                                gm_b16_8 t224 = gm_l31;
                                                uint64_t t225 = gm_l28;
                                                uint64_t t226 = gm_l28;
                                                gm_tr4ummvbupakb t227;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t227 + 0), t221);
                                                GM_ST(uint64_t, ((uint8_t *)&t227 + 16), t222);
                                                GM_ST(uint64_t, ((uint8_t *)&t227 + 24), t223);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t227 + 32), t224);
                                                GM_ST(uint64_t, ((uint8_t *)&t227 + 48), t225);
                                                GM_ST(uint64_t, ((uint8_t *)&t227 + 56), t226);
                                                gm_b0_1 t228 = gm_f_write_qemkfgh((void *)NULL, cx, NULL, t220, &t227);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t229 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t230;
                                                GM_ST(void *, (uint8_t *)&t230, (void *)(gm_sge6a56sqn6kj));
                                                GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(20));
                                                gm_b0_1 t231 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t229, t230);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                        }
                                    } else {
                                        {
                                            {
                                                uint8_t t232 = (uint8_t)((((uint8_t *)&gm_l24))[8] != 0);
                                                if (!t232) {
                                                    goto gm_lb29;
                                                }
                                                uint64_t t233 = GM_LD(uint64_t, ((uint8_t *)&gm_l24));
                                                gm_l32 = t233;
                                                void * t234 = (void *)((uint8_t *)&F.l6);
                                                uint64_t t235 = gm_l32;
                                                uint64_t t236 = gm_l32;
                                                gm_t2lqu8jsj511d t237;
                                                GM_ST(uint64_t, ((uint8_t *)&t237 + 0), t235);
                                                GM_ST(uint64_t, ((uint8_t *)&t237 + 8), t236);
                                                gm_b0_1 t238 = gm_f_write_8tfqc0p((void *)NULL, cx, NULL, t234, t237);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb28;
                                            }
gm_lb29:;
                                            void * t239 = (void *)((uint8_t *)&F.l6);
                                            uint64_t t240 = gm_l7;
                                            uint64_t t241 = gm_l7;
                                            gm_t2lqu8jsj511d t242;
                                            GM_ST(uint64_t, ((uint8_t *)&t242 + 0), t240);
                                            GM_ST(uint64_t, ((uint8_t *)&t242 + 8), t241);
                                            gm_b0_1 t243 = gm_f_write_k88klp2((void *)NULL, cx, NULL, t239, t242);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t244 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t245;
                                            GM_ST(void *, (uint8_t *)&t245, (void *)(gm_sor8flejv9lfq));
                                            GM_ST(uintptr_t, (uint8_t *)&t245 + 8, (uintptr_t)(66));
                                            gm_b0_1 t246 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t244, t245);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
gm_lb28:;
                                        {
                                            void * t247 = gm_l1;
                                            gm_t88rcucg1b7uk t248 = gm_l23;
                                            gm_t5v8n6qrn4rh4 t249;
                                            gm_f_repr_53quqki((void *)&t249, (void *)NULL, cx, NULL, t247, t248);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tuglhjjmj2g58 t250;
                                            GM_ST(uint8_t, (uint8_t *)&t250 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t250 + 2, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t250 + 0), ((uint8_t)0));
                                            GM_ST(uint32_t, ((uint8_t *)&t250 + 4), ((uint32_t)8ULL));
                                            GM_ST(uint64_t, ((uint8_t *)&t250 + 8), ((uint64_t)1ULL));
                                            uint8_t t251 = GM_LD(uint8_t, (((uint8_t *)&t249) + 0));
                                            uint8_t t252 = (uint8_t)(t251 == ((uint8_t)0ULL));
                                            if (t252) {
                                                gm_tuglhjjmj2g58 t253 = GM_LD(gm_tuglhjjmj2g58, (((uint8_t *)&t249) + 8));
                                                t252 = (uint8_t)gm_eqvs1pd373b1(((uint8_t *)&t253), ((uint8_t *)&t250));
                                            }
                                            uint8_t t254 = (uint8_t)(t252);
                                            gm_t5v8n6qrn4rh4 t255;
                                            GM_ST(uint8_t, (uint8_t *)&t255 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t255 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t255 + 4, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t255 + 0), ((uint8_t)0ULL));
                                            GM_ST(gm_tuglhjjmj2g58, ((uint8_t *)&t255 + 8), t250);
                                            if (t254) {
                                                void * t256 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t257;
                                                GM_ST(void *, (uint8_t *)&t257, (void *)(gm_sup5ecv5jiqbn));
                                                GM_ST(uintptr_t, (uint8_t *)&t257 + 8, (uintptr_t)(118));
                                                gm_b0_1 t258 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t256, t257);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            } else {
                                                void * t259 = gm_l0;
                                                void * t260 = gm_l1;
                                                gm_t88rcucg1b7uk t261 = gm_l23;
                                                gm_b16_8 t262 = gm_f_eq_fn_5udvcnu((void *)NULL, cx, NULL, t259, t260, t261);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l33 = t262;
                                                void * t263 = gm_l0;
                                                void * t264 = gm_l1;
                                                gm_t88rcucg1b7uk t265 = gm_l23;
                                                gm_b16_8 t266 = gm_f_less_fn_64um0ab((void *)NULL, cx, NULL, t263, t264, t265);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l34 = t266;
                                                void * t267 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t268 = gm_l33;
                                                uint64_t t269 = gm_l28;
                                                uint64_t t270 = gm_l28;
                                                gm_b16_8 t271 = gm_l34;
                                                uint64_t t272 = gm_l28;
                                                uint64_t t273 = gm_l28;
                                                gm_tr4ummvbupakb t274;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t274 + 0), t268);
                                                GM_ST(uint64_t, ((uint8_t *)&t274 + 16), t269);
                                                GM_ST(uint64_t, ((uint8_t *)&t274 + 24), t270);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t274 + 32), t271);
                                                GM_ST(uint64_t, ((uint8_t *)&t274 + 48), t272);
                                                GM_ST(uint64_t, ((uint8_t *)&t274 + 56), t273);
                                                gm_b0_1 t275 = gm_f_write_aakaioo((void *)NULL, cx, NULL, t267, &t274);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t276 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t277;
                                                GM_ST(void *, (uint8_t *)&t277, (void *)(gm_sge6a56sqn6kj));
                                                GM_ST(uintptr_t, (uint8_t *)&t277 + 8, (uintptr_t)(20));
                                                gm_b0_1 t278 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t276, t277);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                        }
                                    }
                                    goto gm_lb11;
                                }
gm_lb18:;
                            }
                            {
                                {
                                    uint8_t t279 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                    uint8_t t280 = (uint8_t)(t279 == ((uint8_t)17ULL));
                                    if (!t280) {
                                        goto gm_lb30;
                                    }
                                    void * t281 = gm_l1;
                                    gm_t88rcucg1b7uk t282 = gm_l2;
                                    void * t283 = gm_f_adt_of_gej99vn(t281, GM_CONV(gm_csguankko4lmhd, t282));
                                    {
                                        {
                                            uint8_t t284 = GM_LD(uint8_t, ((((uint8_t *)t283) + 24) + 0));
                                            uint8_t t285 = (uint8_t)(t284 == ((uint8_t)1ULL));
                                            if (!t285) {
                                                goto gm_lb32;
                                            }
                                            gm_t88rcucg1b7uk t286 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t283) + 24) + 8));
                                            gm_l35 = t286;
                                            void * t287 = gm_l1;
                                            gm_t88rcucg1b7uk t288 = gm_l35;
                                            gm_b16_8 t289 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t287, t288);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l36 = t289;
                                            void * t290 = gm_l1;
                                            gm_t88rcucg1b7uk t291 = gm_l2;
                                            gm_b16_8 t292 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t290, t291);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l46 = t292;
                                            void * t293 = GM_LD(void *, ((uint8_t *)&gm_l46));
                                            uint64_t t294 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t294)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t294, gm_srckg9scnip7e8g, 262, 26);
                                            uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)t293) + (uintptr_t)((uint64_t)0ULL) * 8));
                                            gm_l37 = t295;
                                            void * t296 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t297 = gm_l36;
                                            gm_b16_8 t298 = gm_l8;
                                            uint64_t t299 = gm_l37;
                                            gm_b16_8 t300 = gm_l36;
                                            gm_b16_8 t301 = gm_l9;
                                            uint64_t t302 = gm_l37;
                                            gm_tb25k8sv3k7o0 t303;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t303 + 0), t297);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t303 + 16), t298);
                                            GM_ST(uint64_t, ((uint8_t *)&t303 + 32), t299);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t303 + 40), t300);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t303 + 56), t301);
                                            GM_ST(uint64_t, ((uint8_t *)&t303 + 72), t302);
                                            gm_b0_1 t304 = gm_f_write_1nu8a92((void *)NULL, cx, NULL, t296, &t303);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb31;
                                        }
gm_lb32:;
                                        {
                                            uint8_t t305 = GM_LD(uint8_t, ((((uint8_t *)t283) + 24) + 0));
                                            uint8_t t306 = (uint8_t)(t305 == ((uint8_t)0ULL));
                                            if (!t306) {
                                                goto gm_lb33;
                                            }
                                            memmove(((uint8_t *)&F.l38), ((((uint8_t *)t283) + 24) + 8), 48);
                                            {
                                                {
                                                    uint8_t t307 = (uint8_t)(((((uint8_t *)&F.l38) + 40))[4] != 0);
                                                    if (!t307) {
                                                        goto gm_lb35;
                                                    }
                                                    gm_t88rcucg1b7uk t308 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l38) + 40));
                                                    gm_l39 = t308;
                                                    void * t309 = gm_l0;
                                                    void * t310 = gm_l1;
                                                    gm_t88rcucg1b7uk t311 = gm_l39;
                                                    gm_b16_8 t312 = gm_f_less_fn_64um0ab((void *)NULL, cx, NULL, t309, t310, t311);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l40 = t312;
                                                    void * t313 = (void *)((uint8_t *)&F.l6);
                                                    gm_b16_8 t314 = gm_l40;
                                                    gm_tnpifv20irnph t315;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t315 + 0), t314);
                                                    gm_b0_1 t316 = gm_f_write_96p75mj((void *)NULL, cx, NULL, t313, t315);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb34;
                                                }
gm_lb35:;
                                                void * t317 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t318;
                                                GM_ST(void *, (uint8_t *)&t318, (void *)(gm_sug64ltbhov0m));
                                                GM_ST(uintptr_t, (uint8_t *)&t318 + 8, (uintptr_t)(18));
                                                gm_b0_1 t319 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t317, t318);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
gm_lb34:;
                                            goto gm_lb31;
                                        }
gm_lb33:;
                                        {
                                            void * t320 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t321;
                                            GM_ST(void *, (uint8_t *)&t321, (void *)(gm_sug64ltbhov0m));
                                            GM_ST(uintptr_t, (uint8_t *)&t321 + 8, (uintptr_t)(18));
                                            gm_b0_1 t322 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t320, t321);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb31;
                                        }
gm_lb36:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 259, 27);
                                    }
gm_lb31:;
                                    goto gm_lb11;
                                }
gm_lb30:;
                            }
                            {
                                {
                                    void * t323 = (void *)((uint8_t *)&F.l6);
                                    gm_b16_8 t324;
                                    GM_ST(void *, (uint8_t *)&t324, (void *)(gm_sug64ltbhov0m));
                                    GM_ST(uintptr_t, (uint8_t *)&t324 + 8, (uintptr_t)(18));
                                    gm_b0_1 t325 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t323, t324);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb11;
                                }
gm_lb37:;
                                gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 200, 14);
                            }
                        }
gm_lb11:;
                    }
                    {
                        goto gm_lb3;
                    }
                }
gm_lb10:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 191, 5);
            }
        }
gm_lb3:;
    }
    {
        void * t326 = gm_l0;
        gm_b16_8 t327 = gm_l5;
        gm_b16_8 t328;
        GM_ST(void *, (uint8_t *)&t328, (void *)(gm_s929lennfd3g6));
        GM_ST(uintptr_t, (uint8_t *)&t328 + 8, (uintptr_t)(4));
        gm_b16_8 t329 = gm_l4;
        gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&t330));
        gm_b0_1 t332 = gm_f_define_helper_c1utd1n((void *)NULL, cx, NULL, t326, t327, t328, t329, t331);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t333 = gm_l5;
        F.ret = t333;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_less_fn_64um0ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_less_fn_64um0ab F;
    void * gm_l0; /* h */
    void * gm_l1; /* ty */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* n */
    gm_b16_8 gm_l4; /* params */
    gm_b16_8 gm_l5; /* name */
    uint64_t gm_l7; /* p */
    gm_b16_8 gm_l8; /* ap */
    gm_b16_8 gm_l9; /* bp */
    gm_b16_8 gm_l10; /* c */
    gm_b16_8 gm_l11; /* c */
    gm_b16_8 gm_l12; /* elems */
    gm_b16_8 gm_l13; /* offs */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    gm_t88rcucg1b7uk gm_l17; /* et */
    gm_b16_8 gm_l18; /* fe */
    gm_b16_8 gm_l19; /* fl */
    gm_b16_8 gm_l20; /* os */
    gm_b16_8 gm_l21; /* aa */
    gm_b16_8 gm_l22; /* bb */
    gm_t88rcucg1b7uk gm_l23; /* elem */
    gm_tf5srh4mp4b3i gm_l24; /* array_len */
    uint64_t gm_l25; /* len */
    gm_t88rcucg1b7uk gm_l26; /* el */
    gm_t88rcucg1b7uk gm_l27; /* el */
    uint64_t gm_l28; /* esz */
    uint64_t gm_l29; /* n */
    gm_b16_8 gm_l30; /* fe */
    gm_b16_8 gm_l31; /* fl */
    uint64_t gm_l32; /* n */
    gm_b16_8 gm_l33; /* fe */
    gm_b16_8 gm_l34; /* fl */
    gm_t88rcucg1b7uk gm_l35; /* tag */
    gm_b16_8 gm_l36; /* tc */
    uint64_t gm_l37; /* o */
    gm_t88rcucg1b7uk gm_l39; /* u */
    gm_b16_8 gm_l40; /* f */
    GM_STACK_CHECK(&F, 3646u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l41;
    gm_t5v8n6qrn4rh4 gm_l42;
    gm_tlehlk3mrhb8h gm_l43;
    gm_tlcm4lvu3g1a8 gm_l44;
    gm_tlehlk3mrhb8h gm_l45;
    gm_b16_8 gm_l46;
    {
        {
            {
                void * t39 = gm_l0;
                void * t40 = (void *)(((uint8_t *)t39) + 144);
                uint32_t t41 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                gm_f_get_gnmase9((void *)&gm_l41, t40, t41);
                uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l41))[16] != 0);
                if (!t42) {
                    goto gm_lb2;
                }
                gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                gm_l3 = t43;
                gm_b16_8 t44 = gm_l3;
                F.ret = t44;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t45 = gm_l1;
        uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)t45) + 1224));
        if (t46) {
            gm_b16_8 t47;
            GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sfpbhobv3f9e4));
            GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(22));
            gm_l4 = t47;
        } else {
            gm_b16_8 t48;
            GM_ST(void *, (uint8_t *)&t48, (void *)(gm_sqg70d5uem21e));
            GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(34));
            gm_l4 = t48;
        }
        void * t49 = gm_l0;
        void * t50 = gm_l1;
        void * t51 = gm_l0;
        void * t52 = (void *)(((uint8_t *)t51) + 144);
        gm_b16_8 t53;
        GM_ST(void *, (uint8_t *)&t53, (void *)(gm_surrjo1qo53mh));
        GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(2));
        gm_t88rcucg1b7uk t54 = gm_l2;
        gm_b16_8 t55;
        GM_ST(void *, (uint8_t *)&t55, (void *)(gm_s929lennfd3g6));
        GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(4));
        gm_b16_8 t56 = gm_l4;
        gm_b16_8 t57 = gm_f_declare_helper_k8mi0a4_sso7d0d((void *)NULL, cx, NULL, t49, t50, t52, t53, t54, t55, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t57;
        gm_trqfvmjtt4sij t58;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t58, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t58;
        void * t59 = gm_l1;
        uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)t59) + 8));
        gm_l7 = t60;
        void * t61 = gm_l1;
        gm_b16_8 t62;
        GM_ST(void *, (uint8_t *)&t62, (void *)(gm_so78814tnt5g5));
        GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(1));
        gm_b16_8 t63 = gm_f_hptr_pggno2s_sso7d0d((void *)NULL, cx, NULL, t61, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t63;
        void * t64 = gm_l1;
        gm_b16_8 t65;
        GM_ST(void *, (uint8_t *)&t65, (void *)(gm_s50pmptf3idds));
        GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(1));
        gm_b16_8 t66 = gm_f_hptr_pggno2s_sso7d0d((void *)NULL, cx, NULL, t64, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t66;
        void * t67 = gm_l1;
        gm_t88rcucg1b7uk t68 = gm_l2;
        gm_f_repr_53quqki_sso7d0d((void *)&gm_l42, (void *)NULL, cx, NULL, t67, t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                {
                    {
                        {
                            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)0ULL));
                            if (!t70) {
                                goto gm_lb6;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                            uint8_t t72 = (uint8_t)(t71 == ((uint8_t)1ULL));
                            if (!t72) {
                                goto gm_lb7;
                            }
                            goto gm_lb5;
                        }
gm_lb7:;
                        {
                            uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                            uint8_t t74 = (uint8_t)(t73 == ((uint8_t)2ULL));
                            if (!t74) {
                                goto gm_lb8;
                            }
                            goto gm_lb5;
                        }
gm_lb8:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t75 = gm_l1;
                    gm_t88rcucg1b7uk t76 = gm_l2;
                    gm_b16_8 t77 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t75, t76);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t77;
                    void * t78 = (void *)((uint8_t *)&F.l6);
                    gm_b16_8 t79 = gm_l10;
                    gm_b16_8 t80 = gm_l8;
                    gm_b16_8 t81 = gm_l10;
                    gm_b16_8 t82 = gm_l9;
                    gm_t0uuhaljsf410 t83;
                    GM_ST(gm_b16_8, ((uint8_t *)&t83 + 0), t79);
                    GM_ST(gm_b16_8, ((uint8_t *)&t83 + 16), t80);
                    GM_ST(gm_b16_8, ((uint8_t *)&t83 + 32), t81);
                    GM_ST(gm_b16_8, ((uint8_t *)&t83 + 48), t82);
                    gm_b0_1 t84 = gm_f_write_lsehbqb_sso7d0d((void *)NULL, cx, NULL, t78, &t83);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)3ULL));
                    if (!t86) {
                        goto gm_lb9;
                    }
                    void * t87 = gm_l1;
                    uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)t87) + 1224));
                    if (t88) {
                        gm_b16_8 t89;
                        GM_ST(void *, (uint8_t *)&t89, (void *)(gm_siblunnp4nahm));
                        GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(9));
                        gm_l11 = t89;
                    } else {
                        gm_b16_8 t90;
                        GM_ST(void *, (uint8_t *)&t90, (void *)(gm_s44ek1gecbajs));
                        GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(6));
                        gm_l11 = t90;
                    }
                    void * t91 = (void *)((uint8_t *)&F.l6);
                    gm_b16_8 t92 = gm_l11;
                    gm_b16_8 t93 = gm_l8;
                    gm_b16_8 t94 = gm_l11;
                    gm_b16_8 t95 = gm_l9;
                    gm_t0uuhaljsf410 t96;
                    GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t92);
                    GM_ST(gm_b16_8, ((uint8_t *)&t96 + 16), t93);
                    GM_ST(gm_b16_8, ((uint8_t *)&t96 + 32), t94);
                    GM_ST(gm_b16_8, ((uint8_t *)&t96 + 48), t95);
                    gm_b0_1 t97 = gm_f_write_lsehbqb_sso7d0d((void *)NULL, cx, NULL, t91, &t96);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb9:;
                {
                    {
                        void * t98 = gm_l1;
                        gm_t88rcucg1b7uk t99 = gm_l2;
                        gm_f_kind_ghvav22((void *)&gm_l43, t98, GM_CONV(gm_csguankko4lmhd, t99));
                        {
                            {
                                {
                                    uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                    uint8_t t101 = (uint8_t)(t100 == ((uint8_t)12ULL));
                                    if (!t101) {
                                        goto gm_lb12;
                                    }
                                    gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l43) + 8));
                                    gm_l12 = t102;
                                    void * t103 = gm_l1;
                                    gm_t88rcucg1b7uk t104 = gm_l2;
                                    gm_b16_8 t105 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t103, t104);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l13 = t105;
                                    gm_b16_8 t106 = gm_l12;
                                    gm_l14 = t106;
                                    gm_l15 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t107 = gm_l15;
                                            uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                            uint8_t t109 = (t107 < t108);
                                            if (!t109) {
                                                goto gm_lb13;
                                            }
                                            {
                                                uint64_t t110 = gm_l15;
                                                void * t111 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                uint64_t t113 = gm_l15;
                                                gm_t88rcucg1b7uk t114 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t111) + (uintptr_t)t113 * 4));
                                                gm_tlcm4lvu3g1a8 t115;
                                                GM_ST(uint32_t, (uint8_t *)&t115 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t115 + 0), t110);
                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t115 + 8), t114);
                                                gm_l44 = t115;
                                                {
                                                    {
                                                        uint64_t t116 = GM_LD(uint64_t, ((uint8_t *)&gm_l44));
                                                        gm_l16 = t116;
                                                        gm_t88rcucg1b7uk t117 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l44) + 8));
                                                        gm_l17 = t117;
                                                        void * t118 = gm_l0;
                                                        void * t119 = gm_l1;
                                                        gm_t88rcucg1b7uk t120 = gm_l17;
                                                        gm_b16_8 t121 = gm_f_eq_fn_5udvcnu_sso7d0d((void *)NULL, cx, NULL, t118, t119, t120);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l18 = t121;
                                                        void * t122 = gm_l0;
                                                        void * t123 = gm_l1;
                                                        gm_t88rcucg1b7uk t124 = gm_l17;
                                                        gm_b16_8 t125 = gm_f_less_fn_64um0ab_sso7d0d((void *)NULL, cx, NULL, t122, t123, t124);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l19 = t125;
                                                        void * t126 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                                        uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                                        uint64_t t128 = gm_l16;
                                                        if ((uintptr_t)t128 >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)t128, t127, gm_srckg9scnip7e8g, 206, 44);
                                                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t126) + (uintptr_t)t128 * 8));
                                                        gm_t4ce0jd3tdro4 t130;
                                                        GM_ST(uint64_t, ((uint8_t *)&t130 + 0), t129);
                                                        gm_b16_8 t131 = gm_f_format_1amnh72_sso7d0d((void *)NULL, cx, NULL, t130);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l20 = t131;
                                                        void * t132 = gm_l1;
                                                        gm_b16_8 t133;
                                                        GM_ST(void *, (uint8_t *)&t133, (void *)(gm_so78814tnt5g5));
                                                        GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(1));
                                                        gm_b16_8 t134 = gm_l20;
                                                        gm_b16_8 t135 = GM_LD(gm_b16_8, ((uint8_t *)&t134));
                                                        gm_b16_8 t136 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t132, t133, t135);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l21 = t136;
                                                        void * t137 = gm_l1;
                                                        gm_b16_8 t138;
                                                        GM_ST(void *, (uint8_t *)&t138, (void *)(gm_s50pmptf3idds));
                                                        GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(1));
                                                        gm_b16_8 t139 = gm_l20;
                                                        gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&t139));
                                                        gm_b16_8 t141 = gm_f_hat_v2ribpn_sso7d0d((void *)NULL, cx, NULL, t137, t138, t140);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l22 = t141;
                                                        void * t142 = (void *)((uint8_t *)&F.l6);
                                                        gm_b16_8 t143 = gm_l18;
                                                        gm_b16_8 t144 = gm_l21;
                                                        gm_b16_8 t145 = gm_l22;
                                                        gm_b16_8 t146 = gm_l19;
                                                        gm_b16_8 t147 = gm_l21;
                                                        gm_b16_8 t148 = gm_l22;
                                                        gm_tif3elqk01bdl t149;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 0), t143);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 16), t144);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 32), t145);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 48), t146);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 64), t147);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t149 + 80), t148);
                                                        gm_b0_1 t150 = gm_f_write_k3rmfu9_sso7d0d((void *)NULL, cx, NULL, t142, &t149);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb16;
                                                    }
gm_lb17:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 203, 17);
                                                }
gm_lb16:;
                                            }
gm_lb15:;
                                            uint64_t t151 = gm_l15;
                                            uint64_t t152 = (uint64_t)((uint64_t)t151 + (uint64_t)((uint64_t)1ULL));
                                            gm_l15 = t152;
                                        }
                                    }
gm_lb13:;
                                    void * t153 = (void *)((uint8_t *)&F.l6);
                                    gm_b16_8 t154;
                                    GM_ST(void *, (uint8_t *)&t154, (void *)(gm_sug64ltbhov0m));
                                    GM_ST(uintptr_t, (uint8_t *)&t154 + 8, (uintptr_t)(18));
                                    gm_b0_1 t155 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t153, t154);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb11;
                                }
gm_lb12:;
                            }
                            {
                                {
                                    {
                                        {
                                            uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                            uint8_t t157 = (uint8_t)(t156 == ((uint8_t)11ULL));
                                            if (!t157) {
                                                goto gm_lb20;
                                            }
                                            goto gm_lb19;
                                        }
gm_lb20:;
                                        {
                                            uint8_t t158 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                            uint8_t t159 = (uint8_t)(t158 == ((uint8_t)10ULL));
                                            if (!t159) {
                                                goto gm_lb21;
                                            }
                                            goto gm_lb19;
                                        }
gm_lb21:;
                                        goto gm_lb18;
                                    }
gm_lb19:;
                                    gm_t88rcucg1b7uk t160 = gm_l2;
                                    gm_l23 = t160;
                                    gm_tf5srh4mp4b3i t161;
                                    memset(&t161, 0, sizeof t161);
                                    gm_l24 = t161;
                                    void * t162 = gm_l1;
                                    gm_t88rcucg1b7uk t163 = gm_l2;
                                    gm_f_kind_ghvav22((void *)&gm_l45, t162, GM_CONV(gm_csguankko4lmhd, t163));
                                    {
                                        {
                                            uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                                            uint8_t t165 = (uint8_t)(t164 == ((uint8_t)11ULL));
                                            if (!t165) {
                                                goto gm_lb23;
                                            }
                                            uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                            gm_l25 = t166;
                                            gm_t88rcucg1b7uk t167 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l45) + 8) + 8));
                                            gm_l26 = t167;
                                            gm_t88rcucg1b7uk t168 = gm_l26;
                                            gm_l23 = t168;
                                            uint64_t t169 = gm_l25;
                                            gm_tf5srh4mp4b3i t170;
                                            GM_ST(uint8_t, (uint8_t *)&t170 + 9, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t170 + 10, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t170 + 12, 0);
                                            GM_ST(uint64_t, ((uint8_t *)&t170), t169);
                                            ((uint8_t *)&t170)[8] = 1;
                                            gm_l24 = t170;
                                            goto gm_lb22;
                                        }
gm_lb23:;
                                        {
                                            uint8_t t171 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                                            uint8_t t172 = (uint8_t)(t171 == ((uint8_t)10ULL));
                                            if (!t172) {
                                                goto gm_lb24;
                                            }
                                            gm_t88rcucg1b7uk t173 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l45) + 8) + 4));
                                            gm_l27 = t173;
                                            gm_t88rcucg1b7uk t174 = gm_l27;
                                            gm_l23 = t174;
                                            goto gm_lb22;
                                        }
gm_lb24:;
                                        {
                                            gm_trap("reached `@unreachable()`", gm_srckg9scnip7e8g, 222, 26);
                                        }
gm_lb25:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 216, 17);
                                    }
gm_lb22:;
                                    void * t175 = gm_l1;
                                    gm_t88rcucg1b7uk t176 = gm_l23;
                                    uint64_t t177 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t175, t176);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l28 = t177;
                                    void * t178 = gm_l1;
                                    uint8_t t179 = GM_LD(uint8_t, (((uint8_t *)t178) + 1224));
                                    if (t179) {
                                        {
                                            {
                                                uint8_t t180 = (uint8_t)((((uint8_t *)&gm_l24))[8] != 0);
                                                if (!t180) {
                                                    goto gm_lb27;
                                                }
                                                uint64_t t181 = GM_LD(uint64_t, ((uint8_t *)&gm_l24));
                                                gm_l29 = t181;
                                                void * t182 = (void *)((uint8_t *)&F.l6);
                                                uint64_t t183 = gm_l29;
                                                uint64_t t184 = gm_l29;
                                                gm_t2lqu8jsj511d t185;
                                                GM_ST(uint64_t, ((uint8_t *)&t185 + 0), t183);
                                                GM_ST(uint64_t, ((uint8_t *)&t185 + 8), t184);
                                                gm_b0_1 t186 = gm_f_write_3dt57mn_sso7d0d((void *)NULL, cx, NULL, t182, t185);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb26;
                                            }
gm_lb27:;
                                            void * t187 = (void *)((uint8_t *)&F.l6);
                                            uint64_t t188 = gm_l7;
                                            uint64_t t189 = gm_l7;
                                            gm_t2lqu8jsj511d t190;
                                            GM_ST(uint64_t, ((uint8_t *)&t190 + 0), t188);
                                            GM_ST(uint64_t, ((uint8_t *)&t190 + 8), t189);
                                            gm_b0_1 t191 = gm_f_write_nicu7f6_sso7d0d((void *)NULL, cx, NULL, t187, t190);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t192 = (void *)((uint8_t *)&F.l6);
                                            uint64_t t193 = gm_l28;
                                            gm_t4ce0jd3tdro4 t194;
                                            GM_ST(uint64_t, ((uint8_t *)&t194 + 0), t193);
                                            gm_b0_1 t195 = gm_f_write_6mf68dr_sso7d0d((void *)NULL, cx, NULL, t192, t194);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t196 = (void *)((uint8_t *)&F.l6);
                                            uint64_t t197 = gm_l28;
                                            gm_t4ce0jd3tdro4 t198;
                                            GM_ST(uint64_t, ((uint8_t *)&t198 + 0), t197);
                                            gm_b0_1 t199 = gm_f_write_kr2ul8v_sso7d0d((void *)NULL, cx, NULL, t196, t198);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
gm_lb26:;
                                        {
                                            void * t200 = gm_l1;
                                            gm_t88rcucg1b7uk t201 = gm_l23;
                                            gm_t5v8n6qrn4rh4 t202;
                                            gm_f_repr_53quqki_sso7d0d((void *)&t202, (void *)NULL, cx, NULL, t200, t201);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tuglhjjmj2g58 t203;
                                            GM_ST(uint8_t, (uint8_t *)&t203 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t203 + 2, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t203 + 0), ((uint8_t)0));
                                            GM_ST(uint32_t, ((uint8_t *)&t203 + 4), ((uint32_t)8ULL));
                                            GM_ST(uint64_t, ((uint8_t *)&t203 + 8), ((uint64_t)1ULL));
                                            uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&t202) + 0));
                                            uint8_t t205 = (uint8_t)(t204 == ((uint8_t)0ULL));
                                            if (t205) {
                                                gm_tuglhjjmj2g58 t206 = GM_LD(gm_tuglhjjmj2g58, (((uint8_t *)&t202) + 8));
                                                t205 = (uint8_t)gm_eqvs1pd373b1(((uint8_t *)&t206), ((uint8_t *)&t203));
                                            }
                                            uint8_t t207 = (uint8_t)(t205);
                                            gm_t5v8n6qrn4rh4 t208;
                                            GM_ST(uint8_t, (uint8_t *)&t208 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t208 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t208 + 4, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t208 + 0), ((uint8_t)0ULL));
                                            GM_ST(gm_tuglhjjmj2g58, ((uint8_t *)&t208 + 8), t203);
                                            if (t207) {
                                                void * t209 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t210;
                                                GM_ST(void *, (uint8_t *)&t210, (void *)(gm_sgp994oe5b2ne));
                                                GM_ST(uintptr_t, (uint8_t *)&t210 + 8, (uintptr_t)(122));
                                                gm_b0_1 t211 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t209, t210);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            } else {
                                                void * t212 = gm_l0;
                                                void * t213 = gm_l1;
                                                gm_t88rcucg1b7uk t214 = gm_l23;
                                                gm_b16_8 t215 = gm_f_eq_fn_5udvcnu_sso7d0d((void *)NULL, cx, NULL, t212, t213, t214);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l30 = t215;
                                                void * t216 = gm_l0;
                                                void * t217 = gm_l1;
                                                gm_t88rcucg1b7uk t218 = gm_l23;
                                                gm_b16_8 t219 = gm_f_less_fn_64um0ab_sso7d0d((void *)NULL, cx, NULL, t216, t217, t218);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l31 = t219;
                                                void * t220 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t221 = gm_l30;
                                                uint64_t t222 = gm_l28;
                                                uint64_t t223 = gm_l28;
                                                gm_b16_8 t224 = gm_l31;
                                                uint64_t t225 = gm_l28;
                                                uint64_t t226 = gm_l28;
                                                gm_tr4ummvbupakb t227;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t227 + 0), t221);
                                                GM_ST(uint64_t, ((uint8_t *)&t227 + 16), t222);
                                                GM_ST(uint64_t, ((uint8_t *)&t227 + 24), t223);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t227 + 32), t224);
                                                GM_ST(uint64_t, ((uint8_t *)&t227 + 48), t225);
                                                GM_ST(uint64_t, ((uint8_t *)&t227 + 56), t226);
                                                gm_b0_1 t228 = gm_f_write_qemkfgh_sso7d0d((void *)NULL, cx, NULL, t220, &t227);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t229 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t230;
                                                GM_ST(void *, (uint8_t *)&t230, (void *)(gm_sge6a56sqn6kj));
                                                GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(20));
                                                gm_b0_1 t231 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t229, t230);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                        }
                                    } else {
                                        {
                                            {
                                                uint8_t t232 = (uint8_t)((((uint8_t *)&gm_l24))[8] != 0);
                                                if (!t232) {
                                                    goto gm_lb29;
                                                }
                                                uint64_t t233 = GM_LD(uint64_t, ((uint8_t *)&gm_l24));
                                                gm_l32 = t233;
                                                void * t234 = (void *)((uint8_t *)&F.l6);
                                                uint64_t t235 = gm_l32;
                                                uint64_t t236 = gm_l32;
                                                gm_t2lqu8jsj511d t237;
                                                GM_ST(uint64_t, ((uint8_t *)&t237 + 0), t235);
                                                GM_ST(uint64_t, ((uint8_t *)&t237 + 8), t236);
                                                gm_b0_1 t238 = gm_f_write_8tfqc0p_sso7d0d((void *)NULL, cx, NULL, t234, t237);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb28;
                                            }
gm_lb29:;
                                            void * t239 = (void *)((uint8_t *)&F.l6);
                                            uint64_t t240 = gm_l7;
                                            uint64_t t241 = gm_l7;
                                            gm_t2lqu8jsj511d t242;
                                            GM_ST(uint64_t, ((uint8_t *)&t242 + 0), t240);
                                            GM_ST(uint64_t, ((uint8_t *)&t242 + 8), t241);
                                            gm_b0_1 t243 = gm_f_write_k88klp2_sso7d0d((void *)NULL, cx, NULL, t239, t242);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t244 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t245;
                                            GM_ST(void *, (uint8_t *)&t245, (void *)(gm_sor8flejv9lfq));
                                            GM_ST(uintptr_t, (uint8_t *)&t245 + 8, (uintptr_t)(66));
                                            gm_b0_1 t246 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t244, t245);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
gm_lb28:;
                                        {
                                            void * t247 = gm_l1;
                                            gm_t88rcucg1b7uk t248 = gm_l23;
                                            gm_t5v8n6qrn4rh4 t249;
                                            gm_f_repr_53quqki_sso7d0d((void *)&t249, (void *)NULL, cx, NULL, t247, t248);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tuglhjjmj2g58 t250;
                                            GM_ST(uint8_t, (uint8_t *)&t250 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t250 + 2, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t250 + 0), ((uint8_t)0));
                                            GM_ST(uint32_t, ((uint8_t *)&t250 + 4), ((uint32_t)8ULL));
                                            GM_ST(uint64_t, ((uint8_t *)&t250 + 8), ((uint64_t)1ULL));
                                            uint8_t t251 = GM_LD(uint8_t, (((uint8_t *)&t249) + 0));
                                            uint8_t t252 = (uint8_t)(t251 == ((uint8_t)0ULL));
                                            if (t252) {
                                                gm_tuglhjjmj2g58 t253 = GM_LD(gm_tuglhjjmj2g58, (((uint8_t *)&t249) + 8));
                                                t252 = (uint8_t)gm_eqvs1pd373b1(((uint8_t *)&t253), ((uint8_t *)&t250));
                                            }
                                            uint8_t t254 = (uint8_t)(t252);
                                            gm_t5v8n6qrn4rh4 t255;
                                            GM_ST(uint8_t, (uint8_t *)&t255 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t255 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t255 + 4, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t255 + 0), ((uint8_t)0ULL));
                                            GM_ST(gm_tuglhjjmj2g58, ((uint8_t *)&t255 + 8), t250);
                                            if (t254) {
                                                void * t256 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t257;
                                                GM_ST(void *, (uint8_t *)&t257, (void *)(gm_sup5ecv5jiqbn));
                                                GM_ST(uintptr_t, (uint8_t *)&t257 + 8, (uintptr_t)(118));
                                                gm_b0_1 t258 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t256, t257);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            } else {
                                                void * t259 = gm_l0;
                                                void * t260 = gm_l1;
                                                gm_t88rcucg1b7uk t261 = gm_l23;
                                                gm_b16_8 t262 = gm_f_eq_fn_5udvcnu_sso7d0d((void *)NULL, cx, NULL, t259, t260, t261);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l33 = t262;
                                                void * t263 = gm_l0;
                                                void * t264 = gm_l1;
                                                gm_t88rcucg1b7uk t265 = gm_l23;
                                                gm_b16_8 t266 = gm_f_less_fn_64um0ab_sso7d0d((void *)NULL, cx, NULL, t263, t264, t265);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l34 = t266;
                                                void * t267 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t268 = gm_l33;
                                                uint64_t t269 = gm_l28;
                                                uint64_t t270 = gm_l28;
                                                gm_b16_8 t271 = gm_l34;
                                                uint64_t t272 = gm_l28;
                                                uint64_t t273 = gm_l28;
                                                gm_tr4ummvbupakb t274;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t274 + 0), t268);
                                                GM_ST(uint64_t, ((uint8_t *)&t274 + 16), t269);
                                                GM_ST(uint64_t, ((uint8_t *)&t274 + 24), t270);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t274 + 32), t271);
                                                GM_ST(uint64_t, ((uint8_t *)&t274 + 48), t272);
                                                GM_ST(uint64_t, ((uint8_t *)&t274 + 56), t273);
                                                gm_b0_1 t275 = gm_f_write_aakaioo_sso7d0d((void *)NULL, cx, NULL, t267, &t274);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t276 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t277;
                                                GM_ST(void *, (uint8_t *)&t277, (void *)(gm_sge6a56sqn6kj));
                                                GM_ST(uintptr_t, (uint8_t *)&t277 + 8, (uintptr_t)(20));
                                                gm_b0_1 t278 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t276, t277);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                        }
                                    }
                                    goto gm_lb11;
                                }
gm_lb18:;
                            }
                            {
                                {
                                    uint8_t t279 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                    uint8_t t280 = (uint8_t)(t279 == ((uint8_t)17ULL));
                                    if (!t280) {
                                        goto gm_lb30;
                                    }
                                    void * t281 = gm_l1;
                                    gm_t88rcucg1b7uk t282 = gm_l2;
                                    void * t283 = gm_f_adt_of_gej99vn(t281, GM_CONV(gm_csguankko4lmhd, t282));
                                    {
                                        {
                                            uint8_t t284 = GM_LD(uint8_t, ((((uint8_t *)t283) + 24) + 0));
                                            uint8_t t285 = (uint8_t)(t284 == ((uint8_t)1ULL));
                                            if (!t285) {
                                                goto gm_lb32;
                                            }
                                            gm_t88rcucg1b7uk t286 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t283) + 24) + 8));
                                            gm_l35 = t286;
                                            void * t287 = gm_l1;
                                            gm_t88rcucg1b7uk t288 = gm_l35;
                                            gm_b16_8 t289 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t287, t288);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l36 = t289;
                                            void * t290 = gm_l1;
                                            gm_t88rcucg1b7uk t291 = gm_l2;
                                            gm_b16_8 t292 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t290, t291);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l46 = t292;
                                            void * t293 = GM_LD(void *, ((uint8_t *)&gm_l46));
                                            uint64_t t294 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t294)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t294, gm_srckg9scnip7e8g, 262, 26);
                                            uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)t293) + (uintptr_t)((uint64_t)0ULL) * 8));
                                            gm_l37 = t295;
                                            void * t296 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t297 = gm_l36;
                                            gm_b16_8 t298 = gm_l8;
                                            uint64_t t299 = gm_l37;
                                            gm_b16_8 t300 = gm_l36;
                                            gm_b16_8 t301 = gm_l9;
                                            uint64_t t302 = gm_l37;
                                            gm_tb25k8sv3k7o0 t303;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t303 + 0), t297);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t303 + 16), t298);
                                            GM_ST(uint64_t, ((uint8_t *)&t303 + 32), t299);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t303 + 40), t300);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t303 + 56), t301);
                                            GM_ST(uint64_t, ((uint8_t *)&t303 + 72), t302);
                                            gm_b0_1 t304 = gm_f_write_1nu8a92_sso7d0d((void *)NULL, cx, NULL, t296, &t303);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb31;
                                        }
gm_lb32:;
                                        {
                                            uint8_t t305 = GM_LD(uint8_t, ((((uint8_t *)t283) + 24) + 0));
                                            uint8_t t306 = (uint8_t)(t305 == ((uint8_t)0ULL));
                                            if (!t306) {
                                                goto gm_lb33;
                                            }
                                            memmove(((uint8_t *)&F.l38), ((((uint8_t *)t283) + 24) + 8), 48);
                                            {
                                                {
                                                    uint8_t t307 = (uint8_t)(((((uint8_t *)&F.l38) + 40))[4] != 0);
                                                    if (!t307) {
                                                        goto gm_lb35;
                                                    }
                                                    gm_t88rcucg1b7uk t308 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l38) + 40));
                                                    gm_l39 = t308;
                                                    void * t309 = gm_l0;
                                                    void * t310 = gm_l1;
                                                    gm_t88rcucg1b7uk t311 = gm_l39;
                                                    gm_b16_8 t312 = gm_f_less_fn_64um0ab_sso7d0d((void *)NULL, cx, NULL, t309, t310, t311);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l40 = t312;
                                                    void * t313 = (void *)((uint8_t *)&F.l6);
                                                    gm_b16_8 t314 = gm_l40;
                                                    gm_tnpifv20irnph t315;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t315 + 0), t314);
                                                    gm_b0_1 t316 = gm_f_write_96p75mj_sso7d0d((void *)NULL, cx, NULL, t313, t315);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb34;
                                                }
gm_lb35:;
                                                void * t317 = (void *)((uint8_t *)&F.l6);
                                                gm_b16_8 t318;
                                                GM_ST(void *, (uint8_t *)&t318, (void *)(gm_sug64ltbhov0m));
                                                GM_ST(uintptr_t, (uint8_t *)&t318 + 8, (uintptr_t)(18));
                                                gm_b0_1 t319 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t317, t318);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
gm_lb34:;
                                            goto gm_lb31;
                                        }
gm_lb33:;
                                        {
                                            void * t320 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t321;
                                            GM_ST(void *, (uint8_t *)&t321, (void *)(gm_sug64ltbhov0m));
                                            GM_ST(uintptr_t, (uint8_t *)&t321 + 8, (uintptr_t)(18));
                                            gm_b0_1 t322 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t320, t321);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb31;
                                        }
gm_lb36:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 259, 27);
                                    }
gm_lb31:;
                                    goto gm_lb11;
                                }
gm_lb30:;
                            }
                            {
                                {
                                    void * t323 = (void *)((uint8_t *)&F.l6);
                                    gm_b16_8 t324;
                                    GM_ST(void *, (uint8_t *)&t324, (void *)(gm_sug64ltbhov0m));
                                    GM_ST(uintptr_t, (uint8_t *)&t324 + 8, (uintptr_t)(18));
                                    gm_b0_1 t325 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t323, t324);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb11;
                                }
gm_lb37:;
                                gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 200, 14);
                            }
                        }
gm_lb11:;
                    }
                    {
                        goto gm_lb3;
                    }
                }
gm_lb10:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srckg9scnip7e8g, 191, 5);
            }
        }
gm_lb3:;
    }
    {
        void * t326 = gm_l0;
        gm_b16_8 t327 = gm_l5;
        gm_b16_8 t328;
        GM_ST(void *, (uint8_t *)&t328, (void *)(gm_s929lennfd3g6));
        GM_ST(uintptr_t, (uint8_t *)&t328 + 8, (uintptr_t)(4));
        gm_b16_8 t329 = gm_l4;
        gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&t330));
        gm_b0_1 t332 = gm_f_define_helper_c1utd1n_sso7d0d((void *)NULL, cx, NULL, t326, t327, t328, t329, t331);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t333 = gm_l5;
        F.ret = t333;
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
inline __attribute__((aligned(4))) void gm_f_new_helpers_4q783cn(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_helpers_4q783cn F;
    GM_STACK_CHECK(&F, 336u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_uvfu1k1((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t3;
    gm_f_list_uvfu1k1((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t4;
    gm_f_hash_map_tl7apid((void *)&t4, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t5;
    gm_f_hash_map_tl7apid((void *)&t5, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t6;
    gm_f_hash_map_tl7apid((void *)&t6, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tfelsjno68fuc t7;
    gm_f_new_namer_5q88o9g((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t05a3p88ke8rv *)gm_out) + 0), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t05a3p88ke8rv *)gm_out) + 40), t3);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_t05a3p88ke8rv *)gm_out) + 80), t4);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_t05a3p88ke8rv *)gm_out) + 144), t5);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_t05a3p88ke8rv *)gm_out) + 208), t6);
    GM_ST(gm_tfelsjno68fuc, ((uint8_t *)&(*(gm_t05a3p88ke8rv *)gm_out) + 272), t7);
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
inline __attribute__((aligned(4))) void gm_f_new_helpers_4q783cn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_helpers_4q783cn F;
    GM_STACK_CHECK(&F, 336u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t3;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t4;
    gm_f_hash_map_tl7apid_sso7d0d((void *)&t4, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t5;
    gm_f_hash_map_tl7apid_sso7d0d((void *)&t5, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t6;
    gm_f_hash_map_tl7apid_sso7d0d((void *)&t6, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tfelsjno68fuc t7;
    gm_f_new_namer_5q88o9g_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t05a3p88ke8rv *)gm_out) + 0), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t05a3p88ke8rv *)gm_out) + 40), t3);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_t05a3p88ke8rv *)gm_out) + 80), t4);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_t05a3p88ke8rv *)gm_out) + 144), t5);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_t05a3p88ke8rv *)gm_out) + 208), t6);
    GM_ST(gm_tfelsjno68fuc, ((uint8_t *)&(*(gm_t05a3p88ke8rv *)gm_out) + 272), t7);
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
