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
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; uint8_t f4; uint8_t f5; } gm_t4q2b5ibsrdik;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { int64_t a[4]; } gm_t767tucha9lsh;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { int64_t f0; } gm_tm98ap4112hee;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; int32_t v1; } f1; } gm_tsoiri44d0i6q;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; } gm_t0am46iohlpol;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_tm98ap4112hee f0; gm_b16_8 f1; } gm_t3olsle24rveu;
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
_Static_assert(sizeof(gm_t4q2b5ibsrdik) == 6 && _Alignof(gm_t4q2b5ibsrdik) == 1 && offsetof(gm_t4q2b5ibsrdik, f0) == 0 && offsetof(gm_t4q2b5ibsrdik, f1) == 1 && offsetof(gm_t4q2b5ibsrdik, f2) == 2 && offsetof(gm_t4q2b5ibsrdik, f3) == 3 && offsetof(gm_t4q2b5ibsrdik, f4) == 4 && offsetof(gm_t4q2b5ibsrdik, f5) == 5, "layout of `OpenOptions`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; gm_t9qkh0rsooc8d f5; gm_t9qkh0rsooc8d f6; gm_t9qkh0rsooc8d f7; gm_t9qkh0rsooc8d f8; gm_t9qkh0rsooc8d f9; gm_t9qkh0rsooc8d f10; gm_t9qkh0rsooc8d f11; gm_t9qkh0rsooc8d f12; gm_t9qkh0rsooc8d f13; } gm_t4qfn59m757do;
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; int64_t f2; uint32_t f3; uint8_t pe[4]; } gm_t5j14m8ru132p;
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_t617vr72bd7b3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_tm98ap4112hee v1; } f1; } gm_t62ebbi2i5rkd;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(u64, u64, u64, u64)`");
typedef struct { gm_t4ce0jd3tdro4 f0; uint8_t f1; uint8_t pe[7]; } gm_t6ie8iajlnpt1;
typedef struct { gm_tcc1rq4n1avb2 f0; uint8_t f1; uint8_t pe[3]; } gm_t736djc66po0l;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
_Static_assert(sizeof(gm_t767tucha9lsh) == 32 && _Alignof(gm_t767tucha9lsh) == 8 && offsetof(gm_t767tucha9lsh, a) == 0, "layout of `[4]i64`");
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { int64_t f0; gm_tm98ap4112hee f1; } gm_t8dsi3b7koq02;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; uint64_t f1; } gm_te0mgnjdphs16;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_ttovhfee8mf28 f0; uint8_t f1; uint8_t pe[3]; } gm_tg5lql6itufk7;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; uint64_t v1; } f1; } gm_thf5kr0is9u9i;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; gm_tsoiri44d0i6q v1; } f1; } gm_tlmjd3nndlf3r;
_Static_assert(sizeof(gm_tm98ap4112hee) == 8 && _Alignof(gm_tm98ap4112hee) == 8 && offsetof(gm_tm98ap4112hee, f0) == 0, "layout of `File`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_tm98ap4112hee f0; uint8_t f1; uint8_t pe[7]; } gm_tppo2hmut88dq;
typedef struct { gm_tsoiri44d0i6q f0; uint8_t f1; uint8_t pe[3]; } gm_tqnlpelep1582;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_tsoiri44d0i6q) == 8 && _Alignof(gm_tsoiri44d0i6q) == 4 && offsetof(gm_tsoiri44d0i6q, f0) == 0 && offsetof(gm_tsoiri44d0i6q, f1) == 4, "layout of `ExitStatus`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; } f1; } gm_ttln0d0hd70en;
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(u8, u32)`");
typedef struct { gm_b16_8 f0; uint16_t f1; uint8_t pe[6]; } gm_tvaas22dl64e0;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; uint16_t v1; } f1; } gm_tvcqs9u9iqpct;
_Static_assert(sizeof(gm_t0am46iohlpol) == 2 && _Alignof(gm_t0am46iohlpol) == 1 && offsetof(gm_t0am46iohlpol, f0) == 0 && offsetof(gm_t0am46iohlpol, f1) == 1, "layout of `(Command, Command)`");
typedef struct { gm_t617vr72bd7b3 f0; uint8_t f1; uint8_t pe[7]; } gm_t11t9d8s5diq9;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; uint8_t p3[5]; gm_th2lqbo77pvsc f3; gm_b16_8 f4; uint8_t f5; uint8_t f6; uint8_t p7[6]; gm_th2lqbo77pvsc f7; } gm_t32dckm4jfarl;
_Static_assert(sizeof(gm_t3olsle24rveu) == 24 && _Alignof(gm_t3olsle24rveu) == 8 && offsetof(gm_t3olsle24rveu, f0) == 0 && offsetof(gm_t3olsle24rveu, f1) == 8, "layout of `(child: Child, data: string)`");
_Static_assert(sizeof(gm_t4qfn59m757do) == 14 && _Alignof(gm_t4qfn59m757do) == 1 && offsetof(gm_t4qfn59m757do, f0) == 0 && offsetof(gm_t4qfn59m757do, f1) == 1 && offsetof(gm_t4qfn59m757do, f2) == 2 && offsetof(gm_t4qfn59m757do, f3) == 3 && offsetof(gm_t4qfn59m757do, f4) == 4 && offsetof(gm_t4qfn59m757do, f5) == 5 && offsetof(gm_t4qfn59m757do, f6) == 6 && offsetof(gm_t4qfn59m757do, f7) == 7 && offsetof(gm_t4qfn59m757do, f8) == 8 && offsetof(gm_t4qfn59m757do, f9) == 9 && offsetof(gm_t4qfn59m757do, f10) == 10 && offsetof(gm_t4qfn59m757do, f11) == 11 && offsetof(gm_t4qfn59m757do, f12) == 12 && offsetof(gm_t4qfn59m757do, f13) == 13, "layout of `(SysOp, SysOp, SysOp, SysOp, SysOp, SysOp, SysOp, SysOp, SysOp, SysOp, SysOp, SysOp, SysOp, SysOp)`");
_Static_assert(sizeof(gm_t5j14m8ru132p) == 32 && _Alignof(gm_t5j14m8ru132p) == 8 && offsetof(gm_t5j14m8ru132p, f0) == 0 && offsetof(gm_t5j14m8ru132p, f1) == 8 && offsetof(gm_t5j14m8ru132p, f2) == 16 && offsetof(gm_t5j14m8ru132p, f3) == 24, "layout of `FileInfo`");
_Static_assert(sizeof(gm_t617vr72bd7b3) == 16 && _Alignof(gm_t617vr72bd7b3) == 8 && offsetof(gm_t617vr72bd7b3, f0) == 0 && offsetof(gm_t617vr72bd7b3, f1) == 8, "layout of `DirEntry`");
_Static_assert(sizeof(gm_t62ebbi2i5rkd) == 16 && _Alignof(gm_t62ebbi2i5rkd) == 8 && offsetof(gm_t62ebbi2i5rkd, f0) == 0 && offsetof(gm_t62ebbi2i5rkd, f1) == 8, "layout of `IoError!File`");
_Static_assert(sizeof(gm_t6ie8iajlnpt1) == 16 && _Alignof(gm_t6ie8iajlnpt1) == 8 && offsetof(gm_t6ie8iajlnpt1, f0) == 0 && offsetof(gm_t6ie8iajlnpt1, f1) == 8, "layout of `?Duration`");
_Static_assert(sizeof(gm_t736djc66po0l) == 12 && _Alignof(gm_t736djc66po0l) == 4 && offsetof(gm_t736djc66po0l, f0) == 0 && offsetof(gm_t736djc66po0l, f1) == 8, "layout of `?TermSize`");
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
typedef struct { gm_thf5kr0is9u9i f0; gm_tppo2hmut88dq f1; int64_t f2; } gm_t7eae7gj5k2n2;
_Static_assert(sizeof(gm_t8dsi3b7koq02) == 16 && _Alignof(gm_t8dsi3b7koq02) == 8 && offsetof(gm_t8dsi3b7koq02, f0) == 0 && offsetof(gm_t8dsi3b7koq02, f1) == 8, "layout of `Slot(i64, Child)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; gm_trqfvmjtt4sij v1; } f1; } gm_t9922qjstblh1;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; int64_t v1; } f1; } gm_tarq9lp8tdk6f;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; } f1; } gm_tcfa6l7reoosn;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; gm_b16_8 v1; } f1; } gm_td0ept12e7q8b;
_Static_assert(sizeof(gm_te0mgnjdphs16) == 16 && _Alignof(gm_te0mgnjdphs16) == 8 && offsetof(gm_te0mgnjdphs16, f0) == 0 && offsetof(gm_te0mgnjdphs16, f1) == 8, "layout of `Chunk`");
_Static_assert(sizeof(gm_tg5lql6itufk7) == 12 && _Alignof(gm_tg5lql6itufk7) == 4 && offsetof(gm_tg5lql6itufk7, f0) == 0 && offsetof(gm_tg5lql6itufk7, f1) == 8, "layout of `?(signed: bool, bits: u32)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_te0mgnjdphs16 f0; uint8_t f1; uint8_t pe[7]; } gm_thdrvp9q0u7b5;
_Static_assert(sizeof(gm_thf5kr0is9u9i) == 16 && _Alignof(gm_thf5kr0is9u9i) == 8 && offsetof(gm_thf5kr0is9u9i, f0) == 0 && offsetof(gm_thf5kr0is9u9i, f1) == 8, "layout of `IoError!usize`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_t5j14m8ru132p v1; } f1; } gm_tih6h4avv5nrb;
_Static_assert(sizeof(gm_tlmjd3nndlf3r) == 12 && _Alignof(gm_tlmjd3nndlf3r) == 4 && offsetof(gm_tlmjd3nndlf3r, f0) == 0 && offsetof(gm_tlmjd3nndlf3r, f1) == 4, "layout of `IoError!ExitStatus`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t3olsle24rveu v1; gm_tvaas22dl64e0 v2; gm_tm98ap4112hee v3; gm_t3olsle24rveu v4; gm_t3olsle24rveu v5; gm_t3olsle24rveu v6; gm_t3olsle24rveu v7; gm_tm98ap4112hee v8; } f1; } gm_tnp3hpcm9uhoi;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; gm_t62ebbi2i5rkd v1; } f1; } gm_toqti1ubjnfd1;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2lqu8jsj511d v0; gm_t617vr72bd7b3 v1; gm_t66j1im9ip128 v2; gm_t2lqu8jsj511d v3; uint64_t v4; gm_t617vr72bd7b3 v5; } f1; } gm_tpekhfs32op0f;
_Static_assert(sizeof(gm_tppo2hmut88dq) == 16 && _Alignof(gm_tppo2hmut88dq) == 8 && offsetof(gm_tppo2hmut88dq, f0) == 0 && offsetof(gm_tppo2hmut88dq, f1) == 8, "layout of `?Child`");
typedef struct { gm_ti1pf1a08scv7 f0; gm_ti1pf1a08scv7 f1; gm_ti1pf1a08scv7 f2; gm_ti1pf1a08scv7 f3; gm_ti1pf1a08scv7 f4; int64_t f5; gm_tf5srh4mp4b3i f6; } gm_tq0r6v44mpe5c;
_Static_assert(sizeof(gm_tqnlpelep1582) == 12 && _Alignof(gm_tqnlpelep1582) == 4 && offsetof(gm_tqnlpelep1582, f0) == 0 && offsetof(gm_tqnlpelep1582, f1) == 8, "layout of `?ExitStatus`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; gm_tqnlpelep1582 v1; } f1; } gm_tr6norheal11n;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ttln0d0hd70en) == 12 && _Alignof(gm_ttln0d0hd70en) == 4 && offsetof(gm_ttln0d0hd70en, f0) == 0 && offsetof(gm_ttln0d0hd70en, f1) == 4, "layout of `IoError!()`");
_Static_assert(sizeof(gm_tvaas22dl64e0) == 24 && _Alignof(gm_tvaas22dl64e0) == 8 && offsetof(gm_tvaas22dl64e0, f0) == 0 && offsetof(gm_tvaas22dl64e0, f1) == 16, "layout of `(string, u16)`");
_Static_assert(sizeof(gm_tvcqs9u9iqpct) == 12 && _Alignof(gm_tvcqs9u9iqpct) == 4 && offsetof(gm_tvcqs9u9iqpct, f0) == 0 && offsetof(gm_tvcqs9u9iqpct, f1) == 4, "layout of `IoError!u16`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; gm_t7eae7gj5k2n2 v1; } f1; } gm_t0jbubompi7qd;
_Static_assert(sizeof(gm_t11t9d8s5diq9) == 24 && _Alignof(gm_t11t9d8s5diq9) == 8 && offsetof(gm_t11t9d8s5diq9, f0) == 0 && offsetof(gm_t11t9d8s5diq9, f1) == 16, "layout of `?DirEntry`");
_Static_assert(sizeof(gm_t32dckm4jfarl) == 80 && _Alignof(gm_t32dckm4jfarl) == 8 && offsetof(gm_t32dckm4jfarl, f0) == 0 && offsetof(gm_t32dckm4jfarl, f1) == 1 && offsetof(gm_t32dckm4jfarl, f2) == 2 && offsetof(gm_t32dckm4jfarl, f3) == 8 && offsetof(gm_t32dckm4jfarl, f4) == 32 && offsetof(gm_t32dckm4jfarl, f5) == 48 && offsetof(gm_t32dckm4jfarl, f6) == 49 && offsetof(gm_t32dckm4jfarl, f7) == 56, "layout of `SpawnOptions`");
_Static_assert(sizeof(gm_t7eae7gj5k2n2) == 40 && _Alignof(gm_t7eae7gj5k2n2) == 8 && offsetof(gm_t7eae7gj5k2n2, f0) == 0 && offsetof(gm_t7eae7gj5k2n2, f1) == 16 && offsetof(gm_t7eae7gj5k2n2, f2) == 32, "layout of `HostResult`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tpekhfs32op0f v0; gm_b16_8 v1; } f1; } gm_t934k1j7u70ct;
_Static_assert(sizeof(gm_t9922qjstblh1) == 48 && _Alignof(gm_t9922qjstblh1) == 8 && offsetof(gm_t9922qjstblh1, f0) == 0 && offsetof(gm_t9922qjstblh1, f1) == 8, "layout of `Flow!List(string)`");
_Static_assert(sizeof(gm_tarq9lp8tdk6f) == 32 && _Alignof(gm_tarq9lp8tdk6f) == 8 && offsetof(gm_tarq9lp8tdk6f, f0) == 0 && offsetof(gm_tarq9lp8tdk6f, f1) == 8, "layout of `Flow!i64`");
_Static_assert(sizeof(gm_tcfa6l7reoosn) == 32 && _Alignof(gm_tcfa6l7reoosn) == 8 && offsetof(gm_tcfa6l7reoosn, f0) == 0 && offsetof(gm_tcfa6l7reoosn, f1) == 8, "layout of `Flow!()`");
_Static_assert(sizeof(gm_td0ept12e7q8b) == 32 && _Alignof(gm_td0ept12e7q8b) == 8 && offsetof(gm_td0ept12e7q8b, f0) == 0 && offsetof(gm_td0ept12e7q8b, f1) == 8, "layout of `Flow!string`");
_Static_assert(sizeof(gm_thdrvp9q0u7b5) == 24 && _Alignof(gm_thdrvp9q0u7b5) == 8 && offsetof(gm_thdrvp9q0u7b5, f0) == 0 && offsetof(gm_thdrvp9q0u7b5, f1) == 16, "layout of `?Chunk`");
_Static_assert(sizeof(gm_tih6h4avv5nrb) == 40 && _Alignof(gm_tih6h4avv5nrb) == 8 && offsetof(gm_tih6h4avv5nrb, f0) == 0 && offsetof(gm_tih6h4avv5nrb, f1) == 8, "layout of `IoError!FileInfo`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_t11t9d8s5diq9 v1; } f1; } gm_tiuq7k5hm0kak;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_thdrvp9q0u7b5 v1; } f1; } gm_tlbmih0s72in3;
_Static_assert(sizeof(gm_tnp3hpcm9uhoi) == 32 && _Alignof(gm_tnp3hpcm9uhoi) == 8 && offsetof(gm_tnp3hpcm9uhoi, f0) == 0 && offsetof(gm_tnp3hpcm9uhoi, f1) == 8, "layout of `HostOp`");
_Static_assert(sizeof(gm_toqti1ubjnfd1) == 32 && _Alignof(gm_toqti1ubjnfd1) == 8 && offsetof(gm_toqti1ubjnfd1, f0) == 0 && offsetof(gm_toqti1ubjnfd1, f1) == 8, "layout of `Flow!IoError!Socket`");
_Static_assert(sizeof(gm_tpekhfs32op0f) == 40 && _Alignof(gm_tpekhfs32op0f) == 8 && offsetof(gm_tpekhfs32op0f, f0) == 0 && offsetof(gm_tpekhfs32op0f, f1) == 8, "layout of `MemError`");
_Static_assert(sizeof(gm_tq0r6v44mpe5c) == 344 && _Alignof(gm_tq0r6v44mpe5c) == 8 && offsetof(gm_tq0r6v44mpe5c, f0) == 0 && offsetof(gm_tq0r6v44mpe5c, f1) == 64 && offsetof(gm_tq0r6v44mpe5c, f2) == 128 && offsetof(gm_tq0r6v44mpe5c, f3) == 192 && offsetof(gm_tq0r6v44mpe5c, f4) == 256 && offsetof(gm_tq0r6v44mpe5c, f5) == 320 && offsetof(gm_tq0r6v44mpe5c, f6) == 328, "layout of `SysState`");
_Static_assert(sizeof(gm_tr6norheal11n) == 16 && _Alignof(gm_tr6norheal11n) == 4 && offsetof(gm_tr6norheal11n, f0) == 0 && offsetof(gm_tr6norheal11n, f1) == 4, "layout of `IoError!?ExitStatus`");
_Static_assert(sizeof(gm_t0jbubompi7qd) == 48 && _Alignof(gm_t0jbubompi7qd) == 8 && offsetof(gm_t0jbubompi7qd, f0) == 0 && offsetof(gm_t0jbubompi7qd, f1) == 8, "layout of `Flow!HostResult`");
_Static_assert(sizeof(gm_t934k1j7u70ct) == 48 && _Alignof(gm_t934k1j7u70ct) == 8 && offsetof(gm_t934k1j7u70ct, f0) == 0 && offsetof(gm_t934k1j7u70ct, f1) == 8, "layout of `MemError![]u8`");
_Static_assert(sizeof(gm_tiuq7k5hm0kak) == 32 && _Alignof(gm_tiuq7k5hm0kak) == 8 && offsetof(gm_tiuq7k5hm0kak, f0) == 0 && offsetof(gm_tiuq7k5hm0kak, f1) == 8, "layout of `IoError!?DirEntry`");
_Static_assert(sizeof(gm_tlbmih0s72in3) == 32 && _Alignof(gm_tlbmih0s72in3) == 8 && offsetof(gm_tlbmih0s72in3, f0) == 0 && offsetof(gm_tlbmih0s72in3, f1) == 8, "layout of `IoError!?Chunk`");
struct gm_fr_aligned_q6sor4h {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_cpu_count_0o5882g {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_cut_ucc2k5s {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_deinit_gvn47sj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_16ab7e4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_2p7d2kv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_57qa4h8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_6l50clp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_hgrt2o4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_khi2i98 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_1gm5hbu {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_a344jtb {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_a8bm3j4 {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_rqkpg66 {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_rsvnr2m {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_find_9m991tf {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_a1bt60v {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_30qt8gc {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_crd0e61 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_ma771fc {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_mc6s6b8 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_pe9br09 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hjd0ufa {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hjk709p {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_pnb83dt {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_2bd3224 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_38g64md {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_3c3mkf3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_898egda {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_9sbhavh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_b1hf3tu_53 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_54 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_55 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_56 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_57 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_dl95tp8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_g1k3oan {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_i5vup5d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_jo3nul8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_kp8l995 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_lqecbho {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_ma9to2k {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_t1fi1hd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_get_8o0rtd2 {
    gm_frame h;
    gm_tppo2hmut88dq ret;
};
struct gm_fr_get_f2mbmm8 {
    gm_frame h;
    gm_tppo2hmut88dq ret;
};
struct gm_fr_get_fqooi5f {
    gm_frame h;
    gm_tppo2hmut88dq ret;
};
struct gm_fr_get_gej4j8d {
    gm_frame h;
    gm_tppo2hmut88dq ret;
};
struct gm_fr_get_int_pg7p4gc {
    gm_frame h;
    unsigned __int128 ret;
};
struct gm_fr_get_v07up09 {
    gm_frame h;
    gm_tppo2hmut88dq ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_7adl0j9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_mdonkdn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_og9k2te {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_tsf2f4b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_uav5st9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_map_3d5nsdr {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_3sndrtb {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_abi2bn7 {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_irh77t1 {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_ql49boo {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_key_eq_agm4agv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_7bps17u {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_mem_trap_ecogko0 {
    gm_frame h;
    gm_tpekhfs32op0f l2; /* e */
    gm_t76123gfet73g ret;
};
struct gm_fr_proc_read_kc2l8gi {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_proc_status_7nq4d17 {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_0c6jnkb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_0tusk8g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_endcgjj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_ha6815g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_qkbvor7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_read_u6r4vns {
    gm_frame h;
    gm_t934k1j7u70ct ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_socket_on_host_thread_u8c2vg5 {
    gm_frame h;
    gm_t7eae7gj5k2n2 l3; /* r */
    gm_toqti1ubjnfd1 ret;
};
struct gm_fr_sys_code_cjtlfo1 {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_sys_count_50c5lcp {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_sys_dest_rtrb14h {
    gm_frame h;
    gm_tpekhfs32op0f l4; /* e */
    gm_td0ept12e7q8b ret;
};
struct gm_fr_sys_fs_u0grkf6 {
    gm_frame h;
    gm_tpekhfs32op0f l30; /* err */
    gm_tarq9lp8tdk6f ret;
};
struct gm_fr_sys_has_0sego5l {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_sys_int_32e79ed {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_sys_kind_sjfdqbt {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_sys_net_aff7h5l {
    gm_frame h;
    gm_b16_8 l6; /* host */
    uint16_t l7; /* port */
    gm_t62ebbi2i5rkd l8; /* r */
    gm_b16_8 l12; /* host */
    uint16_t l13; /* port */
    gm_t62ebbi2i5rkd l14; /* r */
    gm_tm98ap4112hee l18; /* l */
    gm_tvcqs9u9iqpct l19; /* r */
    gm_tm98ap4112hee l22; /* l */
    gm_t62ebbi2i5rkd l23; /* r */
    gm_b16_8 l28; /* data */
    gm_tm98ap4112hee l29; /* s */
    gm_thf5kr0is9u9i l30; /* r */
    gm_b16_8 l32; /* buf */
    gm_tm98ap4112hee l33; /* s */
    gm_thf5kr0is9u9i l34; /* r */
    gm_tm98ap4112hee l35; /* s */
    gm_tm98ap4112hee l36; /* l */
    gm_t9qkh0rsooc8d l37; /* how */
    gm_tm98ap4112hee l38; /* s */
    gm_ttln0d0hd70en l39; /* r */
    gm_tm98ap4112hee l42; /* s */
    gm_t6ie8iajlnpt1 l43; /* recv */
    gm_t6ie8iajlnpt1 l44; /* send */
    gm_ttln0d0hd70en l45; /* r */
    gm_tm98ap4112hee l46; /* s */
    gm_b16_8 l47; /* buf */
    gm_thf5kr0is9u9i l48; /* r */
    gm_tarq9lp8tdk6f ret;
};
struct gm_fr_sys_net_code_ihgq920 {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_sys_net_count_46l7ueq {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_sys_next_handle_r35ek81 {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_sys_proc_jhdp277 {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* argv */
    gm_trqfvmjtt4sij l6; /* env */
    gm_t32dckm4jfarl l10; /* opts */
    gm_tarq9lp8tdk6f ret;
};
struct gm_fr_sys_read_b0gj9fg {
    gm_frame h;
    gm_b16_8 l4; /* buf */
    gm_thf5kr0is9u9i l5; /* r */
    gm_tarq9lp8tdk6f ret;
};
struct gm_fr_sys_ret_vpa2k8i {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sys_run_2vqjo3u {
    gm_frame h;
    gm_t736djc66po0l l12; /* t */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_sys_src_5svsr6i {
    gm_frame h;
    gm_tpekhfs32op0f l4; /* e */
    gm_td0ept12e7q8b ret;
};
struct gm_fr_sys_state_cvl1lvl {
    gm_frame h;
    gm_tq0r6v44mpe5c ret;
};
struct gm_fr_sys_stdio_nsl9o9u {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_sys_strings_r85ragc {
    gm_frame h;
    gm_tpekhfs32op0f l5; /* e */
    gm_trqfvmjtt4sij l7; /* out */
    gm_t9922qjstblh1 ret;
};
struct gm_fr_sys_unit_nrsqciq {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_view_qalkbv1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_write_view_pebit6h {
    gm_frame h;
    gm_t934k1j7u70ct ret;
};
inline bool gm_eqtje7cegoml(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_aligned_q6sor4h(uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_chance_pv71f4q(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_cpu_count_0o5882g(void);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) uint64_t gm_f_cut_ucc2k5s(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_defaults_p077jgf(gm_closure a0);
inline __attribute__((aligned(4))) void gm_f_deinit_gvn47sj(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_16ab7e4(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2p7d2kv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_57qa4h8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6l50clp(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hgrt2o4(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_khi2i98(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_1gm5hbu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_a344jtb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_a8bm3j4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_rqkpg66(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_rsvnr2m(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2);
__attribute__((aligned(4))) void gm_f_env_exit_prbvpjt(void *gm_out, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_fault_u31b92l(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3, uint8_t a4);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_9m991tf(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_a1bt60v(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_30qt8gc(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_crd0e61(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_ma771fc(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_mc6s6b8(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_pe9br09(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_hjd0ufa(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_hjk709p(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_pnb83dt(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_2bd3224(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_38g64md(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_3c3mkf3(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_898egda(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_9sbhavh(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_53(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_54(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_55(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_56(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_57(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_dl95tp8(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_g1k3oan(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_i5vup5d(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_jo3nul8(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_kp8l995(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_lqecbho(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ma9to2k(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_t1fi1hd(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_get_8o0rtd2(void * a0, int64_t a1);
inline __attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_get_f2mbmm8(void * a0, int64_t a1);
inline __attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_get_fqooi5f(void * a0, int64_t a1);
inline __attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_get_gej4j8d(void * a0, int64_t a1);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_get_int_pg7p4gc(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2);
__attribute__((aligned(4))) unsigned __int128 gm_f_get_uint_bq8c4b7(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_get_v07up09(void * a0, int64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7adl0j9(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_mdonkdn(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_og9k2te(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_tsf2f4b(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_uav5st9(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_hash_map_3d5nsdr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_3d5nsdr_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_3d5nsdr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_3sndrtb(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_3sndrtb_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_3sndrtb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_abi2bn7(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_abi2bn7_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_abi2bn7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_irh77t1(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_irh77t1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_irh77t1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_ql49boo(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_ql49boo_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_ql49boo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_t736djc66po0l gm_f_host_terminal_tls2pp5(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_host_write_r26no87(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tg5lql6itufk7 gm_f_int_info_ulcevdv(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_agm4agv(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_7bps17u(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_mem_message_e0go901(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_mem_trap_ecogko0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
__attribute__((aligned(4))) unsigned __int128 gm_f_num_ext_348kmbu(uint8_t a0, uint32_t a1, unsigned __int128 a2);
__attribute__((aligned(4))) void gm_f_on_host_thread_kmegc07(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_perform_native_2ppar83(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, uint32_t a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) int64_t gm_f_proc_read_kc2l8gi(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0, gm_b16_8 a1);
__attribute__((aligned(4))) int64_t gm_f_proc_status_7nq4d17(gm_tlmjd3nndlf3r a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_0c6jnkb(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_0tusk8g(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_endcgjj(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ha6815g(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_qkbvor7(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2);
__attribute__((aligned(4))) void gm_f_put_uint_cddin99(void * a0, gm_b16_8 a1, unsigned __int128 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_read_u6r4vns(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_remove_20jm5n8(void * a0, int64_t a1);
__attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_remove_3j2d0bb(void * a0, int64_t a1);
__attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_remove_7bvuc21(void * a0, int64_t a1);
__attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_remove_82qm8hc(void * a0, int64_t a1);
__attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_remove_jvpr521(void * a0, int64_t a1);
__attribute__((aligned(4))) void gm_f_sleep_gqtie06(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2);
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_slice_parts_1se5hu4(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_socket_on_host_thread_u8c2vg5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
__attribute__((aligned(4))) int64_t gm_f_sys_code_cjtlfo1(gm_toe5fmr3vvf4d a0);
__attribute__((aligned(4))) int64_t gm_f_sys_count_50c5lcp(gm_thf5kr0is9u9i a0);
__attribute__((aligned(4))) void gm_f_sys_dest_rtrb14h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_sys_fs_u0grkf6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) uint8_t gm_f_sys_has_0sego5l(uint32_t a0, uint32_t a1);
__attribute__((aligned(4))) int64_t gm_f_sys_int_32e79ed(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2);
__attribute__((aligned(4))) int64_t gm_f_sys_kind_sjfdqbt(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) void gm_f_sys_net_aff7h5l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) int64_t gm_f_sys_net_code_ihgq920(gm_toe5fmr3vvf4d a0);
__attribute__((aligned(4))) int64_t gm_f_sys_net_count_46l7ueq(gm_thf5kr0is9u9i a0);
inline __attribute__((aligned(4))) int64_t gm_f_sys_next_handle_r35ek81(void * a0);
__attribute__((aligned(4))) void gm_f_sys_proc_jhdp277(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_sys_read_b0gj9fg(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_sys_ret_vpa2k8i(void * a0, gm_b16_8 a1, int64_t a2);
__attribute__((aligned(4))) void gm_f_sys_run_2vqjo3u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_sys_src_5svsr6i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_sys_state_cvl1lvl(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_sys_state_cvl1lvl_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_sys_state_cvl1lvl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_sys_stdio_nsl9o9u(uint32_t a0);
__attribute__((aligned(4))) void gm_f_sys_strings_r85ragc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) int64_t gm_f_sys_unit_nrsqciq(gm_ttln0d0hd70en a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) void gm_f_trap_qh84l9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_write_view_pebit6h(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3);
inline uint64_t gm_hashsqt22rph28(const uint8_t *v, uint64_t h);
extern const uint8_t gm_s27n8348bef64[63];
extern const uint8_t gm_sd8o4m7695hpq[38];
extern const uint8_t gm_sqn7kgtu67hrg[42];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcn3jjc71a2bv3[];
extern const char gm_srcq7ohh8h77bn7[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_stfd80s46313k[38];
inline bool gm_eqtje7cegoml(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_aligned_q6sor4h(uint64_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_aligned_q6sor4h F;
    uint64_t gm_l0; /* addr */
    uint64_t gm_l1; /* align */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    uint8_t t3 = (t2 <= ((uint64_t)1ULL));
    if (t3) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    uint64_t t4 = gm_l1;
    uint64_t t5 = gm_l1;
    uint64_t x8 = t5;
    uint64_t r6 = (uint64_t)(x8 - ((uint64_t)1ULL)); bool o7 = r6 > x8;
    if (o7) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 200, 17);
    uint64_t t9 = r6;
    uint64_t t10 = (uint64_t)(t4 & t9);
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        uint64_t t12 = gm_l0;
        uint64_t t13 = gm_l1;
        uint64_t x16 = t13;
        uint64_t r14 = (uint64_t)(x16 - ((uint64_t)1ULL)); bool o15 = r14 > x16;
        if (o15) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 200, 50);
        uint64_t t17 = r14;
        uint64_t t18 = (uint64_t)(t12 & t17);
        uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
        F.ret = t19;
        goto gm_fret;
    }
    uint64_t t20 = gm_l0;
    uint64_t t21 = gm_l1;
    if (t21 == 0) gm_trap("division by zero", gm_srcq7ohh8h77bn7, 201, 5);
    uint64_t t22 = (uint64_t)(t20 % t21);
    uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
    F.ret = t23;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_cpu_count_0o5882g(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cpu_count_0o5882g F;
    GM_STACK_CHECK(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint32_t t2 = gm_cpu_count();
    F.ret = t2;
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
inline __attribute__((aligned(4))) void gm_f_deinit_gvn47sj(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_gvn47sj F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)16ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_5nn7ph0();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_16ab7e4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_16ab7e4 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2p7d2kv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_2p7d2kv F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_57qa4h8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_57qa4h8 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6l50clp(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_6l50clp F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hgrt2o4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_hgrt2o4 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_khi2i98(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_khi2i98 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_1gm5hbu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2) {
    struct gm_fr_entry_1gm5hbu F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    gm_tm98ap4112hee gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 541u);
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
    uint64_t t7 = gm_f_key_hash_7bps17u(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_crd0e61(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_uav5st9((void *)NULL, cx, NULL, t28);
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
    int64_t t63 = gm_l1;
    gm_tm98ap4112hee t64 = gm_l2;
    gm_t8dsi3b7koq02 t65;
    GM_ST(int64_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_t8dsi3b7koq02, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_a344jtb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2) {
    struct gm_fr_entry_a344jtb F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    gm_tm98ap4112hee gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 541u);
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
    uint64_t t7 = gm_f_key_hash_7bps17u(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_mc6s6b8(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_tsf2f4b((void *)NULL, cx, NULL, t28);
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
    int64_t t63 = gm_l1;
    gm_tm98ap4112hee t64 = gm_l2;
    gm_t8dsi3b7koq02 t65;
    GM_ST(int64_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_t8dsi3b7koq02, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_a8bm3j4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2) {
    struct gm_fr_entry_a8bm3j4 F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    gm_tm98ap4112hee gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 541u);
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
    uint64_t t7 = gm_f_key_hash_7bps17u(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_ma771fc(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_og9k2te((void *)NULL, cx, NULL, t28);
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
    int64_t t63 = gm_l1;
    gm_tm98ap4112hee t64 = gm_l2;
    gm_t8dsi3b7koq02 t65;
    GM_ST(int64_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_t8dsi3b7koq02, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_rqkpg66(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2) {
    struct gm_fr_entry_rqkpg66 F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    gm_tm98ap4112hee gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 541u);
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
    uint64_t t7 = gm_f_key_hash_7bps17u(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_30qt8gc(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_mdonkdn((void *)NULL, cx, NULL, t28);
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
    int64_t t63 = gm_l1;
    gm_tm98ap4112hee t64 = gm_l2;
    gm_t8dsi3b7koq02 t65;
    GM_ST(int64_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_t8dsi3b7koq02, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_rsvnr2m(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2) {
    struct gm_fr_entry_rsvnr2m F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    gm_tm98ap4112hee gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 541u);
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
    uint64_t t7 = gm_f_key_hash_7bps17u(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_pe9br09(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_7adl0j9((void *)NULL, cx, NULL, t28);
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
    int64_t t63 = gm_l1;
    gm_tm98ap4112hee t64 = gm_l2;
    gm_t8dsi3b7koq02 t65;
    GM_ST(int64_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_t8dsi3b7koq02, ((uint8_t *)t62), t65);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_9m991tf(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_9m991tf F;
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
    uint64_t t11 = gm_f_key_hash_7bps17u(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_ma771fc(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_a1bt60v(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_a1bt60v F;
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
    uint64_t t11 = gm_f_key_hash_7bps17u(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_mc6s6b8(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_30qt8gc(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_30qt8gc F;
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
                            uint8_t t62 = gm_f_key_eq_agm4agv(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_crd0e61(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_crd0e61 F;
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
                            uint8_t t62 = gm_f_key_eq_agm4agv(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_ma771fc(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_ma771fc F;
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
                            uint8_t t62 = gm_f_key_eq_agm4agv(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_mc6s6b8(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_mc6s6b8 F;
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
                            uint8_t t62 = gm_f_key_eq_agm4agv(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_pe9br09(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_pe9br09 F;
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
                            uint8_t t62 = gm_f_key_eq_agm4agv(t60, t61);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_hjd0ufa(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hjd0ufa F;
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
    uint64_t t11 = gm_f_key_hash_7bps17u(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_pe9br09(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_hjk709p(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hjk709p F;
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
    uint64_t t11 = gm_f_key_hash_7bps17u(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_crd0e61(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_pnb83dt(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_pnb83dt F;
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
    uint64_t t11 = gm_f_key_hash_7bps17u(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_30qt8gc(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_2bd3224(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_2bd3224 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tm98ap4112hee t2 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l46));
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l47));
    gm_node *pn4 = gm_find(cx, 163658498);
    if (!pn4) gm_trap("no handler installed for effect `Net`", gm_srcn3jjc71a2bv3, 461, 50);
    gm_thf5kr0is9u9i t5;
    t5 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee, gm_b16_8))pn4->clauses[10])(pn4->env, pn4->hctx, pn4, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_thf5kr0is9u9i, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l48), t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_38g64md(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_38g64md F;
    GM_STACK_CHECK(&F, 8u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tm98ap4112hee t2 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l36));
    gm_node *pn3 = gm_find(cx, 163658498);
    if (!pn3) gm_trap("no handler installed for effect `Net`", gm_srcn3jjc71a2bv3, 431, 50);
    gm_b0_1 t4;
    t4 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn3->clauses[7])(pn3->env, pn3->hctx, pn3, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_3c3mkf3(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_3c3mkf3 F;
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l6));
    uint16_t t3 = GM_LD(uint16_t, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l7));
    gm_node *pn4 = gm_find(cx, 163658498);
    if (!pn4) gm_trap("no handler installed for effect `Net`", gm_srcn3jjc71a2bv3, 364, 54);
    gm_t62ebbi2i5rkd t5;
    t5 = ((gm_t62ebbi2i5rkd (*)(void *, gm_node *, gm_node *, gm_b16_8, uint16_t))pn4->clauses[0])(pn4->env, pn4->hctx, pn4, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_t62ebbi2i5rkd, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l8), t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_898egda(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_898egda F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tm98ap4112hee t2 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l33));
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l32));
    gm_node *pn4 = gm_find(cx, 163658498);
    if (!pn4) gm_trap("no handler installed for effect `Net`", gm_srcn3jjc71a2bv3, 421, 54);
    gm_thf5kr0is9u9i t5;
    t5 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee, gm_b16_8))pn4->clauses[5])(pn4->env, pn4->hctx, pn4, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_thf5kr0is9u9i, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l34), t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_9sbhavh(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_9sbhavh F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tm98ap4112hee t2 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l29));
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l28));
    gm_node *pn4 = gm_find(cx, 163658498);
    if (!pn4) gm_trap("no handler installed for effect `Net`", gm_srcn3jjc71a2bv3, 409, 54);
    gm_thf5kr0is9u9i t5;
    t5 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee, gm_b16_8))pn4->clauses[4])(pn4->env, pn4->hctx, pn4, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_thf5kr0is9u9i, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l30), t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_53(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_53 F;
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
    uint64_t t6 = gm_f_key_hash_7bps17u(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_54(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_54 F;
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
    uint64_t t6 = gm_f_key_hash_7bps17u(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_55(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_55 F;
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
    uint64_t t6 = gm_f_key_hash_7bps17u(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_56(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_56 F;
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
    uint64_t t6 = gm_f_key_hash_7bps17u(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_57(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_57 F;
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
    uint64_t t6 = gm_f_key_hash_7bps17u(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_dl95tp8(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_dl95tp8 F;
    GM_STACK_CHECK(&F, 20u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tm98ap4112hee t2 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l18));
    gm_node *pn3 = gm_find(cx, 163658498);
    if (!pn3) gm_trap("no handler installed for effect `Net`", gm_srcn3jjc71a2bv3, 384, 50);
    gm_tvcqs9u9iqpct t4;
    t4 = ((gm_tvcqs9u9iqpct (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn3->clauses[2])(pn3->env, pn3->hctx, pn3, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tvcqs9u9iqpct, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l19), t4);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_g1k3oan(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_g1k3oan F;
    GM_STACK_CHECK(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_node *pn2 = gm_find(cx, 1018230276);
    if (!pn2) gm_trap("no handler installed for effect `In`", gm_srcn3jjc71a2bv3, 182, 53);
    gm_t736djc66po0l t3;
    t3 = ((gm_t736djc66po0l (*)(void *, gm_node *, gm_node *))pn2->clauses[1])(pn2->env, pn2->hctx, pn2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_t736djc66po0l, ((uint8_t *)&((struct gm_fr_sys_run_2vqjo3u *)((&F.h)->up))->l12), t3);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_i5vup5d(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_i5vup5d F;
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l12));
    uint16_t t3 = GM_LD(uint16_t, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l13));
    gm_node *pn4 = gm_find(cx, 163658498);
    if (!pn4) gm_trap("no handler installed for effect `Net`", gm_srcn3jjc71a2bv3, 375, 50);
    gm_t62ebbi2i5rkd t5;
    t5 = ((gm_t62ebbi2i5rkd (*)(void *, gm_node *, gm_node *, gm_b16_8, uint16_t))pn4->clauses[1])(pn4->env, pn4->hctx, pn4, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_t62ebbi2i5rkd, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l14), t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_jo3nul8(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_jo3nul8 F;
    GM_STACK_CHECK(&F, 8u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tm98ap4112hee t2 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l35));
    gm_node *pn3 = gm_find(cx, 163658498);
    if (!pn3) gm_trap("no handler installed for effect `Net`", gm_srcn3jjc71a2bv3, 427, 50);
    gm_b0_1 t4;
    t4 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn3->clauses[6])(pn3->env, pn3->hctx, pn3, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_kp8l995(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_kp8l995 F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tm98ap4112hee t2 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l22));
    gm_node *pn3 = gm_find(cx, 163658498);
    if (!pn3) gm_trap("no handler installed for effect `Net`", gm_srcn3jjc71a2bv3, 394, 54);
    gm_t62ebbi2i5rkd t4;
    t4 = ((gm_t62ebbi2i5rkd (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn3->clauses[3])(pn3->env, pn3->hctx, pn3, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_t62ebbi2i5rkd, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l23), t4);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_lqecbho(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_lqecbho F;
    GM_STACK_CHECK(&F, 21u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tm98ap4112hee t2 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l38));
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l37));
    gm_node *pn4 = gm_find(cx, 163658498);
    if (!pn4) gm_trap("no handler installed for effect `Net`", gm_srcn3jjc71a2bv3, 444, 50);
    gm_ttln0d0hd70en t5;
    t5 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee, gm_t9qkh0rsooc8d))pn4->clauses[8])(pn4->env, pn4->hctx, pn4, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_ttln0d0hd70en, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l39), t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ma9to2k(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_ma9to2k F;
    GM_STACK_CHECK(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tm98ap4112hee t2 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l42));
    gm_t6ie8iajlnpt1 t3 = GM_LD(gm_t6ie8iajlnpt1, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l43));
    gm_t6ie8iajlnpt1 t4 = GM_LD(gm_t6ie8iajlnpt1, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l44));
    gm_node *pn5 = gm_find(cx, 163658498);
    if (!pn5) gm_trap("no handler installed for effect `Net`", gm_srcn3jjc71a2bv3, 454, 50);
    gm_ttln0d0hd70en t6;
    t6 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee, gm_t6ie8iajlnpt1, gm_t6ie8iajlnpt1))pn5->clauses[9])(pn5->env, pn5->hctx, pn5, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_ttln0d0hd70en, ((uint8_t *)&((struct gm_fr_sys_net_aff7h5l *)((&F.h)->up))->l45), t6);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_t1fi1hd(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_t1fi1hd F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_sys_read_b0gj9fg *)((&F.h)->up))->l4));
    gm_node *pn3 = gm_find(cx, 1018230276);
    if (!pn3) gm_trap("no handler installed for effect `In`", gm_srcn3jjc71a2bv3, 216, 41);
    gm_thf5kr0is9u9i t4;
    t4 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_b16_8))pn3->clauses[0])(pn3->env, pn3->hctx, pn3, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_thf5kr0is9u9i, ((uint8_t *)&((struct gm_fr_sys_read_b0gj9fg *)((&F.h)->up))->l5), t4);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_get_8o0rtd2(void * a0, int64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_8o0rtd2 F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_9m991tf(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tppo2hmut88dq t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    gm_tm98ap4112hee t12 = GM_LD(gm_tm98ap4112hee, ((((uint8_t *)t9) + (uintptr_t)t11 * 16) + 8));
    gm_tppo2hmut88dq t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[8] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_get_f2mbmm8(void * a0, int64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_f2mbmm8 F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_a1bt60v(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tppo2hmut88dq t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    gm_tm98ap4112hee t12 = GM_LD(gm_tm98ap4112hee, ((((uint8_t *)t9) + (uintptr_t)t11 * 16) + 8));
    gm_tppo2hmut88dq t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[8] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_get_fqooi5f(void * a0, int64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_fqooi5f F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_pnb83dt(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tppo2hmut88dq t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    gm_tm98ap4112hee t12 = GM_LD(gm_tm98ap4112hee, ((((uint8_t *)t9) + (uintptr_t)t11 * 16) + 8));
    gm_tppo2hmut88dq t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[8] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_get_gej4j8d(void * a0, int64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_gej4j8d F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_hjk709p(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tppo2hmut88dq t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    gm_tm98ap4112hee t12 = GM_LD(gm_tm98ap4112hee, ((((uint8_t *)t9) + (uintptr_t)t11 * 16) + 8));
    gm_tppo2hmut88dq t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[8] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) unsigned __int128 gm_f_get_int_pg7p4gc(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_int_pg7p4gc F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* b */
    unsigned __int128 gm_l3; /* v */
    gm_ttovhfee8mf28 gm_l4; /* info */
    GM_STACK_CHECK_SHALLOW(&F, 222u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = a2;
    gm_tg5lql6itufk7 gm_l5;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l2;
    unsigned __int128 t4 = gm_f_get_uint_bq8c4b7(t2, t3);
    gm_l3 = t4;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_tg5lql6itufk7 t7 = gm_f_int_info_ulcevdv(t5, GM_CONV(gm_csguankko4lmhd, t6));
    gm_l5 = t7;
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
    if (t8) {
        gm_ttovhfee8mf28 t9 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l5));
        gm_l4 = t9;
    } else {
        unsigned __int128 t10 = gm_l3;
        F.ret = t10;
        goto gm_fret;
    }
    uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&gm_l4));
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
    unsigned __int128 t13 = gm_l3;
    unsigned __int128 t14 = gm_f_num_ext_348kmbu(t11, t12, t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tppo2hmut88dq gm_f_get_v07up09(void * a0, int64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_v07up09 F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_hjd0ufa(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tppo2hmut88dq t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    gm_tm98ap4112hee t12 = GM_LD(gm_tm98ap4112hee, ((((uint8_t *)t9) + (uintptr_t)t11 * 16) + 8));
    gm_tppo2hmut88dq t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[8] = 1;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7adl0j9(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_7adl0j9 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_56));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_mdonkdn(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_mdonkdn F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_53));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_og9k2te(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_og9k2te F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_54));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_tsf2f4b(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_tsf2f4b F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_57));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_uav5st9(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_uav5st9 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_55));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_hash_map_3d5nsdr_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_3d5nsdr F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_hgrt2o4();
    gm_b16_8 t3 = gm_f_empty_slice_ijtp9lo();
    gm_l1 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t5 = t4;
    uint64_t t6 = gm_l0;
    gm_t3mf58gv9kf3n t7 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_3d5nsdr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_3d5nsdr F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_hgrt2o4();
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
inline __attribute__((aligned(4))) void gm_f_hash_map_3sndrtb_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_3sndrtb F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_57qa4h8();
    gm_b16_8 t3 = gm_f_empty_slice_ijtp9lo();
    gm_l1 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t5 = t4;
    uint64_t t6 = gm_l0;
    gm_t3mf58gv9kf3n t7 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_3sndrtb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_3sndrtb F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_57qa4h8();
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
inline __attribute__((aligned(4))) void gm_f_hash_map_abi2bn7_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_abi2bn7 F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_6l50clp();
    gm_b16_8 t3 = gm_f_empty_slice_ijtp9lo();
    gm_l1 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t5 = t4;
    uint64_t t6 = gm_l0;
    gm_t3mf58gv9kf3n t7 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_abi2bn7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_abi2bn7 F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_6l50clp();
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
inline __attribute__((aligned(4))) void gm_f_hash_map_irh77t1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_irh77t1 F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_16ab7e4();
    gm_b16_8 t3 = gm_f_empty_slice_ijtp9lo();
    gm_l1 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t5 = t4;
    uint64_t t6 = gm_l0;
    gm_t3mf58gv9kf3n t7 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_irh77t1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_irh77t1 F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_16ab7e4();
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
inline __attribute__((aligned(4))) void gm_f_hash_map_ql49boo_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_ql49boo F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_khi2i98();
    gm_b16_8 t3 = gm_f_empty_slice_ijtp9lo();
    gm_l1 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t5 = t4;
    uint64_t t6 = gm_l0;
    gm_t3mf58gv9kf3n t7 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_ql49boo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_ql49boo F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_khi2i98();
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
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_agm4agv(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_agm4agv F;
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
    int64_t t12 = GM_LD(int64_t, ((uint8_t *)t11));
    void * t13 = gm_l1;
    int64_t t14 = GM_LD(int64_t, ((uint8_t *)t13));
    uint8_t t15 = ((t12 == t14));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_7bps17u(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_7bps17u F;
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
    int64_t t12 = GM_LD(int64_t, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hashsqt22rph28(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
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
inline __attribute__((aligned(4))) void gm_f_mem_trap_ecogko0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_mem_trap_ecogko0 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_mem_message_e0go901((void *)NULL, cx, NULL, &(*(gm_tpekhfs32op0f *)((uint8_t *)a2)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_trap_qh84l9d((void *)&(*(gm_t76123gfet73g *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_0c6jnkb(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2) {
    struct gm_fr_put_0c6jnkb F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    gm_tm98ap4112hee gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    int64_t t3 = gm_l1;
    gm_tm98ap4112hee t4 = gm_l2;
    gm_f_entry_rsvnr2m((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_tm98ap4112hee t7 = gm_l2;
        GM_ST(gm_tm98ap4112hee, ((uint8_t *)t6), t7);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_0tusk8g(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2) {
    struct gm_fr_put_0tusk8g F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    gm_tm98ap4112hee gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    int64_t t3 = gm_l1;
    gm_tm98ap4112hee t4 = gm_l2;
    gm_f_entry_rqkpg66((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_tm98ap4112hee t7 = gm_l2;
        GM_ST(gm_tm98ap4112hee, ((uint8_t *)t6), t7);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_endcgjj(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2) {
    struct gm_fr_put_endcgjj F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    gm_tm98ap4112hee gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    int64_t t3 = gm_l1;
    gm_tm98ap4112hee t4 = gm_l2;
    gm_f_entry_a344jtb((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_tm98ap4112hee t7 = gm_l2;
        GM_ST(gm_tm98ap4112hee, ((uint8_t *)t6), t7);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ha6815g(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2) {
    struct gm_fr_put_ha6815g F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    gm_tm98ap4112hee gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    int64_t t3 = gm_l1;
    gm_tm98ap4112hee t4 = gm_l2;
    gm_f_entry_a8bm3j4((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_tm98ap4112hee t7 = gm_l2;
        GM_ST(gm_tm98ap4112hee, ((uint8_t *)t6), t7);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_qkbvor7(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, gm_tm98ap4112hee a2) {
    struct gm_fr_put_qkbvor7 F;
    void * gm_l0; /* m */
    int64_t gm_l1; /* k */
    gm_tm98ap4112hee gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    int64_t t3 = gm_l1;
    gm_tm98ap4112hee t4 = gm_l2;
    gm_f_entry_1gm5hbu((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_tm98ap4112hee t7 = gm_l2;
        GM_ST(gm_tm98ap4112hee, ((uint8_t *)t6), t7);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_read_u6r4vns(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_read_u6r4vns F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint64_t gm_l3; /* align */
    void * gm_l4; /* p */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l5;
    {
        {
            uint64_t t6 = gm_l2;
            uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
            if (!t7) {
                goto gm_lb2;
            }
            uint64_t t8 = gm_l3;
            uint8_t t9 = (t8 <= ((uint64_t)1ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10 = gm_f_empty_slice_ijtp9lo();
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t10);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    uint64_t t11 = gm_l1;
    uint64_t t12 = gm_l3;
    uint8_t t13 = gm_f_aligned_q6sor4h(t11, t12);
    if (t13) {
        {
            {
                void * t14 = gm_l0;
                uint64_t t15 = gm_l1;
                uint64_t t16 = gm_l2;
                void * t17 = gm_f_view_qalkbv1(t14, t15, t16, ((uint8_t)0));
                gm_l5 = t17;
                uint8_t t18 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                if (!t18) {
                    goto gm_lb4;
                }
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l5));
                gm_l4 = t19;
                void * t20 = gm_l4;
                uint64_t t21 = gm_l2;
                uint64_t t22 = gm_f_us_cuv01fp(t21);
                uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t24);
                goto gm_fdone;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        void * t25 = gm_l0;
        uint64_t t26 = gm_l1;
        uint64_t t27 = gm_l2;
        uint64_t t28 = gm_l3;
        gm_tpekhfs32op0f t29;
        gm_f_fault_u31b92l((void *)&t29, t25, t26, t27, t28, ((uint8_t)0));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 1;
        GM_ST(gm_tpekhfs32op0f, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t29);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) uint8_t gm_f_sys_has_0sego5l(uint32_t a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sys_has_0sego5l F;
    uint32_t gm_l0; /* flags */
    uint32_t gm_l1; /* bit */
    GM_STACK_CHECK_SHALLOW(&F, 23u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = (uint32_t)(t2 & t3);
    uint8_t t5 = (!(t4 == ((uint32_t)0ULL)));
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int64_t gm_f_sys_net_code_ihgq920(gm_toe5fmr3vvf4d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sys_net_code_ihgq920 F;
    gm_toe5fmr3vvf4d gm_l0; /* e */
    GM_STACK_CHECK_SHALLOW(&F, 74u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t gm_l1;
    gm_toe5fmr3vvf4d t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)&t2) + 0));
    uint8_t t4 = (uint8_t)((t3 == ((uint8_t)3ULL)));
    gm_toe5fmr3vvf4d t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)3ULL));
    if (t4) {
        gm_l1 = ((int64_t)-12LL);
    } else {
        gm_toe5fmr3vvf4d t6 = gm_l0;
        int64_t t7 = gm_f_sys_code_cjtlfo1(t6);
        gm_l1 = t7;
    }
    int64_t t8 = gm_l1;
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int64_t gm_f_sys_next_handle_r35ek81(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sys_next_handle_r35ek81 F;
    void * gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    int64_t t4 = GM_LD(int64_t, (((uint8_t *)t3) + 320));
    int64_t r5; bool o6 = __builtin_add_overflow(t4, ((int64_t)1LL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcn3jjc71a2bv3, 48, 5);
    int64_t t7 = r5;
    GM_ST(int64_t, (((uint8_t *)t2) + 320), t7);
    void * t8 = gm_l0;
    int64_t t9 = GM_LD(int64_t, (((uint8_t *)t8) + 320));
    int64_t r10; bool o11 = __builtin_add_overflow(t9, ((int64_t)2LL), &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srcn3jjc71a2bv3, 49, 5);
    int64_t t12 = r10;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_sys_ret_vpa2k8i(void * a0, gm_b16_8 a1, int64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sys_ret_vpa2k8i F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* dst */
    int64_t gm_l2; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    int64_t t4 = gm_l2;
    uint64_t t5;
    memset(&t5, 0, sizeof t5); memcpy(&t5, ((uint8_t *)&t4), sizeof t5 < 8 ? sizeof t5 : 8);
    unsigned __int128 t6 = (unsigned __int128)t5;
    gm_f_put_uint_cddin99(t2, t3, t6);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_sys_stdio_nsl9o9u(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sys_stdio_nsl9o9u F;
    uint32_t gm_l0; /* bits */
    GM_STACK_CHECK_SHALLOW(&F, 21u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l1;
    {
        {
            uint32_t t6 = gm_l0;
            uint8_t t7 = ((t6 == ((uint32_t)1ULL)));
            if (!t7) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t8;
            GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)1ULL));
            gm_l1 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint32_t t9 = gm_l0;
            uint8_t t10 = ((t9 == ((uint32_t)2ULL)));
            if (!t10) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t11;
            GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)2ULL));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_t9qkh0rsooc8d t12;
            GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
            gm_l1 = t12;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 104, 48);
    }
gm_lb1:;
    gm_t9qkh0rsooc8d t13 = gm_l1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int64_t gm_f_sys_unit_nrsqciq(gm_ttln0d0hd70en a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sys_unit_nrsqciq F;
    gm_ttln0d0hd70en gm_l0; /* r */
    gm_toe5fmr3vvf4d gm_l1; /* e */
    GM_STACK_CHECK_SHALLOW(&F, 77u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t gm_l2;
    {
        {
            uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l0))[0] != 0);
            if (t5) {
                goto gm_lb2;
            }
            gm_toe5fmr3vvf4d t6 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l0) + 4));
            gm_l1 = t6;
            gm_toe5fmr3vvf4d t7 = gm_l1;
            int64_t t8 = gm_f_sys_code_cjtlfo1(t7);
            gm_l2 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((int64_t)0LL);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 88, 41);
    }
gm_lb1:;
    int64_t t9 = gm_l2;
    F.ret = t9;
    goto gm_fret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_write_view_pebit6h(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_view_pebit6h F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint64_t gm_l3; /* align */
    void * gm_l4; /* p */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l5;
    {
        {
            uint64_t t6 = gm_l2;
            uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
            if (!t7) {
                goto gm_lb2;
            }
            uint64_t t8 = gm_l3;
            uint8_t t9 = (t8 <= ((uint64_t)1ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10 = gm_f_empty_slice_ijtp9lo();
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t10);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    uint64_t t11 = gm_l1;
    uint64_t t12 = gm_l3;
    uint8_t t13 = gm_f_aligned_q6sor4h(t11, t12);
    if (t13) {
        {
            {
                void * t14 = gm_l0;
                uint64_t t15 = gm_l1;
                uint64_t t16 = gm_l2;
                void * t17 = gm_f_view_qalkbv1(t14, t15, t16, ((uint8_t)1));
                gm_l5 = t17;
                uint8_t t18 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                if (!t18) {
                    goto gm_lb4;
                }
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l5));
                gm_l4 = t19;
                void * t20 = gm_l4;
                uint64_t t21 = gm_l2;
                uint64_t t22 = gm_f_us_cuv01fp(t21);
                uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t24);
                goto gm_fdone;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        void * t25 = gm_l0;
        uint64_t t26 = gm_l1;
        uint64_t t27 = gm_l2;
        uint64_t t28 = gm_l3;
        gm_tpekhfs32op0f t29;
        gm_f_fault_u31b92l((void *)&t29, t25, t26, t27, t28, ((uint8_t)1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 1;
        GM_ST(gm_tpekhfs32op0f, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t29);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline uint64_t gm_hashsqt22rph28(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)(int64_t)GM_LD(int64_t, v));
}
inline __attribute__((aligned(4))) uint64_t gm_f_cut_ucc2k5s(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cut_ucc2k5s F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* most */
    GM_STACK_CHECK_SHALLOW(&F, 336u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    uint64_t gm_l4;
    gm_tf5srh4mp4b3i gm_l5;
    uint64_t gm_l6;
    gm_tf5srh4mp4b3i gm_l7;
    uint64_t gm_l8;
    gm_tf5srh4mp4b3i gm_l9;
    uint64_t t2 = gm_l1;
    uint8_t t3 = (t2 < ((uint64_t)2ULL));
    if (t3) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t4 = gm_l0;
        gm_tf5srh4mp4b3i t5 = gm_f_chance_pv71f4q(t4, ((uint64_t)2ULL));
        gm_l5 = t5;
        uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
        if (t6) {
            uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
            gm_l4 = t7;
        } else {
            gm_l4 = ((uint64_t)1ULL);
        }
        uint64_t t8 = gm_l4;
        uint8_t t9 = (!(t8 == ((uint64_t)0ULL)));
        gm_l3 = t9;
    }
    uint8_t t10 = gm_l3;
    if (t10) {
        uint64_t t11 = gm_l1;
        F.ret = t11;
        goto gm_fret;
    }
    void * t12 = gm_l0;
    gm_tf5srh4mp4b3i t13 = gm_f_chance_pv71f4q(t12, ((uint64_t)2ULL));
    gm_l7 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
        gm_l6 = t15;
    } else {
        gm_l6 = ((uint64_t)0ULL);
    }
    uint64_t t16 = gm_l6;
    uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
    if (t17) {
        uint64_t t18 = gm_l1;
        uint64_t x21 = t18;
        uint64_t r19 = (uint64_t)(x21 - ((uint64_t)1ULL)); bool o20 = r19 > x21;
        if (o20) gm_trap("integer overflow in `-`", gm_srcn3jjc71a2bv3, 206, 47);
        uint64_t t22 = r19;
        uint64_t t23 = (uint64_t)t22;
        uint64_t t24 = (t23 < ((uint64_t)16ULL) ? t23 : ((uint64_t)16ULL));
        gm_l2 = t24;
    } else {
        uint64_t t25 = gm_l1;
        uint64_t x28 = t25;
        uint64_t r26 = (uint64_t)(x28 - ((uint64_t)1ULL)); bool o27 = r26 > x28;
        if (o27) gm_trap("integer overflow in `-`", gm_srcn3jjc71a2bv3, 206, 71);
        uint64_t t29 = r26;
        uint64_t t30 = (uint64_t)t29;
        gm_l2 = t30;
    }
    void * t31 = gm_l0;
    uint64_t t32 = gm_l2;
    gm_tf5srh4mp4b3i t33 = gm_f_chance_pv71f4q(t31, t32);
    gm_l9 = t33;
    uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
    if (t34) {
        uint64_t t35 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
        gm_l8 = t35;
    } else {
        gm_l8 = ((uint64_t)0ULL);
    }
    uint64_t t36 = gm_l8;
    uint64_t t37 = (uint64_t)t36;
    uint64_t r38; bool o39 = __builtin_add_overflow(((uint64_t)1ULL), t37, &r38);
    if (o39) gm_trap("integer overflow in `+`", gm_srcn3jjc71a2bv3, 207, 5);
    uint64_t t40 = r38;
    F.ret = t40;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_2bd3224(void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_38g64md(void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_3c3mkf3(void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_898egda(void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_9sbhavh(void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_dl95tp8(void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_g1k3oan(void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_i5vup5d(void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_jo3nul8(void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_kp8l995(void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_lqecbho(void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ma9to2k(void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_t1fi1hd(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) int64_t gm_f_proc_read_kc2l8gi(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0, gm_b16_8 a1) {
    struct gm_fr_proc_read_kc2l8gi F;
    gm_tm98ap4112hee gm_l0; /* c */
    gm_b16_8 gm_l1; /* buf */
    gm_toe5fmr3vvf4d gm_l2; /* err */
    gm_thdrvp9q0u7b5 gm_l3; /* got */
    gm_te0mgnjdphs16 gm_l4; /* chunk */
    GM_STACK_CHECK(&F, 270u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tlbmih0s72in3 gm_l5;
    int64_t gm_l6;
    gm_tm98ap4112hee t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_node *pn4 = gm_find(cx, 2119230);
    if (!pn4) gm_trap("no handler installed for effect `Proc`", gm_srcn3jjc71a2bv3, 483, 12);
    gm_tlbmih0s72in3 t5;
    ((void (*)(void *, void *, gm_node *, gm_node *, gm_tm98ap4112hee, gm_b16_8))pn4->clauses[3])((void *)&t5, pn4->env, pn4->hctx, pn4, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t5;
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t6) {
        memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l5) + 8), 24);
    } else {
        gm_toe5fmr3vvf4d t7 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l5) + 8));
        gm_l2 = t7;
        gm_toe5fmr3vvf4d t8 = gm_l2;
        int64_t t9 = gm_f_sys_code_cjtlfo1(t8);
        F.ret = t9;
        goto gm_fret;
    }
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
    if (t10) {
        gm_te0mgnjdphs16 t11 = GM_LD(gm_te0mgnjdphs16, ((uint8_t *)&gm_l3));
        gm_l4 = t11;
    } else {
        F.ret = ((int64_t)0LL);
        goto gm_fret;
    }
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    int64_t t13 = (int64_t)t12;
    gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l4));
    uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&t14) + 0));
    uint8_t t16 = (uint8_t)((t15 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t17;
    GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)1ULL));
    if (t16) {
        unsigned __int128 n18 = (unsigned __int128)((uint64_t)32ULL);
        if (n18 >= 64) gm_trap_shift((uint64_t)n18, "i64", gm_srcn3jjc71a2bv3, 485, 56);
        int64_t r19 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n18);
        bool o20 = (int64_t)(r19 >> (int)n18) != ((int64_t)1LL);
        if (o20) gm_trap("integer overflow in `<<`", gm_srcn3jjc71a2bv3, 485, 56);
        int64_t t21 = r19;
        gm_l6 = t21;
    } else {
        gm_l6 = ((int64_t)0LL);
    }
    int64_t t22 = gm_l6;
    int64_t r23; bool o24 = __builtin_add_overflow(t13, t22, &r23);
    if (o24) gm_trap("integer overflow in `+`", gm_srcn3jjc71a2bv3, 485, 5);
    int64_t t25 = r23;
    F.ret = t25;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int64_t gm_f_proc_status_7nq4d17(gm_tlmjd3nndlf3r a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_proc_status_7nq4d17 F;
    gm_tlmjd3nndlf3r gm_l0; /* r */
    gm_toe5fmr3vvf4d gm_l1; /* err */
    gm_tsoiri44d0i6q gm_l2; /* status */
    uint32_t gm_l3; /* code */
    int32_t gm_l4; /* sig */
    GM_STACK_CHECK_SHALLOW(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t gm_l5;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l0))[0] != 0);
    if (t5) {
        gm_tsoiri44d0i6q t6 = GM_LD(gm_tsoiri44d0i6q, (((uint8_t *)&gm_l0) + 4));
        gm_l2 = t6;
    } else {
        gm_toe5fmr3vvf4d t7 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l0) + 4));
        gm_l1 = t7;
        gm_toe5fmr3vvf4d t8 = gm_l1;
        int64_t t9 = gm_f_sys_code_cjtlfo1(t8);
        F.ret = t9;
        goto gm_fret;
    }
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
            gm_l3 = t12;
            uint32_t t13 = gm_l3;
            int64_t t14 = (int64_t)t13;
            gm_l5 = t14;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)1ULL));
            if (!t16) {
                goto gm_lb3;
            }
            int32_t t17 = GM_LD(int32_t, (((uint8_t *)&gm_l2) + 4));
            gm_l4 = t17;
            int32_t t18 = gm_l4;
            int64_t t19 = (int64_t)t18;
            unsigned __int128 n20 = (unsigned __int128)((uint64_t)32ULL);
            if (n20 >= 64) gm_trap_shift((uint64_t)n20, "i64", gm_srcn3jjc71a2bv3, 493, 39);
            int64_t r21 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n20);
            bool o22 = (int64_t)(r21 >> (int)n20) != ((int64_t)1LL);
            if (o22) gm_trap("integer overflow in `<<`", gm_srcn3jjc71a2bv3, 493, 39);
            int64_t t23 = r21;
            int64_t r24; bool o25 = __builtin_add_overflow(t19, t23, &r24);
            if (o25) gm_trap("integer overflow in `+`", gm_srcn3jjc71a2bv3, 493, 27);
            int64_t t26 = r24;
            gm_l5 = t26;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 491, 5);
    }
gm_lb1:;
    int64_t t27 = gm_l5;
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_socket_on_host_thread_u8c2vg5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_socket_on_host_thread_u8c2vg5 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_tnp3hpcm9uhoi gm_l2; /* op */
    gm_t62ebbi2i5rkd gm_l4; /* result */
    gm_tm98ap4112hee gm_l5; /* s */
    gm_toe5fmr3vvf4d gm_l6; /* e */
    GM_STACK_CHECK(&F, 355u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_t0jbubompi7qd gm_l7;
    uint64_t gm_l8;
    {
        void * t4 = gm_l0;
        gm_tl874t2atnlh3 t5 = gm_l1;
        gm_tnp3hpcm9uhoi t6 = GM_LD(gm_tnp3hpcm9uhoi, ((uint8_t *)&gm_l2));
        gm_f_on_host_thread_kmegc07((void *)&gm_l7, (void *)NULL, cx, NULL, t4, t5, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t7) {
    } else {
        gm_t76123gfet73g t8 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l7) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out) + 8), t8);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l7) + 8), 40);
    }
    gm_toe5fmr3vvf4d t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)12ULL));
    gm_t62ebbi2i5rkd t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
    ((uint8_t *)&t10)[0] = 1;
    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t10 + 8), t9);
    gm_l4 = t10;
    {
        {
            uint8_t t11 = (uint8_t)(((((uint8_t *)&F.l3) + 16))[8] != 0);
            if (!t11) {
                goto gm_lb2;
            }
            gm_tm98ap4112hee t12 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)&F.l3) + 16));
            gm_l5 = t12;
            gm_tm98ap4112hee t13 = gm_l5;
            gm_t62ebbi2i5rkd t14;
            GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
            ((uint8_t *)&t14)[0] = 0;
            GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t14 + 8), t13);
            gm_l4 = t14;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    uint8_t t15 = (uint8_t)!((((uint8_t *)&F.l3))[0] != 0);
    if (t15) {
        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
        gm_l8 = t16;
    } else {
        gm_toe5fmr3vvf4d t17 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&F.l3) + 8));
        gm_l6 = t17;
        gm_toe5fmr3vvf4d t18 = gm_l6;
        gm_t62ebbi2i5rkd t19;
        GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 4, 0);
        ((uint8_t *)&t19)[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t19 + 8), t18);
        gm_l4 = t19;
        gm_t62ebbi2i5rkd t20 = gm_l4;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out))[0] = 0;
        GM_ST(gm_t62ebbi2i5rkd, ((uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out) + 8), t20);
        goto gm_fdone;
    }
    uint64_t t21 = gm_l8;
    {
        gm_t62ebbi2i5rkd t22 = gm_l4;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out))[0] = 0;
        GM_ST(gm_t62ebbi2i5rkd, ((uint8_t *)&(*(gm_toqti1ubjnfd1 *)gm_out) + 8), t22);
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
inline __attribute__((aligned(4))) int64_t gm_f_sys_code_cjtlfo1(gm_toe5fmr3vvf4d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sys_code_cjtlfo1 F;
    gm_toe5fmr3vvf4d gm_l0; /* e */
    int32_t gm_l1; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t gm_l2;
    {
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
            if (!t18) {
                goto gm_lb2;
            }
            gm_l2 = ((int64_t)-1LL);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)1ULL));
            if (!t20) {
                goto gm_lb3;
            }
            gm_l2 = ((int64_t)-2LL);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)2ULL));
            if (!t22) {
                goto gm_lb4;
            }
            gm_l2 = ((int64_t)-3LL);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)3ULL));
            if (!t24) {
                goto gm_lb5;
            }
            gm_l2 = ((int64_t)-4LL);
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)4ULL));
            if (!t26) {
                goto gm_lb6;
            }
            gm_l2 = ((int64_t)-5LL);
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)5ULL));
            if (!t28) {
                goto gm_lb7;
            }
            gm_l2 = ((int64_t)-6LL);
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)6ULL));
            if (!t30) {
                goto gm_lb8;
            }
            gm_l2 = ((int64_t)-7LL);
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)7ULL));
            if (!t32) {
                goto gm_lb9;
            }
            gm_l2 = ((int64_t)-8LL);
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)8ULL));
            if (!t34) {
                goto gm_lb10;
            }
            gm_l2 = ((int64_t)-9LL);
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)9ULL));
            if (!t36) {
                goto gm_lb11;
            }
            gm_l2 = ((int64_t)-10LL);
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)10ULL));
            if (!t38) {
                goto gm_lb12;
            }
            gm_l2 = ((int64_t)-11LL);
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)11ULL));
            if (!t40) {
                goto gm_lb13;
            }
            gm_l2 = ((int64_t)-12LL);
            goto gm_lb1;
        }
gm_lb13:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)12ULL));
            if (!t42) {
                goto gm_lb14;
            }
            gm_l2 = ((int64_t)-13LL);
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)13ULL));
            if (!t44) {
                goto gm_lb15;
            }
            int32_t t45 = GM_LD(int32_t, (((uint8_t *)&gm_l0) + 4));
            gm_l1 = t45;
            int32_t t46 = gm_l1;
            int64_t t47 = (int64_t)t46;
            int64_t r48; bool o49 = __builtin_sub_overflow(((int64_t)-1000LL), t47, &r48);
            if (o49) gm_trap("integer overflow in `-`", gm_srcn3jjc71a2bv3, 68, 18);
            int64_t t50 = r48;
            gm_l2 = t50;
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 54, 38);
    }
gm_lb1:;
    int64_t t51 = gm_l2;
    F.ret = t51;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int64_t gm_f_sys_count_50c5lcp(gm_thf5kr0is9u9i a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sys_count_50c5lcp F;
    gm_thf5kr0is9u9i gm_l0; /* r */
    gm_toe5fmr3vvf4d gm_l1; /* e */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t gm_l3;
    {
        {
            uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l0))[0] != 0);
            if (t5) {
                goto gm_lb2;
            }
            gm_toe5fmr3vvf4d t6 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l0) + 8));
            gm_l1 = t6;
            gm_toe5fmr3vvf4d t7 = gm_l1;
            int64_t t8 = gm_f_sys_code_cjtlfo1(t7);
            gm_l3 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l0))[0] != 0);
            if (!t9) {
                goto gm_lb3;
            }
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            gm_l2 = t10;
            uint64_t t11 = gm_l2;
            if (!((uint64_t)(t11) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcn3jjc71a2bv3, 78, 11);
            int64_t t12 = (int64_t)t11;
            gm_l3 = t12;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 76, 45);
    }
gm_lb1:;
    int64_t t13 = gm_l3;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_sys_dest_rtrb14h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_sys_dest_rtrb14h F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* b */
    gm_t2lqu8jsj511d gm_l3; /* sp */
    gm_b16_8 gm_l5; /* v */
    GM_STACK_CHECK(&F, 265u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t934k1j7u70ct gm_l6;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l2;
    gm_t2lqu8jsj511d t4 = gm_f_slice_parts_1se5hu4(t2, t3);
    gm_l3 = t4;
    {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 112);
        uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        gm_f_write_view_pebit6h((void *)&gm_l6, t6, t7, t8, ((uint64_t)1ULL));
    }
    uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 8));
        gm_l5 = t10;
    } else {
        {
            memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l6) + 8), 40);
        }
        {
            void * t11 = gm_l0;
            gm_tl874t2atnlh3 t12 = gm_l1;
            gm_t76123gfet73g t13;
            gm_f_mem_trap_ecogko0((void *)&t13, (void *)NULL, cx, NULL, t11, t12, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l4)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 8), t13);
            goto gm_fdone;
        }
    }
    {
        gm_b16_8 t14 = gm_l5;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 8), t14);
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
__attribute__((aligned(4))) void gm_f_sys_fs_u0grkf6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_sys_fs_u0grkf6 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t9qkh0rsooc8d gm_l2; /* op */
    gm_b16_8 gm_l3; /* args */
    gm_b16_8 gm_l4; /* vals */
    int64_t gm_l5; /* h */
    gm_b16_8 gm_l6; /* path */
    uint32_t gm_l7; /* flags */
    gm_t4q2b5ibsrdik gm_l8; /* opts */
    gm_toe5fmr3vvf4d gm_l9; /* err */
    gm_tm98ap4112hee gm_l10; /* f */
    int64_t gm_l11; /* handle */
    gm_tm98ap4112hee gm_l12; /* f */
    gm_b16_8 gm_l13; /* whole */
    gm_b16_8 gm_l14; /* buf */
    gm_tm98ap4112hee gm_l15; /* f */
    gm_b16_8 gm_l16; /* whole */
    gm_b16_8 gm_l17; /* data */
    gm_tm98ap4112hee gm_l18; /* f */
    int64_t gm_l19; /* off */
    int64_t gm_l20; /* whence */
    gm_tm98ap4112hee gm_l21; /* f */
    gm_t9qkh0rsooc8d gm_l22; /* from */
    gm_toe5fmr3vvf4d gm_l23; /* err */
    uint64_t gm_l24; /* pos */
    gm_b16_8 gm_l25; /* path */
    gm_toe5fmr3vvf4d gm_l26; /* err */
    gm_t5j14m8ru132p gm_l27; /* info */
    gm_t2lqu8jsj511d gm_l28; /* sp */
    uint64_t gm_l29; /* count */
    gm_b16_8 gm_l31; /* view */
    gm_t767tucha9lsh gm_l32; /* fields */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* i */
    gm_b16_8 gm_l36; /* from */
    gm_b16_8 gm_l37; /* to */
    gm_b16_8 gm_l38; /* path */
    gm_toe5fmr3vvf4d gm_l39; /* err */
    gm_tm98ap4112hee gm_l40; /* d */
    int64_t gm_l41; /* handle */
    gm_tm98ap4112hee gm_l42; /* d */
    gm_b16_8 gm_l43; /* buf */
    gm_toe5fmr3vvf4d gm_l44; /* err */
    gm_t11t9d8s5diq9 gm_l45; /* next */
    gm_t617vr72bd7b3 gm_l46; /* entry */
    gm_tm98ap4112hee gm_l47; /* d */
    uint64_t gm_l48; /* size */
    gm_tm98ap4112hee gm_l49; /* f */
    gm_tm98ap4112hee gm_l50; /* f */
    gm_b16_8 gm_l51; /* buf */
    gm_b16_8 gm_l52; /* path */
    gm_b16_8 gm_l53; /* buf */
    gm_b16_8 gm_l54; /* path */
    gm_b16_8 gm_l55; /* buf */
    gm_b16_8 gm_l56; /* target */
    gm_b16_8 gm_l57; /* path */
    gm_b16_8 gm_l58; /* path */
    gm_b16_8 gm_l59; /* path */
    GM_STACK_CHECK(&F, 7381u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tarq9lp8tdk6f gm_l60;
    gm_td0ept12e7q8b gm_l61;
    gm_t62ebbi2i5rkd gm_l62;
    gm_tppo2hmut88dq gm_l63;
    gm_td0ept12e7q8b gm_l64;
    gm_tppo2hmut88dq gm_l65;
    gm_t0jbubompi7qd gm_l66;
    gm_t7eae7gj5k2n2 gm_l67;
    gm_td0ept12e7q8b gm_l68;
    gm_tppo2hmut88dq gm_l69;
    gm_tppo2hmut88dq gm_l70;
    gm_thf5kr0is9u9i gm_l71;
    gm_td0ept12e7q8b gm_l72;
    gm_tih6h4avv5nrb gm_l73;
    gm_tih6h4avv5nrb gm_l74;
    gm_t934k1j7u70ct gm_l75;
    gm_td0ept12e7q8b gm_l76;
    gm_td0ept12e7q8b gm_l77;
    gm_td0ept12e7q8b gm_l78;
    gm_td0ept12e7q8b gm_l79;
    gm_td0ept12e7q8b gm_l80;
    gm_td0ept12e7q8b gm_l81;
    gm_t62ebbi2i5rkd gm_l82;
    gm_tppo2hmut88dq gm_l83;
    gm_td0ept12e7q8b gm_l84;
    gm_tiuq7k5hm0kak gm_l85;
    gm_tppo2hmut88dq gm_l86;
    gm_tppo2hmut88dq gm_l87;
    gm_tppo2hmut88dq gm_l88;
    gm_td0ept12e7q8b gm_l89;
    gm_td0ept12e7q8b gm_l90;
    gm_td0ept12e7q8b gm_l91;
    gm_td0ept12e7q8b gm_l92;
    gm_td0ept12e7q8b gm_l93;
    gm_td0ept12e7q8b gm_l94;
    gm_td0ept12e7q8b gm_l95;
    gm_td0ept12e7q8b gm_l96;
    gm_td0ept12e7q8b gm_l97;
    {
        gm_l5 = ((int64_t)-1LL);
        {
            {
                uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t48 = (t47 > ((uint64_t)0ULL));
                if (!t48) {
                    goto gm_lb2;
                }
                gm_t9qkh0rsooc8d t49 = gm_l2;
                gm_t9qkh0rsooc8d t50;
                GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)5ULL));
                gm_t9qkh0rsooc8d t51;
                GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)10ULL));
                gm_t9qkh0rsooc8d t52;
                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)18ULL));
                gm_t9qkh0rsooc8d t53;
                GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)11ULL));
                gm_t9qkh0rsooc8d t54;
                GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)12ULL));
                gm_t9qkh0rsooc8d t55;
                GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)13ULL));
                gm_t9qkh0rsooc8d t56;
                GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)14ULL));
                gm_t9qkh0rsooc8d t57;
                GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)15ULL));
                gm_t9qkh0rsooc8d t58;
                GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)21ULL));
                gm_t9qkh0rsooc8d t59;
                GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)22ULL));
                gm_t9qkh0rsooc8d t60;
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)23ULL));
                gm_t9qkh0rsooc8d t61;
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)24ULL));
                gm_t9qkh0rsooc8d t62;
                GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)25ULL));
                gm_t9qkh0rsooc8d t63;
                GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)26ULL));
                gm_t4qfn59m757do t64;
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 0), t50);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 1), t51);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 2), t52);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 3), t53);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 4), t54);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 5), t55);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 6), t56);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 7), t57);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 8), t58);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 9), t59);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 10), t60);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 11), t61);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 12), t62);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 13), t63);
                uint8_t t65 = 0;
                if (gm_eqtje7cegoml(((uint8_t *)&t64) + 0, ((uint8_t *)&t49))) t65 = 1;
                if (gm_eqtje7cegoml(((uint8_t *)&t64) + 1, ((uint8_t *)&t49))) t65 = 1;
                if (gm_eqtje7cegoml(((uint8_t *)&t64) + 2, ((uint8_t *)&t49))) t65 = 1;
                if (gm_eqtje7cegoml(((uint8_t *)&t64) + 3, ((uint8_t *)&t49))) t65 = 1;
                if (gm_eqtje7cegoml(((uint8_t *)&t64) + 4, ((uint8_t *)&t49))) t65 = 1;
                if (gm_eqtje7cegoml(((uint8_t *)&t64) + 5, ((uint8_t *)&t49))) t65 = 1;
                if (gm_eqtje7cegoml(((uint8_t *)&t64) + 6, ((uint8_t *)&t49))) t65 = 1;
                if (gm_eqtje7cegoml(((uint8_t *)&t64) + 7, ((uint8_t *)&t49))) t65 = 1;
                if (gm_eqtje7cegoml(((uint8_t *)&t64) + 8, ((uint8_t *)&t49))) t65 = 1;
                if (gm_eqtje7cegoml(((uint8_t *)&t64) + 9, ((uint8_t *)&t49))) t65 = 1;
                if (gm_eqtje7cegoml(((uint8_t *)&t64) + 10, ((uint8_t *)&t49))) t65 = 1;
                if (gm_eqtje7cegoml(((uint8_t *)&t64) + 11, ((uint8_t *)&t49))) t65 = 1;
                if (gm_eqtje7cegoml(((uint8_t *)&t64) + 12, ((uint8_t *)&t49))) t65 = 1;
                if (gm_eqtje7cegoml(((uint8_t *)&t64) + 13, ((uint8_t *)&t49))) t65 = 1;
                uint8_t t66 = (uint8_t)(!t65);
                if (!t66) {
                    goto gm_lb2;
                }
                void * t67 = gm_l0;
                void * t68 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                void * t70 = GM_LD(void *, (((uint8_t *)t68) + (uintptr_t)((uint64_t)0ULL) * 8));
                gm_t88rcucg1b7uk t71 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t70) + 56));
                void * t72 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t73, gm_srcn3jjc71a2bv3, 224, 36);
                gm_b16_8 t74 = GM_LD(gm_b16_8, (((uint8_t *)t72) + (uintptr_t)((uint64_t)0ULL) * 16));
                gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
                int64_t t76 = gm_f_sys_int_32e79ed(t67, GM_CONV(gm_csguankko4lmhd, t71), t75);
                gm_l5 = t76;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                {
                    uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t78 = (uint8_t)(t77 == ((uint8_t)5ULL));
                    if (!t78) {
                        goto gm_lb4;
                    }
                    {
                        void * t79 = gm_l0;
                        gm_tl874t2atnlh3 t80 = gm_l1;
                        void * t81 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t82, gm_srcn3jjc71a2bv3, 228, 41);
                        gm_b16_8 t83 = GM_LD(gm_b16_8, (((uint8_t *)t81) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
                        gm_f_sys_src_5svsr6i((void *)&gm_l61, (void *)NULL, cx, NULL, t79, t80, t84);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t85 = (uint8_t)!((((uint8_t *)&gm_l61))[0] != 0);
                    if (t85) {
                    } else {
                        gm_t76123gfet73g t86 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l61) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t86);
                        goto gm_fdone;
                    }
                    gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l61) + 8));
                    gm_l6 = t87;
                    void * t88 = gm_l0;
                    void * t89 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t90)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t90, gm_srcn3jjc71a2bv3, 229, 33);
                    gm_b16_8 t91 = GM_LD(gm_b16_8, (((uint8_t *)t89) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&t91));
                    unsigned __int128 t93 = gm_f_get_uint_bq8c4b7(t88, t92);
                    if (!((unsigned __int128)(t93) <= (((unsigned __int128)0ULL << 64) | 4294967295ULL))) gm_trap("integer conversion out of range", gm_srcn3jjc71a2bv3, 229, 22);
                    uint32_t t94 = (uint32_t)t93;
                    gm_l7 = t94;
                    uint32_t t95 = gm_l7;
                    uint8_t t96 = gm_f_sys_has_0sego5l(t95, ((uint32_t)1ULL));
                    uint32_t t97 = gm_l7;
                    uint8_t t98 = gm_f_sys_has_0sego5l(t97, ((uint32_t)2ULL));
                    uint32_t t99 = gm_l7;
                    uint8_t t100 = gm_f_sys_has_0sego5l(t99, ((uint32_t)4ULL));
                    uint32_t t101 = gm_l7;
                    uint8_t t102 = gm_f_sys_has_0sego5l(t101, ((uint32_t)8ULL));
                    uint32_t t103 = gm_l7;
                    uint8_t t104 = gm_f_sys_has_0sego5l(t103, ((uint32_t)16ULL));
                    uint32_t t105 = gm_l7;
                    uint8_t t106 = gm_f_sys_has_0sego5l(t105, ((uint32_t)32ULL));
                    gm_t4q2b5ibsrdik t107;
                    GM_ST(uint8_t, ((uint8_t *)&t107 + 0), t96);
                    GM_ST(uint8_t, ((uint8_t *)&t107 + 1), t98);
                    GM_ST(uint8_t, ((uint8_t *)&t107 + 2), t100);
                    GM_ST(uint8_t, ((uint8_t *)&t107 + 3), t102);
                    GM_ST(uint8_t, ((uint8_t *)&t107 + 4), t104);
                    GM_ST(uint8_t, ((uint8_t *)&t107 + 5), t106);
                    gm_l8 = t107;
                    gm_b16_8 t108 = gm_l6;
                    gm_t4q2b5ibsrdik t109 = gm_l8;
                    gm_node *pn110 = gm_find(cx, 2126215853);
                    if (!pn110) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 238, 18);
                    gm_t62ebbi2i5rkd t111;
                    t111 = ((gm_t62ebbi2i5rkd (*)(void *, gm_node *, gm_node *, gm_b16_8, gm_t4q2b5ibsrdik))pn110->clauses[0])(pn110->env, pn110->hctx, pn110, t108, t109);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l62 = t111;
                    uint8_t t112 = (uint8_t)!((((uint8_t *)&gm_l62))[0] != 0);
                    if (t112) {
                        gm_tm98ap4112hee t113 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)&gm_l62) + 8));
                        gm_l10 = t113;
                    } else {
                        gm_toe5fmr3vvf4d t114 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l62) + 8));
                        gm_l9 = t114;
                        gm_toe5fmr3vvf4d t115 = gm_l9;
                        int64_t t116 = gm_f_sys_code_cjtlfo1(t115);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t116);
                        goto gm_fdone;
                    }
                    void * t117 = gm_l0;
                    void * t118 = (void *)(((uint8_t *)t117) + 1336);
                    int64_t t119 = gm_f_sys_next_handle_r35ek81(t118);
                    gm_l11 = t119;
                    void * t120 = gm_l0;
                    void * t121 = (void *)(((uint8_t *)t120) + 1336);
                    int64_t t122 = gm_l11;
                    gm_tm98ap4112hee t123 = gm_l10;
                    gm_b0_1 t124 = gm_f_put_endcgjj((void *)NULL, cx, NULL, t121, t122, t123);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        int64_t t125 = gm_l11;
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t125);
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
            {
                {
                    uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t127 = (uint8_t)(t126 == ((uint8_t)6ULL));
                    if (!t127) {
                        goto gm_lb5;
                    }
                    void * t128 = gm_l0;
                    void * t129 = (void *)(((uint8_t *)t128) + 1336);
                    int64_t t130 = gm_l5;
                    gm_tppo2hmut88dq t131 = gm_f_remove_82qm8hc(t129, t130);
                    gm_l63 = t131;
                    uint8_t t132 = (uint8_t)((((uint8_t *)&gm_l63))[8] != 0);
                    if (t132) {
                        gm_tm98ap4112hee t133 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l63));
                        gm_l12 = t133;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    gm_tm98ap4112hee t134 = gm_l12;
                    gm_node *pn135 = gm_find(cx, 2126215853);
                    if (!pn135) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 245, 13);
                    gm_b0_1 t136;
                    t136 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn135->clauses[1])(pn135->env, pn135->hctx, pn135, t134);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                    ((uint8_t *)&gm_l60)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), ((int64_t)0LL));
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t138 = (uint8_t)(t137 == ((uint8_t)7ULL));
                    if (!t138) {
                        goto gm_lb6;
                    }
                    {
                        void * t139 = gm_l0;
                        gm_tl874t2atnlh3 t140 = gm_l1;
                        void * t141 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t142)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t142, gm_srcn3jjc71a2bv3, 249, 43);
                        gm_b16_8 t143 = GM_LD(gm_b16_8, (((uint8_t *)t141) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&t143));
                        gm_f_sys_dest_rtrb14h((void *)&gm_l64, (void *)NULL, cx, NULL, t139, t140, t144);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t145 = (uint8_t)!((((uint8_t *)&gm_l64))[0] != 0);
                    if (t145) {
                    } else {
                        gm_t76123gfet73g t146 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l64) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t146);
                        goto gm_fdone;
                    }
                    gm_b16_8 t147 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l64) + 8));
                    gm_l13 = t147;
                    void * t148 = GM_LD(void *, ((uint8_t *)&gm_l13));
                    uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                    void * t150 = gm_l0;
                    uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                    uint64_t t152 = gm_f_cut_ucc2k5s(t150, t151);
                    uint64_t t153 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t154 = (uintptr_t)t152;
                    if (t153 > t154 || t154 > (uintptr_t)t149) gm_trap_slice(t153, t154, t149, gm_srcn3jjc71a2bv3, 250, 20);
                    uint64_t t155 = ((uintptr_t)t152) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t156;
                    GM_ST(void *, (uint8_t *)&t156, (void *)(((uint8_t *)t148 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(t155));
                    gm_l14 = t156;
                    void * t157 = gm_l0;
                    void * t158 = (void *)(((uint8_t *)t157) + 1336);
                    int64_t t159 = gm_l5;
                    gm_tppo2hmut88dq t160 = gm_f_get_f2mbmm8(t158, t159);
                    gm_l65 = t160;
                    uint8_t t161 = (uint8_t)((((uint8_t *)&gm_l65))[8] != 0);
                    if (t161) {
                        gm_tm98ap4112hee t162 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l65));
                        gm_l15 = t162;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    void * t163 = gm_l0;
                    uint64_t t164 = GM_LD(uint64_t, ((((uint8_t *)t163) + 1680) + 8));
                    uint8_t t165 = (t164 > ((uint64_t)1ULL));
                    if (t165) {
                        {
                            void * t166 = gm_l0;
                            gm_tl874t2atnlh3 t167 = gm_l1;
                            gm_tm98ap4112hee t168 = gm_l15;
                            gm_b16_8 t169 = gm_l14;
                            gm_t3olsle24rveu t170;
                            GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t170 + 0), t168);
                            GM_ST(gm_b16_8, ((uint8_t *)&t170 + 8), t169);
                            gm_tnp3hpcm9uhoi t171;
                            GM_ST(uint8_t, (uint8_t *)&t171 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t171 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t171 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t171 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_t3olsle24rveu, ((uint8_t *)&t171 + 8), t170);
                            gm_f_on_host_thread_kmegc07((void *)&gm_l66, (void *)NULL, cx, NULL, t166, t167, &t171);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t172 = (uint8_t)!((((uint8_t *)&gm_l66))[0] != 0);
                        if (t172) {
                        } else {
                            gm_t76123gfet73g t173 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l66) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t173);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l67), (((uint8_t *)&gm_l66) + 8), 40);
                        }
                        {
                            gm_thf5kr0is9u9i t174 = GM_LD(gm_thf5kr0is9u9i, ((uint8_t *)&gm_l67));
                            int64_t t175 = gm_f_sys_count_50c5lcp(t174);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                            GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t175);
                            goto gm_fdone;
                        }
                    }
                    {
                        gm_tm98ap4112hee t176 = gm_l15;
                        gm_b16_8 t177 = gm_l14;
                        gm_node *pn178 = gm_find(cx, 2126215853);
                        if (!pn178) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 253, 23);
                        gm_thf5kr0is9u9i t179;
                        t179 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee, gm_b16_8))pn178->clauses[2])(pn178->env, pn178->hctx, pn178, t176, t177);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        int64_t t180 = gm_f_sys_count_50c5lcp(t179);
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t180);
                    }
                    goto gm_lb3;
                }
