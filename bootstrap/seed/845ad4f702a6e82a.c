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
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[16]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[16]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[16]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[16]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[16]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[16]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[16]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[16]; } gm_c3hrssuef1h_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4gec7eqdhb_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9ejei69efl_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9t763nmkvm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ka4u36tp38m_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_knq4uqgsr5j_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kraveji4d7i_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ksrcgic061n_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint8_t a[2]; } gm_t5liq177ejcou;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint32_t f0; uint8_t f1; uint8_t p2[3]; uint32_t f2; } gm_tm0qiisklbpmb;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint32_t a[3]; } gm_tnvjvq9sj1ue3;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
_Static_assert(sizeof(gm_t5liq177ejcou) == 2 && _Alignof(gm_t5liq177ejcou) == 1 && offsetof(gm_t5liq177ejcou, a) == 0, "layout of `[2]bool`");
typedef struct { gm_b16_8 f0; gm_tmn7n0n9raou5 f1; uint8_t f2; uint8_t f3; uint8_t p4[6]; gm_b16_8 f4; uint8_t f5; uint8_t pe[7]; } gm_t72botj6mlufl;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
_Static_assert(sizeof(gm_tm0qiisklbpmb) == 12 && _Alignof(gm_tm0qiisklbpmb) == 4 && offsetof(gm_tm0qiisklbpmb, f0) == 0 && offsetof(gm_tm0qiisklbpmb, f1) == 4 && offsetof(gm_tm0qiisklbpmb, f2) == 8, "layout of `(u32, bool, u32)`");
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[3]; uint32_t f2; uint8_t f3; uint8_t p4[7]; int64_t f4; } gm_tmmfvjso9i1fl;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tnvjvq9sj1ue3) == 12 && _Alignof(gm_tnvjvq9sj1ue3) == 4 && offsetof(gm_tnvjvq9sj1ue3, a) == 0, "layout of `[3]u32`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_t72botj6mlufl) == 56 && _Alignof(gm_t72botj6mlufl) == 8 && offsetof(gm_t72botj6mlufl, f0) == 0 && offsetof(gm_t72botj6mlufl, f1) == 16 && offsetof(gm_t72botj6mlufl, f2) == 24 && offsetof(gm_t72botj6mlufl, f3) == 25 && offsetof(gm_t72botj6mlufl, f4) == 32 && offsetof(gm_t72botj6mlufl, f5) == 48, "layout of `Sym`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { uint64_t f0; gm_t72botj6mlufl f1; } gm_thleed0bd45mn;
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tmmfvjso9i1fl) == 32 && _Alignof(gm_tmmfvjso9i1fl) == 8 && offsetof(gm_tmmfvjso9i1fl, f0) == 0 && offsetof(gm_tmmfvjso9i1fl, f1) == 8 && offsetof(gm_tmmfvjso9i1fl, f2) == 12 && offsetof(gm_tmmfvjso9i1fl, f3) == 16 && offsetof(gm_tmmfvjso9i1fl, f4) == 24, "layout of `ObjReloc`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_thleed0bd45mn) == 64 && _Alignof(gm_thleed0bd45mn) == 8 && offsetof(gm_thleed0bd45mn, f0) == 0 && offsetof(gm_thleed0bd45mn, f1) == 8, "layout of `(usize, Sym)`");
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_describe_threads_j0acl1v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_k21v01c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_tu5iuke {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_2955pua {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fill_hhnc55b {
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
struct gm_fr_fn_b1hf3tu_4 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_format_sdtql8r {
    gm_frame h;
    gm_b16_8 ret;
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
struct gm_fr_hash_map_cuh4fs9 {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_insist_vokri9m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_is_zero_o0op2en {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_7nhp7gb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_odgtuo9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_long_c9h8d87 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_macho_reloc_vtdn52j {
    gm_frame h;
    gm_tm0qiisklbpmb ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_name_6oibfav {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_pad_to_jsqssjv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_1u676uc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_5c6qgui {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_reloc_mhutqsd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_6bac8qf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_word_i4e59fq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_45n6i3r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_llnllse {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_macho_v0i0k5a {
    gm_frame h;
    gm_trqfvmjtt4sij l34; /* symtab */
    gm_trqfvmjtt4sij l35; /* strings */
    gm_ti1pf1a08scv7 l36; /* names */
    gm_t72botj6mlufl l46; /* x */
    gm_trqfvmjtt4sij l48; /* rel */
    gm_b16_8 l50; /* rel_n */
    uint64_t l54; /* k */
    void * l55; /* s */
    void * l57; /* r */
    gm_trqfvmjtt4sij l64; /* out */
    gm_trqfvmjtt4sij ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_describe_threads_j0acl1v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_describe_threads_j0acl1v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_k21v01c(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tu5iuke(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_2955pua(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_2955pua_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fill_hhnc55b(void *env, gm_node *cx, gm_node *inst, int64_t a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_722uua4(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_2buf226(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_4(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sdtql8r(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sdtql8r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_p217beu(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ffgu6bs(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ffgu6bs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) void gm_f_hash_map_cuh4fs9(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_cuh4fs9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_insist_vokri9m(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_o0op2en(uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_long_c9h8d87(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_tm0qiisklbpmb gm_f_macho_reloc_vtdn52j(gm_t9qkh0rsooc8d a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_6j075c3(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_6j075c3_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_e6rv4na(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_e6rv4na_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_name_6oibfav(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_pad_bqroem3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_pad_bqroem3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1u676uc(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1u676uc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_int_lcm5fgf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_int_lcm5fgf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_reloc_mhutqsd(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint32_t a1, uint8_t a2, uint32_t a3, uint8_t a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6bac8qf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6bac8qf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_word_i4e59fq(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_45n6i3r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_45n6i3r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_5qef5td(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_5qef5td_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_llnllse(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_llnllse_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) void gm_f_write_macho_v0i0k5a(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_write_macho_v0i0k5a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
extern const gm_c3hrssuef1h_t gm_c3hrssuef1h[1] __attribute__((aligned(8)));
extern const gm_k4gec7eqdhb_t gm_k4gec7eqdhb[1] __attribute__((aligned(8)));
extern const gm_k9ejei69efl_t gm_k9ejei69efl[1] __attribute__((aligned(8)));
extern const gm_k9t763nmkvm_t gm_k9t763nmkvm[1] __attribute__((aligned(8)));
extern const gm_ka4u36tp38m_t gm_ka4u36tp38m[1] __attribute__((aligned(8)));
extern const gm_knq4uqgsr5j_t gm_knq4uqgsr5j[1] __attribute__((aligned(8)));
extern const gm_kraveji4d7i_t gm_kraveji4d7i[1] __attribute__((aligned(8)));
extern const gm_ksrcgic061n_t gm_ksrcgic061n[1] __attribute__((aligned(8)));
extern const uint8_t gm_s288c9ppq3g1d[8];
extern const uint8_t gm_s7l364ovtqdus[5];
extern const uint8_t gm_scse5dtccd9vf[51];
extern const uint8_t gm_shaig3doj1bg7[5];
extern const uint8_t gm_shq9t6lutffbf[4];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src7svim2n95chf[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcppn2t3g9eo6g[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_stkadnepftc1c[35];
extern const gm_tmpl gm_tpl45g4k55r77bt;
extern const gm_tmpl gm_tpldrlq7uo0cbrm;
extern const gm_tmpl gm_tpli6589k90khul;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tu5iuke(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_tu5iuke F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sdtql8r(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_sdtql8r F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shaig3doj1bg7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli6589k90khul), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sdtql8r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_sdtql8r F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shaig3doj1bg7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli6589k90khul), t3);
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
inline __attribute__((aligned(4))) void gm_f_insist_vokri9m(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_insist_vokri9m F;
    uint8_t gm_l0; /* ok */
    GM_STACK_CHECK_SHALLOW(&F, 19u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (uint8_t)!t2;
    if (t3) {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_scse5dtccd9vf));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(50));
        gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t4)), GM_LD(uintptr_t, ((uint8_t *)&t4) + 8), gm_srco6vk2t1k7lkg, 22, 17);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_o0op2en(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_zero_o0op2en F;
    uint64_t gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    if (!((uint64_t)(t2) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 57, 40);
    uint32_t t3 = (uint32_t)t2;
    gm_tcc1rq4n1avb2 t4;
    GM_ST(uint32_t, ((uint8_t *)&t4 + 0), ((uint32_t)4ULL));
    GM_ST(uint32_t, ((uint8_t *)&t4 + 4), ((uint32_t)6ULL));
    uint8_t t5 = 0;
    if (gm_eq467d5cm1d5(((uint8_t *)&t4) + 0, ((uint8_t *)&t3))) t5 = 1;
    if (gm_eq467d5cm1d5(((uint8_t *)&t4) + 4, ((uint8_t *)&t3))) t5 = 1;
    uint8_t t6 = (uint8_t)(t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_long_c9h8d87(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_long_c9h8d87 F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l64);
    uint64_t t3 = gm_l0;
    gm_b0_1 t4 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t2, t3, ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_pad_to_jsqssjv F;
    void * gm_l0; /* out */
    uint64_t gm_l1; /* align */
    GM_STACK_CHECK(&F, 57u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        for (;;) {
            void * t5 = gm_l0;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 8));
            uint64_t t7 = gm_l1;
            if (t7 == 0) gm_trap("division by zero", gm_srcppn2t3g9eo6g, 192, 11);
            uint64_t t8 = (uint64_t)(t6 % t7);
            uint8_t t9 = (!(t8 == ((uint64_t)0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                gm_b0_1 t11 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t10, ((uint8_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_pad_to_jsqssjv F;
    void * gm_l0; /* out */
    uint64_t gm_l1; /* align */
    GM_STACK_CHECK(&F, 57u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        for (;;) {
            void * t5 = gm_l0;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 8));
            uint64_t t7 = gm_l1;
            if (t7 == 0) gm_trap("division by zero", gm_srcppn2t3g9eo6g, 192, 11);
            uint64_t t8 = (uint64_t)(t6 % t7);
            uint8_t t9 = (!(t8 == ((uint64_t)0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                gm_b0_1 t11 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t10, ((uint8_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1u676uc(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1u676uc F;
    void * gm_l0; /* l */
    gm_tmmfvjso9i1fl gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_tu5iuke();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_6bac8qf((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1u676uc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1u676uc F;
    void * gm_l0; /* l */
    gm_tmmfvjso9i1fl gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_tu5iuke();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_6bac8qf_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6bac8qf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_6bac8qf F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6bac8qf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_6bac8qf F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_word_i4e59fq(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_word_i4e59fq F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l64);
    uint64_t t3 = gm_l0;
    gm_b0_1 t4 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t2, t3, ((uint64_t)4ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_45n6i3r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_45n6i3r F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s7l364ovtqdus));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_5qef5td((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl45g4k55r77bt), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_45n6i3r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_45n6i3r F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s7l364ovtqdus));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_5qef5td_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl45g4k55r77bt), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_llnllse(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_llnllse F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_shq9t6lutffbf));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_5qef5td((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpldrlq7uo0cbrm), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_llnllse_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_llnllse F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_shq9t6lutffbf));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_5qef5td_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpldrlq7uo0cbrm), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_describe_threads_j0acl1v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2) {
    struct gm_fr_describe_threads_j0acl1v F;
    void * gm_l0; /* secs */
    gm_b16_8 gm_l1; /* places */
    uint32_t gm_l2; /* start */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* s */
    void * gm_l6; /* sec */
    uint64_t gm_l7; /* at */
    GM_STACK_CHECK(&F, 469u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l4;
            uint64_t t9 = gm_l3;
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t11 = gm_l4;
                        gm_l5 = t11;
                        void * t12 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t14 = gm_l5;
                        uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t12) + (uintptr_t)t14 * 16));
                        gm_tcc1rq4n1avb2 t16;
                        GM_ST(uint32_t, ((uint8_t *)&t16 + 0), ((uint32_t)5ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t16 + 4), ((uint32_t)6ULL));
                        uint8_t t17 = 0;
                        if (gm_eq467d5cm1d5(((uint8_t *)&t16) + 0, ((uint8_t *)&t15))) t17 = 1;
                        if (gm_eq467d5cm1d5(((uint8_t *)&t16) + 4, ((uint8_t *)&t15))) t17 = 1;
                        uint8_t t18 = (uint8_t)(!t17);
                        if (t18) {
                            goto gm_lb3;
                        }
                        void * t19 = gm_l0;
                        void * t20 = GM_LD(void *, ((uint8_t *)t19));
                        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t19) + 8));
                        if ((uintptr_t)((uint32_t)7ULL) >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)((uint32_t)7ULL), t21, gm_src7svim2n95chf, 239, 17);
                        void * t22 = (void *)(((uint8_t *)t20) + (uintptr_t)((uint32_t)7ULL) * 112);
                        gm_l6 = t22;
                        void * t23 = gm_l6;
                        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t23) + 16) + 8));
                        uint64_t t25 = (uint64_t)t24;
                        gm_l7 = t25;
                        {
                            void * t26 = gm_l6;
                            void * t27 = (void *)(((uint8_t *)t26) + 72);
                            uint64_t t28 = gm_l7;
                            uint32_t t29 = gm_l2;
                            gm_t9qkh0rsooc8d t30;
                            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)20ULL));
                            gm_tmmfvjso9i1fl t31;
                            GM_ST(uint8_t, (uint8_t *)&t31 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t31 + 10, 0);
                            GM_ST(uint8_t, (uint8_t *)&t31 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t31 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t31 + 20, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t31 + 0), t28);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 8), t30);
                            GM_ST(uint32_t, ((uint8_t *)&t31 + 12), t29);
                            GM_ST(uint8_t, ((uint8_t *)&t31 + 16), ((uint8_t)0));
                            GM_ST(int64_t, ((uint8_t *)&t31 + 24), ((int64_t)0LL));
                            gm_b0_1 t32 = gm_f_push_1u676uc((void *)NULL, cx, NULL, t27, &t31);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t33 = gm_l6;
                            void * t34 = (void *)(((uint8_t *)t33) + 72);
                            uint64_t t35 = gm_l7;
                            uint64_t r36; bool o37 = __builtin_add_overflow(t35, ((uint64_t)16ULL), &r36);
                            if (o37) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 242, 38);
                            uint64_t t38 = r36;
                            void * t39 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t41 = gm_l5;
                            uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)t39) + (uintptr_t)t41 * 16));
                            void * t43 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t45 = gm_l5;
                            uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 16) + 8));
                            gm_t9qkh0rsooc8d t47;
                            GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)20ULL));
                            if (!((uint64_t)(t46) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 242, 106);
                            int64_t t48 = (int64_t)t46;
                            gm_tmmfvjso9i1fl t49;
                            GM_ST(uint8_t, (uint8_t *)&t49 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t49 + 10, 0);
                            GM_ST(uint8_t, (uint8_t *)&t49 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t49 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t49 + 20, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t49 + 0), t38);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t49 + 8), t47);
                            GM_ST(uint32_t, ((uint8_t *)&t49 + 12), t42);
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 16), ((uint8_t)1));
                            GM_ST(int64_t, ((uint8_t *)&t49 + 24), t48);
                            gm_b0_1 t50 = gm_f_push_1u676uc((void *)NULL, cx, NULL, t34, &t49);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t51 = gm_l6;
                        void * t52 = (void *)(((uint8_t *)t51) + 16);
                        gm_b0_1 t53 = gm_f_pad_bqroem3((void *)NULL, cx, NULL, t52, ((uint64_t)24ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t56 = gm_l5;
                        uint64_t t57 = gm_l7;
                        gm_tb31k5l794t7p t58;
                        GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t58 + 0), ((uint32_t)7ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t58 + 8), t57);
                        GM_ST(gm_tb31k5l794t7p, (((uint8_t *)t54) + (uintptr_t)t56 * 16), t58);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 237, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t59 = gm_l4;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t60;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_describe_threads_j0acl1v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2) {
    struct gm_fr_describe_threads_j0acl1v F;
    void * gm_l0; /* secs */
    gm_b16_8 gm_l1; /* places */
    uint32_t gm_l2; /* start */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* s */
    void * gm_l6; /* sec */
    uint64_t gm_l7; /* at */
    GM_STACK_CHECK(&F, 469u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l4;
            uint64_t t9 = gm_l3;
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t11 = gm_l4;
                        gm_l5 = t11;
                        void * t12 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t14 = gm_l5;
                        uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t12) + (uintptr_t)t14 * 16));
                        gm_tcc1rq4n1avb2 t16;
                        GM_ST(uint32_t, ((uint8_t *)&t16 + 0), ((uint32_t)5ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t16 + 4), ((uint32_t)6ULL));
                        uint8_t t17 = 0;
                        if (gm_eq467d5cm1d5(((uint8_t *)&t16) + 0, ((uint8_t *)&t15))) t17 = 1;
                        if (gm_eq467d5cm1d5(((uint8_t *)&t16) + 4, ((uint8_t *)&t15))) t17 = 1;
                        uint8_t t18 = (uint8_t)(!t17);
                        if (t18) {
                            goto gm_lb3;
                        }
                        void * t19 = gm_l0;
                        void * t20 = GM_LD(void *, ((uint8_t *)t19));
                        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t19) + 8));
                        if ((uintptr_t)((uint32_t)7ULL) >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)((uint32_t)7ULL), t21, gm_src7svim2n95chf, 239, 17);
                        void * t22 = (void *)(((uint8_t *)t20) + (uintptr_t)((uint32_t)7ULL) * 112);
                        gm_l6 = t22;
                        void * t23 = gm_l6;
                        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t23) + 16) + 8));
                        uint64_t t25 = (uint64_t)t24;
                        gm_l7 = t25;
                        {
                            void * t26 = gm_l6;
                            void * t27 = (void *)(((uint8_t *)t26) + 72);
                            uint64_t t28 = gm_l7;
                            uint32_t t29 = gm_l2;
                            gm_t9qkh0rsooc8d t30;
                            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)20ULL));
                            gm_tmmfvjso9i1fl t31;
                            GM_ST(uint8_t, (uint8_t *)&t31 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t31 + 10, 0);
                            GM_ST(uint8_t, (uint8_t *)&t31 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t31 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t31 + 20, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t31 + 0), t28);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 8), t30);
                            GM_ST(uint32_t, ((uint8_t *)&t31 + 12), t29);
                            GM_ST(uint8_t, ((uint8_t *)&t31 + 16), ((uint8_t)0));
                            GM_ST(int64_t, ((uint8_t *)&t31 + 24), ((int64_t)0LL));
                            gm_b0_1 t32 = gm_f_push_1u676uc_sso7d0d((void *)NULL, cx, NULL, t27, &t31);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t33 = gm_l6;
                            void * t34 = (void *)(((uint8_t *)t33) + 72);
                            uint64_t t35 = gm_l7;
                            uint64_t r36; bool o37 = __builtin_add_overflow(t35, ((uint64_t)16ULL), &r36);
                            if (o37) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 242, 38);
                            uint64_t t38 = r36;
                            void * t39 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t41 = gm_l5;
                            uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)t39) + (uintptr_t)t41 * 16));
                            void * t43 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t45 = gm_l5;
                            uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 16) + 8));
                            gm_t9qkh0rsooc8d t47;
                            GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)20ULL));
                            if (!((uint64_t)(t46) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 242, 106);
                            int64_t t48 = (int64_t)t46;
                            gm_tmmfvjso9i1fl t49;
                            GM_ST(uint8_t, (uint8_t *)&t49 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t49 + 10, 0);
                            GM_ST(uint8_t, (uint8_t *)&t49 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t49 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t49 + 20, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t49 + 0), t38);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t49 + 8), t47);
                            GM_ST(uint32_t, ((uint8_t *)&t49 + 12), t42);
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 16), ((uint8_t)1));
                            GM_ST(int64_t, ((uint8_t *)&t49 + 24), t48);
                            gm_b0_1 t50 = gm_f_push_1u676uc_sso7d0d((void *)NULL, cx, NULL, t34, &t49);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t51 = gm_l6;
                        void * t52 = (void *)(((uint8_t *)t51) + 16);
                        gm_b0_1 t53 = gm_f_pad_bqroem3_sso7d0d((void *)NULL, cx, NULL, t52, ((uint64_t)24ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t56 = gm_l5;
                        uint64_t t57 = gm_l7;
                        gm_tb31k5l794t7p t58;
                        GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t58 + 0), ((uint32_t)7ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t58 + 8), t57);
                        GM_ST(gm_tb31k5l794t7p, (((uint8_t *)t54) + (uintptr_t)t56 * 16), t58);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 237, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t59 = gm_l4;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t60;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fill_hhnc55b(void *env, gm_node *cx, gm_node *inst, int64_t a0, uint64_t a1) {
    struct gm_fr_fill_hhnc55b F;
    int64_t gm_l0; /* v */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* w */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 218u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t7 = gm_l0;
    uint64_t t8;
    memset(&t8, 0, sizeof t8); memcpy(&t8, ((uint8_t *)&t7), sizeof t8 < 8 ? sizeof t8 : 8);
    gm_l2 = t8;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t9 = gm_l1;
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
                        void * t14 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l55));
                        void * t15 = GM_LD(void *, (((uint8_t *)t14) + 16));
                        uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 16) + 8));
                        void * t17 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l57));
                        uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)t17));
                        uint64_t t19 = (uint64_t)t18;
                        uint64_t t20 = gm_l5;
                        uint64_t r21; bool o22 = __builtin_add_overflow(t19, t20, &r21);
                        if (o22) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 124, 44);
                        uint64_t t23 = r21;
                        if ((uintptr_t)t23 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t23, t16, gm_src7svim2n95chf, 124, 36);
                        uint64_t t24 = gm_l2;
                        uint64_t t25 = gm_l5;
                        uint64_t r26; bool o27 = __builtin_mul_overflow(((uint64_t)8ULL), t25, &r26);
                        if (o27) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 124, 76);
                        uint64_t t28 = r26;
                        uint64_t t29 = (uint64_t)t28;
                        unsigned __int128 n30 = (unsigned __int128)t29;
                        if (n30 >= 64) gm_trap_shift((uint64_t)n30, "u64", gm_src7svim2n95chf, 124, 67);
                        uint64_t t31 = (uint64_t)(t24 >> (int)n30);
                        uint8_t t32 = (uint8_t)t31;
                        GM_ST(uint8_t, (((uint8_t *)t15) + (uintptr_t)t23 * 1), t32);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 124, 17);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t33 = gm_l4;
            uint64_t t34 = (uint64_t)((uint64_t)t33 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t34;
        }
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_is_zero_o0op2en(uint64_t a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_long_c9h8d87(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) gm_tm0qiisklbpmb gm_f_macho_reloc_vtdn52j(gm_t9qkh0rsooc8d a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_macho_reloc_vtdn52j F;
    gm_t9qkh0rsooc8d gm_l0; /* k */
    gm_t9qkh0rsooc8d gm_l1; /* arch */
    GM_STACK_CHECK_SHALLOW(&F, 222u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tm0qiisklbpmb gm_l2;
    {
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)20ULL));
            if (!t19) {
                goto gm_lb2;
            }
            gm_tm0qiisklbpmb t20;
            GM_ST(uint8_t, (uint8_t *)&t20 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t20 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t20 + 0), ((uint32_t)0ULL));
            GM_ST(uint8_t, ((uint8_t *)&t20 + 4), ((uint8_t)0));
            GM_ST(uint32_t, ((uint8_t *)&t20 + 8), ((uint32_t)3ULL));
            gm_l2 = t20;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
            if (!t22) {
                goto gm_lb3;
            }
            gm_tm0qiisklbpmb t23;
            GM_ST(uint8_t, (uint8_t *)&t23 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t23 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t23 + 0), ((uint32_t)1ULL));
            GM_ST(uint8_t, ((uint8_t *)&t23 + 4), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t23 + 8), ((uint32_t)2ULL));
            gm_l2 = t23;
            goto gm_lb1;
        }
gm_lb3:;
        {
            {
                {
                    uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)1ULL));
                    if (!t25) {
                        goto gm_lb6;
                    }
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t27 = (uint8_t)(t26 == ((uint8_t)10ULL));
                    if (!t27) {
                        goto gm_lb7;
                    }
                    goto gm_lb5;
                }
gm_lb7:;
                goto gm_lb4;
            }
gm_lb5:;
            gm_tm0qiisklbpmb t28;
            GM_ST(uint8_t, (uint8_t *)&t28 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t28 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t28 + 0), ((uint32_t)2ULL));
            GM_ST(uint8_t, ((uint8_t *)&t28 + 4), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t28 + 8), ((uint32_t)2ULL));
            gm_l2 = t28;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)2ULL));
            if (!t30) {
                goto gm_lb8;
            }
            gm_tm0qiisklbpmb t31;
            GM_ST(uint8_t, (uint8_t *)&t31 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t31 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t31 + 0), ((uint32_t)3ULL));
            GM_ST(uint8_t, ((uint8_t *)&t31 + 4), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t31 + 8), ((uint32_t)2ULL));
            gm_l2 = t31;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)11ULL));
            if (!t33) {
                goto gm_lb9;
            }
            gm_tm0qiisklbpmb t34;
            GM_ST(uint8_t, (uint8_t *)&t34 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t34 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t34 + 0), ((uint32_t)9ULL));
            GM_ST(uint8_t, ((uint8_t *)&t34 + 4), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t34 + 8), ((uint32_t)2ULL));
            gm_l2 = t34;
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)4ULL));
            if (!t36) {
                goto gm_lb10;
            }
            gm_tm0qiisklbpmb t37;
            GM_ST(uint8_t, (uint8_t *)&t37 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t37 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t37 + 0), ((uint32_t)3ULL));
            GM_ST(uint8_t, ((uint8_t *)&t37 + 4), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t37 + 8), ((uint32_t)2ULL));
            gm_l2 = t37;
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)5ULL));
            if (!t39) {
                goto gm_lb11;
            }
            gm_tm0qiisklbpmb t40;
            GM_ST(uint8_t, (uint8_t *)&t40 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t40 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t40 + 0), ((uint32_t)4ULL));
            GM_ST(uint8_t, ((uint8_t *)&t40 + 4), ((uint8_t)0));
            GM_ST(uint32_t, ((uint8_t *)&t40 + 8), ((uint32_t)2ULL));
            gm_l2 = t40;
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)6ULL));
            if (!t42) {
                goto gm_lb12;
            }
            gm_tm0qiisklbpmb t43;
            GM_ST(uint8_t, (uint8_t *)&t43 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t43 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t43 + 0), ((uint32_t)5ULL));
            GM_ST(uint8_t, ((uint8_t *)&t43 + 4), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t43 + 8), ((uint32_t)2ULL));
            gm_l2 = t43;
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)7ULL));
            if (!t45) {
                goto gm_lb13;
            }
            gm_tm0qiisklbpmb t46;
            GM_ST(uint8_t, (uint8_t *)&t46 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t46 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t46 + 0), ((uint32_t)6ULL));
            GM_ST(uint8_t, ((uint8_t *)&t46 + 4), ((uint8_t)0));
            GM_ST(uint32_t, ((uint8_t *)&t46 + 8), ((uint32_t)2ULL));
            gm_l2 = t46;
            goto gm_lb1;
        }
gm_lb13:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)12ULL));
            if (!t48) {
                goto gm_lb14;
            }
            gm_tm0qiisklbpmb t49;
            GM_ST(uint8_t, (uint8_t *)&t49 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t49 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t49 + 0), ((uint32_t)8ULL));
            GM_ST(uint8_t, ((uint8_t *)&t49 + 4), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t49 + 8), ((uint32_t)2ULL));
            gm_l2 = t49;
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)13ULL));
            if (!t51) {
                goto gm_lb15;
            }
            gm_tm0qiisklbpmb t52;
            GM_ST(uint8_t, (uint8_t *)&t52 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t52 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t52 + 0), ((uint32_t)9ULL));
            GM_ST(uint8_t, ((uint8_t *)&t52 + 4), ((uint8_t)0));
            GM_ST(uint32_t, ((uint8_t *)&t52 + 8), ((uint32_t)2ULL));
            gm_l2 = t52;
            goto gm_lb1;
        }
gm_lb15:;
        {
            gm_b16_8 t53;
            GM_ST(void *, (uint8_t *)&t53, (void *)(gm_stkadnepftc1c));
            GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(34));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t53)), GM_LD(uintptr_t, ((uint8_t *)&t53) + 8), gm_src7svim2n95chf, 31, 10);
        }
gm_lb16:;
        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 19, 66);
    }
