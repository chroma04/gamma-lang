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
typedef struct gm_cs9ufftihtbpo2 { uint32_t f0; uint32_t f1; } gm_cs9ufftihtbpo2;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
_Static_assert(sizeof(gm_cs9ufftihtbpo2) == 8 && _Alignof(gm_cs9ufftihtbpo2) == 4 && offsetof(gm_cs9ufftihtbpo2, f0) == 0 && offsetof(gm_cs9ufftihtbpo2, f1) == 4, "layout of `LineCol`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; uint64_t f5; } gm_t0n038639lfeq;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; uint64_t f2; uint8_t f3; uint8_t f4; uint8_t f5; uint8_t f6; uint8_t pe[4]; } gm_t0o0svomecjg6;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { uint32_t f0; uint32_t f1; gm_b16_8 f2; } gm_t2s5j3n0guq0t;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint32_t f2; uint8_t pe[4]; } gm_t5g5vgung6h6s;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { unsigned __int128 f0; gm_b16_8 f1; } gm_tbksoa7ugg60j;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint32_t f2; uint8_t pe[4]; } gm_td7tfovebirdn;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_b16_8 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_tdgfduqjheqdm;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; } gm_thognv9odov03;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint32_t f2; uint32_t f3; } gm_thrm96fhhdpt5;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_tl4mjim8icrii;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[12]; unsigned __int128 f1; } gm_tl5jbgvjjt15g;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint64_t f2; } gm_tnib7jap7lsbh;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; gm_t88rcucg1b7uk f3; uint8_t p4[4]; gm_b16_8 f4; uint32_t f5; uint8_t p6[4]; gm_b16_8 f6; uint32_t f7; uint32_t f8; } gm_tnqqhluv9c9pn;
typedef struct { gm_b16_8 f0; uint32_t f1; uint8_t pe[4]; } gm_tommf4j9upomc;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; } gm_tpfol4ocdvoij;
typedef struct { uint64_t f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_tqf6mlug120km;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint32_t f2; uint8_t p3[4]; gm_b16_8 f3; } gm_tvi24gafvcime;
_Static_assert(sizeof(gm_t0n038639lfeq) == 80 && _Alignof(gm_t0n038639lfeq) == 8 && offsetof(gm_t0n038639lfeq, f0) == 0 && offsetof(gm_t0n038639lfeq, f1) == 8 && offsetof(gm_t0n038639lfeq, f2) == 24 && offsetof(gm_t0n038639lfeq, f3) == 40 && offsetof(gm_t0n038639lfeq, f4) == 56 && offsetof(gm_t0n038639lfeq, f5) == 72, "layout of `(u32, string, string, string, string, u64)`");
_Static_assert(sizeof(gm_t0o0svomecjg6) == 32 && _Alignof(gm_t0o0svomecjg6) == 8 && offsetof(gm_t0o0svomecjg6, f0) == 0 && offsetof(gm_t0o0svomecjg6, f1) == 8 && offsetof(gm_t0o0svomecjg6, f2) == 16 && offsetof(gm_t0o0svomecjg6, f3) == 24 && offsetof(gm_t0o0svomecjg6, f4) == 25 && offsetof(gm_t0o0svomecjg6, f5) == 26 && offsetof(gm_t0o0svomecjg6, f6) == 27, "layout of `Local`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t2s5j3n0guq0t) == 24 && _Alignof(gm_t2s5j3n0guq0t) == 8 && offsetof(gm_t2s5j3n0guq0t, f0) == 0 && offsetof(gm_t2s5j3n0guq0t, f1) == 4 && offsetof(gm_t2s5j3n0guq0t, f2) == 8, "layout of `(u32, u32, string)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t5g5vgung6h6s) == 32 && _Alignof(gm_t5g5vgung6h6s) == 8 && offsetof(gm_t5g5vgung6h6s, f0) == 0 && offsetof(gm_t5g5vgung6h6s, f1) == 8 && offsetof(gm_t5g5vgung6h6s, f2) == 24, "layout of `(u32, []u8, u32)`");
typedef struct { void * f0; void * f1; gm_trqfvmjtt4sij f2; } gm_t5sh07q4kf0de;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tfbnciphf3261 v1; gm_tl5jbgvjjt15g v2; gm_t88rcucg1b7uk v3; gm_t88rcucg1b7uk v4; } f1; } gm_t7b7esi3n9r90;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_te9hrk0u35rev v0; gm_te9hrk0u35rev v1; uint32_t v2; } f1; } gm_t7pnmbsgd9mnq;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbksoa7ugg60j) == 32 && _Alignof(gm_tbksoa7ugg60j) == 16 && offsetof(gm_tbksoa7ugg60j, f0) == 0 && offsetof(gm_tbksoa7ugg60j, f1) == 16, "layout of `(u128, string)`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { uint64_t f0; gm_t0o0svomecjg6 f1; } gm_tcc60o56o5n9g;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
_Static_assert(sizeof(gm_td7tfovebirdn) == 40 && _Alignof(gm_td7tfovebirdn) == 8 && offsetof(gm_td7tfovebirdn, f0) == 0 && offsetof(gm_td7tfovebirdn, f1) == 16 && offsetof(gm_td7tfovebirdn, f2) == 32, "layout of `([]u8, string, u32)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tdgfduqjheqdm) == 64 && _Alignof(gm_tdgfduqjheqdm) == 8 && offsetof(gm_tdgfduqjheqdm, f0) == 0 && offsetof(gm_tdgfduqjheqdm, f1) == 8 && offsetof(gm_tdgfduqjheqdm, f2) == 24 && offsetof(gm_tdgfduqjheqdm, f3) == 40 && offsetof(gm_tdgfduqjheqdm, f4) == 48 && offsetof(gm_tdgfduqjheqdm, f5) == 56, "layout of `FnDef`");
typedef struct { gm_tdgfduqjheqdm f0; uint8_t f1; uint8_t pe[7]; } gm_tdn4erebgflsv;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_thognv9odov03) == 40 && _Alignof(gm_thognv9odov03) == 8 && offsetof(gm_thognv9odov03, f0) == 0 && offsetof(gm_thognv9odov03, f1) == 8 && offsetof(gm_thognv9odov03, f2) == 24, "layout of `ForeignFn`");
_Static_assert(sizeof(gm_thrm96fhhdpt5) == 40 && _Alignof(gm_thrm96fhhdpt5) == 8 && offsetof(gm_thrm96fhhdpt5, f0) == 0 && offsetof(gm_thrm96fhhdpt5, f1) == 16 && offsetof(gm_thrm96fhhdpt5, f2) == 32 && offsetof(gm_thrm96fhhdpt5, f3) == 36, "layout of `(string, string, u32, u32)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_trqfvmjtt4sij f1; uint8_t f2; uint8_t pe[7]; } gm_tl1d56p42ehrq;
_Static_assert(sizeof(gm_tl4mjim8icrii) == 56 && _Alignof(gm_tl4mjim8icrii) == 8 && offsetof(gm_tl4mjim8icrii, f0) == 0 && offsetof(gm_tl4mjim8icrii, f1) == 8 && offsetof(gm_tl4mjim8icrii, f2) == 24 && offsetof(gm_tl4mjim8icrii, f3) == 40, "layout of `(u32, string, string, string)`");
_Static_assert(sizeof(gm_tl5jbgvjjt15g) == 32 && _Alignof(gm_tl5jbgvjjt15g) == 16 && offsetof(gm_tl5jbgvjjt15g, f0) == 0 && offsetof(gm_tl5jbgvjjt15g, f1) == 16, "layout of `(ty: Ty, bits: u128)`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnib7jap7lsbh) == 32 && _Alignof(gm_tnib7jap7lsbh) == 8 && offsetof(gm_tnib7jap7lsbh, f0) == 0 && offsetof(gm_tnib7jap7lsbh, f1) == 8 && offsetof(gm_tnib7jap7lsbh, f2) == 24, "layout of `(u32, string, usize)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tnqqhluv9c9pn) == 96 && _Alignof(gm_tnqqhluv9c9pn) == 8 && offsetof(gm_tnqqhluv9c9pn, f0) == 0 && offsetof(gm_tnqqhluv9c9pn, f1) == 8 && offsetof(gm_tnqqhluv9c9pn, f2) == 24 && offsetof(gm_tnqqhluv9c9pn, f3) == 40 && offsetof(gm_tnqqhluv9c9pn, f4) == 48 && offsetof(gm_tnqqhluv9c9pn, f5) == 64 && offsetof(gm_tnqqhluv9c9pn, f6) == 72 && offsetof(gm_tnqqhluv9c9pn, f7) == 88 && offsetof(gm_tnqqhluv9c9pn, f8) == 92, "layout of `Func`");
_Static_assert(sizeof(gm_tommf4j9upomc) == 24 && _Alignof(gm_tommf4j9upomc) == 8 && offsetof(gm_tommf4j9upomc, f0) == 0 && offsetof(gm_tommf4j9upomc, f1) == 16, "layout of `(string, u32)`");
_Static_assert(sizeof(gm_tpfol4ocdvoij) == 32 && _Alignof(gm_tpfol4ocdvoij) == 8 && offsetof(gm_tpfol4ocdvoij, f0) == 0 && offsetof(gm_tpfol4ocdvoij, f1) == 16 && offsetof(gm_tpfol4ocdvoij, f2) == 28, "layout of `(name: string, span: Span, ty: Ty)`");
_Static_assert(sizeof(gm_tqf6mlug120km) == 56 && _Alignof(gm_tqf6mlug120km) == 8 && offsetof(gm_tqf6mlug120km, f0) == 0 && offsetof(gm_tqf6mlug120km, f1) == 8 && offsetof(gm_tqf6mlug120km, f2) == 24 && offsetof(gm_tqf6mlug120km, f3) == 40, "layout of `(u64, string, string, string)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; uint64_t v2; gm_tpfol4ocdvoij v3; uint32_t v4; } f1; } gm_tu78tssgij60g;
_Static_assert(sizeof(gm_tvi24gafvcime) == 48 && _Alignof(gm_tvi24gafvcime) == 8 && offsetof(gm_tvi24gafvcime, f0) == 0 && offsetof(gm_tvi24gafvcime, f1) == 8 && offsetof(gm_tvi24gafvcime, f2) == 24 && offsetof(gm_tvi24gafvcime, f3) == 32, "layout of `(u32, string, u32, string)`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { gm_t7b7esi3n9r90 f0; uint64_t f1; uint8_t pe[8]; } gm_t592joge1j4uv;
_Static_assert(sizeof(gm_t5sh07q4kf0de) == 56 && _Alignof(gm_t5sh07q4kf0de) == 8 && offsetof(gm_t5sh07q4kf0de, f0) == 0 && offsetof(gm_t5sh07q4kf0de, f1) == 8 && offsetof(gm_t5sh07q4kf0de, f2) == 16, "layout of `Dumper`");
_Static_assert(sizeof(gm_t7b7esi3n9r90) == 48 && _Alignof(gm_t7b7esi3n9r90) == 16 && offsetof(gm_t7b7esi3n9r90, f0) == 0 && offsetof(gm_t7b7esi3n9r90, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_t7pnmbsgd9mnq) == 16 && _Alignof(gm_t7pnmbsgd9mnq) == 4 && offsetof(gm_t7pnmbsgd9mnq, f0) == 0 && offsetof(gm_t7pnmbsgd9mnq, f1) == 4, "layout of `Exit`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t419mo45g7j0a v0; gm_t7b7esi3n9r90 v1; } f1; } gm_t9i04n6j2d1gi;
_Static_assert(sizeof(gm_tcc60o56o5n9g) == 40 && _Alignof(gm_tcc60o56o5n9g) == 8 && offsetof(gm_tcc60o56o5n9g, f0) == 0 && offsetof(gm_tcc60o56o5n9g, f1) == 8, "layout of `(usize, Local)`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdn4erebgflsv) == 72 && _Alignof(gm_tdn4erebgflsv) == 8 && offsetof(gm_tdn4erebgflsv, f0) == 0 && offsetof(gm_tdn4erebgflsv, f1) == 64, "layout of `?FnDef`");
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; } gm_tf4lk4crue8vt;
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t pe[15]; } gm_tf8kfhcnval78;
_Static_assert(sizeof(gm_tl1d56p42ehrq) == 56 && _Alignof(gm_tl1d56p42ehrq) == 8 && offsetof(gm_tl1d56p42ehrq, f0) == 0 && offsetof(gm_tl1d56p42ehrq, f1) == 8 && offsetof(gm_tl1d56p42ehrq, f2) == 48, "layout of `Ctx`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
typedef struct { gm_tu78tssgij60g f0; gm_b16_8 f1; } gm_tlg23kb3oj23s;
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_t7b7esi3n9r90 v1; gm_t419mo45g7j0a v2; } f1; } gm_tllthq21h2f0k;
typedef struct { gm_b16_8 f0; gm_t7b7esi3n9r90 f1; } gm_tmvmieab1acso;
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
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_def_of_m512sbu {
    gm_frame h;
    gm_tdgfduqjheqdm l2; /* d */
    gm_tdgfduqjheqdm ret;
};
struct gm_fr_dump_rltqf78 {
    gm_frame h;
    gm_t5sh07q4kf0de l3; /* d */
    gm_trqfvmjtt4sij l9; /* flags */
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
};
struct gm_fr_fn_6m24s4d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_j96r63t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_label_ja5uug4 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* args */
    gm_b16_8 ret;
};
struct gm_fr_fn_nalpcer {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_s77gu7j {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_format_0sm7c7q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_0vh5g5l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_2hgrcac {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_2tksaor {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_3h3k9ia {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4et3gfp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4haa7ls {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4u5pn9e {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5au36p4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5lfjq97 {
    gm_frame h;
    gm_tvi24gafvcime l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_6qhthtg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8f57er0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8k3m4s1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_99io0r6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9ebsfc3 {
    gm_frame h;
    gm_t0n038639lfeq l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_9nnk75h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_a4nv9mc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_abb68p1 {
    gm_frame h;
    gm_thognv9odov03 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_afn1q7g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_arud364 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bgiqljr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c1s3684 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_c243onv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e07dbdl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_f08d6jk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_g1pn8gj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_g4q14du {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_galn15q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gg47eje {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h5udufq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_heagbs6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hlmlmgc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hsf8arh {
    gm_frame h;
    gm_td7tfovebirdn l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_imckojo {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_jfcdorv {
    gm_frame h;
    gm_thognv9odov03 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_k1rcmf9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_kq06pfl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lflgtrt {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_licpkoa {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lpm1a8i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_nh1dr9b {
    gm_frame h;
    gm_tl4mjim8icrii l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_nhi54ho {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_nupuv5d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ogqcjkh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ok8ir0s {
    gm_frame h;
    gm_thognv9odov03 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_p0ke1h1 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_pcmnhpk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pcosh30 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pv2p696 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_qh5v7ts {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_qpj4o1j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_r0d2n0q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rhm3cfu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rkfea7p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_robgc2p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_roe99uk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tdch9ms {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tg0ovl2 {
    gm_frame h;
    gm_thognv9odov03 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_tk8o0km {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tpmhii2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_uorsmi5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_v73fu0j {
    gm_frame h;
    gm_thrm96fhhdpt5 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_v84i07q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vat6sqo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vc1g1tv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vgm98fs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vpku6cq {
    gm_frame h;
    gm_tqf6mlug120km l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_generic_context_46gdt1q {
    gm_frame h;
    uint8_t l3; /* found */
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_line_8gurres {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lowerable_fns_9bu7hpv {
    gm_frame h;
    void * l0; /* s */
    gm_trqfvmjtt4sij l1; /* order */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_program_dump_1hbikmr {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* order */
    gm_tl1d56p42ehrq l3; /* cx */
    gm_trqfvmjtt4sij l4; /* out */
    gm_tnqqhluv9c9pn l8; /* func */
    gm_b16_8 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_show_8uijkbs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_callee_ffhojsa {
    gm_frame h;
    gm_tllthq21h2f0k l1; /* c */
    gm_t7b7esi3n9r90 l3; /* v */
    gm_b16_8 ret;
};
struct gm_fr_show_dst_vs28tpj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_inst_j4dg8sn {
    gm_frame h;
    gm_t7b7esi3n9r90 l4; /* v */
    gm_tlg23kb3oj23s l6; /* p */
    gm_tlg23kb3oj23s l8; /* p */
    gm_t7b7esi3n9r90 l11; /* a */
    gm_t7b7esi3n9r90 l12; /* b */
    gm_t7b7esi3n9r90 l15; /* a */
    gm_t7b7esi3n9r90 l18; /* a */
    gm_t7b7esi3n9r90 l19; /* b */
    gm_t7b7esi3n9r90 l22; /* v */
    gm_tllthq21h2f0k l27; /* c */
    gm_tf8kfhcnval78 l33; /* payload */
    gm_t7b7esi3n9r90 l34; /* x */
    gm_tf8kfhcnval78 l38; /* v */
    gm_t7b7esi3n9r90 l39; /* x */
    gm_tlg23kb3oj23s l49; /* p */
    gm_tlg23kb3oj23s l52; /* p */
    gm_tlg23kb3oj23s l54; /* p */
    gm_t7b7esi3n9r90 l55; /* v */
    gm_tkj0hg83g38nr l56; /* c */
    gm_t7b7esi3n9r90 l57; /* index */
    gm_t7b7esi3n9r90 l58; /* len */
    gm_t7b7esi3n9r90 l59; /* lo */
    gm_t7b7esi3n9r90 l60; /* hi */
    gm_tf8kfhcnval78 l61; /* len */
    gm_t7b7esi3n9r90 l63; /* x */
    gm_t7b7esi3n9r90 l65; /* present */
    gm_tlg23kb3oj23s l66; /* p */
    gm_t7b7esi3n9r90 l72; /* v */
    gm_t7b7esi3n9r90 l74; /* ptr */
    gm_t7b7esi3n9r90 l75; /* lo */
    gm_t7b7esi3n9r90 l76; /* hi */
    gm_t9i04n6j2d1gi l79; /* sink */
    gm_tf8kfhcnval78 l82; /* table */
    gm_t7b7esi3n9r90 l85; /* v */
    gm_t7b7esi3n9r90 l87; /* t */
    gm_t7b7esi3n9r90 l93; /* c */
    gm_t7b7esi3n9r90 l97; /* c */
    gm_tf8kfhcnval78 l100; /* v */
    gm_t7b7esi3n9r90 l101; /* x */
    gm_t7b7esi3n9r90 l104; /* v */
    gm_t7b7esi3n9r90 l112; /* a */
    gm_t7b7esi3n9r90 l113; /* b */
    gm_t7b7esi3n9r90 l115; /* a */
    gm_t7b7esi3n9r90 l118; /* a */
    gm_t7b7esi3n9r90 l120; /* b */
    gm_tf8kfhcnval78 l121; /* v */
    gm_t7b7esi3n9r90 l122; /* x */
    gm_tf8kfhcnval78 l127; /* on */
    gm_t7b7esi3n9r90 l129; /* x */
    gm_tkgci6o4gktbf l131; /* h */
    gm_t7b7esi3n9r90 l134; /* v */
    gm_t7b7esi3n9r90 l136; /* v */
    gm_tf8kfhcnval78 l138; /* v */
    gm_t7b7esi3n9r90 l139; /* x */
    gm_t7b7esi3n9r90 l145; /* k */
    gm_t7b7esi3n9r90 l146; /* v */
    gm_t7b7esi3n9r90 l147; /* k */
    gm_b0_1 ret;
};
struct gm_fr_show_insts_86phh1q {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_show_place_ht45c98 {
    gm_frame h;
    gm_tlg23kb3oj23s l1; /* p */
    gm_trqfvmjtt4sij l2; /* out */
    gm_tfqmtuprvunod l11; /* x */
    gm_t7b7esi3n9r90 l14; /* index */
    gm_t7b7esi3n9r90 l16; /* index */
    gm_b16_8 ret;
};
struct gm_fr_show_ref_aqt1t7c {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_show_value_g919i5b {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* v */
    gm_b16_8 ret;
};
struct gm_fr_show_values_be05laq {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* parts */
    gm_t7b7esi3n9r90 l5; /* v */
    gm_b16_8 ret;
};
struct gm_fr_sort_by_egbtonb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_target_text_jvnuvio {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_tir_kind_fqqhk25 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_verify_i7mfe5h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_visit_terhk74 {
    gm_frame h;
    gm_closure l1; /* f */
    gm_b0_1 ret;
};
struct gm_fr_write_52ekj3o {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_693n145 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_d3hp9b9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_hnel48u {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_i1q1ngf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_kdohjha {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_mbtlbvg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_otifoq9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_qsbquo0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_rt0ssbo {
    gm_frame h;
    void * l0; /* l */
    gm_b0_1 ret;
};
struct gm_fr_write_tc1t5b3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_tgsrgjk {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void gm_f_context_l4fgtfp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_context_l4fgtfp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_def_of_m512sbu(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_dump_rltqf78(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_dump_rltqf78_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_6m24s4d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_j96r63t(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_label_ja5uug4(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_label_ja5uug4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_nalpcer(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_fn_s77gu7j(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sm7c7q(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sm7c7q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0vh5g5l(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0vh5g5l_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2eptqlp(void *env, gm_node *cx, gm_node *inst, gm_tb31k5l794t7p a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2eptqlp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tb31k5l794t7p a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2hgrcac(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2hgrcac_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2tksaor(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2tksaor_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3h3k9ia(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3h3k9ia_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4et3gfp(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4et3gfp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4haa7ls(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4haa7ls_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4u5pn9e(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4u5pn9e_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5au36p4(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5au36p4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5lfjq97(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5lfjq97_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6qhthtg(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6qhthtg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_78mv3j9(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_78mv3j9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8f57er0(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8f57er0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8k3m4s1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8k3m4s1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99io0r6(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99io0r6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ebsfc3(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ebsfc3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nnk75h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nnk75h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a4nv9mc(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a4nv9mc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_a834m1a(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_a834m1a_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_abb68p1(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_abb68p1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_afn1q7g(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_afn1q7g_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_arud364(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_arud364_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bgiqljr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bgiqljr_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_bqgl4hq(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_bqgl4hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c1s3684(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c1s3684_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c243onv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c243onv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_dq6oc41(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_dq6oc41_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e07dbdl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e07dbdl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f08d6jk(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f08d6jk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g1pn8gj(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g1pn8gj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g4q14du(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g4q14du_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_galn15q(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_galn15q_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gg47eje(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gg47eje_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h5udufq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h5udufq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_heagbs6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_heagbs6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hlmlmgc(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hlmlmgc_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hsf8arh(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hsf8arh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_i2r2bu7(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_i2r2bu7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_imckojo(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_imckojo_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_j9cgp0l(void *env, gm_node *cx, gm_node *inst, gm_tcc1rq4n1avb2 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_j9cgp0l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tcc1rq4n1avb2 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jfcdorv(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jfcdorv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k1rcmf9(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k1rcmf9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kq06pfl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kq06pfl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lflgtrt(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lflgtrt_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_licpkoa(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_licpkoa_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lpm1a8i(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lpm1a8i_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n2k0uck(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n2k0uck_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nh1dr9b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nh1dr9b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nhi54ho(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nhi54ho_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nupuv5d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nupuv5d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ogqcjkh(void *env, gm_node *cx, gm_node *inst, gm_tb31k5l794t7p a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ogqcjkh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tb31k5l794t7p a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ok8ir0s(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ok8ir0s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_otin3sf(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_otin3sf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ke1h1(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ke1h1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_p6429rr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_p6429rr_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_p95juln(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_p95juln_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcmnhpk(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcmnhpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcosh30(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcosh30_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pv2p696(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pv2p696_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qh5v7ts(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qh5v7ts_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qpj4o1j(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qpj4o1j_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r0d2n0q(void *env, gm_node *cx, gm_node *inst, gm_tcc1rq4n1avb2 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r0d2n0q_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tcc1rq4n1avb2 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rc5a5cm(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rc5a5cm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rhm3cfu(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rhm3cfu_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rkfea7p(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rkfea7p_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rkil4k4(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rkil4k4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_robgc2p(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_robgc2p_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_roe99uk(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_roe99uk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_t1k9v1i(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_t1k9v1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tdch9ms(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tdch9ms_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tg0ovl2(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tg0ovl2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tk8o0km(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tk8o0km_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tpmhii2(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tpmhii2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_tvv8ue7(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_tvv8ue7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_u14pl9p(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_u14pl9p_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_u1rnskt(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_u1rnskt_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uorsmi5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uorsmi5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v73fu0j(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v73fu0j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v84i07q(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v84i07q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vat6sqo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vat6sqo_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vc1g1tv(void *env, gm_node *cx, gm_node *inst, gm_tcc1rq4n1avb2 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vc1g1tv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tcc1rq4n1avb2 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vgm98fs(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vgm98fs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vpku6cq(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vpku6cq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_generic_context_46gdt1q(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_get_mk00hfd(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_introsort_l0ks50g(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_line_8gurres(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_line_8gurres_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_cs9ufftihtbpo2 gm_f_line_col_9vn24mu(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_lower_rh7s5j6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_lower_rh7s5j6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_lowerable_fns_9bu7hpv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_lowerable_fns_9bu7hpv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_program_dump_1hbikmr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_program_dump_1hbikmr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_run_verifier_g10feug(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_run_verifier_g10feug_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_show_callee_ffhojsa(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_show_callee_ffhojsa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_dst_vs28tpj(void *env, gm_node *cx, gm_node *inst, gm_t9805qtonbsag a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_dst_vs28tpj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9805qtonbsag a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_show_inst_j4dg8sn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_show_inst_j4dg8sn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_show_insts_86phh1q(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_show_insts_86phh1q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_show_place_ht45c98(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_show_place_ht45c98_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_show_value_g919i5b(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_show_value_g919i5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_show_values_be05laq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_show_values_be05laq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_sort_by_egbtonb(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_target_text_jvnuvio(void *env, gm_node *cx, gm_node *inst, gm_te9hrk0u35rev a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_target_text_jvnuvio_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_te9hrk0u35rev a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_tir_kind_fqqhk25(void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_variant_text_194dr85(void *env, gm_node *cx, gm_node *inst, gm_t15hmfia7l7vj a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_variant_text_194dr85_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t15hmfia7l7vj a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_variant_text_3ihbtap(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_variant_text_3ihbtap_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_variant_text_78vf5sn(void *env, gm_node *cx, gm_node *inst, gm_tmn7n0n9raou5 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_variant_text_78vf5sn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tmn7n0n9raou5 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_variant_text_uuinboc(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_variant_text_uuinboc_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_variant_text_vmthu3k(void *env, gm_node *cx, gm_node *inst, gm_ts6oqppjh0ba3 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_variant_text_vmthu3k_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_ts6oqppjh0ba3 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_verify_i7mfe5h(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_verify_i7mfe5h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_visit_terhk74(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_52ekj3o(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_52ekj3o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_5qef5td(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_5qef5td_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_693n145(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_693n145_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_d3hp9b9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_d3hp9b9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_e55tuqo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_e55tuqo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_hnel48u(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_hnel48u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hqo1u7h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hqo1u7h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_i1q1ngf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_i1q1ngf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jhfpnbl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tb31k5l794t7p a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jhfpnbl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tb31k5l794t7p a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kdohjha(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kdohjha_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_lldn1qi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_lldn1qi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mbtlbvg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mbtlbvg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oepvt6a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oepvt6a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_otifoq9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_otifoq9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qsbquo0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b0_1 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qsbquo0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b0_1 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rt0ssbo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b0_1 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rt0ssbo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b0_1 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tc1t5b3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tb31k5l794t7p a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tc1t5b3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tb31k5l794t7p a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tgsrgjk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tgsrgjk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
GM_NOINLINE bool gm_pf0aqhubr4up(void *code, void *env, gm_node *cx, const void *d, uintptr_t n);
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const uint8_t gm_s0iqiubfm7e7e[7];
extern const uint8_t gm_s0mm4r75od12l[7];
extern const uint8_t gm_s1084tnhppkas[9];
extern const uint8_t gm_s1ao1bhvv2j2o[12];
extern const uint8_t gm_s1jbdr25pcb3i[14];
extern const uint8_t gm_s1r58jmps9mcc[7];
extern const uint8_t gm_s277jq8ulrihr[7];
extern const uint8_t gm_s289ga0mk9fi6[20];
extern const uint8_t gm_s29885s5blpal[13];
extern const uint8_t gm_s2bumqed39p41[17];
extern const uint8_t gm_s2m3pa8n4g75s[10];
extern const uint8_t gm_s2musup6a9mqi[6];
extern const uint8_t gm_s2n2cdbc6724t[10];
extern const uint8_t gm_s3gftv3r0boaq[5];
extern const uint8_t gm_s3s50a53ci7rk[7];
extern const uint8_t gm_s42fqdud8jceo[17];
extern const uint8_t gm_s495dkaeenato[9];
extern const uint8_t gm_s4fd35uidvgkn[4];
extern const uint8_t gm_s504uhu5un9s8[18];
extern const uint8_t gm_s52ntohgadejq[12];
extern const uint8_t gm_s5m5tvcmsg89d[9];
extern const uint8_t gm_s5magefo2cq54[10];
extern const uint8_t gm_s67i6nrmepi0v[7];
extern const uint8_t gm_s688e8m4pgcda[6];
extern const uint8_t gm_s6dtn4tje3j7q[9];
extern const uint8_t gm_s6m88j5u3flig[6];
extern const uint8_t gm_s6pilvbjelm5p[4];
extern const uint8_t gm_s6ths5rchgo8g[6];
extern const uint8_t gm_s7i24voprblej[7];
extern const uint8_t gm_s7iqodsebhqlv[5];
extern const uint8_t gm_s821smstdk4rs[14];
extern const uint8_t gm_s82k80d9jrgm6[4];
extern const uint8_t gm_s85dm2g5teksu[7];
extern const uint8_t gm_s86uh6df2eunn[20];
extern const uint8_t gm_s8av3ru5o85v4[6];
extern const uint8_t gm_s8m5q4i8uoe5j[6];
extern const uint8_t gm_s9es2tos1bhfp[5];
extern const uint8_t gm_s9ijlf0rj4app[21];
extern const uint8_t gm_s9po3krkcue72[4];
extern const uint8_t gm_saf1c3tfhshf0[10];
extern const uint8_t gm_sat2dkjf2ekde[12];
extern const uint8_t gm_sbge807fo2bb9[19];
extern const uint8_t gm_sc9hsbhe0l538[7];
extern const uint8_t gm_scobpbsitcahe[10];
extern const uint8_t gm_sdccotu1l20mb[7];
extern const uint8_t gm_sdfl2t7s13ucr[12];
extern const uint8_t gm_sdrh6rlrqbvvo[17];
extern const uint8_t gm_se8mq1e2gn8h6[12];
extern const uint8_t gm_sedqspk7o41v4[3];
extern const uint8_t gm_sekb1d43i0ft2[10];
extern const uint8_t gm_sellfthspl9li[9];
extern const uint8_t gm_sepq106jdsjea[11];
extern const uint8_t gm_ser8ip7vtbv6c[9];
extern const uint8_t gm_sf7i1lm4fle4a[18];
extern const uint8_t gm_sf8fqqp3uol4k[5];
extern const uint8_t gm_sf9b70aed3bu1[21];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfmuo5mc0dc9h[25];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg9q01iq4gs6d[7];
extern const uint8_t gm_sgankvlme129s[3];
extern const uint8_t gm_sgcf9cdlaf08n[6];
extern const uint8_t gm_sgdopr7odbih9[10];
extern const uint8_t gm_sgpdmvc9s0d2p[3];
extern const uint8_t gm_sh0j2ggs1vvoa[2];
extern const uint8_t gm_sh4e4kqha06b3[7];
extern const uint8_t gm_sh5ra2kp19n42[19];
extern const uint8_t gm_sijd6ejnpm02u[8];
extern const uint8_t gm_siji82hgrl5rk[12];
extern const uint8_t gm_sijs25uglkpn8[9];
extern const uint8_t gm_sinmpfqtbo9in[5];
extern const uint8_t gm_sj3ug62t7s271[14];
extern const uint8_t gm_sjeopa747clpb[4];
extern const uint8_t gm_sjeoqheucmn3m[19];
extern const uint8_t gm_sjg5j2pikm3b3[6];
extern const uint8_t gm_sjhi85r5ki9g5[23];
extern const uint8_t gm_sklnpt5kca0im[15];
extern const uint8_t gm_skpna6jsqumoc[9];
extern const uint8_t gm_skub5dfrnu5tr[18];
extern const uint8_t gm_sl7o6c7t5bm7m[13];
extern const uint8_t gm_sl92v4ta4dspe[14];
extern const uint8_t gm_sl9nvct67or45[3];
extern const uint8_t gm_slhpgan94a7og[28];
extern const uint8_t gm_sljtp3bnskrj2[10];
extern const uint8_t gm_sllcm1pqagh28[6];
extern const uint8_t gm_slmii6hjigrcr[7];
extern const uint8_t gm_slmprk6mos437[8];
extern const uint8_t gm_slr4hrkmmmk3q[7];
extern const uint8_t gm_sm5752b5mit4p[13];
extern const uint8_t gm_sm7hp6cgh4jle[6];
extern const uint8_t gm_smgbv7stmnf3g[5];
extern const uint8_t gm_sn7pt9tc6jsgk[19];
extern const uint8_t gm_sn7tl9jolqoj1[3];
extern const uint8_t gm_snpp7pgdikfns[10];
extern const uint8_t gm_snq87gidv4aub[9];
extern const uint8_t gm_snrcl8rjg4487[8];
extern const uint8_t gm_snroof36h89n5[7];
extern const uint8_t gm_so6ip6bkb1lgs[9];
extern const uint8_t gm_soim4k70n6bc7[3];
extern const uint8_t gm_sp1u9v27v4c4d[24];
extern const uint8_t gm_sp4k79fckmgju[8];
extern const uint8_t gm_spbv5h8c0ukao[5];
extern const uint8_t gm_spbvs3aa34vln[15];
extern const uint8_t gm_sq2er1b8canor[13];
extern const uint8_t gm_sq5asa9kp831r[17];
extern const uint8_t gm_sqes10usq4q5e[4];
extern const uint8_t gm_sqpitork4qoam[21];
extern const uint8_t gm_sqrd7hn8ek7nr[11];
extern const uint8_t gm_sr249jcbafdbm[8];
extern const uint8_t gm_sr31o7m0aohvd[9];
extern const uint8_t gm_sr3s1oi48i6m6[16];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr899mamktpvo[7];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src8gllqrkopso0[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclv0dcbbfhves[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_srri8c6al1v1g[5];
extern const uint8_t gm_sru7itami12tv[8];
extern const uint8_t gm_ss496b65r9omj[6];
extern const uint8_t gm_ss4e1np28qvnl[11];
extern const uint8_t gm_ssk6sk59g0skj[16];
extern const uint8_t gm_ssmrcd4t8h50s[7];
extern const uint8_t gm_ssnbfdfepobre[6];
extern const uint8_t gm_stb45mimrpgat[22];
extern const uint8_t gm_stgqtu1f7bco8[8];
extern const uint8_t gm_stla84k0knhb0[12];
extern const uint8_t gm_stugmrojdno85[6];
extern const uint8_t gm_su0agms0tqg5k[15];
extern const uint8_t gm_sub9opb9g034o[14];
extern const uint8_t gm_subooh4o3q12i[12];
extern const uint8_t gm_sukutl224cgkm[8];
extern const uint8_t gm_sul4bd43gk4bq[10];
extern const uint8_t gm_sumd85rpgjjrv[9];
extern const uint8_t gm_sumto7rdk1m48[8];
extern const uint8_t gm_suvfev0p3no04[9];
extern const uint8_t gm_svbhcvlahd4n2[3];
extern const uint8_t gm_svklio0qebpog[9];
extern const uint8_t gm_svkrg5dctlh9m[7];
extern const uint8_t gm_svqimbi3brgsl[16];
extern const uint8_t gm_svvf5qhjb1oan[11];
extern const gm_tmpl gm_tpl02lckpq8ae01;
extern const gm_tmpl gm_tpl07e4gjk0ub6d;
extern const gm_tmpl gm_tpl0fdke0kkivcj;
extern const gm_tmpl gm_tpl0nkr24e0pbov;
extern const gm_tmpl gm_tpl1bh0s5ll1m9j;
extern const gm_tmpl gm_tpl23mh8eh9cef6;
extern const gm_tmpl gm_tpl2qal2i0dmdum;
extern const gm_tmpl gm_tpl5a8og2hcltt3;
extern const gm_tmpl gm_tpl5g8f9c4f30p4;
extern const gm_tmpl gm_tpl5idbni8n88m7;
extern const gm_tmpl gm_tpl5jb9rn2u95g6;
extern const gm_tmpl gm_tpl60na9lt7qpkj;
extern const gm_tmpl gm_tpl6mra39d4fo2s;
extern const gm_tmpl gm_tpl6vbod7vja73l;
extern const gm_tmpl gm_tpl7kgo5i3aumd2;
extern const gm_tmpl gm_tpl7ufg84gs1lc7;
extern const gm_tmpl gm_tpl810t9tkid6i2;
extern const gm_tmpl gm_tpl81nunf5qvo6u;
extern const gm_tmpl gm_tpl81uel28fst2a;
extern const gm_tmpl gm_tpl85p2q6ermgga;
extern const gm_tmpl gm_tpl8ssnfo686ogd;
extern const gm_tmpl gm_tplb2s3lfi50rhi;
extern const gm_tmpl gm_tplbathm90qd36n;
extern const gm_tmpl gm_tplbj4npuroda3f;
extern const gm_tmpl gm_tplccs2j0kgin1q;
extern const gm_tmpl gm_tplceihv99elj2t;
extern const gm_tmpl gm_tpld7d7u7to2a7u;
extern const gm_tmpl gm_tpldiv6dh0or1km;
extern const gm_tmpl gm_tpldjbe17jhbkpg;
extern const gm_tmpl gm_tpldqjt9kdk4ntt;
extern const gm_tmpl gm_tpldrcjvgmk3ig3;
extern const gm_tmpl gm_tple59d4hgjgp3n;
extern const gm_tmpl gm_tple68gu1adcjq9;
extern const gm_tmpl gm_tple7l1inipu3bb;
extern const gm_tmpl gm_tpleiompgmn2730;
extern const gm_tmpl gm_tpleonu21sc9fi7;
extern const gm_tmpl gm_tplf11rsbkg9afs;
extern const gm_tmpl gm_tplfjobpnodgc6e;
extern const gm_tmpl gm_tplfl8u4bjhlh1k;
extern const gm_tmpl gm_tplfm527r729efa;
extern const gm_tmpl gm_tplfsj0kbueolvv;
extern const gm_tmpl gm_tplg4k0uitmfhf0;
extern const gm_tmpl gm_tplgm3gpate6ntg;
extern const gm_tmpl gm_tplh1blptpemhkl;
extern const gm_tmpl gm_tplh8soes50a6ps;
extern const gm_tmpl gm_tpli7ohq5o5sj5n;
extern const gm_tmpl gm_tplim7pg0q4u4tg;
extern const gm_tmpl gm_tplj3vfuklvht3e;
extern const gm_tmpl gm_tplkd07482m1uv1;
extern const gm_tmpl gm_tplkjc1g73er3ub;
extern const gm_tmpl gm_tplksrq9kcn68vt;
extern const gm_tmpl gm_tpllbu1ke0v3v7a;
extern const gm_tmpl gm_tpllktp07diubcq;
extern const gm_tmpl gm_tplm3qlt5n96af0;
extern const gm_tmpl gm_tplmkb4jrr2jqel;
extern const gm_tmpl gm_tpln8ctpo9hror7;
extern const gm_tmpl gm_tplnb9cl2s2ukch;
extern const gm_tmpl gm_tplncm14tpa4cdg;
extern const gm_tmpl gm_tplo5614u5649ka;
extern const gm_tmpl gm_tploh8l9phm91d3;
extern const gm_tmpl gm_tplp0abp7005sqm;
extern const gm_tmpl gm_tplpehi2hdi7j7m;
extern const gm_tmpl gm_tplptk7v9d6qojh;
extern const gm_tmpl gm_tplqbbmojia0cmf;
extern const gm_tmpl gm_tplqc6j3ejcoft6;
extern const gm_tmpl gm_tplqm5shuhajt4a;
extern const gm_tmpl gm_tplqpi0kdavqkt9;
extern const gm_tmpl gm_tplrmoc4ag4eqrb;
extern const gm_tmpl gm_tplrsdjn4cifhr9;
extern const gm_tmpl gm_tplt129oa9ve3j7;
extern const gm_tmpl gm_tplt3d4sltsd44m;
extern const gm_tmpl gm_tplu7oi9kuo0adg;
extern const gm_tmpl gm_tpluduaa40ad285;
extern const gm_tmpl gm_tpluh0hed6nj59d;
extern const gm_tmpl gm_tpluoji9akrnj9c;
extern const gm_tmpl gm_tplvdft4iatcp17;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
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
inline __attribute__((aligned(4))) void gm_f_def_of_m512sbu(void *gm_out, void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_def_of_m512sbu F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdn4erebgflsv gm_l3;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = (void *)(((uint8_t *)t4) + 2448);
                uint32_t t6 = gm_l1;
                gm_f_get_mk00hfd((void *)&gm_l3, t5, t6);
            }
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[64] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 64);
            }
            {
                memmove(gm_out, ((uint8_t *)&F.l2), 64);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 496));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 496) + 8));
    uint32_t t11 = gm_l1;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srclv0dcbbfhves, 687, 5);
    memmove(gm_out, (((uint8_t *)t9) + (uintptr_t)t11 * 64), 64);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_6m24s4d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_6m24s4d F;
    void * gm_l0; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 20u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    void * t5 = gm_l0;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)t5) + 8) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)8ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_l1 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l1 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 323, 20);
    }
gm_lb1:;
    uint8_t t8 = gm_l1;
    if (t8) {
        GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_generic_context_46gdt1q *)((&F.h)->up))->l3), ((uint8_t)1));
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_j96r63t(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_j96r63t F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_closure t3 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_visit_terhk74 *)((&F.h)->up))->l1));
    gm_f_visit_terhk74(t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_nalpcer(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fn_nalpcer F;
    gm_b16_8 gm_l0; /* b */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_write_rt0ssbo *)((&F.h)->up))->l0));
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sm7c7q(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0sm7c7q F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgcf9cdlaf08n));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_bqgl4hq((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tple59d4hgjgp3n), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sm7c7q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0sm7c7q F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgcf9cdlaf08n));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_bqgl4hq_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tple59d4hgjgp3n), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0vh5g5l(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0vh5g5l F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sj3ug62t7s271));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_rc5a5cm((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tpl5jb9rn2u95g6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0vh5g5l_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0vh5g5l F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sj3ug62t7s271));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_rc5a5cm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tpl5jb9rn2u95g6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2hgrcac(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2hgrcac F;
    gm_tbksoa7ugg60j gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgcf9cdlaf08n));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_78mv3j9((void *)NULL, cx, NULL, &(*(gm_tbksoa7ugg60j *)((uint8_t *)a0)), ((void *)&gm_tple59d4hgjgp3n), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2hgrcac_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2hgrcac F;
    gm_tbksoa7ugg60j gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgcf9cdlaf08n));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_78mv3j9_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbksoa7ugg60j *)((uint8_t *)a0)), ((void *)&gm_tple59d4hgjgp3n), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2tksaor(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2tksaor F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjhi85r5ki9g5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpl07e4gjk0ub6d), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2tksaor_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2tksaor F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjhi85r5ki9g5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpl07e4gjk0ub6d), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3h3k9ia(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3h3k9ia F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s29885s5blpal));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(12));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplt3d4sltsd44m), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3h3k9ia_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3h3k9ia F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s29885s5blpal));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(12));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplt3d4sltsd44m), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4et3gfp(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4et3gfp F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s821smstdk4rs));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_rc5a5cm((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tplqpi0kdavqkt9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4et3gfp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4et3gfp F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s821smstdk4rs));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_rc5a5cm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tplqpi0kdavqkt9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4haa7ls(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_4haa7ls F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snroof36h89n5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfl8u4bjhlh1k), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4haa7ls_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_4haa7ls F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snroof36h89n5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfl8u4bjhlh1k), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4u5pn9e(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4u5pn9e F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2n2cdbc6724t));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_bqgl4hq((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplfsj0kbueolvv), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4u5pn9e_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4u5pn9e F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2n2cdbc6724t));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_bqgl4hq_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplfsj0kbueolvv), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5au36p4(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5au36p4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sekb1d43i0ft2));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl81uel28fst2a), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5au36p4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5au36p4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sekb1d43i0ft2));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl81uel28fst2a), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5lfjq97(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5lfjq97 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sp1u9v27v4c4d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_otin3sf((void *)NULL, cx, NULL, &(*(gm_tvi24gafvcime *)((uint8_t *)a0)), ((void *)&gm_tplp0abp7005sqm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5lfjq97_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5lfjq97 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sp1u9v27v4c4d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_otin3sf_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tvi24gafvcime *)((uint8_t *)a0)), ((void *)&gm_tplp0abp7005sqm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6qhthtg(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_6qhthtg F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sljtp3bnskrj2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplim7pg0q4u4tg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6qhthtg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_6qhthtg F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sljtp3bnskrj2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplim7pg0q4u4tg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8f57er0(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_8f57er0 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_saf1c3tfhshf0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl81nunf5qvo6u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8f57er0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_8f57er0 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_saf1c3tfhshf0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl81nunf5qvo6u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8k3m4s1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8k3m4s1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s67i6nrmepi0v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl810t9tkid6i2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8k3m4s1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8k3m4s1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s67i6nrmepi0v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl810t9tkid6i2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99io0r6(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_99io0r6 F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sellfthspl9li));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_rc5a5cm((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tplf11rsbkg9afs), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99io0r6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_99io0r6 F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sellfthspl9li));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_rc5a5cm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tplf11rsbkg9afs), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ebsfc3(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ebsfc3 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_slhpgan94a7og));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_p6429rr((void *)NULL, cx, NULL, &(*(gm_t0n038639lfeq *)((uint8_t *)a0)), ((void *)&gm_tplfjobpnodgc6e), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9ebsfc3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ebsfc3 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_slhpgan94a7og));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_p6429rr_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0n038639lfeq *)((uint8_t *)a0)), ((void *)&gm_tplfjobpnodgc6e), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nnk75h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_9nnk75h F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssmrcd4t8h50s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tploh8l9phm91d3), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9nnk75h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_9nnk75h F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssmrcd4t8h50s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tploh8l9phm91d3), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a4nv9mc(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_a4nv9mc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sumd85rpgjjrv));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpleonu21sc9fi7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a4nv9mc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_a4nv9mc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sumd85rpgjjrv));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpleonu21sc9fi7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_abb68p1(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_abb68p1 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjeoqheucmn3m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(18));
    gm_b16_8 t3 = gm_f_format_p95juln((void *)NULL, cx, NULL, &(*(gm_thognv9odov03 *)((uint8_t *)a0)), ((void *)&gm_tplpehi2hdi7j7m), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_abb68p1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_abb68p1 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjeoqheucmn3m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(18));
    gm_b16_8 t3 = gm_f_format_p95juln_sso7d0d((void *)NULL, cx, NULL, &(*(gm_thognv9odov03 *)((uint8_t *)a0)), ((void *)&gm_tplpehi2hdi7j7m), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_afn1q7g(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_afn1q7g F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2bumqed39p41));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(16));
    gm_b16_8 t3 = gm_f_format_dq6oc41((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tpllktp07diubcq), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_afn1q7g_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_afn1q7g F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2bumqed39p41));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(16));
    gm_b16_8 t3 = gm_f_format_dq6oc41_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tpllktp07diubcq), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_arud364(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_arud364 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snpp7pgdikfns));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqm5shuhajt4a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_arud364_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_arud364 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snpp7pgdikfns));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqm5shuhajt4a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bgiqljr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_bgiqljr F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sq5asa9kp831r));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(16));
    gm_b16_8 t3 = gm_f_format_rc5a5cm((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tplbathm90qd36n), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bgiqljr_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_bgiqljr F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sq5asa9kp831r));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(16));
    gm_b16_8 t3 = gm_f_format_rc5a5cm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tplbathm90qd36n), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c1s3684(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c1s3684 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_su0agms0tqg5k));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl5a8og2hcltt3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c1s3684_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c1s3684 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_su0agms0tqg5k));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl5a8og2hcltt3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c243onv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_c243onv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slmprk6mos437));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tple68gu1adcjq9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c243onv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_c243onv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slmprk6mos437));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tple68gu1adcjq9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e07dbdl(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_e07dbdl F;
    gm_t2s5j3n0guq0t gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s86uh6df2eunn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_u1rnskt((void *)NULL, cx, NULL, &(*(gm_t2s5j3n0guq0t *)((uint8_t *)a0)), ((void *)&gm_tplncm14tpa4cdg), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e07dbdl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_e07dbdl F;
    gm_t2s5j3n0guq0t gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s86uh6df2eunn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_u1rnskt_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t2s5j3n0guq0t *)((uint8_t *)a0)), ((void *)&gm_tplncm14tpa4cdg), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f08d6jk(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f08d6jk F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqpitork4qoam));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_rc5a5cm((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tplg4k0uitmfhf0), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f08d6jk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f08d6jk F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqpitork4qoam));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_rc5a5cm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tplg4k0uitmfhf0), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g1pn8gj(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_g1pn8gj F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s82k80d9jrgm6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpluduaa40ad285), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g1pn8gj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_g1pn8gj F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s82k80d9jrgm6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpluduaa40ad285), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g4q14du(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_g4q14du F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stb45mimrpgat));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_rc5a5cm((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tpl5idbni8n88m7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g4q14du_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_g4q14du F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stb45mimrpgat));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_rc5a5cm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tpl5idbni8n88m7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_galn15q(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_galn15q F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so6ip6bkb1lgs));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmkb4jrr2jqel), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_galn15q_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_galn15q F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so6ip6bkb1lgs));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmkb4jrr2jqel), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gg47eje(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_gg47eje F;
    gm_t2s5j3n0guq0t gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sh5ra2kp19n42));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(18));
    gm_b16_8 t3 = gm_f_format_u1rnskt((void *)NULL, cx, NULL, &(*(gm_t2s5j3n0guq0t *)((uint8_t *)a0)), ((void *)&gm_tpl8ssnfo686ogd), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gg47eje_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_gg47eje F;
    gm_t2s5j3n0guq0t gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sh5ra2kp19n42));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(18));
    gm_b16_8 t3 = gm_f_format_u1rnskt_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t2s5j3n0guq0t *)((uint8_t *)a0)), ((void *)&gm_tpl8ssnfo686ogd), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h5udufq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h5udufq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snrcl8rjg4487));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldrcjvgmk3ig3), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h5udufq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h5udufq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snrcl8rjg4487));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldrcjvgmk3ig3), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_heagbs6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_heagbs6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sklnpt5kca0im));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(14));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tple7l1inipu3bb), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_heagbs6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_heagbs6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sklnpt5kca0im));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(14));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tple7l1inipu3bb), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hlmlmgc(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hlmlmgc F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjeopa747clpb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvdft4iatcp17), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hlmlmgc_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hlmlmgc F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjeopa747clpb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvdft4iatcp17), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hsf8arh(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hsf8arh F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl7o6c7t5bm7m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(12));
    gm_b16_8 t3 = gm_f_format_u14pl9p((void *)NULL, cx, NULL, &(*(gm_td7tfovebirdn *)((uint8_t *)a0)), ((void *)&gm_tpl6vbod7vja73l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hsf8arh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hsf8arh F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl7o6c7t5bm7m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(12));
    gm_b16_8 t3 = gm_f_format_u14pl9p_sso7d0d((void *)NULL, cx, NULL, &(*(gm_td7tfovebirdn *)((uint8_t *)a0)), ((void *)&gm_tpl6vbod7vja73l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_imckojo(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_imckojo F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s42fqdud8jceo));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(16));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplm3qlt5n96af0), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_imckojo_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_imckojo F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s42fqdud8jceo));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(16));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplm3qlt5n96af0), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jfcdorv(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jfcdorv F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sr3s1oi48i6m6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(15));
    gm_b16_8 t3 = gm_f_format_p95juln((void *)NULL, cx, NULL, &(*(gm_thognv9odov03 *)((uint8_t *)a0)), ((void *)&gm_tplgm3gpate6ntg), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jfcdorv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jfcdorv F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sr3s1oi48i6m6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(15));
    gm_b16_8 t3 = gm_f_format_p95juln_sso7d0d((void *)NULL, cx, NULL, &(*(gm_thognv9odov03 *)((uint8_t *)a0)), ((void *)&gm_tplgm3gpate6ntg), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k1rcmf9(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_k1rcmf9 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sat2dkjf2ekde));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplptk7v9d6qojh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k1rcmf9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_k1rcmf9 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sat2dkjf2ekde));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplptk7v9d6qojh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kq06pfl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kq06pfl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgdopr7odbih9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpld7d7u7to2a7u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kq06pfl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kq06pfl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgdopr7odbih9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpld7d7u7to2a7u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lflgtrt(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lflgtrt F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spbvs3aa34vln));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl23mh8eh9cef6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lflgtrt_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lflgtrt F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spbvs3aa34vln));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl23mh8eh9cef6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_licpkoa(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_licpkoa F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svkrg5dctlh9m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_01lon97((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7kgo5i3aumd2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_licpkoa_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_licpkoa F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svkrg5dctlh9m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_01lon97_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7kgo5i3aumd2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lpm1a8i(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_lpm1a8i F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc9hsbhe0l538));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrsdjn4cifhr9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lpm1a8i_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_lpm1a8i F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc9hsbhe0l538));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrsdjn4cifhr9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nh1dr9b(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_nh1dr9b F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_ssk6sk59g0skj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(15));
    gm_b16_8 t3 = gm_f_format_a834m1a((void *)NULL, cx, NULL, &(*(gm_tl4mjim8icrii *)((uint8_t *)a0)), ((void *)&gm_tpldiv6dh0or1km), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nh1dr9b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_nh1dr9b F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_ssk6sk59g0skj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(15));
    gm_b16_8 t3 = gm_f_format_a834m1a_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tl4mjim8icrii *)((uint8_t *)a0)), ((void *)&gm_tpldiv6dh0or1km), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nhi54ho(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nhi54ho F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s495dkaeenato));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplh1blptpemhkl), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nhi54ho_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nhi54ho F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s495dkaeenato));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplh1blptpemhkl), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nupuv5d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_nupuv5d F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn7pt9tc6jsgk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplkjc1g73er3ub), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nupuv5d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_nupuv5d F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn7pt9tc6jsgk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplkjc1g73er3ub), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ogqcjkh(void *env, gm_node *cx, gm_node *inst, gm_tb31k5l794t7p a0) {
    struct gm_fr_format_ogqcjkh F;
    gm_tb31k5l794t7p gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tb31k5l794t7p t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfmuo5mc0dc9h));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
    gm_b16_8 t4 = gm_f_format_2eptqlp((void *)NULL, cx, NULL, t2, ((void *)&gm_tplkd07482m1uv1), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ogqcjkh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tb31k5l794t7p a0) {
    struct gm_fr_format_ogqcjkh F;
    gm_tb31k5l794t7p gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tb31k5l794t7p t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfmuo5mc0dc9h));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
    gm_b16_8 t4 = gm_f_format_2eptqlp_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplkd07482m1uv1), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ok8ir0s(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ok8ir0s F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sf7i1lm4fle4a));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(17));
    gm_b16_8 t3 = gm_f_format_p95juln((void *)NULL, cx, NULL, &(*(gm_thognv9odov03 *)((uint8_t *)a0)), ((void *)&gm_tpluh0hed6nj59d), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ok8ir0s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ok8ir0s F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sf7i1lm4fle4a));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(17));
    gm_b16_8 t3 = gm_f_format_p95juln_sso7d0d((void *)NULL, cx, NULL, &(*(gm_thognv9odov03 *)((uint8_t *)a0)), ((void *)&gm_tpluh0hed6nj59d), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ke1h1(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p0ke1h1 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s504uhu5un9s8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(17));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplbj4npuroda3f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ke1h1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p0ke1h1 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s504uhu5un9s8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(17));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplbj4npuroda3f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcmnhpk(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pcmnhpk F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdfl2t7s13ucr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplksrq9kcn68vt), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcmnhpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pcmnhpk F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdfl2t7s13ucr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplksrq9kcn68vt), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcosh30(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pcosh30 F;
    gm_t5g5vgung6h6s gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9ijlf0rj4app));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_tvv8ue7((void *)NULL, cx, NULL, &(*(gm_t5g5vgung6h6s *)((uint8_t *)a0)), ((void *)&gm_tpluoji9akrnj9c), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pcosh30_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pcosh30 F;
    gm_t5g5vgung6h6s gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9ijlf0rj4app));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_tvv8ue7_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5g5vgung6h6s *)((uint8_t *)a0)), ((void *)&gm_tpluoji9akrnj9c), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pv2p696(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pv2p696 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stla84k0knhb0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_rkil4k4((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tpllbu1ke0v3v7a), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pv2p696_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pv2p696 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stla84k0knhb0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_rkil4k4_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tpllbu1ke0v3v7a), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qh5v7ts(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_qh5v7ts F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2m3pa8n4g75s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpln8ctpo9hror7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qh5v7ts_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_qh5v7ts F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2m3pa8n4g75s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpln8ctpo9hror7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qpj4o1j(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_qpj4o1j F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6dtn4tje3j7q));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpleiompgmn2730), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qpj4o1j_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_qpj4o1j F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6dtn4tje3j7q));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpleiompgmn2730), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r0d2n0q(void *env, gm_node *cx, gm_node *inst, gm_tcc1rq4n1avb2 a0) {
    struct gm_fr_format_r0d2n0q F;
    gm_tcc1rq4n1avb2 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tcc1rq4n1avb2 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl92v4ta4dspe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_j9cgp0l((void *)NULL, cx, NULL, t2, ((void *)&gm_tplb2s3lfi50rhi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r0d2n0q_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tcc1rq4n1avb2 a0) {
    struct gm_fr_format_r0d2n0q F;
    gm_tcc1rq4n1avb2 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tcc1rq4n1avb2 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl92v4ta4dspe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_j9cgp0l_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplb2s3lfi50rhi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rhm3cfu(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_rhm3cfu F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1jbdr25pcb3i));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_rc5a5cm((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tpl02lckpq8ae01), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rhm3cfu_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_rhm3cfu F;
    gm_tiilmfd16v3fc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1jbdr25pcb3i));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_rc5a5cm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tiilmfd16v3fc *)((uint8_t *)a0)), ((void *)&gm_tpl02lckpq8ae01), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rkfea7p(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_rkfea7p F;
    gm_t5g5vgung6h6s gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbge807fo2bb9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(18));
    gm_b16_8 t3 = gm_f_format_tvv8ue7((void *)NULL, cx, NULL, &(*(gm_t5g5vgung6h6s *)((uint8_t *)a0)), ((void *)&gm_tpl6mra39d4fo2s), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rkfea7p_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_rkfea7p F;
    gm_t5g5vgung6h6s gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbge807fo2bb9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(18));
    gm_b16_8 t3 = gm_f_format_tvv8ue7_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5g5vgung6h6s *)((uint8_t *)a0)), ((void *)&gm_tpl6mra39d4fo2s), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_robgc2p(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_robgc2p F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdccotu1l20mb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldqjt9kdk4ntt), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_robgc2p_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_robgc2p F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdccotu1l20mb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldqjt9kdk4ntt), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_roe99uk(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_roe99uk F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sru7itami12tv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnb9cl2s2ukch), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_roe99uk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_roe99uk F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sru7itami12tv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnb9cl2s2ukch), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tdch9ms(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_tdch9ms F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sm5752b5mit4p));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(12));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0fdke0kkivcj), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tdch9ms_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_tdch9ms F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sm5752b5mit4p));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(12));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0fdke0kkivcj), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tg0ovl2(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_tg0ovl2 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_subooh4o3q12i));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_p95juln((void *)NULL, cx, NULL, &(*(gm_thognv9odov03 *)((uint8_t *)a0)), ((void *)&gm_tplo5614u5649ka), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tg0ovl2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_tg0ovl2 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_subooh4o3q12i));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_p95juln_sso7d0d((void *)NULL, cx, NULL, &(*(gm_thognv9odov03 *)((uint8_t *)a0)), ((void *)&gm_tplo5614u5649ka), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tk8o0km(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_tk8o0km F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sub9opb9g034o));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_dq6oc41((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tplceihv99elj2t), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tk8o0km_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_tk8o0km F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sub9opb9g034o));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_dq6oc41_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tplceihv99elj2t), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tpmhii2(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_tpmhii2 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s289ga0mk9fi6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_rkil4k4((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplqc6j3ejcoft6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tpmhii2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_tpmhii2 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s289ga0mk9fi6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_rkil4k4_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplqc6j3ejcoft6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uorsmi5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_uorsmi5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssnbfdfepobre));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu7oi9kuo0adg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uorsmi5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_uorsmi5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssnbfdfepobre));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu7oi9kuo0adg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v73fu0j(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_v73fu0j F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_siji82hgrl5rk));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_n2k0uck((void *)NULL, cx, NULL, &(*(gm_thrm96fhhdpt5 *)((uint8_t *)a0)), ((void *)&gm_tplrmoc4ag4eqrb), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v73fu0j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_v73fu0j F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_siji82hgrl5rk));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_n2k0uck_sso7d0d((void *)NULL, cx, NULL, &(*(gm_thrm96fhhdpt5 *)((uint8_t *)a0)), ((void *)&gm_tplrmoc4ag4eqrb), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v84i07q(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_v84i07q F;
    gm_tnib7jap7lsbh gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_subooh4o3q12i));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_t1k9v1i((void *)NULL, cx, NULL, &(*(gm_tnib7jap7lsbh *)((uint8_t *)a0)), ((void *)&gm_tplo5614u5649ka), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v84i07q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_v84i07q F;
    gm_tnib7jap7lsbh gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_subooh4o3q12i));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_t1k9v1i_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tnib7jap7lsbh *)((uint8_t *)a0)), ((void *)&gm_tplo5614u5649ka), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vat6sqo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vat6sqo F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6ths5rchgo8g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl85p2q6ermgga), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vat6sqo_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vat6sqo F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6ths5rchgo8g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl85p2q6ermgga), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vc1g1tv(void *env, gm_node *cx, gm_node *inst, gm_tcc1rq4n1avb2 a0) {
    struct gm_fr_format_vc1g1tv F;
    gm_tcc1rq4n1avb2 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tcc1rq4n1avb2 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdrh6rlrqbvvo));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_j9cgp0l((void *)NULL, cx, NULL, t2, ((void *)&gm_tplj3vfuklvht3e), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vc1g1tv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tcc1rq4n1avb2 a0) {
    struct gm_fr_format_vc1g1tv F;
    gm_tcc1rq4n1avb2 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tcc1rq4n1avb2 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdrh6rlrqbvvo));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_j9cgp0l_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplj3vfuklvht3e), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vgm98fs(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vgm98fs F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sf9b70aed3bu1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7ufg84gs1lc7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vgm98fs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vgm98fs F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sf9b70aed3bu1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7ufg84gs1lc7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vpku6cq(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vpku6cq F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skub5dfrnu5tr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(17));
    gm_b16_8 t3 = gm_f_format_i2r2bu7((void *)NULL, cx, NULL, &(*(gm_tqf6mlug120km *)((uint8_t *)a0)), ((void *)&gm_tplccs2j0kgin1q), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vpku6cq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vpku6cq F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skub5dfrnu5tr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(17));
    gm_b16_8 t3 = gm_f_format_i2r2bu7_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tqf6mlug120km *)((uint8_t *)a0)), ((void *)&gm_tplccs2j0kgin1q), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_dst_vs28tpj(void *env, gm_node *cx, gm_node *inst, gm_t9805qtonbsag a0) {
    struct gm_fr_show_dst_vs28tpj F;
    gm_t9805qtonbsag gm_l0; /* t */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = (uint8_t)((((uint8_t *)&gm_l0))[4] != 0);
    if (t2) {
        uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&gm_l0));
        gm_l1 = t3;
    } else {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(0));
        F.ret = t4;
        goto gm_fret;
    }
    uint32_t t5 = gm_l1;
    gm_t88rcucg1b7uk t6;
    GM_ST(uint32_t, ((uint8_t *)&t6 + 0), t5);
    gm_b16_8 t7 = gm_f_format_robgc2p((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_dst_vs28tpj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9805qtonbsag a0) {
    struct gm_fr_show_dst_vs28tpj F;
    gm_t9805qtonbsag gm_l0; /* t */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = (uint8_t)((((uint8_t *)&gm_l0))[4] != 0);
    if (t2) {
        uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&gm_l0));
        gm_l1 = t3;
    } else {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(0));
        F.ret = t4;
        goto gm_fret;
    }
    uint32_t t5 = gm_l1;
    gm_t88rcucg1b7uk t6;
    GM_ST(uint32_t, ((uint8_t *)&t6 + 0), t5);
    gm_b16_8 t7 = gm_f_format_robgc2p_sso7d0d((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_show_ref_aqt1t7c F;
    void * gm_l0; /* t */
    void * gm_l1; /* e */
    gm_tmm67r2c94d5j gm_l3; /* p */
    GM_STACK_CHECK(&F, 200u);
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
    void * t7 = gm_l1;
    gm_b0_1 t8 = gm_f_effect_ref_6sjtehp((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_show_ref_aqt1t7c F;
    void * gm_l0; /* t */
    void * gm_l1; /* e */
    gm_tmm67r2c94d5j gm_l3; /* p */
    GM_STACK_CHECK(&F, 200u);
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
    void * t7 = gm_l1;
    gm_b0_1 t8 = gm_f_effect_ref_6sjtehp_sso7d0d((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) void gm_f_sort_by_egbtonb(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_egbtonb F;
    gm_b16_8 gm_l0; /* s */
    gm_closure gm_l1; /* less */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = gm_l1;
    gm_f_introsort_l0ks50g(t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_verify_i7mfe5h(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_verify_i7mfe5h F;
    void * gm_l0; /* s */
    void * gm_l1; /* f */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    gm_b16_8 t4 = gm_f_run_verifier_g10feug((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_verify_i7mfe5h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_verify_i7mfe5h F;
    void * gm_l0; /* s */
    void * gm_l1; /* f */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    gm_b16_8 t4 = gm_f_run_verifier_g10feug_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_visit_terhk74(void * a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_visit_terhk74 F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_closure t2 = F.l1;
    void * t3 = gm_l0;
    gm_closure t4 = t2;
    gm_node *ccx5 = t4.cx;
    void * t6 = t4.code;
    gm_b0_1 t7;
    if (GM_PTR_TAGGED(t6)) {
        ((void (*)(void *))GM_PTR_UNTAG(t6))(t3);
    } else {
        t7 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t6)(t4.env, ccx5, NULL, t3);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = gm_l0;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_j96r63t, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_52ekj3o(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_52ekj3o F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_suvfev0p3no04));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_b0_1 t5 = gm_f_write_5qef5td((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl5g8f9c4f30p4), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_52ekj3o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_52ekj3o F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_suvfev0p3no04));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_b0_1 t5 = gm_f_write_5qef5td_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl5g8f9c4f30p4), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_693n145(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_693n145 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s1ao1bhvv2j2o));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(11));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl2qal2i0dmdum), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_693n145_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_693n145 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s1ao1bhvv2j2o));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(11));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl2qal2i0dmdum), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_d3hp9b9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_d3hp9b9 F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sf8fqqp3uol4k));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_e55tuqo((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl1bh0s5ll1m9j), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_d3hp9b9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_d3hp9b9 F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sf8fqqp3uol4k));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_e55tuqo_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl1bh0s5ll1m9j), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_hnel48u(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_hnel48u F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5m5tvcmsg89d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b0_1 t4 = gm_f_write_oepvt6a((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tpli7ohq5o5sj5n), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_hnel48u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_hnel48u F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5m5tvcmsg89d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b0_1 t4 = gm_f_write_oepvt6a_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tpli7ohq5o5sj5n), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_i1q1ngf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_write_i1q1ngf F;
    void * gm_l0; /* l */
    gm_tcc1rq4n1avb2 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tcc1rq4n1avb2 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s1084tnhppkas));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_b0_1 t5 = gm_f_write_lldn1qi((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl60na9lt7qpkj), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_i1q1ngf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_write_i1q1ngf F;
    void * gm_l0; /* l */
    gm_tcc1rq4n1avb2 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tcc1rq4n1avb2 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s1084tnhppkas));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_b0_1 t5 = gm_f_write_lldn1qi_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl60na9lt7qpkj), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kdohjha(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_kdohjha F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sjg5j2pikm3b3));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl0nkr24e0pbov), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kdohjha_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_kdohjha F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sjg5j2pikm3b3));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl0nkr24e0pbov), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mbtlbvg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_mbtlbvg F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sijs25uglkpn8));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplt129oa9ve3j7), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mbtlbvg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_mbtlbvg F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sijs25uglkpn8));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplt129oa9ve3j7), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_otifoq9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_otifoq9 F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sul4bd43gk4bq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b0_1 t4 = gm_f_write_oepvt6a((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplh8soes50a6ps), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_otifoq9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_otifoq9 F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sul4bd43gk4bq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b0_1 t4 = gm_f_write_oepvt6a_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplh8soes50a6ps), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qsbquo0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b0_1 a1) {
    struct gm_fr_write_qsbquo0 F;
    void * gm_l0; /* l */
    gm_b0_1 gm_l1; /* args */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn7tl9jolqoj1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b0_1 t4 = gm_f_write_rt0ssbo((void *)NULL, cx, NULL, t2, GM_ZERO(gm_b0_1), ((void *)&gm_tplqbbmojia0cmf), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qsbquo0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b0_1 a1) {
    struct gm_fr_write_qsbquo0 F;
    void * gm_l0; /* l */
    gm_b0_1 gm_l1; /* args */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn7tl9jolqoj1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b0_1 t4 = gm_f_write_rt0ssbo_sso7d0d((void *)NULL, cx, NULL, t2, GM_ZERO(gm_b0_1), ((void *)&gm_tplqbbmojia0cmf), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rt0ssbo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b0_1 a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_write_rt0ssbo F;
    gm_b0_1 gm_l1; /* args */
    gm_b0_1 gm_l2; /* <tmp> */
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l3 = a2;
    gm_l4 = a3;
    gm_closure t2 = ((gm_closure){(void *)gm_f_fn_nalpcer, (void *)&F.h, cx});
    void * t3 = gm_l3;
    const gm_tmpl *tp4 = (const gm_tmpl *)(t3);
    gm_closure t5 = t2;
    gm_node *ccx6 = t5.cx;
    for (uint32_t k4 = 0;; k4++) {
        if ((tp4->text[k4].len != 0 && gm_pf0aqhubr4up(t5.code, t5.env, ccx6, tp4->text[k4].ptr, tp4->text[k4].len))) {
            goto gm_lad;
        }
        if (k4 == tp4->n) break;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rt0ssbo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b0_1 a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_write_rt0ssbo F;
    gm_b0_1 gm_l1; /* args */
    gm_b0_1 gm_l2; /* <tmp> */
    void * gm_l3; /* template */
    gm_b16_8 gm_l4; /* template_text */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l3 = a2;
    gm_l4 = a3;
    gm_closure t2 = ((gm_closure){(void *)gm_f_fn_nalpcer, (void *)&F.h, cx});
    void * t3 = gm_l3;
    const gm_tmpl *tp4 = (const gm_tmpl *)(t3);
    gm_closure t5 = t2;
    gm_node *ccx6 = t5.cx;
    for (uint32_t k4 = 0;; k4++) {
        if ((tp4->text[k4].len != 0 && gm_pf0aqhubr4up(t5.code, t5.env, ccx6, tp4->text[k4].ptr, tp4->text[k4].len))) {
            goto gm_lad;
        }
        if (k4 == tp4->n) break;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tc1t5b3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tb31k5l794t7p a1) {
    struct gm_fr_write_tc1t5b3 F;
    void * gm_l0; /* l */
    gm_tb31k5l794t7p gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tb31k5l794t7p t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s7i24voprblej));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(6));
    gm_b0_1 t5 = gm_f_write_jhfpnbl((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpldjbe17jhbkpg), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tc1t5b3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tb31k5l794t7p a1) {
    struct gm_fr_write_tc1t5b3 F;
    void * gm_l0; /* l */
    gm_tb31k5l794t7p gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tb31k5l794t7p t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s7i24voprblej));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(6));
    gm_b0_1 t5 = gm_f_write_jhfpnbl_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpldjbe17jhbkpg), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tgsrgjk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_tgsrgjk F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s9po3krkcue72));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_e55tuqo((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplfm527r729efa), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tgsrgjk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_tgsrgjk F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s9po3krkcue72));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_e55tuqo_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplfm527r729efa), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_dump_rltqf78(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_dump_rltqf78 F;
    void * gm_l0; /* s */
    void * gm_l1; /* f */
    gm_b16_8 gm_l2; /* label */
    gm_b16_8 gm_l4; /* names */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    gm_t0o0svomecjg6 gm_l8; /* l */
    gm_b16_8 gm_l10; /* name */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    gm_t88rcucg1b7uk gm_l14; /* t */
    GM_STACK_CHECK(&F, 1487u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tdgfduqjheqdm gm_l15;
    gm_tcc60o56o5n9g gm_l16;
    gm_tlcm4lvu3g1a8 gm_l17;
    {
        void * t12 = gm_l0;
        void * t13 = gm_l1;
        gm_trqfvmjtt4sij t14;
        gm_f_list_uvfu1k1((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5sh07q4kf0de t15;
        GM_ST(void *, ((uint8_t *)&t15 + 0), t12);
        GM_ST(void *, ((uint8_t *)&t15 + 8), t13);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t15 + 16), t14);
        F.l3 = t15;
    }
    {
        void * t16 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t17 = gm_l2;
        void * t18 = gm_l1;
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t18) + 88));
        gm_tommf4j9upomc t20;
        GM_ST(uint32_t, (uint8_t *)&t20 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t20 + 0), t17);
        GM_ST(uint32_t, ((uint8_t *)&t20 + 16), t19);
        gm_b16_8 t21 = gm_f_format_afn1q7g((void *)NULL, cx, NULL, &t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
        gm_b0_1 t23 = gm_f_line_8gurres((void *)NULL, cx, NULL, t16, ((uint64_t)0ULL), t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t24 = gm_l0;
        void * t25 = gm_l1;
        uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)t25));
        gm_f_def_of_m512sbu((void *)&gm_l15, t24, t26);
    }
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 24));
    gm_l4 = t27;
    void * t28 = gm_l1;
    gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t28) + 8));
    gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
    gm_l5 = t30;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t31 = gm_l6;
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t33 = (t31 < t32);
            if (!t33) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t34 = gm_l6;
                    void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t37 = gm_l6;
                    gm_t0o0svomecjg6 t38 = GM_LD(gm_t0o0svomecjg6, (((uint8_t *)t35) + (uintptr_t)t37 * 32));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l16 + 0), t34);
                    GM_ST(gm_t0o0svomecjg6, ((uint8_t *)&gm_l16 + 8), t38);
                }
                {
                    {
                        uint64_t t39 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                        gm_l7 = t39;
                        {
                            memmove(((uint8_t *)&gm_l8), (((uint8_t *)&gm_l16) + 8), 32);
                        }
                        {
                            gm_trqfvmjtt4sij t40;
                            gm_f_list_uvfu1k1((void *)&t40, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l9 = t40;
                        }
                        uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 24));
                        if (t41) {
                            void * t42 = (void *)((uint8_t *)&F.l9);
                            gm_b16_8 t43;
                            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sg9q01iq4gs6d));
                            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(6));
                            gm_b0_1 t44 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t42, t43);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 25));
                        if (t45) {
                            void * t46 = (void *)((uint8_t *)&F.l9);
                            gm_b16_8 t47;
                            GM_ST(void *, (uint8_t *)&t47, (void *)(gm_ss4e1np28qvnl));
                            GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(10));
                            gm_b0_1 t48 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t46, t47);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 26));
                        if (t49) {
                            void * t50 = (void *)((uint8_t *)&F.l9);
                            gm_b16_8 t51;
                            GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s5magefo2cq54));
                            GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(9));
                            gm_b0_1 t52 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t50, t51);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 27));
                        if (t53) {
                            void * t54 = (void *)((uint8_t *)&F.l9);
                            gm_b16_8 t55;
                            GM_ST(void *, (uint8_t *)&t55, (void *)(gm_sqrd7hn8ek7nr));
                            GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(10));
                            gm_b0_1 t56 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t54, t55);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint64_t t57 = gm_l7;
                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t59 = (t57 < t58);
                        if (t59) {
                            void * t60 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t62 = gm_l7;
                            gm_b16_8 t63 = GM_LD(gm_b16_8, (((uint8_t *)t60) + (uintptr_t)t62 * 40));
                            gm_l10 = t63;
                        } else {
                            gm_b16_8 t64;
                            GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sfdbfrv46lihd));
                            GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(1));
                            gm_l10 = t64;
                        }
                        {
                            void * t65 = (void *)((uint8_t *)&F.l3);
                            uint64_t t66 = gm_l7;
                            gm_b16_8 t67 = gm_l10;
                            void * t68 = gm_l0;
                            gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
                            gm_b16_8 t70 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t68, t69);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                            gm_tqf6mlug120km t72;
                            GM_ST(uint64_t, ((uint8_t *)&t72 + 0), t66);
                            GM_ST(gm_b16_8, ((uint8_t *)&t72 + 8), t67);
                            GM_ST(gm_b16_8, ((uint8_t *)&t72 + 24), t70);
                            GM_ST(gm_b16_8, ((uint8_t *)&t72 + 40), t71);
                            gm_b16_8 t73 = gm_f_format_vpku6cq((void *)NULL, cx, NULL, &t72);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&t73));
                            gm_b0_1 t75 = gm_f_line_8gurres((void *)NULL, cx, NULL, t65, ((uint64_t)1ULL), t74);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 23, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t76 = gm_l6;
            uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t77;
        }
    }
gm_lb1:;
    void * t78 = gm_l1;
    gm_b16_8 t79 = GM_LD(gm_b16_8, (((uint8_t *)t78) + 24));
    gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
    gm_l11 = t80;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t81 = gm_l12;
            uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t83 = (t81 < t82);
            if (!t83) {
                goto gm_lb6;
            }
            {
                uint64_t t84 = gm_l12;
                void * t85 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t87 = gm_l12;
                gm_t88rcucg1b7uk t88 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t85) + (uintptr_t)t87 * 4));
                gm_tlcm4lvu3g1a8 t89;
                GM_ST(uint32_t, (uint8_t *)&t89 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t89 + 0), t84);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t89 + 8), t88);
                gm_l17 = t89;
                {
                    {
                        uint64_t t90 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
                        gm_l13 = t90;
                        gm_t88rcucg1b7uk t91 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l17) + 8));
                        gm_l14 = t91;
                        void * t92 = (void *)((uint8_t *)&F.l3);
                        uint64_t t93 = gm_l13;
                        void * t94 = gm_l0;
                        gm_t88rcucg1b7uk t95 = gm_l14;
                        gm_b16_8 t96 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t94, t95);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tf1bjg81u0glv t97;
                        GM_ST(uint64_t, ((uint8_t *)&t97 + 0), t93);
                        GM_ST(gm_b16_8, ((uint8_t *)&t97 + 8), t96);
                        gm_b16_8 t98 = gm_f_format_pv2p696((void *)NULL, cx, NULL, &t97);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&t98));
                        gm_b0_1 t100 = gm_f_line_8gurres((void *)NULL, cx, NULL, t92, ((uint64_t)1ULL), t99);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 32, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t101 = gm_l12;
            uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t102;
        }
    }
gm_lb6:;
    void * t103 = (void *)((uint8_t *)&F.l3);
    void * t104 = gm_l0;
    void * t105 = gm_l1;
    gm_t88rcucg1b7uk t106 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t105) + 40));
    gm_b16_8 t107 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t104, t106);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t108;
    GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t107);
    gm_b16_8 t109 = gm_f_format_8k3m4s1((void *)NULL, cx, NULL, t108);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
    gm_b0_1 t111 = gm_f_line_8gurres((void *)NULL, cx, NULL, t103, ((uint64_t)1ULL), t110);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t112 = (void *)((uint8_t *)&F.l3);
    void * t113 = gm_l1;
    gm_b16_8 t114 = GM_LD(gm_b16_8, (((uint8_t *)t113) + 48));
    gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
    gm_b0_1 t116 = gm_f_show_insts_86phh1q((void *)NULL, cx, NULL, t112, ((uint64_t)1ULL), t115);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t117 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 16));
    gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)&t117));
    F.ret = t118;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_dump_rltqf78_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_dump_rltqf78 F;
    void * gm_l0; /* s */
    void * gm_l1; /* f */
    gm_b16_8 gm_l2; /* label */
    gm_b16_8 gm_l4; /* names */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    gm_t0o0svomecjg6 gm_l8; /* l */
    gm_b16_8 gm_l10; /* name */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    gm_t88rcucg1b7uk gm_l14; /* t */
    GM_STACK_CHECK(&F, 1487u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tdgfduqjheqdm gm_l15;
    gm_tcc60o56o5n9g gm_l16;
    gm_tlcm4lvu3g1a8 gm_l17;
    {
        void * t12 = gm_l0;
        void * t13 = gm_l1;
        gm_trqfvmjtt4sij t14;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5sh07q4kf0de t15;
        GM_ST(void *, ((uint8_t *)&t15 + 0), t12);
        GM_ST(void *, ((uint8_t *)&t15 + 8), t13);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t15 + 16), t14);
        F.l3 = t15;
    }
    {
        void * t16 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t17 = gm_l2;
        void * t18 = gm_l1;
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t18) + 88));
        gm_tommf4j9upomc t20;
        GM_ST(uint32_t, (uint8_t *)&t20 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t20 + 0), t17);
        GM_ST(uint32_t, ((uint8_t *)&t20 + 16), t19);
        gm_b16_8 t21 = gm_f_format_afn1q7g_sso7d0d((void *)NULL, cx, NULL, &t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
        gm_b0_1 t23 = gm_f_line_8gurres_sso7d0d((void *)NULL, cx, NULL, t16, ((uint64_t)0ULL), t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t24 = gm_l0;
        void * t25 = gm_l1;
        uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)t25));
        gm_f_def_of_m512sbu((void *)&gm_l15, t24, t26);
    }
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 24));
    gm_l4 = t27;
    void * t28 = gm_l1;
    gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t28) + 8));
    gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
    gm_l5 = t30;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t31 = gm_l6;
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t33 = (t31 < t32);
            if (!t33) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t34 = gm_l6;
                    void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t37 = gm_l6;
                    gm_t0o0svomecjg6 t38 = GM_LD(gm_t0o0svomecjg6, (((uint8_t *)t35) + (uintptr_t)t37 * 32));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l16 + 0), t34);
                    GM_ST(gm_t0o0svomecjg6, ((uint8_t *)&gm_l16 + 8), t38);
                }
                {
                    {
                        uint64_t t39 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                        gm_l7 = t39;
                        {
                            memmove(((uint8_t *)&gm_l8), (((uint8_t *)&gm_l16) + 8), 32);
                        }
                        {
                            gm_trqfvmjtt4sij t40;
                            gm_f_list_uvfu1k1_sso7d0d((void *)&t40, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l9 = t40;
                        }
                        uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 24));
                        if (t41) {
                            void * t42 = (void *)((uint8_t *)&F.l9);
                            gm_b16_8 t43;
                            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sg9q01iq4gs6d));
                            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(6));
                            gm_b0_1 t44 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t42, t43);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 25));
                        if (t45) {
                            void * t46 = (void *)((uint8_t *)&F.l9);
                            gm_b16_8 t47;
                            GM_ST(void *, (uint8_t *)&t47, (void *)(gm_ss4e1np28qvnl));
                            GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(10));
                            gm_b0_1 t48 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t46, t47);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 26));
                        if (t49) {
                            void * t50 = (void *)((uint8_t *)&F.l9);
                            gm_b16_8 t51;
                            GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s5magefo2cq54));
                            GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(9));
                            gm_b0_1 t52 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t50, t51);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 27));
                        if (t53) {
                            void * t54 = (void *)((uint8_t *)&F.l9);
                            gm_b16_8 t55;
                            GM_ST(void *, (uint8_t *)&t55, (void *)(gm_sqrd7hn8ek7nr));
                            GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(10));
                            gm_b0_1 t56 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t54, t55);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint64_t t57 = gm_l7;
                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t59 = (t57 < t58);
                        if (t59) {
                            void * t60 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t62 = gm_l7;
                            gm_b16_8 t63 = GM_LD(gm_b16_8, (((uint8_t *)t60) + (uintptr_t)t62 * 40));
                            gm_l10 = t63;
                        } else {
                            gm_b16_8 t64;
                            GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sfdbfrv46lihd));
                            GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(1));
                            gm_l10 = t64;
                        }
                        {
                            void * t65 = (void *)((uint8_t *)&F.l3);
                            uint64_t t66 = gm_l7;
                            gm_b16_8 t67 = gm_l10;
                            void * t68 = gm_l0;
                            gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
                            gm_b16_8 t70 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t68, t69);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                            gm_tqf6mlug120km t72;
                            GM_ST(uint64_t, ((uint8_t *)&t72 + 0), t66);
                            GM_ST(gm_b16_8, ((uint8_t *)&t72 + 8), t67);
                            GM_ST(gm_b16_8, ((uint8_t *)&t72 + 24), t70);
                            GM_ST(gm_b16_8, ((uint8_t *)&t72 + 40), t71);
                            gm_b16_8 t73 = gm_f_format_vpku6cq_sso7d0d((void *)NULL, cx, NULL, &t72);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&t73));
                            gm_b0_1 t75 = gm_f_line_8gurres_sso7d0d((void *)NULL, cx, NULL, t65, ((uint64_t)1ULL), t74);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 23, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t76 = gm_l6;
            uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t77;
        }
    }
gm_lb1:;
    void * t78 = gm_l1;
    gm_b16_8 t79 = GM_LD(gm_b16_8, (((uint8_t *)t78) + 24));
    gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
    gm_l11 = t80;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t81 = gm_l12;
            uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t83 = (t81 < t82);
            if (!t83) {
                goto gm_lb6;
            }
            {
                uint64_t t84 = gm_l12;
                void * t85 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t87 = gm_l12;
                gm_t88rcucg1b7uk t88 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t85) + (uintptr_t)t87 * 4));
                gm_tlcm4lvu3g1a8 t89;
                GM_ST(uint32_t, (uint8_t *)&t89 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t89 + 0), t84);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t89 + 8), t88);
                gm_l17 = t89;
                {
                    {
                        uint64_t t90 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
                        gm_l13 = t90;
                        gm_t88rcucg1b7uk t91 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l17) + 8));
                        gm_l14 = t91;
                        void * t92 = (void *)((uint8_t *)&F.l3);
                        uint64_t t93 = gm_l13;
                        void * t94 = gm_l0;
                        gm_t88rcucg1b7uk t95 = gm_l14;
                        gm_b16_8 t96 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t94, t95);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tf1bjg81u0glv t97;
                        GM_ST(uint64_t, ((uint8_t *)&t97 + 0), t93);
                        GM_ST(gm_b16_8, ((uint8_t *)&t97 + 8), t96);
                        gm_b16_8 t98 = gm_f_format_pv2p696_sso7d0d((void *)NULL, cx, NULL, &t97);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&t98));
                        gm_b0_1 t100 = gm_f_line_8gurres_sso7d0d((void *)NULL, cx, NULL, t92, ((uint64_t)1ULL), t99);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 32, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t101 = gm_l12;
            uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t102;
        }
    }
gm_lb6:;
    void * t103 = (void *)((uint8_t *)&F.l3);
    void * t104 = gm_l0;
    void * t105 = gm_l1;
    gm_t88rcucg1b7uk t106 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t105) + 40));
    gm_b16_8 t107 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t104, t106);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t108;
    GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t107);
    gm_b16_8 t109 = gm_f_format_8k3m4s1_sso7d0d((void *)NULL, cx, NULL, t108);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
    gm_b0_1 t111 = gm_f_line_8gurres_sso7d0d((void *)NULL, cx, NULL, t103, ((uint64_t)1ULL), t110);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t112 = (void *)((uint8_t *)&F.l3);
    void * t113 = gm_l1;
    gm_b16_8 t114 = GM_LD(gm_b16_8, (((uint8_t *)t113) + 48));
    gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
    gm_b0_1 t116 = gm_f_show_insts_86phh1q_sso7d0d((void *)NULL, cx, NULL, t112, ((uint64_t)1ULL), t115);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t117 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 16));
    gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)&t117));
    F.ret = t118;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_6m24s4d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_label_ja5uug4(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_fn_label_ja5uug4 F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* sig */
    gm_tiilmfd16v3fc gm_l3; /* inst */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t88rcucg1b7uk gm_l7; /* a */
    void * gm_l8; /* file */
    gm_tcc1rq4n1avb2 gm_l9; /* lc */
    GM_STACK_CHECK(&F, 731u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 456));
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 456) + 8));
    uint32_t t12 = gm_l1;
    if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_src8gllqrkopso0, 341, 13);
    void * t13 = (void *)(((uint8_t *)t10) + (uintptr_t)t12 * 200);
    gm_l2 = t13;
    {
        {
            {
                void * t14 = gm_l2;
                uint8_t t15 = (uint8_t)(((((uint8_t *)t14) + 96))[24] != 0);
                if (!t15) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&gm_l3), (((uint8_t *)t14) + 96), 24);
            }
            {
                gm_trqfvmjtt4sij t16;
                gm_f_list_epvducg((void *)&t16, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l4 = t16;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
            gm_l5 = t17;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t18 = gm_l6;
                    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t20 = (t18 < t19);
                    if (!t20) {
                        goto gm_lb3;
                    }
                    {
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t23 = gm_l6;
                        {
                            {
                                gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t21) + (uintptr_t)t23 * 4));
                                gm_l7 = t24;
                                void * t25 = (void *)((uint8_t *)&F.l4);
                                void * t26 = gm_l0;
                                gm_t88rcucg1b7uk t27 = gm_l7;
                                gm_b16_8 t28 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t26, t27);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t29 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t25, t28);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 344, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t30 = gm_l6;
                    uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t31;
                }
            }
gm_lb3:;
            {
                void * t32 = gm_l0;
                uint32_t t33 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                gm_b16_8 t34 = gm_f_fn_label_ja5uug4((void *)NULL, cx, NULL, t32, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
                gm_b16_8 t37;
                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_sg5gdnrith2i6));
                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(2));
                gm_b16_8 t38 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t36, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t39;
                GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t34);
                GM_ST(gm_b16_8, ((uint8_t *)&t39 + 16), t38);
                gm_b16_8 t40 = gm_f_format_licpkoa((void *)NULL, cx, NULL, &t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
                F.ret = t41;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t42 = gm_l2;
    gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t42) + 16));
    gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t45 = (gm_eqff85ac10o3(((uint8_t *)&t43), ((uint8_t *)&t44)));
    if (t45) {
        void * t46 = gm_l2;
        gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)t46));
        F.ret = t47;
        goto gm_fret;
    }
    void * t48 = gm_l0;
    void * t49 = GM_LD(void *, ((uint8_t *)t48));
    void * t50 = GM_LD(void *, ((uint8_t *)t49));
    void * t51 = gm_l2;
    uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t51) + 16));
    void * t53 = gm_f_file_o15fqku(t50, t52);
    gm_l8 = t53;
    void * t54 = gm_l8;
    void * t55 = gm_l2;
    uint32_t t56 = GM_LD(uint32_t, ((((uint8_t *)t55) + 16) + 4));
    gm_tcc1rq4n1avb2 t57 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t54, t56));
    gm_l9 = t57;
    void * t58 = gm_l2;
    gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)t58));
    void * t60 = gm_l8;
    gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)t60));
    uint32_t t62 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
    uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 4));
    gm_thrm96fhhdpt5 t64;
    GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t59);
    GM_ST(gm_b16_8, ((uint8_t *)&t64 + 16), t61);
    GM_ST(uint32_t, ((uint8_t *)&t64 + 32), t62);
    GM_ST(uint32_t, ((uint8_t *)&t64 + 36), t63);
    gm_b16_8 t65 = gm_f_format_v73fu0j((void *)NULL, cx, NULL, &t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
    F.ret = t66;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_label_ja5uug4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_fn_label_ja5uug4 F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* sig */
    gm_tiilmfd16v3fc gm_l3; /* inst */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t88rcucg1b7uk gm_l7; /* a */
    void * gm_l8; /* file */
    gm_tcc1rq4n1avb2 gm_l9; /* lc */
    GM_STACK_CHECK(&F, 731u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 456));
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 456) + 8));
    uint32_t t12 = gm_l1;
    if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_src8gllqrkopso0, 341, 13);
    void * t13 = (void *)(((uint8_t *)t10) + (uintptr_t)t12 * 200);
    gm_l2 = t13;
    {
        {
            {
                void * t14 = gm_l2;
                uint8_t t15 = (uint8_t)(((((uint8_t *)t14) + 96))[24] != 0);
                if (!t15) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&gm_l3), (((uint8_t *)t14) + 96), 24);
            }
            {
                gm_trqfvmjtt4sij t16;
                gm_f_list_epvducg_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l4 = t16;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
            gm_l5 = t17;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t18 = gm_l6;
                    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t20 = (t18 < t19);
                    if (!t20) {
                        goto gm_lb3;
                    }
                    {
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t23 = gm_l6;
                        {
                            {
                                gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t21) + (uintptr_t)t23 * 4));
                                gm_l7 = t24;
                                void * t25 = (void *)((uint8_t *)&F.l4);
                                void * t26 = gm_l0;
                                gm_t88rcucg1b7uk t27 = gm_l7;
                                gm_b16_8 t28 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t26, t27);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t29 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t25, t28);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 344, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t30 = gm_l6;
                    uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t31;
                }
            }
gm_lb3:;
            {
                void * t32 = gm_l0;
                uint32_t t33 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                gm_b16_8 t34 = gm_f_fn_label_ja5uug4_sso7d0d((void *)NULL, cx, NULL, t32, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
                gm_b16_8 t37;
                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_sg5gdnrith2i6));
                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(2));
                gm_b16_8 t38 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t36, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t39;
                GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t34);
                GM_ST(gm_b16_8, ((uint8_t *)&t39 + 16), t38);
                gm_b16_8 t40 = gm_f_format_licpkoa_sso7d0d((void *)NULL, cx, NULL, &t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
                F.ret = t41;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t42 = gm_l2;
    gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t42) + 16));
    gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t45 = (gm_eqff85ac10o3(((uint8_t *)&t43), ((uint8_t *)&t44)));
    if (t45) {
        void * t46 = gm_l2;
        gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)t46));
        F.ret = t47;
        goto gm_fret;
    }
    void * t48 = gm_l0;
    void * t49 = GM_LD(void *, ((uint8_t *)t48));
    void * t50 = GM_LD(void *, ((uint8_t *)t49));
    void * t51 = gm_l2;
    uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t51) + 16));
    void * t53 = gm_f_file_o15fqku(t50, t52);
    gm_l8 = t53;
    void * t54 = gm_l8;
    void * t55 = gm_l2;
    uint32_t t56 = GM_LD(uint32_t, ((((uint8_t *)t55) + 16) + 4));
    gm_tcc1rq4n1avb2 t57 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t54, t56));
    gm_l9 = t57;
    void * t58 = gm_l2;
    gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)t58));
    void * t60 = gm_l8;
    gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)t60));
    uint32_t t62 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
    uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 4));
    gm_thrm96fhhdpt5 t64;
    GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t59);
    GM_ST(gm_b16_8, ((uint8_t *)&t64 + 16), t61);
    GM_ST(uint32_t, ((uint8_t *)&t64 + 32), t62);
    GM_ST(uint32_t, ((uint8_t *)&t64 + 36), t63);
    gm_b16_8 t65 = gm_f_format_v73fu0j_sso7d0d((void *)NULL, cx, NULL, &t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
    F.ret = t66;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fn_s77gu7j(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fn_s77gu7j F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    gm_tl874t2atnlh3 gm_l2; /* x */
    gm_tl874t2atnlh3 gm_l3; /* y */
    GM_STACK_CHECK_SHALLOW(&F, 217u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lowerable_fns_9bu7hpv *)((&F.h)->up))->l0));
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 456));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 456) + 8));
    void * t5 = gm_l0;
    uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)t5));
    if ((uintptr_t)t6 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t6, t4, gm_src8gllqrkopso0, 304, 14);
    gm_tl874t2atnlh3 t7 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t3) + (uintptr_t)t6 * 200) + 16));
    gm_l2 = t7;
    void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lowerable_fns_9bu7hpv *)((&F.h)->up))->l0));
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 456));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 456) + 8));
    void * t11 = gm_l1;
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)t11));
    if ((uintptr_t)t12 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t12, t10, gm_src8gllqrkopso0, 305, 14);
    gm_tl874t2atnlh3 t13 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t9) + (uintptr_t)t12 * 200) + 16));
    gm_l3 = t13;
    uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
    uint32_t t15 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
    uint8_t t16 = (!(t14 == t15));
    if (t16) {
        uint32_t t17 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
        uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
        uint8_t t19 = (t17 < t18);
        F.ret = t19;
        goto gm_fret;
    }
    uint32_t t20 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
    uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
    uint8_t t22 = (!(t20 == t21));
    if (t22) {
        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
        uint8_t t25 = (t23 < t24);
        F.ret = t25;
        goto gm_fret;
    }
    uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
    uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t28 = (!(t26 == t27));
    if (t28) {
        uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
        uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t31 = (t29 < t30);
        F.ret = t31;
        goto gm_fret;
    }
    void * t32 = gm_l0;
    uint32_t t33 = GM_LD(uint32_t, ((uint8_t *)t32));
    void * t34 = gm_l1;
    uint32_t t35 = GM_LD(uint32_t, ((uint8_t *)t34));
    uint8_t t36 = (t33 < t35);
    F.ret = t36;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_generic_context_46gdt1q(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_generic_context_46gdt1q F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* b */
    gm_t9805qtonbsag gm_l4; /* at */
    uint32_t gm_l5; /* g */
    void * gm_l6; /* sig */
    GM_STACK_CHECK(&F, 342u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l7;
    uint8_t gm_l8;
    gm_t9805qtonbsag gm_l9;
    {
        {
            uint32_t t15 = gm_l1;
            uint64_t t16 = (uint64_t)t15;
            void * t17 = gm_l0;
            uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t17) + 496) + 8));
            uint8_t t19 = (t16 < t18);
            if (!t19) {
                goto gm_lb2;
            }
            void * t20 = gm_l0;
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 456));
            uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 456) + 8));
            uint32_t t23 = gm_l1;
            if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_src8gllqrkopso0, 319, 34);
            {
                {
                    uint8_t t24 = (uint8_t)((((((uint8_t *)t21) + (uintptr_t)t23 * 200) + 96))[24] != 0);
                    if (t24) {
                        goto gm_lb4;
                    }
                    gm_l7 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l7 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 319, 34);
            }
gm_lb3:;
            uint8_t t25 = gm_l7;
            if (!t25) {
                goto gm_lb2;
            }
            {
                {
                    void * t26 = gm_l0;
                    void * t27 = GM_LD(void *, (((uint8_t *)t26) + 496));
                    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t26) + 496) + 8));
                    uint32_t t29 = gm_l1;
                    if ((uintptr_t)t29 >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)t29, t28, gm_src8gllqrkopso0, 320, 17);
                    uint8_t t30 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t27) + (uintptr_t)t29 * 64) + 40)) != 0);
                    if (!t30) {
                        goto gm_lb7;
                    }
                    void * t31 = GM_LD(void *, ((((uint8_t *)t27) + (uintptr_t)t29 * 64) + 40));
                    gm_l2 = t31;
                    F.l3 = ((uint8_t)0);
                    void * t32 = gm_l2;
                    gm_closure t33 = ((gm_closure){(void *)gm_f_fn_6m24s4d, (void *)&F.h, cx});
                    gm_f_visit_terhk74(t32, t33);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t34 = F.l3;
                    if (t34) {
                        F.ret = ((uint8_t)1);
                        goto gm_fret;
                    }
                    goto gm_lb6;
                }
gm_lb7:;
            }
gm_lb6:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    uint32_t t35 = gm_l1;
    gm_t9805qtonbsag t36;
    GM_ST(uint8_t, (uint8_t *)&t36 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t36 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t36), t35);
    ((uint8_t *)&t36)[4] = 1;
    gm_l4 = t36;
    {
        for (;;) {
            uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
            if (!t38) {
                goto gm_lb8;
            }
            uint32_t t39 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
            gm_l5 = t39;
            {
                void * t40 = gm_l0;
                void * t41 = GM_LD(void *, (((uint8_t *)t40) + 456));
                uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t40) + 456) + 8));
                uint32_t t43 = gm_l5;
                if ((uintptr_t)t43 >= (uintptr_t)(t42)) gm_trap_index((uintptr_t)t43, t42, gm_src8gllqrkopso0, 330, 17);
                void * t44 = (void *)(((uint8_t *)t41) + (uintptr_t)t43 * 200);
                gm_l6 = t44;
                void * t45 = gm_l6;
                {
                    {
                        uint8_t t46 = (uint8_t)(((((uint8_t *)t45) + 96))[24] != 0);
                        if (t46) {
                            goto gm_lb12;
                        }
                        gm_l8 = ((uint8_t)0);
                        goto gm_lb11;
                    }
gm_lb12:;
                    {
                        gm_l8 = ((uint8_t)1);
                        goto gm_lb11;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 331, 12);
                }
gm_lb11:;
                uint8_t t47 = gm_l8;
                if (t47) {
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
                void * t48 = gm_l6;
                uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t48) + 80) + 8));
                uint8_t t50 = (t49 > ((uint64_t)0ULL));
                if (t50) {
                    F.ret = ((uint8_t)1);
                    goto gm_fret;
                }
                uint32_t t51 = gm_l5;
                uint64_t t52 = (uint64_t)t51;
                void * t53 = gm_l0;
                uint64_t t54 = GM_LD(uint64_t, ((((uint8_t *)t53) + 496) + 8));
                uint8_t t55 = (t52 < t54);
                if (t55) {
                    void * t56 = gm_l0;
                    void * t57 = GM_LD(void *, (((uint8_t *)t56) + 496));
                    uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t56) + 496) + 8));
                    uint32_t t59 = gm_l5;
                    if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_src8gllqrkopso0, 333, 42);
                    gm_t9805qtonbsag t60 = GM_LD(gm_t9805qtonbsag, ((((uint8_t *)t57) + (uintptr_t)t59 * 64) + 48));
                    gm_l9 = t60;
                } else {
                    gm_t9805qtonbsag t61;
                    memset(&t61, 0, sizeof t61);
                    gm_l9 = t61;
                }
                gm_t9805qtonbsag t62 = gm_l9;
                gm_l4 = t62;
            }
gm_lb10:;
        }
    }
gm_lb8:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_8gurres(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_line_8gurres F;
    void * gm_l0; /* d */
    uint64_t gm_l1; /* depth */
    gm_b16_8 gm_l2; /* text */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t7 = gm_l1;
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
                        void * t11 = gm_l0;
                        void * t12 = (void *)(((uint8_t *)t11) + 16);
                        gm_b16_8 t13;
                        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_sgankvlme129s));
                        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(2));
                        gm_b0_1 t14 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t12, t13);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 45, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t15 = gm_l4;
            uint64_t t16 = (uint64_t)((uint64_t)t15 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t16;
        }
    }
gm_lb1:;
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 16);
    gm_b16_8 t19 = gm_l2;
    gm_b0_1 t20 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 16);
    gm_b0_1 t23 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t22, ((uint8_t)10ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_8gurres_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_line_8gurres F;
    void * gm_l0; /* d */
    uint64_t gm_l1; /* depth */
    gm_b16_8 gm_l2; /* text */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t7 = gm_l1;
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
                        void * t11 = gm_l0;
                        void * t12 = (void *)(((uint8_t *)t11) + 16);
                        gm_b16_8 t13;
                        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_sgankvlme129s));
                        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(2));
                        gm_b0_1 t14 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t12, t13);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 45, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t15 = gm_l4;
            uint64_t t16 = (uint64_t)((uint64_t)t15 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t16;
        }
    }
gm_lb1:;
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 16);
    gm_b16_8 t19 = gm_l2;
    gm_b0_1 t20 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 16);
    gm_b0_1 t23 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t22, ((uint8_t)10ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_lowerable_fns_9bu7hpv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lowerable_fns_9bu7hpv F;
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    uint32_t gm_l5; /* f */
    void * gm_l6; /* sig */
    gm_tl874t2atnlh3 gm_l7; /* span */
    gm_tiilmfd16v3fc gm_l8; /* inst */
    GM_STACK_CHECK(&F, 552u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    uint8_t gm_l9;
    uint8_t gm_l10;
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_go2qg0b((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t12;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t13 = F.l0;
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t13) + 456) + 8));
    gm_l2 = t14;
    {
        for (;;) {
            uint64_t t16 = gm_l3;
            uint64_t t17 = gm_l2;
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t19 = gm_l3;
                        gm_l4 = t19;
                        uint64_t t20 = gm_l4;
                        if (!((uint64_t)(t20) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src8gllqrkopso0, 292, 14);
                        uint32_t t21 = (uint32_t)t20;
                        gm_l5 = t21;
                        void * t22 = F.l0;
                        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 456));
                        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 456) + 8));
                        uint64_t t25 = gm_l4;
                        if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_src8gllqrkopso0, 293, 17);
                        void * t26 = (void *)(((uint8_t *)t23) + (uintptr_t)t25 * 200);
                        gm_l6 = t26;
                        void * t27 = gm_l6;
                        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)t27));
                        gm_b16_8 t29;
                        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_stgqtu1f7bco8));
                        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(7));
                        uint8_t t30 = (gm_eq0iqiubfm7e(((uint8_t *)&t28), ((uint8_t *)&t29)));
                        if (t30) {
                            goto gm_lb3;
                        }
                        void * t31 = gm_l6;
                        gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t31) + 16));
                        gm_l7 = t32;
                        {
                            {
                                void * t33 = gm_l6;
                                uint8_t t34 = (uint8_t)(((((uint8_t *)t33) + 96))[24] != 0);
                                if (!t34) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&gm_l8), (((uint8_t *)t33) + 96), 24);
                                void * t35 = F.l0;
                                void * t36 = GM_LD(void *, (((uint8_t *)t35) + 456));
                                uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t35) + 456) + 8));
                                uint32_t t38 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                                if ((uintptr_t)t38 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t38, t37, gm_src8gllqrkopso0, 296, 42);
                                gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t36) + (uintptr_t)t38 * 200) + 16));
                                gm_l7 = t39;
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        gm_tl874t2atnlh3 t40 = gm_l7;
                        gm_tl874t2atnlh3 t41 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        uint8_t t42 = (gm_eqff85ac10o3(((uint8_t *)&t40), ((uint8_t *)&t41)));
                        if (t42) {
                            goto gm_lb3;
                        }
                        void * t43 = F.l0;
                        void * t44 = GM_LD(void *, ((uint8_t *)t43));
                        void * t45 = GM_LD(void *, ((uint8_t *)t44));
                        uint32_t t46 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
                        void * t47 = gm_f_file_o15fqku(t45, t46);
                        gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)t47));
                        gm_b16_8 t49;
                        GM_ST(void *, (uint8_t *)&t49, (void *)(gm_slmii6hjigrcr));
                        GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(6));
                        uint8_t t50 = gm_f_starts_with_6vvt01e(t48, t49);
                        if (t50) {
                            goto gm_lb3;
                        }
                        void * t51 = F.l0;
                        uint32_t t52 = gm_l5;
                        uint8_t t53 = gm_f_generic_context_46gdt1q(t51, t52);
                        if (t53) {
                            goto gm_lb3;
                        }
                        uint64_t t54 = gm_l4;
                        void * t55 = F.l0;
                        uint64_t t56 = GM_LD(uint64_t, ((((uint8_t *)t55) + 496) + 8));
                        uint8_t t57 = (t54 >= t56);
                        if (t57) {
                            gm_l9 = ((uint8_t)1);
                        } else {
                            void * t58 = F.l0;
                            void * t59 = GM_LD(void *, (((uint8_t *)t58) + 496));
                            uint64_t t60 = GM_LD(uint64_t, ((((uint8_t *)t58) + 496) + 8));
                            uint64_t t61 = gm_l4;
                            if ((uintptr_t)t61 >= (uintptr_t)(t60)) gm_trap_index((uintptr_t)t61, t60, gm_src8gllqrkopso0, 300, 31);
                            {
                                {
                                    uint8_t t62 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t59) + (uintptr_t)t61 * 64) + 40)) != 0);
                                    if (t62) {
                                        goto gm_lb9;
                                    }
                                    gm_l10 = ((uint8_t)1);
                                    goto gm_lb8;
                                }
gm_lb9:;
                                {
                                    gm_l10 = ((uint8_t)0);
                                    goto gm_lb8;
                                }
gm_lb10:;
                                gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 300, 31);
                            }
gm_lb8:;
                            uint8_t t63 = gm_l10;
                            gm_l9 = t63;
                        }
                        uint8_t t64 = gm_l9;
                        if (t64) {
                            goto gm_lb3;
                        }
                        void * t65 = (void *)((uint8_t *)&F.l1);
                        uint32_t t66 = gm_l5;
                        gm_b0_1 t67 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t65, t66);
                        if (gm_unw.kind) {
                            goto gm_ll15;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 291, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t68 = gm_l3;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t69;
        }
    }
    goto gm_ls70;
gm_ll15:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls70:;
gm_lb1:;
    gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_closure t72 = ((gm_closure){(void *)gm_f_fn_s77gu7j, (void *)&F.h, cx});
    gm_f_sort_by_egbtonb(t71, t72);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
__attribute__((aligned(4))) void gm_f_lowerable_fns_9bu7hpv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lowerable_fns_9bu7hpv F;
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    uint32_t gm_l5; /* f */
    void * gm_l6; /* sig */
    gm_tl874t2atnlh3 gm_l7; /* span */
    gm_tiilmfd16v3fc gm_l8; /* inst */
    GM_STACK_CHECK(&F, 552u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    uint8_t gm_l9;
    uint8_t gm_l10;
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_go2qg0b_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t12;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t13 = F.l0;
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t13) + 456) + 8));
    gm_l2 = t14;
    {
        for (;;) {
            uint64_t t16 = gm_l3;
            uint64_t t17 = gm_l2;
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t19 = gm_l3;
                        gm_l4 = t19;
                        uint64_t t20 = gm_l4;
                        if (!((uint64_t)(t20) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src8gllqrkopso0, 292, 14);
                        uint32_t t21 = (uint32_t)t20;
                        gm_l5 = t21;
                        void * t22 = F.l0;
                        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 456));
                        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 456) + 8));
                        uint64_t t25 = gm_l4;
                        if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_src8gllqrkopso0, 293, 17);
                        void * t26 = (void *)(((uint8_t *)t23) + (uintptr_t)t25 * 200);
                        gm_l6 = t26;
                        void * t27 = gm_l6;
                        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)t27));
                        gm_b16_8 t29;
                        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_stgqtu1f7bco8));
                        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(7));
                        uint8_t t30 = (gm_eq0iqiubfm7e(((uint8_t *)&t28), ((uint8_t *)&t29)));
                        if (t30) {
                            goto gm_lb3;
                        }
                        void * t31 = gm_l6;
                        gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t31) + 16));
                        gm_l7 = t32;
                        {
                            {
                                void * t33 = gm_l6;
                                uint8_t t34 = (uint8_t)(((((uint8_t *)t33) + 96))[24] != 0);
                                if (!t34) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&gm_l8), (((uint8_t *)t33) + 96), 24);
                                void * t35 = F.l0;
                                void * t36 = GM_LD(void *, (((uint8_t *)t35) + 456));
                                uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t35) + 456) + 8));
                                uint32_t t38 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                                if ((uintptr_t)t38 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t38, t37, gm_src8gllqrkopso0, 296, 42);
                                gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t36) + (uintptr_t)t38 * 200) + 16));
                                gm_l7 = t39;
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        gm_tl874t2atnlh3 t40 = gm_l7;
                        gm_tl874t2atnlh3 t41 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        uint8_t t42 = (gm_eqff85ac10o3(((uint8_t *)&t40), ((uint8_t *)&t41)));
                        if (t42) {
                            goto gm_lb3;
                        }
                        void * t43 = F.l0;
                        void * t44 = GM_LD(void *, ((uint8_t *)t43));
                        void * t45 = GM_LD(void *, ((uint8_t *)t44));
                        uint32_t t46 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
                        void * t47 = gm_f_file_o15fqku(t45, t46);
                        gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)t47));
                        gm_b16_8 t49;
                        GM_ST(void *, (uint8_t *)&t49, (void *)(gm_slmii6hjigrcr));
                        GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(6));
                        uint8_t t50 = gm_f_starts_with_6vvt01e(t48, t49);
                        if (t50) {
                            goto gm_lb3;
                        }
                        void * t51 = F.l0;
                        uint32_t t52 = gm_l5;
                        uint8_t t53 = gm_f_generic_context_46gdt1q(t51, t52);
                        if (t53) {
                            goto gm_lb3;
                        }
                        uint64_t t54 = gm_l4;
                        void * t55 = F.l0;
                        uint64_t t56 = GM_LD(uint64_t, ((((uint8_t *)t55) + 496) + 8));
                        uint8_t t57 = (t54 >= t56);
                        if (t57) {
                            gm_l9 = ((uint8_t)1);
                        } else {
                            void * t58 = F.l0;
                            void * t59 = GM_LD(void *, (((uint8_t *)t58) + 496));
                            uint64_t t60 = GM_LD(uint64_t, ((((uint8_t *)t58) + 496) + 8));
                            uint64_t t61 = gm_l4;
                            if ((uintptr_t)t61 >= (uintptr_t)(t60)) gm_trap_index((uintptr_t)t61, t60, gm_src8gllqrkopso0, 300, 31);
                            {
                                {
                                    uint8_t t62 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t59) + (uintptr_t)t61 * 64) + 40)) != 0);
                                    if (t62) {
                                        goto gm_lb9;
                                    }
                                    gm_l10 = ((uint8_t)1);
                                    goto gm_lb8;
                                }
gm_lb9:;
                                {
                                    gm_l10 = ((uint8_t)0);
                                    goto gm_lb8;
                                }
gm_lb10:;
                                gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 300, 31);
                            }
gm_lb8:;
                            uint8_t t63 = gm_l10;
                            gm_l9 = t63;
                        }
                        uint8_t t64 = gm_l9;
                        if (t64) {
                            goto gm_lb3;
                        }
                        void * t65 = (void *)((uint8_t *)&F.l1);
                        uint32_t t66 = gm_l5;
                        gm_b0_1 t67 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t65, t66);
                        if (gm_unw.kind) {
                            goto gm_ll15;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 291, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t68 = gm_l3;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t69;
        }
    }
    goto gm_ls70;
gm_ll15:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls70:;
gm_lb1:;
    gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_closure t72 = ((gm_closure){(void *)gm_f_fn_s77gu7j, (void *)&F.h, cx});
    gm_f_sort_by_egbtonb(t71, t72);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_program_dump_1hbikmr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_program_dump_1hbikmr F;
    void * gm_l0; /* s */
    uint8_t gm_l1; /* versions */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* f */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l11; /* e */
    GM_STACK_CHECK(&F, 652u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t12 = gm_l0;
        gm_f_lowerable_fns_9bu7hpv((void *)&F.l2, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t13 = gm_l0;
        gm_tl1d56p42ehrq t14;
        gm_f_context_l4fgtfp((void *)&t14, (void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t14;
    }
    uint8_t t15 = gm_l1;
    GM_ST(uint8_t, (((uint8_t *)&F.l3) + 48), t15);
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_uvfu1k1((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t16;
    }
    gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_l5 = t17;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l6;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t23 = gm_l6;
                {
                    {
                        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)t21) + (uintptr_t)t23 * 4));
                        gm_l7 = t24;
                        void * t25 = (void *)((uint8_t *)&F.l3);
                        uint32_t t26 = gm_l7;
                        gm_tnqqhluv9c9pn t27;
                        gm_f_lower_rh7s5j6((void *)&t27, (void *)NULL, cx, NULL, t25, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l8 = t27;
                        void * t28 = (void *)((uint8_t *)&F.l4);
                        void * t29 = gm_l0;
                        void * t30 = (void *)((uint8_t *)&F.l8);
                        void * t31 = gm_l0;
                        uint32_t t32 = gm_l7;
                        gm_b16_8 t33 = gm_f_fn_label_ja5uug4((void *)NULL, cx, NULL, t31, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t34 = gm_f_dump_rltqf78((void *)NULL, cx, NULL, t29, t30, t33);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t35 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t28, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t36 = gm_l0;
                        void * t37 = (void *)((uint8_t *)&F.l8);
                        gm_b16_8 t38 = gm_f_verify_i7mfe5h((void *)NULL, cx, NULL, t36, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l9 = t38;
                        gm_l10 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t39 = gm_l10;
                                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint8_t t41 = (t39 < t40);
                                if (!t41) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t42 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                    uint64_t t44 = gm_l10;
                                    {
                                        {
                                            gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t42) + (uintptr_t)t44 * 16));
                                            gm_l11 = t45;
                                            void * t46 = (void *)((uint8_t *)&F.l4);
                                            gm_b16_8 t47 = gm_l11;
                                            gm_tnpifv20irnph t48;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t47);
                                            gm_b0_1 t49 = gm_f_write_kdohjha((void *)NULL, cx, NULL, t46, t48);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 281, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t50 = gm_l10;
                                uint64_t t51 = (uint64_t)((uint64_t)t50 + (uint64_t)((uint64_t)1ULL));
                                gm_l10 = t51;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 278, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t52 = gm_l6;
            uint64_t t53 = (uint64_t)((uint64_t)t52 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t53;
        }
    }
gm_lb1:;
    gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&t54));
    F.ret = t55;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_program_dump_1hbikmr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_program_dump_1hbikmr F;
    void * gm_l0; /* s */
    uint8_t gm_l1; /* versions */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* f */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l11; /* e */
    GM_STACK_CHECK(&F, 652u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t12 = gm_l0;
        gm_f_lowerable_fns_9bu7hpv_sso7d0d((void *)&F.l2, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t13 = gm_l0;
        gm_tl1d56p42ehrq t14;
        gm_f_context_l4fgtfp_sso7d0d((void *)&t14, (void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t14;
    }
    uint8_t t15 = gm_l1;
    GM_ST(uint8_t, (((uint8_t *)&F.l3) + 48), t15);
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t16;
    }
    gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_l5 = t17;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l6;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t23 = gm_l6;
                {
                    {
                        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)t21) + (uintptr_t)t23 * 4));
                        gm_l7 = t24;
                        void * t25 = (void *)((uint8_t *)&F.l3);
                        uint32_t t26 = gm_l7;
                        gm_tnqqhluv9c9pn t27;
                        gm_f_lower_rh7s5j6_sso7d0d((void *)&t27, (void *)NULL, cx, NULL, t25, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l8 = t27;
                        void * t28 = (void *)((uint8_t *)&F.l4);
                        void * t29 = gm_l0;
                        void * t30 = (void *)((uint8_t *)&F.l8);
                        void * t31 = gm_l0;
                        uint32_t t32 = gm_l7;
                        gm_b16_8 t33 = gm_f_fn_label_ja5uug4_sso7d0d((void *)NULL, cx, NULL, t31, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t34 = gm_f_dump_rltqf78_sso7d0d((void *)NULL, cx, NULL, t29, t30, t33);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t35 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t28, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t36 = gm_l0;
                        void * t37 = (void *)((uint8_t *)&F.l8);
                        gm_b16_8 t38 = gm_f_verify_i7mfe5h_sso7d0d((void *)NULL, cx, NULL, t36, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l9 = t38;
                        gm_l10 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t39 = gm_l10;
                                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint8_t t41 = (t39 < t40);
                                if (!t41) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t42 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                    uint64_t t44 = gm_l10;
                                    {
                                        {
                                            gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t42) + (uintptr_t)t44 * 16));
                                            gm_l11 = t45;
                                            void * t46 = (void *)((uint8_t *)&F.l4);
                                            gm_b16_8 t47 = gm_l11;
                                            gm_tnpifv20irnph t48;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t47);
                                            gm_b0_1 t49 = gm_f_write_kdohjha_sso7d0d((void *)NULL, cx, NULL, t46, t48);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 281, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t50 = gm_l10;
                                uint64_t t51 = (uint64_t)((uint64_t)t50 + (uint64_t)((uint64_t)1ULL));
                                gm_l10 = t51;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 278, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t52 = gm_l6;
            uint64_t t53 = (uint64_t)((uint64_t)t52 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t53;
        }
    }
gm_lb1:;
    gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&t54));
    F.ret = t55;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_callee_ffhojsa(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_show_callee_ffhojsa F;
    void * gm_l0; /* d */
    uint32_t gm_l2; /* f */
    gm_tiilmfd16v3fc gm_l4; /* eff */
    uint32_t gm_l5; /* op */
    GM_STACK_CHECK(&F, 350u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l6;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l2 = t8;
            void * t9 = gm_l0;
            void * t10 = GM_LD(void *, ((uint8_t *)t9));
            void * t11 = GM_LD(void *, (((uint8_t *)t10) + 456));
            uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 456) + 8));
            uint32_t t13 = gm_l2;
            if ((uintptr_t)t13 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t13, t12, gm_src8gllqrkopso0, 93, 35);
            gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t11) + (uintptr_t)t13 * 200));
            gm_tnpifv20irnph t15;
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
            gm_b16_8 t16 = gm_f_format_vat6sqo((void *)NULL, cx, NULL, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_l6 = t17;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)1ULL));
            if (!t19) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&F.l3), (((uint8_t *)a1) + 16), 48);
            }
            {
                void * t20 = gm_l0;
                gm_b16_8 t21 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t20, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t21;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)2ULL));
            if (!t23) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&gm_l4), (((uint8_t *)a1) + 16), 24);
            }
            uint32_t t24 = GM_LD(uint32_t, ((((uint8_t *)a1) + 16) + 24));
            gm_l5 = t24;
            {
                void * t25 = gm_l0;
                void * t26 = GM_LD(void *, ((uint8_t *)t25));
                void * t27 = (void *)(((uint8_t *)t26) + 8);
                void * t28 = (void *)((uint8_t *)&gm_l4);
                gm_b16_8 t29 = gm_f_show_ref_aqt1t7c((void *)NULL, cx, NULL, t27, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t30 = gm_l5;
                gm_tommf4j9upomc t31;
                GM_ST(uint32_t, (uint8_t *)&t31 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t29);
                GM_ST(uint32_t, ((uint8_t *)&t31 + 16), t30);
                gm_b16_8 t32 = gm_f_format_tk8o0km((void *)NULL, cx, NULL, &t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                gm_l6 = t33;
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 92, 67);
    }
gm_lb1:;
    gm_b16_8 t34 = gm_l6;
    F.ret = t34;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_callee_ffhojsa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_show_callee_ffhojsa F;
    void * gm_l0; /* d */
    uint32_t gm_l2; /* f */
    gm_tiilmfd16v3fc gm_l4; /* eff */
    uint32_t gm_l5; /* op */
    GM_STACK_CHECK(&F, 350u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l6;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l2 = t8;
            void * t9 = gm_l0;
            void * t10 = GM_LD(void *, ((uint8_t *)t9));
            void * t11 = GM_LD(void *, (((uint8_t *)t10) + 456));
            uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 456) + 8));
            uint32_t t13 = gm_l2;
            if ((uintptr_t)t13 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t13, t12, gm_src8gllqrkopso0, 93, 35);
            gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t11) + (uintptr_t)t13 * 200));
            gm_tnpifv20irnph t15;
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
            gm_b16_8 t16 = gm_f_format_vat6sqo_sso7d0d((void *)NULL, cx, NULL, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_l6 = t17;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)1ULL));
            if (!t19) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&F.l3), (((uint8_t *)a1) + 16), 48);
            }
            {
                void * t20 = gm_l0;
                gm_b16_8 t21 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t20, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t21;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)2ULL));
            if (!t23) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&gm_l4), (((uint8_t *)a1) + 16), 24);
            }
            uint32_t t24 = GM_LD(uint32_t, ((((uint8_t *)a1) + 16) + 24));
            gm_l5 = t24;
            {
                void * t25 = gm_l0;
                void * t26 = GM_LD(void *, ((uint8_t *)t25));
                void * t27 = (void *)(((uint8_t *)t26) + 8);
                void * t28 = (void *)((uint8_t *)&gm_l4);
                gm_b16_8 t29 = gm_f_show_ref_aqt1t7c_sso7d0d((void *)NULL, cx, NULL, t27, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t30 = gm_l5;
                gm_tommf4j9upomc t31;
                GM_ST(uint32_t, (uint8_t *)&t31 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t29);
                GM_ST(uint32_t, ((uint8_t *)&t31 + 16), t30);
                gm_b16_8 t32 = gm_f_format_tk8o0km_sso7d0d((void *)NULL, cx, NULL, &t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                gm_l6 = t33;
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 92, 67);
    }
gm_lb1:;
    gm_b16_8 t34 = gm_l6;
    F.ret = t34;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_dst_vs28tpj(void *env, gm_node *cx, gm_node *inst, gm_t9805qtonbsag a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_dst_vs28tpj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9805qtonbsag a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_show_inst_j4dg8sn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_show_inst_j4dg8sn F;
    void * gm_l0; /* d */
    uint64_t gm_l1; /* depth */
    void * gm_l2; /* i */
    uint32_t gm_l3; /* t */
    uint32_t gm_l5; /* t */
    uint32_t gm_l7; /* t */
    uint32_t gm_l9; /* t */
    gm_ts6oqppjh0ba3 gm_l10; /* op */
    uint32_t gm_l13; /* t */
    gm_t9qkh0rsooc8d gm_l14; /* op */
    uint32_t gm_l16; /* t */
    uint8_t gm_l17; /* negated */
    uint32_t gm_l20; /* t */
    gm_tmn7n0n9raou5 gm_l21; /* kind */
    gm_t9805qtonbsag gm_l23; /* t */
    gm_t15hmfia7l7vj gm_l24; /* op */
    gm_b16_8 gm_l25; /* args */
    gm_t9805qtonbsag gm_l26; /* t */
    gm_b16_8 gm_l28; /* args */
    uint32_t gm_l29; /* t */
    gm_b16_8 gm_l30; /* items */
    uint32_t gm_l31; /* t */
    uint32_t gm_l32; /* v */
    gm_b16_8 gm_l35; /* p */
    uint32_t gm_l36; /* t */
    gm_t9qkh0rsooc8d gm_l37; /* kind */
    gm_b16_8 gm_l40; /* p */
    uint32_t gm_l41; /* t */
    uint32_t gm_l42; /* f */
    uint8_t gm_l43; /* second */
    uint32_t gm_l44; /* t */
    uint32_t gm_l45; /* f */
    uint32_t gm_l46; /* t */
    uint32_t gm_l47; /* h */
    uint32_t gm_l48; /* t */
    uint8_t gm_l50; /* result */
    uint32_t gm_l51; /* t */
    uint32_t gm_l53; /* v */
    uint8_t gm_l62; /* inclusive */
    gm_b16_8 gm_l64; /* n */
    uint8_t gm_l67; /* result */
    uint32_t gm_l68; /* t */
    gm_b16_8 gm_l69; /* bytes */
    uint8_t gm_l70; /* c */
    uint32_t gm_l71; /* t */
    uint32_t gm_l73; /* t */
    uint8_t gm_l77; /* inclusive */
    uint64_t gm_l78; /* size */
    gm_b16_8 gm_l80; /* pieces */
    gm_b16_8 gm_l81; /* args */
    gm_tiilmfd16v3fc gm_l83; /* eff */
    uint32_t gm_l84; /* op */
    gm_b16_8 gm_l86; /* to */
    gm_b16_8 gm_l88; /* how */
    uint32_t gm_l89; /* l */
    gm_b16_8 gm_l90; /* body */
    uint32_t gm_l91; /* l */
    gm_b16_8 gm_l92; /* body */
    gm_b16_8 gm_l94; /* then */
    gm_b16_8 gm_l95; /* else_ */
    uint32_t gm_l96; /* l */
    uint8_t gm_l98; /* negated */
    uint32_t gm_l99; /* l */
    uint8_t gm_l102; /* is_err */
    gm_b16_8 gm_l103; /* body */
    uint32_t gm_l105; /* l */
    gm_t9805qtonbsag gm_l106; /* t */
    void * gm_l107; /* e */
    uint32_t gm_l108; /* t */
    void * gm_l109; /* tt */
    uint32_t gm_l110; /* t */
    uint8_t gm_l111; /* negated */
    uint32_t gm_l114; /* t */
    uint32_t gm_l116; /* index */
    uint32_t gm_l117; /* t */
    uint32_t gm_l119; /* index */
    gm_b16_8 gm_l123; /* body */
    uint32_t gm_l124; /* l */
    uint32_t gm_l125; /* tl */
    gm_b16_8 gm_l126; /* install */
    gm_b16_8 gm_l128; /* body */
    gm_b16_8 gm_l130; /* fiber */
    uint32_t gm_l132; /* id */
    uint32_t gm_l133; /* id */
    gm_b16_8 gm_l135; /* decls */
    gm_t7pnmbsgd9mnq gm_l137; /* kind */
    gm_b16_8 gm_l140; /* p */
    gm_te9hrk0u35rev gm_l141; /* t */
    gm_te9hrk0u35rev gm_l142; /* t */
    uint32_t gm_l143; /* levels */
    gm_b16_8 gm_l144; /* k */
    gm_b16_8 gm_l148; /* text */
    GM_STACK_CHECK(&F, 8441u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l149;
    gm_b16_8 gm_l150;
    gm_b16_8 gm_l151;
    gm_b16_8 gm_l152;
    gm_b16_8 gm_l153;
    gm_b16_8 gm_l154;
    gm_b16_8 gm_l155;
    gm_b16_8 gm_l156;
    gm_b16_8 gm_l157;
    gm_b16_8 gm_l158;
    gm_b16_8 gm_l159;
    gm_b16_8 gm_l160;
    gm_b16_8 gm_l161;
    gm_b16_8 gm_l162;
    {
        void * t80 = gm_l2;
        {
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)0ULL));
                    if (!t82) {
                        goto gm_lb2;
                    }
                    uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l3 = t83;
                    {
                        memmove(((uint8_t *)&F.l4), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        uint32_t t84 = gm_l3;
                        void * t85 = gm_l0;
                        gm_b16_8 t86 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t85, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l4)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t87;
                        GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t87 + 0), t84);
                        GM_ST(gm_b16_8, ((uint8_t *)&t87 + 8), t86);
                        gm_b16_8 t88 = gm_f_format_99io0r6((void *)NULL, cx, NULL, &t87);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                        gm_l148 = t89;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t91 = (uint8_t)(t90 == ((uint8_t)1ULL));
                    if (!t91) {
                        goto gm_lb3;
                    }
                    uint32_t t92 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l5 = t92;
                    {
                        memmove(((uint8_t *)&F.l6), ((((uint8_t *)t80) + 16) + 8), 56);
                    }
                    {
                        uint32_t t93 = gm_l5;
                        void * t94 = gm_l0;
                        gm_b16_8 t95 = gm_f_show_place_ht45c98((void *)NULL, cx, NULL, t94, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l6)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t96;
                        GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t96 + 0), t93);
                        GM_ST(gm_b16_8, ((uint8_t *)&t96 + 8), t95);
                        gm_b16_8 t97 = gm_f_format_4et3gfp((void *)NULL, cx, NULL, &t96);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&t97));
                        gm_l148 = t98;
                    }
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t100 = (uint8_t)(t99 == ((uint8_t)2ULL));
                    if (!t100) {
                        goto gm_lb4;
                    }
                    uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l7 = t101;
                    {
                        memmove(((uint8_t *)&F.l8), ((((uint8_t *)t80) + 16) + 8), 56);
                    }
                    {
                        uint32_t t102 = gm_l7;
                        void * t103 = gm_l0;
                        gm_b16_8 t104 = gm_f_show_place_ht45c98((void *)NULL, cx, NULL, t103, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l8)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t105;
                        GM_ST(uint32_t, (uint8_t *)&t105 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t105 + 0), t102);
                        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 8), t104);
                        gm_b16_8 t106 = gm_f_format_0vh5g5l((void *)NULL, cx, NULL, &t105);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                        gm_l148 = t107;
                    }
                    goto gm_lb1;
                }
gm_lb4:;
                {
                    uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t109 = (uint8_t)(t108 == ((uint8_t)3ULL));
                    if (!t109) {
                        goto gm_lb5;
                    }
                    uint32_t t110 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l9 = t110;
                    gm_ts6oqppjh0ba3 t111 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t80) + 16) + 4));
                    gm_l10 = t111;
                    {
                        memmove(((uint8_t *)&F.l11), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l12), ((((uint8_t *)t80) + 16) + 64), 48);
                    }
                    {
                        uint32_t t112 = gm_l9;
                        gm_ts6oqppjh0ba3 t113 = gm_l10;
                        gm_b16_8 t114 = gm_f_variant_text_vmthu3k((void *)NULL, cx, NULL, t113);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t115 = gm_l0;
                        gm_b16_8 t116 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t115, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l11)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t117 = gm_l0;
                        gm_b16_8 t118 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t117, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l12)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl4mjim8icrii t119;
                        GM_ST(uint32_t, (uint8_t *)&t119 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t119 + 0), t112);
                        GM_ST(gm_b16_8, ((uint8_t *)&t119 + 8), t114);
                        GM_ST(gm_b16_8, ((uint8_t *)&t119 + 24), t116);
                        GM_ST(gm_b16_8, ((uint8_t *)&t119 + 40), t118);
                        gm_b16_8 t120 = gm_f_format_nh1dr9b((void *)NULL, cx, NULL, &t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&t120));
                        gm_l148 = t121;
                    }
                    goto gm_lb1;
                }
gm_lb5:;
            }
            {
                {
                    uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t123 = (uint8_t)(t122 == ((uint8_t)4ULL));
                    if (!t123) {
                        goto gm_lb6;
                    }
                    uint32_t t124 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l13 = t124;
                    gm_t9qkh0rsooc8d t125 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t80) + 16) + 4));
                    gm_l14 = t125;
                    {
                        memmove(((uint8_t *)&F.l15), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        uint32_t t126 = gm_l13;
                        gm_t9qkh0rsooc8d t127 = gm_l14;
                        gm_b16_8 t128 = gm_f_variant_text_uuinboc((void *)NULL, cx, NULL, t127);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t129 = gm_l0;
                        gm_b16_8 t130 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t129, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l15)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_thognv9odov03 t131;
                        GM_ST(uint32_t, (uint8_t *)&t131 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t131 + 0), t126);
                        GM_ST(gm_b16_8, ((uint8_t *)&t131 + 8), t128);
                        GM_ST(gm_b16_8, ((uint8_t *)&t131 + 24), t130);
                        gm_b16_8 t132 = gm_f_format_tg0ovl2((void *)NULL, cx, NULL, &t131);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&t132));
                        gm_l148 = t133;
                    }
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t135 = (uint8_t)(t134 == ((uint8_t)5ULL));
                    if (!t135) {
                        goto gm_lb7;
                    }
                    uint32_t t136 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l16 = t136;
                    uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)t80) + 16) + 4));
                    gm_l17 = t137;
                    {
                        memmove(((uint8_t *)&F.l18), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l19), ((((uint8_t *)t80) + 16) + 64), 48);
                    }
                    {
                        uint32_t t138 = gm_l16;
                        uint8_t t139 = gm_l17;
                        if (t139) {
                            gm_b16_8 t140;
                            GM_ST(void *, (uint8_t *)&t140, (void *)(gm_s3s50a53ci7rk));
                            GM_ST(uintptr_t, (uint8_t *)&t140 + 8, (uintptr_t)(6));
                            gm_l149 = t140;
                        } else {
                            gm_b16_8 t141;
                            GM_ST(void *, (uint8_t *)&t141, (void *)(gm_sgpdmvc9s0d2p));
                            GM_ST(uintptr_t, (uint8_t *)&t141 + 8, (uintptr_t)(2));
                            gm_l149 = t141;
                        }
                        gm_b16_8 t142 = gm_l149;
                        void * t143 = gm_l0;
                        gm_b16_8 t144 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t143, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l18)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t145 = gm_l0;
                        gm_b16_8 t146 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t145, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l19)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl4mjim8icrii t147;
                        GM_ST(uint32_t, (uint8_t *)&t147 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t147 + 0), t138);
                        GM_ST(gm_b16_8, ((uint8_t *)&t147 + 8), t142);
                        GM_ST(gm_b16_8, ((uint8_t *)&t147 + 24), t144);
                        GM_ST(gm_b16_8, ((uint8_t *)&t147 + 40), t146);
                        gm_b16_8 t148 = gm_f_format_nh1dr9b((void *)NULL, cx, NULL, &t147);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&t148));
                        gm_l148 = t149;
                    }
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t151 = (uint8_t)(t150 == ((uint8_t)6ULL));
                    if (!t151) {
                        goto gm_lb8;
                    }
                    uint32_t t152 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l20 = t152;
                    gm_tmn7n0n9raou5 t153 = GM_LD(gm_tmn7n0n9raou5, ((((uint8_t *)t80) + 16) + 4));
                    gm_l21 = t153;
                    {
                        memmove(((uint8_t *)&F.l22), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        uint32_t t154 = gm_l20;
                        gm_tmn7n0n9raou5 t155 = gm_l21;
                        gm_b16_8 t156 = gm_f_variant_text_78vf5sn((void *)NULL, cx, NULL, t155);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t157 = gm_l0;
                        gm_b16_8 t158 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t157, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l22)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_thognv9odov03 t159;
                        GM_ST(uint32_t, (uint8_t *)&t159 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t159 + 0), t154);
                        GM_ST(gm_b16_8, ((uint8_t *)&t159 + 8), t156);
                        GM_ST(gm_b16_8, ((uint8_t *)&t159 + 24), t158);
                        gm_b16_8 t160 = gm_f_format_abb68p1((void *)NULL, cx, NULL, &t159);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&t160));
                        gm_l148 = t161;
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t163 = (uint8_t)(t162 == ((uint8_t)7ULL));
                    if (!t163) {
                        goto gm_lb9;
                    }
                    gm_t9805qtonbsag t164 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t80) + 16));
                    gm_l23 = t164;
                    gm_t15hmfia7l7vj t165 = GM_LD(gm_t15hmfia7l7vj, ((((uint8_t *)t80) + 16) + 8));
                    gm_l24 = t165;
                    gm_b16_8 t166 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 24));
                    gm_l25 = t166;
                    gm_t9805qtonbsag t167 = gm_l23;
                    gm_b16_8 t168 = gm_f_show_dst_vs28tpj((void *)NULL, cx, NULL, t167);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t15hmfia7l7vj t169 = gm_l24;
                    gm_b16_8 t170 = gm_f_variant_text_194dr85((void *)NULL, cx, NULL, t169);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t171 = gm_l0;
                    gm_b16_8 t172 = gm_l25;
                    gm_b16_8 t173 = GM_LD(gm_b16_8, ((uint8_t *)&t172));
                    gm_b16_8 t174 = gm_f_show_values_be05laq((void *)NULL, cx, NULL, t171, t173);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tfeab279c16rr t175;
                    GM_ST(gm_b16_8, ((uint8_t *)&t175 + 0), t168);
                    GM_ST(gm_b16_8, ((uint8_t *)&t175 + 16), t170);
                    GM_ST(gm_b16_8, ((uint8_t *)&t175 + 32), t174);
                    gm_b16_8 t176 = gm_f_format_p0ke1h1((void *)NULL, cx, NULL, &t175);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
                    gm_l148 = t177;
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t179 = (uint8_t)(t178 == ((uint8_t)8ULL));
                    if (!t179) {
                        goto gm_lb10;
                    }
                    gm_t9805qtonbsag t180 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t80) + 16));
                    gm_l26 = t180;
                    {
                        memmove(((uint8_t *)&F.l27), ((((uint8_t *)t80) + 16) + 16), 64);
                    }
                    gm_b16_8 t181 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 80));
                    gm_l28 = t181;
                    {
                        gm_t9805qtonbsag t182 = gm_l26;
                        gm_b16_8 t183 = gm_f_show_dst_vs28tpj((void *)NULL, cx, NULL, t182);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t184 = gm_l0;
                        gm_b16_8 t185 = gm_f_show_callee_ffhojsa((void *)NULL, cx, NULL, t184, &(*(gm_tllthq21h2f0k *)((uint8_t *)&F.l27)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t186 = gm_l0;
                        gm_b16_8 t187 = gm_l28;
                        gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&t187));
                        gm_b16_8 t189 = gm_f_show_values_be05laq((void *)NULL, cx, NULL, t186, t188);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tfeab279c16rr t190;
                        GM_ST(gm_b16_8, ((uint8_t *)&t190 + 0), t183);
                        GM_ST(gm_b16_8, ((uint8_t *)&t190 + 16), t185);
                        GM_ST(gm_b16_8, ((uint8_t *)&t190 + 32), t189);
                        gm_b16_8 t191 = gm_f_format_c1s3684((void *)NULL, cx, NULL, &t190);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&t191));
                        gm_l148 = t192;
                    }
                    goto gm_lb1;
                }
gm_lb10:;
                {
                    uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t194 = (uint8_t)(t193 == ((uint8_t)9ULL));
                    if (!t194) {
                        goto gm_lb11;
                    }
                    uint32_t t195 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l29 = t195;
                    gm_b16_8 t196 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 8));
                    gm_l30 = t196;
                    uint32_t t197 = gm_l29;
                    void * t198 = gm_l0;
                    gm_b16_8 t199 = gm_l30;
                    gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&t199));
                    gm_b16_8 t201 = gm_f_show_values_be05laq((void *)NULL, cx, NULL, t198, t200);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tiilmfd16v3fc t202;
                    GM_ST(uint32_t, (uint8_t *)&t202 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t202 + 0), t197);
                    GM_ST(gm_b16_8, ((uint8_t *)&t202 + 8), t201);
                    gm_b16_8 t203 = gm_f_format_f08d6jk((void *)NULL, cx, NULL, &t202);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&t203));
                    gm_l148 = t204;
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t205 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t206 = (uint8_t)(t205 == ((uint8_t)14ULL));
                    if (!t206) {
                        goto gm_lb12;
                    }
                    uint32_t t207 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l31 = t207;
                    uint32_t t208 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 4));
                    gm_l32 = t208;
                    {
                        memmove(((uint8_t *)&F.l33), ((((uint8_t *)t80) + 16) + 16), 64);
                    }
                    {
                        {
                            uint8_t t209 = (uint8_t)((((uint8_t *)&F.l33))[48] != 0);
                            if (!t209) {
                                goto gm_lb14;
                            }
                            {
                                memmove(((uint8_t *)&F.l34), ((uint8_t *)&F.l33), 48);
                            }
                            {
                                void * t210 = gm_l0;
                                gm_b16_8 t211 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t210, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l34)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t212;
                                GM_ST(gm_b16_8, ((uint8_t *)&t212 + 0), t211);
                                gm_b16_8 t213 = gm_f_format_hlmlmgc((void *)NULL, cx, NULL, t212);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t214 = GM_LD(gm_b16_8, ((uint8_t *)&t213));
                                gm_l35 = t214;
                            }
                            goto gm_lb13;
                        }
gm_lb14:;
                        gm_b16_8 t215;
                        GM_ST(void *, (uint8_t *)&t215, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t215 + 8, (uintptr_t)(0));
                        gm_l35 = t215;
                    }
gm_lb13:;
                    {
                        uint32_t t216 = gm_l31;
                        uint32_t t217 = gm_l32;
                        gm_b16_8 t218 = gm_l35;
                        gm_t2s5j3n0guq0t t219;
                        GM_ST(uint32_t, ((uint8_t *)&t219 + 0), t216);
                        GM_ST(uint32_t, ((uint8_t *)&t219 + 4), t217);
                        GM_ST(gm_b16_8, ((uint8_t *)&t219 + 8), t218);
                        gm_b16_8 t220 = gm_f_format_gg47eje((void *)NULL, cx, NULL, &t219);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t221 = GM_LD(gm_b16_8, ((uint8_t *)&t220));
                        gm_l148 = t221;
                    }
                    goto gm_lb1;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t223 = (uint8_t)(t222 == ((uint8_t)15ULL));
                    if (!t223) {
                        goto gm_lb15;
                    }
                    uint32_t t224 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l36 = t224;
                    gm_t9qkh0rsooc8d t225 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t80) + 16) + 4));
                    gm_l37 = t225;
                    {
                        memmove(((uint8_t *)&F.l38), ((((uint8_t *)t80) + 16) + 16), 64);
                    }
                    {
                        {
                            uint8_t t226 = (uint8_t)((((uint8_t *)&F.l38))[48] != 0);
                            if (!t226) {
                                goto gm_lb17;
                            }
                            {
                                memmove(((uint8_t *)&F.l39), ((uint8_t *)&F.l38), 48);
                            }
                            {
                                void * t227 = gm_l0;
                                gm_b16_8 t228 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t227, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l39)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t229;
                                GM_ST(gm_b16_8, ((uint8_t *)&t229 + 0), t228);
                                gm_b16_8 t230 = gm_f_format_hlmlmgc((void *)NULL, cx, NULL, t229);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&t230));
                                gm_l40 = t231;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_b16_8 t232;
                        GM_ST(void *, (uint8_t *)&t232, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t232 + 8, (uintptr_t)(0));
                        gm_l40 = t232;
                    }
gm_lb16:;
                    {
                        uint32_t t233 = gm_l36;
                        gm_t9qkh0rsooc8d t234 = gm_l37;
                        gm_b16_8 t235 = gm_f_variant_text_3ihbtap((void *)NULL, cx, NULL, t234);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t236 = gm_l40;
                        gm_thognv9odov03 t237;
                        GM_ST(uint32_t, (uint8_t *)&t237 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t237 + 0), t233);
                        GM_ST(gm_b16_8, ((uint8_t *)&t237 + 8), t235);
                        GM_ST(gm_b16_8, ((uint8_t *)&t237 + 24), t236);
                        gm_b16_8 t238 = gm_f_format_jfcdorv((void *)NULL, cx, NULL, &t237);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t239 = GM_LD(gm_b16_8, ((uint8_t *)&t238));
                        gm_l148 = t239;
                    }
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t240 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t241 = (uint8_t)(t240 == ((uint8_t)16ULL));
                    if (!t241) {
                        goto gm_lb18;
                    }
                    uint32_t t242 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l41 = t242;
                    uint32_t t243 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 4));
                    gm_l42 = t243;
                    uint8_t t244 = GM_LD(uint8_t, ((((uint8_t *)t80) + 16) + 8));
                    gm_l43 = t244;
                    uint32_t t245 = gm_l41;
                    void * t246 = gm_l0;
                    void * t247 = GM_LD(void *, ((uint8_t *)t246));
                    void * t248 = GM_LD(void *, (((uint8_t *)t247) + 456));
                    uint64_t t249 = GM_LD(uint64_t, ((((uint8_t *)t247) + 456) + 8));
                    uint32_t t250 = gm_l42;
                    if ((uintptr_t)t250 >= (uintptr_t)(t249)) gm_trap_index((uintptr_t)t250, t249, gm_src8gllqrkopso0, 123, 68);
                    gm_b16_8 t251 = GM_LD(gm_b16_8, (((uint8_t *)t248) + (uintptr_t)t250 * 200));
                    uint8_t t252 = gm_l43;
                    if (t252) {
                        gm_b16_8 t253;
                        GM_ST(void *, (uint8_t *)&t253, (void *)(gm_sp4k79fckmgju));
                        GM_ST(uintptr_t, (uint8_t *)&t253 + 8, (uintptr_t)(7));
                        gm_l150 = t253;
                    } else {
                        gm_b16_8 t254;
                        GM_ST(void *, (uint8_t *)&t254, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t254 + 8, (uintptr_t)(0));
                        gm_l150 = t254;
                    }
                    gm_b16_8 t255 = gm_l150;
                    gm_thognv9odov03 t256;
                    GM_ST(uint32_t, (uint8_t *)&t256 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t256 + 0), t245);
                    GM_ST(gm_b16_8, ((uint8_t *)&t256 + 8), t251);
                    GM_ST(gm_b16_8, ((uint8_t *)&t256 + 24), t255);
                    gm_b16_8 t257 = gm_f_format_ok8ir0s((void *)NULL, cx, NULL, &t256);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t258 = GM_LD(gm_b16_8, ((uint8_t *)&t257));
                    gm_l148 = t258;
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t259 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t260 = (uint8_t)(t259 == ((uint8_t)17ULL));
                    if (!t260) {
                        goto gm_lb19;
                    }
                    uint32_t t261 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l44 = t261;
                    uint32_t t262 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 4));
                    gm_l45 = t262;
                    uint32_t t263 = gm_l44;
                    void * t264 = gm_l0;
                    void * t265 = GM_LD(void *, ((uint8_t *)t264));
                    void * t266 = GM_LD(void *, (((uint8_t *)t265) + 456));
                    uint64_t t267 = GM_LD(uint64_t, ((((uint8_t *)t265) + 456) + 8));
                    uint32_t t268 = gm_l45;
                    if ((uintptr_t)t268 >= (uintptr_t)(t267)) gm_trap_index((uintptr_t)t268, t267, gm_src8gllqrkopso0, 124, 61);
                    gm_b16_8 t269 = GM_LD(gm_b16_8, (((uint8_t *)t266) + (uintptr_t)t268 * 200));
                    gm_tiilmfd16v3fc t270;
                    GM_ST(uint32_t, (uint8_t *)&t270 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t270 + 0), t263);
                    GM_ST(gm_b16_8, ((uint8_t *)&t270 + 8), t269);
                    gm_b16_8 t271 = gm_f_format_bgiqljr((void *)NULL, cx, NULL, &t270);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&t271));
                    gm_l148 = t272;
                    goto gm_lb1;
                }
gm_lb19:;
            }
            {
                {
                    uint8_t t273 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t274 = (uint8_t)(t273 == ((uint8_t)18ULL));
                    if (!t274) {
                        goto gm_lb20;
                    }
                    uint32_t t275 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l46 = t275;
                    uint32_t t276 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 4));
                    gm_l47 = t276;
                    uint32_t t277 = gm_l46;
                    uint32_t t278 = gm_l47;
                    gm_tcc1rq4n1avb2 t279;
                    GM_ST(uint32_t, ((uint8_t *)&t279 + 0), t277);
                    GM_ST(uint32_t, ((uint8_t *)&t279 + 4), t278);
                    gm_b16_8 t280 = gm_f_format_vc1g1tv((void *)NULL, cx, NULL, t279);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&t280));
                    gm_l148 = t281;
                    goto gm_lb1;
                }
gm_lb20:;
                {
                    uint8_t t282 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t283 = (uint8_t)(t282 == ((uint8_t)23ULL));
                    if (!t283) {
                        goto gm_lb21;
                    }
                    uint32_t t284 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l48 = t284;
                    {
                        memmove(((uint8_t *)&F.l49), ((((uint8_t *)t80) + 16) + 8), 56);
                    }
                    uint8_t t285 = GM_LD(uint8_t, ((((uint8_t *)t80) + 16) + 64));
                    gm_l50 = t285;
                    {
                        uint32_t t286 = gm_l48;
                        uint8_t t287 = gm_l50;
                        if (t287) {
                            gm_b16_8 t288;
                            GM_ST(void *, (uint8_t *)&t288, (void *)(gm_s2musup6a9mqi));
                            GM_ST(uintptr_t, (uint8_t *)&t288 + 8, (uintptr_t)(5));
                            gm_l151 = t288;
                        } else {
                            gm_b16_8 t289;
                            GM_ST(void *, (uint8_t *)&t289, (void *)(gm_sijd6ejnpm02u));
                            GM_ST(uintptr_t, (uint8_t *)&t289 + 8, (uintptr_t)(7));
                            gm_l151 = t289;
                        }
                        gm_b16_8 t290 = gm_l151;
                        void * t291 = gm_l0;
                        gm_b16_8 t292 = gm_f_show_place_ht45c98((void *)NULL, cx, NULL, t291, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l49)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_thognv9odov03 t293;
                        GM_ST(uint32_t, (uint8_t *)&t293 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t293 + 0), t286);
                        GM_ST(gm_b16_8, ((uint8_t *)&t293 + 8), t290);
                        GM_ST(gm_b16_8, ((uint8_t *)&t293 + 24), t292);
                        gm_b16_8 t294 = gm_f_format_tg0ovl2((void *)NULL, cx, NULL, &t293);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t295 = GM_LD(gm_b16_8, ((uint8_t *)&t294));
                        gm_l148 = t295;
                    }
                    goto gm_lb1;
                }
gm_lb21:;
                {
                    uint8_t t296 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t297 = (uint8_t)(t296 == ((uint8_t)24ULL));
                    if (!t297) {
                        goto gm_lb22;
                    }
                    uint32_t t298 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l51 = t298;
                    {
                        memmove(((uint8_t *)&F.l52), ((((uint8_t *)t80) + 16) + 8), 56);
                    }
                    uint32_t t299 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 64));
                    gm_l53 = t299;
                    {
                        uint32_t t300 = gm_l51;
                        void * t301 = gm_l0;
                        gm_b16_8 t302 = gm_f_show_place_ht45c98((void *)NULL, cx, NULL, t301, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l52)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t303 = gm_l53;
                        gm_t5g5vgung6h6s t304;
                        GM_ST(uint32_t, (uint8_t *)&t304 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t304 + 28, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t304 + 0), t300);
                        GM_ST(gm_b16_8, ((uint8_t *)&t304 + 8), t302);
                        GM_ST(uint32_t, ((uint8_t *)&t304 + 24), t303);
                        gm_b16_8 t305 = gm_f_format_rkfea7p((void *)NULL, cx, NULL, &t304);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&t305));
                        gm_l148 = t306;
                    }
                    goto gm_lb1;
                }
gm_lb22:;
                {
                    uint8_t t307 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t308 = (uint8_t)(t307 == ((uint8_t)25ULL));
                    if (!t308) {
                        goto gm_lb23;
                    }
                    {
                        memmove(((uint8_t *)&F.l54), (((uint8_t *)t80) + 16), 56);
                    }
                    {
                        memmove(((uint8_t *)&F.l55), ((((uint8_t *)t80) + 16) + 64), 48);
                    }
                    {
                        void * t309 = gm_l0;
                        gm_b16_8 t310 = gm_f_show_place_ht45c98((void *)NULL, cx, NULL, t309, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l54)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t311 = gm_l0;
                        gm_b16_8 t312 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t311, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l55)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t313;
                        GM_ST(gm_b16_8, ((uint8_t *)&t313 + 0), t310);
                        GM_ST(gm_b16_8, ((uint8_t *)&t313 + 16), t312);
                        gm_b16_8 t314 = gm_f_format_3h3k9ia((void *)NULL, cx, NULL, &t313);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t315 = GM_LD(gm_b16_8, ((uint8_t *)&t314));
                        gm_l148 = t315;
                    }
                    goto gm_lb1;
                }
gm_lb23:;
            }
            {
                {
                    uint8_t t316 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t317 = (uint8_t)(t316 == ((uint8_t)26ULL));
                    if (!t317) {
                        goto gm_lb24;
                    }
                    memmove(((uint8_t *)&F.l56), (((uint8_t *)t80) + 16), 192);
                    {
                        {
                            uint8_t t318 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 0));
                            uint8_t t319 = (uint8_t)(t318 == ((uint8_t)0ULL));
                            if (!t319) {
                                goto gm_lb26;
                            }
                            {
                                memmove(((uint8_t *)&F.l57), (((uint8_t *)&F.l56) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l58), ((((uint8_t *)&F.l56) + 16) + 48), 48);
                            }
                            {
                                void * t320 = gm_l0;
                                gm_b16_8 t321 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t320, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l57)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t322 = gm_l0;
                                gm_b16_8 t323 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t322, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l58)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t324;
                                GM_ST(gm_b16_8, ((uint8_t *)&t324 + 0), t321);
                                GM_ST(gm_b16_8, ((uint8_t *)&t324 + 16), t323);
                                gm_b16_8 t325 = gm_f_format_vgm98fs((void *)NULL, cx, NULL, &t324);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t326 = GM_LD(gm_b16_8, ((uint8_t *)&t325));
                                gm_l152 = t326;
                            }
                            goto gm_lb25;
                        }
gm_lb26:;
                        {
                            uint8_t t327 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 0));
                            uint8_t t328 = (uint8_t)(t327 == ((uint8_t)1ULL));
                            if (!t328) {
                                goto gm_lb27;
                            }
                            {
                                memmove(((uint8_t *)&F.l59), (((uint8_t *)&F.l56) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l60), ((((uint8_t *)&F.l56) + 16) + 48), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l61), ((((uint8_t *)&F.l56) + 16) + 96), 64);
                            }
                            uint8_t t329 = GM_LD(uint8_t, ((((uint8_t *)&F.l56) + 16) + 160));
                            gm_l62 = t329;
                            {
                                {
                                    uint8_t t330 = (uint8_t)((((uint8_t *)&F.l61))[48] != 0);
                                    if (!t330) {
                                        goto gm_lb29;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l63), ((uint8_t *)&F.l61), 48);
                                    }
                                    {
                                        void * t331 = gm_l0;
                                        gm_b16_8 t332 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t331, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l63)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tnpifv20irnph t333;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t333 + 0), t332);
                                        gm_b16_8 t334 = gm_f_format_roe99uk((void *)NULL, cx, NULL, t333);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&t334));
                                        gm_l64 = t335;
                                    }
                                    goto gm_lb28;
                                }
gm_lb29:;
                                gm_b16_8 t336;
                                GM_ST(void *, (uint8_t *)&t336, (void *)(gm_sr4qbrk6tlgaa));
                                GM_ST(uintptr_t, (uint8_t *)&t336 + 8, (uintptr_t)(0));
                                gm_l64 = t336;
                            }
gm_lb28:;
                            {
                                void * t337 = gm_l0;
                                gm_b16_8 t338 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t337, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l59)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t339 = gm_l62;
                                if (t339) {
                                    gm_b16_8 t340;
                                    GM_ST(void *, (uint8_t *)&t340, (void *)(gm_sh0j2ggs1vvoa));
                                    GM_ST(uintptr_t, (uint8_t *)&t340 + 8, (uintptr_t)(1));
                                    gm_l153 = t340;
                                } else {
                                    gm_b16_8 t341;
                                    GM_ST(void *, (uint8_t *)&t341, (void *)(gm_sr4qbrk6tlgaa));
                                    GM_ST(uintptr_t, (uint8_t *)&t341 + 8, (uintptr_t)(0));
                                    gm_l153 = t341;
                                }
                                gm_b16_8 t342 = gm_l153;
                                void * t343 = gm_l0;
                                gm_b16_8 t344 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t343, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l60)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t345 = gm_l64;
                                gm_t0uuhaljsf410 t346;
                                GM_ST(gm_b16_8, ((uint8_t *)&t346 + 0), t338);
                                GM_ST(gm_b16_8, ((uint8_t *)&t346 + 16), t342);
                                GM_ST(gm_b16_8, ((uint8_t *)&t346 + 32), t344);
                                GM_ST(gm_b16_8, ((uint8_t *)&t346 + 48), t345);
                                gm_b16_8 t347 = gm_f_format_2tksaor((void *)NULL, cx, NULL, &t346);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t348 = GM_LD(gm_b16_8, ((uint8_t *)&t347));
                                gm_l152 = t348;
                            }
                            goto gm_lb25;
                        }
gm_lb27:;
                        {
                            uint8_t t349 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 0));
                            uint8_t t350 = (uint8_t)(t349 == ((uint8_t)2ULL));
                            if (!t350) {
                                goto gm_lb30;
                            }
                            {
                                memmove(((uint8_t *)&F.l65), (((uint8_t *)&F.l56) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l66), ((((uint8_t *)&F.l56) + 16) + 48), 56);
                            }
                            uint8_t t351 = GM_LD(uint8_t, ((((uint8_t *)&F.l56) + 16) + 104));
                            gm_l67 = t351;
                            uint8_t t352 = gm_l67;
                            if (t352) {
                                gm_b16_8 t353;
                                GM_ST(void *, (uint8_t *)&t353, (void *)(gm_soim4k70n6bc7));
                                GM_ST(uintptr_t, (uint8_t *)&t353 + 8, (uintptr_t)(2));
                                gm_l154 = t353;
                            } else {
                                gm_b16_8 t354;
                                GM_ST(void *, (uint8_t *)&t354, (void *)(gm_s7iqodsebhqlv));
                                GM_ST(uintptr_t, (uint8_t *)&t354 + 8, (uintptr_t)(4));
                                gm_l154 = t354;
                            }
                            {
                                gm_b16_8 t355 = gm_l154;
                                void * t356 = gm_l0;
                                gm_b16_8 t357 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t356, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l65)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t358 = gm_l0;
                                gm_b16_8 t359 = gm_f_show_place_ht45c98((void *)NULL, cx, NULL, t358, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l66)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tfeab279c16rr t360;
                                GM_ST(gm_b16_8, ((uint8_t *)&t360 + 0), t355);
                                GM_ST(gm_b16_8, ((uint8_t *)&t360 + 16), t357);
                                GM_ST(gm_b16_8, ((uint8_t *)&t360 + 32), t359);
                                gm_b16_8 t361 = gm_f_format_lflgtrt((void *)NULL, cx, NULL, &t360);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t362 = GM_LD(gm_b16_8, ((uint8_t *)&t361));
                                gm_l152 = t362;
                            }
                            goto gm_lb25;
                        }
gm_lb30:;
                        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 129, 22);
                    }
gm_lb25:;
                    gm_b16_8 t363 = gm_l152;
                    gm_l148 = t363;
                    goto gm_lb1;
                }
gm_lb24:;
            }
            {
                {
                    uint8_t t364 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t365 = (uint8_t)(t364 == ((uint8_t)10ULL));
                    if (!t365) {
                        goto gm_lb31;
                    }
                    uint32_t t366 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l68 = t366;
                    gm_b16_8 t367 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 8));
                    gm_l69 = t367;
                    uint8_t t368 = GM_LD(uint8_t, ((((uint8_t *)t80) + 16) + 24));
                    gm_l70 = t368;
                    uint32_t t369 = gm_l68;
                    uint8_t t370 = gm_l70;
                    if (t370) {
                        gm_b16_8 t371;
                        GM_ST(void *, (uint8_t *)&t371, (void *)(gm_smgbv7stmnf3g));
                        GM_ST(uintptr_t, (uint8_t *)&t371 + 8, (uintptr_t)(4));
                        gm_l155 = t371;
                    } else {
                        gm_b16_8 t372;
                        GM_ST(void *, (uint8_t *)&t372, (void *)(gm_s6pilvbjelm5p));
                        GM_ST(uintptr_t, (uint8_t *)&t372 + 8, (uintptr_t)(3));
                        gm_l155 = t372;
                    }
                    gm_b16_8 t373 = gm_l155;
                    uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&gm_l69) + 8));
                    gm_tnib7jap7lsbh t375;
                    GM_ST(uint32_t, (uint8_t *)&t375 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t375 + 0), t369);
                    GM_ST(gm_b16_8, ((uint8_t *)&t375 + 8), t373);
                    GM_ST(uint64_t, ((uint8_t *)&t375 + 24), t374);
                    gm_b16_8 t376 = gm_f_format_v84i07q((void *)NULL, cx, NULL, &t375);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t377 = GM_LD(gm_b16_8, ((uint8_t *)&t376));
                    gm_l148 = t377;
                    goto gm_lb1;
                }
gm_lb31:;
                {
                    uint8_t t378 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t379 = (uint8_t)(t378 == ((uint8_t)11ULL));
                    if (!t379) {
                        goto gm_lb32;
                    }
                    uint32_t t380 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l71 = t380;
                    {
                        memmove(((uint8_t *)&F.l72), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        uint32_t t381 = gm_l71;
                        void * t382 = gm_l0;
                        gm_b16_8 t383 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t382, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l72)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t384;
                        GM_ST(uint32_t, (uint8_t *)&t384 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t384 + 0), t381);
                        GM_ST(gm_b16_8, ((uint8_t *)&t384 + 8), t383);
                        gm_b16_8 t385 = gm_f_format_rhm3cfu((void *)NULL, cx, NULL, &t384);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t386 = GM_LD(gm_b16_8, ((uint8_t *)&t385));
                        gm_l148 = t386;
                    }
                    goto gm_lb1;
                }
gm_lb32:;
                {
                    uint8_t t387 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t388 = (uint8_t)(t387 == ((uint8_t)12ULL));
                    if (!t388) {
                        goto gm_lb33;
                    }
                    uint32_t t389 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l73 = t389;
                    {
                        memmove(((uint8_t *)&F.l74), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l75), ((((uint8_t *)t80) + 16) + 64), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l76), ((((uint8_t *)t80) + 16) + 112), 48);
                    }
                    uint8_t t390 = GM_LD(uint8_t, ((((uint8_t *)t80) + 16) + 160));
                    gm_l77 = t390;
                    uint64_t t391 = GM_LD(uint64_t, ((((uint8_t *)t80) + 16) + 168));
                    gm_l78 = t391;
                    {
                        uint32_t t392 = gm_l73;
                        void * t393 = gm_l0;
                        gm_b16_8 t394 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t393, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l74)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t395 = gm_l0;
                        gm_b16_8 t396 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t395, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l75)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t397 = gm_l77;
                        if (t397) {
                            gm_b16_8 t398;
                            GM_ST(void *, (uint8_t *)&t398, (void *)(gm_sh0j2ggs1vvoa));
                            GM_ST(uintptr_t, (uint8_t *)&t398 + 8, (uintptr_t)(1));
                            gm_l156 = t398;
                        } else {
                            gm_b16_8 t399;
                            GM_ST(void *, (uint8_t *)&t399, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t399 + 8, (uintptr_t)(0));
                            gm_l156 = t399;
                        }
                        gm_b16_8 t400 = gm_l156;
                        void * t401 = gm_l0;
                        gm_b16_8 t402 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t401, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l76)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t403 = gm_l78;
                        gm_t0n038639lfeq t404;
                        GM_ST(uint32_t, (uint8_t *)&t404 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t404 + 0), t392);
                        GM_ST(gm_b16_8, ((uint8_t *)&t404 + 8), t394);
                        GM_ST(gm_b16_8, ((uint8_t *)&t404 + 24), t396);
                        GM_ST(gm_b16_8, ((uint8_t *)&t404 + 40), t400);
                        GM_ST(gm_b16_8, ((uint8_t *)&t404 + 56), t402);
                        GM_ST(uint64_t, ((uint8_t *)&t404 + 72), t403);
                        gm_b16_8 t405 = gm_f_format_9ebsfc3((void *)NULL, cx, NULL, &t404);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t406 = GM_LD(gm_b16_8, ((uint8_t *)&t405));
                        gm_l148 = t406;
                    }
                    goto gm_lb1;
                }
gm_lb33:;
            }
            {
                {
                    uint8_t t407 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t408 = (uint8_t)(t407 == ((uint8_t)13ULL));
                    if (!t408) {
                        goto gm_lb34;
                    }
                    {
                        memmove(((uint8_t *)&F.l79), (((uint8_t *)t80) + 16), 64);
                    }
                    gm_b16_8 t409 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 64));
                    gm_l80 = t409;
                    gm_b16_8 t410 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 96));
                    gm_l81 = t410;
                    {
                        memmove(((uint8_t *)&F.l82), ((((uint8_t *)t80) + 16) + 112), 64);
                    }
                    {
                        {
                            uint8_t t411 = GM_LD(uint8_t, (((uint8_t *)&F.l79) + 0));
                            uint8_t t412 = (uint8_t)(t411 == ((uint8_t)0ULL));
                            if (!t412) {
                                goto gm_lb36;
                            }
                            {
                                memmove(((uint8_t *)&gm_l83), (((uint8_t *)&F.l79) + 16), 24);
                            }
                            uint32_t t413 = GM_LD(uint32_t, ((((uint8_t *)&F.l79) + 16) + 24));
                            gm_l84 = t413;
                            {
                                void * t414 = gm_l0;
                                void * t415 = GM_LD(void *, ((uint8_t *)t414));
                                void * t416 = (void *)(((uint8_t *)t415) + 8);
                                void * t417 = (void *)((uint8_t *)&gm_l83);
                                gm_b16_8 t418 = gm_f_show_ref_aqt1t7c((void *)NULL, cx, NULL, t416, t417);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint32_t t419 = gm_l84;
                                gm_tommf4j9upomc t420;
                                GM_ST(uint32_t, (uint8_t *)&t420 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t420 + 0), t418);
                                GM_ST(uint32_t, ((uint8_t *)&t420 + 16), t419);
                                gm_b16_8 t421 = gm_f_format_tk8o0km((void *)NULL, cx, NULL, &t420);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t422 = GM_LD(gm_b16_8, ((uint8_t *)&t421));
                                gm_l86 = t422;
                            }
                            goto gm_lb35;
                        }
gm_lb36:;
                        {
                            uint8_t t423 = GM_LD(uint8_t, (((uint8_t *)&F.l79) + 0));
                            uint8_t t424 = (uint8_t)(t423 == ((uint8_t)1ULL));
                            if (!t424) {
                                goto gm_lb37;
                            }
                            {
                                memmove(((uint8_t *)&F.l85), (((uint8_t *)&F.l79) + 16), 48);
                            }
                            {
                                void * t425 = gm_l0;
                                gm_b16_8 t426 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t425, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l85)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l86 = t426;
                            }
                            goto gm_lb35;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 141, 26);
                    }
gm_lb35:;
                    {
                        {
                            uint8_t t427 = (uint8_t)((((uint8_t *)&F.l82))[48] != 0);
                            if (!t427) {
                                goto gm_lb39;
                            }
                            {
                                memmove(((uint8_t *)&F.l87), ((uint8_t *)&F.l82), 48);
                            }
                            {
                                void * t428 = gm_l0;
                                gm_b16_8 t429 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t428, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l87)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t430;
                                GM_ST(gm_b16_8, ((uint8_t *)&t430 + 0), t429);
                                gm_b16_8 t431 = gm_f_format_nhi54ho((void *)NULL, cx, NULL, t430);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t432 = GM_LD(gm_b16_8, ((uint8_t *)&t431));
                                gm_l88 = t432;
                            }
                            goto gm_lb38;
                        }
gm_lb39:;
                        uint64_t t433 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                        gm_t4ce0jd3tdro4 t434;
                        GM_ST(uint64_t, ((uint8_t *)&t434 + 0), t433);
                        gm_b16_8 t435 = gm_f_format_8f57er0((void *)NULL, cx, NULL, t434);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t436 = GM_LD(gm_b16_8, ((uint8_t *)&t435));
                        gm_l88 = t436;
                    }
gm_lb38:;
                    {
                        gm_b16_8 t437 = gm_l86;
                        gm_b16_8 t438 = gm_l88;
                        void * t439 = gm_l0;
                        gm_b16_8 t440 = gm_l81;
                        gm_b16_8 t441 = GM_LD(gm_b16_8, ((uint8_t *)&t440));
                        gm_b16_8 t442 = gm_f_show_values_be05laq((void *)NULL, cx, NULL, t439, t441);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tfeab279c16rr t443;
                        GM_ST(gm_b16_8, ((uint8_t *)&t443 + 0), t437);
                        GM_ST(gm_b16_8, ((uint8_t *)&t443 + 16), t438);
                        GM_ST(gm_b16_8, ((uint8_t *)&t443 + 32), t442);
                        gm_b16_8 t444 = gm_f_format_imckojo((void *)NULL, cx, NULL, &t443);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t445 = GM_LD(gm_b16_8, ((uint8_t *)&t444));
                        gm_l148 = t445;
                    }
                    goto gm_lb1;
                }
gm_lb34:;
            }
            {
                {
                    uint8_t t446 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t447 = (uint8_t)(t446 == ((uint8_t)27ULL));
                    if (!t447) {
                        goto gm_lb40;
                    }
                    uint32_t t448 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l89 = t448;
                    gm_b16_8 t449 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 8));
                    gm_l90 = t449;
                    void * t450 = gm_l0;
                    uint64_t t451 = gm_l1;
                    uint32_t t452 = gm_l89;
                    gm_t88rcucg1b7uk t453;
                    GM_ST(uint32_t, ((uint8_t *)&t453 + 0), t452);
                    gm_b16_8 t454 = gm_f_format_qh5v7ts((void *)NULL, cx, NULL, t453);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t455 = GM_LD(gm_b16_8, ((uint8_t *)&t454));
                    gm_b0_1 t456 = gm_f_line_8gurres((void *)NULL, cx, NULL, t450, t451, t455);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t457 = gm_l0;
                    uint64_t t458 = gm_l1;
                    uint64_t r459; bool o460 = __builtin_add_overflow(t458, ((uint64_t)1ULL), &r459);
                    if (o460) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 150, 26);
                    uint64_t t461 = r459;
                    gm_b16_8 t462 = gm_l90;
                    gm_b16_8 t463 = GM_LD(gm_b16_8, ((uint8_t *)&t462));
                    gm_b0_1 t464 = gm_f_show_insts_86phh1q((void *)NULL, cx, NULL, t457, t461, t463);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb40:;
                {
                    uint8_t t465 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t466 = (uint8_t)(t465 == ((uint8_t)28ULL));
                    if (!t466) {
                        goto gm_lb41;
                    }
                    uint32_t t467 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l91 = t467;
                    gm_b16_8 t468 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 8));
                    gm_l92 = t468;
                    void * t469 = gm_l0;
                    uint64_t t470 = gm_l1;
                    uint32_t t471 = gm_l91;
                    gm_t88rcucg1b7uk t472;
                    GM_ST(uint32_t, ((uint8_t *)&t472 + 0), t471);
                    gm_b16_8 t473 = gm_f_format_qpj4o1j((void *)NULL, cx, NULL, t472);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t474 = GM_LD(gm_b16_8, ((uint8_t *)&t473));
                    gm_b0_1 t475 = gm_f_line_8gurres((void *)NULL, cx, NULL, t469, t470, t474);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t476 = gm_l0;
                    uint64_t t477 = gm_l1;
                    uint64_t r478; bool o479 = __builtin_add_overflow(t477, ((uint64_t)1ULL), &r478);
                    if (o479) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 155, 26);
                    uint64_t t480 = r478;
                    gm_b16_8 t481 = gm_l92;
                    gm_b16_8 t482 = GM_LD(gm_b16_8, ((uint8_t *)&t481));
                    gm_b0_1 t483 = gm_f_show_insts_86phh1q((void *)NULL, cx, NULL, t476, t480, t482);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb41:;
                {
                    uint8_t t484 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t485 = (uint8_t)(t484 == ((uint8_t)29ULL));
                    if (!t485) {
                        goto gm_lb42;
                    }
                    {
                        memmove(((uint8_t *)&F.l93), (((uint8_t *)t80) + 16), 48);
                    }
                    gm_b16_8 t486 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 48));
                    gm_l94 = t486;
                    gm_b16_8 t487 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 64));
                    gm_l95 = t487;
                    {
                        void * t488 = gm_l0;
                        uint64_t t489 = gm_l1;
                        void * t490 = gm_l0;
                        gm_b16_8 t491 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t490, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l93)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t492;
                        GM_ST(gm_b16_8, ((uint8_t *)&t492 + 0), t491);
                        gm_b16_8 t493 = gm_f_format_uorsmi5((void *)NULL, cx, NULL, t492);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t494 = GM_LD(gm_b16_8, ((uint8_t *)&t493));
                        gm_b0_1 t495 = gm_f_line_8gurres((void *)NULL, cx, NULL, t488, t489, t494);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t496 = gm_l0;
                    uint64_t t497 = gm_l1;
                    uint64_t r498; bool o499 = __builtin_add_overflow(t497, ((uint64_t)1ULL), &r498);
                    if (o499) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 160, 26);
                    uint64_t t500 = r498;
                    gm_b16_8 t501 = gm_l94;
                    gm_b16_8 t502 = GM_LD(gm_b16_8, ((uint8_t *)&t501));
                    gm_b0_1 t503 = gm_f_show_insts_86phh1q((void *)NULL, cx, NULL, t496, t500, t502);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t504 = GM_LD(uint64_t, (((uint8_t *)&gm_l95) + 8));
                    uint8_t t505 = (t504 > ((uint64_t)0ULL));
                    if (t505) {
                        void * t506 = gm_l0;
                        uint64_t t507 = gm_l1;
                        gm_b16_8 t508;
                        GM_ST(void *, (uint8_t *)&t508, (void *)(gm_s9es2tos1bhfp));
                        GM_ST(uintptr_t, (uint8_t *)&t508 + 8, (uintptr_t)(4));
                        gm_b0_1 t509 = gm_f_line_8gurres((void *)NULL, cx, NULL, t506, t507, t508);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t510 = gm_l0;
                        uint64_t t511 = gm_l1;
                        uint64_t r512; bool o513 = __builtin_add_overflow(t511, ((uint64_t)1ULL), &r512);
                        if (o513) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 163, 30);
                        uint64_t t514 = r512;
                        gm_b16_8 t515 = gm_l95;
                        gm_b16_8 t516 = GM_LD(gm_b16_8, ((uint8_t *)&t515));
                        gm_b0_1 t517 = gm_f_show_insts_86phh1q((void *)NULL, cx, NULL, t510, t514, t516);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb42:;
            }
            {
                {
                    uint8_t t518 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t519 = (uint8_t)(t518 == ((uint8_t)30ULL));
                    if (!t519) {
                        goto gm_lb43;
                    }
                    uint32_t t520 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l96 = t520;
                    uint32_t t521 = gm_l96;
                    gm_t88rcucg1b7uk t522;
                    GM_ST(uint32_t, ((uint8_t *)&t522 + 0), t521);
                    gm_b16_8 t523 = gm_f_format_9nnk75h((void *)NULL, cx, NULL, t522);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t524 = GM_LD(gm_b16_8, ((uint8_t *)&t523));
                    gm_l148 = t524;
                    goto gm_lb1;
                }
gm_lb43:;
                {
                    uint8_t t525 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t526 = (uint8_t)(t525 == ((uint8_t)31ULL));
                    if (!t526) {
                        goto gm_lb44;
                    }
                    {
                        memmove(((uint8_t *)&F.l97), (((uint8_t *)t80) + 16), 48);
                    }
                    uint8_t t527 = GM_LD(uint8_t, ((((uint8_t *)t80) + 16) + 48));
                    gm_l98 = t527;
                    uint32_t t528 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 52));
                    gm_l99 = t528;
                    uint8_t t529 = gm_l98;
                    if (t529) {
                        gm_b16_8 t530;
                        GM_ST(void *, (uint8_t *)&t530, (void *)(gm_s85dm2g5teksu));
                        GM_ST(uintptr_t, (uint8_t *)&t530 + 8, (uintptr_t)(6));
                        gm_l157 = t530;
                    } else {
                        gm_b16_8 t531;
                        GM_ST(void *, (uint8_t *)&t531, (void *)(gm_sl9nvct67or45));
                        GM_ST(uintptr_t, (uint8_t *)&t531 + 8, (uintptr_t)(2));
                        gm_l157 = t531;
                    }
                    {
                        gm_b16_8 t532 = gm_l157;
                        void * t533 = gm_l0;
                        gm_b16_8 t534 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t533, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l97)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t535 = gm_l99;
                        gm_td7tfovebirdn t536;
                        GM_ST(uint32_t, (uint8_t *)&t536 + 36, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t536 + 0), t532);
                        GM_ST(gm_b16_8, ((uint8_t *)&t536 + 16), t534);
                        GM_ST(uint32_t, ((uint8_t *)&t536 + 32), t535);
                        gm_b16_8 t537 = gm_f_format_hsf8arh((void *)NULL, cx, NULL, &t536);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t538 = GM_LD(gm_b16_8, ((uint8_t *)&t537));
                        gm_l148 = t538;
                    }
                    goto gm_lb1;
                }
gm_lb44:;
                {
                    uint8_t t539 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t540 = (uint8_t)(t539 == ((uint8_t)32ULL));
                    if (!t540) {
                        goto gm_lb45;
                    }
                    memmove(((uint8_t *)&F.l100), (((uint8_t *)t80) + 16), 64);
                    {
                        {
                            uint8_t t541 = (uint8_t)((((uint8_t *)&F.l100))[48] != 0);
                            if (!t541) {
                                goto gm_lb47;
                            }
                            {
                                memmove(((uint8_t *)&F.l101), ((uint8_t *)&F.l100), 48);
                            }
                            {
                                void * t542 = gm_l0;
                                gm_b16_8 t543 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t542, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l101)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t544;
                                GM_ST(gm_b16_8, ((uint8_t *)&t544 + 0), t543);
                                gm_b16_8 t545 = gm_f_format_arud364((void *)NULL, cx, NULL, t544);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t546 = GM_LD(gm_b16_8, ((uint8_t *)&t545));
                                gm_l158 = t546;
                            }
                            goto gm_lb46;
                        }
gm_lb47:;
                        gm_b16_8 t547;
                        GM_ST(void *, (uint8_t *)&t547, (void *)(gm_s277jq8ulrihr));
                        GM_ST(uintptr_t, (uint8_t *)&t547 + 8, (uintptr_t)(6));
                        gm_l158 = t547;
                    }
gm_lb46:;
                    gm_b16_8 t548 = gm_l158;
                    gm_l148 = t548;
                    goto gm_lb1;
                }
gm_lb45:;
                {
                    uint8_t t549 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t550 = (uint8_t)(t549 == ((uint8_t)33ULL));
                    if (!t550) {
                        goto gm_lb48;
                    }
                    uint8_t t551 = GM_LD(uint8_t, (((uint8_t *)t80) + 16));
                    gm_l102 = t551;
                    gm_b16_8 t552 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 8));
                    gm_l103 = t552;
                    void * t553 = gm_l0;
                    uint64_t t554 = gm_l1;
                    uint8_t t555 = gm_l102;
                    if (t555) {
                        gm_b16_8 t556;
                        GM_ST(void *, (uint8_t *)&t556, (void *)(gm_ser8ip7vtbv6c));
                        GM_ST(uintptr_t, (uint8_t *)&t556 + 8, (uintptr_t)(8));
                        gm_l159 = t556;
                    } else {
                        gm_b16_8 t557;
                        GM_ST(void *, (uint8_t *)&t557, (void *)(gm_sllcm1pqagh28));
                        GM_ST(uintptr_t, (uint8_t *)&t557 + 8, (uintptr_t)(5));
                        gm_l159 = t557;
                    }
                    gm_b16_8 t558 = gm_l159;
                    gm_b0_1 t559 = gm_f_line_8gurres((void *)NULL, cx, NULL, t553, t554, t558);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t560 = gm_l0;
                    uint64_t t561 = gm_l1;
                    uint64_t r562; bool o563 = __builtin_add_overflow(t561, ((uint64_t)1ULL), &r562);
                    if (o563) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 172, 26);
                    uint64_t t564 = r562;
                    gm_b16_8 t565 = gm_l103;
                    gm_b16_8 t566 = GM_LD(gm_b16_8, ((uint8_t *)&t565));
                    gm_b0_1 t567 = gm_f_show_insts_86phh1q((void *)NULL, cx, NULL, t560, t564, t566);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb48:;
            }
            {
                {
                    uint8_t t568 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t569 = (uint8_t)(t568 == ((uint8_t)34ULL));
                    if (!t569) {
                        goto gm_lb49;
                    }
                    {
                        memmove(((uint8_t *)&F.l104), (((uint8_t *)t80) + 16), 48);
                    }
                    {
                        void * t570 = gm_l0;
                        gm_b16_8 t571 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t570, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l104)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t572;
                        GM_ST(gm_b16_8, ((uint8_t *)&t572 + 0), t571);
                        gm_b16_8 t573 = gm_f_format_h5udufq((void *)NULL, cx, NULL, t572);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t574 = GM_LD(gm_b16_8, ((uint8_t *)&t573));
                        gm_l148 = t574;
                    }
                    goto gm_lb1;
                }
gm_lb49:;
                {
                    uint8_t t575 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t576 = (uint8_t)(t575 == ((uint8_t)42ULL));
                    if (!t576) {
                        goto gm_lb50;
                    }
                    uint32_t t577 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l105 = t577;
                    uint32_t t578 = gm_l105;
                    gm_t88rcucg1b7uk t579;
                    GM_ST(uint32_t, ((uint8_t *)&t579 + 0), t578);
                    gm_b16_8 t580 = gm_f_format_4haa7ls((void *)NULL, cx, NULL, t579);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t581 = GM_LD(gm_b16_8, ((uint8_t *)&t580));
                    gm_l148 = t581;
                    goto gm_lb1;
                }
gm_lb50:;
                {
                    uint8_t t582 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t583 = (uint8_t)(t582 == ((uint8_t)43ULL));
                    if (!t583) {
                        goto gm_lb51;
                    }
                    gm_b16_8 t584;
                    GM_ST(void *, (uint8_t *)&t584, (void *)(gm_slr4hrkmmmk3q));
                    GM_ST(uintptr_t, (uint8_t *)&t584 + 8, (uintptr_t)(6));
                    gm_l148 = t584;
                    goto gm_lb1;
                }
gm_lb51:;
                {
                    uint8_t t585 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t586 = (uint8_t)(t585 == ((uint8_t)44ULL));
                    if (!t586) {
                        goto gm_lb52;
                    }
                    gm_b16_8 t587;
                    GM_ST(void *, (uint8_t *)&t587, (void *)(gm_s52ntohgadejq));
                    GM_ST(uintptr_t, (uint8_t *)&t587 + 8, (uintptr_t)(11));
                    gm_l148 = t587;
                    goto gm_lb1;
                }
gm_lb52:;
                {
                    uint8_t t588 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t589 = (uint8_t)(t588 == ((uint8_t)45ULL));
                    if (!t589) {
                        goto gm_lb53;
                    }
                    gm_t9805qtonbsag t590 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t80) + 16));
                    gm_l106 = t590;
                    void * t591 = GM_LD(void *, ((((uint8_t *)t80) + 16) + 8));
                    gm_l107 = t591;
                    gm_t9805qtonbsag t592 = gm_l106;
                    gm_b16_8 t593 = gm_f_show_dst_vs28tpj((void *)NULL, cx, NULL, t592);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t594 = gm_l107;
                    gm_b16_8 t595 = gm_f_tir_kind_fqqhk25(t594);
                    gm_t6j6smj7qoctu t596;
                    GM_ST(gm_b16_8, ((uint8_t *)&t596 + 0), t593);
                    GM_ST(gm_b16_8, ((uint8_t *)&t596 + 16), t595);
                    gm_b16_8 t597 = gm_f_format_a4nv9mc((void *)NULL, cx, NULL, &t596);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t598 = GM_LD(gm_b16_8, ((uint8_t *)&t597));
                    gm_l148 = t598;
                    goto gm_lb1;
                }
gm_lb53:;
                {
                    uint8_t t599 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t600 = (uint8_t)(t599 == ((uint8_t)19ULL));
                    if (!t600) {
                        goto gm_lb54;
                    }
                    uint32_t t601 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l108 = t601;
                    void * t602 = GM_LD(void *, ((((uint8_t *)t80) + 16) + 8));
                    gm_l109 = t602;
                    uint32_t t603 = gm_l108;
                    void * t604 = gm_l109;
                    uint64_t t605 = GM_LD(uint64_t, (((uint8_t *)t604) + 8));
                    gm_tb31k5l794t7p t606;
                    GM_ST(uint32_t, (uint8_t *)&t606 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t606 + 0), t603);
                    GM_ST(uint64_t, ((uint8_t *)&t606 + 8), t605);
                    gm_b16_8 t607 = gm_f_format_ogqcjkh((void *)NULL, cx, NULL, t606);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t608 = GM_LD(gm_b16_8, ((uint8_t *)&t607));
                    gm_l148 = t608;
                    goto gm_lb1;
                }
gm_lb54:;
            }
            {
                {
                    uint8_t t609 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t610 = (uint8_t)(t609 == ((uint8_t)20ULL));
                    if (!t610) {
                        goto gm_lb55;
                    }
                    uint32_t t611 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l110 = t611;
                    uint8_t t612 = GM_LD(uint8_t, ((((uint8_t *)t80) + 16) + 4));
                    gm_l111 = t612;
                    {
                        memmove(((uint8_t *)&F.l112), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l113), ((((uint8_t *)t80) + 16) + 64), 48);
                    }
                    {
                        uint32_t t613 = gm_l110;
                        uint8_t t614 = gm_l111;
                        if (t614) {
                            gm_b16_8 t615;
                            GM_ST(void *, (uint8_t *)&t615, (void *)(gm_sh4e4kqha06b3));
                            GM_ST(uintptr_t, (uint8_t *)&t615 + 8, (uintptr_t)(6));
                            gm_l160 = t615;
                        } else {
                            gm_b16_8 t616;
                            GM_ST(void *, (uint8_t *)&t616, (void *)(gm_svbhcvlahd4n2));
                            GM_ST(uintptr_t, (uint8_t *)&t616 + 8, (uintptr_t)(2));
                            gm_l160 = t616;
                        }
                        gm_b16_8 t617 = gm_l160;
                        void * t618 = gm_l0;
                        gm_b16_8 t619 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t618, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l112)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t620 = gm_l0;
                        gm_b16_8 t621 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t620, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l113)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl4mjim8icrii t622;
                        GM_ST(uint32_t, (uint8_t *)&t622 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t622 + 0), t613);
                        GM_ST(gm_b16_8, ((uint8_t *)&t622 + 8), t617);
                        GM_ST(gm_b16_8, ((uint8_t *)&t622 + 24), t619);
                        GM_ST(gm_b16_8, ((uint8_t *)&t622 + 40), t621);
                        gm_b16_8 t623 = gm_f_format_nh1dr9b((void *)NULL, cx, NULL, &t622);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t624 = GM_LD(gm_b16_8, ((uint8_t *)&t623));
                        gm_l148 = t624;
                    }
                    goto gm_lb1;
                }
gm_lb55:;
                {
                    uint8_t t625 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t626 = (uint8_t)(t625 == ((uint8_t)21ULL));
                    if (!t626) {
                        goto gm_lb56;
                    }
                    uint32_t t627 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l114 = t627;
                    {
                        memmove(((uint8_t *)&F.l115), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    uint32_t t628 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 64));
                    gm_l116 = t628;
                    {
                        uint32_t t629 = gm_l114;
                        void * t630 = gm_l0;
                        gm_b16_8 t631 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t630, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l115)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t632 = gm_l116;
                        gm_t5g5vgung6h6s t633;
                        GM_ST(uint32_t, (uint8_t *)&t633 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t633 + 28, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t633 + 0), t629);
                        GM_ST(gm_b16_8, ((uint8_t *)&t633 + 8), t631);
                        GM_ST(uint32_t, ((uint8_t *)&t633 + 24), t632);
                        gm_b16_8 t634 = gm_f_format_pcosh30((void *)NULL, cx, NULL, &t633);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t635 = GM_LD(gm_b16_8, ((uint8_t *)&t634));
                        gm_l148 = t635;
                    }
                    goto gm_lb1;
                }
gm_lb56:;
                {
                    uint8_t t636 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t637 = (uint8_t)(t636 == ((uint8_t)22ULL));
                    if (!t637) {
                        goto gm_lb57;
                    }
                    uint32_t t638 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l117 = t638;
                    {
                        memmove(((uint8_t *)&F.l118), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    uint32_t t639 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 64));
                    gm_l119 = t639;
                    {
                        memmove(((uint8_t *)&F.l120), ((((uint8_t *)t80) + 16) + 80), 48);
                    }
                    {
                        uint32_t t640 = gm_l117;
                        void * t641 = gm_l0;
                        gm_b16_8 t642 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t641, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l118)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t643 = gm_l119;
                        void * t644 = gm_l0;
                        gm_b16_8 t645 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t644, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l120)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvi24gafvcime t646;
                        GM_ST(uint32_t, (uint8_t *)&t646 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t646 + 28, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t646 + 0), t640);
                        GM_ST(gm_b16_8, ((uint8_t *)&t646 + 8), t642);
                        GM_ST(uint32_t, ((uint8_t *)&t646 + 24), t643);
                        GM_ST(gm_b16_8, ((uint8_t *)&t646 + 32), t645);
                        gm_b16_8 t647 = gm_f_format_5lfjq97((void *)NULL, cx, NULL, &t646);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t648 = GM_LD(gm_b16_8, ((uint8_t *)&t647));
                        gm_l148 = t648;
                    }
                    goto gm_lb1;
                }
gm_lb57:;
            }
            {
                {
                    uint8_t t649 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t650 = (uint8_t)(t649 == ((uint8_t)35ULL));
                    if (!t650) {
                        goto gm_lb58;
                    }
                    memmove(((uint8_t *)&F.l121), (((uint8_t *)t80) + 16), 64);
                    {
                        {
                            uint8_t t651 = (uint8_t)((((uint8_t *)&F.l121))[48] != 0);
                            if (!t651) {
                                goto gm_lb60;
                            }
                            {
                                memmove(((uint8_t *)&F.l122), ((uint8_t *)&F.l121), 48);
                            }
                            {
                                void * t652 = gm_l0;
                                gm_b16_8 t653 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t652, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l122)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t654;
                                GM_ST(gm_b16_8, ((uint8_t *)&t654 + 0), t653);
                                gm_b16_8 t655 = gm_f_format_heagbs6((void *)NULL, cx, NULL, t654);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t656 = GM_LD(gm_b16_8, ((uint8_t *)&t655));
                                gm_l161 = t656;
                            }
                            goto gm_lb59;
                        }
gm_lb60:;
                        gm_b16_8 t657;
                        GM_ST(void *, (uint8_t *)&t657, (void *)(gm_se8mq1e2gn8h6));
                        GM_ST(uintptr_t, (uint8_t *)&t657 + 8, (uintptr_t)(11));
                        gm_l161 = t657;
                    }
gm_lb59:;
                    gm_b16_8 t658 = gm_l161;
                    gm_l148 = t658;
                    goto gm_lb1;
                }
gm_lb58:;
                {
                    uint8_t t659 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t660 = (uint8_t)(t659 == ((uint8_t)36ULL));
                    if (!t660) {
                        goto gm_lb61;
                    }
                    gm_b16_8 t661 = GM_LD(gm_b16_8, (((uint8_t *)t80) + 16));
                    gm_l123 = t661;
                    void * t662 = gm_l0;
                    uint64_t t663 = gm_l1;
                    gm_b16_8 t664;
                    GM_ST(void *, (uint8_t *)&t664, (void *)(gm_svvf5qhjb1oan));
                    GM_ST(uintptr_t, (uint8_t *)&t664 + 8, (uintptr_t)(10));
                    gm_b0_1 t665 = gm_f_line_8gurres((void *)NULL, cx, NULL, t662, t663, t664);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t666 = gm_l0;
                    uint64_t t667 = gm_l1;
                    uint64_t r668; bool o669 = __builtin_add_overflow(t667, ((uint64_t)1ULL), &r668);
                    if (o669) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 187, 26);
                    uint64_t t670 = r668;
                    gm_b16_8 t671 = gm_l123;
                    gm_b16_8 t672 = GM_LD(gm_b16_8, ((uint8_t *)&t671));
                    gm_b0_1 t673 = gm_f_show_insts_86phh1q((void *)NULL, cx, NULL, t666, t670, t672);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb61:;
                {
                    uint8_t t674 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t675 = (uint8_t)(t674 == ((uint8_t)37ULL));
                    if (!t675) {
                        goto gm_lb62;
                    }
                    uint32_t t676 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l124 = t676;
                    uint32_t t677 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 4));
                    gm_l125 = t677;
                    gm_b16_8 t678 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 8));
                    gm_l126 = t678;
                    {
                        memmove(((uint8_t *)&F.l127), ((((uint8_t *)t80) + 16) + 32), 64);
                    }
                    gm_b16_8 t679 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 96));
                    gm_l128 = t679;
                    {
                        {
                            uint8_t t680 = (uint8_t)((((uint8_t *)&F.l127))[48] != 0);
                            if (!t680) {
                                goto gm_lb64;
                            }
                            {
                                memmove(((uint8_t *)&F.l129), ((uint8_t *)&F.l127), 48);
                            }
                            {
                                void * t681 = gm_l0;
                                gm_b16_8 t682 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t681, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l129)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t683;
                                GM_ST(gm_b16_8, ((uint8_t *)&t683 + 0), t682);
                                gm_b16_8 t684 = gm_f_format_lpm1a8i((void *)NULL, cx, NULL, t683);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t685 = GM_LD(gm_b16_8, ((uint8_t *)&t684));
                                gm_l130 = t685;
                            }
                            goto gm_lb63;
                        }
gm_lb64:;
                        gm_b16_8 t686;
                        GM_ST(void *, (uint8_t *)&t686, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t686 + 8, (uintptr_t)(0));
                        gm_l130 = t686;
                    }
gm_lb63:;
                    {
                        void * t687 = gm_l0;
                        uint64_t t688 = gm_l1;
                        uint32_t t689 = gm_l124;
                        uint32_t t690 = gm_l125;
                        gm_b16_8 t691 = gm_l130;
                        gm_t2s5j3n0guq0t t692;
                        GM_ST(uint32_t, ((uint8_t *)&t692 + 0), t689);
                        GM_ST(uint32_t, ((uint8_t *)&t692 + 4), t690);
                        GM_ST(gm_b16_8, ((uint8_t *)&t692 + 8), t691);
                        gm_b16_8 t693 = gm_f_format_e07dbdl((void *)NULL, cx, NULL, &t692);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t694 = GM_LD(gm_b16_8, ((uint8_t *)&t693));
                        gm_b0_1 t695 = gm_f_line_8gurres((void *)NULL, cx, NULL, t687, t688, t694);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t696 = gm_l0;
                    uint64_t t697 = gm_l1;
                    uint64_t r698; bool o699 = __builtin_add_overflow(t697, ((uint64_t)2ULL), &r698);
                    if (o699) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 193, 26);
                    uint64_t t700 = r698;
                    gm_b16_8 t701 = gm_l126;
                    gm_b16_8 t702 = GM_LD(gm_b16_8, ((uint8_t *)&t701));
                    gm_b0_1 t703 = gm_f_show_insts_86phh1q((void *)NULL, cx, NULL, t696, t700, t702);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t704 = gm_l0;
                    uint64_t t705 = gm_l1;
                    uint64_t r706; bool o707 = __builtin_add_overflow(t705, ((uint64_t)1ULL), &r706);
                    if (o707) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 194, 20);
                    uint64_t t708 = r706;
                    gm_b16_8 t709;
                    GM_ST(void *, (uint8_t *)&t709, (void *)(gm_sedqspk7o41v4));
                    GM_ST(uintptr_t, (uint8_t *)&t709 + 8, (uintptr_t)(2));
                    gm_b0_1 t710 = gm_f_line_8gurres((void *)NULL, cx, NULL, t704, t708, t709);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t711 = gm_l0;
                    uint64_t t712 = gm_l1;
                    uint64_t r713; bool o714 = __builtin_add_overflow(t712, ((uint64_t)2ULL), &r713);
                    if (o714) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 195, 26);
                    uint64_t t715 = r713;
                    gm_b16_8 t716 = gm_l128;
                    gm_b16_8 t717 = GM_LD(gm_b16_8, ((uint8_t *)&t716));
                    gm_b0_1 t718 = gm_f_show_insts_86phh1q((void *)NULL, cx, NULL, t711, t715, t717);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb62:;
            }
            {
                {
                    uint8_t t719 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t720 = (uint8_t)(t719 == ((uint8_t)38ULL));
                    if (!t720) {
                        goto gm_lb65;
                    }
                    memmove(((uint8_t *)&F.l131), (((uint8_t *)t80) + 16), 80);
                    {
                        {
                            uint8_t t721 = GM_LD(uint8_t, (((uint8_t *)&F.l131) + 0));
                            uint8_t t722 = (uint8_t)(t721 == ((uint8_t)0ULL));
                            if (!t722) {
                                goto gm_lb67;
                            }
                            uint32_t t723 = GM_LD(uint32_t, (((uint8_t *)&F.l131) + 16));
                            gm_l132 = t723;
                            uint32_t t724 = gm_l132;
                            gm_t88rcucg1b7uk t725;
                            GM_ST(uint32_t, ((uint8_t *)&t725 + 0), t724);
                            gm_b16_8 t726 = gm_f_format_nupuv5d((void *)NULL, cx, NULL, t725);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t727 = GM_LD(gm_b16_8, ((uint8_t *)&t726));
                            gm_l162 = t727;
                            goto gm_lb66;
                        }
gm_lb67:;
                        {
                            uint8_t t728 = GM_LD(uint8_t, (((uint8_t *)&F.l131) + 0));
                            uint8_t t729 = (uint8_t)(t728 == ((uint8_t)1ULL));
                            if (!t729) {
                                goto gm_lb68;
                            }
                            uint32_t t730 = GM_LD(uint32_t, (((uint8_t *)&F.l131) + 16));
                            gm_l133 = t730;
                            {
                                memmove(((uint8_t *)&F.l134), ((((uint8_t *)&F.l131) + 16) + 16), 48);
                            }
                            {
                                uint32_t t731 = gm_l133;
                                void * t732 = gm_l0;
                                gm_b16_8 t733 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t732, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l134)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tiilmfd16v3fc t734;
                                GM_ST(uint32_t, (uint8_t *)&t734 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t734 + 0), t731);
                                GM_ST(gm_b16_8, ((uint8_t *)&t734 + 8), t733);
                                gm_b16_8 t735 = gm_f_format_g4q14du((void *)NULL, cx, NULL, &t734);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t736 = GM_LD(gm_b16_8, ((uint8_t *)&t735));
                                gm_l162 = t736;
                            }
                            goto gm_lb66;
                        }
gm_lb68:;
                        {
                            uint8_t t737 = GM_LD(uint8_t, (((uint8_t *)&F.l131) + 0));
                            uint8_t t738 = (uint8_t)(t737 == ((uint8_t)2ULL));
                            if (!t738) {
                                goto gm_lb69;
                            }
                            gm_b16_8 t739 = GM_LD(gm_b16_8, (((uint8_t *)&F.l131) + 16));
                            gm_l135 = t739;
                            {
                                memmove(((uint8_t *)&F.l136), ((((uint8_t *)&F.l131) + 16) + 16), 48);
                            }
                            {
                                uint64_t t740 = GM_LD(uint64_t, (((uint8_t *)&gm_l135) + 8));
                                void * t741 = gm_l0;
                                gm_b16_8 t742 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t741, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l136)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tf1bjg81u0glv t743;
                                GM_ST(uint64_t, ((uint8_t *)&t743 + 0), t740);
                                GM_ST(gm_b16_8, ((uint8_t *)&t743 + 8), t742);
                                gm_b16_8 t744 = gm_f_format_tpmhii2((void *)NULL, cx, NULL, &t743);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t745 = GM_LD(gm_b16_8, ((uint8_t *)&t744));
                                gm_l162 = t745;
                            }
                            goto gm_lb66;
                        }
gm_lb69:;
                        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 198, 24);
                    }
gm_lb66:;
                    gm_b16_8 t746 = gm_l162;
                    gm_l148 = t746;
                    goto gm_lb1;
                }
gm_lb65:;
                {
                    uint8_t t747 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t748 = (uint8_t)(t747 == ((uint8_t)39ULL));
                    if (!t748) {
                        goto gm_lb70;
                    }
                    gm_t7pnmbsgd9mnq t749 = GM_LD(gm_t7pnmbsgd9mnq, (((uint8_t *)t80) + 16));
                    gm_l137 = t749;
                    {
                        memmove(((uint8_t *)&F.l138), ((((uint8_t *)t80) + 16) + 16), 64);
                    }
                    {
                        {
                            uint8_t t750 = (uint8_t)((((uint8_t *)&F.l138))[48] != 0);
                            if (!t750) {
                                goto gm_lb72;
                            }
                            {
                                memmove(((uint8_t *)&F.l139), ((uint8_t *)&F.l138), 48);
                            }
                            {
                                void * t751 = gm_l0;
                                gm_b16_8 t752 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t751, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l139)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t753;
                                GM_ST(gm_b16_8, ((uint8_t *)&t753 + 0), t752);
                                gm_b16_8 t754 = gm_f_format_hlmlmgc((void *)NULL, cx, NULL, t753);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t755 = GM_LD(gm_b16_8, ((uint8_t *)&t754));
                                gm_l140 = t755;
                            }
                            goto gm_lb71;
                        }
gm_lb72:;
                        gm_b16_8 t756;
                        GM_ST(void *, (uint8_t *)&t756, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t756 + 8, (uintptr_t)(0));
                        gm_l140 = t756;
                    }
gm_lb71:;
                    {
                        {
                            uint8_t t757 = GM_LD(uint8_t, (((uint8_t *)&gm_l137) + 0));
                            uint8_t t758 = (uint8_t)(t757 == ((uint8_t)0ULL));
                            if (!t758) {
                                goto gm_lb74;
                            }
                            gm_te9hrk0u35rev t759 = GM_LD(gm_te9hrk0u35rev, (((uint8_t *)&gm_l137) + 4));
                            gm_l141 = t759;
                            gm_te9hrk0u35rev t760 = gm_l141;
                            gm_b16_8 t761 = gm_f_target_text_jvnuvio((void *)NULL, cx, NULL, t760);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t762;
                            GM_ST(gm_b16_8, ((uint8_t *)&t762 + 0), t761);
                            gm_b16_8 t763 = gm_f_format_galn15q((void *)NULL, cx, NULL, t762);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t764 = GM_LD(gm_b16_8, ((uint8_t *)&t763));
                            gm_l144 = t764;
                            goto gm_lb73;
                        }
gm_lb74:;
                        {
                            uint8_t t765 = GM_LD(uint8_t, (((uint8_t *)&gm_l137) + 0));
                            uint8_t t766 = (uint8_t)(t765 == ((uint8_t)1ULL));
                            if (!t766) {
                                goto gm_lb75;
                            }
                            gm_te9hrk0u35rev t767 = GM_LD(gm_te9hrk0u35rev, (((uint8_t *)&gm_l137) + 4));
                            gm_l142 = t767;
                            gm_te9hrk0u35rev t768 = gm_l142;
                            gm_b16_8 t769 = gm_f_target_text_jvnuvio((void *)NULL, cx, NULL, t768);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t770;
                            GM_ST(gm_b16_8, ((uint8_t *)&t770 + 0), t769);
                            gm_b16_8 t771 = gm_f_format_pcmnhpk((void *)NULL, cx, NULL, t770);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t772 = GM_LD(gm_b16_8, ((uint8_t *)&t771));
                            gm_l144 = t772;
                            goto gm_lb73;
                        }
gm_lb75:;
                        {
                            uint8_t t773 = GM_LD(uint8_t, (((uint8_t *)&gm_l137) + 0));
                            uint8_t t774 = (uint8_t)(t773 == ((uint8_t)2ULL));
                            if (!t774) {
                                goto gm_lb76;
                            }
                            uint32_t t775 = GM_LD(uint32_t, (((uint8_t *)&gm_l137) + 4));
                            gm_l143 = t775;
                            uint32_t t776 = gm_l143;
                            gm_t88rcucg1b7uk t777;
                            GM_ST(uint32_t, ((uint8_t *)&t777 + 0), t776);
                            gm_b16_8 t778 = gm_f_format_k1rcmf9((void *)NULL, cx, NULL, t777);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t779 = GM_LD(gm_b16_8, ((uint8_t *)&t778));
                            gm_l144 = t779;
                            goto gm_lb73;
                        }
gm_lb76:;
                        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 205, 25);
                    }
gm_lb73:;
                    {
                        gm_b16_8 t780 = gm_l144;
                        gm_b16_8 t781 = gm_l140;
                        gm_t6j6smj7qoctu t782;
                        GM_ST(gm_b16_8, ((uint8_t *)&t782 + 0), t780);
                        GM_ST(gm_b16_8, ((uint8_t *)&t782 + 16), t781);
                        gm_b16_8 t783 = gm_f_format_5au36p4((void *)NULL, cx, NULL, &t782);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t784 = GM_LD(gm_b16_8, ((uint8_t *)&t783));
                        gm_l148 = t784;
                    }
                    goto gm_lb1;
                }
gm_lb70:;
            }
            {
                {
                    uint8_t t785 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t786 = (uint8_t)(t785 == ((uint8_t)40ULL));
                    if (!t786) {
                        goto gm_lb77;
                    }
                    {
                        memmove(((uint8_t *)&F.l145), (((uint8_t *)t80) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l146), ((((uint8_t *)t80) + 16) + 48), 48);
                    }
                    {
                        void * t787 = gm_l0;
                        gm_b16_8 t788 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t787, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l145)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t789 = gm_l0;
                        gm_b16_8 t790 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t789, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l146)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t791;
                        GM_ST(gm_b16_8, ((uint8_t *)&t791 + 0), t788);
                        GM_ST(gm_b16_8, ((uint8_t *)&t791 + 16), t790);
                        gm_b16_8 t792 = gm_f_format_tdch9ms((void *)NULL, cx, NULL, &t791);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t793 = GM_LD(gm_b16_8, ((uint8_t *)&t792));
                        gm_l148 = t793;
                    }
                    goto gm_lb1;
                }
gm_lb77:;
                {
                    uint8_t t794 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t795 = (uint8_t)(t794 == ((uint8_t)41ULL));
                    if (!t795) {
                        goto gm_lb78;
                    }
                    {
                        memmove(((uint8_t *)&F.l147), (((uint8_t *)t80) + 16), 48);
                    }
                    {
                        void * t796 = gm_l0;
                        gm_b16_8 t797 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t796, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l147)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t798;
                        GM_ST(gm_b16_8, ((uint8_t *)&t798 + 0), t797);
                        gm_b16_8 t799 = gm_f_format_kq06pfl((void *)NULL, cx, NULL, t798);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t800 = GM_LD(gm_b16_8, ((uint8_t *)&t799));
                        gm_l148 = t800;
                    }
                    goto gm_lb1;
                }
gm_lb78:;
                gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 104, 20);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t801 = gm_l148;
        gm_l148 = t801;
        void * t802 = gm_l0;
        uint64_t t803 = gm_l1;
        gm_b16_8 t804 = gm_l148;
        gm_b0_1 t805 = gm_f_line_8gurres((void *)NULL, cx, NULL, t802, t803, t804);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_show_inst_j4dg8sn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_show_inst_j4dg8sn F;
    void * gm_l0; /* d */
    uint64_t gm_l1; /* depth */
    void * gm_l2; /* i */
    uint32_t gm_l3; /* t */
    uint32_t gm_l5; /* t */
    uint32_t gm_l7; /* t */
    uint32_t gm_l9; /* t */
    gm_ts6oqppjh0ba3 gm_l10; /* op */
    uint32_t gm_l13; /* t */
    gm_t9qkh0rsooc8d gm_l14; /* op */
    uint32_t gm_l16; /* t */
    uint8_t gm_l17; /* negated */
    uint32_t gm_l20; /* t */
    gm_tmn7n0n9raou5 gm_l21; /* kind */
    gm_t9805qtonbsag gm_l23; /* t */
    gm_t15hmfia7l7vj gm_l24; /* op */
    gm_b16_8 gm_l25; /* args */
    gm_t9805qtonbsag gm_l26; /* t */
    gm_b16_8 gm_l28; /* args */
    uint32_t gm_l29; /* t */
    gm_b16_8 gm_l30; /* items */
    uint32_t gm_l31; /* t */
    uint32_t gm_l32; /* v */
    gm_b16_8 gm_l35; /* p */
    uint32_t gm_l36; /* t */
    gm_t9qkh0rsooc8d gm_l37; /* kind */
    gm_b16_8 gm_l40; /* p */
    uint32_t gm_l41; /* t */
    uint32_t gm_l42; /* f */
    uint8_t gm_l43; /* second */
    uint32_t gm_l44; /* t */
    uint32_t gm_l45; /* f */
    uint32_t gm_l46; /* t */
    uint32_t gm_l47; /* h */
    uint32_t gm_l48; /* t */
    uint8_t gm_l50; /* result */
    uint32_t gm_l51; /* t */
    uint32_t gm_l53; /* v */
    uint8_t gm_l62; /* inclusive */
    gm_b16_8 gm_l64; /* n */
    uint8_t gm_l67; /* result */
    uint32_t gm_l68; /* t */
    gm_b16_8 gm_l69; /* bytes */
    uint8_t gm_l70; /* c */
    uint32_t gm_l71; /* t */
    uint32_t gm_l73; /* t */
    uint8_t gm_l77; /* inclusive */
    uint64_t gm_l78; /* size */
    gm_b16_8 gm_l80; /* pieces */
    gm_b16_8 gm_l81; /* args */
    gm_tiilmfd16v3fc gm_l83; /* eff */
    uint32_t gm_l84; /* op */
    gm_b16_8 gm_l86; /* to */
    gm_b16_8 gm_l88; /* how */
    uint32_t gm_l89; /* l */
    gm_b16_8 gm_l90; /* body */
    uint32_t gm_l91; /* l */
    gm_b16_8 gm_l92; /* body */
    gm_b16_8 gm_l94; /* then */
    gm_b16_8 gm_l95; /* else_ */
    uint32_t gm_l96; /* l */
    uint8_t gm_l98; /* negated */
    uint32_t gm_l99; /* l */
    uint8_t gm_l102; /* is_err */
    gm_b16_8 gm_l103; /* body */
    uint32_t gm_l105; /* l */
    gm_t9805qtonbsag gm_l106; /* t */
    void * gm_l107; /* e */
    uint32_t gm_l108; /* t */
    void * gm_l109; /* tt */
    uint32_t gm_l110; /* t */
    uint8_t gm_l111; /* negated */
    uint32_t gm_l114; /* t */
    uint32_t gm_l116; /* index */
    uint32_t gm_l117; /* t */
    uint32_t gm_l119; /* index */
    gm_b16_8 gm_l123; /* body */
    uint32_t gm_l124; /* l */
    uint32_t gm_l125; /* tl */
    gm_b16_8 gm_l126; /* install */
    gm_b16_8 gm_l128; /* body */
    gm_b16_8 gm_l130; /* fiber */
    uint32_t gm_l132; /* id */
    uint32_t gm_l133; /* id */
    gm_b16_8 gm_l135; /* decls */
    gm_t7pnmbsgd9mnq gm_l137; /* kind */
    gm_b16_8 gm_l140; /* p */
    gm_te9hrk0u35rev gm_l141; /* t */
    gm_te9hrk0u35rev gm_l142; /* t */
    uint32_t gm_l143; /* levels */
    gm_b16_8 gm_l144; /* k */
    gm_b16_8 gm_l148; /* text */
    GM_STACK_CHECK(&F, 8441u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l149;
    gm_b16_8 gm_l150;
    gm_b16_8 gm_l151;
    gm_b16_8 gm_l152;
    gm_b16_8 gm_l153;
    gm_b16_8 gm_l154;
    gm_b16_8 gm_l155;
    gm_b16_8 gm_l156;
    gm_b16_8 gm_l157;
    gm_b16_8 gm_l158;
    gm_b16_8 gm_l159;
    gm_b16_8 gm_l160;
    gm_b16_8 gm_l161;
    gm_b16_8 gm_l162;
    {
        void * t80 = gm_l2;
        {
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)0ULL));
                    if (!t82) {
                        goto gm_lb2;
                    }
                    uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l3 = t83;
                    {
                        memmove(((uint8_t *)&F.l4), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        uint32_t t84 = gm_l3;
                        void * t85 = gm_l0;
                        gm_b16_8 t86 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t85, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l4)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t87;
                        GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t87 + 0), t84);
                        GM_ST(gm_b16_8, ((uint8_t *)&t87 + 8), t86);
                        gm_b16_8 t88 = gm_f_format_99io0r6_sso7d0d((void *)NULL, cx, NULL, &t87);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                        gm_l148 = t89;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t91 = (uint8_t)(t90 == ((uint8_t)1ULL));
                    if (!t91) {
                        goto gm_lb3;
                    }
                    uint32_t t92 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l5 = t92;
                    {
                        memmove(((uint8_t *)&F.l6), ((((uint8_t *)t80) + 16) + 8), 56);
                    }
                    {
                        uint32_t t93 = gm_l5;
                        void * t94 = gm_l0;
                        gm_b16_8 t95 = gm_f_show_place_ht45c98_sso7d0d((void *)NULL, cx, NULL, t94, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l6)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t96;
                        GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t96 + 0), t93);
                        GM_ST(gm_b16_8, ((uint8_t *)&t96 + 8), t95);
                        gm_b16_8 t97 = gm_f_format_4et3gfp_sso7d0d((void *)NULL, cx, NULL, &t96);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&t97));
                        gm_l148 = t98;
                    }
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t100 = (uint8_t)(t99 == ((uint8_t)2ULL));
                    if (!t100) {
                        goto gm_lb4;
                    }
                    uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l7 = t101;
                    {
                        memmove(((uint8_t *)&F.l8), ((((uint8_t *)t80) + 16) + 8), 56);
                    }
                    {
                        uint32_t t102 = gm_l7;
                        void * t103 = gm_l0;
                        gm_b16_8 t104 = gm_f_show_place_ht45c98_sso7d0d((void *)NULL, cx, NULL, t103, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l8)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t105;
                        GM_ST(uint32_t, (uint8_t *)&t105 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t105 + 0), t102);
                        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 8), t104);
                        gm_b16_8 t106 = gm_f_format_0vh5g5l_sso7d0d((void *)NULL, cx, NULL, &t105);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                        gm_l148 = t107;
                    }
                    goto gm_lb1;
                }
gm_lb4:;
                {
                    uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t109 = (uint8_t)(t108 == ((uint8_t)3ULL));
                    if (!t109) {
                        goto gm_lb5;
                    }
                    uint32_t t110 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l9 = t110;
                    gm_ts6oqppjh0ba3 t111 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t80) + 16) + 4));
                    gm_l10 = t111;
                    {
                        memmove(((uint8_t *)&F.l11), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l12), ((((uint8_t *)t80) + 16) + 64), 48);
                    }
                    {
                        uint32_t t112 = gm_l9;
                        gm_ts6oqppjh0ba3 t113 = gm_l10;
                        gm_b16_8 t114 = gm_f_variant_text_vmthu3k_sso7d0d((void *)NULL, cx, NULL, t113);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t115 = gm_l0;
                        gm_b16_8 t116 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t115, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l11)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t117 = gm_l0;
                        gm_b16_8 t118 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t117, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l12)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl4mjim8icrii t119;
                        GM_ST(uint32_t, (uint8_t *)&t119 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t119 + 0), t112);
                        GM_ST(gm_b16_8, ((uint8_t *)&t119 + 8), t114);
                        GM_ST(gm_b16_8, ((uint8_t *)&t119 + 24), t116);
                        GM_ST(gm_b16_8, ((uint8_t *)&t119 + 40), t118);
                        gm_b16_8 t120 = gm_f_format_nh1dr9b_sso7d0d((void *)NULL, cx, NULL, &t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&t120));
                        gm_l148 = t121;
                    }
                    goto gm_lb1;
                }
gm_lb5:;
            }
            {
                {
                    uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t123 = (uint8_t)(t122 == ((uint8_t)4ULL));
                    if (!t123) {
                        goto gm_lb6;
                    }
                    uint32_t t124 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l13 = t124;
                    gm_t9qkh0rsooc8d t125 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t80) + 16) + 4));
                    gm_l14 = t125;
                    {
                        memmove(((uint8_t *)&F.l15), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        uint32_t t126 = gm_l13;
                        gm_t9qkh0rsooc8d t127 = gm_l14;
                        gm_b16_8 t128 = gm_f_variant_text_uuinboc_sso7d0d((void *)NULL, cx, NULL, t127);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t129 = gm_l0;
                        gm_b16_8 t130 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t129, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l15)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_thognv9odov03 t131;
                        GM_ST(uint32_t, (uint8_t *)&t131 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t131 + 0), t126);
                        GM_ST(gm_b16_8, ((uint8_t *)&t131 + 8), t128);
                        GM_ST(gm_b16_8, ((uint8_t *)&t131 + 24), t130);
                        gm_b16_8 t132 = gm_f_format_tg0ovl2_sso7d0d((void *)NULL, cx, NULL, &t131);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&t132));
                        gm_l148 = t133;
                    }
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t135 = (uint8_t)(t134 == ((uint8_t)5ULL));
                    if (!t135) {
                        goto gm_lb7;
                    }
                    uint32_t t136 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l16 = t136;
                    uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)t80) + 16) + 4));
                    gm_l17 = t137;
                    {
                        memmove(((uint8_t *)&F.l18), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l19), ((((uint8_t *)t80) + 16) + 64), 48);
                    }
                    {
                        uint32_t t138 = gm_l16;
                        uint8_t t139 = gm_l17;
                        if (t139) {
                            gm_b16_8 t140;
                            GM_ST(void *, (uint8_t *)&t140, (void *)(gm_s3s50a53ci7rk));
                            GM_ST(uintptr_t, (uint8_t *)&t140 + 8, (uintptr_t)(6));
                            gm_l149 = t140;
                        } else {
                            gm_b16_8 t141;
                            GM_ST(void *, (uint8_t *)&t141, (void *)(gm_sgpdmvc9s0d2p));
                            GM_ST(uintptr_t, (uint8_t *)&t141 + 8, (uintptr_t)(2));
                            gm_l149 = t141;
                        }
                        gm_b16_8 t142 = gm_l149;
                        void * t143 = gm_l0;
                        gm_b16_8 t144 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t143, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l18)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t145 = gm_l0;
                        gm_b16_8 t146 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t145, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l19)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl4mjim8icrii t147;
                        GM_ST(uint32_t, (uint8_t *)&t147 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t147 + 0), t138);
                        GM_ST(gm_b16_8, ((uint8_t *)&t147 + 8), t142);
                        GM_ST(gm_b16_8, ((uint8_t *)&t147 + 24), t144);
                        GM_ST(gm_b16_8, ((uint8_t *)&t147 + 40), t146);
                        gm_b16_8 t148 = gm_f_format_nh1dr9b_sso7d0d((void *)NULL, cx, NULL, &t147);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&t148));
                        gm_l148 = t149;
                    }
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t151 = (uint8_t)(t150 == ((uint8_t)6ULL));
                    if (!t151) {
                        goto gm_lb8;
                    }
                    uint32_t t152 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l20 = t152;
                    gm_tmn7n0n9raou5 t153 = GM_LD(gm_tmn7n0n9raou5, ((((uint8_t *)t80) + 16) + 4));
                    gm_l21 = t153;
                    {
                        memmove(((uint8_t *)&F.l22), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        uint32_t t154 = gm_l20;
                        gm_tmn7n0n9raou5 t155 = gm_l21;
                        gm_b16_8 t156 = gm_f_variant_text_78vf5sn_sso7d0d((void *)NULL, cx, NULL, t155);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t157 = gm_l0;
                        gm_b16_8 t158 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t157, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l22)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_thognv9odov03 t159;
                        GM_ST(uint32_t, (uint8_t *)&t159 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t159 + 0), t154);
                        GM_ST(gm_b16_8, ((uint8_t *)&t159 + 8), t156);
                        GM_ST(gm_b16_8, ((uint8_t *)&t159 + 24), t158);
                        gm_b16_8 t160 = gm_f_format_abb68p1_sso7d0d((void *)NULL, cx, NULL, &t159);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&t160));
                        gm_l148 = t161;
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t163 = (uint8_t)(t162 == ((uint8_t)7ULL));
                    if (!t163) {
                        goto gm_lb9;
                    }
                    gm_t9805qtonbsag t164 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t80) + 16));
                    gm_l23 = t164;
                    gm_t15hmfia7l7vj t165 = GM_LD(gm_t15hmfia7l7vj, ((((uint8_t *)t80) + 16) + 8));
                    gm_l24 = t165;
                    gm_b16_8 t166 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 24));
                    gm_l25 = t166;
                    gm_t9805qtonbsag t167 = gm_l23;
                    gm_b16_8 t168 = gm_f_show_dst_vs28tpj_sso7d0d((void *)NULL, cx, NULL, t167);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t15hmfia7l7vj t169 = gm_l24;
                    gm_b16_8 t170 = gm_f_variant_text_194dr85_sso7d0d((void *)NULL, cx, NULL, t169);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t171 = gm_l0;
                    gm_b16_8 t172 = gm_l25;
                    gm_b16_8 t173 = GM_LD(gm_b16_8, ((uint8_t *)&t172));
                    gm_b16_8 t174 = gm_f_show_values_be05laq_sso7d0d((void *)NULL, cx, NULL, t171, t173);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tfeab279c16rr t175;
                    GM_ST(gm_b16_8, ((uint8_t *)&t175 + 0), t168);
                    GM_ST(gm_b16_8, ((uint8_t *)&t175 + 16), t170);
                    GM_ST(gm_b16_8, ((uint8_t *)&t175 + 32), t174);
                    gm_b16_8 t176 = gm_f_format_p0ke1h1_sso7d0d((void *)NULL, cx, NULL, &t175);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
                    gm_l148 = t177;
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t179 = (uint8_t)(t178 == ((uint8_t)8ULL));
                    if (!t179) {
                        goto gm_lb10;
                    }
                    gm_t9805qtonbsag t180 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t80) + 16));
                    gm_l26 = t180;
                    {
                        memmove(((uint8_t *)&F.l27), ((((uint8_t *)t80) + 16) + 16), 64);
                    }
                    gm_b16_8 t181 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 80));
                    gm_l28 = t181;
                    {
                        gm_t9805qtonbsag t182 = gm_l26;
                        gm_b16_8 t183 = gm_f_show_dst_vs28tpj_sso7d0d((void *)NULL, cx, NULL, t182);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t184 = gm_l0;
                        gm_b16_8 t185 = gm_f_show_callee_ffhojsa_sso7d0d((void *)NULL, cx, NULL, t184, &(*(gm_tllthq21h2f0k *)((uint8_t *)&F.l27)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t186 = gm_l0;
                        gm_b16_8 t187 = gm_l28;
                        gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&t187));
                        gm_b16_8 t189 = gm_f_show_values_be05laq_sso7d0d((void *)NULL, cx, NULL, t186, t188);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tfeab279c16rr t190;
                        GM_ST(gm_b16_8, ((uint8_t *)&t190 + 0), t183);
                        GM_ST(gm_b16_8, ((uint8_t *)&t190 + 16), t185);
                        GM_ST(gm_b16_8, ((uint8_t *)&t190 + 32), t189);
                        gm_b16_8 t191 = gm_f_format_c1s3684_sso7d0d((void *)NULL, cx, NULL, &t190);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&t191));
                        gm_l148 = t192;
                    }
                    goto gm_lb1;
                }
gm_lb10:;
                {
                    uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t194 = (uint8_t)(t193 == ((uint8_t)9ULL));
                    if (!t194) {
                        goto gm_lb11;
                    }
                    uint32_t t195 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l29 = t195;
                    gm_b16_8 t196 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 8));
                    gm_l30 = t196;
                    uint32_t t197 = gm_l29;
                    void * t198 = gm_l0;
                    gm_b16_8 t199 = gm_l30;
                    gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&t199));
                    gm_b16_8 t201 = gm_f_show_values_be05laq_sso7d0d((void *)NULL, cx, NULL, t198, t200);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tiilmfd16v3fc t202;
                    GM_ST(uint32_t, (uint8_t *)&t202 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t202 + 0), t197);
                    GM_ST(gm_b16_8, ((uint8_t *)&t202 + 8), t201);
                    gm_b16_8 t203 = gm_f_format_f08d6jk_sso7d0d((void *)NULL, cx, NULL, &t202);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&t203));
                    gm_l148 = t204;
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t205 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t206 = (uint8_t)(t205 == ((uint8_t)14ULL));
                    if (!t206) {
                        goto gm_lb12;
                    }
                    uint32_t t207 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l31 = t207;
                    uint32_t t208 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 4));
                    gm_l32 = t208;
                    {
                        memmove(((uint8_t *)&F.l33), ((((uint8_t *)t80) + 16) + 16), 64);
                    }
                    {
                        {
                            uint8_t t209 = (uint8_t)((((uint8_t *)&F.l33))[48] != 0);
                            if (!t209) {
                                goto gm_lb14;
                            }
                            {
                                memmove(((uint8_t *)&F.l34), ((uint8_t *)&F.l33), 48);
                            }
                            {
                                void * t210 = gm_l0;
                                gm_b16_8 t211 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t210, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l34)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t212;
                                GM_ST(gm_b16_8, ((uint8_t *)&t212 + 0), t211);
                                gm_b16_8 t213 = gm_f_format_hlmlmgc_sso7d0d((void *)NULL, cx, NULL, t212);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t214 = GM_LD(gm_b16_8, ((uint8_t *)&t213));
                                gm_l35 = t214;
                            }
                            goto gm_lb13;
                        }
gm_lb14:;
                        gm_b16_8 t215;
                        GM_ST(void *, (uint8_t *)&t215, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t215 + 8, (uintptr_t)(0));
                        gm_l35 = t215;
                    }
gm_lb13:;
                    {
                        uint32_t t216 = gm_l31;
                        uint32_t t217 = gm_l32;
                        gm_b16_8 t218 = gm_l35;
                        gm_t2s5j3n0guq0t t219;
                        GM_ST(uint32_t, ((uint8_t *)&t219 + 0), t216);
                        GM_ST(uint32_t, ((uint8_t *)&t219 + 4), t217);
                        GM_ST(gm_b16_8, ((uint8_t *)&t219 + 8), t218);
                        gm_b16_8 t220 = gm_f_format_gg47eje_sso7d0d((void *)NULL, cx, NULL, &t219);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t221 = GM_LD(gm_b16_8, ((uint8_t *)&t220));
                        gm_l148 = t221;
                    }
                    goto gm_lb1;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t223 = (uint8_t)(t222 == ((uint8_t)15ULL));
                    if (!t223) {
                        goto gm_lb15;
                    }
                    uint32_t t224 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l36 = t224;
                    gm_t9qkh0rsooc8d t225 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t80) + 16) + 4));
                    gm_l37 = t225;
                    {
                        memmove(((uint8_t *)&F.l38), ((((uint8_t *)t80) + 16) + 16), 64);
                    }
                    {
                        {
                            uint8_t t226 = (uint8_t)((((uint8_t *)&F.l38))[48] != 0);
                            if (!t226) {
                                goto gm_lb17;
                            }
                            {
                                memmove(((uint8_t *)&F.l39), ((uint8_t *)&F.l38), 48);
                            }
                            {
                                void * t227 = gm_l0;
                                gm_b16_8 t228 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t227, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l39)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t229;
                                GM_ST(gm_b16_8, ((uint8_t *)&t229 + 0), t228);
                                gm_b16_8 t230 = gm_f_format_hlmlmgc_sso7d0d((void *)NULL, cx, NULL, t229);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&t230));
                                gm_l40 = t231;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_b16_8 t232;
                        GM_ST(void *, (uint8_t *)&t232, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t232 + 8, (uintptr_t)(0));
                        gm_l40 = t232;
                    }
gm_lb16:;
                    {
                        uint32_t t233 = gm_l36;
                        gm_t9qkh0rsooc8d t234 = gm_l37;
                        gm_b16_8 t235 = gm_f_variant_text_3ihbtap_sso7d0d((void *)NULL, cx, NULL, t234);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t236 = gm_l40;
                        gm_thognv9odov03 t237;
                        GM_ST(uint32_t, (uint8_t *)&t237 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t237 + 0), t233);
                        GM_ST(gm_b16_8, ((uint8_t *)&t237 + 8), t235);
                        GM_ST(gm_b16_8, ((uint8_t *)&t237 + 24), t236);
                        gm_b16_8 t238 = gm_f_format_jfcdorv_sso7d0d((void *)NULL, cx, NULL, &t237);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t239 = GM_LD(gm_b16_8, ((uint8_t *)&t238));
                        gm_l148 = t239;
                    }
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t240 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t241 = (uint8_t)(t240 == ((uint8_t)16ULL));
                    if (!t241) {
                        goto gm_lb18;
                    }
                    uint32_t t242 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l41 = t242;
                    uint32_t t243 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 4));
                    gm_l42 = t243;
                    uint8_t t244 = GM_LD(uint8_t, ((((uint8_t *)t80) + 16) + 8));
                    gm_l43 = t244;
                    uint32_t t245 = gm_l41;
                    void * t246 = gm_l0;
                    void * t247 = GM_LD(void *, ((uint8_t *)t246));
                    void * t248 = GM_LD(void *, (((uint8_t *)t247) + 456));
                    uint64_t t249 = GM_LD(uint64_t, ((((uint8_t *)t247) + 456) + 8));
                    uint32_t t250 = gm_l42;
                    if ((uintptr_t)t250 >= (uintptr_t)(t249)) gm_trap_index((uintptr_t)t250, t249, gm_src8gllqrkopso0, 123, 68);
                    gm_b16_8 t251 = GM_LD(gm_b16_8, (((uint8_t *)t248) + (uintptr_t)t250 * 200));
                    uint8_t t252 = gm_l43;
                    if (t252) {
                        gm_b16_8 t253;
                        GM_ST(void *, (uint8_t *)&t253, (void *)(gm_sp4k79fckmgju));
                        GM_ST(uintptr_t, (uint8_t *)&t253 + 8, (uintptr_t)(7));
                        gm_l150 = t253;
                    } else {
                        gm_b16_8 t254;
                        GM_ST(void *, (uint8_t *)&t254, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t254 + 8, (uintptr_t)(0));
                        gm_l150 = t254;
                    }
                    gm_b16_8 t255 = gm_l150;
                    gm_thognv9odov03 t256;
                    GM_ST(uint32_t, (uint8_t *)&t256 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t256 + 0), t245);
                    GM_ST(gm_b16_8, ((uint8_t *)&t256 + 8), t251);
                    GM_ST(gm_b16_8, ((uint8_t *)&t256 + 24), t255);
                    gm_b16_8 t257 = gm_f_format_ok8ir0s_sso7d0d((void *)NULL, cx, NULL, &t256);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t258 = GM_LD(gm_b16_8, ((uint8_t *)&t257));
                    gm_l148 = t258;
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t259 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t260 = (uint8_t)(t259 == ((uint8_t)17ULL));
                    if (!t260) {
                        goto gm_lb19;
                    }
                    uint32_t t261 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l44 = t261;
                    uint32_t t262 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 4));
                    gm_l45 = t262;
                    uint32_t t263 = gm_l44;
                    void * t264 = gm_l0;
                    void * t265 = GM_LD(void *, ((uint8_t *)t264));
                    void * t266 = GM_LD(void *, (((uint8_t *)t265) + 456));
                    uint64_t t267 = GM_LD(uint64_t, ((((uint8_t *)t265) + 456) + 8));
                    uint32_t t268 = gm_l45;
                    if ((uintptr_t)t268 >= (uintptr_t)(t267)) gm_trap_index((uintptr_t)t268, t267, gm_src8gllqrkopso0, 124, 61);
                    gm_b16_8 t269 = GM_LD(gm_b16_8, (((uint8_t *)t266) + (uintptr_t)t268 * 200));
                    gm_tiilmfd16v3fc t270;
                    GM_ST(uint32_t, (uint8_t *)&t270 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t270 + 0), t263);
                    GM_ST(gm_b16_8, ((uint8_t *)&t270 + 8), t269);
                    gm_b16_8 t271 = gm_f_format_bgiqljr_sso7d0d((void *)NULL, cx, NULL, &t270);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&t271));
                    gm_l148 = t272;
                    goto gm_lb1;
                }
gm_lb19:;
            }
            {
                {
                    uint8_t t273 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t274 = (uint8_t)(t273 == ((uint8_t)18ULL));
                    if (!t274) {
                        goto gm_lb20;
                    }
                    uint32_t t275 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l46 = t275;
                    uint32_t t276 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 4));
                    gm_l47 = t276;
                    uint32_t t277 = gm_l46;
                    uint32_t t278 = gm_l47;
                    gm_tcc1rq4n1avb2 t279;
                    GM_ST(uint32_t, ((uint8_t *)&t279 + 0), t277);
                    GM_ST(uint32_t, ((uint8_t *)&t279 + 4), t278);
                    gm_b16_8 t280 = gm_f_format_vc1g1tv_sso7d0d((void *)NULL, cx, NULL, t279);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&t280));
                    gm_l148 = t281;
                    goto gm_lb1;
                }
gm_lb20:;
                {
                    uint8_t t282 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t283 = (uint8_t)(t282 == ((uint8_t)23ULL));
                    if (!t283) {
                        goto gm_lb21;
                    }
                    uint32_t t284 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l48 = t284;
                    {
                        memmove(((uint8_t *)&F.l49), ((((uint8_t *)t80) + 16) + 8), 56);
                    }
                    uint8_t t285 = GM_LD(uint8_t, ((((uint8_t *)t80) + 16) + 64));
                    gm_l50 = t285;
                    {
                        uint32_t t286 = gm_l48;
                        uint8_t t287 = gm_l50;
                        if (t287) {
                            gm_b16_8 t288;
                            GM_ST(void *, (uint8_t *)&t288, (void *)(gm_s2musup6a9mqi));
                            GM_ST(uintptr_t, (uint8_t *)&t288 + 8, (uintptr_t)(5));
                            gm_l151 = t288;
                        } else {
                            gm_b16_8 t289;
                            GM_ST(void *, (uint8_t *)&t289, (void *)(gm_sijd6ejnpm02u));
                            GM_ST(uintptr_t, (uint8_t *)&t289 + 8, (uintptr_t)(7));
                            gm_l151 = t289;
                        }
                        gm_b16_8 t290 = gm_l151;
                        void * t291 = gm_l0;
                        gm_b16_8 t292 = gm_f_show_place_ht45c98_sso7d0d((void *)NULL, cx, NULL, t291, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l49)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_thognv9odov03 t293;
                        GM_ST(uint32_t, (uint8_t *)&t293 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t293 + 0), t286);
                        GM_ST(gm_b16_8, ((uint8_t *)&t293 + 8), t290);
                        GM_ST(gm_b16_8, ((uint8_t *)&t293 + 24), t292);
                        gm_b16_8 t294 = gm_f_format_tg0ovl2_sso7d0d((void *)NULL, cx, NULL, &t293);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t295 = GM_LD(gm_b16_8, ((uint8_t *)&t294));
                        gm_l148 = t295;
                    }
                    goto gm_lb1;
                }
gm_lb21:;
                {
                    uint8_t t296 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t297 = (uint8_t)(t296 == ((uint8_t)24ULL));
                    if (!t297) {
                        goto gm_lb22;
                    }
                    uint32_t t298 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l51 = t298;
                    {
                        memmove(((uint8_t *)&F.l52), ((((uint8_t *)t80) + 16) + 8), 56);
                    }
                    uint32_t t299 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 64));
                    gm_l53 = t299;
                    {
                        uint32_t t300 = gm_l51;
                        void * t301 = gm_l0;
                        gm_b16_8 t302 = gm_f_show_place_ht45c98_sso7d0d((void *)NULL, cx, NULL, t301, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l52)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t303 = gm_l53;
                        gm_t5g5vgung6h6s t304;
                        GM_ST(uint32_t, (uint8_t *)&t304 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t304 + 28, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t304 + 0), t300);
                        GM_ST(gm_b16_8, ((uint8_t *)&t304 + 8), t302);
                        GM_ST(uint32_t, ((uint8_t *)&t304 + 24), t303);
                        gm_b16_8 t305 = gm_f_format_rkfea7p_sso7d0d((void *)NULL, cx, NULL, &t304);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&t305));
                        gm_l148 = t306;
                    }
                    goto gm_lb1;
                }
gm_lb22:;
                {
                    uint8_t t307 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t308 = (uint8_t)(t307 == ((uint8_t)25ULL));
                    if (!t308) {
                        goto gm_lb23;
                    }
                    {
                        memmove(((uint8_t *)&F.l54), (((uint8_t *)t80) + 16), 56);
                    }
                    {
                        memmove(((uint8_t *)&F.l55), ((((uint8_t *)t80) + 16) + 64), 48);
                    }
                    {
                        void * t309 = gm_l0;
                        gm_b16_8 t310 = gm_f_show_place_ht45c98_sso7d0d((void *)NULL, cx, NULL, t309, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l54)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t311 = gm_l0;
                        gm_b16_8 t312 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t311, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l55)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t313;
                        GM_ST(gm_b16_8, ((uint8_t *)&t313 + 0), t310);
                        GM_ST(gm_b16_8, ((uint8_t *)&t313 + 16), t312);
                        gm_b16_8 t314 = gm_f_format_3h3k9ia_sso7d0d((void *)NULL, cx, NULL, &t313);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t315 = GM_LD(gm_b16_8, ((uint8_t *)&t314));
                        gm_l148 = t315;
                    }
                    goto gm_lb1;
                }
gm_lb23:;
            }
            {
                {
                    uint8_t t316 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t317 = (uint8_t)(t316 == ((uint8_t)26ULL));
                    if (!t317) {
                        goto gm_lb24;
                    }
                    memmove(((uint8_t *)&F.l56), (((uint8_t *)t80) + 16), 192);
                    {
                        {
                            uint8_t t318 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 0));
                            uint8_t t319 = (uint8_t)(t318 == ((uint8_t)0ULL));
                            if (!t319) {
                                goto gm_lb26;
                            }
                            {
                                memmove(((uint8_t *)&F.l57), (((uint8_t *)&F.l56) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l58), ((((uint8_t *)&F.l56) + 16) + 48), 48);
                            }
                            {
                                void * t320 = gm_l0;
                                gm_b16_8 t321 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t320, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l57)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t322 = gm_l0;
                                gm_b16_8 t323 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t322, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l58)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t324;
                                GM_ST(gm_b16_8, ((uint8_t *)&t324 + 0), t321);
                                GM_ST(gm_b16_8, ((uint8_t *)&t324 + 16), t323);
                                gm_b16_8 t325 = gm_f_format_vgm98fs_sso7d0d((void *)NULL, cx, NULL, &t324);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t326 = GM_LD(gm_b16_8, ((uint8_t *)&t325));
                                gm_l152 = t326;
                            }
                            goto gm_lb25;
                        }
gm_lb26:;
                        {
                            uint8_t t327 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 0));
                            uint8_t t328 = (uint8_t)(t327 == ((uint8_t)1ULL));
                            if (!t328) {
                                goto gm_lb27;
                            }
                            {
                                memmove(((uint8_t *)&F.l59), (((uint8_t *)&F.l56) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l60), ((((uint8_t *)&F.l56) + 16) + 48), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l61), ((((uint8_t *)&F.l56) + 16) + 96), 64);
                            }
                            uint8_t t329 = GM_LD(uint8_t, ((((uint8_t *)&F.l56) + 16) + 160));
                            gm_l62 = t329;
                            {
                                {
                                    uint8_t t330 = (uint8_t)((((uint8_t *)&F.l61))[48] != 0);
                                    if (!t330) {
                                        goto gm_lb29;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l63), ((uint8_t *)&F.l61), 48);
                                    }
                                    {
                                        void * t331 = gm_l0;
                                        gm_b16_8 t332 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t331, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l63)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tnpifv20irnph t333;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t333 + 0), t332);
                                        gm_b16_8 t334 = gm_f_format_roe99uk_sso7d0d((void *)NULL, cx, NULL, t333);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&t334));
                                        gm_l64 = t335;
                                    }
                                    goto gm_lb28;
                                }
gm_lb29:;
                                gm_b16_8 t336;
                                GM_ST(void *, (uint8_t *)&t336, (void *)(gm_sr4qbrk6tlgaa));
                                GM_ST(uintptr_t, (uint8_t *)&t336 + 8, (uintptr_t)(0));
                                gm_l64 = t336;
                            }
gm_lb28:;
                            {
                                void * t337 = gm_l0;
                                gm_b16_8 t338 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t337, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l59)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t339 = gm_l62;
                                if (t339) {
                                    gm_b16_8 t340;
                                    GM_ST(void *, (uint8_t *)&t340, (void *)(gm_sh0j2ggs1vvoa));
                                    GM_ST(uintptr_t, (uint8_t *)&t340 + 8, (uintptr_t)(1));
                                    gm_l153 = t340;
                                } else {
                                    gm_b16_8 t341;
                                    GM_ST(void *, (uint8_t *)&t341, (void *)(gm_sr4qbrk6tlgaa));
                                    GM_ST(uintptr_t, (uint8_t *)&t341 + 8, (uintptr_t)(0));
                                    gm_l153 = t341;
                                }
                                gm_b16_8 t342 = gm_l153;
                                void * t343 = gm_l0;
                                gm_b16_8 t344 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t343, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l60)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t345 = gm_l64;
                                gm_t0uuhaljsf410 t346;
                                GM_ST(gm_b16_8, ((uint8_t *)&t346 + 0), t338);
                                GM_ST(gm_b16_8, ((uint8_t *)&t346 + 16), t342);
                                GM_ST(gm_b16_8, ((uint8_t *)&t346 + 32), t344);
                                GM_ST(gm_b16_8, ((uint8_t *)&t346 + 48), t345);
                                gm_b16_8 t347 = gm_f_format_2tksaor_sso7d0d((void *)NULL, cx, NULL, &t346);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t348 = GM_LD(gm_b16_8, ((uint8_t *)&t347));
                                gm_l152 = t348;
                            }
                            goto gm_lb25;
                        }
gm_lb27:;
                        {
                            uint8_t t349 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 0));
                            uint8_t t350 = (uint8_t)(t349 == ((uint8_t)2ULL));
                            if (!t350) {
                                goto gm_lb30;
                            }
                            {
                                memmove(((uint8_t *)&F.l65), (((uint8_t *)&F.l56) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l66), ((((uint8_t *)&F.l56) + 16) + 48), 56);
                            }
                            uint8_t t351 = GM_LD(uint8_t, ((((uint8_t *)&F.l56) + 16) + 104));
                            gm_l67 = t351;
                            uint8_t t352 = gm_l67;
                            if (t352) {
                                gm_b16_8 t353;
                                GM_ST(void *, (uint8_t *)&t353, (void *)(gm_soim4k70n6bc7));
                                GM_ST(uintptr_t, (uint8_t *)&t353 + 8, (uintptr_t)(2));
                                gm_l154 = t353;
                            } else {
                                gm_b16_8 t354;
                                GM_ST(void *, (uint8_t *)&t354, (void *)(gm_s7iqodsebhqlv));
                                GM_ST(uintptr_t, (uint8_t *)&t354 + 8, (uintptr_t)(4));
                                gm_l154 = t354;
                            }
                            {
                                gm_b16_8 t355 = gm_l154;
                                void * t356 = gm_l0;
                                gm_b16_8 t357 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t356, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l65)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t358 = gm_l0;
                                gm_b16_8 t359 = gm_f_show_place_ht45c98_sso7d0d((void *)NULL, cx, NULL, t358, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l66)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tfeab279c16rr t360;
                                GM_ST(gm_b16_8, ((uint8_t *)&t360 + 0), t355);
                                GM_ST(gm_b16_8, ((uint8_t *)&t360 + 16), t357);
                                GM_ST(gm_b16_8, ((uint8_t *)&t360 + 32), t359);
                                gm_b16_8 t361 = gm_f_format_lflgtrt_sso7d0d((void *)NULL, cx, NULL, &t360);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t362 = GM_LD(gm_b16_8, ((uint8_t *)&t361));
                                gm_l152 = t362;
                            }
                            goto gm_lb25;
                        }
gm_lb30:;
                        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 129, 22);
                    }
gm_lb25:;
                    gm_b16_8 t363 = gm_l152;
                    gm_l148 = t363;
                    goto gm_lb1;
                }
gm_lb24:;
            }
            {
                {
                    uint8_t t364 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t365 = (uint8_t)(t364 == ((uint8_t)10ULL));
                    if (!t365) {
                        goto gm_lb31;
                    }
                    uint32_t t366 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l68 = t366;
                    gm_b16_8 t367 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 8));
                    gm_l69 = t367;
                    uint8_t t368 = GM_LD(uint8_t, ((((uint8_t *)t80) + 16) + 24));
                    gm_l70 = t368;
                    uint32_t t369 = gm_l68;
                    uint8_t t370 = gm_l70;
                    if (t370) {
                        gm_b16_8 t371;
                        GM_ST(void *, (uint8_t *)&t371, (void *)(gm_smgbv7stmnf3g));
                        GM_ST(uintptr_t, (uint8_t *)&t371 + 8, (uintptr_t)(4));
                        gm_l155 = t371;
                    } else {
                        gm_b16_8 t372;
                        GM_ST(void *, (uint8_t *)&t372, (void *)(gm_s6pilvbjelm5p));
                        GM_ST(uintptr_t, (uint8_t *)&t372 + 8, (uintptr_t)(3));
                        gm_l155 = t372;
                    }
                    gm_b16_8 t373 = gm_l155;
                    uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&gm_l69) + 8));
                    gm_tnib7jap7lsbh t375;
                    GM_ST(uint32_t, (uint8_t *)&t375 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t375 + 0), t369);
                    GM_ST(gm_b16_8, ((uint8_t *)&t375 + 8), t373);
                    GM_ST(uint64_t, ((uint8_t *)&t375 + 24), t374);
                    gm_b16_8 t376 = gm_f_format_v84i07q_sso7d0d((void *)NULL, cx, NULL, &t375);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t377 = GM_LD(gm_b16_8, ((uint8_t *)&t376));
                    gm_l148 = t377;
                    goto gm_lb1;
                }
gm_lb31:;
                {
                    uint8_t t378 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t379 = (uint8_t)(t378 == ((uint8_t)11ULL));
                    if (!t379) {
                        goto gm_lb32;
                    }
                    uint32_t t380 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l71 = t380;
                    {
                        memmove(((uint8_t *)&F.l72), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        uint32_t t381 = gm_l71;
                        void * t382 = gm_l0;
                        gm_b16_8 t383 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t382, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l72)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t384;
                        GM_ST(uint32_t, (uint8_t *)&t384 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t384 + 0), t381);
                        GM_ST(gm_b16_8, ((uint8_t *)&t384 + 8), t383);
                        gm_b16_8 t385 = gm_f_format_rhm3cfu_sso7d0d((void *)NULL, cx, NULL, &t384);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t386 = GM_LD(gm_b16_8, ((uint8_t *)&t385));
                        gm_l148 = t386;
                    }
                    goto gm_lb1;
                }
gm_lb32:;
                {
                    uint8_t t387 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t388 = (uint8_t)(t387 == ((uint8_t)12ULL));
                    if (!t388) {
                        goto gm_lb33;
                    }
                    uint32_t t389 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l73 = t389;
                    {
                        memmove(((uint8_t *)&F.l74), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l75), ((((uint8_t *)t80) + 16) + 64), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l76), ((((uint8_t *)t80) + 16) + 112), 48);
                    }
                    uint8_t t390 = GM_LD(uint8_t, ((((uint8_t *)t80) + 16) + 160));
                    gm_l77 = t390;
                    uint64_t t391 = GM_LD(uint64_t, ((((uint8_t *)t80) + 16) + 168));
                    gm_l78 = t391;
                    {
                        uint32_t t392 = gm_l73;
                        void * t393 = gm_l0;
                        gm_b16_8 t394 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t393, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l74)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t395 = gm_l0;
                        gm_b16_8 t396 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t395, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l75)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t397 = gm_l77;
                        if (t397) {
                            gm_b16_8 t398;
                            GM_ST(void *, (uint8_t *)&t398, (void *)(gm_sh0j2ggs1vvoa));
                            GM_ST(uintptr_t, (uint8_t *)&t398 + 8, (uintptr_t)(1));
                            gm_l156 = t398;
                        } else {
                            gm_b16_8 t399;
                            GM_ST(void *, (uint8_t *)&t399, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t399 + 8, (uintptr_t)(0));
                            gm_l156 = t399;
                        }
                        gm_b16_8 t400 = gm_l156;
                        void * t401 = gm_l0;
                        gm_b16_8 t402 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t401, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l76)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t403 = gm_l78;
                        gm_t0n038639lfeq t404;
                        GM_ST(uint32_t, (uint8_t *)&t404 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t404 + 0), t392);
                        GM_ST(gm_b16_8, ((uint8_t *)&t404 + 8), t394);
                        GM_ST(gm_b16_8, ((uint8_t *)&t404 + 24), t396);
                        GM_ST(gm_b16_8, ((uint8_t *)&t404 + 40), t400);
                        GM_ST(gm_b16_8, ((uint8_t *)&t404 + 56), t402);
                        GM_ST(uint64_t, ((uint8_t *)&t404 + 72), t403);
                        gm_b16_8 t405 = gm_f_format_9ebsfc3_sso7d0d((void *)NULL, cx, NULL, &t404);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t406 = GM_LD(gm_b16_8, ((uint8_t *)&t405));
                        gm_l148 = t406;
                    }
                    goto gm_lb1;
                }
gm_lb33:;
            }
            {
                {
                    uint8_t t407 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t408 = (uint8_t)(t407 == ((uint8_t)13ULL));
                    if (!t408) {
                        goto gm_lb34;
                    }
                    {
                        memmove(((uint8_t *)&F.l79), (((uint8_t *)t80) + 16), 64);
                    }
                    gm_b16_8 t409 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 64));
                    gm_l80 = t409;
                    gm_b16_8 t410 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 96));
                    gm_l81 = t410;
                    {
                        memmove(((uint8_t *)&F.l82), ((((uint8_t *)t80) + 16) + 112), 64);
                    }
                    {
                        {
                            uint8_t t411 = GM_LD(uint8_t, (((uint8_t *)&F.l79) + 0));
                            uint8_t t412 = (uint8_t)(t411 == ((uint8_t)0ULL));
                            if (!t412) {
                                goto gm_lb36;
                            }
                            {
                                memmove(((uint8_t *)&gm_l83), (((uint8_t *)&F.l79) + 16), 24);
                            }
                            uint32_t t413 = GM_LD(uint32_t, ((((uint8_t *)&F.l79) + 16) + 24));
                            gm_l84 = t413;
                            {
                                void * t414 = gm_l0;
                                void * t415 = GM_LD(void *, ((uint8_t *)t414));
                                void * t416 = (void *)(((uint8_t *)t415) + 8);
                                void * t417 = (void *)((uint8_t *)&gm_l83);
                                gm_b16_8 t418 = gm_f_show_ref_aqt1t7c_sso7d0d((void *)NULL, cx, NULL, t416, t417);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint32_t t419 = gm_l84;
                                gm_tommf4j9upomc t420;
                                GM_ST(uint32_t, (uint8_t *)&t420 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t420 + 0), t418);
                                GM_ST(uint32_t, ((uint8_t *)&t420 + 16), t419);
                                gm_b16_8 t421 = gm_f_format_tk8o0km_sso7d0d((void *)NULL, cx, NULL, &t420);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t422 = GM_LD(gm_b16_8, ((uint8_t *)&t421));
                                gm_l86 = t422;
                            }
                            goto gm_lb35;
                        }
gm_lb36:;
                        {
                            uint8_t t423 = GM_LD(uint8_t, (((uint8_t *)&F.l79) + 0));
                            uint8_t t424 = (uint8_t)(t423 == ((uint8_t)1ULL));
                            if (!t424) {
                                goto gm_lb37;
                            }
                            {
                                memmove(((uint8_t *)&F.l85), (((uint8_t *)&F.l79) + 16), 48);
                            }
                            {
                                void * t425 = gm_l0;
                                gm_b16_8 t426 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t425, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l85)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l86 = t426;
                            }
                            goto gm_lb35;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 141, 26);
                    }
gm_lb35:;
                    {
                        {
                            uint8_t t427 = (uint8_t)((((uint8_t *)&F.l82))[48] != 0);
                            if (!t427) {
                                goto gm_lb39;
                            }
                            {
                                memmove(((uint8_t *)&F.l87), ((uint8_t *)&F.l82), 48);
                            }
                            {
                                void * t428 = gm_l0;
                                gm_b16_8 t429 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t428, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l87)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t430;
                                GM_ST(gm_b16_8, ((uint8_t *)&t430 + 0), t429);
                                gm_b16_8 t431 = gm_f_format_nhi54ho_sso7d0d((void *)NULL, cx, NULL, t430);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t432 = GM_LD(gm_b16_8, ((uint8_t *)&t431));
                                gm_l88 = t432;
                            }
                            goto gm_lb38;
                        }
gm_lb39:;
                        uint64_t t433 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                        gm_t4ce0jd3tdro4 t434;
                        GM_ST(uint64_t, ((uint8_t *)&t434 + 0), t433);
                        gm_b16_8 t435 = gm_f_format_8f57er0_sso7d0d((void *)NULL, cx, NULL, t434);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t436 = GM_LD(gm_b16_8, ((uint8_t *)&t435));
                        gm_l88 = t436;
                    }
gm_lb38:;
                    {
                        gm_b16_8 t437 = gm_l86;
                        gm_b16_8 t438 = gm_l88;
                        void * t439 = gm_l0;
                        gm_b16_8 t440 = gm_l81;
                        gm_b16_8 t441 = GM_LD(gm_b16_8, ((uint8_t *)&t440));
                        gm_b16_8 t442 = gm_f_show_values_be05laq_sso7d0d((void *)NULL, cx, NULL, t439, t441);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tfeab279c16rr t443;
                        GM_ST(gm_b16_8, ((uint8_t *)&t443 + 0), t437);
                        GM_ST(gm_b16_8, ((uint8_t *)&t443 + 16), t438);
                        GM_ST(gm_b16_8, ((uint8_t *)&t443 + 32), t442);
                        gm_b16_8 t444 = gm_f_format_imckojo_sso7d0d((void *)NULL, cx, NULL, &t443);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t445 = GM_LD(gm_b16_8, ((uint8_t *)&t444));
                        gm_l148 = t445;
                    }
                    goto gm_lb1;
                }
gm_lb34:;
            }
            {
                {
                    uint8_t t446 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t447 = (uint8_t)(t446 == ((uint8_t)27ULL));
                    if (!t447) {
                        goto gm_lb40;
                    }
                    uint32_t t448 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l89 = t448;
                    gm_b16_8 t449 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 8));
                    gm_l90 = t449;
                    void * t450 = gm_l0;
                    uint64_t t451 = gm_l1;
                    uint32_t t452 = gm_l89;
                    gm_t88rcucg1b7uk t453;
                    GM_ST(uint32_t, ((uint8_t *)&t453 + 0), t452);
                    gm_b16_8 t454 = gm_f_format_qh5v7ts_sso7d0d((void *)NULL, cx, NULL, t453);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t455 = GM_LD(gm_b16_8, ((uint8_t *)&t454));
                    gm_b0_1 t456 = gm_f_line_8gurres_sso7d0d((void *)NULL, cx, NULL, t450, t451, t455);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t457 = gm_l0;
                    uint64_t t458 = gm_l1;
                    uint64_t r459; bool o460 = __builtin_add_overflow(t458, ((uint64_t)1ULL), &r459);
                    if (o460) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 150, 26);
                    uint64_t t461 = r459;
                    gm_b16_8 t462 = gm_l90;
                    gm_b16_8 t463 = GM_LD(gm_b16_8, ((uint8_t *)&t462));
                    gm_b0_1 t464 = gm_f_show_insts_86phh1q_sso7d0d((void *)NULL, cx, NULL, t457, t461, t463);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb40:;
                {
                    uint8_t t465 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t466 = (uint8_t)(t465 == ((uint8_t)28ULL));
                    if (!t466) {
                        goto gm_lb41;
                    }
                    uint32_t t467 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l91 = t467;
                    gm_b16_8 t468 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 8));
                    gm_l92 = t468;
                    void * t469 = gm_l0;
                    uint64_t t470 = gm_l1;
                    uint32_t t471 = gm_l91;
                    gm_t88rcucg1b7uk t472;
                    GM_ST(uint32_t, ((uint8_t *)&t472 + 0), t471);
                    gm_b16_8 t473 = gm_f_format_qpj4o1j_sso7d0d((void *)NULL, cx, NULL, t472);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t474 = GM_LD(gm_b16_8, ((uint8_t *)&t473));
                    gm_b0_1 t475 = gm_f_line_8gurres_sso7d0d((void *)NULL, cx, NULL, t469, t470, t474);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t476 = gm_l0;
                    uint64_t t477 = gm_l1;
                    uint64_t r478; bool o479 = __builtin_add_overflow(t477, ((uint64_t)1ULL), &r478);
                    if (o479) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 155, 26);
                    uint64_t t480 = r478;
                    gm_b16_8 t481 = gm_l92;
                    gm_b16_8 t482 = GM_LD(gm_b16_8, ((uint8_t *)&t481));
                    gm_b0_1 t483 = gm_f_show_insts_86phh1q_sso7d0d((void *)NULL, cx, NULL, t476, t480, t482);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb41:;
                {
                    uint8_t t484 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t485 = (uint8_t)(t484 == ((uint8_t)29ULL));
                    if (!t485) {
                        goto gm_lb42;
                    }
                    {
                        memmove(((uint8_t *)&F.l93), (((uint8_t *)t80) + 16), 48);
                    }
                    gm_b16_8 t486 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 48));
                    gm_l94 = t486;
                    gm_b16_8 t487 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 64));
                    gm_l95 = t487;
                    {
                        void * t488 = gm_l0;
                        uint64_t t489 = gm_l1;
                        void * t490 = gm_l0;
                        gm_b16_8 t491 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t490, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l93)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t492;
                        GM_ST(gm_b16_8, ((uint8_t *)&t492 + 0), t491);
                        gm_b16_8 t493 = gm_f_format_uorsmi5_sso7d0d((void *)NULL, cx, NULL, t492);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t494 = GM_LD(gm_b16_8, ((uint8_t *)&t493));
                        gm_b0_1 t495 = gm_f_line_8gurres_sso7d0d((void *)NULL, cx, NULL, t488, t489, t494);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t496 = gm_l0;
                    uint64_t t497 = gm_l1;
                    uint64_t r498; bool o499 = __builtin_add_overflow(t497, ((uint64_t)1ULL), &r498);
                    if (o499) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 160, 26);
                    uint64_t t500 = r498;
                    gm_b16_8 t501 = gm_l94;
                    gm_b16_8 t502 = GM_LD(gm_b16_8, ((uint8_t *)&t501));
                    gm_b0_1 t503 = gm_f_show_insts_86phh1q_sso7d0d((void *)NULL, cx, NULL, t496, t500, t502);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t504 = GM_LD(uint64_t, (((uint8_t *)&gm_l95) + 8));
                    uint8_t t505 = (t504 > ((uint64_t)0ULL));
                    if (t505) {
                        void * t506 = gm_l0;
                        uint64_t t507 = gm_l1;
                        gm_b16_8 t508;
                        GM_ST(void *, (uint8_t *)&t508, (void *)(gm_s9es2tos1bhfp));
                        GM_ST(uintptr_t, (uint8_t *)&t508 + 8, (uintptr_t)(4));
                        gm_b0_1 t509 = gm_f_line_8gurres_sso7d0d((void *)NULL, cx, NULL, t506, t507, t508);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t510 = gm_l0;
                        uint64_t t511 = gm_l1;
                        uint64_t r512; bool o513 = __builtin_add_overflow(t511, ((uint64_t)1ULL), &r512);
                        if (o513) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 163, 30);
                        uint64_t t514 = r512;
                        gm_b16_8 t515 = gm_l95;
                        gm_b16_8 t516 = GM_LD(gm_b16_8, ((uint8_t *)&t515));
                        gm_b0_1 t517 = gm_f_show_insts_86phh1q_sso7d0d((void *)NULL, cx, NULL, t510, t514, t516);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb42:;
            }
            {
                {
                    uint8_t t518 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t519 = (uint8_t)(t518 == ((uint8_t)30ULL));
                    if (!t519) {
                        goto gm_lb43;
                    }
                    uint32_t t520 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l96 = t520;
                    uint32_t t521 = gm_l96;
                    gm_t88rcucg1b7uk t522;
                    GM_ST(uint32_t, ((uint8_t *)&t522 + 0), t521);
                    gm_b16_8 t523 = gm_f_format_9nnk75h_sso7d0d((void *)NULL, cx, NULL, t522);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t524 = GM_LD(gm_b16_8, ((uint8_t *)&t523));
                    gm_l148 = t524;
                    goto gm_lb1;
                }
gm_lb43:;
                {
                    uint8_t t525 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t526 = (uint8_t)(t525 == ((uint8_t)31ULL));
                    if (!t526) {
                        goto gm_lb44;
                    }
                    {
                        memmove(((uint8_t *)&F.l97), (((uint8_t *)t80) + 16), 48);
                    }
                    uint8_t t527 = GM_LD(uint8_t, ((((uint8_t *)t80) + 16) + 48));
                    gm_l98 = t527;
                    uint32_t t528 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 52));
                    gm_l99 = t528;
                    uint8_t t529 = gm_l98;
                    if (t529) {
                        gm_b16_8 t530;
                        GM_ST(void *, (uint8_t *)&t530, (void *)(gm_s85dm2g5teksu));
                        GM_ST(uintptr_t, (uint8_t *)&t530 + 8, (uintptr_t)(6));
                        gm_l157 = t530;
                    } else {
                        gm_b16_8 t531;
                        GM_ST(void *, (uint8_t *)&t531, (void *)(gm_sl9nvct67or45));
                        GM_ST(uintptr_t, (uint8_t *)&t531 + 8, (uintptr_t)(2));
                        gm_l157 = t531;
                    }
                    {
                        gm_b16_8 t532 = gm_l157;
                        void * t533 = gm_l0;
                        gm_b16_8 t534 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t533, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l97)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t535 = gm_l99;
                        gm_td7tfovebirdn t536;
                        GM_ST(uint32_t, (uint8_t *)&t536 + 36, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t536 + 0), t532);
                        GM_ST(gm_b16_8, ((uint8_t *)&t536 + 16), t534);
                        GM_ST(uint32_t, ((uint8_t *)&t536 + 32), t535);
                        gm_b16_8 t537 = gm_f_format_hsf8arh_sso7d0d((void *)NULL, cx, NULL, &t536);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t538 = GM_LD(gm_b16_8, ((uint8_t *)&t537));
                        gm_l148 = t538;
                    }
                    goto gm_lb1;
                }
gm_lb44:;
                {
                    uint8_t t539 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t540 = (uint8_t)(t539 == ((uint8_t)32ULL));
                    if (!t540) {
                        goto gm_lb45;
                    }
                    memmove(((uint8_t *)&F.l100), (((uint8_t *)t80) + 16), 64);
                    {
                        {
                            uint8_t t541 = (uint8_t)((((uint8_t *)&F.l100))[48] != 0);
                            if (!t541) {
                                goto gm_lb47;
                            }
                            {
                                memmove(((uint8_t *)&F.l101), ((uint8_t *)&F.l100), 48);
                            }
                            {
                                void * t542 = gm_l0;
                                gm_b16_8 t543 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t542, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l101)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t544;
                                GM_ST(gm_b16_8, ((uint8_t *)&t544 + 0), t543);
                                gm_b16_8 t545 = gm_f_format_arud364_sso7d0d((void *)NULL, cx, NULL, t544);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t546 = GM_LD(gm_b16_8, ((uint8_t *)&t545));
                                gm_l158 = t546;
                            }
                            goto gm_lb46;
                        }
gm_lb47:;
                        gm_b16_8 t547;
                        GM_ST(void *, (uint8_t *)&t547, (void *)(gm_s277jq8ulrihr));
                        GM_ST(uintptr_t, (uint8_t *)&t547 + 8, (uintptr_t)(6));
                        gm_l158 = t547;
                    }
gm_lb46:;
                    gm_b16_8 t548 = gm_l158;
                    gm_l148 = t548;
                    goto gm_lb1;
                }
gm_lb45:;
                {
                    uint8_t t549 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t550 = (uint8_t)(t549 == ((uint8_t)33ULL));
                    if (!t550) {
                        goto gm_lb48;
                    }
                    uint8_t t551 = GM_LD(uint8_t, (((uint8_t *)t80) + 16));
                    gm_l102 = t551;
                    gm_b16_8 t552 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 8));
                    gm_l103 = t552;
                    void * t553 = gm_l0;
                    uint64_t t554 = gm_l1;
                    uint8_t t555 = gm_l102;
                    if (t555) {
                        gm_b16_8 t556;
                        GM_ST(void *, (uint8_t *)&t556, (void *)(gm_ser8ip7vtbv6c));
                        GM_ST(uintptr_t, (uint8_t *)&t556 + 8, (uintptr_t)(8));
                        gm_l159 = t556;
                    } else {
                        gm_b16_8 t557;
                        GM_ST(void *, (uint8_t *)&t557, (void *)(gm_sllcm1pqagh28));
                        GM_ST(uintptr_t, (uint8_t *)&t557 + 8, (uintptr_t)(5));
                        gm_l159 = t557;
                    }
                    gm_b16_8 t558 = gm_l159;
                    gm_b0_1 t559 = gm_f_line_8gurres_sso7d0d((void *)NULL, cx, NULL, t553, t554, t558);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t560 = gm_l0;
                    uint64_t t561 = gm_l1;
                    uint64_t r562; bool o563 = __builtin_add_overflow(t561, ((uint64_t)1ULL), &r562);
                    if (o563) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 172, 26);
                    uint64_t t564 = r562;
                    gm_b16_8 t565 = gm_l103;
                    gm_b16_8 t566 = GM_LD(gm_b16_8, ((uint8_t *)&t565));
                    gm_b0_1 t567 = gm_f_show_insts_86phh1q_sso7d0d((void *)NULL, cx, NULL, t560, t564, t566);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb48:;
            }
            {
                {
                    uint8_t t568 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t569 = (uint8_t)(t568 == ((uint8_t)34ULL));
                    if (!t569) {
                        goto gm_lb49;
                    }
                    {
                        memmove(((uint8_t *)&F.l104), (((uint8_t *)t80) + 16), 48);
                    }
                    {
                        void * t570 = gm_l0;
                        gm_b16_8 t571 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t570, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l104)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t572;
                        GM_ST(gm_b16_8, ((uint8_t *)&t572 + 0), t571);
                        gm_b16_8 t573 = gm_f_format_h5udufq_sso7d0d((void *)NULL, cx, NULL, t572);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t574 = GM_LD(gm_b16_8, ((uint8_t *)&t573));
                        gm_l148 = t574;
                    }
                    goto gm_lb1;
                }
gm_lb49:;
                {
                    uint8_t t575 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t576 = (uint8_t)(t575 == ((uint8_t)42ULL));
                    if (!t576) {
                        goto gm_lb50;
                    }
                    uint32_t t577 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l105 = t577;
                    uint32_t t578 = gm_l105;
                    gm_t88rcucg1b7uk t579;
                    GM_ST(uint32_t, ((uint8_t *)&t579 + 0), t578);
                    gm_b16_8 t580 = gm_f_format_4haa7ls_sso7d0d((void *)NULL, cx, NULL, t579);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t581 = GM_LD(gm_b16_8, ((uint8_t *)&t580));
                    gm_l148 = t581;
                    goto gm_lb1;
                }
gm_lb50:;
                {
                    uint8_t t582 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t583 = (uint8_t)(t582 == ((uint8_t)43ULL));
                    if (!t583) {
                        goto gm_lb51;
                    }
                    gm_b16_8 t584;
                    GM_ST(void *, (uint8_t *)&t584, (void *)(gm_slr4hrkmmmk3q));
                    GM_ST(uintptr_t, (uint8_t *)&t584 + 8, (uintptr_t)(6));
                    gm_l148 = t584;
                    goto gm_lb1;
                }
gm_lb51:;
                {
                    uint8_t t585 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t586 = (uint8_t)(t585 == ((uint8_t)44ULL));
                    if (!t586) {
                        goto gm_lb52;
                    }
                    gm_b16_8 t587;
                    GM_ST(void *, (uint8_t *)&t587, (void *)(gm_s52ntohgadejq));
                    GM_ST(uintptr_t, (uint8_t *)&t587 + 8, (uintptr_t)(11));
                    gm_l148 = t587;
                    goto gm_lb1;
                }
gm_lb52:;
                {
                    uint8_t t588 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t589 = (uint8_t)(t588 == ((uint8_t)45ULL));
                    if (!t589) {
                        goto gm_lb53;
                    }
                    gm_t9805qtonbsag t590 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t80) + 16));
                    gm_l106 = t590;
                    void * t591 = GM_LD(void *, ((((uint8_t *)t80) + 16) + 8));
                    gm_l107 = t591;
                    gm_t9805qtonbsag t592 = gm_l106;
                    gm_b16_8 t593 = gm_f_show_dst_vs28tpj_sso7d0d((void *)NULL, cx, NULL, t592);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t594 = gm_l107;
                    gm_b16_8 t595 = gm_f_tir_kind_fqqhk25(t594);
                    gm_t6j6smj7qoctu t596;
                    GM_ST(gm_b16_8, ((uint8_t *)&t596 + 0), t593);
                    GM_ST(gm_b16_8, ((uint8_t *)&t596 + 16), t595);
                    gm_b16_8 t597 = gm_f_format_a4nv9mc_sso7d0d((void *)NULL, cx, NULL, &t596);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t598 = GM_LD(gm_b16_8, ((uint8_t *)&t597));
                    gm_l148 = t598;
                    goto gm_lb1;
                }
gm_lb53:;
                {
                    uint8_t t599 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t600 = (uint8_t)(t599 == ((uint8_t)19ULL));
                    if (!t600) {
                        goto gm_lb54;
                    }
                    uint32_t t601 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l108 = t601;
                    void * t602 = GM_LD(void *, ((((uint8_t *)t80) + 16) + 8));
                    gm_l109 = t602;
                    uint32_t t603 = gm_l108;
                    void * t604 = gm_l109;
                    uint64_t t605 = GM_LD(uint64_t, (((uint8_t *)t604) + 8));
                    gm_tb31k5l794t7p t606;
                    GM_ST(uint32_t, (uint8_t *)&t606 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t606 + 0), t603);
                    GM_ST(uint64_t, ((uint8_t *)&t606 + 8), t605);
                    gm_b16_8 t607 = gm_f_format_ogqcjkh_sso7d0d((void *)NULL, cx, NULL, t606);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t608 = GM_LD(gm_b16_8, ((uint8_t *)&t607));
                    gm_l148 = t608;
                    goto gm_lb1;
                }
gm_lb54:;
            }
            {
                {
                    uint8_t t609 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t610 = (uint8_t)(t609 == ((uint8_t)20ULL));
                    if (!t610) {
                        goto gm_lb55;
                    }
                    uint32_t t611 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l110 = t611;
                    uint8_t t612 = GM_LD(uint8_t, ((((uint8_t *)t80) + 16) + 4));
                    gm_l111 = t612;
                    {
                        memmove(((uint8_t *)&F.l112), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l113), ((((uint8_t *)t80) + 16) + 64), 48);
                    }
                    {
                        uint32_t t613 = gm_l110;
                        uint8_t t614 = gm_l111;
                        if (t614) {
                            gm_b16_8 t615;
                            GM_ST(void *, (uint8_t *)&t615, (void *)(gm_sh4e4kqha06b3));
                            GM_ST(uintptr_t, (uint8_t *)&t615 + 8, (uintptr_t)(6));
                            gm_l160 = t615;
                        } else {
                            gm_b16_8 t616;
                            GM_ST(void *, (uint8_t *)&t616, (void *)(gm_svbhcvlahd4n2));
                            GM_ST(uintptr_t, (uint8_t *)&t616 + 8, (uintptr_t)(2));
                            gm_l160 = t616;
                        }
                        gm_b16_8 t617 = gm_l160;
                        void * t618 = gm_l0;
                        gm_b16_8 t619 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t618, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l112)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t620 = gm_l0;
                        gm_b16_8 t621 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t620, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l113)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl4mjim8icrii t622;
                        GM_ST(uint32_t, (uint8_t *)&t622 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t622 + 0), t613);
                        GM_ST(gm_b16_8, ((uint8_t *)&t622 + 8), t617);
                        GM_ST(gm_b16_8, ((uint8_t *)&t622 + 24), t619);
                        GM_ST(gm_b16_8, ((uint8_t *)&t622 + 40), t621);
                        gm_b16_8 t623 = gm_f_format_nh1dr9b_sso7d0d((void *)NULL, cx, NULL, &t622);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t624 = GM_LD(gm_b16_8, ((uint8_t *)&t623));
                        gm_l148 = t624;
                    }
                    goto gm_lb1;
                }
gm_lb55:;
                {
                    uint8_t t625 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t626 = (uint8_t)(t625 == ((uint8_t)21ULL));
                    if (!t626) {
                        goto gm_lb56;
                    }
                    uint32_t t627 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l114 = t627;
                    {
                        memmove(((uint8_t *)&F.l115), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    uint32_t t628 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 64));
                    gm_l116 = t628;
                    {
                        uint32_t t629 = gm_l114;
                        void * t630 = gm_l0;
                        gm_b16_8 t631 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t630, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l115)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t632 = gm_l116;
                        gm_t5g5vgung6h6s t633;
                        GM_ST(uint32_t, (uint8_t *)&t633 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t633 + 28, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t633 + 0), t629);
                        GM_ST(gm_b16_8, ((uint8_t *)&t633 + 8), t631);
                        GM_ST(uint32_t, ((uint8_t *)&t633 + 24), t632);
                        gm_b16_8 t634 = gm_f_format_pcosh30_sso7d0d((void *)NULL, cx, NULL, &t633);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t635 = GM_LD(gm_b16_8, ((uint8_t *)&t634));
                        gm_l148 = t635;
                    }
                    goto gm_lb1;
                }
gm_lb56:;
                {
                    uint8_t t636 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t637 = (uint8_t)(t636 == ((uint8_t)22ULL));
                    if (!t637) {
                        goto gm_lb57;
                    }
                    uint32_t t638 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l117 = t638;
                    {
                        memmove(((uint8_t *)&F.l118), ((((uint8_t *)t80) + 16) + 16), 48);
                    }
                    uint32_t t639 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 64));
                    gm_l119 = t639;
                    {
                        memmove(((uint8_t *)&F.l120), ((((uint8_t *)t80) + 16) + 80), 48);
                    }
                    {
                        uint32_t t640 = gm_l117;
                        void * t641 = gm_l0;
                        gm_b16_8 t642 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t641, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l118)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t643 = gm_l119;
                        void * t644 = gm_l0;
                        gm_b16_8 t645 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t644, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l120)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvi24gafvcime t646;
                        GM_ST(uint32_t, (uint8_t *)&t646 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t646 + 28, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t646 + 0), t640);
                        GM_ST(gm_b16_8, ((uint8_t *)&t646 + 8), t642);
                        GM_ST(uint32_t, ((uint8_t *)&t646 + 24), t643);
                        GM_ST(gm_b16_8, ((uint8_t *)&t646 + 32), t645);
                        gm_b16_8 t647 = gm_f_format_5lfjq97_sso7d0d((void *)NULL, cx, NULL, &t646);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t648 = GM_LD(gm_b16_8, ((uint8_t *)&t647));
                        gm_l148 = t648;
                    }
                    goto gm_lb1;
                }
gm_lb57:;
            }
            {
                {
                    uint8_t t649 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t650 = (uint8_t)(t649 == ((uint8_t)35ULL));
                    if (!t650) {
                        goto gm_lb58;
                    }
                    memmove(((uint8_t *)&F.l121), (((uint8_t *)t80) + 16), 64);
                    {
                        {
                            uint8_t t651 = (uint8_t)((((uint8_t *)&F.l121))[48] != 0);
                            if (!t651) {
                                goto gm_lb60;
                            }
                            {
                                memmove(((uint8_t *)&F.l122), ((uint8_t *)&F.l121), 48);
                            }
                            {
                                void * t652 = gm_l0;
                                gm_b16_8 t653 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t652, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l122)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t654;
                                GM_ST(gm_b16_8, ((uint8_t *)&t654 + 0), t653);
                                gm_b16_8 t655 = gm_f_format_heagbs6_sso7d0d((void *)NULL, cx, NULL, t654);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t656 = GM_LD(gm_b16_8, ((uint8_t *)&t655));
                                gm_l161 = t656;
                            }
                            goto gm_lb59;
                        }
gm_lb60:;
                        gm_b16_8 t657;
                        GM_ST(void *, (uint8_t *)&t657, (void *)(gm_se8mq1e2gn8h6));
                        GM_ST(uintptr_t, (uint8_t *)&t657 + 8, (uintptr_t)(11));
                        gm_l161 = t657;
                    }
gm_lb59:;
                    gm_b16_8 t658 = gm_l161;
                    gm_l148 = t658;
                    goto gm_lb1;
                }
gm_lb58:;
                {
                    uint8_t t659 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t660 = (uint8_t)(t659 == ((uint8_t)36ULL));
                    if (!t660) {
                        goto gm_lb61;
                    }
                    gm_b16_8 t661 = GM_LD(gm_b16_8, (((uint8_t *)t80) + 16));
                    gm_l123 = t661;
                    void * t662 = gm_l0;
                    uint64_t t663 = gm_l1;
                    gm_b16_8 t664;
                    GM_ST(void *, (uint8_t *)&t664, (void *)(gm_svvf5qhjb1oan));
                    GM_ST(uintptr_t, (uint8_t *)&t664 + 8, (uintptr_t)(10));
                    gm_b0_1 t665 = gm_f_line_8gurres_sso7d0d((void *)NULL, cx, NULL, t662, t663, t664);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t666 = gm_l0;
                    uint64_t t667 = gm_l1;
                    uint64_t r668; bool o669 = __builtin_add_overflow(t667, ((uint64_t)1ULL), &r668);
                    if (o669) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 187, 26);
                    uint64_t t670 = r668;
                    gm_b16_8 t671 = gm_l123;
                    gm_b16_8 t672 = GM_LD(gm_b16_8, ((uint8_t *)&t671));
                    gm_b0_1 t673 = gm_f_show_insts_86phh1q_sso7d0d((void *)NULL, cx, NULL, t666, t670, t672);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb61:;
                {
                    uint8_t t674 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t675 = (uint8_t)(t674 == ((uint8_t)37ULL));
                    if (!t675) {
                        goto gm_lb62;
                    }
                    uint32_t t676 = GM_LD(uint32_t, (((uint8_t *)t80) + 16));
                    gm_l124 = t676;
                    uint32_t t677 = GM_LD(uint32_t, ((((uint8_t *)t80) + 16) + 4));
                    gm_l125 = t677;
                    gm_b16_8 t678 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 8));
                    gm_l126 = t678;
                    {
                        memmove(((uint8_t *)&F.l127), ((((uint8_t *)t80) + 16) + 32), 64);
                    }
                    gm_b16_8 t679 = GM_LD(gm_b16_8, ((((uint8_t *)t80) + 16) + 96));
                    gm_l128 = t679;
                    {
                        {
                            uint8_t t680 = (uint8_t)((((uint8_t *)&F.l127))[48] != 0);
                            if (!t680) {
                                goto gm_lb64;
                            }
                            {
                                memmove(((uint8_t *)&F.l129), ((uint8_t *)&F.l127), 48);
                            }
                            {
                                void * t681 = gm_l0;
                                gm_b16_8 t682 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t681, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l129)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t683;
                                GM_ST(gm_b16_8, ((uint8_t *)&t683 + 0), t682);
                                gm_b16_8 t684 = gm_f_format_lpm1a8i_sso7d0d((void *)NULL, cx, NULL, t683);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t685 = GM_LD(gm_b16_8, ((uint8_t *)&t684));
                                gm_l130 = t685;
                            }
                            goto gm_lb63;
                        }
gm_lb64:;
                        gm_b16_8 t686;
                        GM_ST(void *, (uint8_t *)&t686, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t686 + 8, (uintptr_t)(0));
                        gm_l130 = t686;
                    }
gm_lb63:;
                    {
                        void * t687 = gm_l0;
                        uint64_t t688 = gm_l1;
                        uint32_t t689 = gm_l124;
                        uint32_t t690 = gm_l125;
                        gm_b16_8 t691 = gm_l130;
                        gm_t2s5j3n0guq0t t692;
                        GM_ST(uint32_t, ((uint8_t *)&t692 + 0), t689);
                        GM_ST(uint32_t, ((uint8_t *)&t692 + 4), t690);
                        GM_ST(gm_b16_8, ((uint8_t *)&t692 + 8), t691);
                        gm_b16_8 t693 = gm_f_format_e07dbdl_sso7d0d((void *)NULL, cx, NULL, &t692);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t694 = GM_LD(gm_b16_8, ((uint8_t *)&t693));
                        gm_b0_1 t695 = gm_f_line_8gurres_sso7d0d((void *)NULL, cx, NULL, t687, t688, t694);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t696 = gm_l0;
                    uint64_t t697 = gm_l1;
                    uint64_t r698; bool o699 = __builtin_add_overflow(t697, ((uint64_t)2ULL), &r698);
                    if (o699) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 193, 26);
                    uint64_t t700 = r698;
                    gm_b16_8 t701 = gm_l126;
                    gm_b16_8 t702 = GM_LD(gm_b16_8, ((uint8_t *)&t701));
                    gm_b0_1 t703 = gm_f_show_insts_86phh1q_sso7d0d((void *)NULL, cx, NULL, t696, t700, t702);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t704 = gm_l0;
                    uint64_t t705 = gm_l1;
                    uint64_t r706; bool o707 = __builtin_add_overflow(t705, ((uint64_t)1ULL), &r706);
                    if (o707) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 194, 20);
                    uint64_t t708 = r706;
                    gm_b16_8 t709;
                    GM_ST(void *, (uint8_t *)&t709, (void *)(gm_sedqspk7o41v4));
                    GM_ST(uintptr_t, (uint8_t *)&t709 + 8, (uintptr_t)(2));
                    gm_b0_1 t710 = gm_f_line_8gurres_sso7d0d((void *)NULL, cx, NULL, t704, t708, t709);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t711 = gm_l0;
                    uint64_t t712 = gm_l1;
                    uint64_t r713; bool o714 = __builtin_add_overflow(t712, ((uint64_t)2ULL), &r713);
                    if (o714) gm_trap("integer overflow in `+`", gm_src8gllqrkopso0, 195, 26);
                    uint64_t t715 = r713;
                    gm_b16_8 t716 = gm_l128;
                    gm_b16_8 t717 = GM_LD(gm_b16_8, ((uint8_t *)&t716));
                    gm_b0_1 t718 = gm_f_show_insts_86phh1q_sso7d0d((void *)NULL, cx, NULL, t711, t715, t717);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb62:;
            }
            {
                {
                    uint8_t t719 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t720 = (uint8_t)(t719 == ((uint8_t)38ULL));
                    if (!t720) {
                        goto gm_lb65;
                    }
                    memmove(((uint8_t *)&F.l131), (((uint8_t *)t80) + 16), 80);
                    {
                        {
                            uint8_t t721 = GM_LD(uint8_t, (((uint8_t *)&F.l131) + 0));
                            uint8_t t722 = (uint8_t)(t721 == ((uint8_t)0ULL));
                            if (!t722) {
                                goto gm_lb67;
                            }
                            uint32_t t723 = GM_LD(uint32_t, (((uint8_t *)&F.l131) + 16));
                            gm_l132 = t723;
                            uint32_t t724 = gm_l132;
                            gm_t88rcucg1b7uk t725;
                            GM_ST(uint32_t, ((uint8_t *)&t725 + 0), t724);
                            gm_b16_8 t726 = gm_f_format_nupuv5d_sso7d0d((void *)NULL, cx, NULL, t725);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t727 = GM_LD(gm_b16_8, ((uint8_t *)&t726));
                            gm_l162 = t727;
                            goto gm_lb66;
                        }
gm_lb67:;
                        {
                            uint8_t t728 = GM_LD(uint8_t, (((uint8_t *)&F.l131) + 0));
                            uint8_t t729 = (uint8_t)(t728 == ((uint8_t)1ULL));
                            if (!t729) {
                                goto gm_lb68;
                            }
                            uint32_t t730 = GM_LD(uint32_t, (((uint8_t *)&F.l131) + 16));
                            gm_l133 = t730;
                            {
                                memmove(((uint8_t *)&F.l134), ((((uint8_t *)&F.l131) + 16) + 16), 48);
                            }
                            {
                                uint32_t t731 = gm_l133;
                                void * t732 = gm_l0;
                                gm_b16_8 t733 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t732, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l134)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tiilmfd16v3fc t734;
                                GM_ST(uint32_t, (uint8_t *)&t734 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t734 + 0), t731);
                                GM_ST(gm_b16_8, ((uint8_t *)&t734 + 8), t733);
                                gm_b16_8 t735 = gm_f_format_g4q14du_sso7d0d((void *)NULL, cx, NULL, &t734);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t736 = GM_LD(gm_b16_8, ((uint8_t *)&t735));
                                gm_l162 = t736;
                            }
                            goto gm_lb66;
                        }
gm_lb68:;
                        {
                            uint8_t t737 = GM_LD(uint8_t, (((uint8_t *)&F.l131) + 0));
                            uint8_t t738 = (uint8_t)(t737 == ((uint8_t)2ULL));
                            if (!t738) {
                                goto gm_lb69;
                            }
                            gm_b16_8 t739 = GM_LD(gm_b16_8, (((uint8_t *)&F.l131) + 16));
                            gm_l135 = t739;
                            {
                                memmove(((uint8_t *)&F.l136), ((((uint8_t *)&F.l131) + 16) + 16), 48);
                            }
                            {
                                uint64_t t740 = GM_LD(uint64_t, (((uint8_t *)&gm_l135) + 8));
                                void * t741 = gm_l0;
                                gm_b16_8 t742 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t741, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l136)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tf1bjg81u0glv t743;
                                GM_ST(uint64_t, ((uint8_t *)&t743 + 0), t740);
                                GM_ST(gm_b16_8, ((uint8_t *)&t743 + 8), t742);
                                gm_b16_8 t744 = gm_f_format_tpmhii2_sso7d0d((void *)NULL, cx, NULL, &t743);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t745 = GM_LD(gm_b16_8, ((uint8_t *)&t744));
                                gm_l162 = t745;
                            }
                            goto gm_lb66;
                        }
gm_lb69:;
                        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 198, 24);
                    }
gm_lb66:;
                    gm_b16_8 t746 = gm_l162;
                    gm_l148 = t746;
                    goto gm_lb1;
                }
gm_lb65:;
                {
                    uint8_t t747 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t748 = (uint8_t)(t747 == ((uint8_t)39ULL));
                    if (!t748) {
                        goto gm_lb70;
                    }
                    gm_t7pnmbsgd9mnq t749 = GM_LD(gm_t7pnmbsgd9mnq, (((uint8_t *)t80) + 16));
                    gm_l137 = t749;
                    {
                        memmove(((uint8_t *)&F.l138), ((((uint8_t *)t80) + 16) + 16), 64);
                    }
                    {
                        {
                            uint8_t t750 = (uint8_t)((((uint8_t *)&F.l138))[48] != 0);
                            if (!t750) {
                                goto gm_lb72;
                            }
                            {
                                memmove(((uint8_t *)&F.l139), ((uint8_t *)&F.l138), 48);
                            }
                            {
                                void * t751 = gm_l0;
                                gm_b16_8 t752 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t751, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l139)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t753;
                                GM_ST(gm_b16_8, ((uint8_t *)&t753 + 0), t752);
                                gm_b16_8 t754 = gm_f_format_hlmlmgc_sso7d0d((void *)NULL, cx, NULL, t753);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t755 = GM_LD(gm_b16_8, ((uint8_t *)&t754));
                                gm_l140 = t755;
                            }
                            goto gm_lb71;
                        }
gm_lb72:;
                        gm_b16_8 t756;
                        GM_ST(void *, (uint8_t *)&t756, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t756 + 8, (uintptr_t)(0));
                        gm_l140 = t756;
                    }
gm_lb71:;
                    {
                        {
                            uint8_t t757 = GM_LD(uint8_t, (((uint8_t *)&gm_l137) + 0));
                            uint8_t t758 = (uint8_t)(t757 == ((uint8_t)0ULL));
                            if (!t758) {
                                goto gm_lb74;
                            }
                            gm_te9hrk0u35rev t759 = GM_LD(gm_te9hrk0u35rev, (((uint8_t *)&gm_l137) + 4));
                            gm_l141 = t759;
                            gm_te9hrk0u35rev t760 = gm_l141;
                            gm_b16_8 t761 = gm_f_target_text_jvnuvio_sso7d0d((void *)NULL, cx, NULL, t760);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t762;
                            GM_ST(gm_b16_8, ((uint8_t *)&t762 + 0), t761);
                            gm_b16_8 t763 = gm_f_format_galn15q_sso7d0d((void *)NULL, cx, NULL, t762);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t764 = GM_LD(gm_b16_8, ((uint8_t *)&t763));
                            gm_l144 = t764;
                            goto gm_lb73;
                        }
gm_lb74:;
                        {
                            uint8_t t765 = GM_LD(uint8_t, (((uint8_t *)&gm_l137) + 0));
                            uint8_t t766 = (uint8_t)(t765 == ((uint8_t)1ULL));
                            if (!t766) {
                                goto gm_lb75;
                            }
                            gm_te9hrk0u35rev t767 = GM_LD(gm_te9hrk0u35rev, (((uint8_t *)&gm_l137) + 4));
                            gm_l142 = t767;
                            gm_te9hrk0u35rev t768 = gm_l142;
                            gm_b16_8 t769 = gm_f_target_text_jvnuvio_sso7d0d((void *)NULL, cx, NULL, t768);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t770;
                            GM_ST(gm_b16_8, ((uint8_t *)&t770 + 0), t769);
                            gm_b16_8 t771 = gm_f_format_pcmnhpk_sso7d0d((void *)NULL, cx, NULL, t770);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t772 = GM_LD(gm_b16_8, ((uint8_t *)&t771));
                            gm_l144 = t772;
                            goto gm_lb73;
                        }
gm_lb75:;
                        {
                            uint8_t t773 = GM_LD(uint8_t, (((uint8_t *)&gm_l137) + 0));
                            uint8_t t774 = (uint8_t)(t773 == ((uint8_t)2ULL));
                            if (!t774) {
                                goto gm_lb76;
                            }
                            uint32_t t775 = GM_LD(uint32_t, (((uint8_t *)&gm_l137) + 4));
                            gm_l143 = t775;
                            uint32_t t776 = gm_l143;
                            gm_t88rcucg1b7uk t777;
                            GM_ST(uint32_t, ((uint8_t *)&t777 + 0), t776);
                            gm_b16_8 t778 = gm_f_format_k1rcmf9_sso7d0d((void *)NULL, cx, NULL, t777);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t779 = GM_LD(gm_b16_8, ((uint8_t *)&t778));
                            gm_l144 = t779;
                            goto gm_lb73;
                        }
gm_lb76:;
                        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 205, 25);
                    }
gm_lb73:;
                    {
                        gm_b16_8 t780 = gm_l144;
                        gm_b16_8 t781 = gm_l140;
                        gm_t6j6smj7qoctu t782;
                        GM_ST(gm_b16_8, ((uint8_t *)&t782 + 0), t780);
                        GM_ST(gm_b16_8, ((uint8_t *)&t782 + 16), t781);
                        gm_b16_8 t783 = gm_f_format_5au36p4_sso7d0d((void *)NULL, cx, NULL, &t782);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t784 = GM_LD(gm_b16_8, ((uint8_t *)&t783));
                        gm_l148 = t784;
                    }
                    goto gm_lb1;
                }
gm_lb70:;
            }
            {
                {
                    uint8_t t785 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t786 = (uint8_t)(t785 == ((uint8_t)40ULL));
                    if (!t786) {
                        goto gm_lb77;
                    }
                    {
                        memmove(((uint8_t *)&F.l145), (((uint8_t *)t80) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l146), ((((uint8_t *)t80) + 16) + 48), 48);
                    }
                    {
                        void * t787 = gm_l0;
                        gm_b16_8 t788 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t787, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l145)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t789 = gm_l0;
                        gm_b16_8 t790 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t789, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l146)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t791;
                        GM_ST(gm_b16_8, ((uint8_t *)&t791 + 0), t788);
                        GM_ST(gm_b16_8, ((uint8_t *)&t791 + 16), t790);
                        gm_b16_8 t792 = gm_f_format_tdch9ms_sso7d0d((void *)NULL, cx, NULL, &t791);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t793 = GM_LD(gm_b16_8, ((uint8_t *)&t792));
                        gm_l148 = t793;
                    }
                    goto gm_lb1;
                }
gm_lb77:;
                {
                    uint8_t t794 = GM_LD(uint8_t, (((uint8_t *)t80) + 0));
                    uint8_t t795 = (uint8_t)(t794 == ((uint8_t)41ULL));
                    if (!t795) {
                        goto gm_lb78;
                    }
                    {
                        memmove(((uint8_t *)&F.l147), (((uint8_t *)t80) + 16), 48);
                    }
                    {
                        void * t796 = gm_l0;
                        gm_b16_8 t797 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t796, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l147)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t798;
                        GM_ST(gm_b16_8, ((uint8_t *)&t798 + 0), t797);
                        gm_b16_8 t799 = gm_f_format_kq06pfl_sso7d0d((void *)NULL, cx, NULL, t798);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t800 = GM_LD(gm_b16_8, ((uint8_t *)&t799));
                        gm_l148 = t800;
                    }
                    goto gm_lb1;
                }
gm_lb78:;
                gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 104, 20);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t801 = gm_l148;
        gm_l148 = t801;
        void * t802 = gm_l0;
        uint64_t t803 = gm_l1;
        gm_b16_8 t804 = gm_l148;
        gm_b0_1 t805 = gm_f_line_8gurres_sso7d0d((void *)NULL, cx, NULL, t802, t803, t804);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_show_insts_86phh1q(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_show_insts_86phh1q F;
    void * gm_l0; /* d */
    uint64_t gm_l1; /* depth */
    gm_b16_8 gm_l2; /* list_ */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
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
                        void * t12 = gm_l0;
                        uint64_t t13 = gm_l1;
                        void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t16 = gm_l5;
                        void * t17 = (void *)(((uint8_t *)t14) + (uintptr_t)t16 * 224);
                        gm_b0_1 t18 = gm_f_show_inst_j4dg8sn((void *)NULL, cx, NULL, t12, t13, t17);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 51, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l4;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t20;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_show_insts_86phh1q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_show_insts_86phh1q F;
    void * gm_l0; /* d */
    uint64_t gm_l1; /* depth */
    gm_b16_8 gm_l2; /* list_ */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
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
                        void * t12 = gm_l0;
                        uint64_t t13 = gm_l1;
                        void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t16 = gm_l5;
                        void * t17 = (void *)(((uint8_t *)t14) + (uintptr_t)t16 * 224);
                        gm_b0_1 t18 = gm_f_show_inst_j4dg8sn_sso7d0d((void *)NULL, cx, NULL, t12, t13, t17);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 51, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l4;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t20;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_show_place_ht45c98(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_show_place_ht45c98 F;
    void * gm_l0; /* d */
    uint32_t gm_l3; /* l */
    uint32_t gm_l4; /* levels */
    uint32_t gm_l5; /* l */
    uint64_t gm_l6; /* decl */
    gm_b16_8 gm_l7; /* name */
    uint32_t gm_l8; /* t */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint32_t gm_l12; /* index */
    uint64_t gm_l13; /* off */
    uint64_t gm_l15; /* size */
    uint64_t gm_l17; /* size */
    uint64_t gm_l18; /* off */
    GM_STACK_CHECK(&F, 697u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t19;
    gm_f_list_uvfu1k1((void *)&t19, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t19;
    {
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
            if (!t21) {
                goto gm_lb2;
            }
            uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
            gm_l3 = t22;
            void * t23 = (void *)((uint8_t *)&F.l2);
            uint32_t t24 = gm_l3;
            gm_t88rcucg1b7uk t25;
            GM_ST(uint32_t, ((uint8_t *)&t25 + 0), t24);
            gm_b0_1 t26 = gm_f_write_tgsrgjk((void *)NULL, cx, NULL, t23, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
            if (!t28) {
                goto gm_lb3;
            }
            uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
            gm_l4 = t29;
            uint32_t t30 = GM_LD(uint32_t, ((((uint8_t *)a1) + 8) + 4));
            gm_l5 = t30;
            void * t31 = (void *)((uint8_t *)&F.l2);
            uint32_t t32 = gm_l4;
            uint32_t t33 = gm_l5;
            gm_tcc1rq4n1avb2 t34;
            GM_ST(uint32_t, ((uint8_t *)&t34 + 0), t32);
            GM_ST(uint32_t, ((uint8_t *)&t34 + 4), t33);
            gm_b0_1 t35 = gm_f_write_i1q1ngf((void *)NULL, cx, NULL, t31, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)2ULL));
            if (!t37) {
                goto gm_lb4;
            }
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
            gm_l6 = t38;
            void * t39 = (void *)((uint8_t *)&F.l2);
            uint64_t t40 = gm_l6;
            gm_t4ce0jd3tdro4 t41;
            GM_ST(uint64_t, ((uint8_t *)&t41 + 0), t40);
            gm_b0_1 t42 = gm_f_write_52ekj3o((void *)NULL, cx, NULL, t39, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)3ULL));
            if (!t44) {
                goto gm_lb5;
            }
            gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
            gm_l7 = t45;
            void * t46 = (void *)((uint8_t *)&F.l2);
            gm_b16_8 t47 = gm_l7;
            gm_tnpifv20irnph t48;
            GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t47);
            gm_b0_1 t49 = gm_f_write_mbtlbvg((void *)NULL, cx, NULL, t46, t48);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)4ULL));
            if (!t51) {
                goto gm_lb6;
            }
            uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
            gm_l8 = t52;
            void * t53 = (void *)((uint8_t *)&F.l2);
            uint32_t t54 = gm_l8;
            gm_t88rcucg1b7uk t55;
            GM_ST(uint32_t, ((uint8_t *)&t55 + 0), t54);
            gm_b0_1 t56 = gm_f_write_d3hp9b9((void *)NULL, cx, NULL, t53, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 73, 5);
    }
gm_lb1:;
    gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 40));
    gm_l9 = t57;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t58 = gm_l10;
            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t60 = (t58 < t59);
            if (!t60) {
                goto gm_lb7;
            }
            {
                void * t61 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t63 = gm_l10;
                {
                    {
                        memmove(((uint8_t *)&F.l11), (((uint8_t *)t61) + (uintptr_t)t63 * 80), 80);
                        {
                            {
                                uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                uint8_t t65 = (uint8_t)(t64 == ((uint8_t)0ULL));
                                if (!t65) {
                                    goto gm_lb13;
                                }
                                uint32_t t66 = GM_LD(uint32_t, (((uint8_t *)&F.l11) + 16));
                                gm_l12 = t66;
                                uint64_t t67 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 16) + 8));
                                gm_l13 = t67;
                                void * t68 = (void *)((uint8_t *)&F.l2);
                                uint32_t t69 = gm_l12;
                                uint64_t t70 = gm_l13;
                                gm_tb31k5l794t7p t71;
                                GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t71 + 0), t69);
                                GM_ST(uint64_t, ((uint8_t *)&t71 + 8), t70);
                                gm_b0_1 t72 = gm_f_write_tc1t5b3((void *)NULL, cx, NULL, t68, t71);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb12;
                            }
gm_lb13:;
                            {
                                uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                uint8_t t74 = (uint8_t)(t73 == ((uint8_t)1ULL));
                                if (!t74) {
                                    goto gm_lb14;
                                }
                                {
                                    memmove(((uint8_t *)&F.l14), (((uint8_t *)&F.l11) + 16), 48);
                                }
                                uint64_t t75 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 16) + 48));
                                gm_l15 = t75;
                                {
                                    void * t76 = (void *)((uint8_t *)&F.l2);
                                    void * t77 = gm_l0;
                                    gm_b16_8 t78 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t77, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l14)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t79 = gm_l15;
                                    gm_t3877pk7lv748 t80;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t80 + 0), t78);
                                    GM_ST(uint64_t, ((uint8_t *)&t80 + 16), t79);
                                    gm_b0_1 t81 = gm_f_write_hnel48u((void *)NULL, cx, NULL, t76, &t80);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb12;
                            }
gm_lb14:;
                            {
                                uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                uint8_t t83 = (uint8_t)(t82 == ((uint8_t)2ULL));
                                if (!t83) {
                                    goto gm_lb15;
                                }
                                {
                                    memmove(((uint8_t *)&F.l16), (((uint8_t *)&F.l11) + 16), 48);
                                }
                                uint64_t t84 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 16) + 48));
                                gm_l17 = t84;
                                {
                                    void * t85 = (void *)((uint8_t *)&F.l2);
                                    void * t86 = gm_l0;
                                    gm_b16_8 t87 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t86, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l16)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t88 = gm_l17;
                                    gm_t3877pk7lv748 t89;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t89 + 0), t87);
                                    GM_ST(uint64_t, ((uint8_t *)&t89 + 16), t88);
                                    gm_b0_1 t90 = gm_f_write_otifoq9((void *)NULL, cx, NULL, t85, &t89);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb12;
                            }
gm_lb15:;
                            {
                                uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                uint8_t t92 = (uint8_t)(t91 == ((uint8_t)3ULL));
                                if (!t92) {
                                    goto gm_lb16;
                                }
                                void * t93 = (void *)((uint8_t *)&F.l2);
                                gm_b0_1 t94 = gm_f_write_qsbquo0((void *)NULL, cx, NULL, t93, GM_ZERO(gm_b0_1));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb12;
                            }
gm_lb16:;
                            {
                                uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                uint8_t t96 = (uint8_t)(t95 == ((uint8_t)4ULL));
                                if (!t96) {
                                    goto gm_lb17;
                                }
                                uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 16));
                                gm_l18 = t97;
                                void * t98 = (void *)((uint8_t *)&F.l2);
                                uint64_t t99 = gm_l18;
                                gm_t4ce0jd3tdro4 t100;
                                GM_ST(uint64_t, ((uint8_t *)&t100 + 0), t99);
                                gm_b0_1 t101 = gm_f_write_693n145((void *)NULL, cx, NULL, t98, t100);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb12;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 81, 9);
                        }
gm_lb12:;
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 80, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t102 = gm_l10;
            uint64_t t103 = (uint64_t)((uint64_t)t102 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t103;
        }
    }
gm_lb7:;
    gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&t104));
    F.ret = t105;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_show_place_ht45c98_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_show_place_ht45c98 F;
    void * gm_l0; /* d */
    uint32_t gm_l3; /* l */
    uint32_t gm_l4; /* levels */
    uint32_t gm_l5; /* l */
    uint64_t gm_l6; /* decl */
    gm_b16_8 gm_l7; /* name */
    uint32_t gm_l8; /* t */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint32_t gm_l12; /* index */
    uint64_t gm_l13; /* off */
    uint64_t gm_l15; /* size */
    uint64_t gm_l17; /* size */
    uint64_t gm_l18; /* off */
    GM_STACK_CHECK(&F, 697u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t19;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t19, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t19;
    {
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
            if (!t21) {
                goto gm_lb2;
            }
            uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
            gm_l3 = t22;
            void * t23 = (void *)((uint8_t *)&F.l2);
            uint32_t t24 = gm_l3;
            gm_t88rcucg1b7uk t25;
            GM_ST(uint32_t, ((uint8_t *)&t25 + 0), t24);
            gm_b0_1 t26 = gm_f_write_tgsrgjk_sso7d0d((void *)NULL, cx, NULL, t23, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
            if (!t28) {
                goto gm_lb3;
            }
            uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
            gm_l4 = t29;
            uint32_t t30 = GM_LD(uint32_t, ((((uint8_t *)a1) + 8) + 4));
            gm_l5 = t30;
            void * t31 = (void *)((uint8_t *)&F.l2);
            uint32_t t32 = gm_l4;
            uint32_t t33 = gm_l5;
            gm_tcc1rq4n1avb2 t34;
            GM_ST(uint32_t, ((uint8_t *)&t34 + 0), t32);
            GM_ST(uint32_t, ((uint8_t *)&t34 + 4), t33);
            gm_b0_1 t35 = gm_f_write_i1q1ngf_sso7d0d((void *)NULL, cx, NULL, t31, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)2ULL));
            if (!t37) {
                goto gm_lb4;
            }
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
            gm_l6 = t38;
            void * t39 = (void *)((uint8_t *)&F.l2);
            uint64_t t40 = gm_l6;
            gm_t4ce0jd3tdro4 t41;
            GM_ST(uint64_t, ((uint8_t *)&t41 + 0), t40);
            gm_b0_1 t42 = gm_f_write_52ekj3o_sso7d0d((void *)NULL, cx, NULL, t39, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)3ULL));
            if (!t44) {
                goto gm_lb5;
            }
            gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
            gm_l7 = t45;
            void * t46 = (void *)((uint8_t *)&F.l2);
            gm_b16_8 t47 = gm_l7;
            gm_tnpifv20irnph t48;
            GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t47);
            gm_b0_1 t49 = gm_f_write_mbtlbvg_sso7d0d((void *)NULL, cx, NULL, t46, t48);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)4ULL));
            if (!t51) {
                goto gm_lb6;
            }
            uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
            gm_l8 = t52;
            void * t53 = (void *)((uint8_t *)&F.l2);
            uint32_t t54 = gm_l8;
            gm_t88rcucg1b7uk t55;
            GM_ST(uint32_t, ((uint8_t *)&t55 + 0), t54);
            gm_b0_1 t56 = gm_f_write_d3hp9b9_sso7d0d((void *)NULL, cx, NULL, t53, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 73, 5);
    }
gm_lb1:;
    gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 40));
    gm_l9 = t57;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t58 = gm_l10;
            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t60 = (t58 < t59);
            if (!t60) {
                goto gm_lb7;
            }
            {
                void * t61 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t63 = gm_l10;
                {
                    {
                        memmove(((uint8_t *)&F.l11), (((uint8_t *)t61) + (uintptr_t)t63 * 80), 80);
                        {
                            {
                                uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                uint8_t t65 = (uint8_t)(t64 == ((uint8_t)0ULL));
                                if (!t65) {
                                    goto gm_lb13;
                                }
                                uint32_t t66 = GM_LD(uint32_t, (((uint8_t *)&F.l11) + 16));
                                gm_l12 = t66;
                                uint64_t t67 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 16) + 8));
                                gm_l13 = t67;
                                void * t68 = (void *)((uint8_t *)&F.l2);
                                uint32_t t69 = gm_l12;
                                uint64_t t70 = gm_l13;
                                gm_tb31k5l794t7p t71;
                                GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t71 + 0), t69);
                                GM_ST(uint64_t, ((uint8_t *)&t71 + 8), t70);
                                gm_b0_1 t72 = gm_f_write_tc1t5b3_sso7d0d((void *)NULL, cx, NULL, t68, t71);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb12;
                            }
gm_lb13:;
                            {
                                uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                uint8_t t74 = (uint8_t)(t73 == ((uint8_t)1ULL));
                                if (!t74) {
                                    goto gm_lb14;
                                }
                                {
                                    memmove(((uint8_t *)&F.l14), (((uint8_t *)&F.l11) + 16), 48);
                                }
                                uint64_t t75 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 16) + 48));
                                gm_l15 = t75;
                                {
                                    void * t76 = (void *)((uint8_t *)&F.l2);
                                    void * t77 = gm_l0;
                                    gm_b16_8 t78 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t77, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l14)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t79 = gm_l15;
                                    gm_t3877pk7lv748 t80;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t80 + 0), t78);
                                    GM_ST(uint64_t, ((uint8_t *)&t80 + 16), t79);
                                    gm_b0_1 t81 = gm_f_write_hnel48u_sso7d0d((void *)NULL, cx, NULL, t76, &t80);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb12;
                            }
gm_lb14:;
                            {
                                uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                uint8_t t83 = (uint8_t)(t82 == ((uint8_t)2ULL));
                                if (!t83) {
                                    goto gm_lb15;
                                }
                                {
                                    memmove(((uint8_t *)&F.l16), (((uint8_t *)&F.l11) + 16), 48);
                                }
                                uint64_t t84 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 16) + 48));
                                gm_l17 = t84;
                                {
                                    void * t85 = (void *)((uint8_t *)&F.l2);
                                    void * t86 = gm_l0;
                                    gm_b16_8 t87 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t86, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l16)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t88 = gm_l17;
                                    gm_t3877pk7lv748 t89;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t89 + 0), t87);
                                    GM_ST(uint64_t, ((uint8_t *)&t89 + 16), t88);
                                    gm_b0_1 t90 = gm_f_write_otifoq9_sso7d0d((void *)NULL, cx, NULL, t85, &t89);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb12;
                            }
gm_lb15:;
                            {
                                uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                uint8_t t92 = (uint8_t)(t91 == ((uint8_t)3ULL));
                                if (!t92) {
                                    goto gm_lb16;
                                }
                                void * t93 = (void *)((uint8_t *)&F.l2);
                                gm_b0_1 t94 = gm_f_write_qsbquo0_sso7d0d((void *)NULL, cx, NULL, t93, GM_ZERO(gm_b0_1));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb12;
                            }
gm_lb16:;
                            {
                                uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                uint8_t t96 = (uint8_t)(t95 == ((uint8_t)4ULL));
                                if (!t96) {
                                    goto gm_lb17;
                                }
                                uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 16));
                                gm_l18 = t97;
                                void * t98 = (void *)((uint8_t *)&F.l2);
                                uint64_t t99 = gm_l18;
                                gm_t4ce0jd3tdro4 t100;
                                GM_ST(uint64_t, ((uint8_t *)&t100 + 0), t99);
                                gm_b0_1 t101 = gm_f_write_693n145_sso7d0d((void *)NULL, cx, NULL, t98, t100);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb12;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 81, 9);
                        }
gm_lb12:;
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 80, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t102 = gm_l10;
            uint64_t t103 = (uint64_t)((uint64_t)t102 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t103;
        }
    }
gm_lb7:;
    gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&t104));
    F.ret = t105;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_show_value_g919i5b(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_show_value_g919i5b F;
    void * gm_l0; /* d */
    uint32_t gm_l2; /* t */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    uint64_t gm_l4; /* bits */
    gm_t88rcucg1b7uk gm_l5; /* ty */
    unsigned __int128 gm_l6; /* bits */
    gm_t88rcucg1b7uk gm_l7; /* ty */
    gm_t88rcucg1b7uk gm_l8; /* ty */
    GM_STACK_CHECK(&F, 782u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l9;
    uint8_t gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    {
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)0ULL));
            if (!t12) {
                goto gm_lb2;
            }
            uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l2 = t13;
            uint32_t t14 = gm_l2;
            gm_t88rcucg1b7uk t15;
            GM_ST(uint32_t, ((uint8_t *)&t15 + 0), t14);
            gm_b16_8 t16 = gm_f_format_g1pn8gj((void *)NULL, cx, NULL, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_l9 = t17;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)1ULL));
            if (!t19) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 16));
            gm_l3 = t20;
            uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)a1) + 16) + 8));
            gm_l4 = t21;
            {
                void * t22 = gm_l0;
                void * t23 = GM_LD(void *, ((uint8_t *)t22));
                void * t24 = (void *)(((uint8_t *)t23) + 8);
                gm_t88rcucg1b7uk t25 = gm_l3;
                gm_f_kind_jcnt4hm((void *)&gm_l11, t24, GM_CONV(gm_csguankko4lmhd, t25));
            }
            {
                {
                    uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                    uint8_t t27 = (uint8_t)(t26 == ((uint8_t)3ULL));
                    if (!t27) {
                        goto gm_lb5;
                    }
                    gm_l10 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l10 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 57, 12);
            }
gm_lb4:;
            uint8_t t28 = gm_l10;
            if (t28) {
                uint64_t t29 = gm_l4;
                void * t30 = gm_l0;
                void * t31 = GM_LD(void *, ((uint8_t *)t30));
                gm_t88rcucg1b7uk t32 = gm_l3;
                gm_b16_8 t33 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t31, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tf1bjg81u0glv t34;
                GM_ST(uint64_t, ((uint8_t *)&t34 + 0), t29);
                GM_ST(gm_b16_8, ((uint8_t *)&t34 + 8), t33);
                gm_b16_8 t35 = gm_f_format_4u5pn9e((void *)NULL, cx, NULL, &t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
                F.ret = t36;
                goto gm_fret;
            }
            {
                uint64_t t37 = gm_l4;
                void * t38 = gm_l0;
                void * t39 = GM_LD(void *, ((uint8_t *)t38));
                gm_t88rcucg1b7uk t40 = gm_l3;
                gm_b16_8 t41 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t39, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tf1bjg81u0glv t42;
                GM_ST(uint64_t, ((uint8_t *)&t42 + 0), t37);
                GM_ST(gm_b16_8, ((uint8_t *)&t42 + 8), t41);
                gm_b16_8 t43 = gm_f_format_0sm7c7q((void *)NULL, cx, NULL, &t42);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
                gm_l9 = t44;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)2ULL));
            if (!t46) {
                goto gm_lb7;
            }
            gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 16));
            gm_l5 = t47;
            unsigned __int128 t48 = GM_LD(unsigned __int128, ((((uint8_t *)a1) + 16) + 16));
            gm_l6 = t48;
            unsigned __int128 t49 = gm_l6;
            void * t50 = gm_l0;
            void * t51 = GM_LD(void *, ((uint8_t *)t50));
            gm_t88rcucg1b7uk t52 = gm_l5;
            gm_b16_8 t53 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t51, t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tbksoa7ugg60j t54;
            GM_ST(unsigned __int128, ((uint8_t *)&t54 + 0), t49);
            GM_ST(gm_b16_8, ((uint8_t *)&t54 + 16), t53);
            gm_b16_8 t55 = gm_f_format_2hgrcac((void *)NULL, cx, NULL, &t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
            gm_l9 = t56;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)3ULL));
            if (!t58) {
                goto gm_lb8;
            }
            gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 16));
            gm_l7 = t59;
            void * t60 = gm_l0;
            void * t61 = GM_LD(void *, ((uint8_t *)t60));
            gm_t88rcucg1b7uk t62 = gm_l7;
            gm_b16_8 t63 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t61, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t64;
            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t63);
            gm_b16_8 t65 = gm_f_format_c243onv((void *)NULL, cx, NULL, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
            gm_l9 = t66;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)4ULL));
            if (!t68) {
                goto gm_lb9;
            }
            gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 16));
            gm_l8 = t69;
            void * t70 = gm_l0;
            void * t71 = GM_LD(void *, ((uint8_t *)t70));
            gm_t88rcucg1b7uk t72 = gm_l8;
            gm_b16_8 t73 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t71, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t74;
            GM_ST(gm_b16_8, ((uint8_t *)&t74 + 0), t73);
            gm_b16_8 t75 = gm_f_format_6qhthtg((void *)NULL, cx, NULL, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
            gm_l9 = t76;
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 54, 65);
    }
gm_lb1:;
    gm_b16_8 t77 = gm_l9;
    F.ret = t77;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_show_value_g919i5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_show_value_g919i5b F;
    void * gm_l0; /* d */
    uint32_t gm_l2; /* t */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    uint64_t gm_l4; /* bits */
    gm_t88rcucg1b7uk gm_l5; /* ty */
    unsigned __int128 gm_l6; /* bits */
    gm_t88rcucg1b7uk gm_l7; /* ty */
    gm_t88rcucg1b7uk gm_l8; /* ty */
    GM_STACK_CHECK(&F, 782u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l9;
    uint8_t gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    {
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)0ULL));
            if (!t12) {
                goto gm_lb2;
            }
            uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l2 = t13;
            uint32_t t14 = gm_l2;
            gm_t88rcucg1b7uk t15;
            GM_ST(uint32_t, ((uint8_t *)&t15 + 0), t14);
            gm_b16_8 t16 = gm_f_format_g1pn8gj_sso7d0d((void *)NULL, cx, NULL, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_l9 = t17;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)1ULL));
            if (!t19) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 16));
            gm_l3 = t20;
            uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)a1) + 16) + 8));
            gm_l4 = t21;
            {
                void * t22 = gm_l0;
                void * t23 = GM_LD(void *, ((uint8_t *)t22));
                void * t24 = (void *)(((uint8_t *)t23) + 8);
                gm_t88rcucg1b7uk t25 = gm_l3;
                gm_f_kind_jcnt4hm((void *)&gm_l11, t24, GM_CONV(gm_csguankko4lmhd, t25));
            }
            {
                {
                    uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                    uint8_t t27 = (uint8_t)(t26 == ((uint8_t)3ULL));
                    if (!t27) {
                        goto gm_lb5;
                    }
                    gm_l10 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l10 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 57, 12);
            }
gm_lb4:;
            uint8_t t28 = gm_l10;
            if (t28) {
                uint64_t t29 = gm_l4;
                void * t30 = gm_l0;
                void * t31 = GM_LD(void *, ((uint8_t *)t30));
                gm_t88rcucg1b7uk t32 = gm_l3;
                gm_b16_8 t33 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t31, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tf1bjg81u0glv t34;
                GM_ST(uint64_t, ((uint8_t *)&t34 + 0), t29);
                GM_ST(gm_b16_8, ((uint8_t *)&t34 + 8), t33);
                gm_b16_8 t35 = gm_f_format_4u5pn9e_sso7d0d((void *)NULL, cx, NULL, &t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
                F.ret = t36;
                goto gm_fret;
            }
            {
                uint64_t t37 = gm_l4;
                void * t38 = gm_l0;
                void * t39 = GM_LD(void *, ((uint8_t *)t38));
                gm_t88rcucg1b7uk t40 = gm_l3;
                gm_b16_8 t41 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t39, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tf1bjg81u0glv t42;
                GM_ST(uint64_t, ((uint8_t *)&t42 + 0), t37);
                GM_ST(gm_b16_8, ((uint8_t *)&t42 + 8), t41);
                gm_b16_8 t43 = gm_f_format_0sm7c7q_sso7d0d((void *)NULL, cx, NULL, &t42);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
                gm_l9 = t44;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)2ULL));
            if (!t46) {
                goto gm_lb7;
            }
            gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 16));
            gm_l5 = t47;
            unsigned __int128 t48 = GM_LD(unsigned __int128, ((((uint8_t *)a1) + 16) + 16));
            gm_l6 = t48;
            unsigned __int128 t49 = gm_l6;
            void * t50 = gm_l0;
            void * t51 = GM_LD(void *, ((uint8_t *)t50));
            gm_t88rcucg1b7uk t52 = gm_l5;
            gm_b16_8 t53 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t51, t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tbksoa7ugg60j t54;
            GM_ST(unsigned __int128, ((uint8_t *)&t54 + 0), t49);
            GM_ST(gm_b16_8, ((uint8_t *)&t54 + 16), t53);
            gm_b16_8 t55 = gm_f_format_2hgrcac_sso7d0d((void *)NULL, cx, NULL, &t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
            gm_l9 = t56;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)3ULL));
            if (!t58) {
                goto gm_lb8;
            }
            gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 16));
            gm_l7 = t59;
            void * t60 = gm_l0;
            void * t61 = GM_LD(void *, ((uint8_t *)t60));
            gm_t88rcucg1b7uk t62 = gm_l7;
            gm_b16_8 t63 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t61, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t64;
            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t63);
            gm_b16_8 t65 = gm_f_format_c243onv_sso7d0d((void *)NULL, cx, NULL, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
            gm_l9 = t66;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)4ULL));
            if (!t68) {
                goto gm_lb9;
            }
            gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 16));
            gm_l8 = t69;
            void * t70 = gm_l0;
            void * t71 = GM_LD(void *, ((uint8_t *)t70));
            gm_t88rcucg1b7uk t72 = gm_l8;
            gm_b16_8 t73 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t71, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t74;
            GM_ST(gm_b16_8, ((uint8_t *)&t74 + 0), t73);
            gm_b16_8 t75 = gm_f_format_6qhthtg_sso7d0d((void *)NULL, cx, NULL, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
            gm_l9 = t76;
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 54, 65);
    }
gm_lb1:;
    gm_b16_8 t77 = gm_l9;
    F.ret = t77;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_values_be05laq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_show_values_be05laq F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* vs */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 305u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t7;
    gm_f_list_epvducg((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t7;
    gm_b16_8 t8 = gm_l1;
    gm_l3 = t8;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l4;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t14 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t12) + (uintptr_t)t14 * 48), 48);
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l2);
                            void * t16 = gm_l0;
                            gm_b16_8 t17 = gm_f_show_value_g919i5b((void *)NULL, cx, NULL, t16, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l5)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t18 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t15, t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 67, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l4;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t20;
        }
    }
gm_lb1:;
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sg5gdnrith2i6));
    GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(2));
    gm_b16_8 t24 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_values_be05laq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_show_values_be05laq F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* vs */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 305u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t7;
    gm_f_list_epvducg_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t7;
    gm_b16_8 t8 = gm_l1;
    gm_l3 = t8;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l4;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t14 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t12) + (uintptr_t)t14 * 48), 48);
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l2);
                            void * t16 = gm_l0;
                            gm_b16_8 t17 = gm_f_show_value_g919i5b_sso7d0d((void *)NULL, cx, NULL, t16, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l5)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t18 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t15, t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 67, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l4;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t20;
        }
    }
gm_lb1:;
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sg5gdnrith2i6));
    GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(2));
    gm_b16_8 t24 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_target_text_jvnuvio(void *env, gm_node *cx, gm_node *inst, gm_te9hrk0u35rev a0) {
    struct gm_fr_target_text_jvnuvio F;
    gm_te9hrk0u35rev gm_l0; /* t */
    uint32_t gm_l1; /* levels */
    uint32_t gm_l2; /* label */
    GM_STACK_CHECK(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l3;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)0ULL));
            if (!t6) {
                goto gm_lb2;
            }
            uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
            gm_l1 = t7;
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)&gm_l0) + 4) + 4));
            gm_l2 = t8;
            uint32_t t9 = gm_l1;
            uint32_t t10 = gm_l2;
            gm_tcc1rq4n1avb2 t11;
            GM_ST(uint32_t, ((uint8_t *)&t11 + 0), t9);
            GM_ST(uint32_t, ((uint8_t *)&t11 + 4), t10);
            gm_b16_8 t12 = gm_f_format_r0d2n0q((void *)NULL, cx, NULL, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
            gm_l3 = t13;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)1ULL));
            if (!t15) {
                goto gm_lb3;
            }
            gm_b16_8 t16;
            GM_ST(void *, (uint8_t *)&t16, (void *)(gm_svqimbi3brgsl));
            GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(15));
            gm_l3 = t16;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 219, 59);
    }
gm_lb1:;
    gm_b16_8 t17 = gm_l3;
    F.ret = t17;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_target_text_jvnuvio_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_te9hrk0u35rev a0) {
    struct gm_fr_target_text_jvnuvio F;
    gm_te9hrk0u35rev gm_l0; /* t */
    uint32_t gm_l1; /* levels */
    uint32_t gm_l2; /* label */
    GM_STACK_CHECK(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l3;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)0ULL));
            if (!t6) {
                goto gm_lb2;
            }
            uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
            gm_l1 = t7;
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)&gm_l0) + 4) + 4));
            gm_l2 = t8;
            uint32_t t9 = gm_l1;
            uint32_t t10 = gm_l2;
            gm_tcc1rq4n1avb2 t11;
            GM_ST(uint32_t, ((uint8_t *)&t11 + 0), t9);
            GM_ST(uint32_t, ((uint8_t *)&t11 + 4), t10);
            gm_b16_8 t12 = gm_f_format_r0d2n0q_sso7d0d((void *)NULL, cx, NULL, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
            gm_l3 = t13;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)1ULL));
            if (!t15) {
                goto gm_lb3;
            }
            gm_b16_8 t16;
            GM_ST(void *, (uint8_t *)&t16, (void *)(gm_svqimbi3brgsl));
            GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(15));
            gm_l3 = t16;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 219, 59);
    }
gm_lb1:;
    gm_b16_8 t17 = gm_l3;
    F.ret = t17;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_tir_kind_fqqhk25(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tir_kind_fqqhk25 F;
    void * gm_l0; /* e */
    GM_STACK_CHECK_SHALLOW(&F, 682u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    {
        void * t86 = gm_l0;
        {
            {
                {
                    {
                        {
                            uint8_t t87 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t88 = (uint8_t)(t87 == ((uint8_t)0ULL));
                            if (!t88) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)1ULL));
                            if (!t90) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t91 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t92 = (uint8_t)(t91 == ((uint8_t)2ULL));
                            if (!t92) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        {
                            uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t94 = (uint8_t)(t93 == ((uint8_t)3ULL));
                            if (!t94) {
                                goto gm_lb7;
                            }
                            goto gm_lb3;
                        }
gm_lb7:;
                        {
                            uint8_t t95 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)6ULL));
                            if (!t96) {
                                goto gm_lb8;
                            }
                            goto gm_lb3;
                        }
gm_lb8:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    gm_b16_8 t97;
                    GM_ST(void *, (uint8_t *)&t97, (void *)(gm_svklio0qebpog));
                    GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(8));
                    gm_l1 = t97;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    {
                        {
                            uint8_t t98 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t99 = (uint8_t)(t98 == ((uint8_t)4ULL));
                            if (!t99) {
                                goto gm_lb11;
                            }
                            goto gm_lb10;
                        }
gm_lb11:;
                        {
                            uint8_t t100 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)5ULL));
                            if (!t101) {
                                goto gm_lb12;
                            }
                            goto gm_lb10;
                        }
gm_lb12:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_b16_8 t102;
                    GM_ST(void *, (uint8_t *)&t102, (void *)(gm_s0iqiubfm7e7e));
                    GM_ST(uintptr_t, (uint8_t *)&t102 + 8, (uintptr_t)(6));
                    gm_l1 = t102;
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t103 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t104 = (uint8_t)(t103 == ((uint8_t)7ULL));
                    if (!t104) {
                        goto gm_lb13;
                    }
                    gm_b16_8 t105;
                    GM_ST(void *, (uint8_t *)&t105, (void *)(gm_sr899mamktpvo));
                    GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(6));
                    gm_l1 = t105;
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    {
                        {
                            uint8_t t106 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t107 = (uint8_t)(t106 == ((uint8_t)8ULL));
                            if (!t107) {
                                goto gm_lb16;
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                        {
                            uint8_t t108 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t109 = (uint8_t)(t108 == ((uint8_t)9ULL));
                            if (!t109) {
                                goto gm_lb17;
                            }
                            goto gm_lb15;
                        }
gm_lb17:;
                        {
                            uint8_t t110 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t111 = (uint8_t)(t110 == ((uint8_t)10ULL));
                            if (!t111) {
                                goto gm_lb18;
                            }
                            goto gm_lb15;
                        }
gm_lb18:;
                        {
                            uint8_t t112 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)11ULL));
                            if (!t113) {
                                goto gm_lb19;
                            }
                            goto gm_lb15;
                        }
gm_lb19:;
                        {
                            uint8_t t114 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)12ULL));
                            if (!t115) {
                                goto gm_lb20;
                            }
                            goto gm_lb15;
                        }
gm_lb20:;
                        {
                            uint8_t t116 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t117 = (uint8_t)(t116 == ((uint8_t)13ULL));
                            if (!t117) {
                                goto gm_lb21;
                            }
                            goto gm_lb15;
                        }
gm_lb21:;
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_b16_8 t118;
                    GM_ST(void *, (uint8_t *)&t118, (void *)(gm_sumto7rdk1m48));
                    GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(7));
                    gm_l1 = t118;
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t119 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t120 = (uint8_t)(t119 == ((uint8_t)14ULL));
                    if (!t120) {
                        goto gm_lb22;
                    }
                    gm_b16_8 t121;
                    GM_ST(void *, (uint8_t *)&t121, (void *)(gm_stugmrojdno85));
                    GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(5));
                    gm_l1 = t121;
                    goto gm_lb1;
                }
gm_lb22:;
                {
                    {
                        {
                            uint8_t t122 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t123 = (uint8_t)(t122 == ((uint8_t)15ULL));
                            if (!t123) {
                                goto gm_lb25;
                            }
                            goto gm_lb24;
                        }
gm_lb25:;
                        {
                            uint8_t t124 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t125 = (uint8_t)(t124 == ((uint8_t)16ULL));
                            if (!t125) {
                                goto gm_lb26;
                            }
                            goto gm_lb24;
                        }
gm_lb26:;
                        {
                            uint8_t t126 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t127 = (uint8_t)(t126 == ((uint8_t)17ULL));
                            if (!t127) {
                                goto gm_lb27;
                            }
                            goto gm_lb24;
                        }
gm_lb27:;
                        {
                            uint8_t t128 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t129 = (uint8_t)(t128 == ((uint8_t)18ULL));
                            if (!t129) {
                                goto gm_lb28;
                            }
                            goto gm_lb24;
                        }
gm_lb28:;
                        {
                            uint8_t t130 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t131 = (uint8_t)(t130 == ((uint8_t)19ULL));
                            if (!t131) {
                                goto gm_lb29;
                            }
                            goto gm_lb24;
                        }
gm_lb29:;
                        {
                            uint8_t t132 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t133 = (uint8_t)(t132 == ((uint8_t)20ULL));
                            if (!t133) {
                                goto gm_lb30;
                            }
                            goto gm_lb24;
                        }
gm_lb30:;
                        goto gm_lb23;
                    }
gm_lb24:;
                    gm_b16_8 t134;
                    GM_ST(void *, (uint8_t *)&t134, (void *)(gm_s6m88j5u3flig));
                    GM_ST(uintptr_t, (uint8_t *)&t134 + 8, (uintptr_t)(5));
                    gm_l1 = t134;
                    goto gm_lb1;
                }
gm_lb23:;
                {
                    uint8_t t135 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t136 = (uint8_t)(t135 == ((uint8_t)21ULL));
                    if (!t136) {
                        goto gm_lb31;
                    }
                    gm_b16_8 t137;
                    GM_ST(void *, (uint8_t *)&t137, (void *)(gm_ss496b65r9omj));
                    GM_ST(uintptr_t, (uint8_t *)&t137 + 8, (uintptr_t)(5));
                    gm_l1 = t137;
                    goto gm_lb1;
                }
gm_lb31:;
                {
                    {
                        {
                            uint8_t t138 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t139 = (uint8_t)(t138 == ((uint8_t)22ULL));
                            if (!t139) {
                                goto gm_lb34;
                            }
                            goto gm_lb33;
                        }
gm_lb34:;
                        {
                            uint8_t t140 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t141 = (uint8_t)(t140 == ((uint8_t)23ULL));
                            if (!t141) {
                                goto gm_lb35;
                            }
                            goto gm_lb33;
                        }
gm_lb35:;
                        goto gm_lb32;
                    }
gm_lb33:;
                    gm_b16_8 t142;
                    GM_ST(void *, (uint8_t *)&t142, (void *)(gm_sepq106jdsjea));
                    GM_ST(uintptr_t, (uint8_t *)&t142 + 8, (uintptr_t)(10));
                    gm_l1 = t142;
                    goto gm_lb1;
                }
gm_lb32:;
                {
                    {
                        {
                            uint8_t t143 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t144 = (uint8_t)(t143 == ((uint8_t)24ULL));
                            if (!t144) {
                                goto gm_lb38;
                            }
                            goto gm_lb37;
                        }
gm_lb38:;
                        {
                            uint8_t t145 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t146 = (uint8_t)(t145 == ((uint8_t)25ULL));
                            if (!t146) {
                                goto gm_lb39;
                            }
                            goto gm_lb37;
                        }
gm_lb39:;
                        {
                            uint8_t t147 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t148 = (uint8_t)(t147 == ((uint8_t)26ULL));
                            if (!t148) {
                                goto gm_lb40;
                            }
                            goto gm_lb37;
                        }
gm_lb40:;
                        goto gm_lb36;
                    }
gm_lb37:;
                    gm_b16_8 t149;
                    GM_ST(void *, (uint8_t *)&t149, (void *)(gm_sukutl224cgkm));
                    GM_ST(uintptr_t, (uint8_t *)&t149 + 8, (uintptr_t)(7));
                    gm_l1 = t149;
                    goto gm_lb1;
                }
gm_lb36:;
            }
            {
                {
                    {
                        {
                            uint8_t t150 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t151 = (uint8_t)(t150 == ((uint8_t)27ULL));
                            if (!t151) {
                                goto gm_lb43;
                            }
                            goto gm_lb42;
                        }
gm_lb43:;
                        {
                            uint8_t t152 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t153 = (uint8_t)(t152 == ((uint8_t)28ULL));
                            if (!t153) {
                                goto gm_lb44;
                            }
                            goto gm_lb42;
                        }
gm_lb44:;
                        {
                            uint8_t t154 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t155 = (uint8_t)(t154 == ((uint8_t)29ULL));
                            if (!t155) {
                                goto gm_lb45;
                            }
                            goto gm_lb42;
                        }
gm_lb45:;
                        goto gm_lb41;
                    }
gm_lb42:;
                    gm_b16_8 t156;
                    GM_ST(void *, (uint8_t *)&t156, (void *)(gm_snq87gidv4aub));
                    GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(8));
                    gm_l1 = t156;
                    goto gm_lb1;
                }
gm_lb41:;
                {
                    {
                        {
                            uint8_t t157 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t158 = (uint8_t)(t157 == ((uint8_t)30ULL));
                            if (!t158) {
                                goto gm_lb48;
                            }
                            goto gm_lb47;
                        }
gm_lb48:;
                        {
                            uint8_t t159 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t160 = (uint8_t)(t159 == ((uint8_t)31ULL));
                            if (!t160) {
                                goto gm_lb49;
                            }
                            goto gm_lb47;
                        }
gm_lb49:;
                        {
                            uint8_t t161 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t162 = (uint8_t)(t161 == ((uint8_t)32ULL));
                            if (!t162) {
                                goto gm_lb50;
                            }
                            goto gm_lb47;
                        }
gm_lb50:;
                        {
                            uint8_t t163 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t164 = (uint8_t)(t163 == ((uint8_t)44ULL));
                            if (!t164) {
                                goto gm_lb51;
                            }
                            goto gm_lb47;
                        }
gm_lb51:;
                        {
                            uint8_t t165 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t166 = (uint8_t)(t165 == ((uint8_t)46ULL));
                            if (!t166) {
                                goto gm_lb52;
                            }
                            goto gm_lb47;
                        }
gm_lb52:;
                        goto gm_lb46;
                    }
gm_lb47:;
                    gm_b16_8 t167;
                    GM_ST(void *, (uint8_t *)&t167, (void *)(gm_skpna6jsqumoc));
                    GM_ST(uintptr_t, (uint8_t *)&t167 + 8, (uintptr_t)(8));
                    gm_l1 = t167;
                    goto gm_lb1;
                }
gm_lb46:;
                {
                    uint8_t t168 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t169 = (uint8_t)(t168 == ((uint8_t)33ULL));
                    if (!t169) {
                        goto gm_lb53;
                    }
                    gm_b16_8 t170;
                    GM_ST(void *, (uint8_t *)&t170, (void *)(gm_s1r58jmps9mcc));
                    GM_ST(uintptr_t, (uint8_t *)&t170 + 8, (uintptr_t)(6));
                    gm_l1 = t170;
                    goto gm_lb1;
                }
gm_lb53:;
                {
                    uint8_t t171 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t172 = (uint8_t)(t171 == ((uint8_t)34ULL));
                    if (!t172) {
                        goto gm_lb54;
                    }
                    gm_b16_8 t173;
                    GM_ST(void *, (uint8_t *)&t173, (void *)(gm_sr249jcbafdbm));
                    GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(7));
                    gm_l1 = t173;
                    goto gm_lb1;
                }
gm_lb54:;
                {
                    uint8_t t174 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t175 = (uint8_t)(t174 == ((uint8_t)35ULL));
                    if (!t175) {
                        goto gm_lb55;
                    }
                    gm_b16_8 t176;
                    GM_ST(void *, (uint8_t *)&t176, (void *)(gm_spbv5h8c0ukao));
                    GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(4));
                    gm_l1 = t176;
                    goto gm_lb1;
                }
gm_lb55:;
                {
                    {
                        {
                            uint8_t t177 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t178 = (uint8_t)(t177 == ((uint8_t)36ULL));
                            if (!t178) {
                                goto gm_lb58;
                            }
                            goto gm_lb57;
                        }
gm_lb58:;
                        {
                            uint8_t t179 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t180 = (uint8_t)(t179 == ((uint8_t)37ULL));
                            if (!t180) {
                                goto gm_lb59;
                            }
                            goto gm_lb57;
                        }
gm_lb59:;
                        {
                            uint8_t t181 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t182 = (uint8_t)(t181 == ((uint8_t)38ULL));
                            if (!t182) {
                                goto gm_lb60;
                            }
                            goto gm_lb57;
                        }
gm_lb60:;
                        {
                            uint8_t t183 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t184 = (uint8_t)(t183 == ((uint8_t)39ULL));
                            if (!t184) {
                                goto gm_lb61;
                            }
                            goto gm_lb57;
                        }
gm_lb61:;
                        {
                            uint8_t t185 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t186 = (uint8_t)(t185 == ((uint8_t)40ULL));
                            if (!t186) {
                                goto gm_lb62;
                            }
                            goto gm_lb57;
                        }
gm_lb62:;
                        goto gm_lb56;
                    }
gm_lb57:;
                    gm_b16_8 t187;
                    GM_ST(void *, (uint8_t *)&t187, (void *)(gm_scobpbsitcahe));
                    GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(9));
                    gm_l1 = t187;
                    goto gm_lb1;
                }
gm_lb56:;
            }
            {
                {
                    uint8_t t188 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t189 = (uint8_t)(t188 == ((uint8_t)41ULL));
                    if (!t189) {
                        goto gm_lb63;
                    }
                    gm_b16_8 t190;
                    GM_ST(void *, (uint8_t *)&t190, (void *)(gm_s0mm4r75od12l));
                    GM_ST(uintptr_t, (uint8_t *)&t190 + 8, (uintptr_t)(6));
                    gm_l1 = t190;
                    goto gm_lb1;
                }
gm_lb63:;
                {
                    uint8_t t191 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t192 = (uint8_t)(t191 == ((uint8_t)42ULL));
                    if (!t192) {
                        goto gm_lb64;
                    }
                    gm_b16_8 t193;
                    GM_ST(void *, (uint8_t *)&t193, (void *)(gm_s9es2tos1bhfp));
                    GM_ST(uintptr_t, (uint8_t *)&t193 + 8, (uintptr_t)(4));
                    gm_l1 = t193;
                    goto gm_lb1;
                }
gm_lb64:;
                {
                    uint8_t t194 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t195 = (uint8_t)(t194 == ((uint8_t)43ULL));
                    if (!t195) {
                        goto gm_lb65;
                    }
                    gm_b16_8 t196;
                    GM_ST(void *, (uint8_t *)&t196, (void *)(gm_s4fd35uidvgkn));
                    GM_ST(uintptr_t, (uint8_t *)&t196 + 8, (uintptr_t)(3));
                    gm_l1 = t196;
                    goto gm_lb1;
                }
gm_lb65:;
                {
                    uint8_t t197 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t198 = (uint8_t)(t197 == ((uint8_t)45ULL));
                    if (!t198) {
                        goto gm_lb66;
                    }
                    gm_b16_8 t199;
                    GM_ST(void *, (uint8_t *)&t199, (void *)(gm_s8m5q4i8uoe5j));
                    GM_ST(uintptr_t, (uint8_t *)&t199 + 8, (uintptr_t)(5));
                    gm_l1 = t199;
                    goto gm_lb1;
                }
gm_lb66:;
                {
                    uint8_t t200 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t201 = (uint8_t)(t200 == ((uint8_t)47ULL));
                    if (!t201) {
                        goto gm_lb67;
                    }
                    gm_b16_8 t202;
                    GM_ST(void *, (uint8_t *)&t202, (void *)(gm_s688e8m4pgcda));
                    GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(5));
                    gm_l1 = t202;
                    goto gm_lb1;
                }
gm_lb67:;
                {
                    uint8_t t203 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t204 = (uint8_t)(t203 == ((uint8_t)48ULL));
                    if (!t204) {
                        goto gm_lb68;
                    }
                    gm_b16_8 t205;
                    GM_ST(void *, (uint8_t *)&t205, (void *)(gm_sl9nvct67or45));
                    GM_ST(uintptr_t, (uint8_t *)&t205 + 8, (uintptr_t)(2));
                    gm_l1 = t205;
                    goto gm_lb1;
                }
gm_lb68:;
                {
                    uint8_t t206 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t207 = (uint8_t)(t206 == ((uint8_t)49ULL));
                    if (!t207) {
                        goto gm_lb69;
                    }
                    gm_b16_8 t208;
                    GM_ST(void *, (uint8_t *)&t208, (void *)(gm_s3gftv3r0boaq));
                    GM_ST(uintptr_t, (uint8_t *)&t208 + 8, (uintptr_t)(4));
                    gm_l1 = t208;
                    goto gm_lb1;
                }
gm_lb69:;
                {
                    uint8_t t209 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t210 = (uint8_t)(t209 == ((uint8_t)50ULL));
                    if (!t210) {
                        goto gm_lb70;
                    }
                    gm_b16_8 t211;
                    GM_ST(void *, (uint8_t *)&t211, (void *)(gm_s8av3ru5o85v4));
                    GM_ST(uintptr_t, (uint8_t *)&t211 + 8, (uintptr_t)(5));
                    gm_l1 = t211;
                    goto gm_lb1;
                }
gm_lb70:;
                {
                    uint8_t t212 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t213 = (uint8_t)(t212 == ((uint8_t)51ULL));
                    if (!t213) {
                        goto gm_lb71;
                    }
                    gm_b16_8 t214;
                    GM_ST(void *, (uint8_t *)&t214, (void *)(gm_sr31o7m0aohvd));
                    GM_ST(uintptr_t, (uint8_t *)&t214 + 8, (uintptr_t)(8));
                    gm_l1 = t214;
                    goto gm_lb1;
                }
gm_lb71:;
                {
                    uint8_t t215 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t216 = (uint8_t)(t215 == ((uint8_t)52ULL));
                    if (!t216) {
                        goto gm_lb72;
                    }
                    gm_b16_8 t217;
                    GM_ST(void *, (uint8_t *)&t217, (void *)(gm_s277jq8ulrihr));
                    GM_ST(uintptr_t, (uint8_t *)&t217 + 8, (uintptr_t)(6));
                    gm_l1 = t217;
                    goto gm_lb1;
                }
gm_lb72:;
                {
                    uint8_t t218 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t219 = (uint8_t)(t218 == ((uint8_t)53ULL));
                    if (!t219) {
                        goto gm_lb73;
                    }
                    gm_b16_8 t220;
                    GM_ST(void *, (uint8_t *)&t220, (void *)(gm_sinmpfqtbo9in));
                    GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(4));
                    gm_l1 = t220;
                    goto gm_lb1;
                }
gm_lb73:;
            }
            {
                {
                    {
                        {
                            uint8_t t221 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t222 = (uint8_t)(t221 == ((uint8_t)54ULL));
                            if (!t222) {
                                goto gm_lb76;
                            }
                            goto gm_lb75;
                        }
gm_lb76:;
                        {
                            uint8_t t223 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t224 = (uint8_t)(t223 == ((uint8_t)55ULL));
                            if (!t224) {
                                goto gm_lb77;
                            }
                            goto gm_lb75;
                        }
gm_lb77:;
                        goto gm_lb74;
                    }
gm_lb75:;
                    gm_b16_8 t225;
                    GM_ST(void *, (uint8_t *)&t225, (void *)(gm_sq2er1b8canor));
                    GM_ST(uintptr_t, (uint8_t *)&t225 + 8, (uintptr_t)(12));
                    gm_l1 = t225;
                    goto gm_lb1;
                }
gm_lb74:;
                {
                    {
                        {
                            uint8_t t226 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t227 = (uint8_t)(t226 == ((uint8_t)56ULL));
                            if (!t227) {
                                goto gm_lb80;
                            }
                            goto gm_lb79;
                        }
gm_lb80:;
                        {
                            uint8_t t228 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t229 = (uint8_t)(t228 == ((uint8_t)57ULL));
                            if (!t229) {
                                goto gm_lb81;
                            }
                            goto gm_lb79;
                        }
gm_lb81:;
                        {
                            uint8_t t230 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                            uint8_t t231 = (uint8_t)(t230 == ((uint8_t)58ULL));
                            if (!t231) {
                                goto gm_lb82;
                            }
                            goto gm_lb79;
                        }
gm_lb82:;
                        goto gm_lb78;
                    }
gm_lb79:;
                    gm_b16_8 t232;
                    GM_ST(void *, (uint8_t *)&t232, (void *)(gm_sm7hp6cgh4jle));
                    GM_ST(uintptr_t, (uint8_t *)&t232 + 8, (uintptr_t)(5));
                    gm_l1 = t232;
                    goto gm_lb1;
                }
gm_lb78:;
                {
                    uint8_t t233 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t234 = (uint8_t)(t233 == ((uint8_t)59ULL));
                    if (!t234) {
                        goto gm_lb83;
                    }
                    gm_b16_8 t235;
                    GM_ST(void *, (uint8_t *)&t235, (void *)(gm_sqes10usq4q5e));
                    GM_ST(uintptr_t, (uint8_t *)&t235 + 8, (uintptr_t)(3));
                    gm_l1 = t235;
                    goto gm_lb1;
                }
gm_lb83:;
                {
                    uint8_t t236 = GM_LD(uint8_t, ((((uint8_t *)t86) + 8) + 0));
                    uint8_t t237 = (uint8_t)(t236 == ((uint8_t)60ULL));
                    if (!t237) {
                        goto gm_lb84;
                    }
                    gm_b16_8 t238;
                    GM_ST(void *, (uint8_t *)&t238, (void *)(gm_srri8c6al1v1g));
                    GM_ST(uintptr_t, (uint8_t *)&t238 + 8, (uintptr_t)(4));
                    gm_l1 = t238;
                    goto gm_lb1;
                }
gm_lb84:;
                gm_trap("no match arm matched the scrutinee", gm_src8gllqrkopso0, 235, 45);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t239 = gm_l1;
        F.ret = t239;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