gm_lb6:;
            }
            {
                {
                    uint8_t t181 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t182 = (uint8_t)(t181 == ((uint8_t)8ULL));
                    if (!t182) {
                        goto gm_lb7;
                    }
                    {
                        void * t183 = gm_l0;
                        gm_tl874t2atnlh3 t184 = gm_l1;
                        void * t185 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t186)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t186, gm_srcn3jjc71a2bv3, 256, 42);
                        gm_b16_8 t187 = GM_LD(gm_b16_8, (((uint8_t *)t185) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&t187));
                        gm_f_sys_src_5svsr6i((void *)&gm_l68, (void *)NULL, cx, NULL, t183, t184, t188);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t189 = (uint8_t)!((((uint8_t *)&gm_l68))[0] != 0);
                    if (t189) {
                    } else {
                        gm_t76123gfet73g t190 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l68) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t190);
                        goto gm_fdone;
                    }
                    gm_b16_8 t191 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l68) + 8));
                    gm_l16 = t191;
                    void * t192 = GM_LD(void *, ((uint8_t *)&gm_l16));
                    uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                    void * t194 = gm_l0;
                    uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                    uint64_t t196 = gm_f_cut_ucc2k5s(t194, t195);
                    uint64_t t197 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t198 = (uintptr_t)t196;
                    if (t197 > t198 || t198 > (uintptr_t)t193) gm_trap_slice(t197, t198, t193, gm_srcn3jjc71a2bv3, 257, 21);
                    uint64_t t199 = ((uintptr_t)t196) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t200;
                    GM_ST(void *, (uint8_t *)&t200, (void *)(((uint8_t *)t192 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t200 + 8, (uintptr_t)(t199));
                    gm_l17 = t200;
                    void * t201 = gm_l0;
                    void * t202 = (void *)(((uint8_t *)t201) + 1336);
                    int64_t t203 = gm_l5;
                    gm_tppo2hmut88dq t204 = gm_f_get_f2mbmm8(t202, t203);
                    gm_l69 = t204;
                    uint8_t t205 = (uint8_t)((((uint8_t *)&gm_l69))[8] != 0);
                    if (t205) {
                        gm_tm98ap4112hee t206 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l69));
                        gm_l18 = t206;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    {
                        gm_tm98ap4112hee t207 = gm_l18;
                        gm_b16_8 t208 = gm_l17;
                        gm_node *pn209 = gm_find(cx, 2126215853);
                        if (!pn209) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 259, 23);
                        gm_thf5kr0is9u9i t210;
                        t210 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee, gm_b16_8))pn209->clauses[3])(pn209->env, pn209->hctx, pn209, t207, t208);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        int64_t t211 = gm_f_sys_count_50c5lcp(t210);
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t211);
                    }
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t213 = (uint8_t)(t212 == ((uint8_t)9ULL));
                    if (!t213) {
                        goto gm_lb8;
                    }
                    void * t214 = gm_l0;
                    void * t215 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t216)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t216, gm_srcn3jjc71a2bv3, 262, 31);
                    void * t217 = GM_LD(void *, (((uint8_t *)t215) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_t88rcucg1b7uk t218 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t217) + 56));
                    void * t219 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t220)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t220, gm_srcn3jjc71a2bv3, 262, 43);
                    gm_b16_8 t221 = GM_LD(gm_b16_8, (((uint8_t *)t219) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
                    int64_t t223 = gm_f_sys_int_32e79ed(t214, GM_CONV(gm_csguankko4lmhd, t218), t222);
                    gm_l19 = t223;
                    void * t224 = gm_l0;
                    void * t225 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t226, gm_srcn3jjc71a2bv3, 263, 34);
                    void * t227 = GM_LD(void *, (((uint8_t *)t225) + (uintptr_t)((uint64_t)2ULL) * 8));
                    gm_t88rcucg1b7uk t228 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t227) + 56));
                    void * t229 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t230)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t230, gm_srcn3jjc71a2bv3, 263, 46);
                    gm_b16_8 t231 = GM_LD(gm_b16_8, (((uint8_t *)t229) + (uintptr_t)((uint64_t)2ULL) * 16));
                    gm_b16_8 t232 = GM_LD(gm_b16_8, ((uint8_t *)&t231));
                    int64_t t233 = gm_f_sys_int_32e79ed(t224, GM_CONV(gm_csguankko4lmhd, t228), t232);
                    gm_l20 = t233;
                    void * t234 = gm_l0;
                    void * t235 = (void *)(((uint8_t *)t234) + 1336);
                    int64_t t236 = gm_l5;
                    gm_tppo2hmut88dq t237 = gm_f_get_f2mbmm8(t235, t236);
                    gm_l70 = t237;
                    uint8_t t238 = (uint8_t)((((uint8_t *)&gm_l70))[8] != 0);
                    if (t238) {
                        gm_tm98ap4112hee t239 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l70));
                        gm_l21 = t239;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    {
                        {
                            int64_t t240 = gm_l20;
                            uint8_t t241 = ((t240 == ((int64_t)0LL)));
                            if (!t241) {
                                goto gm_lb10;
                            }
                            int64_t t242 = gm_l19;
                            uint8_t t243 = (t242 < ((int64_t)0LL));
                            if (!t243) {
                                goto gm_lb10;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                            GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-8LL));
                            goto gm_fdone;
                        }