gm_lb1:;
    gm_tm0qiisklbpmb t54 = gm_l2;
    F.ret = t54;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_name_6oibfav(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_name_6oibfav F;
    gm_b16_8 gm_l0; /* x */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t3 = (t2 > ((uint64_t)16ULL));
    if (t3) {
        void * t4 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t6 = ((uintptr_t)((uint64_t)16ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
        gm_l1 = t7;
    } else {
        gm_b16_8 t8 = gm_l0;
        gm_l1 = t8;
    }
    void * t9 = (void *)((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l64);
    gm_b16_8 t10 = gm_l1;
    gm_b0_1 t11 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t12 = (void *)((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l64);
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t x16 = ((uint64_t)16ULL);
    uint64_t r14 = (uint64_t)(x16 - t13); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 152, 19);
    uint64_t t17 = r14;
    gm_b0_1 t18 = gm_f_pad_bqroem3((void *)NULL, cx, NULL, t12, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_reloc_mhutqsd(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint32_t a1, uint8_t a2, uint32_t a3, uint8_t a4) {
    struct gm_fr_put_reloc_mhutqsd F;
    uint32_t gm_l0; /* num_ */
    uint32_t gm_l1; /* kind */
    uint8_t gm_l2; /* pc */
    uint32_t gm_l3; /* size */
    uint8_t gm_l4; /* ext */
    void * gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint32_t gm_l6;
    uint32_t gm_l7;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l48);
    void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l57));
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)t3));
    gm_b0_1 t5 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t2, t4, ((uint64_t)4ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l48);
    uint32_t t7 = gm_l0;
    uint32_t t8 = (uint32_t)(t7 & ((uint32_t)16777215ULL));
    uint8_t t9 = gm_l2;
    if (t9) {
        unsigned __int128 n10 = (unsigned __int128)((uint64_t)24ULL);
        if (n10 >= 32) gm_trap_shift((uint64_t)n10, "u32", gm_src7svim2n95chf, 118, 66);
        uint32_t r11 = (uint32_t)((uint32_t)((uint32_t)1ULL) << (int)n10);
        bool o12 = (uint32_t)(r11 >> (int)n10) != ((uint32_t)1ULL);
        if (o12) gm_trap("integer overflow in `<<`", gm_src7svim2n95chf, 118, 66);
        uint32_t t13 = r11;
        gm_l6 = t13;
    } else {
        gm_l6 = ((uint32_t)0ULL);
    }
    uint32_t t14 = gm_l6;
    uint32_t t15 = (uint32_t)(t8 | t14);
    uint32_t t16 = gm_l3;
    unsigned __int128 n17 = (unsigned __int128)((uint64_t)25ULL);
    if (n17 >= 32) gm_trap_shift((uint64_t)n17, "u32", gm_src7svim2n95chf, 118, 84);
    uint32_t r18 = (uint32_t)((uint32_t)t16 << (int)n17);
    bool o19 = (uint32_t)(r18 >> (int)n17) != t16;
    if (o19) gm_trap("integer overflow in `<<`", gm_src7svim2n95chf, 118, 84);
    uint32_t t20 = r18;
    uint32_t t21 = (uint32_t)(t15 | t20);
    uint8_t t22 = gm_l4;
    if (t22) {
        unsigned __int128 n23 = (unsigned __int128)((uint64_t)27ULL);
        if (n23 >= 32) gm_trap_shift((uint64_t)n23, "u32", gm_src7svim2n95chf, 118, 108);
        uint32_t r24 = (uint32_t)((uint32_t)((uint32_t)1ULL) << (int)n23);
        bool o25 = (uint32_t)(r24 >> (int)n23) != ((uint32_t)1ULL);
        if (o25) gm_trap("integer overflow in `<<`", gm_src7svim2n95chf, 118, 108);
        uint32_t t26 = r24;
        gm_l7 = t26;
    } else {
        gm_l7 = ((uint32_t)0ULL);
    }
    uint32_t t27 = gm_l7;
    uint32_t t28 = (uint32_t)(t21 | t27);
    uint32_t t29 = gm_l1;
    unsigned __int128 n30 = (unsigned __int128)((uint64_t)28ULL);
    if (n30 >= 32) gm_trap_shift((uint64_t)n30, "u32", gm_src7svim2n95chf, 118, 126);
    uint32_t r31 = (uint32_t)((uint32_t)t29 << (int)n30);
    bool o32 = (uint32_t)(r31 >> (int)n30) != t29;
    if (o32) gm_trap("integer overflow in `<<`", gm_src7svim2n95chf, 118, 126);
    uint32_t t33 = r31;
    uint32_t t34 = (uint32_t)(t28 | t33);
    uint64_t t35 = (uint64_t)t34;
    gm_b0_1 t36 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t6, t35, ((uint64_t)4ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t37 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l50));
    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l50) + 8));
    uint64_t t39 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_write_macho_v0i0k5a *)((&F.h)->up))->l54));
    if ((uintptr_t)t39 >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)t39, t38, gm_src7svim2n95chf, 119, 17);
    void * t40 = (void *)(((uint8_t *)t37) + (uintptr_t)t39 * 8);
    gm_l5 = t40;
    void * t41 = gm_l5;
    void * t42 = gm_l5;
    uint64_t t43 = GM_LD(uint64_t, ((uint8_t *)t42));
    uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
    if (o45) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 119, 17);
    uint64_t t46 = r44;
    GM_ST(uint64_t, ((uint8_t *)t41), t46);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_word_i4e59fq(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_write_macho_v0i0k5a(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_write_macho_v0i0k5a F;
    void * gm_l0; /* o */
    uint8_t gm_l1; /* arm */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* used */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* k */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tb31k5l794t7p gm_l9; /* p */
    gm_b16_8 gm_l10; /* numbers */
    uint32_t gm_l11; /* nsects */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    gm_b16_8 gm_l15; /* addrs */
    gm_b16_8 gm_l16; /* offs */
    uint64_t gm_l17; /* cmds */
    uint64_t gm_l18; /* at */
    uint64_t gm_l19; /* start */
    gm_tqs5p4n2tq19v gm_l20; /* <tmp> */
    gm_t5liq177ejcou gm_l21; /* <tmp> */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint8_t gm_l24; /* zero */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* k */
    void * gm_l28; /* s */
    uint64_t gm_l29; /* memory */
    uint64_t gm_l30; /* bytes */
    uint64_t gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* k */
    gm_b16_8 gm_l37; /* index */
    uint32_t gm_l38; /* count */
    gm_tnvjvq9sj1ue3 gm_l39; /* ends */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* group */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* s */
    gm_tb31k5l794t7p gm_l47; /* p */
    gm_b16_8 gm_l49; /* rel_at */
    uint64_t gm_l51; /* rel_start */
    uint64_t gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint64_t gm_l56; /* j */
    gm_closure gm_l58; /* put_reloc */
    gm_closure gm_l59; /* fill */
    uint32_t gm_l60; /* kind */
    uint8_t gm_l61; /* pc */
    uint32_t gm_l62; /* size */
    uint64_t gm_l63; /* sym_at */
    gm_closure gm_l65; /* word */
    gm_closure gm_l66; /* long */
    gm_closure gm_l67; /* name */
    uint64_t gm_l68; /* <tmp> */
    uint64_t gm_l69; /* <tmp> */
    uint64_t gm_l70; /* k */
    void * gm_l71; /* s */
    uint64_t gm_l72; /* <tmp> */
    uint64_t gm_l73; /* <tmp> */
    uint64_t gm_l74; /* k */
    GM_STACK_CHECK(&F, 10077u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l75;
    gm_thleed0bd45mn gm_l76;
    uint64_t gm_l77;
    uint64_t gm_l78;
    uint8_t gm_l79;
    uint8_t gm_l80;
    gm_tqs5p4n2tq19v gm_l81;
    uint8_t gm_l82;
    uint8_t gm_l83;
    uint8_t gm_l84;
    uint64_t gm_l85;
    gm_tm0qiisklbpmb gm_l86;
    uint8_t gm_l87;
    uint64_t gm_l88;
    uint64_t gm_l89;
    uint64_t gm_l90;
    uint32_t gm_l91;
    {
        void * t85 = gm_l0;
        gm_t9qkh0rsooc8d t86 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t85));
        uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&t86) + 0));
        uint8_t t88 = (uint8_t)((t87 == ((uint8_t)1ULL)));
        gm_t9qkh0rsooc8d t89;
        GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)1ULL));
        gm_l1 = t88;
        void * t90 = gm_l0;
        uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)t90) + 8) + 8));
        gm_l2 = t91;
        uint64_t t92 = gm_l2;
        gm_b16_8 t93 = gm_f_make_fill_6j075c3((void *)NULL, cx, NULL, t92, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kraveji4d7i)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t93;
        gm_l5 = ((uint64_t)0ULL);
        uint64_t t94 = gm_l2;
        gm_l4 = t94;
        {
            {
                uint64_t t96 = gm_l5;
                uint64_t t97 = gm_l4;
                uint8_t t98 = (t96 < t97);
                if (!t98) {
                    goto gm_lb69;
                }
                uint64_t t99 = (uint64_t)((uint64_t)t97 - (uint64_t)((uint64_t)1ULL));
                uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t101 = (t99 < t100);
                if (!t101) {
                    goto gm_lb69;
                }
                for (;;) {
                    uint64_t t102 = gm_l5;
                    uint64_t t103 = gm_l4;
                    uint8_t t104 = (t102 < t103);
                    if (!t104) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                uint64_t t105 = gm_l5;
                                gm_l6 = t105;
                                void * t106 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t108 = gm_l6;
                                void * t109 = gm_l0;
                                void * t110 = GM_LD(void *, (((uint8_t *)t109) + 8));
                                uint64_t t111 = GM_LD(uint64_t, ((((uint8_t *)t109) + 8) + 8));
                                uint64_t t112 = gm_l6;
                                if ((uintptr_t)t112 >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)t112, t111, gm_src7svim2n95chf, 43, 31);
                                uint64_t t113 = GM_LD(uint64_t, ((((uint8_t *)t110) + (uintptr_t)t112 * 112) + 56));
                                void * t114 = gm_l0;
                                void * t115 = GM_LD(void *, (((uint8_t *)t114) + 8));
                                uint64_t t116 = GM_LD(uint64_t, ((((uint8_t *)t114) + 8) + 8));
                                uint64_t t117 = gm_l6;
                                if ((uintptr_t)t117 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t117, t116, gm_src7svim2n95chf, 43, 54);
                                uint64_t t118 = GM_LD(uint64_t, (((((uint8_t *)t115) + (uintptr_t)t117 * 112) + 16) + 8));
                                uint64_t t119 = (uint64_t)t118;
                                uint64_t t120 = (t113 > t119 ? t113 : t119);
                                uint8_t t121 = (t120 > ((uint64_t)0ULL));
                                GM_ST(uint8_t, (((uint8_t *)t106) + (uintptr_t)t108 * 1), t121);
                                goto gm_lb71;
                            }
gm_lb72:;
                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 43, 5);
                        }
gm_lb71:;
                    }
gm_lb70:;
                    uint64_t t122 = gm_l5;
                    uint64_t t123 = (uint64_t)((uint64_t)t122 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t123;
                }
            }
gm_lb69:;
            for (;;) {
                uint64_t t124 = gm_l5;
                uint64_t t125 = gm_l4;
                uint8_t t126 = (t124 < t125);
                if (!t126) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t127 = gm_l5;
                            gm_l6 = t127;
                            void * t128 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t130 = gm_l6;
                            if ((uintptr_t)t130 >= (uintptr_t)(t129)) gm_trap_index((uintptr_t)t130, t129, gm_src7svim2n95chf, 43, 21);
                            void * t131 = gm_l0;
                            void * t132 = GM_LD(void *, (((uint8_t *)t131) + 8));
                            uint64_t t133 = GM_LD(uint64_t, ((((uint8_t *)t131) + 8) + 8));
                            uint64_t t134 = gm_l6;
                            if ((uintptr_t)t134 >= (uintptr_t)(t133)) gm_trap_index((uintptr_t)t134, t133, gm_src7svim2n95chf, 43, 31);
                            uint64_t t135 = GM_LD(uint64_t, ((((uint8_t *)t132) + (uintptr_t)t134 * 112) + 56));
                            void * t136 = gm_l0;
                            void * t137 = GM_LD(void *, (((uint8_t *)t136) + 8));
                            uint64_t t138 = GM_LD(uint64_t, ((((uint8_t *)t136) + 8) + 8));
                            uint64_t t139 = gm_l6;
                            if ((uintptr_t)t139 >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)t139, t138, gm_src7svim2n95chf, 43, 54);
                            uint64_t t140 = GM_LD(uint64_t, (((((uint8_t *)t137) + (uintptr_t)t139 * 112) + 16) + 8));
                            uint64_t t141 = (uint64_t)t140;
                            uint64_t t142 = (t135 > t141 ? t135 : t141);
                            uint8_t t143 = (t142 > ((uint64_t)0ULL));
                            GM_ST(uint8_t, (((uint8_t *)t128) + (uintptr_t)t130 * 1), t143);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 43, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t144 = gm_l5;
                uint64_t t145 = (uint64_t)((uint64_t)t144 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t145;
            }
        }
gm_lb1:;
    }
    {
        void * t146 = gm_l0;
        gm_b16_8 t147 = GM_LD(gm_b16_8, (((uint8_t *)t146) + 64));
        gm_l7 = t147;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t149 = gm_l8;
                uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t151 = (t149 < t150);
                if (!t151) {
                    goto gm_lb6;
                }
                {
                    void * t152 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t154 = gm_l8;
                    {
                        {
                            gm_tb31k5l794t7p t155 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t152) + (uintptr_t)t154 * 16));
                            gm_l9 = t155;
                            uint32_t t156 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                            uint8_t t157 = (!(t156 == ((uint32_t)4294967295ULL)));
                            if (t157) {
                                void * t158 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint32_t t160 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_src7svim2n95chf, 44, 52);
                                GM_ST(uint8_t, (((uint8_t *)t158) + (uintptr_t)t160 * 1), ((uint8_t)1));
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 44, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t161 = gm_l8;
                uint64_t t162 = (uint64_t)((uint64_t)t161 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t162;
            }
        }
gm_lb6:;
        uint64_t t163 = gm_l2;
        gm_b16_8 t164 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t163, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ka4u36tp38m)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t164;
        gm_l11 = ((uint32_t)0ULL);
        gm_l13 = ((uint64_t)0ULL);
        uint64_t t165 = gm_l2;
        gm_l12 = t165;
        {
            {
                uint64_t t167 = gm_l13;
                uint64_t t168 = gm_l12;
                uint8_t t169 = (t167 < t168);
                if (!t169) {
                    goto gm_lb74;
                }
                uint64_t t170 = (uint64_t)((uint64_t)t168 - (uint64_t)((uint64_t)1ULL));
                uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t172 = (t170 < t171);
                if (!t172) {
                    goto gm_lb74;
                }
                for (;;) {
                    uint64_t t173 = gm_l13;
                    uint64_t t174 = gm_l12;
                    uint8_t t175 = (t173 < t174);
                    if (!t175) {
                        goto gm_lb11;
                    }
                    {
                        {
                            {
                                uint64_t t176 = gm_l13;
                                gm_l14 = t176;
                                void * t177 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t179 = gm_l14;
                                uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)t177) + (uintptr_t)t179 * 1));
                                uint8_t t181 = (uint8_t)!t180;
                                if (t181) {
                                    goto gm_lb75;
                                }
                                uint32_t t182 = gm_l11;
                                uint32_t r183; bool o184 = __builtin_add_overflow(t182, ((uint32_t)1ULL), &r183);
                                if (o184) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 49, 9);
                                uint32_t t185 = r183;
                                gm_l11 = t185;
                                void * t186 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t188 = gm_l14;
                                if ((uintptr_t)t188 >= (uintptr_t)(t187)) gm_trap_index((uintptr_t)t188, t187, gm_src7svim2n95chf, 50, 9);
                                uint32_t t189 = gm_l11;
                                GM_ST(uint32_t, (((uint8_t *)t186) + (uintptr_t)t188 * 4), t189);
                                goto gm_lb76;
                            }
gm_lb77:;
                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 47, 5);
                        }
gm_lb76:;
                    }
gm_lb75:;
                    uint64_t t190 = gm_l13;
                    uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                    gm_l13 = t191;
                }
            }
gm_lb74:;
            for (;;) {
                uint64_t t192 = gm_l13;
                uint64_t t193 = gm_l12;
                uint8_t t194 = (t192 < t193);
                if (!t194) {
                    goto gm_lb11;
                }
                {
                    {
                        {
                            uint64_t t195 = gm_l13;
                            gm_l14 = t195;
                            void * t196 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t198 = gm_l14;
                            if ((uintptr_t)t198 >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)t198, t197, gm_src7svim2n95chf, 48, 16);
                            uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)t196) + (uintptr_t)t198 * 1));
                            uint8_t t200 = (uint8_t)!t199;
                            if (t200) {
                                goto gm_lb13;
                            }
                            uint32_t t201 = gm_l11;
                            uint32_t r202; bool o203 = __builtin_add_overflow(t201, ((uint32_t)1ULL), &r202);
                            if (o203) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 49, 9);
                            uint32_t t204 = r202;
                            gm_l11 = t204;
                            void * t205 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t207 = gm_l14;
                            if ((uintptr_t)t207 >= (uintptr_t)(t206)) gm_trap_index((uintptr_t)t207, t206, gm_src7svim2n95chf, 50, 9);
                            uint32_t t208 = gm_l11;
                            GM_ST(uint32_t, (((uint8_t *)t205) + (uintptr_t)t207 * 4), t208);
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 47, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t209 = gm_l13;
                uint64_t t210 = (uint64_t)((uint64_t)t209 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t210;
            }
        }
gm_lb11:;
    }
    {
        uint64_t t211 = gm_l2;
        gm_b16_8 t212 = gm_f_make_fill_e6rv4na((void *)NULL, cx, NULL, t211, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k9ejei69efl)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t212;
        uint64_t t213 = gm_l2;
        gm_b16_8 t214 = gm_f_make_fill_e6rv4na((void *)NULL, cx, NULL, t213, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k4gec7eqdhb)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t214;
        uint32_t t215 = gm_l11;
        uint64_t t216 = (uint64_t)t215;
        uint64_t r217; bool o218 = __builtin_mul_overflow(((uint64_t)80ULL), t216, &r217);
        if (o218) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 54, 18);
        uint64_t t219 = r217;
        uint64_t r220; bool o221 = __builtin_add_overflow(((uint64_t)72ULL), t219, &r220);
        if (o221) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t222 = r220;
        uint64_t r223; bool o224 = __builtin_add_overflow(t222, ((uint64_t)24ULL), &r223);
        if (o224) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t225 = r223;
        uint64_t r226; bool o227 = __builtin_add_overflow(t225, ((uint64_t)24ULL), &r226);
        if (o227) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t228 = r226;
        uint64_t r229; bool o230 = __builtin_add_overflow(t228, ((uint64_t)80ULL), &r229);
        if (o230) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t231 = r229;
        gm_l17 = t231;
        gm_l18 = ((uint64_t)0ULL);
        uint64_t t232 = gm_l17;
        uint64_t r233; bool o234 = __builtin_add_overflow(((uint64_t)32ULL), t232, &r233);
        if (o234) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 56, 15);
        uint64_t t235 = r233;
        uint64_t r236; bool o237 = __builtin_add_overflow(t235, ((uint64_t)15ULL), &r236);
        if (o237) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 56, 15);
        uint64_t t238 = r236;
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_src7svim2n95chf, 56, 14);
        uint64_t t239 = (uint64_t)(t238 / ((uint64_t)16ULL));
        uint64_t r240; bool o241 = __builtin_mul_overflow(t239, ((uint64_t)16ULL), &r240);
        if (o241) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 56, 14);
        uint64_t t242 = r240;
        gm_l19 = t242;
        gm_tqs5p4n2tq19v t243;
        GM_ST(uint8_t, ((uint8_t *)&t243 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t243 + 1), ((uint8_t)1));
        gm_l20 = t243;
        uint8_t t244 = GM_LD(uint8_t, ((uint8_t *)&gm_l20));
        uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 1));
        gm_t5liq177ejcou t246;
        GM_ST(uint8_t, ((uint8_t *)&t246 + 0), t244);
        GM_ST(uint8_t, ((uint8_t *)&t246 + 1), t245);
        gm_l21 = t246;
        void * t247 = (void *)((uint8_t *)&gm_l21);
        uint64_t t248 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t249;
        GM_ST(void *, (uint8_t *)&t249, (void *)(((uint8_t *)t247 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t249 + 8, (uintptr_t)(t248));
        gm_l22 = t249;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t251 = gm_l23;
                uint64_t t252 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                uint8_t t253 = (t251 < t252);
                if (!t253) {
                    goto gm_lb16;
                }
                {
                    void * t254 = GM_LD(void *, ((uint8_t *)&gm_l22));
                    uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint64_t t256 = gm_l23;
                    {
                        {
                            uint8_t t257 = GM_LD(uint8_t, (((uint8_t *)t254) + (uintptr_t)t256 * 1));
                            gm_l24 = t257;
                            gm_l26 = ((uint64_t)0ULL);
                            uint64_t t258 = gm_l2;
                            gm_l25 = t258;
                            {
                                for (;;) {
                                    uint64_t t260 = gm_l26;
                                    uint64_t t261 = gm_l25;
                                    uint8_t t262 = (t260 < t261);
                                    if (!t262) {
                                        goto gm_lb21;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t263 = gm_l26;
                                                gm_l27 = t263;
                                                uint64_t t264 = gm_l27;
                                                uint8_t t265 = gm_f_is_zero_o0op2en(t264);
                                                if (gm_unw.kind) {
                                                    goto gm_ll259;
                                                }
                                                uint8_t t266 = gm_l24;
                                                uint8_t t267 = (!(t265 == t266));
                                                if (t267) {
                                                    goto gm_lb23;
                                                }
                                                void * t268 = gm_l0;
                                                void * t269 = GM_LD(void *, (((uint8_t *)t268) + 8));
                                                uint64_t t270 = GM_LD(uint64_t, ((((uint8_t *)t268) + 8) + 8));
                                                uint64_t t271 = gm_l27;
                                                if ((uintptr_t)t271 >= (uintptr_t)(t270)) gm_trap_index((uintptr_t)t271, t270, gm_src7svim2n95chf, 61, 19);
                                                void * t272 = (void *)(((uint8_t *)t269) + (uintptr_t)t271 * 112);
                                                gm_l28 = t272;
                                                uint64_t t273 = gm_l18;
                                                void * t274 = gm_l28;
                                                uint64_t t275 = GM_LD(uint64_t, (((uint8_t *)t274) + 64));
                                                uint64_t r276; bool o277 = __builtin_add_overflow(t273, t275, &r276);
                                                if (o277) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 62, 19);
                                                uint64_t t278 = r276;
                                                uint64_t x281 = t278;
                                                uint64_t r279 = (uint64_t)(x281 - ((uint64_t)1ULL)); bool o280 = r279 > x281;
                                                if (o280) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 62, 19);
                                                uint64_t t282 = r279;
                                                void * t283 = gm_l28;
                                                uint64_t t284 = GM_LD(uint64_t, (((uint8_t *)t283) + 64));
                                                if (t284 == 0) gm_trap("division by zero", gm_src7svim2n95chf, 62, 18);
                                                uint64_t t285 = (uint64_t)(t282 / t284);
                                                void * t286 = gm_l28;
                                                uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)t286) + 64));
                                                uint64_t r288; bool o289 = __builtin_mul_overflow(t285, t287, &r288);
                                                if (o289) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 62, 18);
                                                uint64_t t290 = r288;
                                                gm_l18 = t290;
                                                void * t291 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                uint64_t t292 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                uint64_t t293 = gm_l27;
                                                if ((uintptr_t)t293 >= (uintptr_t)(t292)) gm_trap_index((uintptr_t)t293, t292, gm_src7svim2n95chf, 63, 13);
                                                uint64_t t294 = gm_l18;
                                                GM_ST(uint64_t, (((uint8_t *)t291) + (uintptr_t)t293 * 8), t294);
                                                void * t295 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                uint64_t t297 = gm_l27;
                                                if ((uintptr_t)t297 >= (uintptr_t)(t296)) gm_trap_index((uintptr_t)t297, t296, gm_src7svim2n95chf, 64, 13);
                                                uint8_t t298 = gm_l24;
                                                if (t298) {
                                                    gm_l75 = ((uint64_t)0ULL);
                                                } else {
                                                    uint64_t t299 = gm_l19;
                                                    uint64_t t300 = gm_l18;
                                                    uint64_t r301; bool o302 = __builtin_add_overflow(t299, t300, &r301);
                                                    if (o302) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 64, 41);
                                                    uint64_t t303 = r301;
                                                    gm_l75 = t303;
                                                }
                                                uint64_t t304 = gm_l75;
                                                GM_ST(uint64_t, (((uint8_t *)t295) + (uintptr_t)t297 * 8), t304);
                                                uint64_t t305 = gm_l18;
                                                void * t306 = gm_l28;
                                                uint64_t t307 = GM_LD(uint64_t, (((uint8_t *)t306) + 56));
                                                void * t308 = gm_l28;
                                                uint64_t t309 = GM_LD(uint64_t, ((((uint8_t *)t308) + 16) + 8));
                                                uint64_t t310 = (uint64_t)t309;
                                                uint64_t t311 = (t307 > t310 ? t307 : t310);
                                                uint64_t r312; bool o313 = __builtin_add_overflow(t305, t311, &r312);
                                                if (o313) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 65, 13);
                                                uint64_t t314 = r312;
                                                gm_l18 = t314;
                                                goto gm_lb24;
                                            }
gm_lb25:;
                                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 59, 9);
                                        }
gm_lb24:;
                                    }
gm_lb23:;
                                    uint64_t t315 = gm_l26;
                                    uint64_t t316 = (uint64_t)((uint64_t)t315 + (uint64_t)((uint64_t)1ULL));
                                    gm_l26 = t316;
                                }
                            }
                            goto gm_ls317;
gm_ll259:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb21; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                            }
                            goto gm_ll250;
gm_ls317:;
gm_lb21:;
                            goto gm_lb19;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 58, 5);
                    }
gm_lb19:;
                }
gm_lb18:;
                uint64_t t318 = gm_l23;
                uint64_t t319 = (uint64_t)((uint64_t)t318 + (uint64_t)((uint64_t)1ULL));
                gm_l23 = t319;
            }
        }
        goto gm_ls320;
gm_ll250:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        }
        goto gm_lad;
gm_ls320:;
gm_lb16:;
    }
    {
        uint64_t t321 = gm_l18;
        gm_l29 = t321;
        gm_l30 = ((uint64_t)0ULL);
        gm_l32 = ((uint64_t)0ULL);
        uint64_t t322 = gm_l2;
        gm_l31 = t322;
        {
            for (;;) {
                uint64_t t324 = gm_l32;
                uint64_t t325 = gm_l31;
                uint8_t t326 = (t324 < t325);
                if (!t326) {
                    goto gm_lb26;
                }
                {
                    {
                        {
                            uint64_t t327 = gm_l32;
                            gm_l33 = t327;
                            uint64_t t328 = gm_l33;
                            uint8_t t329 = gm_f_is_zero_o0op2en(t328);
                            if (gm_unw.kind) {
                                goto gm_ll323;
                            }
                            uint8_t t330 = (uint8_t)!t329;
                            if (t330) {
                                uint64_t t331 = gm_l30;
                                void * t332 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t333 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t334 = gm_l33;
                                if ((uintptr_t)t334 >= (uintptr_t)(t333)) gm_trap_index((uintptr_t)t334, t333, gm_src7svim2n95chf, 70, 59);
                                uint64_t t335 = GM_LD(uint64_t, (((uint8_t *)t332) + (uintptr_t)t334 * 8));
                                void * t336 = gm_l0;
                                void * t337 = GM_LD(void *, (((uint8_t *)t336) + 8));
                                uint64_t t338 = GM_LD(uint64_t, ((((uint8_t *)t336) + 8) + 8));
                                uint64_t t339 = gm_l33;
                                if ((uintptr_t)t339 >= (uintptr_t)(t338)) gm_trap_index((uintptr_t)t339, t338, gm_src7svim2n95chf, 70, 74);
                                uint64_t t340 = GM_LD(uint64_t, (((((uint8_t *)t337) + (uintptr_t)t339 * 112) + 16) + 8));
                                uint64_t t341 = (uint64_t)t340;
                                uint64_t r342; bool o343 = __builtin_add_overflow(t335, t341, &r342);
                                if (o343) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 70, 59);
                                uint64_t t344 = r342;
                                uint64_t t345 = (t331 > t344 ? t331 : t344);
                                gm_l30 = t345;
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 70, 5);
                    }
gm_lb29:;
                }
gm_lb28:;
                uint64_t t346 = gm_l32;
                uint64_t t347 = (uint64_t)((uint64_t)t346 + (uint64_t)((uint64_t)1ULL));
                gm_l32 = t347;
            }
        }
        goto gm_ls348;
gm_ll323:;
        if (gm_unw.frame == &F.h && gm_unw.label == 5) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb26; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb28; }
        }
        goto gm_lad;
gm_ls348:;
gm_lb26:;
        gm_trqfvmjtt4sij t349;
        gm_f_list_uvfu1k1((void *)&t349, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l34 = t349;
        gm_trqfvmjtt4sij t350;
        gm_f_list_uvfu1k1((void *)&t350, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l35 = t350;
        void * t351 = (void *)((uint8_t *)&F.l35);
        gm_b0_1 t352 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t351, ((uint8_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti1pf1a08scv7 t353;
        gm_f_hash_map_cuh4fs9((void *)&t353, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l36 = t353;
        void * t354 = gm_l0;
        uint64_t t355 = GM_LD(uint64_t, ((((uint8_t *)t354) + 48) + 8));
        gm_b16_8 t356 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t355, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k9t763nmkvm)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l37 = t356;
        gm_l38 = ((uint32_t)0ULL);
        gm_tnvjvq9sj1ue3 t357;
        for (size_t i358 = 0; i358 < 3; i358++) GM_ST(uint32_t, (uint8_t *)&t357 + i358 * 4, ((uint32_t)0ULL));
        gm_l39 = t357;
        gm_l41 = ((uint64_t)0ULL);
        gm_l40 = ((uint64_t)3ULL);
        {
            for (;;) {
                uint64_t t360 = gm_l41;
                uint64_t t361 = gm_l40;
                uint8_t t362 = (t360 < t361);
                if (!t362) {
                    goto gm_lb31;
                }
                {
                    {
                        {
                            uint64_t t363 = gm_l41;
                            gm_l42 = t363;
                            void * t364 = gm_l0;
                            gm_b16_8 t365 = GM_LD(gm_b16_8, (((uint8_t *)t364) + 48));
                            gm_l43 = t365;
                            gm_l44 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t367 = gm_l44;
                                    uint64_t t368 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                    uint8_t t369 = (t367 < t368);
                                    if (!t369) {
                                        goto gm_lb36;
                                    }
                                    {
                                        {
                                            uint64_t t370 = gm_l44;
                                            void * t371 = GM_LD(void *, ((uint8_t *)&gm_l43));
                                            uint64_t t372 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                            uint64_t t373 = gm_l44;
                                            gm_t72botj6mlufl t374 = GM_LD(gm_t72botj6mlufl, (((uint8_t *)t371) + (uintptr_t)t373 * 56));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l76 + 0), t370);
                                            GM_ST(gm_t72botj6mlufl, ((uint8_t *)&gm_l76 + 8), t374);
                                        }
                                        {
                                            {
                                                uint64_t t375 = GM_LD(uint64_t, ((uint8_t *)&gm_l76));
                                                gm_l45 = t375;
                                                memmove(((uint8_t *)&F.l46), (((uint8_t *)&gm_l76) + 8), 56);
                                                void * t376 = gm_l0;
                                                void * t377 = GM_LD(void *, (((uint8_t *)t376) + 64));
                                                uint64_t t378 = GM_LD(uint64_t, ((((uint8_t *)t376) + 64) + 8));
                                                uint64_t t379 = gm_l45;
                                                if ((uintptr_t)t379 >= (uintptr_t)(t378)) gm_trap_index((uintptr_t)t379, t378, gm_src7svim2n95chf, 82, 18);
                                                gm_tb31k5l794t7p t380 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t377) + (uintptr_t)t379 * 16));
                                                gm_l47 = t380;
                                                uint32_t t381 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                uint8_t t382 = ((t381 == ((uint32_t)4294967295ULL)));
                                                if (t382) {
                                                    gm_l77 = ((uint64_t)2ULL);
                                                } else {
                                                    uint8_t t383 = GM_LD(uint8_t, (((uint8_t *)&F.l46) + 24));
                                                    if (t383) {
                                                        gm_l78 = ((uint64_t)1ULL);
                                                    } else {
                                                        gm_l78 = ((uint64_t)0ULL);
                                                    }
                                                    uint64_t t384 = gm_l78;
                                                    gm_l77 = t384;
                                                }
                                                uint64_t t385 = gm_l77;
                                                uint64_t t386 = gm_l42;
                                                uint8_t t387 = (!(t385 == t386));
                                                if (t387) {
                                                    goto gm_lb38;
                                                }
                                                void * t388 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t389 = GM_LD(uint64_t, (((uint8_t *)&F.l35) + 8));
                                                uint64_t t390 = (uint64_t)t389;
                                                gm_b0_1 t391 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t388, t390, ((uint64_t)4ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll366;
                                                }
                                                {
                                                    {
                                                        uint64_t t392 = gm_l42;
                                                        uint8_t t393 = ((t392 == ((uint64_t)0ULL)));
                                                        if (!t393) {
                                                            goto gm_lb42;
                                                        }
                                                        uint32_t t394 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                        uint8_t t395 = (!(t394 == ((uint32_t)0ULL)));
                                                        if (t395) {
                                                            gm_l79 = ((uint8_t)1);
                                                        } else {
                                                            uint64_t t396 = GM_LD(uint64_t, (((uint8_t *)&F.l46) + 8));
                                                            uint8_t t397 = ((t396 == ((uint64_t)0ULL)));
                                                            gm_l79 = t397;
                                                        }
                                                        uint8_t t398 = gm_l79;
                                                        if (!t398) {
                                                            goto gm_lb42;
                                                        }
                                                        void * t399 = (void *)((uint8_t *)&F.l35);
                                                        uint64_t t400 = gm_l45;
                                                        gm_t4ce0jd3tdro4 t401;
                                                        GM_ST(uint64_t, ((uint8_t *)&t401 + 0), t400);
                                                        gm_b0_1 t402 = gm_f_write_45n6i3r((void *)NULL, cx, NULL, t399, t401);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll366;
                                                        }
                                                        goto gm_lb41;
                                                    }
gm_lb42:;
                                                    void * t403 = (void *)((uint8_t *)&F.l35);
                                                    gm_b0_1 t404 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t403, ((uint8_t)95ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll366;
                                                    }
                                                    void * t405 = (void *)((uint8_t *)&F.l35);
                                                    gm_b16_8 t406 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                    gm_b0_1 t407 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t405, t406);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll366;
                                                    }
                                                    uint64_t t408 = gm_l42;
                                                    uint8_t t409 = ((t408 == ((uint64_t)0ULL)));
                                                    if (t409) {
                                                        void * t410 = (void *)((uint8_t *)&F.l36);
                                                        gm_b16_8 t411 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                        gm_tqs5p4n2tq19v t412 = gm_f_get_p217beu(t410, t411);
                                                        gm_l81 = t412;
                                                        {
                                                            {
                                                                uint8_t t413 = (uint8_t)((((uint8_t *)&gm_l81))[1] != 0);
                                                                if (t413) {
                                                                    goto gm_lb44;
                                                                }
                                                                gm_l80 = ((uint8_t)0);
                                                                goto gm_lb43;
                                                            }
gm_lb44:;
                                                            {
                                                                gm_l80 = ((uint8_t)1);
                                                                goto gm_lb43;
                                                            }
gm_lb45:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 90, 24);
                                                        }
gm_lb43:;
                                                        uint8_t t414 = gm_l80;
                                                        if (t414) {
                                                            void * t415 = (void *)((uint8_t *)&F.l35);
                                                            uint64_t t416 = gm_l45;
                                                            gm_t4ce0jd3tdro4 t417;
                                                            GM_ST(uint64_t, ((uint8_t *)&t417 + 0), t416);
                                                            gm_b0_1 t418 = gm_f_write_llnllse((void *)NULL, cx, NULL, t415, t417);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll366;
                                                            }
                                                        }
                                                        void * t419 = (void *)((uint8_t *)&F.l36);
                                                        gm_b16_8 t420 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                        gm_b0_1 t421 = gm_f_put_5c6qgui((void *)NULL, cx, NULL, t419, t420, ((uint8_t)1));
                                                        if (gm_unw.kind) {
                                                            goto gm_ll366;
                                                        }
                                                    }
                                                    void * t422 = (void *)((uint8_t *)&F.l35);
                                                    gm_b0_1 t423 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t422, ((uint8_t)0ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll366;
                                                    }
                                                }
gm_lb41:;
                                                void * t424 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t425 = gm_l42;
                                                uint8_t t426 = ((t425 == ((uint64_t)2ULL)));
                                                if (t426) {
                                                    gm_l82 = ((uint8_t)0ULL);
                                                } else {
                                                    gm_l82 = ((uint8_t)14ULL);
                                                }
                                                uint8_t t427 = gm_l82;
                                                uint64_t t428 = gm_l42;
                                                uint8_t t429 = ((t428 == ((uint64_t)0ULL)));
                                                if (t429) {
                                                    gm_l83 = ((uint8_t)0ULL);
                                                } else {
                                                    gm_l83 = ((uint8_t)1ULL);
                                                }
                                                uint8_t t430 = gm_l83;
                                                uint8_t t431 = (uint8_t)(t427 | t430);
                                                gm_b0_1 t432 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t424, t431);
                                                if (gm_unw.kind) {
                                                    goto gm_ll366;
                                                }
                                                void * t433 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t434 = gm_l42;
                                                uint8_t t435 = ((t434 == ((uint64_t)2ULL)));
                                                if (t435) {
                                                    gm_l84 = ((uint8_t)0ULL);
                                                } else {
                                                    void * t436 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                                    uint64_t t437 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                    uint32_t t438 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                    if ((uintptr_t)t438 >= (uintptr_t)(t437)) gm_trap_index((uintptr_t)t438, t437, gm_src7svim2n95chf, 96, 49);
                                                    uint32_t t439 = GM_LD(uint32_t, (((uint8_t *)t436) + (uintptr_t)t438 * 4));
                                                    if (!((uint64_t)(t439) <= 255ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 96, 49);
                                                    uint8_t t440 = (uint8_t)t439;
                                                    gm_l84 = t440;
                                                }
                                                uint8_t t441 = gm_l84;
                                                gm_b0_1 t442 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t433, t441);
                                                if (gm_unw.kind) {
                                                    goto gm_ll366;
                                                }
                                                void * t443 = (void *)((uint8_t *)&F.l34);
                                                gm_b0_1 t444 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t443, ((uint64_t)0ULL), ((uint64_t)2ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll366;
                                                }
                                                void * t445 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t446 = gm_l42;
                                                uint8_t t447 = ((t446 == ((uint64_t)2ULL)));
                                                if (t447) {
                                                    gm_l85 = ((uint64_t)0ULL);
                                                } else {
                                                    void * t448 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t449 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint32_t t450 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                    if ((uintptr_t)t450 >= (uintptr_t)(t449)) gm_trap_index((uintptr_t)t450, t449, gm_src7svim2n95chf, 98, 54);
                                                    uint64_t t451 = GM_LD(uint64_t, (((uint8_t *)t448) + (uintptr_t)t450 * 8));
                                                    uint64_t t452 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                                    uint64_t r453; bool o454 = __builtin_add_overflow(t451, t452, &r453);
                                                    if (o454) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 98, 54);
                                                    uint64_t t455 = r453;
                                                    gm_l85 = t455;
                                                }
                                                uint64_t t456 = gm_l85;
                                                gm_b0_1 t457 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t445, t456, ((uint64_t)8ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll366;
                                                }
                                                void * t458 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                uint64_t t459 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                uint64_t t460 = gm_l45;
                                                if ((uintptr_t)t460 >= (uintptr_t)(t459)) gm_trap_index((uintptr_t)t460, t459, gm_src7svim2n95chf, 99, 13);
                                                uint32_t t461 = gm_l38;
                                                GM_ST(uint32_t, (((uint8_t *)t458) + (uintptr_t)t460 * 4), t461);
                                                uint32_t t462 = gm_l38;
                                                uint32_t r463; bool o464 = __builtin_add_overflow(t462, ((uint32_t)1ULL), &r463);
                                                if (o464) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 100, 13);
                                                uint32_t t465 = r463;
                                                gm_l38 = t465;
                                                goto gm_lb39;
                                            }