gm_lb10:;
                    }
gm_lb9:;
                    {
                        {
                            int64_t t244 = gm_l20;
                            uint8_t t245 = ((t244 == ((int64_t)0LL)));
                            if (!t245) {
                                goto gm_lb12;
                            }
                            gm_t9qkh0rsooc8d t246;
                            GM_ST(uint8_t, ((uint8_t *)&t246 + 0), ((uint8_t)0ULL));
                            gm_l22 = t246;
                            goto gm_lb11;
                        }
gm_lb12:;
                        {
                            int64_t t247 = gm_l20;
                            uint8_t t248 = ((t247 == ((int64_t)1LL)));
                            if (!t248) {
                                goto gm_lb13;
                            }
                            gm_t9qkh0rsooc8d t249;
                            GM_ST(uint8_t, ((uint8_t *)&t249 + 0), ((uint8_t)1ULL));
                            gm_l22 = t249;
                            goto gm_lb11;
                        }
gm_lb13:;
                        {
                            int64_t t250 = gm_l20;
                            uint8_t t251 = ((t250 == ((int64_t)2LL)));
                            if (!t251) {
                                goto gm_lb14;
                            }
                            gm_t9qkh0rsooc8d t252;
                            GM_ST(uint8_t, ((uint8_t *)&t252 + 0), ((uint8_t)2ULL));
                            gm_l22 = t252;
                            goto gm_lb11;
                        }
gm_lb14:;
                        {
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                            GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-8LL));
                            goto gm_fdone;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 266, 33);
                    }
gm_lb11:;
                    gm_tm98ap4112hee t253 = gm_l21;
                    int64_t t254 = gm_l19;
                    gm_t9qkh0rsooc8d t255 = gm_l22;
                    gm_node *pn256 = gm_find(cx, 2126215853);
                    if (!pn256) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 272, 20);
                    gm_thf5kr0is9u9i t257;
                    t257 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee, int64_t, gm_t9qkh0rsooc8d))pn256->clauses[4])(pn256->env, pn256->hctx, pn256, t253, t254, t255);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l71 = t257;
                    uint8_t t258 = (uint8_t)!((((uint8_t *)&gm_l71))[0] != 0);
                    if (t258) {
                        uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                        gm_l24 = t259;
                    } else {
                        gm_toe5fmr3vvf4d t260 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l71) + 8));
                        gm_l23 = t260;
                        gm_toe5fmr3vvf4d t261 = gm_l23;
                        int64_t t262 = gm_f_sys_code_cjtlfo1(t261);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t262);
                        goto gm_fdone;
                    }
                    uint64_t t263 = gm_l24;
                    int64_t t264;
                    memset(&t264, 0, sizeof t264); memcpy(&t264, ((uint8_t *)&t263), sizeof t264 < 8 ? sizeof t264 : 8);
                    GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                    ((uint8_t *)&gm_l60)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t264);
                    goto gm_lb3;
                }
gm_lb8:;
            }
            {
                {
                    {
                        {
                            uint8_t t265 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t266 = (uint8_t)(t265 == ((uint8_t)10ULL));
                            if (!t266) {
                                goto gm_lb18;
                            }
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            uint8_t t267 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t268 = (uint8_t)(t267 == ((uint8_t)18ULL));
                            if (!t268) {
                                goto gm_lb19;
                            }
                            goto gm_lb17;
                        }
gm_lb19:;
                        goto gm_lb16;
                    }
gm_lb17:;
                    {
                        void * t269 = gm_l0;
                        gm_tl874t2atnlh3 t270 = gm_l1;
                        void * t271 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t272)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t272, gm_srcn3jjc71a2bv3, 276, 41);
                        gm_b16_8 t273 = GM_LD(gm_b16_8, (((uint8_t *)t271) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t274 = GM_LD(gm_b16_8, ((uint8_t *)&t273));
                        gm_f_sys_src_5svsr6i((void *)&gm_l72, (void *)NULL, cx, NULL, t269, t270, t274);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t275 = (uint8_t)!((((uint8_t *)&gm_l72))[0] != 0);
                    if (t275) {
                    } else {
                        gm_t76123gfet73g t276 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l72) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t276);
                        goto gm_fdone;
                    }
                    gm_b16_8 t277 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l72) + 8));
                    gm_l25 = t277;
                    gm_t9qkh0rsooc8d t278 = gm_l2;
                    uint8_t t279 = GM_LD(uint8_t, (((uint8_t *)&t278) + 0));
                    uint8_t t280 = (uint8_t)((t279 == ((uint8_t)10ULL)));
                    gm_t9qkh0rsooc8d t281;
                    GM_ST(uint8_t, ((uint8_t *)&t281 + 0), ((uint8_t)10ULL));
                    if (t280) {
                        gm_b16_8 t282 = gm_l25;
                        gm_node *pn283 = gm_find(cx, 2126215853);
                        if (!pn283) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 277, 42);
                        gm_tih6h4avv5nrb t284;
                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn283->clauses[5])((void *)&t284, pn283->env, pn283->hctx, pn283, t282);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l73 = t284;
                    } else {
                        gm_b16_8 t285 = gm_l25;
                        gm_node *pn286 = gm_find(cx, 2126215853);
                        if (!pn286) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 277, 61);
                        gm_tih6h4avv5nrb t287;
                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn286->clauses[13])((void *)&t287, pn286->env, pn286->hctx, pn286, t285);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l73 = t287;
                    }
                    {
                        memmove(((uint8_t *)&gm_l74), ((uint8_t *)&gm_l73), 40);
                    }
                    uint8_t t288 = (uint8_t)!((((uint8_t *)&gm_l74))[0] != 0);
                    if (t288) {
                        memmove(((uint8_t *)&gm_l27), (((uint8_t *)&gm_l74) + 8), 32);
                    } else {
                        gm_toe5fmr3vvf4d t289 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l74) + 8));
                        gm_l26 = t289;
                        gm_toe5fmr3vvf4d t290 = gm_l26;
                        int64_t t291 = gm_f_sys_code_cjtlfo1(t290);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t291);
                        goto gm_fdone;
                    }
                    void * t292 = gm_l0;
                    void * t293 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t294 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t294)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t294, gm_srcn3jjc71a2bv3, 278, 33);
                    gm_b16_8 t295 = GM_LD(gm_b16_8, (((uint8_t *)t293) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t296 = GM_LD(gm_b16_8, ((uint8_t *)&t295));
                    gm_t2lqu8jsj511d t297 = gm_f_slice_parts_1se5hu4(t292, t296);
                    gm_l28 = t297;
                    uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                    uint64_t t299 = (t298 < ((uint64_t)4ULL) ? t298 : ((uint64_t)4ULL));
                    gm_l29 = t299;
                    {
                        void * t300 = gm_l0;
                        void * t301 = (void *)(((uint8_t *)t300) + 112);
                        uint64_t t302 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                        uint64_t t303 = gm_l29;
                        uint64_t r304; bool o305 = __builtin_mul_overflow(t303, ((uint64_t)8ULL), &r304);
                        if (o305) gm_trap("integer overflow in `*`", gm_srcn3jjc71a2bv3, 280, 46);
                        uint64_t t306 = r304;
                        gm_f_write_view_pebit6h((void *)&gm_l75, t301, t302, t306, ((uint64_t)8ULL));
                    }
                    uint8_t t307 = (uint8_t)!((((uint8_t *)&gm_l75))[0] != 0);
                    if (t307) {
                        gm_b16_8 t308 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l75) + 8));
                        gm_l31 = t308;
                    } else {
                        {
                            memmove(((uint8_t *)&F.l30), (((uint8_t *)&gm_l75) + 8), 40);
                        }
                        {
                            void * t309 = gm_l0;
                            gm_tl874t2atnlh3 t310 = gm_l1;
                            gm_t76123gfet73g t311;
                            gm_f_mem_trap_ecogko0((void *)&t311, (void *)NULL, cx, NULL, t309, t310, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l30)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t311);
                            goto gm_fdone;
                        }
                    }
                    {
                        uint64_t t312 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                        int64_t t313;
                        memset(&t313, 0, sizeof t313); memcpy(&t313, ((uint8_t *)&t312), sizeof t313 < 8 ? sizeof t313 : 8);
                        gm_t9qkh0rsooc8d t314 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l27) + 8));
                        int64_t t315 = gm_f_sys_kind_sjfdqbt(t314);
                        int64_t t316 = GM_LD(int64_t, (((uint8_t *)&gm_l27) + 16));
                        uint32_t t317 = GM_LD(uint32_t, (((uint8_t *)&gm_l27) + 24));
                        int64_t t318 = (int64_t)t317;
                        GM_ST(int64_t, ((uint8_t *)&gm_l32 + 0), t313);
                        GM_ST(int64_t, ((uint8_t *)&gm_l32 + 8), t315);
                        GM_ST(int64_t, ((uint8_t *)&gm_l32 + 16), t316);
                        GM_ST(int64_t, ((uint8_t *)&gm_l32 + 24), t318);
                    }
                    gm_l34 = ((uint64_t)0ULL);
                    uint64_t t319 = gm_l29;
                    uint64_t t320 = gm_f_us_cuv01fp(t319);
                    gm_l33 = t320;
                    {
                        {
                            uint64_t t321 = gm_l34;
                            uint64_t t322 = gm_l33;
                            uint8_t t323 = (t321 < t322);
                            if (!t323) {
                                goto gm_lb41;
                            }
                            uint64_t t324 = (uint64_t)((uint64_t)t322 - (uint64_t)((uint64_t)1ULL));
                            uint8_t t325 = (t324 <= ((uint64_t)2305843009213693951ULL));
                            if (!t325) {
                                goto gm_lb41;
                            }
                            uint64_t t326 = (uint64_t)((uint64_t)t324 + (uint64_t)((uint64_t)1ULL));
                            uint8_t t327 = (t326 >= t324);
                            if (!t327) {
                                goto gm_lb41;
                            }
                            uint8_t t328 = (t326 <= ((uint64_t)2305843009213693951ULL));
                            if (!t328) {
                                goto gm_lb41;
                            }
                            uint8_t t329 = (t324 < ((uint64_t)4ULL));
                            if (!t329) {
                                goto gm_lb41;
                            }
                            for (;;) {
                                uint64_t t330 = gm_l34;
                                uint64_t t331 = gm_l33;
                                uint8_t t332 = (t330 < t331);
                                if (!t332) {
                                    goto gm_lb20;
                                }
                                {
                                    {
                                        {
                                            uint64_t t333 = gm_l34;
                                            gm_l35 = t333;
                                            void * t334 = gm_l0;
                                            void * t335 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                            uint64_t t336 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                            uint64_t t337 = gm_l35;
                                            uint64_t t338 = (uint64_t)((uint64_t)t337 * (uint64_t)((uint64_t)8ULL));
                                            uint64_t t339 = gm_l35;
                                            uint64_t t340 = (uint64_t)((uint64_t)t339 + (uint64_t)((uint64_t)1ULL));
                                            uint64_t t341 = (uint64_t)((uint64_t)t340 * (uint64_t)((uint64_t)8ULL));
                                            uint64_t t342 = (uintptr_t)t338;
                                            uint64_t t343 = (uintptr_t)t341;
                                            if (t342 > t343 || t343 > (uintptr_t)t336) gm_trap_slice(t342, t343, t336, gm_srcn3jjc71a2bv3, 282, 48);
                                            uint64_t t344 = ((uintptr_t)t341) - (uintptr_t)t338;
                                            gm_b16_8 t345;
                                            GM_ST(void *, (uint8_t *)&t345, (void *)(((uint8_t *)t335 + (uintptr_t)t338 * 1)));
                                            GM_ST(uintptr_t, (uint8_t *)&t345 + 8, (uintptr_t)(t344));
                                            uint64_t t346 = gm_l35;
                                            int64_t t347 = GM_LD(int64_t, (((uint8_t *)&gm_l32) + (uintptr_t)t346 * 8));
                                            uint64_t t348;
                                            memset(&t348, 0, sizeof t348); memcpy(&t348, ((uint8_t *)&t347), sizeof t348 < 8 ? sizeof t348 : 8);
                                            unsigned __int128 t349 = (unsigned __int128)t348;
                                            gm_f_put_uint_cddin99(t334, t345, t349);
                                            goto gm_lb43;
                                        }
gm_lb44:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 282, 13);
                                    }
gm_lb43:;
                                }
gm_lb42:;
                                uint64_t t350 = gm_l34;
                                uint64_t t351 = (uint64_t)((uint64_t)t350 + (uint64_t)((uint64_t)1ULL));
                                gm_l34 = t351;
                            }
                        }
gm_lb41:;
                        for (;;) {
                            uint64_t t352 = gm_l34;
                            uint64_t t353 = gm_l33;
                            uint8_t t354 = (t352 < t353);
                            if (!t354) {
                                goto gm_lb20;
                            }
                            {
                                {
                                    {
                                        uint64_t t355 = gm_l34;
                                        gm_l35 = t355;
                                        void * t356 = gm_l0;
                                        void * t357 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                        uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                        uint64_t t359 = gm_l35;
                                        uint64_t r360; bool o361 = __builtin_mul_overflow(t359, ((uint64_t)8ULL), &r360);
                                        if (o361) gm_trap("integer overflow in `*`", gm_srcn3jjc71a2bv3, 282, 53);
                                        uint64_t t362 = r360;
                                        uint64_t t363 = gm_l35;
                                        uint64_t r364; bool o365 = __builtin_add_overflow(t363, ((uint64_t)1ULL), &r364);
                                        if (o365) gm_trap("integer overflow in `+`", gm_srcn3jjc71a2bv3, 282, 61);
                                        uint64_t t366 = r364;
                                        uint64_t r367; bool o368 = __builtin_mul_overflow(t366, ((uint64_t)8ULL), &r367);
                                        if (o368) gm_trap("integer overflow in `*`", gm_srcn3jjc71a2bv3, 282, 60);
                                        uint64_t t369 = r367;
                                        uint64_t t370 = (uintptr_t)t362;
                                        uint64_t t371 = (uintptr_t)t369;
                                        if (t370 > t371 || t371 > (uintptr_t)t358) gm_trap_slice(t370, t371, t358, gm_srcn3jjc71a2bv3, 282, 48);
                                        uint64_t t372 = ((uintptr_t)t369) - (uintptr_t)t362;
                                        gm_b16_8 t373;
                                        GM_ST(void *, (uint8_t *)&t373, (void *)(((uint8_t *)t357 + (uintptr_t)t362 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t373 + 8, (uintptr_t)(t372));
                                        uint64_t t374 = gm_l35;
                                        if ((uintptr_t)t374 >= (uintptr_t)(((uint64_t)4ULL))) gm_trap_index((uintptr_t)t374, ((uint64_t)4ULL), gm_srcn3jjc71a2bv3, 282, 79);
                                        int64_t t375 = GM_LD(int64_t, (((uint8_t *)&gm_l32) + (uintptr_t)t374 * 8));
                                        uint64_t t376;
                                        memset(&t376, 0, sizeof t376); memcpy(&t376, ((uint8_t *)&t375), sizeof t376 < 8 ? sizeof t376 : 8);
                                        unsigned __int128 t377 = (unsigned __int128)t376;
                                        gm_f_put_uint_cddin99(t356, t373, t377);
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 282, 13);
                                }
gm_lb23:;
                            }
gm_lb22:;
                            uint64_t t378 = gm_l34;
                            uint64_t t379 = (uint64_t)((uint64_t)t378 + (uint64_t)((uint64_t)1ULL));
                            gm_l34 = t379;
                        }
                    }
gm_lb20:;
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), ((int64_t)0LL));
                    }
                    goto gm_lb3;
                }
gm_lb16:;
            }
            {
                {
                    uint8_t t380 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t381 = (uint8_t)(t380 == ((uint8_t)11ULL));
                    if (!t381) {
                        goto gm_lb25;
                    }
                    {
                        void * t382 = gm_l0;
                        gm_tl874t2atnlh3 t383 = gm_l1;
                        void * t384 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t385 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t385)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t385, gm_srcn3jjc71a2bv3, 285, 61);
                        gm_b16_8 t386 = GM_LD(gm_b16_8, (((uint8_t *)t384) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t387 = GM_LD(gm_b16_8, ((uint8_t *)&t386));
                        gm_f_sys_src_5svsr6i((void *)&gm_l76, (void *)NULL, cx, NULL, t382, t383, t387);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t388 = (uint8_t)!((((uint8_t *)&gm_l76))[0] != 0);
                    if (t388) {
                    } else {
                        gm_t76123gfet73g t389 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l76) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t389);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t390 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l76) + 8));
                        gm_node *pn391 = gm_find(cx, 2126215853);
                        if (!pn391) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 285, 31);
                        gm_ttln0d0hd70en t392;
                        t392 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_b16_8))pn391->clauses[6])(pn391->env, pn391->hctx, pn391, t390);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        int64_t t393 = gm_f_sys_unit_nrsqciq(t392);
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t393);
                    }
                    goto gm_lb3;
                }
gm_lb25:;
                {
                    uint8_t t394 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t395 = (uint8_t)(t394 == ((uint8_t)12ULL));
                    if (!t395) {
                        goto gm_lb26;
                    }
                    {
                        void * t396 = gm_l0;
                        gm_tl874t2atnlh3 t397 = gm_l1;
                        void * t398 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t399 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t399)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t399, gm_srcn3jjc71a2bv3, 287, 41);
                        gm_b16_8 t400 = GM_LD(gm_b16_8, (((uint8_t *)t398) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t401 = GM_LD(gm_b16_8, ((uint8_t *)&t400));
                        gm_f_sys_src_5svsr6i((void *)&gm_l77, (void *)NULL, cx, NULL, t396, t397, t401);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t402 = (uint8_t)!((((uint8_t *)&gm_l77))[0] != 0);
                    if (t402) {
                    } else {
                        gm_t76123gfet73g t403 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l77) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t403);
                        goto gm_fdone;
                    }
                    gm_b16_8 t404 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l77) + 8));
                    gm_l36 = t404;
                    {
                        void * t405 = gm_l0;
                        gm_tl874t2atnlh3 t406 = gm_l1;
                        void * t407 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t408 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t408)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t408, gm_srcn3jjc71a2bv3, 288, 39);
                        gm_b16_8 t409 = GM_LD(gm_b16_8, (((uint8_t *)t407) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t410 = GM_LD(gm_b16_8, ((uint8_t *)&t409));
                        gm_f_sys_src_5svsr6i((void *)&gm_l78, (void *)NULL, cx, NULL, t405, t406, t410);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t411 = (uint8_t)!((((uint8_t *)&gm_l78))[0] != 0);
                    if (t411) {
                    } else {
                        gm_t76123gfet73g t412 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l78) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t412);
                        goto gm_fdone;
                    }
                    gm_b16_8 t413 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l78) + 8));
                    gm_l37 = t413;
                    {
                        gm_b16_8 t414 = gm_l36;
                        gm_b16_8 t415 = gm_l37;
                        gm_node *pn416 = gm_find(cx, 2126215853);
                        if (!pn416) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 289, 22);
                        gm_ttln0d0hd70en t417;
                        t417 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_b16_8, gm_b16_8))pn416->clauses[7])(pn416->env, pn416->hctx, pn416, t414, t415);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        int64_t t418 = gm_f_sys_unit_nrsqciq(t417);
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t418);
                    }
                    goto gm_lb3;
                }
gm_lb26:;
            }
            {
                {
                    uint8_t t419 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t420 = (uint8_t)(t419 == ((uint8_t)13ULL));
                    if (!t420) {
                        goto gm_lb27;
                    }
                    {
                        void * t421 = gm_l0;
                        gm_tl874t2atnlh3 t422 = gm_l1;
                        void * t423 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t424 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t424)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t424, gm_srcn3jjc71a2bv3, 291, 64);
                        gm_b16_8 t425 = GM_LD(gm_b16_8, (((uint8_t *)t423) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t426 = GM_LD(gm_b16_8, ((uint8_t *)&t425));
                        gm_f_sys_src_5svsr6i((void *)&gm_l79, (void *)NULL, cx, NULL, t421, t422, t426);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t427 = (uint8_t)!((((uint8_t *)&gm_l79))[0] != 0);
                    if (t427) {
                    } else {
                        gm_t76123gfet73g t428 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l79) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t428);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t429 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l79) + 8));
                        gm_node *pn430 = gm_find(cx, 2126215853);
                        if (!pn430) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 291, 32);
                        gm_ttln0d0hd70en t431;
                        t431 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_b16_8))pn430->clauses[8])(pn430->env, pn430->hctx, pn430, t429);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        int64_t t432 = gm_f_sys_unit_nrsqciq(t431);
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t432);
                    }
                    goto gm_lb3;
                }
gm_lb27:;
                {
                    uint8_t t433 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t434 = (uint8_t)(t433 == ((uint8_t)14ULL));
                    if (!t434) {
                        goto gm_lb28;
                    }
                    {
                        void * t435 = gm_l0;
                        gm_tl874t2atnlh3 t436 = gm_l1;
                        void * t437 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t438 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t438)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t438, gm_srcn3jjc71a2bv3, 292, 68);
                        gm_b16_8 t439 = GM_LD(gm_b16_8, (((uint8_t *)t437) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t440 = GM_LD(gm_b16_8, ((uint8_t *)&t439));
                        gm_f_sys_src_5svsr6i((void *)&gm_l80, (void *)NULL, cx, NULL, t435, t436, t440);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t441 = (uint8_t)!((((uint8_t *)&gm_l80))[0] != 0);
                    if (t441) {
                    } else {
                        gm_t76123gfet73g t442 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l80) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t442);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t443 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l80) + 8));
                        gm_node *pn444 = gm_find(cx, 2126215853);
                        if (!pn444) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 292, 34);
                        gm_ttln0d0hd70en t445;
                        t445 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_b16_8))pn444->clauses[9])(pn444->env, pn444->hctx, pn444, t443);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        int64_t t446 = gm_f_sys_unit_nrsqciq(t445);
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t446);
                    }
                    goto gm_lb3;
                }
gm_lb28:;
                {
                    uint8_t t447 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t448 = (uint8_t)(t447 == ((uint8_t)15ULL));
                    if (!t448) {
                        goto gm_lb29;
                    }
                    {
                        void * t449 = gm_l0;
                        gm_tl874t2atnlh3 t450 = gm_l1;
                        void * t451 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t452 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t452)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t452, gm_srcn3jjc71a2bv3, 294, 41);
                        gm_b16_8 t453 = GM_LD(gm_b16_8, (((uint8_t *)t451) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t454 = GM_LD(gm_b16_8, ((uint8_t *)&t453));
                        gm_f_sys_src_5svsr6i((void *)&gm_l81, (void *)NULL, cx, NULL, t449, t450, t454);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t455 = (uint8_t)!((((uint8_t *)&gm_l81))[0] != 0);
                    if (t455) {
                    } else {
                        gm_t76123gfet73g t456 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l81) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t456);
                        goto gm_fdone;
                    }
                    gm_b16_8 t457 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l81) + 8));
                    gm_l38 = t457;
                    gm_b16_8 t458 = gm_l38;
                    gm_node *pn459 = gm_find(cx, 2126215853);
                    if (!pn459) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 295, 18);
                    gm_t62ebbi2i5rkd t460;
                    t460 = ((gm_t62ebbi2i5rkd (*)(void *, gm_node *, gm_node *, gm_b16_8))pn459->clauses[10])(pn459->env, pn459->hctx, pn459, t458);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l82 = t460;
                    uint8_t t461 = (uint8_t)!((((uint8_t *)&gm_l82))[0] != 0);
                    if (t461) {
                        gm_tm98ap4112hee t462 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)&gm_l82) + 8));
                        gm_l40 = t462;
                    } else {
                        gm_toe5fmr3vvf4d t463 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l82) + 8));
                        gm_l39 = t463;
                        gm_toe5fmr3vvf4d t464 = gm_l39;
                        int64_t t465 = gm_f_sys_code_cjtlfo1(t464);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t465);
                        goto gm_fdone;
                    }
                    void * t466 = gm_l0;
                    void * t467 = (void *)(((uint8_t *)t466) + 1336);
                    int64_t t468 = gm_f_sys_next_handle_r35ek81(t467);
                    gm_l41 = t468;
                    void * t469 = gm_l0;
                    void * t470 = (void *)((((uint8_t *)t469) + 1336) + 64);
                    int64_t t471 = gm_l41;
                    gm_tm98ap4112hee t472 = gm_l40;
                    gm_b0_1 t473 = gm_f_put_0c6jnkb((void *)NULL, cx, NULL, t470, t471, t472);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        int64_t t474 = gm_l41;
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t474);
                    }
                    goto gm_lb3;
                }
gm_lb29:;
            }
            {
                {
                    uint8_t t475 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t476 = (uint8_t)(t475 == ((uint8_t)16ULL));
                    if (!t476) {
                        goto gm_lb30;
                    }
                    void * t477 = gm_l0;
                    void * t478 = (void *)((((uint8_t *)t477) + 1336) + 64);
                    int64_t t479 = gm_l5;
                    gm_tppo2hmut88dq t480 = gm_f_get_v07up09(t478, t479);
                    gm_l83 = t480;
                    uint8_t t481 = (uint8_t)((((uint8_t *)&gm_l83))[8] != 0);
                    if (t481) {
                        gm_tm98ap4112hee t482 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l83));
                        gm_l42 = t482;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    {
                        void * t483 = gm_l0;
                        gm_tl874t2atnlh3 t484 = gm_l1;
                        void * t485 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t486 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t486)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t486, gm_srcn3jjc71a2bv3, 302, 41);
                        gm_b16_8 t487 = GM_LD(gm_b16_8, (((uint8_t *)t485) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t488 = GM_LD(gm_b16_8, ((uint8_t *)&t487));
                        gm_f_sys_dest_rtrb14h((void *)&gm_l84, (void *)NULL, cx, NULL, t483, t484, t488);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t489 = (uint8_t)!((((uint8_t *)&gm_l84))[0] != 0);
                    if (t489) {
                    } else {
                        gm_t76123gfet73g t490 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l84) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t490);
                        goto gm_fdone;
                    }
                    gm_b16_8 t491 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l84) + 8));
                    gm_l43 = t491;
                    {
                        gm_tm98ap4112hee t492 = gm_l42;
                        gm_b16_8 t493 = gm_l43;
                        gm_node *pn494 = gm_find(cx, 2126215853);
                        if (!pn494) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 303, 21);
                        gm_tiuq7k5hm0kak t495;
                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_tm98ap4112hee, gm_b16_8))pn494->clauses[11])((void *)&t495, pn494->env, pn494->hctx, pn494, t492, t493);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l85 = t495;
                    }
                    uint8_t t496 = (uint8_t)!((((uint8_t *)&gm_l85))[0] != 0);
                    if (t496) {
                        memmove(((uint8_t *)&gm_l45), (((uint8_t *)&gm_l85) + 8), 24);
                    } else {
                        gm_toe5fmr3vvf4d t497 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l85) + 8));
                        gm_l44 = t497;
                        gm_toe5fmr3vvf4d t498 = gm_l44;
                        int64_t t499 = gm_f_sys_code_cjtlfo1(t498);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t499);
                        goto gm_fdone;
                    }
                    uint8_t t500 = (uint8_t)((((uint8_t *)&gm_l45))[16] != 0);
                    if (t500) {
                        gm_t617vr72bd7b3 t501 = GM_LD(gm_t617vr72bd7b3, ((uint8_t *)&gm_l45));
                        gm_l46 = t501;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)0LL));
                        goto gm_fdone;
                    }
                    {
                        uint64_t t502 = GM_LD(uint64_t, ((uint8_t *)&gm_l46));
                        int64_t t503 = (int64_t)t502;
                        gm_t9qkh0rsooc8d t504 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l46) + 8));
                        int64_t t505 = gm_f_sys_kind_sjfdqbt(t504);
                        unsigned __int128 n506 = (unsigned __int128)((uint64_t)32ULL);
                        if (n506 >= 64) gm_trap_shift((uint64_t)n506, "i64", gm_srcn3jjc71a2bv3, 305, 36);
                        int64_t r507 = (int64_t)((uint64_t)t505 << (int)n506);
                        bool o508 = (int64_t)(r507 >> (int)n506) != t505;
                        if (o508) gm_trap("integer overflow in `<<`", gm_srcn3jjc71a2bv3, 305, 36);
                        int64_t t509 = r507;
                        int64_t r510; bool o511 = __builtin_add_overflow(t503, t509, &r510);
                        if (o511) gm_trap("integer overflow in `+`", gm_srcn3jjc71a2bv3, 305, 13);
                        int64_t t512 = r510;
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t512);
                    }
                    goto gm_lb3;
                }
gm_lb30:;
                {
                    uint8_t t513 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t514 = (uint8_t)(t513 == ((uint8_t)17ULL));
                    if (!t514) {
                        goto gm_lb31;
                    }
                    void * t515 = gm_l0;
                    void * t516 = (void *)((((uint8_t *)t515) + 1336) + 64);
                    int64_t t517 = gm_l5;
                    gm_tppo2hmut88dq t518 = gm_f_remove_20jm5n8(t516, t517);
                    gm_l86 = t518;
                    uint8_t t519 = (uint8_t)((((uint8_t *)&gm_l86))[8] != 0);
                    if (t519) {
                        gm_tm98ap4112hee t520 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l86));
                        gm_l47 = t520;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    gm_tm98ap4112hee t521 = gm_l47;
                    gm_node *pn522 = gm_find(cx, 2126215853);
                    if (!pn522) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 309, 13);
                    gm_b0_1 t523;
                    t523 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn522->clauses[12])(pn522->env, pn522->hctx, pn522, t521);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                    ((uint8_t *)&gm_l60)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), ((int64_t)0LL));
                    goto gm_lb3;
                }
gm_lb31:;
            }
            {
                {
                    uint8_t t524 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t525 = (uint8_t)(t524 == ((uint8_t)19ULL));
                    if (!t525) {
                        goto gm_lb32;
                    }
                    void * t526 = gm_l0;
                    void * t527 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t528 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t528)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t528, gm_srcn3jjc71a2bv3, 313, 32);
                    gm_b16_8 t529 = GM_LD(gm_b16_8, (((uint8_t *)t527) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t530 = GM_LD(gm_b16_8, ((uint8_t *)&t529));
                    unsigned __int128 t531 = gm_f_get_uint_bq8c4b7(t526, t530);
                    if (!((unsigned __int128)(t531) <= (((unsigned __int128)0ULL << 64) | 18446744073709551615ULL))) gm_trap("integer conversion out of range", gm_srcn3jjc71a2bv3, 313, 21);
                    uint64_t t532 = (uint64_t)t531;
                    gm_l48 = t532;
                    void * t533 = gm_l0;
                    void * t534 = (void *)(((uint8_t *)t533) + 1336);
                    int64_t t535 = gm_l5;
                    gm_tppo2hmut88dq t536 = gm_f_get_f2mbmm8(t534, t535);
                    gm_l87 = t536;
                    uint8_t t537 = (uint8_t)((((uint8_t *)&gm_l87))[8] != 0);
                    if (t537) {
                        gm_tm98ap4112hee t538 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l87));
                        gm_l49 = t538;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    gm_tm98ap4112hee t539 = gm_l49;
                    uint64_t t540 = gm_l48;
                    gm_node *pn541 = gm_find(cx, 2126215853);
                    if (!pn541) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 315, 22);
                    gm_ttln0d0hd70en t542;
                    t542 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee, uint64_t))pn541->clauses[14])(pn541->env, pn541->hctx, pn541, t539, t540);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    int64_t t543 = gm_f_sys_unit_nrsqciq(t542);
                    GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                    ((uint8_t *)&gm_l60)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t543);
                    goto gm_lb3;
                }
gm_lb32:;
                {
                    uint8_t t544 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t545 = (uint8_t)(t544 == ((uint8_t)20ULL));
                    if (!t545) {
                        goto gm_lb33;
                    }
                    void * t546 = gm_l0;
                    void * t547 = (void *)(((uint8_t *)t546) + 1336);
                    int64_t t548 = gm_l5;
                    gm_tppo2hmut88dq t549 = gm_f_get_f2mbmm8(t547, t548);
                    gm_l88 = t549;
                    uint8_t t550 = (uint8_t)((((uint8_t *)&gm_l88))[8] != 0);
                    if (t550) {
                        gm_tm98ap4112hee t551 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l88));
                        gm_l50 = t551;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    gm_tm98ap4112hee t552 = gm_l50;
                    gm_node *pn553 = gm_find(cx, 2126215853);
                    if (!pn553) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 319, 22);
                    gm_ttln0d0hd70en t554;
                    t554 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn553->clauses[15])(pn553->env, pn553->hctx, pn553, t552);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    int64_t t555 = gm_f_sys_unit_nrsqciq(t554);
                    GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                    ((uint8_t *)&gm_l60)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t555);
                    goto gm_lb3;
                }