gm_lb40:;
                                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 81, 9);
                                        }
gm_lb39:;
                                    }
gm_lb38:;
                                    uint64_t t466 = gm_l44;
                                    uint64_t t467 = (uint64_t)((uint64_t)t466 + (uint64_t)((uint64_t)1ULL));
                                    gm_l44 = t467;
                                }
                            }
                            goto gm_ls468;
gm_ll366:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb36; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb38; }
                            }
                            goto gm_ll359;
gm_ls468:;
gm_lb36:;
                            uint64_t t469 = gm_l42;
                            uint32_t t470 = gm_l38;
                            GM_ST(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)t469 * 4), t470);
                            goto gm_lb34;
                        }
gm_lb35:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 80, 5);
                    }
gm_lb34:;
                }
gm_lb33:;
                uint64_t t471 = gm_l41;
                uint64_t t472 = (uint64_t)((uint64_t)t471 + (uint64_t)((uint64_t)1ULL));
                gm_l41 = t472;
            }
        }
        goto gm_ls473;
gm_ll359:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb31; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb33; }
        }
        goto gm_lad;
gm_ls473:;
gm_lb31:;
    }
    {
        gm_trqfvmjtt4sij t474;
        gm_f_list_uvfu1k1((void *)&t474, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l48 = t474;
        uint64_t t475 = gm_l2;
        gm_b16_8 t476 = gm_f_make_fill_e6rv4na((void *)NULL, cx, NULL, t475, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_knq4uqgsr5j)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l49 = t476;
        uint64_t t477 = gm_l2;
        gm_b16_8 t478 = gm_f_make_fill_e6rv4na((void *)NULL, cx, NULL, t477, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ksrcgic061n)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l50 = t478;
        uint64_t t479 = gm_l19;
        uint64_t t480 = gm_l30;
        uint64_t r481; bool o482 = __builtin_add_overflow(t479, t480, &r481);
        if (o482) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 108, 19);
        uint64_t t483 = r481;
        uint64_t r484; bool o485 = __builtin_add_overflow(t483, ((uint64_t)7ULL), &r484);
        if (o485) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 108, 19);
        uint64_t t486 = r484;
        if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_src7svim2n95chf, 108, 18);
        uint64_t t487 = (uint64_t)(t486 / ((uint64_t)8ULL));
        uint64_t r488; bool o489 = __builtin_mul_overflow(t487, ((uint64_t)8ULL), &r488);
        if (o489) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 108, 18);
        uint64_t t490 = r488;
        gm_l51 = t490;
        gm_l53 = ((uint64_t)0ULL);
        uint64_t t491 = gm_l2;
        gm_l52 = t491;
        {
            for (;;) {
                uint64_t t493 = gm_l53;
                uint64_t t494 = gm_l52;
                uint8_t t495 = (t493 < t494);
                if (!t495) {
                    goto gm_lb46;
                }
                {
                    {
                        {
                            uint64_t t496 = gm_l53;
                            F.l54 = t496;
                            void * t497 = gm_l0;
                            void * t498 = GM_LD(void *, (((uint8_t *)t497) + 8));
                            uint64_t t499 = GM_LD(uint64_t, ((((uint8_t *)t497) + 8) + 8));
                            uint64_t t500 = F.l54;
                            if ((uintptr_t)t500 >= (uintptr_t)(t499)) gm_trap_index((uintptr_t)t500, t499, gm_src7svim2n95chf, 110, 15);
                            void * t501 = (void *)(((uint8_t *)t498) + (uintptr_t)t500 * 112);
                            F.l55 = t501;
                            void * t502 = GM_LD(void *, ((uint8_t *)&gm_l49));
                            uint64_t t503 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                            uint64_t t504 = F.l54;
                            if ((uintptr_t)t504 >= (uintptr_t)(t503)) gm_trap_index((uintptr_t)t504, t503, gm_src7svim2n95chf, 111, 9);
                            uint64_t t505 = gm_l51;
                            uint64_t t506 = GM_LD(uint64_t, (((uint8_t *)&F.l48) + 8));
                            uint64_t t507 = (uint64_t)t506;
                            uint64_t r508; bool o509 = __builtin_add_overflow(t505, t507, &r508);
                            if (o509) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 111, 21);
                            uint64_t t510 = r508;
                            GM_ST(uint64_t, (((uint8_t *)t502) + (uintptr_t)t504 * 8), t510);
                            void * t511 = F.l55;
                            uint64_t t512 = GM_LD(uint64_t, ((((uint8_t *)t511) + 72) + 8));
                            gm_l56 = t512;
                            {
                                for (;;) {
                                    uint64_t t514 = gm_l56;
                                    uint8_t t515 = (t514 > ((uint64_t)0ULL));
                                    if (!t515) {
                                        goto gm_lb51;
                                    }
                                    {
                                        uint64_t t516 = gm_l56;
                                        uint64_t x519 = t516;
                                        uint64_t r517 = (uint64_t)(x519 - ((uint64_t)1ULL)); bool o518 = r517 > x519;
                                        if (o518) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 114, 13);
                                        uint64_t t520 = r517;
                                        gm_l56 = t520;
                                        void * t521 = F.l55;
                                        void * t522 = GM_LD(void *, (((uint8_t *)t521) + 72));
                                        uint64_t t523 = GM_LD(uint64_t, ((((uint8_t *)t521) + 72) + 8));
                                        uint64_t t524 = gm_l56;
                                        if ((uintptr_t)t524 >= (uintptr_t)(t523)) gm_trap_index((uintptr_t)t524, t523, gm_src7svim2n95chf, 115, 19);
                                        void * t525 = (void *)(((uint8_t *)t522) + (uintptr_t)t524 * 32);
                                        F.l57 = t525;
                                        gm_closure t526 = ((gm_closure){(void *)gm_f_put_reloc_mhutqsd, (void *)&F.h, cx});
                                        gm_l58 = t526;
                                        gm_closure t527 = ((gm_closure){(void *)gm_f_fill_hhnc55b, (void *)&F.h, cx});
                                        gm_l59 = t527;
                                        void * t528 = F.l57;
                                        gm_t9qkh0rsooc8d t529 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t528) + 8));
                                        uint8_t t530 = GM_LD(uint8_t, (((uint8_t *)&t529) + 0));
                                        uint8_t t531 = (uint8_t)((t530 == ((uint8_t)21ULL)));
                                        gm_t9qkh0rsooc8d t532;
                                        GM_ST(uint8_t, ((uint8_t *)&t532 + 0), ((uint8_t)21ULL));
                                        if (t531) {
                                            gm_closure t533 = gm_l59;
                                            void * t534 = F.l57;
                                            int64_t t535 = GM_LD(int64_t, (((uint8_t *)t534) + 24));
                                            gm_closure t536 = t533;
                                            gm_node *ccx537 = t536.cx;
                                            void * t538 = t536.code;
                                            gm_b0_1 t539;
                                            if (GM_PTR_TAGGED(t538)) {
                                                ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t538))(t535, ((uint64_t)4ULL));
                                            } else {
                                                t539 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t538)(t536.env, ccx537, NULL, t535, ((uint64_t)4ULL));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll513;
                                            }
                                            goto gm_lb53;
                                        }
                                        void * t540 = F.l57;
                                        gm_t9qkh0rsooc8d t541 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t540) + 8));
                                        void * t542 = gm_l0;
                                        gm_t9qkh0rsooc8d t543 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t542));
                                        gm_tm0qiisklbpmb t544 = gm_f_macho_reloc_vtdn52j(t541, t543);
                                        gm_l86 = t544;
                                        uint32_t t545 = GM_LD(uint32_t, ((uint8_t *)&gm_l86));
                                        gm_l60 = t545;
                                        uint8_t t546 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 4));
                                        gm_l61 = t546;
                                        uint32_t t547 = GM_LD(uint32_t, (((uint8_t *)&gm_l86) + 8));
                                        gm_l62 = t547;
                                        void * t548 = F.l57;
                                        uint8_t t549 = GM_LD(uint8_t, (((uint8_t *)t548) + 16));
                                        if (t549) {
                                            gm_closure t550 = gm_l59;
                                            void * t551 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                            uint64_t t552 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            void * t553 = F.l57;
                                            uint32_t t554 = GM_LD(uint32_t, (((uint8_t *)t553) + 12));
                                            if ((uintptr_t)t554 >= (uintptr_t)(t552)) gm_trap_index((uintptr_t)t554, t552, gm_src7svim2n95chf, 133, 22);
                                            uint64_t t555 = GM_LD(uint64_t, (((uint8_t *)t551) + (uintptr_t)t554 * 8));
                                            if (!((uint64_t)(t555) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 133, 22);
                                            int64_t t556 = (int64_t)t555;
                                            void * t557 = F.l57;
                                            int64_t t558 = GM_LD(int64_t, (((uint8_t *)t557) + 24));
                                            int64_t r559; bool o560 = __builtin_add_overflow(t556, t558, &r559);
                                            if (o560) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 133, 22);
                                            int64_t t561 = r559;
                                            gm_closure t562 = t550;
                                            gm_node *ccx563 = t562.cx;
                                            void * t564 = t562.code;
                                            gm_b0_1 t565;
                                            if (GM_PTR_TAGGED(t564)) {
                                                ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t564))(t561, ((uint64_t)8ULL));
                                            } else {
                                                t565 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t564)(t562.env, ccx563, NULL, t561, ((uint64_t)8ULL));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll513;
                                            }
                                            gm_closure t566 = gm_l58;
                                            void * t567 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                            uint64_t t568 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                            void * t569 = F.l57;
                                            uint32_t t570 = GM_LD(uint32_t, (((uint8_t *)t569) + 12));
                                            if ((uintptr_t)t570 >= (uintptr_t)(t568)) gm_trap_index((uintptr_t)t570, t568, gm_src7svim2n95chf, 134, 27);
                                            uint32_t t571 = GM_LD(uint32_t, (((uint8_t *)t567) + (uintptr_t)t570 * 4));
                                            uint32_t t572 = gm_l60;
                                            uint8_t t573 = gm_l61;
                                            uint32_t t574 = gm_l62;
                                            gm_closure t575 = t566;
                                            gm_node *ccx576 = t575.cx;
                                            gm_node cn577; { gm_node *f = gm_find(cx, 587034433); if (f) { cn577 = *f; cn577.next = ccx576; ccx576 = &cn577; } }
                                            void * t578 = t575.code;
                                            gm_b0_1 t579;
                                            if (GM_PTR_TAGGED(t578)) {
                                                ((void (*)(uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))GM_PTR_UNTAG(t578))(t571, t572, t573, t574, ((uint8_t)0));
                                            } else {
                                                t579 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))t578)(t575.env, ccx576, NULL, t571, t572, t573, t574, ((uint8_t)0));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll513;
                                            }
                                            goto gm_lb53;
                                        }
                                        void * t580 = F.l57;
                                        gm_t9qkh0rsooc8d t581 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t580) + 8));
                                        uint8_t t582 = GM_LD(uint8_t, (((uint8_t *)&t581) + 0));
                                        uint8_t t583 = (uint8_t)((t582 == ((uint8_t)20ULL)));
                                        gm_t9qkh0rsooc8d t584;
                                        GM_ST(uint8_t, ((uint8_t *)&t584 + 0), ((uint8_t)20ULL));
                                        if (t583) {
                                            gm_closure t585 = gm_l59;
                                            void * t586 = F.l57;
                                            int64_t t587 = GM_LD(int64_t, (((uint8_t *)t586) + 24));
                                            gm_closure t588 = t585;
                                            gm_node *ccx589 = t588.cx;
                                            void * t590 = t588.code;
                                            gm_b0_1 t591;
                                            if (GM_PTR_TAGGED(t590)) {
                                                ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t590))(t587, ((uint64_t)8ULL));
                                            } else {
                                                t591 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t590)(t588.env, ccx589, NULL, t587, ((uint64_t)8ULL));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll513;
                                            }
                                        } else {
                                            uint8_t t592 = gm_l1;
                                            uint8_t t593 = (uint8_t)!t592;
                                            if (t593) {
                                                gm_closure t594 = gm_l59;
                                                void * t595 = F.l57;
                                                int64_t t596 = GM_LD(int64_t, (((uint8_t *)t595) + 24));
                                                int64_t r597; bool o598 = __builtin_add_overflow(t596, ((int64_t)4LL), &r597);
                                                if (o598) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 137, 76);
                                                int64_t t599 = r597;
                                                gm_closure t600 = t594;
                                                gm_node *ccx601 = t600.cx;
                                                void * t602 = t600.code;
                                                gm_b0_1 t603;
                                                if (GM_PTR_TAGGED(t602)) {
                                                    ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t602))(t599, ((uint64_t)4ULL));
                                                } else {
                                                    t603 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t602)(t600.env, ccx601, NULL, t599, ((uint64_t)4ULL));
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll513;
                                                }
                                            }
                                        }
                                        {
                                            {
                                                uint8_t t604 = gm_l1;
                                                if (!t604) {
                                                    goto gm_lb55;
                                                }
                                                void * t605 = F.l57;
                                                gm_t9qkh0rsooc8d t606 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t605) + 8));
                                                uint8_t t607 = GM_LD(uint8_t, (((uint8_t *)&t606) + 0));
                                                uint8_t t608 = (uint8_t)(!(t607 == ((uint8_t)20ULL)));
                                                if (!t608) {
                                                    goto gm_lb55;
                                                }
                                                void * t609 = F.l57;
                                                int64_t t610 = GM_LD(int64_t, (((uint8_t *)t609) + 24));
                                                uint8_t t611 = (!(t610 == ((int64_t)0LL)));
                                                if (!t611) {
                                                    goto gm_lb55;
                                                }
                                                void * t612 = F.l57;
                                                int64_t t613 = GM_LD(int64_t, (((uint8_t *)t612) + 24));
                                                uint8_t t614 = (t613 >= ((int64_t)-8388608LL));
                                                gm_t9qkh0rsooc8d t615;
                                                GM_ST(uint8_t, ((uint8_t *)&t615 + 0), ((uint8_t)20ULL));
                                                if (t614) {
                                                    void * t616 = F.l57;
                                                    int64_t t617 = GM_LD(int64_t, (((uint8_t *)t616) + 24));
                                                    uint8_t t618 = (t617 < ((int64_t)8388608LL));
                                                    gm_l87 = t618;
                                                } else {
                                                    gm_l87 = ((uint8_t)0);
                                                }
                                                uint8_t t619 = gm_l87;
                                                gm_f_insist_vokri9m(t619);
                                                gm_closure t620 = gm_l58;
                                                void * t621 = F.l57;
                                                int64_t t622 = GM_LD(int64_t, (((uint8_t *)t621) + 24));
                                                uint64_t t623;
                                                memset(&t623, 0, sizeof t623); memcpy(&t623, ((uint8_t *)&t622), sizeof t623 < 8 ? sizeof t623 : 8);
                                                uint64_t t624 = (uint64_t)(t623 & ((uint64_t)16777215ULL));
                                                if (!((uint64_t)(t624) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 140, 27);
                                                uint32_t t625 = (uint32_t)t624;
                                                gm_closure t626 = t620;
                                                gm_node *ccx627 = t626.cx;
                                                gm_node cn628; { gm_node *f = gm_find(cx, 587034433); if (f) { cn628 = *f; cn628.next = ccx627; ccx627 = &cn628; } }
                                                void * t629 = t626.code;
                                                gm_b0_1 t630;
                                                if (GM_PTR_TAGGED(t629)) {
                                                    ((void (*)(uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))GM_PTR_UNTAG(t629))(t625, ((uint32_t)10ULL), ((uint8_t)0), ((uint32_t)2ULL), ((uint8_t)0));
                                                } else {
                                                    t630 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))t629)(t626.env, ccx627, NULL, t625, ((uint32_t)10ULL), ((uint8_t)0), ((uint32_t)2ULL), ((uint8_t)0));
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll513;
                                                }
                                                goto gm_lb54;
                                            }
gm_lb55:;
                                        }
gm_lb54:;
                                        gm_closure t631 = gm_l58;
                                        void * t632 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                        uint64_t t633 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                        void * t634 = F.l57;
                                        uint32_t t635 = GM_LD(uint32_t, (((uint8_t *)t634) + 12));
                                        if ((uintptr_t)t635 >= (uintptr_t)(t633)) gm_trap_index((uintptr_t)t635, t633, gm_src7svim2n95chf, 142, 23);
                                        uint32_t t636 = GM_LD(uint32_t, (((uint8_t *)t632) + (uintptr_t)t635 * 4));
                                        uint32_t t637 = gm_l60;
                                        uint8_t t638 = gm_l61;
                                        uint32_t t639 = gm_l62;
                                        gm_closure t640 = t631;
                                        gm_node *ccx641 = t640.cx;
                                        gm_node cn642; { gm_node *f = gm_find(cx, 587034433); if (f) { cn642 = *f; cn642.next = ccx641; ccx641 = &cn642; } }
                                        void * t643 = t640.code;
                                        gm_b0_1 t644;
                                        if (GM_PTR_TAGGED(t643)) {
                                            ((void (*)(uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))GM_PTR_UNTAG(t643))(t636, t637, t638, t639, ((uint8_t)1));
                                        } else {
                                            t644 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))t643)(t640.env, ccx641, NULL, t636, t637, t638, t639, ((uint8_t)1));
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll513;
                                        }
                                    }
gm_lb53:;
                                }
                            }
                            goto gm_ls645;
gm_ll513:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb51; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb53; }
                            }
                            goto gm_ll492;
gm_ls645:;
gm_lb51:;
                            goto gm_lb49;
                        }
gm_lb50:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 109, 5);
                    }
gm_lb49:;
                }
gm_lb48:;
                uint64_t t646 = gm_l53;
                uint64_t t647 = (uint64_t)((uint64_t)t646 + (uint64_t)((uint64_t)1ULL));
                gm_l53 = t647;
            }
        }
        goto gm_ls648;
gm_ll492:;
        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb46; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb48; }
        }
        goto gm_lad;