gm_lb33:;
                {
                    uint8_t t556 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t557 = (uint8_t)(t556 == ((uint8_t)21ULL));
                    if (!t557) {
                        goto gm_lb34;
                    }
                    {
                        void * t558 = gm_l0;
                        gm_tl874t2atnlh3 t559 = gm_l1;
                        void * t560 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t561 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t561)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t561, gm_srcn3jjc71a2bv3, 322, 41);
                        gm_b16_8 t562 = GM_LD(gm_b16_8, (((uint8_t *)t560) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t563 = GM_LD(gm_b16_8, ((uint8_t *)&t562));
                        gm_f_sys_dest_rtrb14h((void *)&gm_l89, (void *)NULL, cx, NULL, t558, t559, t563);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t564 = (uint8_t)!((((uint8_t *)&gm_l89))[0] != 0);
                    if (t564) {
                    } else {
                        gm_t76123gfet73g t565 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l89) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t565);
                        goto gm_fdone;
                    }
                    gm_b16_8 t566 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l89) + 8));
                    gm_l51 = t566;
                    {
                        gm_b16_8 t567 = gm_l51;
                        gm_node *pn568 = gm_find(cx, 2126215853);
                        if (!pn568) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 323, 23);
                        gm_thf5kr0is9u9i t569;
                        t569 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_b16_8))pn568->clauses[16])(pn568->env, pn568->hctx, pn568, t567);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        int64_t t570 = gm_f_sys_count_50c5lcp(t569);
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t570);
                    }
                    goto gm_lb3;
                }
gm_lb34:;
            }
            {
                {
                    uint8_t t571 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t572 = (uint8_t)(t571 == ((uint8_t)22ULL));
                    if (!t572) {
                        goto gm_lb35;
                    }
                    {
                        void * t573 = gm_l0;
                        gm_tl874t2atnlh3 t574 = gm_l1;
                        void * t575 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t576 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t576)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t576, gm_srcn3jjc71a2bv3, 326, 41);
                        gm_b16_8 t577 = GM_LD(gm_b16_8, (((uint8_t *)t575) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t578 = GM_LD(gm_b16_8, ((uint8_t *)&t577));
                        gm_f_sys_src_5svsr6i((void *)&gm_l90, (void *)NULL, cx, NULL, t573, t574, t578);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t579 = (uint8_t)!((((uint8_t *)&gm_l90))[0] != 0);
                    if (t579) {
                    } else {
                        gm_t76123gfet73g t580 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l90) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t580);
                        goto gm_fdone;
                    }
                    gm_b16_8 t581 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l90) + 8));
                    gm_l52 = t581;
                    {
                        void * t582 = gm_l0;
                        gm_tl874t2atnlh3 t583 = gm_l1;
                        void * t584 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t585 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t585)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t585, gm_srcn3jjc71a2bv3, 327, 41);
                        gm_b16_8 t586 = GM_LD(gm_b16_8, (((uint8_t *)t584) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t587 = GM_LD(gm_b16_8, ((uint8_t *)&t586));
                        gm_f_sys_dest_rtrb14h((void *)&gm_l91, (void *)NULL, cx, NULL, t582, t583, t587);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t588 = (uint8_t)!((((uint8_t *)&gm_l91))[0] != 0);
                    if (t588) {
                    } else {
                        gm_t76123gfet73g t589 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l91) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t589);
                        goto gm_fdone;
                    }
                    gm_b16_8 t590 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l91) + 8));
                    gm_l53 = t590;
                    {
                        gm_b16_8 t591 = gm_l52;
                        gm_b16_8 t592 = gm_l53;
                        gm_node *pn593 = gm_find(cx, 2126215853);
                        if (!pn593) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 328, 23);
                        gm_thf5kr0is9u9i t594;
                        t594 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_b16_8, gm_b16_8))pn593->clauses[17])(pn593->env, pn593->hctx, pn593, t591, t592);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        int64_t t595 = gm_f_sys_count_50c5lcp(t594);
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t595);
                    }
                    goto gm_lb3;
                }
gm_lb35:;
                {
                    uint8_t t596 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t597 = (uint8_t)(t596 == ((uint8_t)23ULL));
                    if (!t597) {
                        goto gm_lb36;
                    }
                    {
                        void * t598 = gm_l0;
                        gm_tl874t2atnlh3 t599 = gm_l1;
                        void * t600 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t601 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t601)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t601, gm_srcn3jjc71a2bv3, 331, 41);
                        gm_b16_8 t602 = GM_LD(gm_b16_8, (((uint8_t *)t600) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t603 = GM_LD(gm_b16_8, ((uint8_t *)&t602));
                        gm_f_sys_src_5svsr6i((void *)&gm_l92, (void *)NULL, cx, NULL, t598, t599, t603);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t604 = (uint8_t)!((((uint8_t *)&gm_l92))[0] != 0);
                    if (t604) {
                    } else {
                        gm_t76123gfet73g t605 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l92) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t605);
                        goto gm_fdone;
                    }
                    gm_b16_8 t606 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l92) + 8));
                    gm_l54 = t606;
                    {
                        void * t607 = gm_l0;
                        gm_tl874t2atnlh3 t608 = gm_l1;
                        void * t609 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t610 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t610)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t610, gm_srcn3jjc71a2bv3, 332, 41);
                        gm_b16_8 t611 = GM_LD(gm_b16_8, (((uint8_t *)t609) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t612 = GM_LD(gm_b16_8, ((uint8_t *)&t611));
                        gm_f_sys_dest_rtrb14h((void *)&gm_l93, (void *)NULL, cx, NULL, t607, t608, t612);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t613 = (uint8_t)!((((uint8_t *)&gm_l93))[0] != 0);
                    if (t613) {
                    } else {
                        gm_t76123gfet73g t614 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l93) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t614);
                        goto gm_fdone;
                    }
                    gm_b16_8 t615 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l93) + 8));
                    gm_l55 = t615;
                    {
                        gm_b16_8 t616 = gm_l54;
                        gm_b16_8 t617 = gm_l55;
                        gm_node *pn618 = gm_find(cx, 2126215853);
                        if (!pn618) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 333, 23);
                        gm_thf5kr0is9u9i t619;
                        t619 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_b16_8, gm_b16_8))pn618->clauses[18])(pn618->env, pn618->hctx, pn618, t616, t617);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        int64_t t620 = gm_f_sys_count_50c5lcp(t619);
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t620);
                    }
                    goto gm_lb3;
                }
gm_lb36:;
            }
            {
                {
                    uint8_t t621 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t622 = (uint8_t)(t621 == ((uint8_t)24ULL));
                    if (!t622) {
                        goto gm_lb37;
                    }
                    {
                        void * t623 = gm_l0;
                        gm_tl874t2atnlh3 t624 = gm_l1;
                        void * t625 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t626 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t626)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t626, gm_srcn3jjc71a2bv3, 336, 43);
                        gm_b16_8 t627 = GM_LD(gm_b16_8, (((uint8_t *)t625) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t628 = GM_LD(gm_b16_8, ((uint8_t *)&t627));
                        gm_f_sys_src_5svsr6i((void *)&gm_l94, (void *)NULL, cx, NULL, t623, t624, t628);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t629 = (uint8_t)!((((uint8_t *)&gm_l94))[0] != 0);
                    if (t629) {
                    } else {
                        gm_t76123gfet73g t630 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l94) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t630);
                        goto gm_fdone;
                    }
                    gm_b16_8 t631 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l94) + 8));
                    gm_l56 = t631;
                    {
                        void * t632 = gm_l0;
                        gm_tl874t2atnlh3 t633 = gm_l1;
                        void * t634 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t635 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t635)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t635, gm_srcn3jjc71a2bv3, 337, 41);
                        gm_b16_8 t636 = GM_LD(gm_b16_8, (((uint8_t *)t634) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t637 = GM_LD(gm_b16_8, ((uint8_t *)&t636));
                        gm_f_sys_src_5svsr6i((void *)&gm_l95, (void *)NULL, cx, NULL, t632, t633, t637);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t638 = (uint8_t)!((((uint8_t *)&gm_l95))[0] != 0);
                    if (t638) {
                    } else {
                        gm_t76123gfet73g t639 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l95) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t639);
                        goto gm_fdone;
                    }
                    gm_b16_8 t640 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l95) + 8));
                    gm_l57 = t640;
                    {
                        gm_b16_8 t641 = gm_l56;
                        gm_b16_8 t642 = gm_l57;
                        gm_node *pn643 = gm_find(cx, 2126215853);
                        if (!pn643) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 338, 22);
                        gm_ttln0d0hd70en t644;
                        t644 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_b16_8, gm_b16_8))pn643->clauses[19])(pn643->env, pn643->hctx, pn643, t641, t642);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        int64_t t645 = gm_f_sys_unit_nrsqciq(t644);
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t645);
                    }
                    goto gm_lb3;
                }
gm_lb37:;
                {
                    uint8_t t646 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t647 = (uint8_t)(t646 == ((uint8_t)25ULL));
                    if (!t647) {
                        goto gm_lb38;
                    }
                    {
                        void * t648 = gm_l0;
                        gm_tl874t2atnlh3 t649 = gm_l1;
                        void * t650 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t651 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t651)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t651, gm_srcn3jjc71a2bv3, 341, 41);
                        gm_b16_8 t652 = GM_LD(gm_b16_8, (((uint8_t *)t650) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t653 = GM_LD(gm_b16_8, ((uint8_t *)&t652));
                        gm_f_sys_src_5svsr6i((void *)&gm_l96, (void *)NULL, cx, NULL, t648, t649, t653);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t654 = (uint8_t)!((((uint8_t *)&gm_l96))[0] != 0);
                    if (t654) {
                    } else {
                        gm_t76123gfet73g t655 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l96) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t655);
                        goto gm_fdone;
                    }
                    gm_b16_8 t656 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l96) + 8));
                    gm_l58 = t656;
                    {
                        gm_b16_8 t657 = gm_l58;
                        void * t658 = gm_l0;
                        void * t659 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t660 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t660)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t660, gm_srcn3jjc71a2bv3, 342, 51);
                        gm_b16_8 t661 = GM_LD(gm_b16_8, (((uint8_t *)t659) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t662 = GM_LD(gm_b16_8, ((uint8_t *)&t661));
                        unsigned __int128 t663 = gm_f_get_uint_bq8c4b7(t658, t662);
                        if (!((unsigned __int128)(t663) <= (((unsigned __int128)0ULL << 64) | 4294967295ULL))) gm_trap("integer conversion out of range", gm_srcn3jjc71a2bv3, 342, 40);
                        uint32_t t664 = (uint32_t)t663;
                        gm_node *pn665 = gm_find(cx, 2126215853);
                        if (!pn665) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 342, 22);
                        gm_ttln0d0hd70en t666;
                        t666 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_b16_8, uint32_t))pn665->clauses[20])(pn665->env, pn665->hctx, pn665, t657, t664);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        int64_t t667 = gm_f_sys_unit_nrsqciq(t666);
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t667);
                    }
                    goto gm_lb3;
                }
gm_lb38:;
            }
            {
                {
                    uint8_t t668 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t669 = (uint8_t)(t668 == ((uint8_t)26ULL));
                    if (!t669) {
                        goto gm_lb39;
                    }
                    {
                        void * t670 = gm_l0;
                        gm_tl874t2atnlh3 t671 = gm_l1;
                        void * t672 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t673 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t673)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t673, gm_srcn3jjc71a2bv3, 345, 41);
                        gm_b16_8 t674 = GM_LD(gm_b16_8, (((uint8_t *)t672) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t675 = GM_LD(gm_b16_8, ((uint8_t *)&t674));
                        gm_f_sys_src_5svsr6i((void *)&gm_l97, (void *)NULL, cx, NULL, t670, t671, t675);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t676 = (uint8_t)!((((uint8_t *)&gm_l97))[0] != 0);
                    if (t676) {
                    } else {
                        gm_t76123gfet73g t677 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l97) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t677);
                        goto gm_fdone;
                    }
                    gm_b16_8 t678 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l97) + 8));
                    gm_l59 = t678;
                    {
                        gm_b16_8 t679 = gm_l59;
                        void * t680 = gm_l0;
                        void * t681 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t682 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t682)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t682, gm_srcn3jjc71a2bv3, 346, 55);
                        void * t683 = GM_LD(void *, (((uint8_t *)t681) + (uintptr_t)((uint64_t)1ULL) * 8));
                        gm_t88rcucg1b7uk t684 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t683) + 56));
                        void * t685 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t686 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t686)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t686, gm_srcn3jjc71a2bv3, 346, 67);
                        gm_b16_8 t687 = GM_LD(gm_b16_8, (((uint8_t *)t685) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t688 = GM_LD(gm_b16_8, ((uint8_t *)&t687));
                        int64_t t689 = gm_f_sys_int_32e79ed(t680, GM_CONV(gm_csguankko4lmhd, t684), t688);
                        gm_node *pn690 = gm_find(cx, 2126215853);
                        if (!pn690) gm_trap("no handler installed for effect `Fs`", gm_srcn3jjc71a2bv3, 346, 22);
                        gm_ttln0d0hd70en t691;
                        t691 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_b16_8, int64_t))pn690->clauses[21])(pn690->env, pn690->hctx, pn690, t679, t689);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        int64_t t692 = gm_f_sys_unit_nrsqciq(t691);
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l60 + 24, 0);
                        ((uint8_t *)&gm_l60)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l60 + 8), t692);
                    }
                    goto gm_lb3;
                }
gm_lb39:;
                {
                    {
                        void * t693 = gm_l0;
                        gm_tl874t2atnlh3 t694 = gm_l1;
                        gm_b16_8 t695;
                        GM_ST(void *, (uint8_t *)&t695, (void *)(gm_sqn7kgtu67hrg));
                        GM_ST(uintptr_t, (uint8_t *)&t695 + 8, (uintptr_t)(41));
                        gm_t76123gfet73g t696;
                        gm_f_trap_qh84l9d((void *)&t696, (void *)NULL, cx, NULL, t693, t694, t695);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l60 + 4, 0);
                        ((uint8_t *)&gm_l60)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l60 + 8), t696);
                    }
                    goto gm_lb3;
                }
gm_lb40:;
                gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 226, 5);
            }
        }
gm_lb3:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l60), 32);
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
extern __attribute__((aligned(4))) uint8_t gm_f_sys_has_0sego5l(uint32_t a0, uint32_t a1);
inline __attribute__((aligned(4))) int64_t gm_f_sys_int_32e79ed(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sys_int_32e79ed F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* b */
    __int128 gm_l3; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = a2;
    uint8_t gm_l4;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    unsigned __int128 t5 = gm_f_get_int_pg7p4gc(t2, GM_CONV(gm_csguankko4lmhd, t3), t4);
    __int128 t6;
    memset(&t6, 0, sizeof t6); memcpy(&t6, ((uint8_t *)&t5), sizeof t6 < 16 ? sizeof t6 : 16);
    gm_l3 = t6;
    __int128 t7 = gm_l3;
    uint8_t t8 = (t7 < ((__int128)(((unsigned __int128)18446744073709551615ULL << 64) | 9223372036854775808ULL)));
    if (t8) {
        gm_l4 = ((uint8_t)1);
    } else {
        __int128 t9 = gm_l3;
        uint8_t t10 = (t9 > ((__int128)(((unsigned __int128)0ULL << 64) | 9223372036854775807ULL)));
        gm_l4 = t10;
    }
    uint8_t t11 = gm_l4;
    if (t11) {
        F.ret = ((int64_t)-1LL);
        goto gm_fret;
    }
    __int128 t12 = gm_l3;
    if (!((__int128)(t12) >= ((__int128)(((unsigned __int128)18446744073709551615ULL << 64) | 9223372036854775808ULL)) && ((__int128)(t12) < 0 || (unsigned __int128)(t12) <= (((unsigned __int128)0ULL << 64) | 9223372036854775807ULL)))) gm_trap("integer conversion out of range", gm_srcn3jjc71a2bv3, 114, 5);
    int64_t t13 = (int64_t)t12;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int64_t gm_f_sys_kind_sjfdqbt(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sys_kind_sjfdqbt F;
    gm_t9qkh0rsooc8d gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 41u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t gm_l1;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)0ULL));
            if (!t8) {
                goto gm_lb2;
            }
            gm_l1 = ((int64_t)0LL);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)1ULL));
            if (!t10) {
                goto gm_lb3;
            }
            gm_l1 = ((int64_t)1LL);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)2ULL));
            if (!t12) {
                goto gm_lb4;
            }
            gm_l1 = ((int64_t)2LL);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)3ULL));
            if (!t14) {
                goto gm_lb5;
            }
            gm_l1 = ((int64_t)3LL);
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 94, 42);
    }
gm_lb1:;
    int64_t t15 = gm_l1;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_sys_net_aff7h5l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_sys_net_aff7h5l F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t9qkh0rsooc8d gm_l2; /* op */
    gm_b16_8 gm_l3; /* args */
    gm_b16_8 gm_l4; /* vals */
    int64_t gm_l5; /* h */
    gm_toe5fmr3vvf4d gm_l9; /* err */
    gm_tm98ap4112hee gm_l10; /* s */
    int64_t gm_l11; /* handle */
    gm_toe5fmr3vvf4d gm_l15; /* err */
    gm_tm98ap4112hee gm_l16; /* l */
    int64_t gm_l17; /* handle */
    gm_toe5fmr3vvf4d gm_l20; /* err */
    uint16_t gm_l21; /* port */
    gm_toe5fmr3vvf4d gm_l24; /* err */
    gm_tm98ap4112hee gm_l25; /* s */
    int64_t gm_l26; /* handle */
    gm_b16_8 gm_l27; /* whole */
    gm_b16_8 gm_l31; /* whole */
    uint64_t gm_l40; /* recv_ns */
    uint64_t gm_l41; /* send_ns */
    GM_STACK_CHECK(&F, 4145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tarq9lp8tdk6f gm_l49;
    gm_td0ept12e7q8b gm_l50;
    gm_toqti1ubjnfd1 gm_l51;
    gm_td0ept12e7q8b gm_l52;
    gm_tppo2hmut88dq gm_l53;
    gm_tppo2hmut88dq gm_l54;
    gm_toqti1ubjnfd1 gm_l55;
    gm_td0ept12e7q8b gm_l56;
    gm_tppo2hmut88dq gm_l57;
    gm_t0jbubompi7qd gm_l58;
    gm_t7eae7gj5k2n2 gm_l59;
    gm_td0ept12e7q8b gm_l60;
    gm_tppo2hmut88dq gm_l61;
    gm_t0jbubompi7qd gm_l62;
    gm_t7eae7gj5k2n2 gm_l63;
    gm_tppo2hmut88dq gm_l64;
    gm_tppo2hmut88dq gm_l65;
    int64_t gm_l66;
    gm_tppo2hmut88dq gm_l67;
    gm_tppo2hmut88dq gm_l68;
    gm_tppo2hmut88dq gm_l69;
    gm_td0ept12e7q8b gm_l70;
    {
        gm_l5 = ((int64_t)-1LL);
        gm_t9qkh0rsooc8d t22 = gm_l2;
        gm_t9qkh0rsooc8d t23;
        GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)27ULL));
        gm_t9qkh0rsooc8d t24;
        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)28ULL));
        gm_t0am46iohlpol t25;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t25 + 0), t23);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t25 + 1), t24);
        uint8_t t26 = 0;
        if (gm_eqtje7cegoml(((uint8_t *)&t25) + 0, ((uint8_t *)&t22))) t26 = 1;
        if (gm_eqtje7cegoml(((uint8_t *)&t25) + 1, ((uint8_t *)&t22))) t26 = 1;
        uint8_t t27 = (uint8_t)(!t26);
        if (t27) {
            void * t28 = gm_l0;
            void * t29 = GM_LD(void *, ((uint8_t *)&gm_l3));
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t30, gm_srcn3jjc71a2bv3, 355, 61);
            void * t31 = GM_LD(void *, (((uint8_t *)t29) + (uintptr_t)((uint64_t)0ULL) * 8));
            gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t31) + 56));
            void * t33 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t34, gm_srcn3jjc71a2bv3, 355, 73);
            gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t33) + (uintptr_t)((uint64_t)0ULL) * 16));
            gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
            int64_t t37 = gm_f_sys_int_32e79ed(t28, GM_CONV(gm_csguankko4lmhd, t32), t36);
            gm_l5 = t37;
        }
        {
            {
                {
                    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)27ULL));
                    if (!t39) {
                        goto gm_lb2;
                    }
                    {
                        void * t40 = gm_l0;
                        gm_tl874t2atnlh3 t41 = gm_l1;
                        void * t42 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t43, gm_srcn3jjc71a2bv3, 358, 41);
                        gm_b16_8 t44 = GM_LD(gm_b16_8, (((uint8_t *)t42) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
                        gm_f_sys_src_5svsr6i((void *)&gm_l50, (void *)NULL, cx, NULL, t40, t41, t45);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t46 = (uint8_t)!((((uint8_t *)&gm_l50))[0] != 0);
                    if (t46) {
                    } else {
                        gm_t76123gfet73g t47 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l50) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t47);
                        goto gm_fdone;
                    }
                    gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l50) + 8));
                    F.l6 = t48;
                    void * t49 = gm_l0;
                    void * t50 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t51, gm_srcn3jjc71a2bv3, 359, 32);
                    gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)t50) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
                    unsigned __int128 t54 = gm_f_get_uint_bq8c4b7(t49, t53);
                    if (!((unsigned __int128)(t54) <= (((unsigned __int128)0ULL << 64) | 65535ULL))) gm_trap("integer conversion out of range", gm_srcn3jjc71a2bv3, 359, 21);
                    uint16_t t55 = (uint16_t)t54;
                    F.l7 = t55;
                    gm_toe5fmr3vvf4d t56;
                    GM_ST(uint8_t, (uint8_t *)&t56 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t56 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t56 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)12ULL));
                    gm_t62ebbi2i5rkd t57;
                    GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                    ((uint8_t *)&t57)[0] = 1;
                    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t57 + 8), t56);
                    F.l8 = t57;
                    void * t58 = gm_l0;
                    uint64_t t59 = GM_LD(uint64_t, ((((uint8_t *)t58) + 1680) + 8));
                    uint8_t t60 = (t59 > ((uint64_t)1ULL));
                    if (t60) {
                        {
                            void * t61 = gm_l0;
                            gm_tl874t2atnlh3 t62 = gm_l1;
                            gm_b16_8 t63 = F.l6;
                            gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
                            uint16_t t65 = F.l7;
                            gm_tvaas22dl64e0 t66;
                            GM_ST(uint16_t, (uint8_t *)&t66 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t66 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 0), t64);
                            GM_ST(uint16_t, ((uint8_t *)&t66 + 16), t65);
                            gm_tnp3hpcm9uhoi t67;
                            GM_ST(uint8_t, (uint8_t *)&t67 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t67 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t67 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_tvaas22dl64e0, ((uint8_t *)&t67 + 8), t66);
                            gm_f_socket_on_host_thread_u8c2vg5((void *)&gm_l51, (void *)NULL, cx, NULL, t61, t62, &t67);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t68 = (uint8_t)!((((uint8_t *)&gm_l51))[0] != 0);
                        if (t68) {
                        } else {
                            gm_t76123gfet73g t69 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l51) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t69);
                            goto gm_fdone;
                        }
                        gm_t62ebbi2i5rkd t70 = GM_LD(gm_t62ebbi2i5rkd, (((uint8_t *)&gm_l51) + 8));
                        F.l8 = t70;
                    } else {
                        gm_closure t71 = ((gm_closure){(void *)gm_f_fn_3c3mkf3, (void *)&F.h, cx});
                        gm_f_defaults_p077jgf(t71);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t72 = (uint8_t)!((((uint8_t *)&F.l8))[0] != 0);
                    if (t72) {
                        gm_tm98ap4112hee t73 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)&F.l8) + 8));
                        gm_l10 = t73;
                    } else {
                        gm_toe5fmr3vvf4d t74 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&F.l8) + 8));
                        gm_l9 = t74;
                        gm_toe5fmr3vvf4d t75 = gm_l9;
                        int64_t t76 = gm_f_sys_code_cjtlfo1(t75);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t76);
                        goto gm_fdone;
                    }
                    void * t77 = gm_l0;
                    void * t78 = (void *)(((uint8_t *)t77) + 1336);
                    int64_t t79 = gm_f_sys_next_handle_r35ek81(t78);
                    gm_l11 = t79;
                    void * t80 = gm_l0;
                    void * t81 = (void *)((((uint8_t *)t80) + 1336) + 128);
                    int64_t t82 = gm_l11;
                    gm_tm98ap4112hee t83 = gm_l10;
                    gm_b0_1 t84 = gm_f_put_qkbvor7((void *)NULL, cx, NULL, t81, t82, t83);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        int64_t t85 = gm_l11;
                        GM_ST(uint8_t, (uint8_t *)&gm_l49 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l49 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l49 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l49 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l49 + 24, 0);
                        ((uint8_t *)&gm_l49)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l49 + 8), t85);
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t87 = (uint8_t)(t86 == ((uint8_t)28ULL));
                    if (!t87) {
                        goto gm_lb3;
                    }
                    {
                        void * t88 = gm_l0;
                        gm_tl874t2atnlh3 t89 = gm_l1;
                        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t91, gm_srcn3jjc71a2bv3, 372, 41);
                        gm_b16_8 t92 = GM_LD(gm_b16_8, (((uint8_t *)t90) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
                        gm_f_sys_src_5svsr6i((void *)&gm_l52, (void *)NULL, cx, NULL, t88, t89, t93);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t94 = (uint8_t)!((((uint8_t *)&gm_l52))[0] != 0);
                    if (t94) {
                    } else {
                        gm_t76123gfet73g t95 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l52) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t95);
                        goto gm_fdone;
                    }
                    gm_b16_8 t96 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 8));
                    F.l12 = t96;
                    void * t97 = gm_l0;
                    void * t98 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t99, gm_srcn3jjc71a2bv3, 373, 32);
                    gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)t98) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&t100));
                    unsigned __int128 t102 = gm_f_get_uint_bq8c4b7(t97, t101);
                    if (!((unsigned __int128)(t102) <= (((unsigned __int128)0ULL << 64) | 65535ULL))) gm_trap("integer conversion out of range", gm_srcn3jjc71a2bv3, 373, 21);
                    uint16_t t103 = (uint16_t)t102;
                    F.l13 = t103;
                    gm_toe5fmr3vvf4d t104;
                    GM_ST(uint8_t, (uint8_t *)&t104 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t104 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t104 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)12ULL));
                    gm_t62ebbi2i5rkd t105;
                    GM_ST(uint8_t, (uint8_t *)&t105 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t105 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t105 + 4, 0);
                    ((uint8_t *)&t105)[0] = 1;
                    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t105 + 8), t104);
                    F.l14 = t105;
                    gm_closure t106 = ((gm_closure){(void *)gm_f_fn_i5vup5d, (void *)&F.h, cx});
                    gm_f_defaults_p077jgf(t106);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t107 = (uint8_t)!((((uint8_t *)&F.l14))[0] != 0);
                    if (t107) {
                        gm_tm98ap4112hee t108 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)&F.l14) + 8));
                        gm_l16 = t108;
                    } else {
                        gm_toe5fmr3vvf4d t109 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&F.l14) + 8));
                        gm_l15 = t109;
                        gm_toe5fmr3vvf4d t110 = gm_l15;
                        int64_t t111 = gm_f_sys_code_cjtlfo1(t110);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t111);
                        goto gm_fdone;
                    }
                    void * t112 = gm_l0;
                    void * t113 = (void *)(((uint8_t *)t112) + 1336);
                    int64_t t114 = gm_f_sys_next_handle_r35ek81(t113);
                    gm_l17 = t114;
                    void * t115 = gm_l0;
                    void * t116 = (void *)((((uint8_t *)t115) + 1336) + 192);
                    int64_t t117 = gm_l17;
                    gm_tm98ap4112hee t118 = gm_l16;
                    gm_b0_1 t119 = gm_f_put_ha6815g((void *)NULL, cx, NULL, t116, t117, t118);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        int64_t t120 = gm_l17;
                        GM_ST(uint8_t, (uint8_t *)&gm_l49 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l49 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l49 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l49 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l49 + 24, 0);
                        ((uint8_t *)&gm_l49)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l49 + 8), t120);
                    }
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t122 = (uint8_t)(t121 == ((uint8_t)29ULL));
                    if (!t122) {
                        goto gm_lb4;
                    }
                    void * t123 = gm_l0;
                    void * t124 = (void *)((((uint8_t *)t123) + 1336) + 192);
                    int64_t t125 = gm_l5;
                    gm_tppo2hmut88dq t126 = gm_f_get_8o0rtd2(t124, t125);
                    gm_l53 = t126;
                    uint8_t t127 = (uint8_t)((((uint8_t *)&gm_l53))[8] != 0);
                    if (t127) {
                        gm_tm98ap4112hee t128 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l53));
                        F.l18 = t128;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    gm_toe5fmr3vvf4d t129;
                    GM_ST(uint8_t, (uint8_t *)&t129 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t129 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t129 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)12ULL));
                    gm_tvcqs9u9iqpct t130;
                    GM_ST(uint8_t, (uint8_t *)&t130 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t130 + 2, 0);
                    ((uint8_t *)&t130)[0] = 1;
                    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t130 + 4), t129);
                    F.l19 = t130;
                    gm_closure t131 = ((gm_closure){(void *)gm_f_fn_dl95tp8, (void *)&F.h, cx});
                    gm_f_defaults_p077jgf(t131);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t132 = (uint8_t)!((((uint8_t *)&F.l19))[0] != 0);
                    if (t132) {
                        uint16_t t133 = GM_LD(uint16_t, (((uint8_t *)&F.l19) + 4));
                        gm_l21 = t133;
                    } else {
                        gm_toe5fmr3vvf4d t134 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&F.l19) + 4));
                        gm_l20 = t134;
                        gm_toe5fmr3vvf4d t135 = gm_l20;
                        int64_t t136 = gm_f_sys_code_cjtlfo1(t135);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t136);
                        goto gm_fdone;
                    }
                    uint16_t t137 = gm_l21;
                    int64_t t138 = (int64_t)t137;
                    GM_ST(uint8_t, (uint8_t *)&gm_l49 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l49 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l49 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l49 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l49 + 24, 0);
                    ((uint8_t *)&gm_l49)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&gm_l49 + 8), t138);
                    goto gm_lb1;
                }