gm_ls648:;
gm_lb46:;
    }
    {
        uint64_t t649 = gm_l51;
        uint64_t t650 = GM_LD(uint64_t, (((uint8_t *)&F.l48) + 8));
        uint64_t t651 = (uint64_t)t650;
        uint64_t r652; bool o653 = __builtin_add_overflow(t649, t651, &r652);
        if (o653) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 145, 15);
        uint64_t t654 = r652;
        gm_l63 = t654;
        gm_trqfvmjtt4sij t655;
        gm_f_list_uvfu1k1((void *)&t655, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l64 = t655;
        gm_closure t656 = ((gm_closure){(void *)gm_f_word_i4e59fq, (void *)&F.h, cx});
        gm_l65 = t656;
        gm_closure t657 = ((gm_closure){(void *)gm_f_long_c9h8d87, (void *)&F.h, cx});
        gm_l66 = t657;
        gm_closure t658 = ((gm_closure){(void *)gm_f_name_6oibfav, (void *)&F.h, cx});
        gm_l67 = t658;
        gm_closure t659 = gm_l65;
        gm_closure t660 = t659;
        gm_node *ccx661 = t660.cx;
        gm_node cn662; { gm_node *f = gm_find(cx, 587034433); if (f) { cn662 = *f; cn662.next = ccx661; ccx661 = &cn662; } }
        void * t663 = t660.code;
        gm_b0_1 t664;
        if (GM_PTR_TAGGED(t663)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t663))(((uint64_t)4277009103ULL));
        } else {
            t664 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t663)(t660.env, ccx661, NULL, ((uint64_t)4277009103ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t665 = gm_l65;
        uint8_t t666 = gm_l1;
        if (t666) {
            gm_l88 = ((uint64_t)16777228ULL);
        } else {
            gm_l88 = ((uint64_t)16777223ULL);
        }
        uint64_t t667 = gm_l88;
        gm_closure t668 = t665;
        gm_node *ccx669 = t668.cx;
        gm_node cn670; { gm_node *f = gm_find(cx, 587034433); if (f) { cn670 = *f; cn670.next = ccx669; ccx669 = &cn670; } }
        void * t671 = t668.code;
        gm_b0_1 t672;
        if (GM_PTR_TAGGED(t671)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t671))(t667);
        } else {
            t672 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t671)(t668.env, ccx669, NULL, t667);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t673 = gm_l65;
        uint8_t t674 = gm_l1;
        if (t674) {
            gm_l89 = ((uint64_t)0ULL);
        } else {
            gm_l89 = ((uint64_t)3ULL);
        }
        uint64_t t675 = gm_l89;
        gm_closure t676 = t673;
        gm_node *ccx677 = t676.cx;
        gm_node cn678; { gm_node *f = gm_find(cx, 587034433); if (f) { cn678 = *f; cn678.next = ccx677; ccx677 = &cn678; } }
        void * t679 = t676.code;
        gm_b0_1 t680;
        if (GM_PTR_TAGGED(t679)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t679))(t675);
        } else {
            t680 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t679)(t676.env, ccx677, NULL, t675);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t681 = gm_l65;
        gm_closure t682 = t681;
        gm_node *ccx683 = t682.cx;
        gm_node cn684; { gm_node *f = gm_find(cx, 587034433); if (f) { cn684 = *f; cn684.next = ccx683; ccx683 = &cn684; } }
        void * t685 = t682.code;
        gm_b0_1 t686;
        if (GM_PTR_TAGGED(t685)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t685))(((uint64_t)1ULL));
        } else {
            t686 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t685)(t682.env, ccx683, NULL, ((uint64_t)1ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t687 = gm_l65;
        gm_closure t688 = t687;
        gm_node *ccx689 = t688.cx;
        gm_node cn690; { gm_node *f = gm_find(cx, 587034433); if (f) { cn690 = *f; cn690.next = ccx689; ccx689 = &cn690; } }
        void * t691 = t688.code;
        gm_b0_1 t692;
        if (GM_PTR_TAGGED(t691)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t691))(((uint64_t)4ULL));
        } else {
            t692 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t691)(t688.env, ccx689, NULL, ((uint64_t)4ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t693 = gm_l65;
        uint64_t t694 = gm_l17;
        gm_closure t695 = t693;
        gm_node *ccx696 = t695.cx;
        gm_node cn697; { gm_node *f = gm_find(cx, 587034433); if (f) { cn697 = *f; cn697.next = ccx696; ccx696 = &cn697; } }
        void * t698 = t695.code;
        gm_b0_1 t699;
        if (GM_PTR_TAGGED(t698)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t698))(t694);
        } else {
            t699 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t698)(t695.env, ccx696, NULL, t694);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t700 = gm_l65;
        gm_closure t701 = t700;
        gm_node *ccx702 = t701.cx;
        gm_node cn703; { gm_node *f = gm_find(cx, 587034433); if (f) { cn703 = *f; cn703.next = ccx702; ccx702 = &cn703; } }
        void * t704 = t701.code;
        gm_b0_1 t705;
        if (GM_PTR_TAGGED(t704)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t704))(((uint64_t)0ULL));
        } else {
            t705 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t704)(t701.env, ccx702, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t706 = gm_l65;
        gm_closure t707 = t706;
        gm_node *ccx708 = t707.cx;
        gm_node cn709; { gm_node *f = gm_find(cx, 587034433); if (f) { cn709 = *f; cn709.next = ccx708; ccx708 = &cn709; } }
        void * t710 = t707.code;
        gm_b0_1 t711;
        if (GM_PTR_TAGGED(t710)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t710))(((uint64_t)0ULL));
        } else {
            t711 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t710)(t707.env, ccx708, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t712 = gm_l65;
        gm_closure t713 = t712;
        gm_node *ccx714 = t713.cx;
        gm_node cn715; { gm_node *f = gm_find(cx, 587034433); if (f) { cn715 = *f; cn715.next = ccx714; ccx714 = &cn715; } }
        void * t716 = t713.code;
        gm_b0_1 t717;
        if (GM_PTR_TAGGED(t716)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t716))(((uint64_t)25ULL));
        } else {
            t717 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t716)(t713.env, ccx714, NULL, ((uint64_t)25ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t718 = gm_l65;
        uint32_t t719 = gm_l11;
        uint64_t t720 = (uint64_t)t719;
        uint64_t r721; bool o722 = __builtin_mul_overflow(((uint64_t)80ULL), t720, &r721);
        if (o722) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 164, 15);
        uint64_t t723 = r721;
        uint64_t r724; bool o725 = __builtin_add_overflow(((uint64_t)72ULL), t723, &r724);
        if (o725) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 164, 10);
        uint64_t t726 = r724;
        gm_closure t727 = t718;
        gm_node *ccx728 = t727.cx;
        gm_node cn729; { gm_node *f = gm_find(cx, 587034433); if (f) { cn729 = *f; cn729.next = ccx728; ccx728 = &cn729; } }
        void * t730 = t727.code;
        gm_b0_1 t731;
        if (GM_PTR_TAGGED(t730)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t730))(t726);
        } else {
            t731 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t730)(t727.env, ccx728, NULL, t726);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t732 = gm_l67;
        gm_b16_8 t733;
        GM_ST(void *, (uint8_t *)&t733, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t733 + 8, (uintptr_t)(0));
        gm_closure t734 = t732;
        gm_node *ccx735 = t734.cx;
        gm_node cn736; { gm_node *f = gm_find(cx, 587034433); if (f) { cn736 = *f; cn736.next = ccx735; ccx735 = &cn736; } }
        void * t737 = t734.code;
        gm_b0_1 t738;
        if (GM_PTR_TAGGED(t737)) {
            ((void (*)(gm_b16_8))GM_PTR_UNTAG(t737))(t733);
        } else {
            t738 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t737)(t734.env, ccx735, NULL, t733);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t739 = gm_l66;
        gm_closure t740 = t739;
        gm_node *ccx741 = t740.cx;
        gm_node cn742; { gm_node *f = gm_find(cx, 587034433); if (f) { cn742 = *f; cn742.next = ccx741; ccx741 = &cn742; } }
        void * t743 = t740.code;
        gm_b0_1 t744;
        if (GM_PTR_TAGGED(t743)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t743))(((uint64_t)0ULL));
        } else {
            t744 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t743)(t740.env, ccx741, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t745 = gm_l66;
        uint64_t t746 = gm_l29;
        gm_closure t747 = t745;
        gm_node *ccx748 = t747.cx;
        gm_node cn749; { gm_node *f = gm_find(cx, 587034433); if (f) { cn749 = *f; cn749.next = ccx748; ccx748 = &cn749; } }
        void * t750 = t747.code;
        gm_b0_1 t751;
        if (GM_PTR_TAGGED(t750)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t750))(t746);
        } else {
            t751 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t750)(t747.env, ccx748, NULL, t746);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t752 = gm_l66;
        uint64_t t753 = gm_l19;
        gm_closure t754 = t752;
        gm_node *ccx755 = t754.cx;
        gm_node cn756; { gm_node *f = gm_find(cx, 587034433); if (f) { cn756 = *f; cn756.next = ccx755; ccx755 = &cn756; } }
        void * t757 = t754.code;
        gm_b0_1 t758;
        if (GM_PTR_TAGGED(t757)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t757))(t753);
        } else {
            t758 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t757)(t754.env, ccx755, NULL, t753);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t759 = gm_l66;
        uint64_t t760 = gm_l30;
        gm_closure t761 = t759;
        gm_node *ccx762 = t761.cx;
        gm_node cn763; { gm_node *f = gm_find(cx, 587034433); if (f) { cn763 = *f; cn763.next = ccx762; ccx762 = &cn763; } }
        void * t764 = t761.code;
        gm_b0_1 t765;
        if (GM_PTR_TAGGED(t764)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t764))(t760);
        } else {
            t765 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t764)(t761.env, ccx762, NULL, t760);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t766 = gm_l65;
        gm_closure t767 = t766;
        gm_node *ccx768 = t767.cx;
        gm_node cn769; { gm_node *f = gm_find(cx, 587034433); if (f) { cn769 = *f; cn769.next = ccx768; ccx768 = &cn769; } }
        void * t770 = t767.code;
        gm_b0_1 t771;
        if (GM_PTR_TAGGED(t770)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t770))(((uint64_t)7ULL));
        } else {
            t771 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t770)(t767.env, ccx768, NULL, ((uint64_t)7ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_closure t772 = gm_l65;
        gm_closure t773 = t772;
        gm_node *ccx774 = t773.cx;
        gm_node cn775; { gm_node *f = gm_find(cx, 587034433); if (f) { cn775 = *f; cn775.next = ccx774; ccx774 = &cn775; } }
        void * t776 = t773.code;
        gm_b0_1 t777;
        if (GM_PTR_TAGGED(t776)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t776))(((uint64_t)7ULL));
        } else {
            t777 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t776)(t773.env, ccx774, NULL, ((uint64_t)7ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t778 = gm_l65;
        uint32_t t779 = gm_l11;
        uint64_t t780 = (uint64_t)t779;
        gm_closure t781 = t778;
        gm_node *ccx782 = t781.cx;
        gm_node cn783; { gm_node *f = gm_find(cx, 587034433); if (f) { cn783 = *f; cn783.next = ccx782; ccx782 = &cn783; } }
        void * t784 = t781.code;
        gm_b0_1 t785;
        if (GM_PTR_TAGGED(t784)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t784))(t780);
        } else {
            t785 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t784)(t781.env, ccx782, NULL, t780);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t786 = gm_l65;
        gm_closure t787 = t786;
        gm_node *ccx788 = t787.cx;
        gm_node cn789; { gm_node *f = gm_find(cx, 587034433); if (f) { cn789 = *f; cn789.next = ccx788; ccx788 = &cn789; } }
        void * t790 = t787.code;
        gm_b0_1 t791;
        if (GM_PTR_TAGGED(t790)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t790))(((uint64_t)0ULL));
        } else {
            t791 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t790)(t787.env, ccx788, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l69 = ((uint64_t)0ULL);
        uint64_t t792 = gm_l2;
        gm_l68 = t792;
        {
            {
                uint64_t t794 = gm_l69;
                uint64_t t795 = gm_l68;
                uint8_t t796 = (t794 < t795);
                if (!t796) {
                    goto gm_lb79;
                }
                uint64_t t797 = (uint64_t)((uint64_t)t795 - (uint64_t)((uint64_t)1ULL));
                uint64_t t798 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t799 = (t797 < t798);
                if (!t799) {
                    goto gm_lb79;
                }
                for (;;) {
                    uint64_t t800 = gm_l69;
                    uint64_t t801 = gm_l68;
                    uint8_t t802 = (t800 < t801);
                    if (!t802) {
                        goto gm_lb56;
                    }
                    {
                        {
                            {
                                uint64_t t803 = gm_l69;
                                gm_l70 = t803;
                                void * t804 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t805 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t806 = gm_l70;
                                uint8_t t807 = GM_LD(uint8_t, (((uint8_t *)t804) + (uintptr_t)t806 * 1));
                                uint8_t t808 = (uint8_t)!t807;
                                if (t808) {
                                    goto gm_lb80;
                                }
                                void * t809 = gm_l0;
                                void * t810 = GM_LD(void *, (((uint8_t *)t809) + 8));
                                uint64_t t811 = GM_LD(uint64_t, ((((uint8_t *)t809) + 8) + 8));
                                uint64_t t812 = gm_l70;
                                if ((uintptr_t)t812 >= (uintptr_t)(t811)) gm_trap_index((uintptr_t)t812, t811, gm_src7svim2n95chf, 176, 15);
                                void * t813 = (void *)(((uint8_t *)t810) + (uintptr_t)t812 * 112);
                                gm_l71 = t813;
                                uint64_t t814 = gm_l70;
                                uint8_t t815 = (t814 < ((uint64_t)8ULL));
                                if (t815) {
                                    gm_closure t816 = gm_l67;
                                    uint64_t t817 = gm_l70;
                                    gm_b16_8 t818 = GM_LD(gm_b16_8, (((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t817 * 40));
                                    gm_closure t819 = t816;
                                    gm_node *ccx820 = t819.cx;
                                    gm_node cn821; { gm_node *f = gm_find(cx, 587034433); if (f) { cn821 = *f; cn821.next = ccx820; ccx820 = &cn821; } }
                                    void * t822 = t819.code;
                                    gm_b0_1 t823;
                                    if (GM_PTR_TAGGED(t822)) {
                                        ((void (*)(gm_b16_8))GM_PTR_UNTAG(t822))(t818);
                                    } else {
                                        t823 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t822)(t819.env, ccx820, NULL, t818);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll793;
                                    }
                                    gm_closure t824 = gm_l67;
                                    uint64_t t825 = gm_l70;
                                    gm_b16_8 t826 = GM_LD(gm_b16_8, ((((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t825 * 40) + 16));
                                    gm_closure t827 = t824;
                                    gm_node *ccx828 = t827.cx;
                                    gm_node cn829; { gm_node *f = gm_find(cx, 587034433); if (f) { cn829 = *f; cn829.next = ccx828; ccx828 = &cn829; } }
                                    void * t830 = t827.code;
                                    gm_b0_1 t831;
                                    if (GM_PTR_TAGGED(t830)) {
                                        ((void (*)(gm_b16_8))GM_PTR_UNTAG(t830))(t826);
                                    } else {
                                        t831 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t830)(t827.env, ccx828, NULL, t826);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll793;
                                    }
                                } else {
                                    gm_closure t832 = gm_l67;
                                    void * t833 = gm_l71;
                                    void * t834 = GM_LD(void *, ((uint8_t *)t833));
                                    uint64_t t835 = GM_LD(uint64_t, (((uint8_t *)t833) + 8));
                                    uint64_t t836 = (uintptr_t)((uint64_t)1ULL);
                                    uint64_t t837 = (uintptr_t)t835;
                                    if (t836 > t837 || t837 > (uintptr_t)t835) gm_trap_slice(t836, t837, t835, gm_src7svim2n95chf, 182, 37);
                                    uint64_t t838 = ((uintptr_t)t835) - (uintptr_t)((uint64_t)1ULL);
                                    gm_b16_8 t839;
                                    GM_ST(void *, (uint8_t *)&t839, (void *)(((uint8_t *)t834 + (uintptr_t)((uint64_t)1ULL) * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t839 + 8, (uintptr_t)(t838));
                                    gm_tnpifv20irnph t840;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t840 + 0), t839);
                                    gm_b16_8 t841 = gm_f_format_sdtql8r((void *)NULL, cx, NULL, t840);
                                    if (gm_unw.kind) {
                                        goto gm_ll793;
                                    }
                                    gm_b16_8 t842 = GM_LD(gm_b16_8, ((uint8_t *)&t841));
                                    gm_closure t843 = t832;
                                    gm_node *ccx844 = t843.cx;
                                    gm_node cn845; { gm_node *f = gm_find(cx, 587034433); if (f) { cn845 = *f; cn845.next = ccx844; ccx844 = &cn845; } }
                                    void * t846 = t843.code;
                                    gm_b0_1 t847;
                                    if (GM_PTR_TAGGED(t846)) {
                                        ((void (*)(gm_b16_8))GM_PTR_UNTAG(t846))(t842);
                                    } else {
                                        t847 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t846)(t843.env, ccx844, NULL, t842);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll793;
                                    }
                                    gm_closure t848 = gm_l67;
                                    gm_b16_8 t849;
                                    GM_ST(void *, (uint8_t *)&t849, (void *)(gm_s288c9ppq3g1d));
                                    GM_ST(uintptr_t, (uint8_t *)&t849 + 8, (uintptr_t)(7));
                                    gm_closure t850 = t848;
                                    gm_node *ccx851 = t850.cx;
                                    gm_node cn852; { gm_node *f = gm_find(cx, 587034433); if (f) { cn852 = *f; cn852.next = ccx851; ccx851 = &cn852; } }
                                    void * t853 = t850.code;
                                    gm_b0_1 t854;
                                    if (GM_PTR_TAGGED(t853)) {
                                        ((void (*)(gm_b16_8))GM_PTR_UNTAG(t853))(t849);
                                    } else {
                                        t854 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t853)(t850.env, ccx851, NULL, t849);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll793;
                                    }
                                }
                                gm_closure t855 = gm_l66;
                                void * t856 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t857 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t858 = gm_l70;
                                if ((uintptr_t)t858 >= (uintptr_t)(t857)) gm_trap_index((uintptr_t)t858, t857, gm_src7svim2n95chf, 185, 14);
                                uint64_t t859 = GM_LD(uint64_t, (((uint8_t *)t856) + (uintptr_t)t858 * 8));
                                gm_closure t860 = t855;
                                gm_node *ccx861 = t860.cx;
                                gm_node cn862; { gm_node *f = gm_find(cx, 587034433); if (f) { cn862 = *f; cn862.next = ccx861; ccx861 = &cn862; } }
                                void * t863 = t860.code;
                                gm_b0_1 t864;
                                if (GM_PTR_TAGGED(t863)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t863))(t859);
                                } else {
                                    t864 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t863)(t860.env, ccx861, NULL, t859);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t865 = gm_l66;
                                void * t866 = gm_l71;
                                uint64_t t867 = GM_LD(uint64_t, (((uint8_t *)t866) + 56));
                                void * t868 = gm_l71;
                                uint64_t t869 = GM_LD(uint64_t, ((((uint8_t *)t868) + 16) + 8));
                                uint64_t t870 = (uint64_t)t869;
                                uint64_t t871 = (t867 > t870 ? t867 : t870);
                                gm_closure t872 = t865;
                                gm_node *ccx873 = t872.cx;
                                gm_node cn874; { gm_node *f = gm_find(cx, 587034433); if (f) { cn874 = *f; cn874.next = ccx873; ccx873 = &cn874; } }
                                void * t875 = t872.code;
                                gm_b0_1 t876;
                                if (GM_PTR_TAGGED(t875)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t875))(t871);
                                } else {
                                    t876 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t875)(t872.env, ccx873, NULL, t871);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t877 = gm_l65;
                                void * t878 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                uint64_t t879 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint64_t t880 = gm_l70;
                                if ((uintptr_t)t880 >= (uintptr_t)(t879)) gm_trap_index((uintptr_t)t880, t879, gm_src7svim2n95chf, 187, 14);
                                uint64_t t881 = GM_LD(uint64_t, (((uint8_t *)t878) + (uintptr_t)t880 * 8));
                                gm_closure t882 = t877;
                                gm_node *ccx883 = t882.cx;
                                gm_node cn884; { gm_node *f = gm_find(cx, 587034433); if (f) { cn884 = *f; cn884.next = ccx883; ccx883 = &cn884; } }
                                void * t885 = t882.code;
                                gm_b0_1 t886;
                                if (GM_PTR_TAGGED(t885)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t885))(t881);
                                } else {
                                    t886 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t885)(t882.env, ccx883, NULL, t881);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t887 = gm_l65;
                                void * t888 = gm_l71;
                                uint64_t t889 = GM_LD(uint64_t, (((uint8_t *)t888) + 64));
                                uint32_t t890 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t889) & (((unsigned __int128)1 << 64) - 1)), 64);
                                uint64_t t891 = (uint64_t)t890;
                                gm_closure t892 = t887;
                                gm_node *ccx893 = t892.cx;
                                gm_node cn894; { gm_node *f = gm_find(cx, 587034433); if (f) { cn894 = *f; cn894.next = ccx893; ccx893 = &cn894; } }
                                void * t895 = t892.code;
                                gm_b0_1 t896;
                                if (GM_PTR_TAGGED(t895)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t895))(t891);
                                } else {
                                    t896 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t895)(t892.env, ccx893, NULL, t891);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t897 = gm_l65;
                                void * t898 = GM_LD(void *, ((uint8_t *)&F.l50));
                                uint64_t t899 = GM_LD(uint64_t, (((uint8_t *)&F.l50) + 8));
                                uint64_t t900 = gm_l70;
                                if ((uintptr_t)t900 >= (uintptr_t)(t899)) gm_trap_index((uintptr_t)t900, t899, gm_src7svim2n95chf, 189, 17);
                                uint64_t t901 = GM_LD(uint64_t, (((uint8_t *)t898) + (uintptr_t)t900 * 8));
                                uint8_t t902 = ((t901 == ((uint64_t)0ULL)));
                                if (t902) {
                                    gm_l90 = ((uint64_t)0ULL);
                                } else {
                                    void * t903 = GM_LD(void *, ((uint8_t *)&gm_l49));
                                    uint64_t t904 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                                    uint64_t t905 = gm_l70;
                                    if ((uintptr_t)t905 >= (uintptr_t)(t904)) gm_trap_index((uintptr_t)t905, t904, gm_src7svim2n95chf, 189, 41);
                                    uint64_t t906 = GM_LD(uint64_t, (((uint8_t *)t903) + (uintptr_t)t905 * 8));
                                    gm_l90 = t906;
                                }
                                uint64_t t907 = gm_l90;
                                gm_closure t908 = t897;
                                gm_node *ccx909 = t908.cx;
                                gm_node cn910; { gm_node *f = gm_find(cx, 587034433); if (f) { cn910 = *f; cn910.next = ccx909; ccx909 = &cn910; } }
                                void * t911 = t908.code;
                                gm_b0_1 t912;
                                if (GM_PTR_TAGGED(t911)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t911))(t907);
                                } else {
                                    t912 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t911)(t908.env, ccx909, NULL, t907);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t913 = gm_l65;
                                void * t914 = GM_LD(void *, ((uint8_t *)&F.l50));
                                uint64_t t915 = GM_LD(uint64_t, (((uint8_t *)&F.l50) + 8));
                                uint64_t t916 = gm_l70;
                                if ((uintptr_t)t916 >= (uintptr_t)(t915)) gm_trap_index((uintptr_t)t916, t915, gm_src7svim2n95chf, 190, 14);
                                uint64_t t917 = GM_LD(uint64_t, (((uint8_t *)t914) + (uintptr_t)t916 * 8));
                                gm_closure t918 = t913;
                                gm_node *ccx919 = t918.cx;
                                gm_node cn920; { gm_node *f = gm_find(cx, 587034433); if (f) { cn920 = *f; cn920.next = ccx919; ccx919 = &cn920; } }
                                void * t921 = t918.code;
                                gm_b0_1 t922;
                                if (GM_PTR_TAGGED(t921)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t921))(t917);
                                } else {
                                    t922 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t921)(t918.env, ccx919, NULL, t917);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t923 = gm_l65;
                                uint64_t t924 = gm_l70;
                                uint8_t t925 = (t924 < ((uint64_t)8ULL));
                                if (t925) {
                                    uint64_t t926 = gm_l70;
                                    uint32_t t927 = GM_LD(uint32_t, ((((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t926 * 40) + 32));
                                    gm_l91 = t927;
                                } else {
                                    gm_l91 = ((uint32_t)33554432ULL);
                                }
                                uint32_t t928 = gm_l91;
                                uint64_t t929 = (uint64_t)t928;
                                gm_closure t930 = t923;
                                gm_node *ccx931 = t930.cx;
                                gm_node cn932; { gm_node *f = gm_find(cx, 587034433); if (f) { cn932 = *f; cn932.next = ccx931; ccx931 = &cn932; } }
                                void * t933 = t930.code;
                                gm_b0_1 t934;
                                if (GM_PTR_TAGGED(t933)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t933))(t929);
                                } else {
                                    t934 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t933)(t930.env, ccx931, NULL, t929);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t935 = gm_l65;
                                gm_closure t936 = t935;
                                gm_node *ccx937 = t936.cx;
                                gm_node cn938; { gm_node *f = gm_find(cx, 587034433); if (f) { cn938 = *f; cn938.next = ccx937; ccx937 = &cn938; } }
                                void * t939 = t936.code;
                                gm_b0_1 t940;
                                if (GM_PTR_TAGGED(t939)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t939))(((uint64_t)0ULL));
                                } else {
                                    t940 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t939)(t936.env, ccx937, NULL, ((uint64_t)0ULL));
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t941 = gm_l65;
                                gm_closure t942 = t941;
                                gm_node *ccx943 = t942.cx;
                                gm_node cn944; { gm_node *f = gm_find(cx, 587034433); if (f) { cn944 = *f; cn944.next = ccx943; ccx943 = &cn944; } }
                                void * t945 = t942.code;
                                gm_b0_1 t946;
                                if (GM_PTR_TAGGED(t945)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t945))(((uint64_t)0ULL));
                                } else {
                                    t946 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t945)(t942.env, ccx943, NULL, ((uint64_t)0ULL));
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t947 = gm_l65;
                                gm_closure t948 = t947;
                                gm_node *ccx949 = t948.cx;
                                gm_node cn950; { gm_node *f = gm_find(cx, 587034433); if (f) { cn950 = *f; cn950.next = ccx949; ccx949 = &cn950; } }
                                void * t951 = t948.code;
                                gm_b0_1 t952;
                                if (GM_PTR_TAGGED(t951)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t951))(((uint64_t)0ULL));
                                } else {
                                    t952 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t951)(t948.env, ccx949, NULL, ((uint64_t)0ULL));
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                goto gm_lb81;
                            }
gm_lb82:;
                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 174, 5);
                        }
gm_lb81:;
                    }
gm_lb80:;
                    uint64_t t953 = gm_l69;
                    uint64_t t954 = (uint64_t)((uint64_t)t953 + (uint64_t)((uint64_t)1ULL));
                    gm_l69 = t954;
                }
            }
gm_lb79:;
            for (;;) {
                uint64_t t955 = gm_l69;
                uint64_t t956 = gm_l68;
                uint8_t t957 = (t955 < t956);
                if (!t957) {
                    goto gm_lb56;
                }
                {
                    {
                        {
                            uint64_t t958 = gm_l69;
                            gm_l70 = t958;
                            void * t959 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t960 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t961 = gm_l70;
                            if ((uintptr_t)t961 >= (uintptr_t)(t960)) gm_trap_index((uintptr_t)t961, t960, gm_src7svim2n95chf, 175, 16);
                            uint8_t t962 = GM_LD(uint8_t, (((uint8_t *)t959) + (uintptr_t)t961 * 1));
                            uint8_t t963 = (uint8_t)!t962;
                            if (t963) {
                                goto gm_lb58;
                            }
                            void * t964 = gm_l0;
                            void * t965 = GM_LD(void *, (((uint8_t *)t964) + 8));
                            uint64_t t966 = GM_LD(uint64_t, ((((uint8_t *)t964) + 8) + 8));
                            uint64_t t967 = gm_l70;
                            if ((uintptr_t)t967 >= (uintptr_t)(t966)) gm_trap_index((uintptr_t)t967, t966, gm_src7svim2n95chf, 176, 15);
                            void * t968 = (void *)(((uint8_t *)t965) + (uintptr_t)t967 * 112);
                            gm_l71 = t968;
                            uint64_t t969 = gm_l70;
                            uint8_t t970 = (t969 < ((uint64_t)8ULL));
                            if (t970) {
                                gm_closure t971 = gm_l67;
                                uint64_t t972 = gm_l70;
                                gm_b16_8 t973 = GM_LD(gm_b16_8, (((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t972 * 40));
                                gm_closure t974 = t971;
                                gm_node *ccx975 = t974.cx;
                                gm_node cn976; { gm_node *f = gm_find(cx, 587034433); if (f) { cn976 = *f; cn976.next = ccx975; ccx975 = &cn976; } }
                                void * t977 = t974.code;
                                gm_b0_1 t978;
                                if (GM_PTR_TAGGED(t977)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t977))(t973);
                                } else {
                                    t978 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t977)(t974.env, ccx975, NULL, t973);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t979 = gm_l67;
                                uint64_t t980 = gm_l70;
                                gm_b16_8 t981 = GM_LD(gm_b16_8, ((((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t980 * 40) + 16));
                                gm_closure t982 = t979;
                                gm_node *ccx983 = t982.cx;
                                gm_node cn984; { gm_node *f = gm_find(cx, 587034433); if (f) { cn984 = *f; cn984.next = ccx983; ccx983 = &cn984; } }
                                void * t985 = t982.code;
                                gm_b0_1 t986;
                                if (GM_PTR_TAGGED(t985)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t985))(t981);
                                } else {
                                    t986 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t985)(t982.env, ccx983, NULL, t981);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                            } else {
                                gm_closure t987 = gm_l67;
                                void * t988 = gm_l71;
                                void * t989 = GM_LD(void *, ((uint8_t *)t988));
                                uint64_t t990 = GM_LD(uint64_t, (((uint8_t *)t988) + 8));
                                uint64_t t991 = (uintptr_t)((uint64_t)1ULL);
                                uint64_t t992 = (uintptr_t)t990;
                                if (t991 > t992 || t992 > (uintptr_t)t990) gm_trap_slice(t991, t992, t990, gm_src7svim2n95chf, 182, 37);
                                uint64_t t993 = ((uintptr_t)t990) - (uintptr_t)((uint64_t)1ULL);
                                gm_b16_8 t994;
                                GM_ST(void *, (uint8_t *)&t994, (void *)(((uint8_t *)t989 + (uintptr_t)((uint64_t)1ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t994 + 8, (uintptr_t)(t993));
                                gm_tnpifv20irnph t995;
                                GM_ST(gm_b16_8, ((uint8_t *)&t995 + 0), t994);
                                gm_b16_8 t996 = gm_f_format_sdtql8r((void *)NULL, cx, NULL, t995);
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_b16_8 t997 = GM_LD(gm_b16_8, ((uint8_t *)&t996));
                                gm_closure t998 = t987;
                                gm_node *ccx999 = t998.cx;
                                gm_node cn1000; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1000 = *f; cn1000.next = ccx999; ccx999 = &cn1000; } }
                                void * t1001 = t998.code;
                                gm_b0_1 t1002;
                                if (GM_PTR_TAGGED(t1001)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t1001))(t997);
                                } else {
                                    t1002 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t1001)(t998.env, ccx999, NULL, t997);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t1003 = gm_l67;
                                gm_b16_8 t1004;
                                GM_ST(void *, (uint8_t *)&t1004, (void *)(gm_s288c9ppq3g1d));
                                GM_ST(uintptr_t, (uint8_t *)&t1004 + 8, (uintptr_t)(7));
                                gm_closure t1005 = t1003;
                                gm_node *ccx1006 = t1005.cx;
                                gm_node cn1007; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1007 = *f; cn1007.next = ccx1006; ccx1006 = &cn1007; } }
                                void * t1008 = t1005.code;
                                gm_b0_1 t1009;
                                if (GM_PTR_TAGGED(t1008)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t1008))(t1004);
                                } else {
                                    t1009 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t1008)(t1005.env, ccx1006, NULL, t1004);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                            }
                            gm_closure t1010 = gm_l66;
                            void * t1011 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t1012 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t1013 = gm_l70;
                            if ((uintptr_t)t1013 >= (uintptr_t)(t1012)) gm_trap_index((uintptr_t)t1013, t1012, gm_src7svim2n95chf, 185, 14);
                            uint64_t t1014 = GM_LD(uint64_t, (((uint8_t *)t1011) + (uintptr_t)t1013 * 8));
                            gm_closure t1015 = t1010;
                            gm_node *ccx1016 = t1015.cx;
                            gm_node cn1017; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1017 = *f; cn1017.next = ccx1016; ccx1016 = &cn1017; } }
                            void * t1018 = t1015.code;
                            gm_b0_1 t1019;
                            if (GM_PTR_TAGGED(t1018)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1018))(t1014);
                            } else {
                                t1019 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1018)(t1015.env, ccx1016, NULL, t1014);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1020 = gm_l66;
                            void * t1021 = gm_l71;
                            uint64_t t1022 = GM_LD(uint64_t, (((uint8_t *)t1021) + 56));
                            void * t1023 = gm_l71;
                            uint64_t t1024 = GM_LD(uint64_t, ((((uint8_t *)t1023) + 16) + 8));
                            uint64_t t1025 = (uint64_t)t1024;
                            uint64_t t1026 = (t1022 > t1025 ? t1022 : t1025);
                            gm_closure t1027 = t1020;
                            gm_node *ccx1028 = t1027.cx;
                            gm_node cn1029; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1029 = *f; cn1029.next = ccx1028; ccx1028 = &cn1029; } }
                            void * t1030 = t1027.code;
                            gm_b0_1 t1031;
                            if (GM_PTR_TAGGED(t1030)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1030))(t1026);
                            } else {
                                t1031 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1030)(t1027.env, ccx1028, NULL, t1026);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1032 = gm_l65;
                            void * t1033 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t1034 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint64_t t1035 = gm_l70;
                            if ((uintptr_t)t1035 >= (uintptr_t)(t1034)) gm_trap_index((uintptr_t)t1035, t1034, gm_src7svim2n95chf, 187, 14);
                            uint64_t t1036 = GM_LD(uint64_t, (((uint8_t *)t1033) + (uintptr_t)t1035 * 8));
                            gm_closure t1037 = t1032;
                            gm_node *ccx1038 = t1037.cx;
                            gm_node cn1039; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1039 = *f; cn1039.next = ccx1038; ccx1038 = &cn1039; } }
                            void * t1040 = t1037.code;
                            gm_b0_1 t1041;
                            if (GM_PTR_TAGGED(t1040)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1040))(t1036);
                            } else {
                                t1041 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1040)(t1037.env, ccx1038, NULL, t1036);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1042 = gm_l65;
                            void * t1043 = gm_l71;
                            uint64_t t1044 = GM_LD(uint64_t, (((uint8_t *)t1043) + 64));
                            uint32_t t1045 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t1044) & (((unsigned __int128)1 << 64) - 1)), 64);
                            uint64_t t1046 = (uint64_t)t1045;
                            gm_closure t1047 = t1042;
                            gm_node *ccx1048 = t1047.cx;
                            gm_node cn1049; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1049 = *f; cn1049.next = ccx1048; ccx1048 = &cn1049; } }
                            void * t1050 = t1047.code;
                            gm_b0_1 t1051;
                            if (GM_PTR_TAGGED(t1050)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1050))(t1046);
                            } else {
                                t1051 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1050)(t1047.env, ccx1048, NULL, t1046);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1052 = gm_l65;
                            void * t1053 = GM_LD(void *, ((uint8_t *)&F.l50));
                            uint64_t t1054 = GM_LD(uint64_t, (((uint8_t *)&F.l50) + 8));
                            uint64_t t1055 = gm_l70;
                            if ((uintptr_t)t1055 >= (uintptr_t)(t1054)) gm_trap_index((uintptr_t)t1055, t1054, gm_src7svim2n95chf, 189, 17);
                            uint64_t t1056 = GM_LD(uint64_t, (((uint8_t *)t1053) + (uintptr_t)t1055 * 8));
                            uint8_t t1057 = ((t1056 == ((uint64_t)0ULL)));
                            if (t1057) {
                                gm_l90 = ((uint64_t)0ULL);
                            } else {
                                void * t1058 = GM_LD(void *, ((uint8_t *)&gm_l49));
                                uint64_t t1059 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                                uint64_t t1060 = gm_l70;
                                if ((uintptr_t)t1060 >= (uintptr_t)(t1059)) gm_trap_index((uintptr_t)t1060, t1059, gm_src7svim2n95chf, 189, 41);
                                uint64_t t1061 = GM_LD(uint64_t, (((uint8_t *)t1058) + (uintptr_t)t1060 * 8));
                                gm_l90 = t1061;
                            }
                            uint64_t t1062 = gm_l90;
                            gm_closure t1063 = t1052;
                            gm_node *ccx1064 = t1063.cx;
                            gm_node cn1065; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1065 = *f; cn1065.next = ccx1064; ccx1064 = &cn1065; } }
                            void * t1066 = t1063.code;
                            gm_b0_1 t1067;
                            if (GM_PTR_TAGGED(t1066)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1066))(t1062);
                            } else {
                                t1067 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1066)(t1063.env, ccx1064, NULL, t1062);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1068 = gm_l65;
                            void * t1069 = GM_LD(void *, ((uint8_t *)&F.l50));
                            uint64_t t1070 = GM_LD(uint64_t, (((uint8_t *)&F.l50) + 8));
                            uint64_t t1071 = gm_l70;
                            if ((uintptr_t)t1071 >= (uintptr_t)(t1070)) gm_trap_index((uintptr_t)t1071, t1070, gm_src7svim2n95chf, 190, 14);
                            uint64_t t1072 = GM_LD(uint64_t, (((uint8_t *)t1069) + (uintptr_t)t1071 * 8));
                            gm_closure t1073 = t1068;
                            gm_node *ccx1074 = t1073.cx;
                            gm_node cn1075; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1075 = *f; cn1075.next = ccx1074; ccx1074 = &cn1075; } }
                            void * t1076 = t1073.code;
                            gm_b0_1 t1077;
                            if (GM_PTR_TAGGED(t1076)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1076))(t1072);
                            } else {
                                t1077 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1076)(t1073.env, ccx1074, NULL, t1072);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1078 = gm_l65;
                            uint64_t t1079 = gm_l70;
                            uint8_t t1080 = (t1079 < ((uint64_t)8ULL));
                            if (t1080) {
                                uint64_t t1081 = gm_l70;
                                uint32_t t1082 = GM_LD(uint32_t, ((((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t1081 * 40) + 32));
                                gm_l91 = t1082;
                            } else {
                                gm_l91 = ((uint32_t)33554432ULL);
                            }
                            uint32_t t1083 = gm_l91;
                            uint64_t t1084 = (uint64_t)t1083;
                            gm_closure t1085 = t1078;
                            gm_node *ccx1086 = t1085.cx;
                            gm_node cn1087; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1087 = *f; cn1087.next = ccx1086; ccx1086 = &cn1087; } }
                            void * t1088 = t1085.code;
                            gm_b0_1 t1089;
                            if (GM_PTR_TAGGED(t1088)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1088))(t1084);
                            } else {
                                t1089 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1088)(t1085.env, ccx1086, NULL, t1084);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1090 = gm_l65;
                            gm_closure t1091 = t1090;
                            gm_node *ccx1092 = t1091.cx;
                            gm_node cn1093; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1093 = *f; cn1093.next = ccx1092; ccx1092 = &cn1093; } }
                            void * t1094 = t1091.code;
                            gm_b0_1 t1095;
                            if (GM_PTR_TAGGED(t1094)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1094))(((uint64_t)0ULL));
                            } else {
                                t1095 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1094)(t1091.env, ccx1092, NULL, ((uint64_t)0ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1096 = gm_l65;
                            gm_closure t1097 = t1096;
                            gm_node *ccx1098 = t1097.cx;
                            gm_node cn1099; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1099 = *f; cn1099.next = ccx1098; ccx1098 = &cn1099; } }
                            void * t1100 = t1097.code;
                            gm_b0_1 t1101;
                            if (GM_PTR_TAGGED(t1100)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1100))(((uint64_t)0ULL));
                            } else {
                                t1101 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1100)(t1097.env, ccx1098, NULL, ((uint64_t)0ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1102 = gm_l65;
                            gm_closure t1103 = t1102;
                            gm_node *ccx1104 = t1103.cx;
                            gm_node cn1105; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1105 = *f; cn1105.next = ccx1104; ccx1104 = &cn1105; } }
                            void * t1106 = t1103.code;
                            gm_b0_1 t1107;
                            if (GM_PTR_TAGGED(t1106)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1106))(((uint64_t)0ULL));
                            } else {
                                t1107 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1106)(t1103.env, ccx1104, NULL, ((uint64_t)0ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            goto gm_lb59;
                        }
gm_lb60:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 174, 5);
                    }
gm_lb59:;
                }
gm_lb58:;
                uint64_t t1108 = gm_l69;
                uint64_t t1109 = (uint64_t)((uint64_t)t1108 + (uint64_t)((uint64_t)1ULL));
                gm_l69 = t1109;
            }
        }
        goto gm_ls1110;
gm_ll793:;
        if (gm_unw.frame == &F.h && gm_unw.label == 10) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb56; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb58; }
        }
        goto gm_lad;
gm_ls1110:;
gm_lb56:;
    }
    {
        gm_closure t1111 = gm_l65;
        gm_closure t1112 = t1111;
        gm_node *ccx1113 = t1112.cx;
        gm_node cn1114; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1114 = *f; cn1114.next = ccx1113; ccx1113 = &cn1114; } }
        void * t1115 = t1112.code;
        gm_b0_1 t1116;
        if (GM_PTR_TAGGED(t1115)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1115))(((uint64_t)50ULL));
        } else {
            t1116 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1115)(t1112.env, ccx1113, NULL, ((uint64_t)50ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1117 = gm_l65;
        gm_closure t1118 = t1117;
        gm_node *ccx1119 = t1118.cx;
        gm_node cn1120; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1120 = *f; cn1120.next = ccx1119; ccx1119 = &cn1120; } }
        void * t1121 = t1118.code;
        gm_b0_1 t1122;
        if (GM_PTR_TAGGED(t1121)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1121))(((uint64_t)24ULL));
        } else {
            t1122 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1121)(t1118.env, ccx1119, NULL, ((uint64_t)24ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1123 = gm_l65;
        gm_closure t1124 = t1123;
        gm_node *ccx1125 = t1124.cx;
        gm_node cn1126; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1126 = *f; cn1126.next = ccx1125; ccx1125 = &cn1126; } }
        void * t1127 = t1124.code;
        gm_b0_1 t1128;
        if (GM_PTR_TAGGED(t1127)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1127))(((uint64_t)1ULL));
        } else {
            t1128 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1127)(t1124.env, ccx1125, NULL, ((uint64_t)1ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1129 = gm_l65;
        gm_closure t1130 = t1129;
        gm_node *ccx1131 = t1130.cx;
        gm_node cn1132; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1132 = *f; cn1132.next = ccx1131; ccx1131 = &cn1132; } }
        void * t1133 = t1130.code;
        gm_b0_1 t1134;
        if (GM_PTR_TAGGED(t1133)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1133))(((uint64_t)720896ULL));
        } else {
            t1134 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1133)(t1130.env, ccx1131, NULL, ((uint64_t)720896ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1135 = gm_l65;
        gm_closure t1136 = t1135;
        gm_node *ccx1137 = t1136.cx;
        gm_node cn1138; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1138 = *f; cn1138.next = ccx1137; ccx1137 = &cn1138; } }
        void * t1139 = t1136.code;
        gm_b0_1 t1140;
        if (GM_PTR_TAGGED(t1139)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1139))(((uint64_t)720896ULL));
        } else {
            t1140 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1139)(t1136.env, ccx1137, NULL, ((uint64_t)720896ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1141 = gm_l65;
        gm_closure t1142 = t1141;
        gm_node *ccx1143 = t1142.cx;
        gm_node cn1144; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1144 = *f; cn1144.next = ccx1143; ccx1143 = &cn1144; } }
        void * t1145 = t1142.code;
        gm_b0_1 t1146;
        if (GM_PTR_TAGGED(t1145)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1145))(((uint64_t)0ULL));
        } else {
            t1146 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1145)(t1142.env, ccx1143, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1147 = gm_l65;
        gm_closure t1148 = t1147;
        gm_node *ccx1149 = t1148.cx;
        gm_node cn1150; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1150 = *f; cn1150.next = ccx1149; ccx1149 = &cn1150; } }
        void * t1151 = t1148.code;
        gm_b0_1 t1152;
        if (GM_PTR_TAGGED(t1151)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1151))(((uint64_t)2ULL));
        } else {
            t1152 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1151)(t1148.env, ccx1149, NULL, ((uint64_t)2ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1153 = gm_l65;
        gm_closure t1154 = t1153;
        gm_node *ccx1155 = t1154.cx;
        gm_node cn1156; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1156 = *f; cn1156.next = ccx1155; ccx1155 = &cn1156; } }
        void * t1157 = t1154.code;
        gm_b0_1 t1158;
        if (GM_PTR_TAGGED(t1157)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1157))(((uint64_t)24ULL));
        } else {
            t1158 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1157)(t1154.env, ccx1155, NULL, ((uint64_t)24ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1159 = gm_l65;
        uint64_t t1160 = gm_l63;
        gm_closure t1161 = t1159;
        gm_node *ccx1162 = t1161.cx;
        gm_node cn1163; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1163 = *f; cn1163.next = ccx1162; ccx1162 = &cn1163; } }
        void * t1164 = t1161.code;
        gm_b0_1 t1165;
        if (GM_PTR_TAGGED(t1164)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1164))(t1160);
        } else {
            t1165 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1164)(t1161.env, ccx1162, NULL, t1160);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1166 = gm_l65;
        uint32_t t1167 = gm_l38;
        uint64_t t1168 = (uint64_t)t1167;
        gm_closure t1169 = t1166;
        gm_node *ccx1170 = t1169.cx;
        gm_node cn1171; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1171 = *f; cn1171.next = ccx1170; ccx1170 = &cn1171; } }
        void * t1172 = t1169.code;
        gm_b0_1 t1173;
        if (GM_PTR_TAGGED(t1172)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1172))(t1168);
        } else {
            t1173 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1172)(t1169.env, ccx1170, NULL, t1168);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1174 = gm_l65;
        uint64_t t1175 = gm_l63;
        uint64_t t1176 = GM_LD(uint64_t, (((uint8_t *)&F.l34) + 8));
        uint64_t t1177 = (uint64_t)t1176;
        uint64_t r1178; bool o1179 = __builtin_add_overflow(t1175, t1177, &r1178);
        if (o1179) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 208, 10);
        uint64_t t1180 = r1178;
        gm_closure t1181 = t1174;
        gm_node *ccx1182 = t1181.cx;
        gm_node cn1183; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1183 = *f; cn1183.next = ccx1182; ccx1182 = &cn1183; } }
        void * t1184 = t1181.code;
        gm_b0_1 t1185;
        if (GM_PTR_TAGGED(t1184)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1184))(t1180);
        } else {
            t1185 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1184)(t1181.env, ccx1182, NULL, t1180);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1186 = gm_l65;
        uint64_t t1187 = GM_LD(uint64_t, (((uint8_t *)&F.l35) + 8));
        uint64_t t1188 = (uint64_t)t1187;
        gm_closure t1189 = t1186;
        gm_node *ccx1190 = t1189.cx;
        gm_node cn1191; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1191 = *f; cn1191.next = ccx1190; ccx1190 = &cn1191; } }
        void * t1192 = t1189.code;
        gm_b0_1 t1193;
        if (GM_PTR_TAGGED(t1192)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1192))(t1188);
        } else {
            t1193 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1192)(t1189.env, ccx1190, NULL, t1188);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1194 = gm_l65;
        gm_closure t1195 = t1194;
        gm_node *ccx1196 = t1195.cx;
        gm_node cn1197; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1197 = *f; cn1197.next = ccx1196; ccx1196 = &cn1197; } }
        void * t1198 = t1195.code;
        gm_b0_1 t1199;
        if (GM_PTR_TAGGED(t1198)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1198))(((uint64_t)11ULL));
        } else {
            t1199 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1198)(t1195.env, ccx1196, NULL, ((uint64_t)11ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1200 = gm_l65;
        gm_closure t1201 = t1200;
        gm_node *ccx1202 = t1201.cx;
        gm_node cn1203; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1203 = *f; cn1203.next = ccx1202; ccx1202 = &cn1203; } }
        void * t1204 = t1201.code;
        gm_b0_1 t1205;
        if (GM_PTR_TAGGED(t1204)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1204))(((uint64_t)80ULL));
        } else {
            t1205 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1204)(t1201.env, ccx1202, NULL, ((uint64_t)80ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1206 = gm_l65;
        gm_closure t1207 = t1206;
        gm_node *ccx1208 = t1207.cx;
        gm_node cn1209; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1209 = *f; cn1209.next = ccx1208; ccx1208 = &cn1209; } }
        void * t1210 = t1207.code;
        gm_b0_1 t1211;
        if (GM_PTR_TAGGED(t1210)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1210))(((uint64_t)0ULL));
        } else {
            t1211 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1210)(t1207.env, ccx1208, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1212 = gm_l65;
        uint32_t t1213 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint64_t t1214 = (uint64_t)t1213;
        gm_closure t1215 = t1212;
        gm_node *ccx1216 = t1215.cx;
        gm_node cn1217; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1217 = *f; cn1217.next = ccx1216; ccx1216 = &cn1217; } }
        void * t1218 = t1215.code;
        gm_b0_1 t1219;
        if (GM_PTR_TAGGED(t1218)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1218))(t1214);
        } else {
            t1219 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1218)(t1215.env, ccx1216, NULL, t1214);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1220 = gm_l65;
        uint32_t t1221 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint64_t t1222 = (uint64_t)t1221;
        gm_closure t1223 = t1220;
        gm_node *ccx1224 = t1223.cx;
        gm_node cn1225; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1225 = *f; cn1225.next = ccx1224; ccx1224 = &cn1225; } }
        void * t1226 = t1223.code;
        gm_b0_1 t1227;
        if (GM_PTR_TAGGED(t1226)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1226))(t1222);
        } else {
            t1227 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1226)(t1223.env, ccx1224, NULL, t1222);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1228 = gm_l65;
        uint32_t t1229 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)1ULL) * 4));
        uint32_t t1230 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint32_t x1233 = t1229;
        uint32_t r1231 = (uint32_t)(x1233 - t1230); bool o1232 = r1231 > x1233;
        if (o1232) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 216, 14);
        uint32_t t1234 = r1231;
        uint64_t t1235 = (uint64_t)t1234;
        gm_closure t1236 = t1228;
        gm_node *ccx1237 = t1236.cx;
        gm_node cn1238; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1238 = *f; cn1238.next = ccx1237; ccx1237 = &cn1238; } }
        void * t1239 = t1236.code;
        gm_b0_1 t1240;
        if (GM_PTR_TAGGED(t1239)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1239))(t1235);
        } else {
            t1240 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1239)(t1236.env, ccx1237, NULL, t1235);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1241 = gm_l65;
        uint32_t t1242 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)1ULL) * 4));
        uint64_t t1243 = (uint64_t)t1242;
        gm_closure t1244 = t1241;
        gm_node *ccx1245 = t1244.cx;
        gm_node cn1246; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1246 = *f; cn1246.next = ccx1245; ccx1245 = &cn1246; } }
        void * t1247 = t1244.code;
        gm_b0_1 t1248;
        if (GM_PTR_TAGGED(t1247)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1247))(t1243);
        } else {
            t1248 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1247)(t1244.env, ccx1245, NULL, t1243);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1249 = gm_l65;
        uint32_t t1250 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)2ULL) * 4));
        uint32_t t1251 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)1ULL) * 4));
        uint32_t x1254 = t1250;
        uint32_t r1252 = (uint32_t)(x1254 - t1251); bool o1253 = r1252 > x1254;
        if (o1253) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 218, 14);
        uint32_t t1255 = r1252;
        uint64_t t1256 = (uint64_t)t1255;
        gm_closure t1257 = t1249;
        gm_node *ccx1258 = t1257.cx;
        gm_node cn1259; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1259 = *f; cn1259.next = ccx1258; ccx1258 = &cn1259; } }
        void * t1260 = t1257.code;
        gm_b0_1 t1261;
        if (GM_PTR_TAGGED(t1260)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1260))(t1256);
        } else {
            t1261 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1260)(t1257.env, ccx1258, NULL, t1256);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1262 = (void *)((uint8_t *)&F.l64);
        gm_b0_1 t1263 = gm_f_pad_bqroem3((void *)NULL, cx, NULL, t1262, ((uint64_t)48ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t1264 = (void *)((uint8_t *)&F.l64);
        gm_b0_1 t1265 = gm_f_pad_to_jsqssjv((void *)NULL, cx, NULL, t1264, ((uint64_t)16ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t1266 = GM_LD(uint64_t, (((uint8_t *)&F.l64) + 8));
        uint64_t t1267 = (uint64_t)t1266;
        uint64_t t1268 = gm_l19;
        uint8_t t1269 = ((t1267 == t1268));
        gm_f_insist_vokri9m(t1269);
        gm_l73 = ((uint64_t)0ULL);
        uint64_t t1270 = gm_l2;
        gm_l72 = t1270;
        {
            for (;;) {
                uint64_t t1272 = gm_l73;
                uint64_t t1273 = gm_l72;
                uint8_t t1274 = (t1272 < t1273);
                if (!t1274) {
                    goto gm_lb61;
                }
                {
                    {
                        {
                            uint64_t t1275 = gm_l73;
                            gm_l74 = t1275;
                            uint64_t t1276 = gm_l74;
                            uint8_t t1277 = gm_f_is_zero_o0op2en(t1276);
                            if (gm_unw.kind) {
                                goto gm_ll1271;
                            }
                            if (t1277) {
                                goto gm_lb63;
                            }
                            {
                                for (;;) {
                                    uint64_t t1279 = GM_LD(uint64_t, (((uint8_t *)&F.l64) + 8));
                                    uint64_t t1280 = (uint64_t)t1279;
                                    void * t1281 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                    uint64_t t1282 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint64_t t1283 = gm_l74;
                                    if ((uintptr_t)t1283 >= (uintptr_t)(t1282)) gm_trap_index((uintptr_t)t1283, t1282, gm_src7svim2n95chf, 224, 30);
                                    uint64_t t1284 = GM_LD(uint64_t, (((uint8_t *)t1281) + (uintptr_t)t1283 * 8));
                                    uint8_t t1285 = (t1280 < t1284);
                                    if (!t1285) {
                                        goto gm_lb66;
                                    }
                                    {
                                        void * t1286 = (void *)((uint8_t *)&F.l64);
                                        gm_b0_1 t1287 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t1286, ((uint8_t)0ULL));
                                        if (gm_unw.kind) {
                                            goto gm_ll1278;
                                        }
                                    }
gm_lb68:;
                                }
                            }
                            goto gm_ls1288;
gm_ll1278:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 12) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb66; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb68; }
                            }
                            goto gm_ll1271;
gm_ls1288:;
gm_lb66:;
                            void * t1289 = (void *)((uint8_t *)&F.l64);
                            void * t1290 = gm_l0;
                            void * t1291 = GM_LD(void *, (((uint8_t *)t1290) + 8));
                            uint64_t t1292 = GM_LD(uint64_t, ((((uint8_t *)t1290) + 8) + 8));
                            uint64_t t1293 = gm_l74;
                            if ((uintptr_t)t1293 >= (uintptr_t)(t1292)) gm_trap_index((uintptr_t)t1293, t1292, gm_src7svim2n95chf, 225, 20);
                            gm_b16_8 t1294 = GM_LD(gm_b16_8, ((((uint8_t *)t1291) + (uintptr_t)t1293 * 112) + 16));
                            gm_b16_8 t1295 = GM_LD(gm_b16_8, ((uint8_t *)&t1294));
                            gm_b0_1 t1296 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t1289, t1295);
                            if (gm_unw.kind) {
                                goto gm_ll1271;
                            }
                            goto gm_lb64;
                        }
gm_lb65:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 222, 5);
                    }
gm_lb64:;
                }
gm_lb63:;
                uint64_t t1297 = gm_l73;
                uint64_t t1298 = (uint64_t)((uint64_t)t1297 + (uint64_t)((uint64_t)1ULL));
                gm_l73 = t1298;
            }
        }
        goto gm_ls1299;
gm_ll1271:;
        if (gm_unw.frame == &F.h && gm_unw.label == 11) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb61; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb63; }
        }
        goto gm_lad;
gm_ls1299:;
gm_lb61:;
        void * t1300 = (void *)((uint8_t *)&F.l64);
        gm_b0_1 t1301 = gm_f_pad_to_jsqssjv((void *)NULL, cx, NULL, t1300, ((uint64_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1302 = (void *)((uint8_t *)&F.l64);
        gm_b16_8 t1303 = GM_LD(gm_b16_8, ((uint8_t *)&F.l48));
        gm_b16_8 t1304 = GM_LD(gm_b16_8, ((uint8_t *)&t1303));
        gm_b0_1 t1305 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t1302, t1304);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1306 = (void *)((uint8_t *)&F.l64);
        gm_b16_8 t1307 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
        gm_b16_8 t1308 = GM_LD(gm_b16_8, ((uint8_t *)&t1307));
        gm_b0_1 t1309 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t1306, t1308);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1310 = (void *)((uint8_t *)&F.l64);
        gm_b16_8 t1311 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
        gm_b16_8 t1312 = GM_LD(gm_b16_8, ((uint8_t *)&t1311));
        gm_b0_1 t1313 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t1310, t1312);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l64), 40);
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
__attribute__((aligned(4))) void gm_f_write_macho_v0i0k5a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_write_macho_v0i0k5a F;
    void * gm_l0; /* o */
    uint8_t gm_l1; /* arm */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* used */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* k */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tb31k5l794t7p gm_l9; /* p */
    gm_b16_8 gm_l10; /* numbers */
    uint32_t gm_l11; /* nsects */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    gm_b16_8 gm_l15; /* addrs */
    gm_b16_8 gm_l16; /* offs */
    uint64_t gm_l17; /* cmds */
    uint64_t gm_l18; /* at */
    uint64_t gm_l19; /* start */
    gm_tqs5p4n2tq19v gm_l20; /* <tmp> */
    gm_t5liq177ejcou gm_l21; /* <tmp> */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint8_t gm_l24; /* zero */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* k */
    void * gm_l28; /* s */
    uint64_t gm_l29; /* memory */
    uint64_t gm_l30; /* bytes */
    uint64_t gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* k */
    gm_b16_8 gm_l37; /* index */
    uint32_t gm_l38; /* count */
    gm_tnvjvq9sj1ue3 gm_l39; /* ends */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* group */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* s */
    gm_tb31k5l794t7p gm_l47; /* p */
    gm_b16_8 gm_l49; /* rel_at */
    uint64_t gm_l51; /* rel_start */
    uint64_t gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint64_t gm_l56; /* j */
    gm_closure gm_l58; /* put_reloc */
    gm_closure gm_l59; /* fill */
    uint32_t gm_l60; /* kind */
    uint8_t gm_l61; /* pc */
    uint32_t gm_l62; /* size */
    uint64_t gm_l63; /* sym_at */
    gm_closure gm_l65; /* word */
    gm_closure gm_l66; /* long */
    gm_closure gm_l67; /* name */
    uint64_t gm_l68; /* <tmp> */
    uint64_t gm_l69; /* <tmp> */
    uint64_t gm_l70; /* k */
    void * gm_l71; /* s */
    uint64_t gm_l72; /* <tmp> */
    uint64_t gm_l73; /* <tmp> */
    uint64_t gm_l74; /* k */
    GM_STACK_CHECK(&F, 10077u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l75;
    gm_thleed0bd45mn gm_l76;
    uint64_t gm_l77;
    uint64_t gm_l78;
    uint8_t gm_l79;
    uint8_t gm_l80;
    gm_tqs5p4n2tq19v gm_l81;
    uint8_t gm_l82;
    uint8_t gm_l83;
    uint8_t gm_l84;
    uint64_t gm_l85;
    gm_tm0qiisklbpmb gm_l86;
    uint8_t gm_l87;
    uint64_t gm_l88;
    uint64_t gm_l89;
    uint64_t gm_l90;
    uint32_t gm_l91;
    {
        void * t85 = gm_l0;
        gm_t9qkh0rsooc8d t86 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t85));
        uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&t86) + 0));
        uint8_t t88 = (uint8_t)((t87 == ((uint8_t)1ULL)));
        gm_t9qkh0rsooc8d t89;
        GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)1ULL));
        gm_l1 = t88;
        void * t90 = gm_l0;
        uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)t90) + 8) + 8));
        gm_l2 = t91;
        uint64_t t92 = gm_l2;
        gm_b16_8 t93 = gm_f_make_fill_6j075c3_sso7d0d((void *)NULL, cx, NULL, t92, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kraveji4d7i)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t93;
        gm_l5 = ((uint64_t)0ULL);
        uint64_t t94 = gm_l2;
        gm_l4 = t94;
        {
            {
                uint64_t t96 = gm_l5;
                uint64_t t97 = gm_l4;
                uint8_t t98 = (t96 < t97);
                if (!t98) {
                    goto gm_lb69;
                }
                uint64_t t99 = (uint64_t)((uint64_t)t97 - (uint64_t)((uint64_t)1ULL));
                uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t101 = (t99 < t100);
                if (!t101) {
                    goto gm_lb69;
                }
                for (;;) {
                    uint64_t t102 = gm_l5;
                    uint64_t t103 = gm_l4;
                    uint8_t t104 = (t102 < t103);
                    if (!t104) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                uint64_t t105 = gm_l5;
                                gm_l6 = t105;
                                void * t106 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t108 = gm_l6;
                                void * t109 = gm_l0;
                                void * t110 = GM_LD(void *, (((uint8_t *)t109) + 8));
                                uint64_t t111 = GM_LD(uint64_t, ((((uint8_t *)t109) + 8) + 8));
                                uint64_t t112 = gm_l6;
                                if ((uintptr_t)t112 >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)t112, t111, gm_src7svim2n95chf, 43, 31);
                                uint64_t t113 = GM_LD(uint64_t, ((((uint8_t *)t110) + (uintptr_t)t112 * 112) + 56));
                                void * t114 = gm_l0;
                                void * t115 = GM_LD(void *, (((uint8_t *)t114) + 8));
                                uint64_t t116 = GM_LD(uint64_t, ((((uint8_t *)t114) + 8) + 8));
                                uint64_t t117 = gm_l6;
                                if ((uintptr_t)t117 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t117, t116, gm_src7svim2n95chf, 43, 54);
                                uint64_t t118 = GM_LD(uint64_t, (((((uint8_t *)t115) + (uintptr_t)t117 * 112) + 16) + 8));
                                uint64_t t119 = (uint64_t)t118;
                                uint64_t t120 = (t113 > t119 ? t113 : t119);
                                uint8_t t121 = (t120 > ((uint64_t)0ULL));
                                GM_ST(uint8_t, (((uint8_t *)t106) + (uintptr_t)t108 * 1), t121);
                                goto gm_lb71;
                            }
gm_lb72:;
                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 43, 5);
                        }
gm_lb71:;
                    }
gm_lb70:;
                    uint64_t t122 = gm_l5;
                    uint64_t t123 = (uint64_t)((uint64_t)t122 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t123;
                }
            }
gm_lb69:;
            for (;;) {
                uint64_t t124 = gm_l5;
                uint64_t t125 = gm_l4;
                uint8_t t126 = (t124 < t125);
                if (!t126) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t127 = gm_l5;
                            gm_l6 = t127;
                            void * t128 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t130 = gm_l6;
                            if ((uintptr_t)t130 >= (uintptr_t)(t129)) gm_trap_index((uintptr_t)t130, t129, gm_src7svim2n95chf, 43, 21);
                            void * t131 = gm_l0;
                            void * t132 = GM_LD(void *, (((uint8_t *)t131) + 8));
                            uint64_t t133 = GM_LD(uint64_t, ((((uint8_t *)t131) + 8) + 8));
                            uint64_t t134 = gm_l6;
                            if ((uintptr_t)t134 >= (uintptr_t)(t133)) gm_trap_index((uintptr_t)t134, t133, gm_src7svim2n95chf, 43, 31);
                            uint64_t t135 = GM_LD(uint64_t, ((((uint8_t *)t132) + (uintptr_t)t134 * 112) + 56));
                            void * t136 = gm_l0;
                            void * t137 = GM_LD(void *, (((uint8_t *)t136) + 8));
                            uint64_t t138 = GM_LD(uint64_t, ((((uint8_t *)t136) + 8) + 8));
                            uint64_t t139 = gm_l6;
                            if ((uintptr_t)t139 >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)t139, t138, gm_src7svim2n95chf, 43, 54);
                            uint64_t t140 = GM_LD(uint64_t, (((((uint8_t *)t137) + (uintptr_t)t139 * 112) + 16) + 8));
                            uint64_t t141 = (uint64_t)t140;
                            uint64_t t142 = (t135 > t141 ? t135 : t141);
                            uint8_t t143 = (t142 > ((uint64_t)0ULL));
                            GM_ST(uint8_t, (((uint8_t *)t128) + (uintptr_t)t130 * 1), t143);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 43, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t144 = gm_l5;
                uint64_t t145 = (uint64_t)((uint64_t)t144 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t145;
            }
        }
gm_lb1:;
    }
    {
        void * t146 = gm_l0;
        gm_b16_8 t147 = GM_LD(gm_b16_8, (((uint8_t *)t146) + 64));
        gm_l7 = t147;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t149 = gm_l8;
                uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t151 = (t149 < t150);
                if (!t151) {
                    goto gm_lb6;
                }
                {
                    void * t152 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t154 = gm_l8;
                    {
                        {
                            gm_tb31k5l794t7p t155 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t152) + (uintptr_t)t154 * 16));
                            gm_l9 = t155;
                            uint32_t t156 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                            uint8_t t157 = (!(t156 == ((uint32_t)4294967295ULL)));
                            if (t157) {
                                void * t158 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint32_t t160 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_src7svim2n95chf, 44, 52);
                                GM_ST(uint8_t, (((uint8_t *)t158) + (uintptr_t)t160 * 1), ((uint8_t)1));
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 44, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t161 = gm_l8;
                uint64_t t162 = (uint64_t)((uint64_t)t161 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t162;
            }
        }
gm_lb6:;
        uint64_t t163 = gm_l2;
        gm_b16_8 t164 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t163, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ka4u36tp38m)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t164;
        gm_l11 = ((uint32_t)0ULL);
        gm_l13 = ((uint64_t)0ULL);
        uint64_t t165 = gm_l2;
        gm_l12 = t165;
        {
            {
                uint64_t t167 = gm_l13;
                uint64_t t168 = gm_l12;
                uint8_t t169 = (t167 < t168);
                if (!t169) {
                    goto gm_lb74;
                }
                uint64_t t170 = (uint64_t)((uint64_t)t168 - (uint64_t)((uint64_t)1ULL));
                uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t172 = (t170 < t171);
                if (!t172) {
                    goto gm_lb74;
                }
                for (;;) {
                    uint64_t t173 = gm_l13;
                    uint64_t t174 = gm_l12;
                    uint8_t t175 = (t173 < t174);
                    if (!t175) {
                        goto gm_lb11;
                    }
                    {
                        {
                            {
                                uint64_t t176 = gm_l13;
                                gm_l14 = t176;
                                void * t177 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t179 = gm_l14;
                                uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)t177) + (uintptr_t)t179 * 1));
                                uint8_t t181 = (uint8_t)!t180;
                                if (t181) {
                                    goto gm_lb75;
                                }
                                uint32_t t182 = gm_l11;
                                uint32_t r183; bool o184 = __builtin_add_overflow(t182, ((uint32_t)1ULL), &r183);
                                if (o184) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 49, 9);
                                uint32_t t185 = r183;
                                gm_l11 = t185;
                                void * t186 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t188 = gm_l14;
                                if ((uintptr_t)t188 >= (uintptr_t)(t187)) gm_trap_index((uintptr_t)t188, t187, gm_src7svim2n95chf, 50, 9);
                                uint32_t t189 = gm_l11;
                                GM_ST(uint32_t, (((uint8_t *)t186) + (uintptr_t)t188 * 4), t189);
                                goto gm_lb76;
                            }
gm_lb77:;
                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 47, 5);
                        }
gm_lb76:;
                    }
gm_lb75:;
                    uint64_t t190 = gm_l13;
                    uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                    gm_l13 = t191;
                }
            }
gm_lb74:;
            for (;;) {
                uint64_t t192 = gm_l13;
                uint64_t t193 = gm_l12;
                uint8_t t194 = (t192 < t193);
                if (!t194) {
                    goto gm_lb11;
                }
                {
                    {
                        {
                            uint64_t t195 = gm_l13;
                            gm_l14 = t195;
                            void * t196 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t198 = gm_l14;
                            if ((uintptr_t)t198 >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)t198, t197, gm_src7svim2n95chf, 48, 16);
                            uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)t196) + (uintptr_t)t198 * 1));
                            uint8_t t200 = (uint8_t)!t199;
                            if (t200) {
                                goto gm_lb13;
                            }
                            uint32_t t201 = gm_l11;
                            uint32_t r202; bool o203 = __builtin_add_overflow(t201, ((uint32_t)1ULL), &r202);
                            if (o203) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 49, 9);
                            uint32_t t204 = r202;
                            gm_l11 = t204;
                            void * t205 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t207 = gm_l14;
                            if ((uintptr_t)t207 >= (uintptr_t)(t206)) gm_trap_index((uintptr_t)t207, t206, gm_src7svim2n95chf, 50, 9);
                            uint32_t t208 = gm_l11;
                            GM_ST(uint32_t, (((uint8_t *)t205) + (uintptr_t)t207 * 4), t208);
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 47, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t209 = gm_l13;
                uint64_t t210 = (uint64_t)((uint64_t)t209 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t210;
            }
        }