gm_lb4:;
            }
            {
                {
                    uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t140 = (uint8_t)(t139 == ((uint8_t)30ULL));
                    if (!t140) {
                        goto gm_lb5;
                    }
                    void * t141 = gm_l0;
                    void * t142 = (void *)((((uint8_t *)t141) + 1336) + 192);
                    int64_t t143 = gm_l5;
                    gm_tppo2hmut88dq t144 = gm_f_get_8o0rtd2(t142, t143);
                    gm_l54 = t144;
                    uint8_t t145 = (uint8_t)((((uint8_t *)&gm_l54))[8] != 0);
                    if (t145) {
                        gm_tm98ap4112hee t146 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l54));
                        F.l22 = t146;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    gm_toe5fmr3vvf4d t147;
                    GM_ST(uint8_t, (uint8_t *)&t147 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t147 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t147 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)12ULL));
                    gm_t62ebbi2i5rkd t148;
                    GM_ST(uint8_t, (uint8_t *)&t148 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t148 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t148 + 4, 0);
                    ((uint8_t *)&t148)[0] = 1;
                    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t148 + 8), t147);
                    F.l23 = t148;
                    void * t149 = gm_l0;
                    uint64_t t150 = GM_LD(uint64_t, ((((uint8_t *)t149) + 1680) + 8));
                    uint8_t t151 = (t150 > ((uint64_t)1ULL));
                    if (t151) {
                        {
                            void * t152 = gm_l0;
                            gm_tl874t2atnlh3 t153 = gm_l1;
                            gm_tm98ap4112hee t154 = F.l22;
                            gm_tnp3hpcm9uhoi t155;
                            GM_ST(uint8_t, (uint8_t *)&t155 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t155 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t155 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t155 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t155 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t155 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t155 + 8), t154);
                            gm_f_socket_on_host_thread_u8c2vg5((void *)&gm_l55, (void *)NULL, cx, NULL, t152, t153, &t155);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t156 = (uint8_t)!((((uint8_t *)&gm_l55))[0] != 0);
                        if (t156) {
                        } else {
                            gm_t76123gfet73g t157 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l55) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t157);
                            goto gm_fdone;
                        }
                        gm_t62ebbi2i5rkd t158 = GM_LD(gm_t62ebbi2i5rkd, (((uint8_t *)&gm_l55) + 8));
                        F.l23 = t158;
                    } else {
                        gm_closure t159 = ((gm_closure){(void *)gm_f_fn_kp8l995, (void *)&F.h, cx});
                        gm_f_defaults_p077jgf(t159);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t160 = (uint8_t)!((((uint8_t *)&F.l23))[0] != 0);
                    if (t160) {
                        gm_tm98ap4112hee t161 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)&F.l23) + 8));
                        gm_l25 = t161;
                    } else {
                        gm_toe5fmr3vvf4d t162 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&F.l23) + 8));
                        gm_l24 = t162;
                        gm_toe5fmr3vvf4d t163 = gm_l24;
                        int64_t t164 = gm_f_sys_code_cjtlfo1(t163);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t164);
                        goto gm_fdone;
                    }
                    void * t165 = gm_l0;
                    void * t166 = (void *)(((uint8_t *)t165) + 1336);
                    int64_t t167 = gm_f_sys_next_handle_r35ek81(t166);
                    gm_l26 = t167;
                    void * t168 = gm_l0;
                    void * t169 = (void *)((((uint8_t *)t168) + 1336) + 128);
                    int64_t t170 = gm_l26;
                    gm_tm98ap4112hee t171 = gm_l25;
                    gm_b0_1 t172 = gm_f_put_qkbvor7((void *)NULL, cx, NULL, t169, t170, t171);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    int64_t t173 = gm_l26;
                    GM_ST(uint8_t, (uint8_t *)&gm_l49 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l49 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l49 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l49 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l49 + 24, 0);
                    ((uint8_t *)&gm_l49)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&gm_l49 + 8), t173);
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t175 = (uint8_t)(t174 == ((uint8_t)31ULL));
                    if (!t175) {
                        goto gm_lb6;
                    }
                    {
                        void * t176 = gm_l0;
                        gm_tl874t2atnlh3 t177 = gm_l1;
                        void * t178 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t179)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t179, gm_srcn3jjc71a2bv3, 402, 42);
                        gm_b16_8 t180 = GM_LD(gm_b16_8, (((uint8_t *)t178) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t181 = GM_LD(gm_b16_8, ((uint8_t *)&t180));
                        gm_f_sys_src_5svsr6i((void *)&gm_l56, (void *)NULL, cx, NULL, t176, t177, t181);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t182 = (uint8_t)!((((uint8_t *)&gm_l56))[0] != 0);
                    if (t182) {
                    } else {
                        gm_t76123gfet73g t183 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l56) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t183);
                        goto gm_fdone;
                    }
                    gm_b16_8 t184 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l56) + 8));
                    gm_l27 = t184;
                    void * t185 = GM_LD(void *, ((uint8_t *)&gm_l27));
                    uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                    void * t187 = gm_l0;
                    uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                    uint64_t t189 = gm_f_cut_ucc2k5s(t187, t188);
                    uint64_t t190 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t191 = (uintptr_t)t189;
                    if (t190 > t191 || t191 > (uintptr_t)t186) gm_trap_slice(t190, t191, t186, gm_srcn3jjc71a2bv3, 403, 21);
                    uint64_t t192 = ((uintptr_t)t189) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t193;
                    GM_ST(void *, (uint8_t *)&t193, (void *)(((uint8_t *)t185 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t193 + 8, (uintptr_t)(t192));
                    F.l28 = t193;
                    void * t194 = gm_l0;
                    void * t195 = (void *)((((uint8_t *)t194) + 1336) + 128);
                    int64_t t196 = gm_l5;
                    gm_tppo2hmut88dq t197 = gm_f_get_gej4j8d(t195, t196);
                    gm_l57 = t197;
                    uint8_t t198 = (uint8_t)((((uint8_t *)&gm_l57))[8] != 0);
                    if (t198) {
                        gm_tm98ap4112hee t199 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l57));
                        F.l29 = t199;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    gm_toe5fmr3vvf4d t200;
                    GM_ST(uint8_t, (uint8_t *)&t200 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t200 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t200 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t200 + 0), ((uint8_t)12ULL));
                    gm_thf5kr0is9u9i t201;
                    GM_ST(uint8_t, (uint8_t *)&t201 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t201 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t201 + 4, 0);
                    ((uint8_t *)&t201)[0] = 1;
                    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t201 + 8), t200);
                    F.l30 = t201;
                    void * t202 = gm_l0;
                    uint64_t t203 = GM_LD(uint64_t, ((((uint8_t *)t202) + 1680) + 8));
                    uint8_t t204 = (t203 > ((uint64_t)1ULL));
                    if (t204) {
                        {
                            void * t205 = gm_l0;
                            gm_tl874t2atnlh3 t206 = gm_l1;
                            gm_tm98ap4112hee t207 = F.l29;
                            gm_b16_8 t208 = F.l28;
                            gm_t3olsle24rveu t209;
                            GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t209 + 0), t207);
                            GM_ST(gm_b16_8, ((uint8_t *)&t209 + 8), t208);
                            gm_tnp3hpcm9uhoi t210;
                            GM_ST(uint8_t, (uint8_t *)&t210 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t210 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t210 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t210 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_t3olsle24rveu, ((uint8_t *)&t210 + 8), t209);
                            gm_f_on_host_thread_kmegc07((void *)&gm_l58, (void *)NULL, cx, NULL, t205, t206, &t210);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t211 = (uint8_t)!((((uint8_t *)&gm_l58))[0] != 0);
                        if (t211) {
                        } else {
                            gm_t76123gfet73g t212 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l58) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t212);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l59), (((uint8_t *)&gm_l58) + 8), 40);
                        }
                        gm_thf5kr0is9u9i t213 = GM_LD(gm_thf5kr0is9u9i, ((uint8_t *)&gm_l59));
                        F.l30 = t213;
                    } else {
                        gm_closure t214 = ((gm_closure){(void *)gm_f_fn_9sbhavh, (void *)&F.h, cx});
                        gm_f_defaults_p077jgf(t214);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_thf5kr0is9u9i t215 = F.l30;
                        int64_t t216 = gm_f_sys_net_count_46l7ueq(t215);
                        GM_ST(uint8_t, (uint8_t *)&gm_l49 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l49 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l49 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l49 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l49 + 24, 0);
                        ((uint8_t *)&gm_l49)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l49 + 8), t216);
                    }
                    goto gm_lb1;
                }
gm_lb6:;
            }
            {
                {
                    uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)32ULL));
                    if (!t218) {
                        goto gm_lb7;
                    }
                    {
                        void * t219 = gm_l0;
                        gm_tl874t2atnlh3 t220 = gm_l1;
                        void * t221 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t222 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t222)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t222, gm_srcn3jjc71a2bv3, 414, 43);
                        gm_b16_8 t223 = GM_LD(gm_b16_8, (((uint8_t *)t221) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t224 = GM_LD(gm_b16_8, ((uint8_t *)&t223));
                        gm_f_sys_dest_rtrb14h((void *)&gm_l60, (void *)NULL, cx, NULL, t219, t220, t224);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t225 = (uint8_t)!((((uint8_t *)&gm_l60))[0] != 0);
                    if (t225) {
                    } else {
                        gm_t76123gfet73g t226 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l60) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t226);
                        goto gm_fdone;
                    }
                    gm_b16_8 t227 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l60) + 8));
                    gm_l31 = t227;
                    void * t228 = GM_LD(void *, ((uint8_t *)&gm_l31));
                    uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                    void * t230 = gm_l0;
                    uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                    uint64_t t232 = gm_f_cut_ucc2k5s(t230, t231);
                    uint64_t t233 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t234 = (uintptr_t)t232;
                    if (t233 > t234 || t234 > (uintptr_t)t229) gm_trap_slice(t233, t234, t229, gm_srcn3jjc71a2bv3, 415, 20);
                    uint64_t t235 = ((uintptr_t)t232) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t236;
                    GM_ST(void *, (uint8_t *)&t236, (void *)(((uint8_t *)t228 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t236 + 8, (uintptr_t)(t235));
                    F.l32 = t236;
                    void * t237 = gm_l0;
                    void * t238 = (void *)((((uint8_t *)t237) + 1336) + 128);
                    int64_t t239 = gm_l5;
                    gm_tppo2hmut88dq t240 = gm_f_get_gej4j8d(t238, t239);
                    gm_l61 = t240;
                    uint8_t t241 = (uint8_t)((((uint8_t *)&gm_l61))[8] != 0);
                    if (t241) {
                        gm_tm98ap4112hee t242 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l61));
                        F.l33 = t242;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    gm_toe5fmr3vvf4d t243;
                    GM_ST(uint8_t, (uint8_t *)&t243 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t243 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t243 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t243 + 0), ((uint8_t)12ULL));
                    gm_thf5kr0is9u9i t244;
                    GM_ST(uint8_t, (uint8_t *)&t244 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t244 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t244 + 4, 0);
                    ((uint8_t *)&t244)[0] = 1;
                    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t244 + 8), t243);
                    F.l34 = t244;
                    void * t245 = gm_l0;
                    uint64_t t246 = GM_LD(uint64_t, ((((uint8_t *)t245) + 1680) + 8));
                    uint8_t t247 = (t246 > ((uint64_t)1ULL));
                    if (t247) {
                        {
                            void * t248 = gm_l0;
                            gm_tl874t2atnlh3 t249 = gm_l1;
                            gm_tm98ap4112hee t250 = F.l33;
                            gm_b16_8 t251 = F.l32;
                            gm_t3olsle24rveu t252;
                            GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t252 + 0), t250);
                            GM_ST(gm_b16_8, ((uint8_t *)&t252 + 8), t251);
                            gm_tnp3hpcm9uhoi t253;
                            GM_ST(uint8_t, (uint8_t *)&t253 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t253 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t253 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t253 + 0), ((uint8_t)5ULL));
                            GM_ST(gm_t3olsle24rveu, ((uint8_t *)&t253 + 8), t252);
                            gm_f_on_host_thread_kmegc07((void *)&gm_l62, (void *)NULL, cx, NULL, t248, t249, &t253);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t254 = (uint8_t)!((((uint8_t *)&gm_l62))[0] != 0);
                        if (t254) {
                        } else {
                            gm_t76123gfet73g t255 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l62) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t255);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l63), (((uint8_t *)&gm_l62) + 8), 40);
                        }
                        gm_thf5kr0is9u9i t256 = GM_LD(gm_thf5kr0is9u9i, ((uint8_t *)&gm_l63));
                        F.l34 = t256;
                    } else {
                        gm_closure t257 = ((gm_closure){(void *)gm_f_fn_898egda, (void *)&F.h, cx});
                        gm_f_defaults_p077jgf(t257);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_thf5kr0is9u9i t258 = F.l34;
                        int64_t t259 = gm_f_sys_net_count_46l7ueq(t258);
                        GM_ST(uint8_t, (uint8_t *)&gm_l49 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l49 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l49 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l49 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l49 + 24, 0);
                        ((uint8_t *)&gm_l49)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l49 + 8), t259);
                    }
                    goto gm_lb1;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t260 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t261 = (uint8_t)(t260 == ((uint8_t)33ULL));
                    if (!t261) {
                        goto gm_lb8;
                    }
                    {
                        {
                            void * t262 = gm_l0;
                            void * t263 = (void *)((((uint8_t *)t262) + 1336) + 128);
                            int64_t t264 = gm_l5;
                            gm_tppo2hmut88dq t265 = gm_f_remove_7bvuc21(t263, t264);
                            gm_l64 = t265;
                            uint8_t t266 = (uint8_t)((((uint8_t *)&gm_l64))[8] != 0);
                            if (!t266) {
                                goto gm_lb10;
                            }
                            gm_tm98ap4112hee t267 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l64));
                            F.l35 = t267;
                            gm_closure t268 = ((gm_closure){(void *)gm_f_fn_jo3nul8, (void *)&F.h, cx});
                            gm_f_defaults_p077jgf(t268);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                            GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)0LL));
                            goto gm_fdone;
                        }
gm_lb10:;
                    }
gm_lb9:;
                    {
                        {
                            void * t269 = gm_l0;
                            void * t270 = (void *)((((uint8_t *)t269) + 1336) + 192);
                            int64_t t271 = gm_l5;
                            gm_tppo2hmut88dq t272 = gm_f_remove_3j2d0bb(t270, t271);
                            gm_l65 = t272;
                            uint8_t t273 = (uint8_t)((((uint8_t *)&gm_l65))[8] != 0);
                            if (!t273) {
                                goto gm_lb12;
                            }
                            gm_tm98ap4112hee t274 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l65));
                            F.l36 = t274;
                            gm_closure t275 = ((gm_closure){(void *)gm_f_fn_38g64md, (void *)&F.h, cx});
                            gm_f_defaults_p077jgf(t275);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                            GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)0LL));
                            goto gm_fdone;
                        }
gm_lb12:;
                    }
gm_lb11:;
                    GM_ST(uint8_t, (uint8_t *)&gm_l49 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l49 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l49 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l49 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l49 + 24, 0);
                    ((uint8_t *)&gm_l49)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&gm_l49 + 8), ((int64_t)-1009LL));
                    goto gm_lb1;
                }
gm_lb8:;
                {
                    uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t277 = (uint8_t)(t276 == ((uint8_t)34ULL));
                    if (!t277) {
                        goto gm_lb13;
                    }
                    void * t278 = gm_l0;
                    void * t279 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t280 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t280)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t280, gm_srcn3jjc71a2bv3, 437, 50);
                    void * t281 = GM_LD(void *, (((uint8_t *)t279) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_t88rcucg1b7uk t282 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t281) + 56));
                    void * t283 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t284 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t284)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t284, gm_srcn3jjc71a2bv3, 437, 62);
                    gm_b16_8 t285 = GM_LD(gm_b16_8, (((uint8_t *)t283) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t286 = GM_LD(gm_b16_8, ((uint8_t *)&t285));
                    int64_t t287 = gm_f_sys_int_32e79ed(t278, GM_CONV(gm_csguankko4lmhd, t282), t286);
                    gm_l66 = t287;
                    {
                        {
                            int64_t t288 = gm_l66;
                            uint8_t t289 = ((t288 == ((int64_t)0LL)));
                            if (!t289) {
                                goto gm_lb15;
                            }
                            gm_t9qkh0rsooc8d t290;
                            GM_ST(uint8_t, ((uint8_t *)&t290 + 0), ((uint8_t)0ULL));
                            F.l37 = t290;
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            int64_t t291 = gm_l66;
                            uint8_t t292 = ((t291 == ((int64_t)1LL)));
                            if (!t292) {
                                goto gm_lb16;
                            }
                            gm_t9qkh0rsooc8d t293;
                            GM_ST(uint8_t, ((uint8_t *)&t293 + 0), ((uint8_t)1ULL));
                            F.l37 = t293;
                            goto gm_lb14;
                        }
gm_lb16:;
                        {
                            gm_t9qkh0rsooc8d t294;
                            GM_ST(uint8_t, ((uint8_t *)&t294 + 0), ((uint8_t)2ULL));
                            F.l37 = t294;
                            goto gm_lb14;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 437, 33);
                    }
gm_lb14:;
                    void * t295 = gm_l0;
                    void * t296 = (void *)((((uint8_t *)t295) + 1336) + 128);
                    int64_t t297 = gm_l5;
                    gm_tppo2hmut88dq t298 = gm_f_get_gej4j8d(t296, t297);
                    gm_l67 = t298;
                    uint8_t t299 = (uint8_t)((((uint8_t *)&gm_l67))[8] != 0);
                    if (t299) {
                        gm_tm98ap4112hee t300 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l67));
                        F.l38 = t300;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    gm_toe5fmr3vvf4d t301;
                    GM_ST(uint8_t, (uint8_t *)&t301 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t301 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t301 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t301 + 0), ((uint8_t)12ULL));
                    gm_ttln0d0hd70en t302;
                    GM_ST(uint8_t, (uint8_t *)&t302 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t302 + 2, 0);
                    ((uint8_t *)&t302)[0] = 1;
                    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t302 + 4), t301);
                    F.l39 = t302;
                    gm_closure t303 = ((gm_closure){(void *)gm_f_fn_lqecbho, (void *)&F.h, cx});
                    gm_f_defaults_p077jgf(t303);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_ttln0d0hd70en t304 = F.l39;
                    int64_t t305 = gm_f_sys_unit_nrsqciq(t304);
                    GM_ST(uint8_t, (uint8_t *)&gm_l49 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l49 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l49 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l49 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l49 + 24, 0);
                    ((uint8_t *)&gm_l49)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&gm_l49 + 8), t305);
                    goto gm_lb1;
                }
gm_lb13:;
            }
            {
                {
                    uint8_t t306 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t307 = (uint8_t)(t306 == ((uint8_t)35ULL));
                    if (!t307) {
                        goto gm_lb18;
                    }
                    void * t308 = gm_l0;
                    void * t309 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t310 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t310)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t310, gm_srcn3jjc71a2bv3, 448, 35);
                    gm_b16_8 t311 = GM_LD(gm_b16_8, (((uint8_t *)t309) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t312 = GM_LD(gm_b16_8, ((uint8_t *)&t311));
                    unsigned __int128 t313 = gm_f_get_uint_bq8c4b7(t308, t312);
                    if (!((unsigned __int128)(t313) <= (((unsigned __int128)0ULL << 64) | 18446744073709551615ULL))) gm_trap("integer conversion out of range", gm_srcn3jjc71a2bv3, 448, 24);
                    uint64_t t314 = (uint64_t)t313;
                    gm_l40 = t314;
                    void * t315 = gm_l0;
                    void * t316 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t317)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t317, gm_srcn3jjc71a2bv3, 449, 35);
                    gm_b16_8 t318 = GM_LD(gm_b16_8, (((uint8_t *)t316) + (uintptr_t)((uint64_t)2ULL) * 16));
                    gm_b16_8 t319 = GM_LD(gm_b16_8, ((uint8_t *)&t318));
                    unsigned __int128 t320 = gm_f_get_uint_bq8c4b7(t315, t319);
                    if (!((unsigned __int128)(t320) <= (((unsigned __int128)0ULL << 64) | 18446744073709551615ULL))) gm_trap("integer conversion out of range", gm_srcn3jjc71a2bv3, 449, 24);
                    uint64_t t321 = (uint64_t)t320;
                    gm_l41 = t321;
                    void * t322 = gm_l0;
                    void * t323 = (void *)((((uint8_t *)t322) + 1336) + 128);
                    int64_t t324 = gm_l5;
                    gm_tppo2hmut88dq t325 = gm_f_get_gej4j8d(t323, t324);
                    gm_l68 = t325;
                    uint8_t t326 = (uint8_t)((((uint8_t *)&gm_l68))[8] != 0);
                    if (t326) {
                        gm_tm98ap4112hee t327 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l68));
                        F.l42 = t327;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    uint64_t t328 = gm_l40;
                    uint8_t t329 = (t328 > ((uint64_t)0ULL));
                    if (t329) {
                        uint64_t t330 = gm_l40;
                        gm_t4ce0jd3tdro4 t331;
                        GM_ST(uint64_t, ((uint8_t *)&t331 + 0), t330);
                        gm_t6ie8iajlnpt1 t332;
                        GM_ST(uint8_t, (uint8_t *)&t332 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t332 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t332 + 12, 0);
                        GM_ST(gm_t4ce0jd3tdro4, ((uint8_t *)&t332), t331);
                        ((uint8_t *)&t332)[8] = 1;
                        F.l43 = t332;
                    } else {
                        gm_t6ie8iajlnpt1 t333;
                        memset(&t333, 0, sizeof t333);
                        F.l43 = t333;
                    }
                    uint64_t t334 = gm_l41;
                    uint8_t t335 = (t334 > ((uint64_t)0ULL));
                    if (t335) {
                        uint64_t t336 = gm_l41;
                        gm_t4ce0jd3tdro4 t337;
                        GM_ST(uint64_t, ((uint8_t *)&t337 + 0), t336);
                        gm_t6ie8iajlnpt1 t338;
                        GM_ST(uint8_t, (uint8_t *)&t338 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t338 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t338 + 12, 0);
                        GM_ST(gm_t4ce0jd3tdro4, ((uint8_t *)&t338), t337);
                        ((uint8_t *)&t338)[8] = 1;
                        F.l44 = t338;
                    } else {
                        gm_t6ie8iajlnpt1 t339;
                        memset(&t339, 0, sizeof t339);
                        F.l44 = t339;
                    }
                    gm_toe5fmr3vvf4d t340;
                    GM_ST(uint8_t, (uint8_t *)&t340 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t340 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t340 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t340 + 0), ((uint8_t)12ULL));
                    gm_ttln0d0hd70en t341;
                    GM_ST(uint8_t, (uint8_t *)&t341 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t341 + 2, 0);
                    ((uint8_t *)&t341)[0] = 1;
                    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t341 + 4), t340);
                    F.l45 = t341;
                    gm_closure t342 = ((gm_closure){(void *)gm_f_fn_ma9to2k, (void *)&F.h, cx});
                    gm_f_defaults_p077jgf(t342);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_ttln0d0hd70en t343 = F.l45;
                    int64_t t344 = gm_f_sys_unit_nrsqciq(t343);
                    GM_ST(uint8_t, (uint8_t *)&gm_l49 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l49 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l49 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l49 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l49 + 24, 0);
                    ((uint8_t *)&gm_l49)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&gm_l49 + 8), t344);
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t345 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t346 = (uint8_t)(t345 == ((uint8_t)36ULL));
                    if (!t346) {
                        goto gm_lb19;
                    }
                    void * t347 = gm_l0;
                    void * t348 = (void *)((((uint8_t *)t347) + 1336) + 128);
                    int64_t t349 = gm_l5;
                    gm_tppo2hmut88dq t350 = gm_f_get_gej4j8d(t348, t349);
                    gm_l69 = t350;
                    uint8_t t351 = (uint8_t)((((uint8_t *)&gm_l69))[8] != 0);
                    if (t351) {
                        gm_tm98ap4112hee t352 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l69));
                        F.l46 = t352;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    {
                        void * t353 = gm_l0;
                        gm_tl874t2atnlh3 t354 = gm_l1;
                        void * t355 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t356 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t356)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t356, gm_srcn3jjc71a2bv3, 459, 41);
                        gm_b16_8 t357 = GM_LD(gm_b16_8, (((uint8_t *)t355) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t358 = GM_LD(gm_b16_8, ((uint8_t *)&t357));
                        gm_f_sys_dest_rtrb14h((void *)&gm_l70, (void *)NULL, cx, NULL, t353, t354, t358);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t359 = (uint8_t)!((((uint8_t *)&gm_l70))[0] != 0);
                    if (t359) {
                    } else {
                        gm_t76123gfet73g t360 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l70) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t360);
                        goto gm_fdone;
                    }
                    gm_b16_8 t361 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l70) + 8));
                    F.l47 = t361;
                    gm_toe5fmr3vvf4d t362;
                    GM_ST(uint8_t, (uint8_t *)&t362 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t362 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t362 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t362 + 0), ((uint8_t)12ULL));
                    gm_thf5kr0is9u9i t363;
                    GM_ST(uint8_t, (uint8_t *)&t363 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t363 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t363 + 4, 0);
                    ((uint8_t *)&t363)[0] = 1;
                    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t363 + 8), t362);
                    F.l48 = t363;
                    gm_closure t364 = ((gm_closure){(void *)gm_f_fn_2bd3224, (void *)&F.h, cx});
                    gm_f_defaults_p077jgf(t364);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        gm_thf5kr0is9u9i t365 = F.l48;
                        int64_t t366 = gm_f_sys_count_50c5lcp(t365);
                        GM_ST(uint8_t, (uint8_t *)&gm_l49 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l49 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l49 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l49 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l49 + 24, 0);
                        ((uint8_t *)&gm_l49)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l49 + 8), t366);
                    }
                    goto gm_lb1;
                }
gm_lb19:;
            }
            {
                {
                    {
                        void * t367 = gm_l0;
                        gm_tl874t2atnlh3 t368 = gm_l1;
                        gm_b16_8 t369;
                        GM_ST(void *, (uint8_t *)&t369, (void *)(gm_sd8o4m7695hpq));
                        GM_ST(uintptr_t, (uint8_t *)&t369 + 8, (uintptr_t)(37));
                        gm_t76123gfet73g t370;
                        gm_f_trap_qh84l9d((void *)&t370, (void *)NULL, cx, NULL, t367, t368, t369);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l49 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l49 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l49 + 4, 0);
                        ((uint8_t *)&gm_l49)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l49 + 8), t370);
                    }
                    goto gm_lb1;
                }
gm_lb20:;
                gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 356, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l49), 32);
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
extern __attribute__((aligned(4))) int64_t gm_f_sys_net_code_ihgq920(gm_toe5fmr3vvf4d a0);
inline __attribute__((aligned(4))) int64_t gm_f_sys_net_count_46l7ueq(gm_thf5kr0is9u9i a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sys_net_count_46l7ueq F;
    gm_thf5kr0is9u9i gm_l0; /* r */
    gm_toe5fmr3vvf4d gm_l1; /* e */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t gm_l3;
    {
        {
            uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l0))[0] != 0);
            if (t5) {
                goto gm_lb2;
            }
            gm_toe5fmr3vvf4d t6 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l0) + 8));
            gm_l1 = t6;
            gm_toe5fmr3vvf4d t7 = gm_l1;
            int64_t t8 = gm_f_sys_net_code_ihgq920(t7);
            gm_l3 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l0))[0] != 0);
            if (!t9) {
                goto gm_lb3;
            }
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            gm_l2 = t10;
            uint64_t t11 = gm_l2;
            if (!((uint64_t)(t11) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcn3jjc71a2bv3, 84, 11);
            int64_t t12 = (int64_t)t11;
            gm_l3 = t12;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 82, 49);
    }
gm_lb1:;
    int64_t t13 = gm_l3;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) int64_t gm_f_sys_next_handle_r35ek81(void * a0);
__attribute__((aligned(4))) void gm_f_sys_proc_jhdp277(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_sys_proc_jhdp277 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t9qkh0rsooc8d gm_l2; /* op */
    gm_b16_8 gm_l3; /* args */
    gm_b16_8 gm_l4; /* vals */
    gm_b16_8 gm_l7; /* dir */
    gm_b16_8 gm_l8; /* program */
    uint32_t gm_l9; /* flags */
    gm_toe5fmr3vvf4d gm_l11; /* err */
    gm_tm98ap4112hee gm_l12; /* c */
    int64_t gm_l13; /* handle */
    int64_t gm_l14; /* h */
    gm_b16_8 gm_l15; /* whole */
    gm_b16_8 gm_l16; /* data */
    gm_tm98ap4112hee gm_l17; /* c */
    gm_tm98ap4112hee gm_l18; /* c */
    gm_b16_8 gm_l19; /* whole */
    gm_b16_8 gm_l20; /* buf */
    gm_tm98ap4112hee gm_l21; /* c */
    gm_tm98ap4112hee gm_l22; /* c */
    int64_t gm_l23; /* r */
    gm_tm98ap4112hee gm_l24; /* c */
    gm_tr6norheal11n gm_l25; /* r */
    gm_toe5fmr3vvf4d gm_l26; /* err */
    gm_tqnlpelep1582 gm_l27; /* got */
    gm_tsoiri44d0i6q gm_l28; /* status */
    uint32_t gm_l29; /* code */
    int32_t gm_l30; /* sig */
    gm_tm98ap4112hee gm_l31; /* c */
    GM_STACK_CHECK(&F, 3454u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t9922qjstblh1 gm_l32;
    gm_t9922qjstblh1 gm_l33;
    gm_td0ept12e7q8b gm_l34;
    gm_td0ept12e7q8b gm_l35;
    gm_th2lqbo77pvsc gm_l36;
    gm_th2lqbo77pvsc gm_l37;
    gm_t62ebbi2i5rkd gm_l38;
    gm_tarq9lp8tdk6f gm_l39;
    gm_td0ept12e7q8b gm_l40;
    gm_tppo2hmut88dq gm_l41;
    gm_t0jbubompi7qd gm_l42;
    gm_t7eae7gj5k2n2 gm_l43;
    gm_tppo2hmut88dq gm_l44;
    gm_td0ept12e7q8b gm_l45;
    gm_tppo2hmut88dq gm_l46;
    gm_t0jbubompi7qd gm_l47;
    gm_t7eae7gj5k2n2 gm_l48;
    gm_tppo2hmut88dq gm_l49;
    gm_t0jbubompi7qd gm_l50;
    gm_t7eae7gj5k2n2 gm_l51;
    gm_tppo2hmut88dq gm_l52;
    gm_tarq9lp8tdk6f gm_l53;
    gm_tppo2hmut88dq gm_l54;
    {
        gm_t9qkh0rsooc8d t14 = gm_l2;
        uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&t14) + 0));
        uint8_t t16 = (uint8_t)((t15 == ((uint8_t)37ULL)));
        gm_t9qkh0rsooc8d t17;
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)37ULL));
        if (t16) {
            {
                {
                    void * t19 = gm_l0;
                    gm_tl874t2atnlh3 t20 = gm_l1;
                    void * t21 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t22, gm_srcn3jjc71a2bv3, 500, 41);
                    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t21) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
                    gm_f_sys_strings_r85ragc((void *)&gm_l32, (void *)NULL, cx, NULL, t19, t20, t24);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t25 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
                if (t25) {
                } else {
                    gm_t76123gfet73g t26 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l32) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t26);
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l32) + 8), 40);
                }
                {
                    void * t27 = gm_l0;
                    gm_tl874t2atnlh3 t28 = gm_l1;
                    void * t29 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t30, gm_srcn3jjc71a2bv3, 501, 40);
                    gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t29) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
                    gm_f_sys_strings_r85ragc((void *)&gm_l33, (void *)NULL, cx, NULL, t27, t28, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
                if (t33) {
                } else {
                    gm_t76123gfet73g t34 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l33) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t34);
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l33) + 8), 40);
                }
                {
                    void * t35 = gm_l0;
                    gm_tl874t2atnlh3 t36 = gm_l1;
                    void * t37 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t38, gm_srcn3jjc71a2bv3, 502, 36);
                    gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)t37) + (uintptr_t)((uint64_t)2ULL) * 16));
                    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
                    gm_f_sys_src_5svsr6i((void *)&gm_l34, (void *)NULL, cx, NULL, t35, t36, t40);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
                if (t41) {
                } else {
                    gm_t76123gfet73g t42 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l34) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t42);
                    goto gm_fdone;
                }
                gm_b16_8 t43 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l34) + 8));
                gm_l7 = t43;
                {
                    void * t44 = gm_l0;
                    gm_tl874t2atnlh3 t45 = gm_l1;
                    void * t46 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t47, gm_srcn3jjc71a2bv3, 503, 40);
                    gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)t46) + (uintptr_t)((uint64_t)3ULL) * 16));
                    gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&t48));
                    gm_f_sys_src_5svsr6i((void *)&gm_l35, (void *)NULL, cx, NULL, t44, t45, t49);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l35))[0] != 0);
                if (t50) {
                } else {
                    gm_t76123gfet73g t51 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l35) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t51);
                    goto gm_fdone;
                }
                gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l35) + 8));
                gm_l8 = t52;
                void * t53 = gm_l0;
                void * t54 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t55, gm_srcn3jjc71a2bv3, 504, 29);
                gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)t54) + (uintptr_t)((uint64_t)4ULL) * 16));
                gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&t56));
                unsigned __int128 t58 = gm_f_get_uint_bq8c4b7(t53, t57);
                if (!((unsigned __int128)(t58) <= (((unsigned __int128)0ULL << 64) | 4294967295ULL))) gm_trap("integer conversion out of range", gm_srcn3jjc71a2bv3, 504, 18);
                uint32_t t59 = (uint32_t)t58;
                gm_l9 = t59;
                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                uint8_t t61 = ((t60 == ((uint64_t)0ULL)));
                if (t61) {
                    GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.ret + 24, 0);
                    ((uint8_t *)&F.ret)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&F.ret + 8), ((int64_t)-8LL));
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld18_2;
                }
                {
                    uint32_t t62 = gm_l9;
                    uint32_t t63 = (uint32_t)(t62 & ((uint32_t)3ULL));
                    gm_t9qkh0rsooc8d t64 = gm_f_sys_stdio_nsl9o9u(t63);
                    uint32_t t65 = gm_l9;
                    unsigned __int128 n66 = (unsigned __int128)((uint64_t)2ULL);
                    if (n66 >= 32) gm_trap_shift((uint64_t)n66, "u32", gm_srcn3jjc71a2bv3, 510, 32);
                    uint32_t t67 = (uint32_t)(t65 >> (int)n66);
                    uint32_t t68 = (uint32_t)(t67 & ((uint32_t)3ULL));
                    gm_t9qkh0rsooc8d t69 = gm_f_sys_stdio_nsl9o9u(t68);
                    uint32_t t70 = gm_l9;
                    unsigned __int128 n71 = (unsigned __int128)((uint64_t)4ULL);
                    if (n71 >= 32) gm_trap_shift((uint64_t)n71, "u32", gm_srcn3jjc71a2bv3, 511, 32);
                    uint32_t t72 = (uint32_t)(t70 >> (int)n71);
                    uint32_t t73 = (uint32_t)(t72 & ((uint32_t)3ULL));
                    gm_t9qkh0rsooc8d t74 = gm_f_sys_stdio_nsl9o9u(t73);
                    uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint8_t t76 = (t75 > ((uint64_t)0ULL));
                    if (t76) {
                        gm_b16_8 t77 = gm_l7;
                        GM_ST(uint8_t, (uint8_t *)&gm_l36 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l36 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l36 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l36), t77);
                        ((uint8_t *)&gm_l36)[16] = 1;
                    } else {
                        memset(&gm_l36, 0, sizeof gm_l36);
                    }
                    gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                    gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
                    uint32_t t80 = gm_l9;
                    gm_th2lqbo77pvsc t81 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l36));
                    uint8_t t82 = gm_f_sys_has_0sego5l(t80, ((uint32_t)64ULL));
                    uint32_t t83 = gm_l9;
                    uint8_t t84 = gm_f_sys_has_0sego5l(t83, ((uint32_t)128ULL));
                    uint32_t t85 = gm_l9;
                    uint8_t t86 = gm_f_sys_has_0sego5l(t85, ((uint32_t)256ULL));
                    if (t86) {
                        gm_b16_8 t87 = gm_l8;
                        GM_ST(uint8_t, (uint8_t *)&gm_l37 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l37 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l37 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l37), t87);
                        ((uint8_t *)&gm_l37)[16] = 1;
                    } else {
                        memset(&gm_l37, 0, sizeof gm_l37);
                    }
                    gm_th2lqbo77pvsc t88 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l37));
                    GM_ST(uint8_t, (uint8_t *)&F.l10 + 3, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l10 + 4, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l10 + 50, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l10 + 52, 0);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l10 + 0), t64);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l10 + 1), t69);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l10 + 2), t74);
                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l10 + 8), t81);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l10 + 32), t79);
                    GM_ST(uint8_t, ((uint8_t *)&F.l10 + 48), t82);
                    GM_ST(uint8_t, ((uint8_t *)&F.l10 + 49), t84);
                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l10 + 56), t88);
                }
                {
                    gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                    gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
                    gm_node *pn91 = gm_find(cx, 2119230);
                    if (!pn91) gm_trap("no handler installed for effect `Proc`", gm_srcn3jjc71a2bv3, 518, 14);
                    gm_t62ebbi2i5rkd t92;
                    t92 = ((gm_t62ebbi2i5rkd (*)(void *, gm_node *, gm_node *, gm_b16_8, const void *))pn91->clauses[0])(pn91->env, pn91->hctx, pn91, t90, &(*(gm_t32dckm4jfarl *)((uint8_t *)&F.l10)));
                    if (gm_unw.kind) {
                        goto gm_ld18_2;
                    }
                    gm_l38 = t92;
                }
                uint8_t t93 = (uint8_t)!((((uint8_t *)&gm_l38))[0] != 0);
                if (t93) {
                    gm_tm98ap4112hee t94 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)&gm_l38) + 8));
                    gm_l12 = t94;
                } else {
                    gm_toe5fmr3vvf4d t95 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l38) + 8));
                    gm_l11 = t95;
                    gm_toe5fmr3vvf4d t96 = gm_l11;
                    int64_t t97 = gm_f_sys_code_cjtlfo1(t96);
                    GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.ret + 24, 0);
                    ((uint8_t *)&F.ret)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&F.ret + 8), t97);
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld18_2;
                }
                void * t98 = gm_l0;
                void * t99 = (void *)(((uint8_t *)t98) + 1336);
                int64_t t100 = gm_f_sys_next_handle_r35ek81(t99);
                gm_l13 = t100;
                void * t101 = gm_l0;
                void * t102 = (void *)((((uint8_t *)t101) + 1336) + 256);
                int64_t t103 = gm_l13;
                gm_tm98ap4112hee t104 = gm_l12;
                gm_b0_1 t105 = gm_f_put_0tusk8g((void *)NULL, cx, NULL, t102, t103, t104);
                if (gm_unw.kind) {
                    goto gm_ld18_2;
                }
                {
                    int64_t t106 = gm_l13;
                    GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.ret + 24, 0);
                    ((uint8_t *)&F.ret)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&F.ret + 8), t106);
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld18_2;
                }
            }
            {
                void * t108 = (void *)((uint8_t *)&F.l6);
                gm_f_deinit_gvn47sj(t108);
            }
            {
                void * t110 = (void *)((uint8_t *)&F.l5);
                gm_f_deinit_gvn47sj(t110);
            }
            goto gm_ls111;
gm_ld18_2:;
            {
                gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                void * t113 = (void *)((uint8_t *)&F.l6);
                gm_f_deinit_gvn47sj(t113);
                gm_unw = gm_saved;
            }
gm_ld18_1:;
            {
                gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                void * t115 = (void *)((uint8_t *)&F.l5);
                gm_f_deinit_gvn47sj(t115);
                gm_unw = gm_saved;
            }
            goto gm_lad;
gm_ls111:;
gm_lb1:;
        }
    }
    {
        void * t116 = gm_l0;
        void * t117 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t118)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t118, gm_srcn3jjc71a2bv3, 523, 21);
        void * t119 = GM_LD(void *, (((uint8_t *)t117) + (uintptr_t)((uint64_t)0ULL) * 8));
        gm_t88rcucg1b7uk t120 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t119) + 56));
        void * t121 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t122)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t122, gm_srcn3jjc71a2bv3, 523, 33);
        gm_b16_8 t123 = GM_LD(gm_b16_8, (((uint8_t *)t121) + (uintptr_t)((uint64_t)0ULL) * 16));
        gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
        int64_t t125 = gm_f_sys_int_32e79ed(t116, GM_CONV(gm_csguankko4lmhd, t120), t124);
        gm_l14 = t125;
        {
            {
                {
                    uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t127 = (uint8_t)(t126 == ((uint8_t)38ULL));
                    if (!t127) {
                        goto gm_lb3;
                    }
                    {
                        void * t128 = gm_l0;
                        gm_tl874t2atnlh3 t129 = gm_l1;
                        void * t130 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t131)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t131, gm_srcn3jjc71a2bv3, 526, 42);
                        gm_b16_8 t132 = GM_LD(gm_b16_8, (((uint8_t *)t130) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&t132));
                        gm_f_sys_src_5svsr6i((void *)&gm_l40, (void *)NULL, cx, NULL, t128, t129, t133);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t134 = (uint8_t)!((((uint8_t *)&gm_l40))[0] != 0);
                    if (t134) {
                    } else {
                        gm_t76123gfet73g t135 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l40) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t135);
                        goto gm_fdone;
                    }
                    gm_b16_8 t136 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l40) + 8));
                    gm_l15 = t136;
                    void * t137 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    void * t139 = gm_l0;
                    uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint64_t t141 = gm_f_cut_ucc2k5s(t139, t140);
                    uint64_t t142 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t143 = (uintptr_t)t141;
                    if (t142 > t143 || t143 > (uintptr_t)t138) gm_trap_slice(t142, t143, t138, gm_srcn3jjc71a2bv3, 527, 21);
                    uint64_t t144 = ((uintptr_t)t141) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t145;
                    GM_ST(void *, (uint8_t *)&t145, (void *)(((uint8_t *)t137 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t145 + 8, (uintptr_t)(t144));
                    gm_l16 = t145;
                    void * t146 = gm_l0;
                    void * t147 = (void *)((((uint8_t *)t146) + 1336) + 256);
                    int64_t t148 = gm_l14;
                    gm_tppo2hmut88dq t149 = gm_f_get_fqooi5f(t147, t148);
                    gm_l41 = t149;
                    uint8_t t150 = (uint8_t)((((uint8_t *)&gm_l41))[8] != 0);
                    if (t150) {
                        gm_tm98ap4112hee t151 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l41));
                        gm_l17 = t151;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    void * t152 = gm_l0;
                    uint64_t t153 = GM_LD(uint64_t, ((((uint8_t *)t152) + 1680) + 8));
                    uint8_t t154 = (t153 > ((uint64_t)1ULL));
                    if (t154) {
                        {
                            void * t155 = gm_l0;
                            gm_tl874t2atnlh3 t156 = gm_l1;
                            gm_tm98ap4112hee t157 = gm_l17;
                            gm_b16_8 t158 = gm_l16;
                            gm_t3olsle24rveu t159;
                            GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t159 + 0), t157);
                            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 8), t158);
                            gm_tnp3hpcm9uhoi t160;
                            GM_ST(uint8_t, (uint8_t *)&t160 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t160 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t160 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)7ULL));
                            GM_ST(gm_t3olsle24rveu, ((uint8_t *)&t160 + 8), t159);
                            gm_f_on_host_thread_kmegc07((void *)&gm_l42, (void *)NULL, cx, NULL, t155, t156, &t160);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t161 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
                        if (t161) {
                        } else {
                            gm_t76123gfet73g t162 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l42) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t162);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l43), (((uint8_t *)&gm_l42) + 8), 40);
                        }
                        {
                            int64_t t163 = GM_LD(int64_t, (((uint8_t *)&gm_l43) + 32));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                            GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t163);
                            goto gm_fdone;
                        }
                    }
                    {
                        gm_tm98ap4112hee t164 = gm_l17;
                        gm_b16_8 t165 = gm_l16;
                        gm_node *pn166 = gm_find(cx, 2119230);
                        if (!pn166) gm_trap("no handler installed for effect `Proc`", gm_srcn3jjc71a2bv3, 530, 23);
                        gm_thf5kr0is9u9i t167;
                        t167 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee, gm_b16_8))pn166->clauses[1])(pn166->env, pn166->hctx, pn166, t164, t165);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        int64_t t168 = gm_f_sys_count_50c5lcp(t167);
                        GM_ST(uint8_t, (uint8_t *)&gm_l39 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l39 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l39 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l39 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l39 + 24, 0);
                        ((uint8_t *)&gm_l39)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l39 + 8), t168);
                    }
                    goto gm_lb2;
                }
gm_lb3:;
            }
            {
                {
                    uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t170 = (uint8_t)(t169 == ((uint8_t)39ULL));
                    if (!t170) {
                        goto gm_lb4;
                    }
                    void * t171 = gm_l0;
                    void * t172 = (void *)((((uint8_t *)t171) + 1336) + 256);
                    int64_t t173 = gm_l14;
                    gm_tppo2hmut88dq t174 = gm_f_get_fqooi5f(t172, t173);
                    gm_l44 = t174;
                    uint8_t t175 = (uint8_t)((((uint8_t *)&gm_l44))[8] != 0);
                    if (t175) {
                        gm_tm98ap4112hee t176 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l44));
                        gm_l18 = t176;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    gm_tm98ap4112hee t177 = gm_l18;
                    gm_node *pn178 = gm_find(cx, 2119230);
                    if (!pn178) gm_trap("no handler installed for effect `Proc`", gm_srcn3jjc71a2bv3, 534, 13);
                    gm_b0_1 t179;
                    t179 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn178->clauses[2])(pn178->env, pn178->hctx, pn178, t177);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l39 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l39 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l39 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l39 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l39 + 24, 0);
                    ((uint8_t *)&gm_l39)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&gm_l39 + 8), ((int64_t)0LL));
                    goto gm_lb2;
                }
gm_lb4:;
                {
                    uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t181 = (uint8_t)(t180 == ((uint8_t)40ULL));
                    if (!t181) {
                        goto gm_lb5;
                    }
                    {
                        void * t182 = gm_l0;
                        gm_tl874t2atnlh3 t183 = gm_l1;
                        void * t184 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t185)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t185, gm_srcn3jjc71a2bv3, 538, 43);
                        gm_b16_8 t186 = GM_LD(gm_b16_8, (((uint8_t *)t184) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&t186));
                        gm_f_sys_dest_rtrb14h((void *)&gm_l45, (void *)NULL, cx, NULL, t182, t183, t187);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t188 = (uint8_t)!((((uint8_t *)&gm_l45))[0] != 0);
                    if (t188) {
                    } else {
                        gm_t76123gfet73g t189 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l45) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t189);
                        goto gm_fdone;
                    }
                    gm_b16_8 t190 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l45) + 8));
                    gm_l19 = t190;
                    void * t191 = GM_LD(void *, ((uint8_t *)&gm_l19));
                    uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    void * t193 = gm_l0;
                    uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    uint64_t t195 = gm_f_cut_ucc2k5s(t193, t194);
                    uint64_t t196 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t197 = (uintptr_t)t195;
                    if (t196 > t197 || t197 > (uintptr_t)t192) gm_trap_slice(t196, t197, t192, gm_srcn3jjc71a2bv3, 539, 20);
                    uint64_t t198 = ((uintptr_t)t195) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t199;
                    GM_ST(void *, (uint8_t *)&t199, (void *)(((uint8_t *)t191 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t199 + 8, (uintptr_t)(t198));
                    gm_l20 = t199;
                    void * t200 = gm_l0;
                    void * t201 = (void *)((((uint8_t *)t200) + 1336) + 256);
                    int64_t t202 = gm_l14;
                    gm_tppo2hmut88dq t203 = gm_f_get_fqooi5f(t201, t202);
                    gm_l46 = t203;
                    uint8_t t204 = (uint8_t)((((uint8_t *)&gm_l46))[8] != 0);
                    if (t204) {
                        gm_tm98ap4112hee t205 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l46));
                        gm_l21 = t205;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    void * t206 = gm_l0;
                    uint64_t t207 = GM_LD(uint64_t, ((((uint8_t *)t206) + 1680) + 8));
                    uint8_t t208 = (t207 > ((uint64_t)1ULL));
                    if (t208) {
                        {
                            void * t209 = gm_l0;
                            gm_tl874t2atnlh3 t210 = gm_l1;
                            gm_tm98ap4112hee t211 = gm_l21;
                            gm_b16_8 t212 = gm_l20;
                            gm_t3olsle24rveu t213;
                            GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t213 + 0), t211);
                            GM_ST(gm_b16_8, ((uint8_t *)&t213 + 8), t212);
                            gm_tnp3hpcm9uhoi t214;
                            GM_ST(uint8_t, (uint8_t *)&t214 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t214 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t214 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)6ULL));
                            GM_ST(gm_t3olsle24rveu, ((uint8_t *)&t214 + 8), t213);
                            gm_f_on_host_thread_kmegc07((void *)&gm_l47, (void *)NULL, cx, NULL, t209, t210, &t214);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t215 = (uint8_t)!((((uint8_t *)&gm_l47))[0] != 0);
                        if (t215) {
                        } else {
                            gm_t76123gfet73g t216 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l47) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t216);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l48), (((uint8_t *)&gm_l47) + 8), 40);
                        }
                        {
                            int64_t t217 = GM_LD(int64_t, (((uint8_t *)&gm_l48) + 32));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                            GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t217);
                            goto gm_fdone;
                        }
                    }
                    {
                        gm_tm98ap4112hee t218 = gm_l21;
                        gm_b16_8 t219 = gm_l20;
                        int64_t t220 = gm_f_proc_read_kc2l8gi((void *)NULL, cx, NULL, t218, t219);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l39 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l39 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l39 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l39 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l39 + 24, 0);
                        ((uint8_t *)&gm_l39)[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&gm_l39 + 8), t220);
                    }
                    goto gm_lb2;
                }
gm_lb5:;
            }
            {
                {
                    uint8_t t221 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t222 = (uint8_t)(t221 == ((uint8_t)41ULL));
                    if (!t222) {
                        goto gm_lb6;
                    }
                    void * t223 = gm_l0;
                    void * t224 = (void *)((((uint8_t *)t223) + 1336) + 256);
                    int64_t t225 = gm_l14;
                    gm_tppo2hmut88dq t226 = gm_f_get_fqooi5f(t224, t225);
                    gm_l49 = t226;
                    uint8_t t227 = (uint8_t)((((uint8_t *)&gm_l49))[8] != 0);
                    if (t227) {
                        gm_tm98ap4112hee t228 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l49));
                        gm_l22 = t228;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    void * t229 = gm_l0;
                    uint64_t t230 = GM_LD(uint64_t, ((((uint8_t *)t229) + 1680) + 8));
                    uint8_t t231 = (t230 > ((uint64_t)1ULL));
                    if (t231) {
                        {
                            void * t232 = gm_l0;
                            gm_tl874t2atnlh3 t233 = gm_l1;
                            gm_tm98ap4112hee t234 = gm_l22;
                            gm_tnp3hpcm9uhoi t235;
                            GM_ST(uint8_t, (uint8_t *)&t235 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t235 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t235 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t235 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t235 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t235 + 0), ((uint8_t)8ULL));
                            GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t235 + 8), t234);
                            gm_f_on_host_thread_kmegc07((void *)&gm_l50, (void *)NULL, cx, NULL, t232, t233, &t235);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t236 = (uint8_t)!((((uint8_t *)&gm_l50))[0] != 0);
                        if (t236) {
                        } else {
                            gm_t76123gfet73g t237 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l50) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t237);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l51), (((uint8_t *)&gm_l50) + 8), 40);
                        }
                        int64_t t238 = GM_LD(int64_t, (((uint8_t *)&gm_l51) + 32));
                        gm_l23 = t238;
                    } else {
                        gm_tm98ap4112hee t239 = gm_l22;
                        gm_node *pn240 = gm_find(cx, 2119230);
                        if (!pn240) gm_trap("no handler installed for effect `Proc`", gm_srcn3jjc71a2bv3, 546, 112);
                        gm_tlmjd3nndlf3r t241;
                        t241 = ((gm_tlmjd3nndlf3r (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn240->clauses[4])(pn240->env, pn240->hctx, pn240, t239);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        int64_t t242 = gm_f_proc_status_7nq4d17(t241);
                        gm_l23 = t242;
                    }
                    void * t243 = gm_l0;
                    void * t244 = (void *)((((uint8_t *)t243) + 1336) + 256);
                    int64_t t245 = gm_l14;
                    gm_tppo2hmut88dq t246 = gm_f_remove_jvpr521(t244, t245);
                    int64_t t247 = gm_l23;
                    GM_ST(uint8_t, (uint8_t *)&gm_l39 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l39 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l39 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l39 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l39 + 24, 0);
                    ((uint8_t *)&gm_l39)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&gm_l39 + 8), t247);
                    goto gm_lb2;
                }
gm_lb6:;
                {
                    uint8_t t248 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t249 = (uint8_t)(t248 == ((uint8_t)43ULL));
                    if (!t249) {
                        goto gm_lb7;
                    }
                    void * t250 = gm_l0;
                    void * t251 = (void *)((((uint8_t *)t250) + 1336) + 256);
                    int64_t t252 = gm_l14;
                    gm_tppo2hmut88dq t253 = gm_f_get_fqooi5f(t251, t252);
                    gm_l52 = t253;
                    uint8_t t254 = (uint8_t)((((uint8_t *)&gm_l52))[8] != 0);
                    if (t254) {
                        gm_tm98ap4112hee t255 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l52));
                        gm_l24 = t255;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    gm_tm98ap4112hee t256 = gm_l24;
                    gm_node *pn257 = gm_find(cx, 2119230);
                    if (!pn257) gm_trap("no handler installed for effect `Proc`", gm_srcn3jjc71a2bv3, 552, 18);
                    gm_tr6norheal11n t258;
                    t258 = ((gm_tr6norheal11n (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn257->clauses[5])(pn257->env, pn257->hctx, pn257, t256);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l25 = t258;
                    uint8_t t259 = (uint8_t)!((((uint8_t *)&gm_l25))[0] != 0);
                    if (t259) {
                        gm_tqnlpelep1582 t260 = GM_LD(gm_tqnlpelep1582, (((uint8_t *)&gm_l25) + 4));
                        gm_l27 = t260;
                    } else {
                        gm_toe5fmr3vvf4d t261 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l25) + 4));
                        gm_l26 = t261;
                        gm_toe5fmr3vvf4d t262 = gm_l26;
                        int64_t t263 = gm_f_sys_code_cjtlfo1(t262);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t263);
                        goto gm_fdone;
                    }
                    uint8_t t264 = (uint8_t)((((uint8_t *)&gm_l27))[8] != 0);
                    if (t264) {
                        gm_tsoiri44d0i6q t265 = GM_LD(gm_tsoiri44d0i6q, ((uint8_t *)&gm_l27));
                        gm_l28 = t265;
                    } else {
                        unsigned __int128 n266 = (unsigned __int128)((uint64_t)33ULL);
                        if (n266 >= 64) gm_trap_shift((uint64_t)n266, "i64", gm_srcn3jjc71a2bv3, 554, 37);
                        int64_t r267 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n266);
                        bool o268 = (int64_t)(r267 >> (int)n266) != ((int64_t)1LL);
                        if (o268) gm_trap("integer overflow in `<<`", gm_srcn3jjc71a2bv3, 554, 37);
                        int64_t t269 = r267;
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t269);
                        goto gm_fdone;
                    }
                    void * t270 = gm_l0;
                    void * t271 = (void *)((((uint8_t *)t270) + 1336) + 256);
                    int64_t t272 = gm_l14;
                    gm_tppo2hmut88dq t273 = gm_f_remove_jvpr521(t271, t272);
                    {
                        {
                            uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                            uint8_t t275 = (uint8_t)(t274 == ((uint8_t)0ULL));
                            if (!t275) {
                                goto gm_lb9;
                            }
                            uint32_t t276 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 4));
                            gm_l29 = t276;
                            uint32_t t277 = gm_l29;
                            int64_t t278 = (int64_t)t277;
                            GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l53 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                            ((uint8_t *)&gm_l53)[0] = 0;
                            GM_ST(int64_t, ((uint8_t *)&gm_l53 + 8), t278);
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            uint8_t t279 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                            uint8_t t280 = (uint8_t)(t279 == ((uint8_t)1ULL));
                            if (!t280) {
                                goto gm_lb10;
                            }
                            int32_t t281 = GM_LD(int32_t, (((uint8_t *)&gm_l28) + 4));
                            gm_l30 = t281;
                            int32_t t282 = gm_l30;
                            int64_t t283 = (int64_t)t282;
                            unsigned __int128 n284 = (unsigned __int128)((uint64_t)32ULL);
                            if (n284 >= 64) gm_trap_shift((uint64_t)n284, "i64", gm_srcn3jjc71a2bv3, 558, 47);
                            int64_t r285 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n284);
                            bool o286 = (int64_t)(r285 >> (int)n284) != ((int64_t)1LL);
                            if (o286) gm_trap("integer overflow in `<<`", gm_srcn3jjc71a2bv3, 558, 47);
                            int64_t t287 = r285;
                            int64_t r288; bool o289 = __builtin_add_overflow(t283, t287, &r288);
                            if (o289) gm_trap("integer overflow in `+`", gm_srcn3jjc71a2bv3, 558, 35);
                            int64_t t290 = r288;
                            GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l53 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                            ((uint8_t *)&gm_l53)[0] = 0;
                            GM_ST(int64_t, ((uint8_t *)&gm_l53 + 8), t290);
                            goto gm_lb8;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 556, 13);
                    }
gm_lb8:;
                    memmove(((uint8_t *)&gm_l39), ((uint8_t *)&gm_l53), 32);
                    goto gm_lb2;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t291 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t292 = (uint8_t)(t291 == ((uint8_t)42ULL));
                    if (!t292) {
                        goto gm_lb11;
                    }
                    void * t293 = gm_l0;
                    void * t294 = (void *)((((uint8_t *)t293) + 1336) + 256);
                    int64_t t295 = gm_l14;
                    gm_tppo2hmut88dq t296 = gm_f_get_fqooi5f(t294, t295);
                    gm_l54 = t296;
                    uint8_t t297 = (uint8_t)((((uint8_t *)&gm_l54))[8] != 0);
                    if (t297) {
                        gm_tm98ap4112hee t298 = GM_LD(gm_tm98ap4112hee, ((uint8_t *)&gm_l54));
                        gm_l31 = t298;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
                        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), ((int64_t)-1009LL));
                        goto gm_fdone;
                    }
                    gm_tm98ap4112hee t299 = gm_l31;
                    gm_node *pn300 = gm_find(cx, 2119230);
                    if (!pn300) gm_trap("no handler installed for effect `Proc`", gm_srcn3jjc71a2bv3, 563, 22);
                    gm_ttln0d0hd70en t301;
                    t301 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn300->clauses[6])(pn300->env, pn300->hctx, pn300, t299);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    int64_t t302 = gm_f_sys_unit_nrsqciq(t301);
                    GM_ST(uint8_t, (uint8_t *)&gm_l39 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l39 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l39 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l39 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l39 + 24, 0);
                    ((uint8_t *)&gm_l39)[0] = 0;
                    GM_ST(int64_t, ((uint8_t *)&gm_l39 + 8), t302);
                    goto gm_lb2;
                }
gm_lb11:;
                {
                    {
                        void * t303 = gm_l0;
                        gm_tl874t2atnlh3 t304 = gm_l1;
                        gm_b16_8 t305;
                        GM_ST(void *, (uint8_t *)&t305, (void *)(gm_stfd80s46313k));
                        GM_ST(uintptr_t, (uint8_t *)&t305 + 8, (uintptr_t)(37));
                        gm_t76123gfet73g t306;
                        gm_f_trap_qh84l9d((void *)&t306, (void *)NULL, cx, NULL, t303, t304, t305);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l39 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l39 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l39 + 4, 0);
                        ((uint8_t *)&gm_l39)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l39 + 8), t306);
                    }
                    goto gm_lb2;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 524, 5);
            }
        }
gm_lb2:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l39), 32);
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
inline __attribute__((aligned(4))) void gm_f_sys_read_b0gj9fg(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_sys_read_b0gj9fg F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* vals */
    gm_b16_8 gm_l3; /* whole */
    GM_STACK_CHECK(&F, 567u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_td0ept12e7q8b gm_l6;
    gm_t0jbubompi7qd gm_l7;
    gm_t7eae7gj5k2n2 gm_l8;
    {
        void * t2 = gm_l0;
        gm_tl874t2atnlh3 t3 = gm_l1;
        void * t4 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t5)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t5, gm_srcn3jjc71a2bv3, 212, 35);
        gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t4) + (uintptr_t)((uint64_t)0ULL) * 16));
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
        gm_f_sys_dest_rtrb14h((void *)&gm_l6, (void *)NULL, cx, NULL, t2, t3, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t8) {
    } else {
        gm_t76123gfet73g t9 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l6) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t9);
        goto gm_fdone;
    }
    gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 8));
    gm_l3 = t10;
    void * t11 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    void * t13 = gm_l0;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t15 = gm_f_cut_ucc2k5s(t13, t14);
    uint64_t t16 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t17 = (uintptr_t)t15;
    if (t16 > t17 || t17 > (uintptr_t)t12) gm_trap_slice(t16, t17, t12, gm_srcn3jjc71a2bv3, 213, 12);
    uint64_t t18 = ((uintptr_t)t15) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t19;
    GM_ST(void *, (uint8_t *)&t19, (void *)(((uint8_t *)t11 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(t18));
    F.l4 = t19;
    void * t20 = gm_l0;
    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t20) + 1680) + 8));
    uint8_t t22 = (t21 > ((uint64_t)1ULL));
    if (t22) {
        {
            void * t23 = gm_l0;
            gm_tl874t2atnlh3 t24 = gm_l1;
            gm_b16_8 t25 = F.l4;
            gm_tnp3hpcm9uhoi t26;
            GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t26 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t26 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&t26 + 8), t25);
            gm_f_on_host_thread_kmegc07((void *)&gm_l7, (void *)NULL, cx, NULL, t23, t24, &t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
        if (t27) {
        } else {
            gm_t76123gfet73g t28 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l7) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t28);
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&gm_l8), (((uint8_t *)&gm_l7) + 8), 40);
        }
        {
            gm_thf5kr0is9u9i t29 = GM_LD(gm_thf5kr0is9u9i, ((uint8_t *)&gm_l8));
            int64_t t30 = gm_f_sys_count_50c5lcp(t29);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
            ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
            GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t30);
            goto gm_fdone;
        }
    }
    gm_toe5fmr3vvf4d t31;
    GM_ST(uint8_t, (uint8_t *)&t31 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t31 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t31 + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)12ULL));
    gm_thf5kr0is9u9i t32;
    GM_ST(uint8_t, (uint8_t *)&t32 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t32 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t32 + 4, 0);
    ((uint8_t *)&t32)[0] = 1;
    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t32 + 8), t31);
    F.l5 = t32;
    gm_closure t33 = ((gm_closure){(void *)gm_f_fn_t1fi1hd, (void *)&F.h, cx});
    gm_f_defaults_p077jgf(t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_thf5kr0is9u9i t34 = F.l5;
        int64_t t35 = gm_f_sys_count_50c5lcp(t34);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out))[0] = 0;
        GM_ST(int64_t, ((uint8_t *)&(*(gm_tarq9lp8tdk6f *)gm_out) + 8), t35);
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
extern __attribute__((aligned(4))) void gm_f_sys_ret_vpa2k8i(void * a0, gm_b16_8 a1, int64_t a2);
__attribute__((aligned(4))) void gm_f_sys_run_2vqjo3u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3, gm_b16_8 a4, gm_b16_8 a5) {
    struct gm_fr_sys_run_2vqjo3u F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t9qkh0rsooc8d gm_l2; /* op */
    gm_b16_8 gm_l3; /* args */
    gm_b16_8 gm_l4; /* vals */
    gm_b16_8 gm_l5; /* dst */
    int64_t gm_l6; /* n */
    uint64_t gm_l7; /* now */
    uint64_t gm_l8; /* base */
    gm_b16_8 gm_l9; /* buf */
    gm_b16_8 gm_l10; /* data */
    int64_t gm_l11; /* fd */
    gm_tcc1rq4n1avb2 gm_l13; /* s */
    GM_STACK_CHECK(&F, 1913u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tarq9lp8tdk6f gm_l14;
    gm_t4ce0jd3tdro4 gm_l15;
    uint8_t gm_l16;
    gm_td0ept12e7q8b gm_l17;
    gm_td0ept12e7q8b gm_l18;
    gm_t9qkh0rsooc8d gm_l19;
    int64_t gm_l20;
    gm_tarq9lp8tdk6f gm_l21;
    gm_tarq9lp8tdk6f gm_l22;
    gm_tarq9lp8tdk6f gm_l23;
    {
        gm_l6 = ((int64_t)0LL);
        {
            {
                {
                    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t70 = (uint8_t)(t69 == ((uint8_t)0ULL));
                    if (!t70) {
                        goto gm_lb2;
                    }
                    void * t71 = gm_l0;
                    gm_tl874t2atnlh3 t72 = gm_l1;
                    gm_b16_8 t73 = gm_l4;
                    gm_f_sys_read_b0gj9fg((void *)&gm_l14, (void *)NULL, cx, NULL, t71, t72, t73);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t74 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                    if (t74) {
                    } else {
                        gm_t76123gfet73g t75 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l14) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t75);
                        goto gm_fdone;
                    }
                    int64_t t76 = GM_LD(int64_t, (((uint8_t *)&gm_l14) + 8));
                    gm_l6 = t76;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t78 = (uint8_t)(t77 == ((uint8_t)1ULL));
                    if (!t78) {
                        goto gm_lb3;
                    }
                    gm_node *pn79 = gm_find(cx, 1579066750);
                    if (!pn79) gm_trap("no handler installed for effect `Clock`", gm_srcn3jjc71a2bv3, 156, 20);
                    gm_t4ce0jd3tdro4 t80;
                    t80 = ((gm_t4ce0jd3tdro4 (*)(void *, gm_node *, gm_node *))pn79->clauses[0])(pn79->env, pn79->hctx, pn79);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t80;
                    uint64_t t81 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                    gm_l7 = t81;
                    void * t82 = gm_l0;
                    {
                        {
                            uint8_t t83 = (uint8_t)((((((uint8_t *)t82) + 1336) + 328))[8] != 0);
                            if (t83) {
                                goto gm_lb5;
                            }
                            gm_l16 = ((uint8_t)1);
                            goto gm_lb4;
                        }
gm_lb5:;
                        {
                            gm_l16 = ((uint8_t)0);
                            goto gm_lb4;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 157, 16);
                    }
gm_lb4:;
                    uint8_t t84 = gm_l16;
                    if (t84) {
                        void * t85 = gm_l0;
                        uint64_t t86 = gm_l7;
                        gm_tf5srh4mp4b3i t87;
                        GM_ST(uint8_t, (uint8_t *)&t87 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t87 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t87 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t87), t86);
                        ((uint8_t *)&t87)[8] = 1;
                        GM_ST(gm_tf5srh4mp4b3i, ((((uint8_t *)t85) + 1336) + 328), t87);
                    }
                    void * t88 = gm_l0;
                    uint8_t t89 = (uint8_t)((((((uint8_t *)t88) + 1336) + 328))[8] != 0);
                    if (t89) {
                        uint64_t t90 = GM_LD(uint64_t, ((((uint8_t *)t88) + 1336) + 328));
                        gm_l8 = t90;
                    } else {
                        gm_l8 = ((uint64_t)0ULL);
                    }
                    void * t91 = gm_l0;
                    gm_b16_8 t92 = gm_l5;
                    uint64_t t93 = gm_l7;
                    uint64_t t94 = gm_l8;
                    uint64_t t95 = (uint64_t)((uint64_t)t93 - (uint64_t)t94);
                    unsigned __int128 t96 = (unsigned __int128)t95;
                    gm_f_put_uint_cddin99(t91, t92, t96);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
gm_lb3:;
                {
                    uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t98 = (uint8_t)(t97 == ((uint8_t)2ULL));
                    if (!t98) {
                        goto gm_lb7;
                    }
                    gm_node *pn99 = gm_find(cx, 1579066750);
                    if (!pn99) gm_trap("no handler installed for effect `Clock`", gm_srcn3jjc71a2bv3, 162, 29);
                    int64_t t100;
                    t100 = ((int64_t (*)(void *, gm_node *, gm_node *))pn99->clauses[1])(pn99->env, pn99->hctx, pn99);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l6 = t100;
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t102 = (uint8_t)(t101 == ((uint8_t)3ULL));
                    if (!t102) {
                        goto gm_lb8;
                    }
                    void * t103 = gm_l0;
                    gm_tl874t2atnlh3 t104 = gm_l1;
                    void * t105 = gm_l0;
                    void * t106 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t107)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t107, gm_srcn3jjc71a2bv3, 164, 45);
                    gm_b16_8 t108 = GM_LD(gm_b16_8, (((uint8_t *)t106) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&t108));
                    unsigned __int128 t110 = gm_f_get_uint_bq8c4b7(t105, t109);
                    if (!((unsigned __int128)(t110) <= (((unsigned __int128)0ULL << 64) | 18446744073709551615ULL))) gm_trap("integer conversion out of range", gm_srcn3jjc71a2bv3, 164, 34);
                    uint64_t t111 = (uint64_t)t110;
                    gm_f_sleep_gqtie06((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t103, t104, t111);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t113 = (uint8_t)(t112 == ((uint8_t)4ULL));
                    if (!t113) {
                        goto gm_lb9;
                    }
                    {
                        void * t114 = gm_l0;
                        gm_tl874t2atnlh3 t115 = gm_l1;
                        void * t116 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t117, gm_srcn3jjc71a2bv3, 167, 41);
                        gm_b16_8 t118 = GM_LD(gm_b16_8, (((uint8_t *)t116) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&t118));
                        gm_f_sys_dest_rtrb14h((void *)&gm_l17, (void *)NULL, cx, NULL, t114, t115, t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t120 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                    if (t120) {
                    } else {
                        gm_t76123gfet73g t121 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l17) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t121);
                        goto gm_fdone;
                    }
                    gm_b16_8 t122 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l17) + 8));
                    gm_l9 = t122;
                    gm_b16_8 t123 = gm_l9;
                    gm_node *pn124 = gm_find(cx, 1087599154);
                    if (!pn124) gm_trap("no handler installed for effect `Rand`", gm_srcn3jjc71a2bv3, 168, 13);
                    gm_b0_1 t125;
                    t125 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))pn124->clauses[0])(pn124->env, pn124->hctx, pn124, t123);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                }