gm_lb11:;
    }
    {
        uint64_t t211 = gm_l2;
        gm_b16_8 t212 = gm_f_make_fill_e6rv4na_sso7d0d((void *)NULL, cx, NULL, t211, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k9ejei69efl)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t212;
        uint64_t t213 = gm_l2;
        gm_b16_8 t214 = gm_f_make_fill_e6rv4na_sso7d0d((void *)NULL, cx, NULL, t213, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k4gec7eqdhb)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t214;
        uint32_t t215 = gm_l11;
        uint64_t t216 = (uint64_t)t215;
        uint64_t r217; bool o218 = __builtin_mul_overflow(((uint64_t)80ULL), t216, &r217);
        if (o218) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 54, 18);
        uint64_t t219 = r217;
        uint64_t r220; bool o221 = __builtin_add_overflow(((uint64_t)72ULL), t219, &r220);
        if (o221) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t222 = r220;
        uint64_t r223; bool o224 = __builtin_add_overflow(t222, ((uint64_t)24ULL), &r223);
        if (o224) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t225 = r223;
        uint64_t r226; bool o227 = __builtin_add_overflow(t225, ((uint64_t)24ULL), &r226);
        if (o227) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t228 = r226;
        uint64_t r229; bool o230 = __builtin_add_overflow(t228, ((uint64_t)80ULL), &r229);
        if (o230) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 54, 13);
        uint64_t t231 = r229;
        gm_l17 = t231;
        gm_l18 = ((uint64_t)0ULL);
        uint64_t t232 = gm_l17;
        uint64_t r233; bool o234 = __builtin_add_overflow(((uint64_t)32ULL), t232, &r233);
        if (o234) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 56, 15);
        uint64_t t235 = r233;
        uint64_t r236; bool o237 = __builtin_add_overflow(t235, ((uint64_t)15ULL), &r236);
        if (o237) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 56, 15);
        uint64_t t238 = r236;
        if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_src7svim2n95chf, 56, 14);
        uint64_t t239 = (uint64_t)(t238 / ((uint64_t)16ULL));
        uint64_t r240; bool o241 = __builtin_mul_overflow(t239, ((uint64_t)16ULL), &r240);
        if (o241) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 56, 14);
        uint64_t t242 = r240;
        gm_l19 = t242;
        gm_tqs5p4n2tq19v t243;
        GM_ST(uint8_t, ((uint8_t *)&t243 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t243 + 1), ((uint8_t)1));
        gm_l20 = t243;
        uint8_t t244 = GM_LD(uint8_t, ((uint8_t *)&gm_l20));
        uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 1));
        gm_t5liq177ejcou t246;
        GM_ST(uint8_t, ((uint8_t *)&t246 + 0), t244);
        GM_ST(uint8_t, ((uint8_t *)&t246 + 1), t245);
        gm_l21 = t246;
        void * t247 = (void *)((uint8_t *)&gm_l21);
        uint64_t t248 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t249;
        GM_ST(void *, (uint8_t *)&t249, (void *)(((uint8_t *)t247 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t249 + 8, (uintptr_t)(t248));
        gm_l22 = t249;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t251 = gm_l23;
                uint64_t t252 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                uint8_t t253 = (t251 < t252);
                if (!t253) {
                    goto gm_lb16;
                }
                {
                    void * t254 = GM_LD(void *, ((uint8_t *)&gm_l22));
                    uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint64_t t256 = gm_l23;
                    {
                        {
                            uint8_t t257 = GM_LD(uint8_t, (((uint8_t *)t254) + (uintptr_t)t256 * 1));
                            gm_l24 = t257;
                            gm_l26 = ((uint64_t)0ULL);
                            uint64_t t258 = gm_l2;
                            gm_l25 = t258;
                            {
                                for (;;) {
                                    uint64_t t260 = gm_l26;
                                    uint64_t t261 = gm_l25;
                                    uint8_t t262 = (t260 < t261);
                                    if (!t262) {
                                        goto gm_lb21;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t263 = gm_l26;
                                                gm_l27 = t263;
                                                uint64_t t264 = gm_l27;
                                                uint8_t t265 = gm_f_is_zero_o0op2en(t264);
                                                if (gm_unw.kind) {
                                                    goto gm_ll259;
                                                }
                                                uint8_t t266 = gm_l24;
                                                uint8_t t267 = (!(t265 == t266));
                                                if (t267) {
                                                    goto gm_lb23;
                                                }
                                                void * t268 = gm_l0;
                                                void * t269 = GM_LD(void *, (((uint8_t *)t268) + 8));
                                                uint64_t t270 = GM_LD(uint64_t, ((((uint8_t *)t268) + 8) + 8));
                                                uint64_t t271 = gm_l27;
                                                if ((uintptr_t)t271 >= (uintptr_t)(t270)) gm_trap_index((uintptr_t)t271, t270, gm_src7svim2n95chf, 61, 19);
                                                void * t272 = (void *)(((uint8_t *)t269) + (uintptr_t)t271 * 112);
                                                gm_l28 = t272;
                                                uint64_t t273 = gm_l18;
                                                void * t274 = gm_l28;
                                                uint64_t t275 = GM_LD(uint64_t, (((uint8_t *)t274) + 64));
                                                uint64_t r276; bool o277 = __builtin_add_overflow(t273, t275, &r276);
                                                if (o277) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 62, 19);
                                                uint64_t t278 = r276;
                                                uint64_t x281 = t278;
                                                uint64_t r279 = (uint64_t)(x281 - ((uint64_t)1ULL)); bool o280 = r279 > x281;
                                                if (o280) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 62, 19);
                                                uint64_t t282 = r279;
                                                void * t283 = gm_l28;
                                                uint64_t t284 = GM_LD(uint64_t, (((uint8_t *)t283) + 64));
                                                if (t284 == 0) gm_trap("division by zero", gm_src7svim2n95chf, 62, 18);
                                                uint64_t t285 = (uint64_t)(t282 / t284);
                                                void * t286 = gm_l28;
                                                uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)t286) + 64));
                                                uint64_t r288; bool o289 = __builtin_mul_overflow(t285, t287, &r288);
                                                if (o289) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 62, 18);
                                                uint64_t t290 = r288;
                                                gm_l18 = t290;
                                                void * t291 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                uint64_t t292 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                uint64_t t293 = gm_l27;
                                                if ((uintptr_t)t293 >= (uintptr_t)(t292)) gm_trap_index((uintptr_t)t293, t292, gm_src7svim2n95chf, 63, 13);
                                                uint64_t t294 = gm_l18;
                                                GM_ST(uint64_t, (((uint8_t *)t291) + (uintptr_t)t293 * 8), t294);
                                                void * t295 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                uint64_t t297 = gm_l27;
                                                if ((uintptr_t)t297 >= (uintptr_t)(t296)) gm_trap_index((uintptr_t)t297, t296, gm_src7svim2n95chf, 64, 13);
                                                uint8_t t298 = gm_l24;
                                                if (t298) {
                                                    gm_l75 = ((uint64_t)0ULL);
                                                } else {
                                                    uint64_t t299 = gm_l19;
                                                    uint64_t t300 = gm_l18;
                                                    uint64_t r301; bool o302 = __builtin_add_overflow(t299, t300, &r301);
                                                    if (o302) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 64, 41);
                                                    uint64_t t303 = r301;
                                                    gm_l75 = t303;
                                                }
                                                uint64_t t304 = gm_l75;
                                                GM_ST(uint64_t, (((uint8_t *)t295) + (uintptr_t)t297 * 8), t304);
                                                uint64_t t305 = gm_l18;
                                                void * t306 = gm_l28;
                                                uint64_t t307 = GM_LD(uint64_t, (((uint8_t *)t306) + 56));
                                                void * t308 = gm_l28;
                                                uint64_t t309 = GM_LD(uint64_t, ((((uint8_t *)t308) + 16) + 8));
                                                uint64_t t310 = (uint64_t)t309;
                                                uint64_t t311 = (t307 > t310 ? t307 : t310);
                                                uint64_t r312; bool o313 = __builtin_add_overflow(t305, t311, &r312);
                                                if (o313) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 65, 13);
                                                uint64_t t314 = r312;
                                                gm_l18 = t314;
                                                goto gm_lb24;
                                            }
gm_lb25:;
                                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 59, 9);
                                        }
gm_lb24:;
                                    }
gm_lb23:;
                                    uint64_t t315 = gm_l26;
                                    uint64_t t316 = (uint64_t)((uint64_t)t315 + (uint64_t)((uint64_t)1ULL));
                                    gm_l26 = t316;
                                }
                            }
                            goto gm_ls317;
gm_ll259:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb21; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                            }
                            goto gm_ll250;
gm_ls317:;
gm_lb21:;
                            goto gm_lb19;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 58, 5);
                    }
gm_lb19:;
                }
gm_lb18:;
                uint64_t t318 = gm_l23;
                uint64_t t319 = (uint64_t)((uint64_t)t318 + (uint64_t)((uint64_t)1ULL));
                gm_l23 = t319;
            }
        }
        goto gm_ls320;
gm_ll250:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        }
        goto gm_lad;
gm_ls320:;
gm_lb16:;
    }
    {
        uint64_t t321 = gm_l18;
        gm_l29 = t321;
        gm_l30 = ((uint64_t)0ULL);
        gm_l32 = ((uint64_t)0ULL);
        uint64_t t322 = gm_l2;
        gm_l31 = t322;
        {
            for (;;) {
                uint64_t t324 = gm_l32;
                uint64_t t325 = gm_l31;
                uint8_t t326 = (t324 < t325);
                if (!t326) {
                    goto gm_lb26;
                }
                {
                    {
                        {
                            uint64_t t327 = gm_l32;
                            gm_l33 = t327;
                            uint64_t t328 = gm_l33;
                            uint8_t t329 = gm_f_is_zero_o0op2en(t328);
                            if (gm_unw.kind) {
                                goto gm_ll323;
                            }
                            uint8_t t330 = (uint8_t)!t329;
                            if (t330) {
                                uint64_t t331 = gm_l30;
                                void * t332 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t333 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t334 = gm_l33;
                                if ((uintptr_t)t334 >= (uintptr_t)(t333)) gm_trap_index((uintptr_t)t334, t333, gm_src7svim2n95chf, 70, 59);
                                uint64_t t335 = GM_LD(uint64_t, (((uint8_t *)t332) + (uintptr_t)t334 * 8));
                                void * t336 = gm_l0;
                                void * t337 = GM_LD(void *, (((uint8_t *)t336) + 8));
                                uint64_t t338 = GM_LD(uint64_t, ((((uint8_t *)t336) + 8) + 8));
                                uint64_t t339 = gm_l33;
                                if ((uintptr_t)t339 >= (uintptr_t)(t338)) gm_trap_index((uintptr_t)t339, t338, gm_src7svim2n95chf, 70, 74);
                                uint64_t t340 = GM_LD(uint64_t, (((((uint8_t *)t337) + (uintptr_t)t339 * 112) + 16) + 8));
                                uint64_t t341 = (uint64_t)t340;
                                uint64_t r342; bool o343 = __builtin_add_overflow(t335, t341, &r342);
                                if (o343) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 70, 59);
                                uint64_t t344 = r342;
                                uint64_t t345 = (t331 > t344 ? t331 : t344);
                                gm_l30 = t345;
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 70, 5);
                    }
gm_lb29:;
                }
gm_lb28:;
                uint64_t t346 = gm_l32;
                uint64_t t347 = (uint64_t)((uint64_t)t346 + (uint64_t)((uint64_t)1ULL));
                gm_l32 = t347;
            }
        }
        goto gm_ls348;
gm_ll323:;
        if (gm_unw.frame == &F.h && gm_unw.label == 5) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb26; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb28; }
        }
        goto gm_lad;
gm_ls348:;
gm_lb26:;
        gm_trqfvmjtt4sij t349;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t349, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l34 = t349;
        gm_trqfvmjtt4sij t350;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t350, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l35 = t350;
        void * t351 = (void *)((uint8_t *)&F.l35);
        gm_b0_1 t352 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t351, ((uint8_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti1pf1a08scv7 t353;
        gm_f_hash_map_cuh4fs9_sso7d0d((void *)&t353, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l36 = t353;
        void * t354 = gm_l0;
        uint64_t t355 = GM_LD(uint64_t, ((((uint8_t *)t354) + 48) + 8));
        gm_b16_8 t356 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t355, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k9t763nmkvm)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l37 = t356;
        gm_l38 = ((uint32_t)0ULL);
        gm_tnvjvq9sj1ue3 t357;
        for (size_t i358 = 0; i358 < 3; i358++) GM_ST(uint32_t, (uint8_t *)&t357 + i358 * 4, ((uint32_t)0ULL));
        gm_l39 = t357;
        gm_l41 = ((uint64_t)0ULL);
        gm_l40 = ((uint64_t)3ULL);
        {
            for (;;) {
                uint64_t t360 = gm_l41;
                uint64_t t361 = gm_l40;
                uint8_t t362 = (t360 < t361);
                if (!t362) {
                    goto gm_lb31;
                }
                {
                    {
                        {
                            uint64_t t363 = gm_l41;
                            gm_l42 = t363;
                            void * t364 = gm_l0;
                            gm_b16_8 t365 = GM_LD(gm_b16_8, (((uint8_t *)t364) + 48));
                            gm_l43 = t365;
                            gm_l44 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t367 = gm_l44;
                                    uint64_t t368 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                    uint8_t t369 = (t367 < t368);
                                    if (!t369) {
                                        goto gm_lb36;
                                    }
                                    {
                                        {
                                            uint64_t t370 = gm_l44;
                                            void * t371 = GM_LD(void *, ((uint8_t *)&gm_l43));
                                            uint64_t t372 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                            uint64_t t373 = gm_l44;
                                            gm_t72botj6mlufl t374 = GM_LD(gm_t72botj6mlufl, (((uint8_t *)t371) + (uintptr_t)t373 * 56));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l76 + 0), t370);
                                            GM_ST(gm_t72botj6mlufl, ((uint8_t *)&gm_l76 + 8), t374);
                                        }
                                        {
                                            {
                                                uint64_t t375 = GM_LD(uint64_t, ((uint8_t *)&gm_l76));
                                                gm_l45 = t375;
                                                memmove(((uint8_t *)&F.l46), (((uint8_t *)&gm_l76) + 8), 56);
                                                void * t376 = gm_l0;
                                                void * t377 = GM_LD(void *, (((uint8_t *)t376) + 64));
                                                uint64_t t378 = GM_LD(uint64_t, ((((uint8_t *)t376) + 64) + 8));
                                                uint64_t t379 = gm_l45;
                                                if ((uintptr_t)t379 >= (uintptr_t)(t378)) gm_trap_index((uintptr_t)t379, t378, gm_src7svim2n95chf, 82, 18);
                                                gm_tb31k5l794t7p t380 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t377) + (uintptr_t)t379 * 16));
                                                gm_l47 = t380;
                                                uint32_t t381 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                uint8_t t382 = ((t381 == ((uint32_t)4294967295ULL)));
                                                if (t382) {
                                                    gm_l77 = ((uint64_t)2ULL);
                                                } else {
                                                    uint8_t t383 = GM_LD(uint8_t, (((uint8_t *)&F.l46) + 24));
                                                    if (t383) {
                                                        gm_l78 = ((uint64_t)1ULL);
                                                    } else {
                                                        gm_l78 = ((uint64_t)0ULL);
                                                    }
                                                    uint64_t t384 = gm_l78;
                                                    gm_l77 = t384;
                                                }
                                                uint64_t t385 = gm_l77;
                                                uint64_t t386 = gm_l42;
                                                uint8_t t387 = (!(t385 == t386));
                                                if (t387) {
                                                    goto gm_lb38;
                                                }
                                                void * t388 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t389 = GM_LD(uint64_t, (((uint8_t *)&F.l35) + 8));
                                                uint64_t t390 = (uint64_t)t389;
                                                gm_b0_1 t391 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t388, t390, ((uint64_t)4ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll366;
                                                }
                                                {
                                                    {
                                                        uint64_t t392 = gm_l42;
                                                        uint8_t t393 = ((t392 == ((uint64_t)0ULL)));
                                                        if (!t393) {
                                                            goto gm_lb42;
                                                        }
                                                        uint32_t t394 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                        uint8_t t395 = (!(t394 == ((uint32_t)0ULL)));
                                                        if (t395) {
                                                            gm_l79 = ((uint8_t)1);
                                                        } else {
                                                            uint64_t t396 = GM_LD(uint64_t, (((uint8_t *)&F.l46) + 8));
                                                            uint8_t t397 = ((t396 == ((uint64_t)0ULL)));
                                                            gm_l79 = t397;
                                                        }
                                                        uint8_t t398 = gm_l79;
                                                        if (!t398) {
                                                            goto gm_lb42;
                                                        }
                                                        void * t399 = (void *)((uint8_t *)&F.l35);
                                                        uint64_t t400 = gm_l45;
                                                        gm_t4ce0jd3tdro4 t401;
                                                        GM_ST(uint64_t, ((uint8_t *)&t401 + 0), t400);
                                                        gm_b0_1 t402 = gm_f_write_45n6i3r_sso7d0d((void *)NULL, cx, NULL, t399, t401);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll366;
                                                        }
                                                        goto gm_lb41;
                                                    }
gm_lb42:;
                                                    void * t403 = (void *)((uint8_t *)&F.l35);
                                                    gm_b0_1 t404 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t403, ((uint8_t)95ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll366;
                                                    }
                                                    void * t405 = (void *)((uint8_t *)&F.l35);
                                                    gm_b16_8 t406 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                    gm_b0_1 t407 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t405, t406);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll366;
                                                    }
                                                    uint64_t t408 = gm_l42;
                                                    uint8_t t409 = ((t408 == ((uint64_t)0ULL)));
                                                    if (t409) {
                                                        void * t410 = (void *)((uint8_t *)&F.l36);
                                                        gm_b16_8 t411 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                        gm_tqs5p4n2tq19v t412 = gm_f_get_p217beu(t410, t411);
                                                        gm_l81 = t412;
                                                        {
                                                            {
                                                                uint8_t t413 = (uint8_t)((((uint8_t *)&gm_l81))[1] != 0);
                                                                if (t413) {
                                                                    goto gm_lb44;
                                                                }
                                                                gm_l80 = ((uint8_t)0);
                                                                goto gm_lb43;
                                                            }
gm_lb44:;
                                                            {
                                                                gm_l80 = ((uint8_t)1);
                                                                goto gm_lb43;
                                                            }
gm_lb45:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 90, 24);
                                                        }
gm_lb43:;
                                                        uint8_t t414 = gm_l80;
                                                        if (t414) {
                                                            void * t415 = (void *)((uint8_t *)&F.l35);
                                                            uint64_t t416 = gm_l45;
                                                            gm_t4ce0jd3tdro4 t417;
                                                            GM_ST(uint64_t, ((uint8_t *)&t417 + 0), t416);
                                                            gm_b0_1 t418 = gm_f_write_llnllse_sso7d0d((void *)NULL, cx, NULL, t415, t417);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll366;
                                                            }
                                                        }
                                                        void * t419 = (void *)((uint8_t *)&F.l36);
                                                        gm_b16_8 t420 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                        gm_b0_1 t421 = gm_f_put_5c6qgui_sso7d0d((void *)NULL, cx, NULL, t419, t420, ((uint8_t)1));
                                                        if (gm_unw.kind) {
                                                            goto gm_ll366;
                                                        }
                                                    }
                                                    void * t422 = (void *)((uint8_t *)&F.l35);
                                                    gm_b0_1 t423 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t422, ((uint8_t)0ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll366;
                                                    }
                                                }
gm_lb41:;
                                                void * t424 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t425 = gm_l42;
                                                uint8_t t426 = ((t425 == ((uint64_t)2ULL)));
                                                if (t426) {
                                                    gm_l82 = ((uint8_t)0ULL);
                                                } else {
                                                    gm_l82 = ((uint8_t)14ULL);
                                                }
                                                uint8_t t427 = gm_l82;
                                                uint64_t t428 = gm_l42;
                                                uint8_t t429 = ((t428 == ((uint64_t)0ULL)));
                                                if (t429) {
                                                    gm_l83 = ((uint8_t)0ULL);
                                                } else {
                                                    gm_l83 = ((uint8_t)1ULL);
                                                }
                                                uint8_t t430 = gm_l83;
                                                uint8_t t431 = (uint8_t)(t427 | t430);
                                                gm_b0_1 t432 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t424, t431);
                                                if (gm_unw.kind) {
                                                    goto gm_ll366;
                                                }
                                                void * t433 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t434 = gm_l42;
                                                uint8_t t435 = ((t434 == ((uint64_t)2ULL)));
                                                if (t435) {
                                                    gm_l84 = ((uint8_t)0ULL);
                                                } else {
                                                    void * t436 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                                    uint64_t t437 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                    uint32_t t438 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                    if ((uintptr_t)t438 >= (uintptr_t)(t437)) gm_trap_index((uintptr_t)t438, t437, gm_src7svim2n95chf, 96, 49);
                                                    uint32_t t439 = GM_LD(uint32_t, (((uint8_t *)t436) + (uintptr_t)t438 * 4));
                                                    if (!((uint64_t)(t439) <= 255ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 96, 49);
                                                    uint8_t t440 = (uint8_t)t439;
                                                    gm_l84 = t440;
                                                }
                                                uint8_t t441 = gm_l84;
                                                gm_b0_1 t442 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t433, t441);
                                                if (gm_unw.kind) {
                                                    goto gm_ll366;
                                                }
                                                void * t443 = (void *)((uint8_t *)&F.l34);
                                                gm_b0_1 t444 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t443, ((uint64_t)0ULL), ((uint64_t)2ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll366;
                                                }
                                                void * t445 = (void *)((uint8_t *)&F.l34);
                                                uint64_t t446 = gm_l42;
                                                uint8_t t447 = ((t446 == ((uint64_t)2ULL)));
                                                if (t447) {
                                                    gm_l85 = ((uint64_t)0ULL);
                                                } else {
                                                    void * t448 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t449 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint32_t t450 = GM_LD(uint32_t, ((uint8_t *)&gm_l47));
                                                    if ((uintptr_t)t450 >= (uintptr_t)(t449)) gm_trap_index((uintptr_t)t450, t449, gm_src7svim2n95chf, 98, 54);
                                                    uint64_t t451 = GM_LD(uint64_t, (((uint8_t *)t448) + (uintptr_t)t450 * 8));
                                                    uint64_t t452 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                                    uint64_t r453; bool o454 = __builtin_add_overflow(t451, t452, &r453);
                                                    if (o454) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 98, 54);
                                                    uint64_t t455 = r453;
                                                    gm_l85 = t455;
                                                }
                                                uint64_t t456 = gm_l85;
                                                gm_b0_1 t457 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t445, t456, ((uint64_t)8ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll366;
                                                }
                                                void * t458 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                uint64_t t459 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                uint64_t t460 = gm_l45;
                                                if ((uintptr_t)t460 >= (uintptr_t)(t459)) gm_trap_index((uintptr_t)t460, t459, gm_src7svim2n95chf, 99, 13);
                                                uint32_t t461 = gm_l38;
                                                GM_ST(uint32_t, (((uint8_t *)t458) + (uintptr_t)t460 * 4), t461);
                                                uint32_t t462 = gm_l38;
                                                uint32_t r463; bool o464 = __builtin_add_overflow(t462, ((uint32_t)1ULL), &r463);
                                                if (o464) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 100, 13);
                                                uint32_t t465 = r463;
                                                gm_l38 = t465;
                                                goto gm_lb39;
                                            }
gm_lb40:;
                                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 81, 9);
                                        }
gm_lb39:;
                                    }
gm_lb38:;
                                    uint64_t t466 = gm_l44;
                                    uint64_t t467 = (uint64_t)((uint64_t)t466 + (uint64_t)((uint64_t)1ULL));
                                    gm_l44 = t467;
                                }
                            }
                            goto gm_ls468;
gm_ll366:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb36; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb38; }
                            }
                            goto gm_ll359;
gm_ls468:;
gm_lb36:;
                            uint64_t t469 = gm_l42;
                            uint32_t t470 = gm_l38;
                            GM_ST(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)t469 * 4), t470);
                            goto gm_lb34;
                        }
gm_lb35:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 80, 5);
                    }
gm_lb34:;
                }
gm_lb33:;
                uint64_t t471 = gm_l41;
                uint64_t t472 = (uint64_t)((uint64_t)t471 + (uint64_t)((uint64_t)1ULL));
                gm_l41 = t472;
            }
        }
        goto gm_ls473;
gm_ll359:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb31; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb33; }
        }
        goto gm_lad;
gm_ls473:;
gm_lb31:;
    }
    {
        gm_trqfvmjtt4sij t474;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t474, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l48 = t474;
        uint64_t t475 = gm_l2;
        gm_b16_8 t476 = gm_f_make_fill_e6rv4na_sso7d0d((void *)NULL, cx, NULL, t475, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_knq4uqgsr5j)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l49 = t476;
        uint64_t t477 = gm_l2;
        gm_b16_8 t478 = gm_f_make_fill_e6rv4na_sso7d0d((void *)NULL, cx, NULL, t477, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ksrcgic061n)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l50 = t478;
        uint64_t t479 = gm_l19;
        uint64_t t480 = gm_l30;
        uint64_t r481; bool o482 = __builtin_add_overflow(t479, t480, &r481);
        if (o482) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 108, 19);
        uint64_t t483 = r481;
        uint64_t r484; bool o485 = __builtin_add_overflow(t483, ((uint64_t)7ULL), &r484);
        if (o485) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 108, 19);
        uint64_t t486 = r484;
        if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_src7svim2n95chf, 108, 18);
        uint64_t t487 = (uint64_t)(t486 / ((uint64_t)8ULL));
        uint64_t r488; bool o489 = __builtin_mul_overflow(t487, ((uint64_t)8ULL), &r488);
        if (o489) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 108, 18);
        uint64_t t490 = r488;
        gm_l51 = t490;
        gm_l53 = ((uint64_t)0ULL);
        uint64_t t491 = gm_l2;
        gm_l52 = t491;
        {
            for (;;) {
                uint64_t t493 = gm_l53;
                uint64_t t494 = gm_l52;
                uint8_t t495 = (t493 < t494);
                if (!t495) {
                    goto gm_lb46;
                }
                {
                    {
                        {
                            uint64_t t496 = gm_l53;
                            F.l54 = t496;
                            void * t497 = gm_l0;
                            void * t498 = GM_LD(void *, (((uint8_t *)t497) + 8));
                            uint64_t t499 = GM_LD(uint64_t, ((((uint8_t *)t497) + 8) + 8));
                            uint64_t t500 = F.l54;
                            if ((uintptr_t)t500 >= (uintptr_t)(t499)) gm_trap_index((uintptr_t)t500, t499, gm_src7svim2n95chf, 110, 15);
                            void * t501 = (void *)(((uint8_t *)t498) + (uintptr_t)t500 * 112);
                            F.l55 = t501;
                            void * t502 = GM_LD(void *, ((uint8_t *)&gm_l49));
                            uint64_t t503 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                            uint64_t t504 = F.l54;
                            if ((uintptr_t)t504 >= (uintptr_t)(t503)) gm_trap_index((uintptr_t)t504, t503, gm_src7svim2n95chf, 111, 9);
                            uint64_t t505 = gm_l51;
                            uint64_t t506 = GM_LD(uint64_t, (((uint8_t *)&F.l48) + 8));
                            uint64_t t507 = (uint64_t)t506;
                            uint64_t r508; bool o509 = __builtin_add_overflow(t505, t507, &r508);
                            if (o509) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 111, 21);
                            uint64_t t510 = r508;
                            GM_ST(uint64_t, (((uint8_t *)t502) + (uintptr_t)t504 * 8), t510);
                            void * t511 = F.l55;
                            uint64_t t512 = GM_LD(uint64_t, ((((uint8_t *)t511) + 72) + 8));
                            gm_l56 = t512;
                            {
                                for (;;) {
                                    uint64_t t514 = gm_l56;
                                    uint8_t t515 = (t514 > ((uint64_t)0ULL));
                                    if (!t515) {
                                        goto gm_lb51;
                                    }
                                    {
                                        uint64_t t516 = gm_l56;
                                        uint64_t x519 = t516;
                                        uint64_t r517 = (uint64_t)(x519 - ((uint64_t)1ULL)); bool o518 = r517 > x519;
                                        if (o518) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 114, 13);
                                        uint64_t t520 = r517;
                                        gm_l56 = t520;
                                        void * t521 = F.l55;
                                        void * t522 = GM_LD(void *, (((uint8_t *)t521) + 72));
                                        uint64_t t523 = GM_LD(uint64_t, ((((uint8_t *)t521) + 72) + 8));
                                        uint64_t t524 = gm_l56;
                                        if ((uintptr_t)t524 >= (uintptr_t)(t523)) gm_trap_index((uintptr_t)t524, t523, gm_src7svim2n95chf, 115, 19);
                                        void * t525 = (void *)(((uint8_t *)t522) + (uintptr_t)t524 * 32);
                                        F.l57 = t525;
                                        gm_closure t526 = ((gm_closure){(void *)gm_f_put_reloc_mhutqsd, (void *)&F.h, cx});
                                        gm_l58 = t526;
                                        gm_closure t527 = ((gm_closure){(void *)gm_f_fill_hhnc55b, (void *)&F.h, cx});
                                        gm_l59 = t527;
                                        void * t528 = F.l57;
                                        gm_t9qkh0rsooc8d t529 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t528) + 8));
                                        uint8_t t530 = GM_LD(uint8_t, (((uint8_t *)&t529) + 0));
                                        uint8_t t531 = (uint8_t)((t530 == ((uint8_t)21ULL)));
                                        gm_t9qkh0rsooc8d t532;
                                        GM_ST(uint8_t, ((uint8_t *)&t532 + 0), ((uint8_t)21ULL));
                                        if (t531) {
                                            gm_closure t533 = gm_l59;
                                            void * t534 = F.l57;
                                            int64_t t535 = GM_LD(int64_t, (((uint8_t *)t534) + 24));
                                            gm_closure t536 = t533;
                                            gm_node *ccx537 = t536.cx;
                                            void * t538 = t536.code;
                                            gm_b0_1 t539;
                                            if (GM_PTR_TAGGED(t538)) {
                                                ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t538))(t535, ((uint64_t)4ULL));
                                            } else {
                                                t539 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t538)(t536.env, ccx537, NULL, t535, ((uint64_t)4ULL));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll513;
                                            }
                                            goto gm_lb53;
                                        }
                                        void * t540 = F.l57;
                                        gm_t9qkh0rsooc8d t541 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t540) + 8));
                                        void * t542 = gm_l0;
                                        gm_t9qkh0rsooc8d t543 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t542));
                                        gm_tm0qiisklbpmb t544 = gm_f_macho_reloc_vtdn52j(t541, t543);
                                        gm_l86 = t544;
                                        uint32_t t545 = GM_LD(uint32_t, ((uint8_t *)&gm_l86));
                                        gm_l60 = t545;
                                        uint8_t t546 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 4));
                                        gm_l61 = t546;
                                        uint32_t t547 = GM_LD(uint32_t, (((uint8_t *)&gm_l86) + 8));
                                        gm_l62 = t547;
                                        void * t548 = F.l57;
                                        uint8_t t549 = GM_LD(uint8_t, (((uint8_t *)t548) + 16));
                                        if (t549) {
                                            gm_closure t550 = gm_l59;
                                            void * t551 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                            uint64_t t552 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            void * t553 = F.l57;
                                            uint32_t t554 = GM_LD(uint32_t, (((uint8_t *)t553) + 12));
                                            if ((uintptr_t)t554 >= (uintptr_t)(t552)) gm_trap_index((uintptr_t)t554, t552, gm_src7svim2n95chf, 133, 22);
                                            uint64_t t555 = GM_LD(uint64_t, (((uint8_t *)t551) + (uintptr_t)t554 * 8));
                                            if (!((uint64_t)(t555) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 133, 22);
                                            int64_t t556 = (int64_t)t555;
                                            void * t557 = F.l57;
                                            int64_t t558 = GM_LD(int64_t, (((uint8_t *)t557) + 24));
                                            int64_t r559; bool o560 = __builtin_add_overflow(t556, t558, &r559);
                                            if (o560) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 133, 22);
                                            int64_t t561 = r559;
                                            gm_closure t562 = t550;
                                            gm_node *ccx563 = t562.cx;
                                            void * t564 = t562.code;
                                            gm_b0_1 t565;
                                            if (GM_PTR_TAGGED(t564)) {
                                                ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t564))(t561, ((uint64_t)8ULL));
                                            } else {
                                                t565 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t564)(t562.env, ccx563, NULL, t561, ((uint64_t)8ULL));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll513;
                                            }
                                            gm_closure t566 = gm_l58;
                                            void * t567 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                            uint64_t t568 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                            void * t569 = F.l57;
                                            uint32_t t570 = GM_LD(uint32_t, (((uint8_t *)t569) + 12));
                                            if ((uintptr_t)t570 >= (uintptr_t)(t568)) gm_trap_index((uintptr_t)t570, t568, gm_src7svim2n95chf, 134, 27);
                                            uint32_t t571 = GM_LD(uint32_t, (((uint8_t *)t567) + (uintptr_t)t570 * 4));
                                            uint32_t t572 = gm_l60;
                                            uint8_t t573 = gm_l61;
                                            uint32_t t574 = gm_l62;
                                            gm_closure t575 = t566;
                                            gm_node *ccx576 = t575.cx;
                                            gm_node cn577; { gm_node *f = gm_find(cx, 587034433); if (f) { cn577 = *f; cn577.next = ccx576; ccx576 = &cn577; } }
                                            void * t578 = t575.code;
                                            gm_b0_1 t579;
                                            if (GM_PTR_TAGGED(t578)) {
                                                ((void (*)(uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))GM_PTR_UNTAG(t578))(t571, t572, t573, t574, ((uint8_t)0));
                                            } else {
                                                t579 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))t578)(t575.env, ccx576, NULL, t571, t572, t573, t574, ((uint8_t)0));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll513;
                                            }
                                            goto gm_lb53;
                                        }
                                        void * t580 = F.l57;
                                        gm_t9qkh0rsooc8d t581 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t580) + 8));
                                        uint8_t t582 = GM_LD(uint8_t, (((uint8_t *)&t581) + 0));
                                        uint8_t t583 = (uint8_t)((t582 == ((uint8_t)20ULL)));
                                        gm_t9qkh0rsooc8d t584;
                                        GM_ST(uint8_t, ((uint8_t *)&t584 + 0), ((uint8_t)20ULL));
                                        if (t583) {
                                            gm_closure t585 = gm_l59;
                                            void * t586 = F.l57;
                                            int64_t t587 = GM_LD(int64_t, (((uint8_t *)t586) + 24));
                                            gm_closure t588 = t585;
                                            gm_node *ccx589 = t588.cx;
                                            void * t590 = t588.code;
                                            gm_b0_1 t591;
                                            if (GM_PTR_TAGGED(t590)) {
                                                ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t590))(t587, ((uint64_t)8ULL));
                                            } else {
                                                t591 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t590)(t588.env, ccx589, NULL, t587, ((uint64_t)8ULL));
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll513;
                                            }
                                        } else {
                                            uint8_t t592 = gm_l1;
                                            uint8_t t593 = (uint8_t)!t592;
                                            if (t593) {
                                                gm_closure t594 = gm_l59;
                                                void * t595 = F.l57;
                                                int64_t t596 = GM_LD(int64_t, (((uint8_t *)t595) + 24));
                                                int64_t r597; bool o598 = __builtin_add_overflow(t596, ((int64_t)4LL), &r597);
                                                if (o598) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 137, 76);
                                                int64_t t599 = r597;
                                                gm_closure t600 = t594;
                                                gm_node *ccx601 = t600.cx;
                                                void * t602 = t600.code;
                                                gm_b0_1 t603;
                                                if (GM_PTR_TAGGED(t602)) {
                                                    ((void (*)(int64_t, uint64_t))GM_PTR_UNTAG(t602))(t599, ((uint64_t)4ULL));
                                                } else {
                                                    t603 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, int64_t, uint64_t))t602)(t600.env, ccx601, NULL, t599, ((uint64_t)4ULL));
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll513;
                                                }
                                            }
                                        }
                                        {
                                            {
                                                uint8_t t604 = gm_l1;
                                                if (!t604) {
                                                    goto gm_lb55;
                                                }
                                                void * t605 = F.l57;
                                                gm_t9qkh0rsooc8d t606 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t605) + 8));
                                                uint8_t t607 = GM_LD(uint8_t, (((uint8_t *)&t606) + 0));
                                                uint8_t t608 = (uint8_t)(!(t607 == ((uint8_t)20ULL)));
                                                if (!t608) {
                                                    goto gm_lb55;
                                                }
                                                void * t609 = F.l57;
                                                int64_t t610 = GM_LD(int64_t, (((uint8_t *)t609) + 24));
                                                uint8_t t611 = (!(t610 == ((int64_t)0LL)));
                                                if (!t611) {
                                                    goto gm_lb55;
                                                }
                                                void * t612 = F.l57;
                                                int64_t t613 = GM_LD(int64_t, (((uint8_t *)t612) + 24));
                                                uint8_t t614 = (t613 >= ((int64_t)-8388608LL));
                                                gm_t9qkh0rsooc8d t615;
                                                GM_ST(uint8_t, ((uint8_t *)&t615 + 0), ((uint8_t)20ULL));
                                                if (t614) {
                                                    void * t616 = F.l57;
                                                    int64_t t617 = GM_LD(int64_t, (((uint8_t *)t616) + 24));
                                                    uint8_t t618 = (t617 < ((int64_t)8388608LL));
                                                    gm_l87 = t618;
                                                } else {
                                                    gm_l87 = ((uint8_t)0);
                                                }
                                                uint8_t t619 = gm_l87;
                                                gm_f_insist_vokri9m(t619);
                                                gm_closure t620 = gm_l58;
                                                void * t621 = F.l57;
                                                int64_t t622 = GM_LD(int64_t, (((uint8_t *)t621) + 24));
                                                uint64_t t623;
                                                memset(&t623, 0, sizeof t623); memcpy(&t623, ((uint8_t *)&t622), sizeof t623 < 8 ? sizeof t623 : 8);
                                                uint64_t t624 = (uint64_t)(t623 & ((uint64_t)16777215ULL));
                                                if (!((uint64_t)(t624) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7svim2n95chf, 140, 27);
                                                uint32_t t625 = (uint32_t)t624;
                                                gm_closure t626 = t620;
                                                gm_node *ccx627 = t626.cx;
                                                gm_node cn628; { gm_node *f = gm_find(cx, 587034433); if (f) { cn628 = *f; cn628.next = ccx627; ccx627 = &cn628; } }
                                                void * t629 = t626.code;
                                                gm_b0_1 t630;
                                                if (GM_PTR_TAGGED(t629)) {
                                                    ((void (*)(uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))GM_PTR_UNTAG(t629))(t625, ((uint32_t)10ULL), ((uint8_t)0), ((uint32_t)2ULL), ((uint8_t)0));
                                                } else {
                                                    t630 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))t629)(t626.env, ccx627, NULL, t625, ((uint32_t)10ULL), ((uint8_t)0), ((uint32_t)2ULL), ((uint8_t)0));
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll513;
                                                }
                                                goto gm_lb54;
                                            }
gm_lb55:;
                                        }
gm_lb54:;
                                        gm_closure t631 = gm_l58;
                                        void * t632 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                        uint64_t t633 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                        void * t634 = F.l57;
                                        uint32_t t635 = GM_LD(uint32_t, (((uint8_t *)t634) + 12));
                                        if ((uintptr_t)t635 >= (uintptr_t)(t633)) gm_trap_index((uintptr_t)t635, t633, gm_src7svim2n95chf, 142, 23);
                                        uint32_t t636 = GM_LD(uint32_t, (((uint8_t *)t632) + (uintptr_t)t635 * 4));
                                        uint32_t t637 = gm_l60;
                                        uint8_t t638 = gm_l61;
                                        uint32_t t639 = gm_l62;
                                        gm_closure t640 = t631;
                                        gm_node *ccx641 = t640.cx;
                                        gm_node cn642; { gm_node *f = gm_find(cx, 587034433); if (f) { cn642 = *f; cn642.next = ccx641; ccx641 = &cn642; } }
                                        void * t643 = t640.code;
                                        gm_b0_1 t644;
                                        if (GM_PTR_TAGGED(t643)) {
                                            ((void (*)(uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))GM_PTR_UNTAG(t643))(t636, t637, t638, t639, ((uint8_t)1));
                                        } else {
                                            t644 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, uint8_t, uint32_t, uint8_t))t643)(t640.env, ccx641, NULL, t636, t637, t638, t639, ((uint8_t)1));
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll513;
                                        }
                                    }
gm_lb53:;
                                }
                            }
                            goto gm_ls645;
gm_ll513:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb51; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb53; }
                            }
                            goto gm_ll492;
gm_ls645:;
gm_lb51:;
                            goto gm_lb49;
                        }
gm_lb50:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 109, 5);
                    }
gm_lb49:;
                }
gm_lb48:;
                uint64_t t646 = gm_l53;
                uint64_t t647 = (uint64_t)((uint64_t)t646 + (uint64_t)((uint64_t)1ULL));
                gm_l53 = t647;
            }
        }
        goto gm_ls648;
gm_ll492:;
        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb46; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb48; }
        }
        goto gm_lad;
gm_ls648:;
gm_lb46:;
    }
    {
        uint64_t t649 = gm_l51;
        uint64_t t650 = GM_LD(uint64_t, (((uint8_t *)&F.l48) + 8));
        uint64_t t651 = (uint64_t)t650;
        uint64_t r652; bool o653 = __builtin_add_overflow(t649, t651, &r652);
        if (o653) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 145, 15);
        uint64_t t654 = r652;
        gm_l63 = t654;
        gm_trqfvmjtt4sij t655;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t655, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l64 = t655;
        gm_closure t656 = ((gm_closure){(void *)gm_f_word_i4e59fq, (void *)&F.h, cx});
        gm_l65 = t656;
        gm_closure t657 = ((gm_closure){(void *)gm_f_long_c9h8d87, (void *)&F.h, cx});
        gm_l66 = t657;
        gm_closure t658 = ((gm_closure){(void *)gm_f_name_6oibfav, (void *)&F.h, cx});
        gm_l67 = t658;
        gm_closure t659 = gm_l65;
        gm_closure t660 = t659;
        gm_node *ccx661 = t660.cx;
        gm_node cn662; { gm_node *f = gm_find(cx, 587034433); if (f) { cn662 = *f; cn662.next = ccx661; ccx661 = &cn662; } }
        void * t663 = t660.code;
        gm_b0_1 t664;
        if (GM_PTR_TAGGED(t663)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t663))(((uint64_t)4277009103ULL));
        } else {
            t664 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t663)(t660.env, ccx661, NULL, ((uint64_t)4277009103ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t665 = gm_l65;
        uint8_t t666 = gm_l1;
        if (t666) {
            gm_l88 = ((uint64_t)16777228ULL);
        } else {
            gm_l88 = ((uint64_t)16777223ULL);
        }
        uint64_t t667 = gm_l88;
        gm_closure t668 = t665;
        gm_node *ccx669 = t668.cx;
        gm_node cn670; { gm_node *f = gm_find(cx, 587034433); if (f) { cn670 = *f; cn670.next = ccx669; ccx669 = &cn670; } }
        void * t671 = t668.code;
        gm_b0_1 t672;
        if (GM_PTR_TAGGED(t671)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t671))(t667);
        } else {
            t672 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t671)(t668.env, ccx669, NULL, t667);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t673 = gm_l65;
        uint8_t t674 = gm_l1;
        if (t674) {
            gm_l89 = ((uint64_t)0ULL);
        } else {
            gm_l89 = ((uint64_t)3ULL);
        }
        uint64_t t675 = gm_l89;
        gm_closure t676 = t673;
        gm_node *ccx677 = t676.cx;
        gm_node cn678; { gm_node *f = gm_find(cx, 587034433); if (f) { cn678 = *f; cn678.next = ccx677; ccx677 = &cn678; } }
        void * t679 = t676.code;
        gm_b0_1 t680;
        if (GM_PTR_TAGGED(t679)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t679))(t675);
        } else {
            t680 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t679)(t676.env, ccx677, NULL, t675);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t681 = gm_l65;
        gm_closure t682 = t681;
        gm_node *ccx683 = t682.cx;
        gm_node cn684; { gm_node *f = gm_find(cx, 587034433); if (f) { cn684 = *f; cn684.next = ccx683; ccx683 = &cn684; } }
        void * t685 = t682.code;
        gm_b0_1 t686;
        if (GM_PTR_TAGGED(t685)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t685))(((uint64_t)1ULL));
        } else {
            t686 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t685)(t682.env, ccx683, NULL, ((uint64_t)1ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t687 = gm_l65;
        gm_closure t688 = t687;
        gm_node *ccx689 = t688.cx;
        gm_node cn690; { gm_node *f = gm_find(cx, 587034433); if (f) { cn690 = *f; cn690.next = ccx689; ccx689 = &cn690; } }
        void * t691 = t688.code;
        gm_b0_1 t692;
        if (GM_PTR_TAGGED(t691)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t691))(((uint64_t)4ULL));
        } else {
            t692 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t691)(t688.env, ccx689, NULL, ((uint64_t)4ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t693 = gm_l65;
        uint64_t t694 = gm_l17;
        gm_closure t695 = t693;
        gm_node *ccx696 = t695.cx;
        gm_node cn697; { gm_node *f = gm_find(cx, 587034433); if (f) { cn697 = *f; cn697.next = ccx696; ccx696 = &cn697; } }
        void * t698 = t695.code;
        gm_b0_1 t699;
        if (GM_PTR_TAGGED(t698)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t698))(t694);
        } else {
            t699 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t698)(t695.env, ccx696, NULL, t694);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t700 = gm_l65;
        gm_closure t701 = t700;
        gm_node *ccx702 = t701.cx;
        gm_node cn703; { gm_node *f = gm_find(cx, 587034433); if (f) { cn703 = *f; cn703.next = ccx702; ccx702 = &cn703; } }
        void * t704 = t701.code;
        gm_b0_1 t705;
        if (GM_PTR_TAGGED(t704)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t704))(((uint64_t)0ULL));
        } else {
            t705 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t704)(t701.env, ccx702, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t706 = gm_l65;
        gm_closure t707 = t706;
        gm_node *ccx708 = t707.cx;
        gm_node cn709; { gm_node *f = gm_find(cx, 587034433); if (f) { cn709 = *f; cn709.next = ccx708; ccx708 = &cn709; } }
        void * t710 = t707.code;
        gm_b0_1 t711;
        if (GM_PTR_TAGGED(t710)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t710))(((uint64_t)0ULL));
        } else {
            t711 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t710)(t707.env, ccx708, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t712 = gm_l65;
        gm_closure t713 = t712;
        gm_node *ccx714 = t713.cx;
        gm_node cn715; { gm_node *f = gm_find(cx, 587034433); if (f) { cn715 = *f; cn715.next = ccx714; ccx714 = &cn715; } }
        void * t716 = t713.code;
        gm_b0_1 t717;
        if (GM_PTR_TAGGED(t716)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t716))(((uint64_t)25ULL));
        } else {
            t717 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t716)(t713.env, ccx714, NULL, ((uint64_t)25ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t718 = gm_l65;
        uint32_t t719 = gm_l11;
        uint64_t t720 = (uint64_t)t719;
        uint64_t r721; bool o722 = __builtin_mul_overflow(((uint64_t)80ULL), t720, &r721);
        if (o722) gm_trap("integer overflow in `*`", gm_src7svim2n95chf, 164, 15);
        uint64_t t723 = r721;
        uint64_t r724; bool o725 = __builtin_add_overflow(((uint64_t)72ULL), t723, &r724);
        if (o725) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 164, 10);
        uint64_t t726 = r724;
        gm_closure t727 = t718;
        gm_node *ccx728 = t727.cx;
        gm_node cn729; { gm_node *f = gm_find(cx, 587034433); if (f) { cn729 = *f; cn729.next = ccx728; ccx728 = &cn729; } }
        void * t730 = t727.code;
        gm_b0_1 t731;
        if (GM_PTR_TAGGED(t730)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t730))(t726);
        } else {
            t731 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t730)(t727.env, ccx728, NULL, t726);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t732 = gm_l67;
        gm_b16_8 t733;
        GM_ST(void *, (uint8_t *)&t733, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t733 + 8, (uintptr_t)(0));
        gm_closure t734 = t732;
        gm_node *ccx735 = t734.cx;
        gm_node cn736; { gm_node *f = gm_find(cx, 587034433); if (f) { cn736 = *f; cn736.next = ccx735; ccx735 = &cn736; } }
        void * t737 = t734.code;
        gm_b0_1 t738;
        if (GM_PTR_TAGGED(t737)) {
            ((void (*)(gm_b16_8))GM_PTR_UNTAG(t737))(t733);
        } else {
            t738 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t737)(t734.env, ccx735, NULL, t733);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t739 = gm_l66;
        gm_closure t740 = t739;
        gm_node *ccx741 = t740.cx;
        gm_node cn742; { gm_node *f = gm_find(cx, 587034433); if (f) { cn742 = *f; cn742.next = ccx741; ccx741 = &cn742; } }
        void * t743 = t740.code;
        gm_b0_1 t744;
        if (GM_PTR_TAGGED(t743)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t743))(((uint64_t)0ULL));
        } else {
            t744 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t743)(t740.env, ccx741, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t745 = gm_l66;
        uint64_t t746 = gm_l29;
        gm_closure t747 = t745;
        gm_node *ccx748 = t747.cx;
        gm_node cn749; { gm_node *f = gm_find(cx, 587034433); if (f) { cn749 = *f; cn749.next = ccx748; ccx748 = &cn749; } }
        void * t750 = t747.code;
        gm_b0_1 t751;
        if (GM_PTR_TAGGED(t750)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t750))(t746);
        } else {
            t751 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t750)(t747.env, ccx748, NULL, t746);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t752 = gm_l66;
        uint64_t t753 = gm_l19;
        gm_closure t754 = t752;
        gm_node *ccx755 = t754.cx;
        gm_node cn756; { gm_node *f = gm_find(cx, 587034433); if (f) { cn756 = *f; cn756.next = ccx755; ccx755 = &cn756; } }
        void * t757 = t754.code;
        gm_b0_1 t758;
        if (GM_PTR_TAGGED(t757)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t757))(t753);
        } else {
            t758 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t757)(t754.env, ccx755, NULL, t753);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t759 = gm_l66;
        uint64_t t760 = gm_l30;
        gm_closure t761 = t759;
        gm_node *ccx762 = t761.cx;
        gm_node cn763; { gm_node *f = gm_find(cx, 587034433); if (f) { cn763 = *f; cn763.next = ccx762; ccx762 = &cn763; } }
        void * t764 = t761.code;
        gm_b0_1 t765;
        if (GM_PTR_TAGGED(t764)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t764))(t760);
        } else {
            t765 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t764)(t761.env, ccx762, NULL, t760);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t766 = gm_l65;
        gm_closure t767 = t766;
        gm_node *ccx768 = t767.cx;
        gm_node cn769; { gm_node *f = gm_find(cx, 587034433); if (f) { cn769 = *f; cn769.next = ccx768; ccx768 = &cn769; } }
        void * t770 = t767.code;
        gm_b0_1 t771;
        if (GM_PTR_TAGGED(t770)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t770))(((uint64_t)7ULL));
        } else {
            t771 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t770)(t767.env, ccx768, NULL, ((uint64_t)7ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_closure t772 = gm_l65;
        gm_closure t773 = t772;
        gm_node *ccx774 = t773.cx;
        gm_node cn775; { gm_node *f = gm_find(cx, 587034433); if (f) { cn775 = *f; cn775.next = ccx774; ccx774 = &cn775; } }
        void * t776 = t773.code;
        gm_b0_1 t777;
        if (GM_PTR_TAGGED(t776)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t776))(((uint64_t)7ULL));
        } else {
            t777 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t776)(t773.env, ccx774, NULL, ((uint64_t)7ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t778 = gm_l65;
        uint32_t t779 = gm_l11;
        uint64_t t780 = (uint64_t)t779;
        gm_closure t781 = t778;
        gm_node *ccx782 = t781.cx;
        gm_node cn783; { gm_node *f = gm_find(cx, 587034433); if (f) { cn783 = *f; cn783.next = ccx782; ccx782 = &cn783; } }
        void * t784 = t781.code;
        gm_b0_1 t785;
        if (GM_PTR_TAGGED(t784)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t784))(t780);
        } else {
            t785 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t784)(t781.env, ccx782, NULL, t780);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t786 = gm_l65;
        gm_closure t787 = t786;
        gm_node *ccx788 = t787.cx;
        gm_node cn789; { gm_node *f = gm_find(cx, 587034433); if (f) { cn789 = *f; cn789.next = ccx788; ccx788 = &cn789; } }
        void * t790 = t787.code;
        gm_b0_1 t791;
        if (GM_PTR_TAGGED(t790)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t790))(((uint64_t)0ULL));
        } else {
            t791 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t790)(t787.env, ccx788, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l69 = ((uint64_t)0ULL);
        uint64_t t792 = gm_l2;
        gm_l68 = t792;
        {
            {
                uint64_t t794 = gm_l69;
                uint64_t t795 = gm_l68;
                uint8_t t796 = (t794 < t795);
                if (!t796) {
                    goto gm_lb79;
                }
                uint64_t t797 = (uint64_t)((uint64_t)t795 - (uint64_t)((uint64_t)1ULL));
                uint64_t t798 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t799 = (t797 < t798);
                if (!t799) {
                    goto gm_lb79;
                }
                for (;;) {
                    uint64_t t800 = gm_l69;
                    uint64_t t801 = gm_l68;
                    uint8_t t802 = (t800 < t801);
                    if (!t802) {
                        goto gm_lb56;
                    }
                    {
                        {
                            {
                                uint64_t t803 = gm_l69;
                                gm_l70 = t803;
                                void * t804 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t805 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t806 = gm_l70;
                                uint8_t t807 = GM_LD(uint8_t, (((uint8_t *)t804) + (uintptr_t)t806 * 1));
                                uint8_t t808 = (uint8_t)!t807;
                                if (t808) {
                                    goto gm_lb80;
                                }
                                void * t809 = gm_l0;
                                void * t810 = GM_LD(void *, (((uint8_t *)t809) + 8));
                                uint64_t t811 = GM_LD(uint64_t, ((((uint8_t *)t809) + 8) + 8));
                                uint64_t t812 = gm_l70;
                                if ((uintptr_t)t812 >= (uintptr_t)(t811)) gm_trap_index((uintptr_t)t812, t811, gm_src7svim2n95chf, 176, 15);
                                void * t813 = (void *)(((uint8_t *)t810) + (uintptr_t)t812 * 112);
                                gm_l71 = t813;
                                uint64_t t814 = gm_l70;
                                uint8_t t815 = (t814 < ((uint64_t)8ULL));
                                if (t815) {
                                    gm_closure t816 = gm_l67;
                                    uint64_t t817 = gm_l70;
                                    gm_b16_8 t818 = GM_LD(gm_b16_8, (((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t817 * 40));
                                    gm_closure t819 = t816;
                                    gm_node *ccx820 = t819.cx;
                                    gm_node cn821; { gm_node *f = gm_find(cx, 587034433); if (f) { cn821 = *f; cn821.next = ccx820; ccx820 = &cn821; } }
                                    void * t822 = t819.code;
                                    gm_b0_1 t823;
                                    if (GM_PTR_TAGGED(t822)) {
                                        ((void (*)(gm_b16_8))GM_PTR_UNTAG(t822))(t818);
                                    } else {
                                        t823 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t822)(t819.env, ccx820, NULL, t818);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll793;
                                    }
                                    gm_closure t824 = gm_l67;
                                    uint64_t t825 = gm_l70;
                                    gm_b16_8 t826 = GM_LD(gm_b16_8, ((((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t825 * 40) + 16));
                                    gm_closure t827 = t824;
                                    gm_node *ccx828 = t827.cx;
                                    gm_node cn829; { gm_node *f = gm_find(cx, 587034433); if (f) { cn829 = *f; cn829.next = ccx828; ccx828 = &cn829; } }
                                    void * t830 = t827.code;
                                    gm_b0_1 t831;
                                    if (GM_PTR_TAGGED(t830)) {
                                        ((void (*)(gm_b16_8))GM_PTR_UNTAG(t830))(t826);
                                    } else {
                                        t831 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t830)(t827.env, ccx828, NULL, t826);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll793;
                                    }
                                } else {
                                    gm_closure t832 = gm_l67;
                                    void * t833 = gm_l71;
                                    void * t834 = GM_LD(void *, ((uint8_t *)t833));
                                    uint64_t t835 = GM_LD(uint64_t, (((uint8_t *)t833) + 8));
                                    uint64_t t836 = (uintptr_t)((uint64_t)1ULL);
                                    uint64_t t837 = (uintptr_t)t835;
                                    if (t836 > t837 || t837 > (uintptr_t)t835) gm_trap_slice(t836, t837, t835, gm_src7svim2n95chf, 182, 37);
                                    uint64_t t838 = ((uintptr_t)t835) - (uintptr_t)((uint64_t)1ULL);
                                    gm_b16_8 t839;
                                    GM_ST(void *, (uint8_t *)&t839, (void *)(((uint8_t *)t834 + (uintptr_t)((uint64_t)1ULL) * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t839 + 8, (uintptr_t)(t838));
                                    gm_tnpifv20irnph t840;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t840 + 0), t839);
                                    gm_b16_8 t841 = gm_f_format_sdtql8r_sso7d0d((void *)NULL, cx, NULL, t840);
                                    if (gm_unw.kind) {
                                        goto gm_ll793;
                                    }
                                    gm_b16_8 t842 = GM_LD(gm_b16_8, ((uint8_t *)&t841));
                                    gm_closure t843 = t832;
                                    gm_node *ccx844 = t843.cx;
                                    gm_node cn845; { gm_node *f = gm_find(cx, 587034433); if (f) { cn845 = *f; cn845.next = ccx844; ccx844 = &cn845; } }
                                    void * t846 = t843.code;
                                    gm_b0_1 t847;
                                    if (GM_PTR_TAGGED(t846)) {
                                        ((void (*)(gm_b16_8))GM_PTR_UNTAG(t846))(t842);
                                    } else {
                                        t847 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t846)(t843.env, ccx844, NULL, t842);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll793;
                                    }
                                    gm_closure t848 = gm_l67;
                                    gm_b16_8 t849;
                                    GM_ST(void *, (uint8_t *)&t849, (void *)(gm_s288c9ppq3g1d));
                                    GM_ST(uintptr_t, (uint8_t *)&t849 + 8, (uintptr_t)(7));
                                    gm_closure t850 = t848;
                                    gm_node *ccx851 = t850.cx;
                                    gm_node cn852; { gm_node *f = gm_find(cx, 587034433); if (f) { cn852 = *f; cn852.next = ccx851; ccx851 = &cn852; } }
                                    void * t853 = t850.code;
                                    gm_b0_1 t854;
                                    if (GM_PTR_TAGGED(t853)) {
                                        ((void (*)(gm_b16_8))GM_PTR_UNTAG(t853))(t849);
                                    } else {
                                        t854 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t853)(t850.env, ccx851, NULL, t849);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll793;
                                    }
                                }
                                gm_closure t855 = gm_l66;
                                void * t856 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t857 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t858 = gm_l70;
                                if ((uintptr_t)t858 >= (uintptr_t)(t857)) gm_trap_index((uintptr_t)t858, t857, gm_src7svim2n95chf, 185, 14);
                                uint64_t t859 = GM_LD(uint64_t, (((uint8_t *)t856) + (uintptr_t)t858 * 8));
                                gm_closure t860 = t855;
                                gm_node *ccx861 = t860.cx;
                                gm_node cn862; { gm_node *f = gm_find(cx, 587034433); if (f) { cn862 = *f; cn862.next = ccx861; ccx861 = &cn862; } }
                                void * t863 = t860.code;
                                gm_b0_1 t864;
                                if (GM_PTR_TAGGED(t863)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t863))(t859);
                                } else {
                                    t864 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t863)(t860.env, ccx861, NULL, t859);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t865 = gm_l66;
                                void * t866 = gm_l71;
                                uint64_t t867 = GM_LD(uint64_t, (((uint8_t *)t866) + 56));
                                void * t868 = gm_l71;
                                uint64_t t869 = GM_LD(uint64_t, ((((uint8_t *)t868) + 16) + 8));
                                uint64_t t870 = (uint64_t)t869;
                                uint64_t t871 = (t867 > t870 ? t867 : t870);
                                gm_closure t872 = t865;
                                gm_node *ccx873 = t872.cx;
                                gm_node cn874; { gm_node *f = gm_find(cx, 587034433); if (f) { cn874 = *f; cn874.next = ccx873; ccx873 = &cn874; } }
                                void * t875 = t872.code;
                                gm_b0_1 t876;
                                if (GM_PTR_TAGGED(t875)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t875))(t871);
                                } else {
                                    t876 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t875)(t872.env, ccx873, NULL, t871);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t877 = gm_l65;
                                void * t878 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                uint64_t t879 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint64_t t880 = gm_l70;
                                if ((uintptr_t)t880 >= (uintptr_t)(t879)) gm_trap_index((uintptr_t)t880, t879, gm_src7svim2n95chf, 187, 14);
                                uint64_t t881 = GM_LD(uint64_t, (((uint8_t *)t878) + (uintptr_t)t880 * 8));
                                gm_closure t882 = t877;
                                gm_node *ccx883 = t882.cx;
                                gm_node cn884; { gm_node *f = gm_find(cx, 587034433); if (f) { cn884 = *f; cn884.next = ccx883; ccx883 = &cn884; } }
                                void * t885 = t882.code;
                                gm_b0_1 t886;
                                if (GM_PTR_TAGGED(t885)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t885))(t881);
                                } else {
                                    t886 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t885)(t882.env, ccx883, NULL, t881);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t887 = gm_l65;
                                void * t888 = gm_l71;
                                uint64_t t889 = GM_LD(uint64_t, (((uint8_t *)t888) + 64));
                                uint32_t t890 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t889) & (((unsigned __int128)1 << 64) - 1)), 64);
                                uint64_t t891 = (uint64_t)t890;
                                gm_closure t892 = t887;
                                gm_node *ccx893 = t892.cx;
                                gm_node cn894; { gm_node *f = gm_find(cx, 587034433); if (f) { cn894 = *f; cn894.next = ccx893; ccx893 = &cn894; } }
                                void * t895 = t892.code;
                                gm_b0_1 t896;
                                if (GM_PTR_TAGGED(t895)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t895))(t891);
                                } else {
                                    t896 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t895)(t892.env, ccx893, NULL, t891);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t897 = gm_l65;
                                void * t898 = GM_LD(void *, ((uint8_t *)&F.l50));
                                uint64_t t899 = GM_LD(uint64_t, (((uint8_t *)&F.l50) + 8));
                                uint64_t t900 = gm_l70;
                                if ((uintptr_t)t900 >= (uintptr_t)(t899)) gm_trap_index((uintptr_t)t900, t899, gm_src7svim2n95chf, 189, 17);
                                uint64_t t901 = GM_LD(uint64_t, (((uint8_t *)t898) + (uintptr_t)t900 * 8));
                                uint8_t t902 = ((t901 == ((uint64_t)0ULL)));
                                if (t902) {
                                    gm_l90 = ((uint64_t)0ULL);
                                } else {
                                    void * t903 = GM_LD(void *, ((uint8_t *)&gm_l49));
                                    uint64_t t904 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                                    uint64_t t905 = gm_l70;
                                    if ((uintptr_t)t905 >= (uintptr_t)(t904)) gm_trap_index((uintptr_t)t905, t904, gm_src7svim2n95chf, 189, 41);
                                    uint64_t t906 = GM_LD(uint64_t, (((uint8_t *)t903) + (uintptr_t)t905 * 8));
                                    gm_l90 = t906;
                                }
                                uint64_t t907 = gm_l90;
                                gm_closure t908 = t897;
                                gm_node *ccx909 = t908.cx;
                                gm_node cn910; { gm_node *f = gm_find(cx, 587034433); if (f) { cn910 = *f; cn910.next = ccx909; ccx909 = &cn910; } }
                                void * t911 = t908.code;
                                gm_b0_1 t912;
                                if (GM_PTR_TAGGED(t911)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t911))(t907);
                                } else {
                                    t912 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t911)(t908.env, ccx909, NULL, t907);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t913 = gm_l65;
                                void * t914 = GM_LD(void *, ((uint8_t *)&F.l50));
                                uint64_t t915 = GM_LD(uint64_t, (((uint8_t *)&F.l50) + 8));
                                uint64_t t916 = gm_l70;
                                if ((uintptr_t)t916 >= (uintptr_t)(t915)) gm_trap_index((uintptr_t)t916, t915, gm_src7svim2n95chf, 190, 14);
                                uint64_t t917 = GM_LD(uint64_t, (((uint8_t *)t914) + (uintptr_t)t916 * 8));
                                gm_closure t918 = t913;
                                gm_node *ccx919 = t918.cx;
                                gm_node cn920; { gm_node *f = gm_find(cx, 587034433); if (f) { cn920 = *f; cn920.next = ccx919; ccx919 = &cn920; } }
                                void * t921 = t918.code;
                                gm_b0_1 t922;
                                if (GM_PTR_TAGGED(t921)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t921))(t917);
                                } else {
                                    t922 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t921)(t918.env, ccx919, NULL, t917);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t923 = gm_l65;
                                uint64_t t924 = gm_l70;
                                uint8_t t925 = (t924 < ((uint64_t)8ULL));
                                if (t925) {
                                    uint64_t t926 = gm_l70;
                                    uint32_t t927 = GM_LD(uint32_t, ((((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t926 * 40) + 32));
                                    gm_l91 = t927;
                                } else {
                                    gm_l91 = ((uint32_t)33554432ULL);
                                }
                                uint32_t t928 = gm_l91;
                                uint64_t t929 = (uint64_t)t928;
                                gm_closure t930 = t923;
                                gm_node *ccx931 = t930.cx;
                                gm_node cn932; { gm_node *f = gm_find(cx, 587034433); if (f) { cn932 = *f; cn932.next = ccx931; ccx931 = &cn932; } }
                                void * t933 = t930.code;
                                gm_b0_1 t934;
                                if (GM_PTR_TAGGED(t933)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t933))(t929);
                                } else {
                                    t934 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t933)(t930.env, ccx931, NULL, t929);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t935 = gm_l65;
                                gm_closure t936 = t935;
                                gm_node *ccx937 = t936.cx;
                                gm_node cn938; { gm_node *f = gm_find(cx, 587034433); if (f) { cn938 = *f; cn938.next = ccx937; ccx937 = &cn938; } }
                                void * t939 = t936.code;
                                gm_b0_1 t940;
                                if (GM_PTR_TAGGED(t939)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t939))(((uint64_t)0ULL));
                                } else {
                                    t940 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t939)(t936.env, ccx937, NULL, ((uint64_t)0ULL));
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t941 = gm_l65;
                                gm_closure t942 = t941;
                                gm_node *ccx943 = t942.cx;
                                gm_node cn944; { gm_node *f = gm_find(cx, 587034433); if (f) { cn944 = *f; cn944.next = ccx943; ccx943 = &cn944; } }
                                void * t945 = t942.code;
                                gm_b0_1 t946;
                                if (GM_PTR_TAGGED(t945)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t945))(((uint64_t)0ULL));
                                } else {
                                    t946 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t945)(t942.env, ccx943, NULL, ((uint64_t)0ULL));
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t947 = gm_l65;
                                gm_closure t948 = t947;
                                gm_node *ccx949 = t948.cx;
                                gm_node cn950; { gm_node *f = gm_find(cx, 587034433); if (f) { cn950 = *f; cn950.next = ccx949; ccx949 = &cn950; } }
                                void * t951 = t948.code;
                                gm_b0_1 t952;
                                if (GM_PTR_TAGGED(t951)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t951))(((uint64_t)0ULL));
                                } else {
                                    t952 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t951)(t948.env, ccx949, NULL, ((uint64_t)0ULL));
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                goto gm_lb81;
                            }