gm_lb9:;
                {
                    uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t127 = (uint8_t)(t126 == ((uint8_t)54ULL));
                    if (!t127) {
                        goto gm_lb10;
                    }
                    {
                        void * t128 = gm_l0;
                        gm_tl874t2atnlh3 t129 = gm_l1;
                        void * t130 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t131)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t131, gm_srcn3jjc71a2bv3, 172, 41);
                        gm_b16_8 t132 = GM_LD(gm_b16_8, (((uint8_t *)t130) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&t132));
                        gm_f_sys_src_5svsr6i((void *)&gm_l18, (void *)NULL, cx, NULL, t128, t129, t133);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t134 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                    if (t134) {
                    } else {
                        gm_t76123gfet73g t135 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l18) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t135);
                        goto gm_fdone;
                    }
                    gm_b16_8 t136 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
                    gm_l10 = t136;
                    void * t137 = gm_l0;
                    void * t138 = gm_l0;
                    void * t139 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t140)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t140, gm_srcn3jjc71a2bv3, 173, 40);
                    void * t141 = GM_LD(void *, (((uint8_t *)t139) + (uintptr_t)((uint64_t)0ULL) * 8));
                    gm_t88rcucg1b7uk t142 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t141) + 56));
                    void * t143 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t144, gm_srcn3jjc71a2bv3, 173, 52);
                    gm_b16_8 t145 = GM_LD(gm_b16_8, (((uint8_t *)t143) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&t145));
                    int64_t t147 = gm_f_sys_int_32e79ed(t138, GM_CONV(gm_csguankko4lmhd, t142), t146);
                    uint8_t t148 = ((t147 == ((int64_t)2LL)));
                    if (t148) {
                        gm_t9qkh0rsooc8d t149;
                        GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)1ULL));
                        gm_l19 = t149;
                    } else {
                        gm_t9qkh0rsooc8d t150;
                        GM_ST(uint8_t, ((uint8_t *)&t150 + 0), ((uint8_t)0ULL));
                        gm_l19 = t150;
                    }
                    gm_t9qkh0rsooc8d t151 = gm_l19;
                    gm_b16_8 t152 = gm_l10;
                    gm_b0_1 t153 = gm_f_host_write_r26no87((void *)NULL, cx, NULL, t137, t151, t152);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                }
gm_lb10:;
            }
            {
                {
                    uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t155 = (uint8_t)(t154 == ((uint8_t)53ULL));
                    if (!t155) {
                        goto gm_lb11;
                    }
                    uint32_t t156 = gm_f_cpu_count_0o5882g();
                    int64_t t157 = (int64_t)t156;
                    gm_l6 = t157;
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t158 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t159 = (uint8_t)(t158 == ((uint8_t)55ULL));
                    if (!t159) {
                        goto gm_lb12;
                    }
                    void * t160 = gm_l0;
                    void * t161 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t162)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t162, gm_srcn3jjc71a2bv3, 179, 30);
                    void * t163 = GM_LD(void *, (((uint8_t *)t161) + (uintptr_t)((uint64_t)0ULL) * 8));
                    gm_t88rcucg1b7uk t164 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t163) + 56));
                    void * t165 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t166)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t166, gm_srcn3jjc71a2bv3, 179, 42);
                    gm_b16_8 t167 = GM_LD(gm_b16_8, (((uint8_t *)t165) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t168 = GM_LD(gm_b16_8, ((uint8_t *)&t167));
                    int64_t t169 = gm_f_sys_int_32e79ed(t160, GM_CONV(gm_csguankko4lmhd, t164), t168);
                    gm_l11 = t169;
                    gm_t736djc66po0l t170;
                    memset(&t170, 0, sizeof t170);
                    F.l12 = t170;
                    int64_t t171 = gm_l11;
                    uint8_t t172 = ((t171 == ((int64_t)0LL)));
                    if (t172) {
                        gm_closure t173 = ((gm_closure){(void *)gm_f_fn_g1k3oan, (void *)&F.h, cx});
                        gm_f_defaults_p077jgf(t173);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        void * t174 = gm_l0;
                        int64_t t175 = gm_l11;
                        uint8_t t176 = ((t175 == ((int64_t)2LL)));
                        gm_t736djc66po0l t177 = gm_f_host_terminal_tls2pp5((void *)NULL, cx, NULL, t174, t176);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l12 = t177;
                    }
                    {
                        {
                            uint8_t t178 = (uint8_t)((((uint8_t *)&F.l12))[8] != 0);
                            if (!t178) {
                                goto gm_lb14;
                            }
                            gm_tcc1rq4n1avb2 t179 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)&F.l12));
                            gm_l13 = t179;
                            uint32_t t180 = GM_LD(uint32_t, ((uint8_t *)&gm_l13));
                            int64_t t181 = (int64_t)t180;
                            unsigned __int128 n182 = (unsigned __int128)((uint64_t)32ULL);
                            if (n182 >= 64) gm_trap_shift((uint64_t)n182, "i64", gm_srcn3jjc71a2bv3, 186, 30);
                            int64_t r183 = (int64_t)((uint64_t)t181 << (int)n182);
                            bool o184 = (int64_t)(r183 >> (int)n182) != t181;
                            if (o184) gm_trap("integer overflow in `<<`", gm_srcn3jjc71a2bv3, 186, 30);
                            int64_t t185 = r183;
                            uint32_t t186 = GM_LD(uint32_t, (((uint8_t *)&gm_l13) + 4));
                            int64_t t187 = (int64_t)t186;
                            int64_t t188 = (int64_t)(t185 | t187);
                            gm_l20 = t188;
                            goto gm_lb13;
                        }
gm_lb14:;
                        gm_l20 = ((int64_t)-1LL);
                    }
gm_lb13:;
                    int64_t t189 = gm_l20;
                    gm_l6 = t189;
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    {
                        {
                            uint8_t t190 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t191 = (uint8_t)(t190 == ((uint8_t)56ULL));
                            if (!t191) {
                                goto gm_lb17;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            uint8_t t192 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t193 = (uint8_t)(t192 == ((uint8_t)57ULL));
                            if (!t193) {
                                goto gm_lb18;
                            }
                            goto gm_lb16;
                        }
gm_lb18:;
                        goto gm_lb15;
                    }
gm_lb16:;
                    gm_l6 = ((int64_t)-1LL);
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    {
                        {
                            uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t195 = (uint8_t)(t194 == ((uint8_t)5ULL));
                            if (!t195) {
                                goto gm_lb21;
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                        {
                            uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t197 = (uint8_t)(t196 == ((uint8_t)6ULL));
                            if (!t197) {
                                goto gm_lb22;
                            }
                            goto gm_lb20;
                        }
gm_lb22:;
                        {
                            uint8_t t198 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t199 = (uint8_t)(t198 == ((uint8_t)7ULL));
                            if (!t199) {
                                goto gm_lb23;
                            }
                            goto gm_lb20;
                        }
gm_lb23:;
                        {
                            uint8_t t200 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t201 = (uint8_t)(t200 == ((uint8_t)8ULL));
                            if (!t201) {
                                goto gm_lb24;
                            }
                            goto gm_lb20;
                        }
gm_lb24:;
                        {
                            uint8_t t202 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t203 = (uint8_t)(t202 == ((uint8_t)9ULL));
                            if (!t203) {
                                goto gm_lb25;
                            }
                            goto gm_lb20;
                        }
gm_lb25:;
                        {
                            uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t205 = (uint8_t)(t204 == ((uint8_t)10ULL));
                            if (!t205) {
                                goto gm_lb26;
                            }
                            goto gm_lb20;
                        }
gm_lb26:;
                        {
                            uint8_t t206 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t207 = (uint8_t)(t206 == ((uint8_t)11ULL));
                            if (!t207) {
                                goto gm_lb27;
                            }
                            goto gm_lb20;
                        }
gm_lb27:;
                        {
                            uint8_t t208 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t209 = (uint8_t)(t208 == ((uint8_t)12ULL));
                            if (!t209) {
                                goto gm_lb28;
                            }
                            goto gm_lb20;
                        }
gm_lb28:;
                        {
                            uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t211 = (uint8_t)(t210 == ((uint8_t)13ULL));
                            if (!t211) {
                                goto gm_lb29;
                            }
                            goto gm_lb20;
                        }
gm_lb29:;
                        {
                            uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t213 = (uint8_t)(t212 == ((uint8_t)14ULL));
                            if (!t213) {
                                goto gm_lb30;
                            }
                            goto gm_lb20;
                        }
gm_lb30:;
                        {
                            uint8_t t214 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t215 = (uint8_t)(t214 == ((uint8_t)15ULL));
                            if (!t215) {
                                goto gm_lb31;
                            }
                            goto gm_lb20;
                        }
gm_lb31:;
                        {
                            uint8_t t216 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t217 = (uint8_t)(t216 == ((uint8_t)16ULL));
                            if (!t217) {
                                goto gm_lb32;
                            }
                            goto gm_lb20;
                        }
gm_lb32:;
                        {
                            uint8_t t218 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t219 = (uint8_t)(t218 == ((uint8_t)17ULL));
                            if (!t219) {
                                goto gm_lb33;
                            }
                            goto gm_lb20;
                        }
gm_lb33:;
                        {
                            uint8_t t220 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t221 = (uint8_t)(t220 == ((uint8_t)18ULL));
                            if (!t221) {
                                goto gm_lb34;
                            }
                            goto gm_lb20;
                        }
gm_lb34:;
                        {
                            uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t223 = (uint8_t)(t222 == ((uint8_t)19ULL));
                            if (!t223) {
                                goto gm_lb35;
                            }
                            goto gm_lb20;
                        }
gm_lb35:;
                        {
                            uint8_t t224 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t225 = (uint8_t)(t224 == ((uint8_t)20ULL));
                            if (!t225) {
                                goto gm_lb36;
                            }
                            goto gm_lb20;
                        }
gm_lb36:;
                        {
                            uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t227 = (uint8_t)(t226 == ((uint8_t)21ULL));
                            if (!t227) {
                                goto gm_lb37;
                            }
                            goto gm_lb20;
                        }
gm_lb37:;
                        {
                            uint8_t t228 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t229 = (uint8_t)(t228 == ((uint8_t)22ULL));
                            if (!t229) {
                                goto gm_lb38;
                            }
                            goto gm_lb20;
                        }
gm_lb38:;
                        {
                            uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t231 = (uint8_t)(t230 == ((uint8_t)23ULL));
                            if (!t231) {
                                goto gm_lb39;
                            }
                            goto gm_lb20;
                        }
gm_lb39:;
                        {
                            uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t233 = (uint8_t)(t232 == ((uint8_t)24ULL));
                            if (!t233) {
                                goto gm_lb40;
                            }
                            goto gm_lb20;
                        }
gm_lb40:;
                        {
                            uint8_t t234 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t235 = (uint8_t)(t234 == ((uint8_t)25ULL));
                            if (!t235) {
                                goto gm_lb41;
                            }
                            goto gm_lb20;
                        }
gm_lb41:;
                        {
                            uint8_t t236 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t237 = (uint8_t)(t236 == ((uint8_t)26ULL));
                            if (!t237) {
                                goto gm_lb42;
                            }
                            goto gm_lb20;
                        }
gm_lb42:;
                        goto gm_lb19;
                    }
gm_lb20:;
                    void * t238 = gm_l0;
                    gm_tl874t2atnlh3 t239 = gm_l1;
                    gm_t9qkh0rsooc8d t240 = gm_l2;
                    gm_b16_8 t241 = gm_l3;
                    gm_b16_8 t242 = gm_l4;
                    gm_f_sys_fs_u0grkf6((void *)&gm_l21, (void *)NULL, cx, NULL, t238, t239, t240, t241, t242);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t243 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                    if (t243) {
                    } else {
                        gm_t76123gfet73g t244 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l21) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t244);
                        goto gm_fdone;
                    }
                    int64_t t245 = GM_LD(int64_t, (((uint8_t *)&gm_l21) + 8));
                    gm_l6 = t245;
                    goto gm_lb1;
                }
gm_lb19:;
            }
            {
                {
                    {
                        {
                            uint8_t t246 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t247 = (uint8_t)(t246 == ((uint8_t)27ULL));
                            if (!t247) {
                                goto gm_lb45;
                            }
                            goto gm_lb44;
                        }
gm_lb45:;
                        {
                            uint8_t t248 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t249 = (uint8_t)(t248 == ((uint8_t)28ULL));
                            if (!t249) {
                                goto gm_lb46;
                            }
                            goto gm_lb44;
                        }
gm_lb46:;
                        {
                            uint8_t t250 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t251 = (uint8_t)(t250 == ((uint8_t)29ULL));
                            if (!t251) {
                                goto gm_lb47;
                            }
                            goto gm_lb44;
                        }
gm_lb47:;
                        {
                            uint8_t t252 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t253 = (uint8_t)(t252 == ((uint8_t)30ULL));
                            if (!t253) {
                                goto gm_lb48;
                            }
                            goto gm_lb44;
                        }
gm_lb48:;
                        {
                            uint8_t t254 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t255 = (uint8_t)(t254 == ((uint8_t)31ULL));
                            if (!t255) {
                                goto gm_lb49;
                            }
                            goto gm_lb44;
                        }
gm_lb49:;
                        {
                            uint8_t t256 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t257 = (uint8_t)(t256 == ((uint8_t)32ULL));
                            if (!t257) {
                                goto gm_lb50;
                            }
                            goto gm_lb44;
                        }
gm_lb50:;
                        {
                            uint8_t t258 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t259 = (uint8_t)(t258 == ((uint8_t)33ULL));
                            if (!t259) {
                                goto gm_lb51;
                            }
                            goto gm_lb44;
                        }
gm_lb51:;
                        {
                            uint8_t t260 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t261 = (uint8_t)(t260 == ((uint8_t)34ULL));
                            if (!t261) {
                                goto gm_lb52;
                            }
                            goto gm_lb44;
                        }
gm_lb52:;
                        {
                            uint8_t t262 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t263 = (uint8_t)(t262 == ((uint8_t)35ULL));
                            if (!t263) {
                                goto gm_lb53;
                            }
                            goto gm_lb44;
                        }
gm_lb53:;
                        {
                            uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t265 = (uint8_t)(t264 == ((uint8_t)36ULL));
                            if (!t265) {
                                goto gm_lb54;
                            }
                            goto gm_lb44;
                        }
gm_lb54:;
                        goto gm_lb43;
                    }
gm_lb44:;
                    void * t266 = gm_l0;
                    gm_tl874t2atnlh3 t267 = gm_l1;
                    gm_t9qkh0rsooc8d t268 = gm_l2;
                    gm_b16_8 t269 = gm_l3;
                    gm_b16_8 t270 = gm_l4;
                    gm_f_sys_net_aff7h5l((void *)&gm_l22, (void *)NULL, cx, NULL, t266, t267, t268, t269, t270);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t271 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                    if (t271) {
                    } else {
                        gm_t76123gfet73g t272 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l22) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t272);
                        goto gm_fdone;
                    }
                    int64_t t273 = GM_LD(int64_t, (((uint8_t *)&gm_l22) + 8));
                    gm_l6 = t273;
                    goto gm_lb1;
                }
gm_lb43:;
                {
                    {
                        {
                            uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t275 = (uint8_t)(t274 == ((uint8_t)37ULL));
                            if (!t275) {
                                goto gm_lb57;
                            }
                            goto gm_lb56;
                        }
gm_lb57:;
                        {
                            uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t277 = (uint8_t)(t276 == ((uint8_t)38ULL));
                            if (!t277) {
                                goto gm_lb58;
                            }
                            goto gm_lb56;
                        }
gm_lb58:;
                        {
                            uint8_t t278 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t279 = (uint8_t)(t278 == ((uint8_t)39ULL));
                            if (!t279) {
                                goto gm_lb59;
                            }
                            goto gm_lb56;
                        }
gm_lb59:;
                        {
                            uint8_t t280 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t281 = (uint8_t)(t280 == ((uint8_t)40ULL));
                            if (!t281) {
                                goto gm_lb60;
                            }
                            goto gm_lb56;
                        }
gm_lb60:;
                        {
                            uint8_t t282 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t283 = (uint8_t)(t282 == ((uint8_t)41ULL));
                            if (!t283) {
                                goto gm_lb61;
                            }
                            goto gm_lb56;
                        }
gm_lb61:;
                        {
                            uint8_t t284 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t285 = (uint8_t)(t284 == ((uint8_t)43ULL));
                            if (!t285) {
                                goto gm_lb62;
                            }
                            goto gm_lb56;
                        }
gm_lb62:;
                        {
                            uint8_t t286 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t287 = (uint8_t)(t286 == ((uint8_t)42ULL));
                            if (!t287) {
                                goto gm_lb63;
                            }
                            goto gm_lb56;
                        }
gm_lb63:;
                        goto gm_lb55;
                    }
gm_lb56:;
                    void * t288 = gm_l0;
                    gm_tl874t2atnlh3 t289 = gm_l1;
                    gm_t9qkh0rsooc8d t290 = gm_l2;
                    gm_b16_8 t291 = gm_l3;
                    gm_b16_8 t292 = gm_l4;
                    gm_f_sys_proc_jhdp277((void *)&gm_l23, (void *)NULL, cx, NULL, t288, t289, t290, t291, t292);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t293 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
                    if (t293) {
                    } else {
                        gm_t76123gfet73g t294 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l23) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t294);
                        goto gm_fdone;
                    }
                    int64_t t295 = GM_LD(int64_t, (((uint8_t *)&gm_l23) + 8));
                    gm_l6 = t295;
                    goto gm_lb1;
                }
gm_lb55:;
            }
            {
                {
                    uint8_t t296 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t297 = (uint8_t)(t296 == ((uint8_t)44ULL));
                    if (!t297) {
                        goto gm_lb64;
                    }
                    void * t298 = gm_l0;
                    gm_tl874t2atnlh3 t299 = gm_l1;
                    gm_t9qkh0rsooc8d t300;
                    GM_ST(uint8_t, ((uint8_t *)&t300 + 0), ((uint8_t)2ULL));
                    gm_b16_8 t301 = gm_f_empty_slice_2p7d2kv();
                    gm_b16_8 t302 = GM_LD(gm_b16_8, ((uint8_t *)&t301));
                    gm_b16_8 t303 = gm_l5;
                    gm_f_perform_native_2ppar83((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t298, t299, t300, ((uint32_t)0ULL), t302, t303);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb64:;
                {
                    uint8_t t304 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t305 = (uint8_t)(t304 == ((uint8_t)45ULL));
                    if (!t305) {
                        goto gm_lb65;
                    }
                    void * t306 = gm_l0;
                    gm_tl874t2atnlh3 t307 = gm_l1;
                    gm_b16_8 t308 = gm_l4;
                    gm_b16_8 t309 = gm_l5;
                    gm_t9qkh0rsooc8d t310;
                    GM_ST(uint8_t, ((uint8_t *)&t310 + 0), ((uint8_t)2ULL));
                    gm_f_perform_native_2ppar83((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t306, t307, t310, ((uint32_t)1ULL), t308, t309);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb65:;
                {
                    uint8_t t311 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t312 = (uint8_t)(t311 == ((uint8_t)46ULL));
                    if (!t312) {
                        goto gm_lb66;
                    }
                    void * t313 = gm_l0;
                    void * t314 = gm_l0;
                    void * t315 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t316 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t316)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t316, gm_srcn3jjc71a2bv3, 195, 52);
                    gm_b16_8 t317 = GM_LD(gm_b16_8, (((uint8_t *)t315) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t318 = GM_LD(gm_b16_8, ((uint8_t *)&t317));
                    unsigned __int128 t319 = gm_f_get_uint_bq8c4b7(t314, t318);
                    if (!((unsigned __int128)(t319) <= (((unsigned __int128)0ULL << 64) | 255ULL))) gm_trap("integer conversion out of range", gm_srcn3jjc71a2bv3, 195, 41);
                    uint8_t t320 = (uint8_t)t319;
                    gm_f_env_exit_prbvpjt((void *)&(*(gm_tcfa6l7reoosn *)gm_out), t313, t320);
                    goto gm_fdone;
                }
gm_lb66:;
                {
                    void * t321 = gm_l0;
                    gm_tl874t2atnlh3 t322 = gm_l1;
                    gm_b16_8 t323;
                    GM_ST(void *, (uint8_t *)&t323, (void *)(gm_s27n8348bef64));
                    GM_ST(uintptr_t, (uint8_t *)&t323 + 8, (uintptr_t)(62));
                    gm_t76123gfet73g t324;
                    gm_f_trap_qh84l9d((void *)&t324, (void *)NULL, cx, NULL, t321, t322, t323);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t324);
                    goto gm_fdone;
                }
gm_lb67:;
                gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 153, 5);
            }
        }
gm_lb1:;
    }
    {
        void * t325 = gm_l0;
        gm_b16_8 t326 = gm_l5;
        int64_t t327 = gm_l6;
        gm_f_sys_ret_vpa2k8i(t325, t326, t327);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_sys_src_5svsr6i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_sys_src_5svsr6i F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* b */
    gm_t2lqu8jsj511d gm_l3; /* sp */
    gm_b16_8 gm_l5; /* v */
    GM_STACK_CHECK(&F, 281u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t934k1j7u70ct gm_l6;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l2;
    gm_t2lqu8jsj511d t4 = gm_f_slice_parts_1se5hu4(t2, t3);
    gm_l3 = t4;
    {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 112);
        uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        gm_f_read_u6r4vns((void *)&gm_l6, t6, t7, t8, ((uint64_t)1ULL));
    }
    uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 8));
        gm_l5 = t10;
    } else {
        {
            memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l6) + 8), 40);
        }
        {
            void * t11 = gm_l0;
            gm_tl874t2atnlh3 t12 = gm_l1;
            gm_t76123gfet73g t13;
            gm_f_mem_trap_ecogko0((void *)&t13, (void *)NULL, cx, NULL, t11, t12, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l4)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 8), t13);
            goto gm_fdone;
        }
    }
    {
        gm_b16_8 t14 = gm_l5;
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 8), t15);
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
inline __attribute__((aligned(4))) void gm_f_sys_state_cvl1lvl(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_sys_state_cvl1lvl F;
    GM_STACK_CHECK(&F, 336u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_ti1pf1a08scv7 t2;
    gm_f_hash_map_3sndrtb((void *)&t2, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t3;
    gm_f_hash_map_irh77t1((void *)&t3, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t4;
    gm_f_hash_map_abi2bn7((void *)&t4, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t5;
    gm_f_hash_map_ql49boo((void *)&t5, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t6;
    gm_f_hash_map_3d5nsdr((void *)&t6, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tf5srh4mp4b3i t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 0), t2);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 64), t3);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 128), t4);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 192), t5);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 256), t6);
    GM_ST(int64_t, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 320), ((int64_t)0LL));
    GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 328), t7);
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
inline __attribute__((aligned(4))) void gm_f_sys_state_cvl1lvl_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_sys_state_cvl1lvl F;
    GM_STACK_CHECK(&F, 336u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_ti1pf1a08scv7 t2;
    gm_f_hash_map_3sndrtb_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t3;
    gm_f_hash_map_irh77t1_s8bq5vr((void *)&t3, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t4;
    gm_f_hash_map_abi2bn7_s8bq5vr((void *)&t4, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t5;
    gm_f_hash_map_ql49boo_s8bq5vr((void *)&t5, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t6;
    gm_f_hash_map_3d5nsdr_s8bq5vr((void *)&t6, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tf5srh4mp4b3i t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 0), t2);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 64), t3);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 128), t4);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 192), t5);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 256), t6);
    GM_ST(int64_t, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 320), ((int64_t)0LL));
    GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 328), t7);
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
inline __attribute__((aligned(4))) void gm_f_sys_state_cvl1lvl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_sys_state_cvl1lvl F;
    GM_STACK_CHECK(&F, 336u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_ti1pf1a08scv7 t2;
    gm_f_hash_map_3sndrtb_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t3;
    gm_f_hash_map_irh77t1_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t4;
    gm_f_hash_map_abi2bn7_sso7d0d((void *)&t4, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t5;
    gm_f_hash_map_ql49boo_sso7d0d((void *)&t5, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ti1pf1a08scv7 t6;
    gm_f_hash_map_3d5nsdr_sso7d0d((void *)&t6, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tf5srh4mp4b3i t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 0), t2);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 64), t3);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 128), t4);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 192), t5);
    GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 256), t6);
    GM_ST(int64_t, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 320), ((int64_t)0LL));
    GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&(*(gm_tq0r6v44mpe5c *)gm_out) + 328), t7);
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
extern __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_sys_stdio_nsl9o9u(uint32_t a0);
__attribute__((aligned(4))) void gm_f_sys_strings_r85ragc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_sys_strings_r85ragc F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* b */
    gm_t2lqu8jsj511d gm_l3; /* sp */
    uint64_t gm_l4; /* ps */
    gm_b16_8 gm_l6; /* items */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    gm_b16_8 gm_l11; /* s */
    GM_STACK_CHECK(&F, 751u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t934k1j7u70ct gm_l12;
    gm_td0ept12e7q8b gm_l13;
    void * t7 = gm_l0;
    gm_b16_8 t8 = gm_l2;
    gm_t2lqu8jsj511d t9 = gm_f_slice_parts_1se5hu4(t7, t8);
    gm_l3 = t9;
    void * t10 = gm_l0;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t10) + 104));
    uint64_t t12 = gm_f_us_cuv01fp(t11);
    gm_l4 = t12;
    {
        void * t13 = gm_l0;
        void * t14 = (void *)(((uint8_t *)t13) + 112);
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t17 = gm_l4;
        uint64_t r18; bool o19 = __builtin_mul_overflow(((uint64_t)2ULL), t17, &r18);
        if (o19) gm_trap("integer overflow in `*`", gm_srcn3jjc71a2bv3, 141, 47);
        uint64_t t20 = r18;
        uint64_t t21 = (uint64_t)t20;
        uint64_t r22; bool o23 = __builtin_mul_overflow(t16, t21, &r22);
        uint64_t t24 = o23 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r22;
        gm_f_read_u6r4vns((void *)&gm_l12, t14, t15, t24, ((uint64_t)1ULL));
    }
    uint8_t t25 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t25) {
        gm_b16_8 t26 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
        gm_l6 = t26;
    } else {
        {
            memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l12) + 8), 40);
        }
        {
            void * t27 = gm_l0;
            gm_tl874t2atnlh3 t28 = gm_l1;
            gm_t76123gfet73g t29;
            gm_f_mem_trap_ecogko0((void *)&t29, (void *)NULL, cx, NULL, t27, t28, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l5)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 8), t29);
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t30;
        gm_f_list_epvducg((void *)&t30, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t30;
    }
    gm_l9 = ((uint64_t)0ULL);
    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t32 = gm_f_us_cuv01fp(t31);
    gm_l8 = t32;
    {
        for (;;) {
            uint64_t t33 = gm_l9;
            uint64_t t34 = gm_l8;
            uint8_t t35 = (t33 < t34);
            if (!t35) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t36 = gm_l9;
                        gm_l10 = t36;
                        void * t37 = gm_l0;
                        gm_tl874t2atnlh3 t38 = gm_l1;
                        void * t39 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t41 = gm_l10;
                        uint64_t r42; bool o43 = __builtin_mul_overflow(t41, ((uint64_t)2ULL), &r42);
                        if (o43) gm_trap("integer overflow in `*`", gm_srcn3jjc71a2bv3, 144, 40);
                        uint64_t t44 = r42;
                        uint64_t t45 = gm_l4;
                        uint64_t r46; bool o47 = __builtin_mul_overflow(t44, t45, &r46);
                        if (o47) gm_trap("integer overflow in `*`", gm_srcn3jjc71a2bv3, 144, 40);
                        uint64_t t48 = r46;
                        uint64_t t49 = gm_l10;
                        uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
                        if (o51) gm_trap("integer overflow in `+`", gm_srcn3jjc71a2bv3, 144, 53);
                        uint64_t t52 = r50;
                        uint64_t r53; bool o54 = __builtin_mul_overflow(t52, ((uint64_t)2ULL), &r53);
                        if (o54) gm_trap("integer overflow in `*`", gm_srcn3jjc71a2bv3, 144, 52);
                        uint64_t t55 = r53;
                        uint64_t t56 = gm_l4;
                        uint64_t r57; bool o58 = __builtin_mul_overflow(t55, t56, &r57);
                        if (o58) gm_trap("integer overflow in `*`", gm_srcn3jjc71a2bv3, 144, 52);
                        uint64_t t59 = r57;
                        uint64_t t60 = (uintptr_t)t48;
                        uint64_t t61 = (uintptr_t)t59;
                        if (t60 > t61 || t61 > (uintptr_t)t40) gm_trap_slice(t60, t61, t40, gm_srcn3jjc71a2bv3, 144, 34);
                        uint64_t t62 = ((uintptr_t)t59) - (uintptr_t)t48;
                        gm_b16_8 t63;
                        GM_ST(void *, (uint8_t *)&t63, (void *)(((uint8_t *)t39 + (uintptr_t)t48 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(t62));
                        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
                        gm_f_sys_src_5svsr6i((void *)&gm_l13, (void *)NULL, cx, NULL, t37, t38, t64);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t65 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                        if (t65) {
                        } else {
                            gm_t76123gfet73g t66 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l13) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 40, 0);
                            ((uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 8), t66);
                            goto gm_fdone;
                        }
                        gm_b16_8 t67 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l13) + 8));
                        gm_l11 = t67;
                        void * t68 = (void *)((uint8_t *)&F.l7);
                        gm_b16_8 t69 = gm_l11;
                        gm_b0_1 t70 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t68, t69);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn3jjc71a2bv3, 143, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t71 = gm_l9;
            uint64_t t72 = (uint64_t)((uint64_t)t71 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t72;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t73 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l7));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out))[0] = 0;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t9922qjstblh1 *)gm_out) + 8), t73);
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
extern __attribute__((aligned(4))) int64_t gm_f_sys_unit_nrsqciq(gm_ttln0d0hd70en a0);