gm_lb82:;
                            gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 174, 5);
                        }
gm_lb81:;
                    }
gm_lb80:;
                    uint64_t t953 = gm_l69;
                    uint64_t t954 = (uint64_t)((uint64_t)t953 + (uint64_t)((uint64_t)1ULL));
                    gm_l69 = t954;
                }
            }
gm_lb79:;
            for (;;) {
                uint64_t t955 = gm_l69;
                uint64_t t956 = gm_l68;
                uint8_t t957 = (t955 < t956);
                if (!t957) {
                    goto gm_lb56;
                }
                {
                    {
                        {
                            uint64_t t958 = gm_l69;
                            gm_l70 = t958;
                            void * t959 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t960 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t961 = gm_l70;
                            if ((uintptr_t)t961 >= (uintptr_t)(t960)) gm_trap_index((uintptr_t)t961, t960, gm_src7svim2n95chf, 175, 16);
                            uint8_t t962 = GM_LD(uint8_t, (((uint8_t *)t959) + (uintptr_t)t961 * 1));
                            uint8_t t963 = (uint8_t)!t962;
                            if (t963) {
                                goto gm_lb58;
                            }
                            void * t964 = gm_l0;
                            void * t965 = GM_LD(void *, (((uint8_t *)t964) + 8));
                            uint64_t t966 = GM_LD(uint64_t, ((((uint8_t *)t964) + 8) + 8));
                            uint64_t t967 = gm_l70;
                            if ((uintptr_t)t967 >= (uintptr_t)(t966)) gm_trap_index((uintptr_t)t967, t966, gm_src7svim2n95chf, 176, 15);
                            void * t968 = (void *)(((uint8_t *)t965) + (uintptr_t)t967 * 112);
                            gm_l71 = t968;
                            uint64_t t969 = gm_l70;
                            uint8_t t970 = (t969 < ((uint64_t)8ULL));
                            if (t970) {
                                gm_closure t971 = gm_l67;
                                uint64_t t972 = gm_l70;
                                gm_b16_8 t973 = GM_LD(gm_b16_8, (((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t972 * 40));
                                gm_closure t974 = t971;
                                gm_node *ccx975 = t974.cx;
                                gm_node cn976; { gm_node *f = gm_find(cx, 587034433); if (f) { cn976 = *f; cn976.next = ccx975; ccx975 = &cn976; } }
                                void * t977 = t974.code;
                                gm_b0_1 t978;
                                if (GM_PTR_TAGGED(t977)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t977))(t973);
                                } else {
                                    t978 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t977)(t974.env, ccx975, NULL, t973);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t979 = gm_l67;
                                uint64_t t980 = gm_l70;
                                gm_b16_8 t981 = GM_LD(gm_b16_8, ((((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t980 * 40) + 16));
                                gm_closure t982 = t979;
                                gm_node *ccx983 = t982.cx;
                                gm_node cn984; { gm_node *f = gm_find(cx, 587034433); if (f) { cn984 = *f; cn984.next = ccx983; ccx983 = &cn984; } }
                                void * t985 = t982.code;
                                gm_b0_1 t986;
                                if (GM_PTR_TAGGED(t985)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t985))(t981);
                                } else {
                                    t986 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t985)(t982.env, ccx983, NULL, t981);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                            } else {
                                gm_closure t987 = gm_l67;
                                void * t988 = gm_l71;
                                void * t989 = GM_LD(void *, ((uint8_t *)t988));
                                uint64_t t990 = GM_LD(uint64_t, (((uint8_t *)t988) + 8));
                                uint64_t t991 = (uintptr_t)((uint64_t)1ULL);
                                uint64_t t992 = (uintptr_t)t990;
                                if (t991 > t992 || t992 > (uintptr_t)t990) gm_trap_slice(t991, t992, t990, gm_src7svim2n95chf, 182, 37);
                                uint64_t t993 = ((uintptr_t)t990) - (uintptr_t)((uint64_t)1ULL);
                                gm_b16_8 t994;
                                GM_ST(void *, (uint8_t *)&t994, (void *)(((uint8_t *)t989 + (uintptr_t)((uint64_t)1ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t994 + 8, (uintptr_t)(t993));
                                gm_tnpifv20irnph t995;
                                GM_ST(gm_b16_8, ((uint8_t *)&t995 + 0), t994);
                                gm_b16_8 t996 = gm_f_format_sdtql8r_sso7d0d((void *)NULL, cx, NULL, t995);
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_b16_8 t997 = GM_LD(gm_b16_8, ((uint8_t *)&t996));
                                gm_closure t998 = t987;
                                gm_node *ccx999 = t998.cx;
                                gm_node cn1000; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1000 = *f; cn1000.next = ccx999; ccx999 = &cn1000; } }
                                void * t1001 = t998.code;
                                gm_b0_1 t1002;
                                if (GM_PTR_TAGGED(t1001)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t1001))(t997);
                                } else {
                                    t1002 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t1001)(t998.env, ccx999, NULL, t997);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                                gm_closure t1003 = gm_l67;
                                gm_b16_8 t1004;
                                GM_ST(void *, (uint8_t *)&t1004, (void *)(gm_s288c9ppq3g1d));
                                GM_ST(uintptr_t, (uint8_t *)&t1004 + 8, (uintptr_t)(7));
                                gm_closure t1005 = t1003;
                                gm_node *ccx1006 = t1005.cx;
                                gm_node cn1007; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1007 = *f; cn1007.next = ccx1006; ccx1006 = &cn1007; } }
                                void * t1008 = t1005.code;
                                gm_b0_1 t1009;
                                if (GM_PTR_TAGGED(t1008)) {
                                    ((void (*)(gm_b16_8))GM_PTR_UNTAG(t1008))(t1004);
                                } else {
                                    t1009 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))t1008)(t1005.env, ccx1006, NULL, t1004);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll793;
                                }
                            }
                            gm_closure t1010 = gm_l66;
                            void * t1011 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t1012 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t1013 = gm_l70;
                            if ((uintptr_t)t1013 >= (uintptr_t)(t1012)) gm_trap_index((uintptr_t)t1013, t1012, gm_src7svim2n95chf, 185, 14);
                            uint64_t t1014 = GM_LD(uint64_t, (((uint8_t *)t1011) + (uintptr_t)t1013 * 8));
                            gm_closure t1015 = t1010;
                            gm_node *ccx1016 = t1015.cx;
                            gm_node cn1017; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1017 = *f; cn1017.next = ccx1016; ccx1016 = &cn1017; } }
                            void * t1018 = t1015.code;
                            gm_b0_1 t1019;
                            if (GM_PTR_TAGGED(t1018)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1018))(t1014);
                            } else {
                                t1019 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1018)(t1015.env, ccx1016, NULL, t1014);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1020 = gm_l66;
                            void * t1021 = gm_l71;
                            uint64_t t1022 = GM_LD(uint64_t, (((uint8_t *)t1021) + 56));
                            void * t1023 = gm_l71;
                            uint64_t t1024 = GM_LD(uint64_t, ((((uint8_t *)t1023) + 16) + 8));
                            uint64_t t1025 = (uint64_t)t1024;
                            uint64_t t1026 = (t1022 > t1025 ? t1022 : t1025);
                            gm_closure t1027 = t1020;
                            gm_node *ccx1028 = t1027.cx;
                            gm_node cn1029; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1029 = *f; cn1029.next = ccx1028; ccx1028 = &cn1029; } }
                            void * t1030 = t1027.code;
                            gm_b0_1 t1031;
                            if (GM_PTR_TAGGED(t1030)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1030))(t1026);
                            } else {
                                t1031 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1030)(t1027.env, ccx1028, NULL, t1026);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1032 = gm_l65;
                            void * t1033 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t1034 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint64_t t1035 = gm_l70;
                            if ((uintptr_t)t1035 >= (uintptr_t)(t1034)) gm_trap_index((uintptr_t)t1035, t1034, gm_src7svim2n95chf, 187, 14);
                            uint64_t t1036 = GM_LD(uint64_t, (((uint8_t *)t1033) + (uintptr_t)t1035 * 8));
                            gm_closure t1037 = t1032;
                            gm_node *ccx1038 = t1037.cx;
                            gm_node cn1039; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1039 = *f; cn1039.next = ccx1038; ccx1038 = &cn1039; } }
                            void * t1040 = t1037.code;
                            gm_b0_1 t1041;
                            if (GM_PTR_TAGGED(t1040)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1040))(t1036);
                            } else {
                                t1041 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1040)(t1037.env, ccx1038, NULL, t1036);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1042 = gm_l65;
                            void * t1043 = gm_l71;
                            uint64_t t1044 = GM_LD(uint64_t, (((uint8_t *)t1043) + 64));
                            uint32_t t1045 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t1044) & (((unsigned __int128)1 << 64) - 1)), 64);
                            uint64_t t1046 = (uint64_t)t1045;
                            gm_closure t1047 = t1042;
                            gm_node *ccx1048 = t1047.cx;
                            gm_node cn1049; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1049 = *f; cn1049.next = ccx1048; ccx1048 = &cn1049; } }
                            void * t1050 = t1047.code;
                            gm_b0_1 t1051;
                            if (GM_PTR_TAGGED(t1050)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1050))(t1046);
                            } else {
                                t1051 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1050)(t1047.env, ccx1048, NULL, t1046);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1052 = gm_l65;
                            void * t1053 = GM_LD(void *, ((uint8_t *)&F.l50));
                            uint64_t t1054 = GM_LD(uint64_t, (((uint8_t *)&F.l50) + 8));
                            uint64_t t1055 = gm_l70;
                            if ((uintptr_t)t1055 >= (uintptr_t)(t1054)) gm_trap_index((uintptr_t)t1055, t1054, gm_src7svim2n95chf, 189, 17);
                            uint64_t t1056 = GM_LD(uint64_t, (((uint8_t *)t1053) + (uintptr_t)t1055 * 8));
                            uint8_t t1057 = ((t1056 == ((uint64_t)0ULL)));
                            if (t1057) {
                                gm_l90 = ((uint64_t)0ULL);
                            } else {
                                void * t1058 = GM_LD(void *, ((uint8_t *)&gm_l49));
                                uint64_t t1059 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                                uint64_t t1060 = gm_l70;
                                if ((uintptr_t)t1060 >= (uintptr_t)(t1059)) gm_trap_index((uintptr_t)t1060, t1059, gm_src7svim2n95chf, 189, 41);
                                uint64_t t1061 = GM_LD(uint64_t, (((uint8_t *)t1058) + (uintptr_t)t1060 * 8));
                                gm_l90 = t1061;
                            }
                            uint64_t t1062 = gm_l90;
                            gm_closure t1063 = t1052;
                            gm_node *ccx1064 = t1063.cx;
                            gm_node cn1065; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1065 = *f; cn1065.next = ccx1064; ccx1064 = &cn1065; } }
                            void * t1066 = t1063.code;
                            gm_b0_1 t1067;
                            if (GM_PTR_TAGGED(t1066)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1066))(t1062);
                            } else {
                                t1067 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1066)(t1063.env, ccx1064, NULL, t1062);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1068 = gm_l65;
                            void * t1069 = GM_LD(void *, ((uint8_t *)&F.l50));
                            uint64_t t1070 = GM_LD(uint64_t, (((uint8_t *)&F.l50) + 8));
                            uint64_t t1071 = gm_l70;
                            if ((uintptr_t)t1071 >= (uintptr_t)(t1070)) gm_trap_index((uintptr_t)t1071, t1070, gm_src7svim2n95chf, 190, 14);
                            uint64_t t1072 = GM_LD(uint64_t, (((uint8_t *)t1069) + (uintptr_t)t1071 * 8));
                            gm_closure t1073 = t1068;
                            gm_node *ccx1074 = t1073.cx;
                            gm_node cn1075; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1075 = *f; cn1075.next = ccx1074; ccx1074 = &cn1075; } }
                            void * t1076 = t1073.code;
                            gm_b0_1 t1077;
                            if (GM_PTR_TAGGED(t1076)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1076))(t1072);
                            } else {
                                t1077 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1076)(t1073.env, ccx1074, NULL, t1072);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1078 = gm_l65;
                            uint64_t t1079 = gm_l70;
                            uint8_t t1080 = (t1079 < ((uint64_t)8ULL));
                            if (t1080) {
                                uint64_t t1081 = gm_l70;
                                uint32_t t1082 = GM_LD(uint32_t, ((((uint8_t *)gm_c3hrssuef1h) + (uintptr_t)t1081 * 40) + 32));
                                gm_l91 = t1082;
                            } else {
                                gm_l91 = ((uint32_t)33554432ULL);
                            }
                            uint32_t t1083 = gm_l91;
                            uint64_t t1084 = (uint64_t)t1083;
                            gm_closure t1085 = t1078;
                            gm_node *ccx1086 = t1085.cx;
                            gm_node cn1087; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1087 = *f; cn1087.next = ccx1086; ccx1086 = &cn1087; } }
                            void * t1088 = t1085.code;
                            gm_b0_1 t1089;
                            if (GM_PTR_TAGGED(t1088)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1088))(t1084);
                            } else {
                                t1089 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1088)(t1085.env, ccx1086, NULL, t1084);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1090 = gm_l65;
                            gm_closure t1091 = t1090;
                            gm_node *ccx1092 = t1091.cx;
                            gm_node cn1093; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1093 = *f; cn1093.next = ccx1092; ccx1092 = &cn1093; } }
                            void * t1094 = t1091.code;
                            gm_b0_1 t1095;
                            if (GM_PTR_TAGGED(t1094)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1094))(((uint64_t)0ULL));
                            } else {
                                t1095 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1094)(t1091.env, ccx1092, NULL, ((uint64_t)0ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1096 = gm_l65;
                            gm_closure t1097 = t1096;
                            gm_node *ccx1098 = t1097.cx;
                            gm_node cn1099; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1099 = *f; cn1099.next = ccx1098; ccx1098 = &cn1099; } }
                            void * t1100 = t1097.code;
                            gm_b0_1 t1101;
                            if (GM_PTR_TAGGED(t1100)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1100))(((uint64_t)0ULL));
                            } else {
                                t1101 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1100)(t1097.env, ccx1098, NULL, ((uint64_t)0ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            gm_closure t1102 = gm_l65;
                            gm_closure t1103 = t1102;
                            gm_node *ccx1104 = t1103.cx;
                            gm_node cn1105; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1105 = *f; cn1105.next = ccx1104; ccx1104 = &cn1105; } }
                            void * t1106 = t1103.code;
                            gm_b0_1 t1107;
                            if (GM_PTR_TAGGED(t1106)) {
                                ((void (*)(uint64_t))GM_PTR_UNTAG(t1106))(((uint64_t)0ULL));
                            } else {
                                t1107 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1106)(t1103.env, ccx1104, NULL, ((uint64_t)0ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll793;
                            }
                            goto gm_lb59;
                        }
gm_lb60:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 174, 5);
                    }
gm_lb59:;
                }
gm_lb58:;
                uint64_t t1108 = gm_l69;
                uint64_t t1109 = (uint64_t)((uint64_t)t1108 + (uint64_t)((uint64_t)1ULL));
                gm_l69 = t1109;
            }
        }
        goto gm_ls1110;
gm_ll793:;
        if (gm_unw.frame == &F.h && gm_unw.label == 10) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb56; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb58; }
        }
        goto gm_lad;
gm_ls1110:;
gm_lb56:;
    }
    {
        gm_closure t1111 = gm_l65;
        gm_closure t1112 = t1111;
        gm_node *ccx1113 = t1112.cx;
        gm_node cn1114; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1114 = *f; cn1114.next = ccx1113; ccx1113 = &cn1114; } }
        void * t1115 = t1112.code;
        gm_b0_1 t1116;
        if (GM_PTR_TAGGED(t1115)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1115))(((uint64_t)50ULL));
        } else {
            t1116 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1115)(t1112.env, ccx1113, NULL, ((uint64_t)50ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1117 = gm_l65;
        gm_closure t1118 = t1117;
        gm_node *ccx1119 = t1118.cx;
        gm_node cn1120; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1120 = *f; cn1120.next = ccx1119; ccx1119 = &cn1120; } }
        void * t1121 = t1118.code;
        gm_b0_1 t1122;
        if (GM_PTR_TAGGED(t1121)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1121))(((uint64_t)24ULL));
        } else {
            t1122 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1121)(t1118.env, ccx1119, NULL, ((uint64_t)24ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1123 = gm_l65;
        gm_closure t1124 = t1123;
        gm_node *ccx1125 = t1124.cx;
        gm_node cn1126; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1126 = *f; cn1126.next = ccx1125; ccx1125 = &cn1126; } }
        void * t1127 = t1124.code;
        gm_b0_1 t1128;
        if (GM_PTR_TAGGED(t1127)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1127))(((uint64_t)1ULL));
        } else {
            t1128 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1127)(t1124.env, ccx1125, NULL, ((uint64_t)1ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1129 = gm_l65;
        gm_closure t1130 = t1129;
        gm_node *ccx1131 = t1130.cx;
        gm_node cn1132; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1132 = *f; cn1132.next = ccx1131; ccx1131 = &cn1132; } }
        void * t1133 = t1130.code;
        gm_b0_1 t1134;
        if (GM_PTR_TAGGED(t1133)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1133))(((uint64_t)720896ULL));
        } else {
            t1134 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1133)(t1130.env, ccx1131, NULL, ((uint64_t)720896ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1135 = gm_l65;
        gm_closure t1136 = t1135;
        gm_node *ccx1137 = t1136.cx;
        gm_node cn1138; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1138 = *f; cn1138.next = ccx1137; ccx1137 = &cn1138; } }
        void * t1139 = t1136.code;
        gm_b0_1 t1140;
        if (GM_PTR_TAGGED(t1139)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1139))(((uint64_t)720896ULL));
        } else {
            t1140 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1139)(t1136.env, ccx1137, NULL, ((uint64_t)720896ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1141 = gm_l65;
        gm_closure t1142 = t1141;
        gm_node *ccx1143 = t1142.cx;
        gm_node cn1144; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1144 = *f; cn1144.next = ccx1143; ccx1143 = &cn1144; } }
        void * t1145 = t1142.code;
        gm_b0_1 t1146;
        if (GM_PTR_TAGGED(t1145)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1145))(((uint64_t)0ULL));
        } else {
            t1146 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1145)(t1142.env, ccx1143, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1147 = gm_l65;
        gm_closure t1148 = t1147;
        gm_node *ccx1149 = t1148.cx;
        gm_node cn1150; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1150 = *f; cn1150.next = ccx1149; ccx1149 = &cn1150; } }
        void * t1151 = t1148.code;
        gm_b0_1 t1152;
        if (GM_PTR_TAGGED(t1151)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1151))(((uint64_t)2ULL));
        } else {
            t1152 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1151)(t1148.env, ccx1149, NULL, ((uint64_t)2ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1153 = gm_l65;
        gm_closure t1154 = t1153;
        gm_node *ccx1155 = t1154.cx;
        gm_node cn1156; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1156 = *f; cn1156.next = ccx1155; ccx1155 = &cn1156; } }
        void * t1157 = t1154.code;
        gm_b0_1 t1158;
        if (GM_PTR_TAGGED(t1157)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1157))(((uint64_t)24ULL));
        } else {
            t1158 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1157)(t1154.env, ccx1155, NULL, ((uint64_t)24ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1159 = gm_l65;
        uint64_t t1160 = gm_l63;
        gm_closure t1161 = t1159;
        gm_node *ccx1162 = t1161.cx;
        gm_node cn1163; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1163 = *f; cn1163.next = ccx1162; ccx1162 = &cn1163; } }
        void * t1164 = t1161.code;
        gm_b0_1 t1165;
        if (GM_PTR_TAGGED(t1164)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1164))(t1160);
        } else {
            t1165 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1164)(t1161.env, ccx1162, NULL, t1160);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1166 = gm_l65;
        uint32_t t1167 = gm_l38;
        uint64_t t1168 = (uint64_t)t1167;
        gm_closure t1169 = t1166;
        gm_node *ccx1170 = t1169.cx;
        gm_node cn1171; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1171 = *f; cn1171.next = ccx1170; ccx1170 = &cn1171; } }
        void * t1172 = t1169.code;
        gm_b0_1 t1173;
        if (GM_PTR_TAGGED(t1172)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1172))(t1168);
        } else {
            t1173 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1172)(t1169.env, ccx1170, NULL, t1168);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1174 = gm_l65;
        uint64_t t1175 = gm_l63;
        uint64_t t1176 = GM_LD(uint64_t, (((uint8_t *)&F.l34) + 8));
        uint64_t t1177 = (uint64_t)t1176;
        uint64_t r1178; bool o1179 = __builtin_add_overflow(t1175, t1177, &r1178);
        if (o1179) gm_trap("integer overflow in `+`", gm_src7svim2n95chf, 208, 10);
        uint64_t t1180 = r1178;
        gm_closure t1181 = t1174;
        gm_node *ccx1182 = t1181.cx;
        gm_node cn1183; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1183 = *f; cn1183.next = ccx1182; ccx1182 = &cn1183; } }
        void * t1184 = t1181.code;
        gm_b0_1 t1185;
        if (GM_PTR_TAGGED(t1184)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1184))(t1180);
        } else {
            t1185 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1184)(t1181.env, ccx1182, NULL, t1180);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1186 = gm_l65;
        uint64_t t1187 = GM_LD(uint64_t, (((uint8_t *)&F.l35) + 8));
        uint64_t t1188 = (uint64_t)t1187;
        gm_closure t1189 = t1186;
        gm_node *ccx1190 = t1189.cx;
        gm_node cn1191; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1191 = *f; cn1191.next = ccx1190; ccx1190 = &cn1191; } }
        void * t1192 = t1189.code;
        gm_b0_1 t1193;
        if (GM_PTR_TAGGED(t1192)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1192))(t1188);
        } else {
            t1193 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1192)(t1189.env, ccx1190, NULL, t1188);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1194 = gm_l65;
        gm_closure t1195 = t1194;
        gm_node *ccx1196 = t1195.cx;
        gm_node cn1197; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1197 = *f; cn1197.next = ccx1196; ccx1196 = &cn1197; } }
        void * t1198 = t1195.code;
        gm_b0_1 t1199;
        if (GM_PTR_TAGGED(t1198)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1198))(((uint64_t)11ULL));
        } else {
            t1199 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1198)(t1195.env, ccx1196, NULL, ((uint64_t)11ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1200 = gm_l65;
        gm_closure t1201 = t1200;
        gm_node *ccx1202 = t1201.cx;
        gm_node cn1203; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1203 = *f; cn1203.next = ccx1202; ccx1202 = &cn1203; } }
        void * t1204 = t1201.code;
        gm_b0_1 t1205;
        if (GM_PTR_TAGGED(t1204)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1204))(((uint64_t)80ULL));
        } else {
            t1205 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1204)(t1201.env, ccx1202, NULL, ((uint64_t)80ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1206 = gm_l65;
        gm_closure t1207 = t1206;
        gm_node *ccx1208 = t1207.cx;
        gm_node cn1209; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1209 = *f; cn1209.next = ccx1208; ccx1208 = &cn1209; } }
        void * t1210 = t1207.code;
        gm_b0_1 t1211;
        if (GM_PTR_TAGGED(t1210)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1210))(((uint64_t)0ULL));
        } else {
            t1211 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1210)(t1207.env, ccx1208, NULL, ((uint64_t)0ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1212 = gm_l65;
        uint32_t t1213 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint64_t t1214 = (uint64_t)t1213;
        gm_closure t1215 = t1212;
        gm_node *ccx1216 = t1215.cx;
        gm_node cn1217; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1217 = *f; cn1217.next = ccx1216; ccx1216 = &cn1217; } }
        void * t1218 = t1215.code;
        gm_b0_1 t1219;
        if (GM_PTR_TAGGED(t1218)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1218))(t1214);
        } else {
            t1219 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1218)(t1215.env, ccx1216, NULL, t1214);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1220 = gm_l65;
        uint32_t t1221 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint64_t t1222 = (uint64_t)t1221;
        gm_closure t1223 = t1220;
        gm_node *ccx1224 = t1223.cx;
        gm_node cn1225; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1225 = *f; cn1225.next = ccx1224; ccx1224 = &cn1225; } }
        void * t1226 = t1223.code;
        gm_b0_1 t1227;
        if (GM_PTR_TAGGED(t1226)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1226))(t1222);
        } else {
            t1227 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1226)(t1223.env, ccx1224, NULL, t1222);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1228 = gm_l65;
        uint32_t t1229 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)1ULL) * 4));
        uint32_t t1230 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint32_t x1233 = t1229;
        uint32_t r1231 = (uint32_t)(x1233 - t1230); bool o1232 = r1231 > x1233;
        if (o1232) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 216, 14);
        uint32_t t1234 = r1231;
        uint64_t t1235 = (uint64_t)t1234;
        gm_closure t1236 = t1228;
        gm_node *ccx1237 = t1236.cx;
        gm_node cn1238; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1238 = *f; cn1238.next = ccx1237; ccx1237 = &cn1238; } }
        void * t1239 = t1236.code;
        gm_b0_1 t1240;
        if (GM_PTR_TAGGED(t1239)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1239))(t1235);
        } else {
            t1240 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1239)(t1236.env, ccx1237, NULL, t1235);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1241 = gm_l65;
        uint32_t t1242 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)1ULL) * 4));
        uint64_t t1243 = (uint64_t)t1242;
        gm_closure t1244 = t1241;
        gm_node *ccx1245 = t1244.cx;
        gm_node cn1246; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1246 = *f; cn1246.next = ccx1245; ccx1245 = &cn1246; } }
        void * t1247 = t1244.code;
        gm_b0_1 t1248;
        if (GM_PTR_TAGGED(t1247)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1247))(t1243);
        } else {
            t1248 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1247)(t1244.env, ccx1245, NULL, t1243);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t1249 = gm_l65;
        uint32_t t1250 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)2ULL) * 4));
        uint32_t t1251 = GM_LD(uint32_t, (((uint8_t *)&gm_l39) + (uintptr_t)((uint64_t)1ULL) * 4));
        uint32_t x1254 = t1250;
        uint32_t r1252 = (uint32_t)(x1254 - t1251); bool o1253 = r1252 > x1254;
        if (o1253) gm_trap("integer overflow in `-`", gm_src7svim2n95chf, 218, 14);
        uint32_t t1255 = r1252;
        uint64_t t1256 = (uint64_t)t1255;
        gm_closure t1257 = t1249;
        gm_node *ccx1258 = t1257.cx;
        gm_node cn1259; { gm_node *f = gm_find(cx, 587034433); if (f) { cn1259 = *f; cn1259.next = ccx1258; ccx1258 = &cn1259; } }
        void * t1260 = t1257.code;
        gm_b0_1 t1261;
        if (GM_PTR_TAGGED(t1260)) {
            ((void (*)(uint64_t))GM_PTR_UNTAG(t1260))(t1256);
        } else {
            t1261 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t1260)(t1257.env, ccx1258, NULL, t1256);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1262 = (void *)((uint8_t *)&F.l64);
        gm_b0_1 t1263 = gm_f_pad_bqroem3_sso7d0d((void *)NULL, cx, NULL, t1262, ((uint64_t)48ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t1264 = (void *)((uint8_t *)&F.l64);
        gm_b0_1 t1265 = gm_f_pad_to_jsqssjv_sso7d0d((void *)NULL, cx, NULL, t1264, ((uint64_t)16ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t1266 = GM_LD(uint64_t, (((uint8_t *)&F.l64) + 8));
        uint64_t t1267 = (uint64_t)t1266;
        uint64_t t1268 = gm_l19;
        uint8_t t1269 = ((t1267 == t1268));
        gm_f_insist_vokri9m(t1269);
        gm_l73 = ((uint64_t)0ULL);
        uint64_t t1270 = gm_l2;
        gm_l72 = t1270;
        {
            for (;;) {
                uint64_t t1272 = gm_l73;
                uint64_t t1273 = gm_l72;
                uint8_t t1274 = (t1272 < t1273);
                if (!t1274) {
                    goto gm_lb61;
                }
                {
                    {
                        {
                            uint64_t t1275 = gm_l73;
                            gm_l74 = t1275;
                            uint64_t t1276 = gm_l74;
                            uint8_t t1277 = gm_f_is_zero_o0op2en(t1276);
                            if (gm_unw.kind) {
                                goto gm_ll1271;
                            }
                            if (t1277) {
                                goto gm_lb63;
                            }
                            {
                                for (;;) {
                                    uint64_t t1279 = GM_LD(uint64_t, (((uint8_t *)&F.l64) + 8));
                                    uint64_t t1280 = (uint64_t)t1279;
                                    void * t1281 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                    uint64_t t1282 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint64_t t1283 = gm_l74;
                                    if ((uintptr_t)t1283 >= (uintptr_t)(t1282)) gm_trap_index((uintptr_t)t1283, t1282, gm_src7svim2n95chf, 224, 30);
                                    uint64_t t1284 = GM_LD(uint64_t, (((uint8_t *)t1281) + (uintptr_t)t1283 * 8));
                                    uint8_t t1285 = (t1280 < t1284);
                                    if (!t1285) {
                                        goto gm_lb66;
                                    }
                                    {
                                        void * t1286 = (void *)((uint8_t *)&F.l64);
                                        gm_b0_1 t1287 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t1286, ((uint8_t)0ULL));
                                        if (gm_unw.kind) {
                                            goto gm_ll1278;
                                        }
                                    }
gm_lb68:;
                                }
                            }
                            goto gm_ls1288;
gm_ll1278:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 12) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb66; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb68; }
                            }
                            goto gm_ll1271;
gm_ls1288:;
gm_lb66:;
                            void * t1289 = (void *)((uint8_t *)&F.l64);
                            void * t1290 = gm_l0;
                            void * t1291 = GM_LD(void *, (((uint8_t *)t1290) + 8));
                            uint64_t t1292 = GM_LD(uint64_t, ((((uint8_t *)t1290) + 8) + 8));
                            uint64_t t1293 = gm_l74;
                            if ((uintptr_t)t1293 >= (uintptr_t)(t1292)) gm_trap_index((uintptr_t)t1293, t1292, gm_src7svim2n95chf, 225, 20);
                            gm_b16_8 t1294 = GM_LD(gm_b16_8, ((((uint8_t *)t1291) + (uintptr_t)t1293 * 112) + 16));
                            gm_b16_8 t1295 = GM_LD(gm_b16_8, ((uint8_t *)&t1294));
                            gm_b0_1 t1296 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t1289, t1295);
                            if (gm_unw.kind) {
                                goto gm_ll1271;
                            }
                            goto gm_lb64;
                        }
gm_lb65:;
                        gm_trap("no match arm matched the scrutinee", gm_src7svim2n95chf, 222, 5);
                    }
gm_lb64:;
                }
gm_lb63:;
                uint64_t t1297 = gm_l73;
                uint64_t t1298 = (uint64_t)((uint64_t)t1297 + (uint64_t)((uint64_t)1ULL));
                gm_l73 = t1298;
            }
        }
        goto gm_ls1299;
gm_ll1271:;
        if (gm_unw.frame == &F.h && gm_unw.label == 11) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb61; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb63; }
        }
        goto gm_lad;
gm_ls1299:;
gm_lb61:;
        void * t1300 = (void *)((uint8_t *)&F.l64);
        gm_b0_1 t1301 = gm_f_pad_to_jsqssjv_sso7d0d((void *)NULL, cx, NULL, t1300, ((uint64_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1302 = (void *)((uint8_t *)&F.l64);
        gm_b16_8 t1303 = GM_LD(gm_b16_8, ((uint8_t *)&F.l48));
        gm_b16_8 t1304 = GM_LD(gm_b16_8, ((uint8_t *)&t1303));
        gm_b0_1 t1305 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t1302, t1304);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1306 = (void *)((uint8_t *)&F.l64);
        gm_b16_8 t1307 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
        gm_b16_8 t1308 = GM_LD(gm_b16_8, ((uint8_t *)&t1307));
        gm_b0_1 t1309 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t1306, t1308);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1310 = (void *)((uint8_t *)&F.l64);
        gm_b16_8 t1311 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
        gm_b16_8 t1312 = GM_LD(gm_b16_8, ((uint8_t *)&t1311));
        gm_b0_1 t1313 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t1310, t1312);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l64), 40);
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
