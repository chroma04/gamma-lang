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
typedef struct { uint8_t a[8]; } gm_t2doi72kmmlil;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; } gm_tkpb4kplftgaa;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { uint64_t f0; uint64_t f1; gm_t2lqu8jsj511d f2; uint64_t f3; uint64_t f4; } gm_t1hfnlc9mhrjq;
_Static_assert(sizeof(gm_t2doi72kmmlil) == 8 && _Alignof(gm_t2doi72kmmlil) == 1 && offsetof(gm_t2doi72kmmlil, a) == 0, "layout of `[8]u8`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_t617vr72bd7b3;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(u64, u64, u64, u64)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_ttovhfee8mf28 f0; uint8_t f1; uint8_t pe[3]; } gm_tg5lql6itufk7;
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; } gm_tgbgti82mf879;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { uint64_t f0; uint64_t f1; gm_t9qkh0rsooc8d f2; uint8_t f3; uint8_t pe[6]; } gm_tilak255t5m34;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tkpb4kplftgaa) == 24 && _Alignof(gm_tkpb4kplftgaa) == 8 && offsetof(gm_tkpb4kplftgaa, f0) == 0 && offsetof(gm_tkpb4kplftgaa, f1) == 8 && offsetof(gm_tkpb4kplftgaa, f2) == 16, "layout of `(u64, u64, u64)`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(u8, u32)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; uint8_t v1; } f1; } gm_t1ec8br9ddkav;
_Static_assert(sizeof(gm_t1hfnlc9mhrjq) == 48 && _Alignof(gm_t1hfnlc9mhrjq) == 8 && offsetof(gm_t1hfnlc9mhrjq, f0) == 0 && offsetof(gm_t1hfnlc9mhrjq, f1) == 8 && offsetof(gm_t1hfnlc9mhrjq, f2) == 16 && offsetof(gm_t1hfnlc9mhrjq, f3) == 32 && offsetof(gm_t1hfnlc9mhrjq, f4) == 40, "layout of `AllocTag`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t617vr72bd7b3) == 16 && _Alignof(gm_t617vr72bd7b3) == 8 && offsetof(gm_t617vr72bd7b3, f0) == 0 && offsetof(gm_t617vr72bd7b3, f1) == 8, "layout of `DirEntry`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; } f1; } gm_tcfa6l7reoosn;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; gm_b16_8 v1; } f1; } gm_td0ept12e7q8b;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tg5lql6itufk7) == 12 && _Alignof(gm_tg5lql6itufk7) == 4 && offsetof(gm_tg5lql6itufk7, f0) == 0 && offsetof(gm_tg5lql6itufk7, f1) == 8, "layout of `?(signed: bool, bits: u32)`");
_Static_assert(sizeof(gm_tgbgti82mf879) == 32 && _Alignof(gm_tgbgti82mf879) == 8 && offsetof(gm_tgbgti82mf879, f0) == 0 && offsetof(gm_tgbgti82mf879, f1) == 16 && offsetof(gm_tgbgti82mf879, f2) == 24, "layout of `PayloadUnion`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tilak255t5m34) == 24 && _Alignof(gm_tilak255t5m34) == 8 && offsetof(gm_tilak255t5m34, f0) == 0 && offsetof(gm_tilak255t5m34, f1) == 8 && offsetof(gm_tilak255t5m34, f2) == 16 && offsetof(gm_tilak255t5m34, f3) == 17, "layout of `(base: u64, size: u64, kind: AllocKind, live: bool)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
typedef struct { gm_t1hfnlc9mhrjq f0; uint8_t f1; uint8_t pe[7]; } gm_tm7c53s68971m;
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2lqu8jsj511d v0; gm_t617vr72bd7b3 v1; gm_t66j1im9ip128 v2; gm_t2lqu8jsj511d v3; uint64_t v4; gm_t617vr72bd7b3 v5; } f1; } gm_tpekhfs32op0f;
typedef struct { gm_tilak255t5m34 f0; uint8_t f1; uint8_t pe[7]; } gm_tqvpud5umqqp1;
typedef struct { uint64_t f0; gm_t1hfnlc9mhrjq f1; } gm_tsas49ltfdo6o;
_Static_assert(sizeof(gm_t1ec8br9ddkav) == 32 && _Alignof(gm_t1ec8br9ddkav) == 8 && offsetof(gm_t1ec8br9ddkav, f0) == 0 && offsetof(gm_t1ec8br9ddkav, f1) == 8, "layout of `Flow!bool`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tpekhfs32op0f v0; uint64_t v1; } f1; } gm_t3j6egd6cfnk5;
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tpekhfs32op0f v0; gm_b16_8 v1; } f1; } gm_t934k1j7u70ct;
_Static_assert(sizeof(gm_tcfa6l7reoosn) == 32 && _Alignof(gm_tcfa6l7reoosn) == 8 && offsetof(gm_tcfa6l7reoosn, f0) == 0 && offsetof(gm_tcfa6l7reoosn, f1) == 8, "layout of `Flow!()`");
_Static_assert(sizeof(gm_td0ept12e7q8b) == 32 && _Alignof(gm_td0ept12e7q8b) == 8 && offsetof(gm_td0ept12e7q8b, f0) == 0 && offsetof(gm_td0ept12e7q8b, f1) == 8, "layout of `Flow!string`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tpekhfs32op0f v0; } f1; } gm_tgfdnufetdnfc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tm7c53s68971m) == 56 && _Alignof(gm_tm7c53s68971m) == 8 && offsetof(gm_tm7c53s68971m, f0) == 0 && offsetof(gm_tm7c53s68971m, f1) == 48, "layout of `?AllocTag`");
_Static_assert(sizeof(gm_tpekhfs32op0f) == 40 && _Alignof(gm_tpekhfs32op0f) == 8 && offsetof(gm_tpekhfs32op0f, f0) == 0 && offsetof(gm_tpekhfs32op0f, f1) == 8, "layout of `MemError`");
_Static_assert(sizeof(gm_tqvpud5umqqp1) == 32 && _Alignof(gm_tqvpud5umqqp1) == 8 && offsetof(gm_tqvpud5umqqp1, f0) == 0 && offsetof(gm_tqvpud5umqqp1, f1) == 24, "layout of `?(base: u64, size: u64, kind: AllocKind, live: bool)`");
_Static_assert(sizeof(gm_tsas49ltfdo6o) == 56 && _Alignof(gm_tsas49ltfdo6o) == 8 && offsetof(gm_tsas49ltfdo6o, f0) == 0 && offsetof(gm_tsas49ltfdo6o, f1) == 8, "layout of `Slot(u64, AllocTag)`");
_Static_assert(sizeof(gm_t3j6egd6cfnk5) == 48 && _Alignof(gm_t3j6egd6cfnk5) == 8 && offsetof(gm_t3j6egd6cfnk5, f0) == 0 && offsetof(gm_t3j6egd6cfnk5, f1) == 8, "layout of `MemError!u64`");
_Static_assert(sizeof(gm_t934k1j7u70ct) == 48 && _Alignof(gm_t934k1j7u70ct) == 8 && offsetof(gm_t934k1j7u70ct, f0) == 0 && offsetof(gm_t934k1j7u70ct, f1) == 8, "layout of `MemError![]u8`");
_Static_assert(sizeof(gm_tgfdnufetdnfc) == 48 && _Alignof(gm_tgfdnufetdnfc) == 8 && offsetof(gm_tgfdnufetdnfc, f0) == 0 && offsetof(gm_tgfdnufetdnfc, f1) == 8, "layout of `MemError!()`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
struct gm_fr_align_15fjgq1 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_aligned_q6sor4h {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_copy_from_f7j6p05 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_7crpn4t {
    gm_frame h;
    gm_t1hfnlc9mhrjq l2; /* default */
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_fast_23em7sv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_hashed_7ulp0g9 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_b1hf3tu_58 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_format_37g0gks {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bv13gdl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e7344u2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jc3ftg7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p0ej7hu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_u3ioj90 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_unbcnc5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_int_pg7p4gc {
    gm_frame h;
    unsigned __int128 ret;
};
struct gm_fr_get_u64_tgpb2vh {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_it449q3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_key_eq_l22e6mq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_hebjkbg {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_htv6093 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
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
struct gm_fr_memory_builtin_9s47dk8 {
    gm_frame h;
    gm_t1hfnlc9mhrjq l22; /* tag */
    gm_tpekhfs32op0f l39; /* e */
    gm_tpekhfs32op0f l42; /* e */
    gm_tpekhfs32op0f l45; /* e */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_ptr_of_b77b4c9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_put_64ej4om {
    gm_frame h;
    gm_t1hfnlc9mhrjq l2; /* v */
    gm_b0_1 ret;
};
struct gm_fr_put_ptr_188p3mm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_u64_irp77r2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rd_word_8flcq6o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_read_u6r4vns {
    gm_frame h;
    gm_t934k1j7u70ct ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_tag_site_msl07u1 {
    gm_frame h;
    gm_tpekhfs32op0f l5; /* e */
    gm_td0ept12e7q8b ret;
};
struct gm_fr_tmp_8k6u9c9 {
    gm_frame h;
    gm_b16_8 ret;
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
struct gm_fr_wr_word_npte9fs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_view_pebit6h {
    gm_frame h;
    gm_t934k1j7u70ct ret;
};
inline __attribute__((aligned(4))) uint64_t gm_f_align_15fjgq1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_aligned_q6sor4h(uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_alloc_bfo8187(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_t9qkh0rsooc8d a3, uint8_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_describe_t62jhnt(void *gm_out, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_7crpn4t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) void gm_f_equal_e5vf82h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) uint8_t gm_f_fast_23em7sv(void * a0);
__attribute__((aligned(4))) void gm_f_fault_u31b92l(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3, uint8_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_7ulp0g9(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_58(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_37g0gks(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bv13gdl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e7344u2(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fja4j2u(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ig8f8pl(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jc3ftg7(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ej7hu(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_q33vns6(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u3ioj90(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_unbcnc5(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_get_hd4d6j0(void *gm_out, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_get_int_pg7p4gc(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_get_uint_bq8c4b7(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_it449q3(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_tg5lql6itufk7 gm_f_int_info_ulcevdv(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_l22e6mq(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_hebjkbg(void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_kill_3kcavfd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_load_at_6u81jcc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2, uint64_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_make_some_tvb9ubk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_mem_message_e0go901(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_mem_trap_ecogko0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_memory_builtin_9s47dk8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_b16_8 a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6);
__attribute__((aligned(4))) unsigned __int128 gm_f_num_ext_348kmbu(uint8_t a0, uint32_t a1, unsigned __int128 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_64ej4om(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2);
inline __attribute__((aligned(4))) void gm_f_put_ptr_188p3mm(void * a0, gm_b16_8 a1, uint64_t a2);
inline __attribute__((aligned(4))) void gm_f_put_u64_irp77r2(void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_put_uint_cddin99(void * a0, gm_b16_8 a1, unsigned __int128 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_read_u6r4vns(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_remove_gjirbtf(void *gm_out, void * a0, uint64_t a1);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_slice_parts_1se5hu4(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_store_at_ktabiji(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2, uint64_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) void gm_f_tag_site_msl07u1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t2lqu8jsj511d a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b16_8 gm_f_tmp_next_dalgo1f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_trap_qh84l9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_wr_word_npte9fs(void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_write_5gub0ul(void *gm_out, void * a0, uint64_t a1, gm_b16_8 a2, uint64_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_write_view_pebit6h(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3);
inline uint64_t gm_hashb2nno7n67r(const uint8_t *v, uint64_t h);
extern const uint8_t gm_s0ugop4l95o1j[6];
extern const uint8_t gm_s1gjt02j7um1i[37];
extern const uint8_t gm_s2qp8mqi0c2le[48];
extern const uint8_t gm_s76i8mdsri6em[70];
extern const uint8_t gm_s7j165k7b6shl[32];
extern const uint8_t gm_s8pst1ovjhtbk[71];
extern const uint8_t gm_sdv3b0kjlrdl2[46];
extern const uint8_t gm_sgooul7ab8sa1[65];
extern const uint8_t gm_sm884rqp4fp7u[68];
extern const uint8_t gm_so94vinsu4uib[50];
extern const uint8_t gm_sp0ag7curvl4o[42];
extern const uint8_t gm_sqfrv3g5v9m2n[5];
extern const uint8_t gm_sqofr58g480ri[39];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srccp2mbkjs1vn4[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcnqtpfma6qe4a[];
extern const char gm_srcpit8mdn0781q[];
extern const char gm_srcq7ohh8h77bn7[];
extern const uint8_t gm_sukbpodfceoe1[9];
extern const gm_tmpl gm_tpl4bpbmadpmu1i;
extern const gm_tmpl gm_tpl5prdhjdrg194;
extern const gm_tmpl gm_tplcein5d5pq2cs;
extern const gm_tmpl gm_tple7ukme0qchh6;
extern const gm_tmpl gm_tplf3e41f3siie3;
extern const gm_tmpl gm_tpllhk8pmjfso1j;
extern const gm_tmpl gm_tplrgo7romk0g20;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_copy_from_f7j6p05 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* src */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t4 = ((t2 == t3));
        if (t4) {
        } else {
            gm_b16_8 t5;
            GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sqofr58g480ri));
            GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(38));
            { gm_buf mb = {0}; size_t ml = GM_LD(uintptr_t, ((uint8_t *)&t5) + 8); const uint8_t *mp = GM_LD(void *, ((uint8_t *)&t5)); if (ml == 16 && memcmp(mp, "assertion failed", 16) == 0) gm_buf_push(&mb, mp, ml); else { gm_buf_push(&mb, "assertion failed: ", 18); gm_buf_push(&mb, mp, ml); } gm_trap_bytes(mb.data, mb.len, gm_srcc24pnihhgkug, 24, 5); }
        }
    }
    gm_b16_8 t6 = gm_l0;
    gm_b16_8 t7 = gm_l1;
    if (GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(void *, ((uint8_t *)&t7)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) * 1);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_7crpn4t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2) {
    struct gm_fr_entry_7crpn4t F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 613u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_7ulp0g9(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 56);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 56) + 8);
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
        gm_b0_1 t29 = gm_f_grow_it449q3((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 56);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        uint64_t t63 = gm_l1;
        gm_t1hfnlc9mhrjq t64 = GM_LD(gm_t1hfnlc9mhrjq, ((uint8_t *)a2));
        gm_tsas49ltfdo6o t65;
        GM_ST(uint64_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_t1hfnlc9mhrjq, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_tsas49ltfdo6o, ((uint8_t *)t62), t65);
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
inline __attribute__((aligned(4))) uint8_t gm_f_fast_23em7sv(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fast_23em7sv F;
    void * gm_l0; /* m */
    GM_STACK_CHECK_SHALLOW(&F, 22u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t2) + 16));
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t5 = (uint8_t)((t4 == ((uint8_t)3ULL)));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)3ULL));
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fill_abmf5g5 F;
    gm_b16_8 gm_l0; /* s */
    uint8_t gm_l1; /* x */
    void * gm_l2; /* p */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = GM_LD(void *, ((uint8_t *)&gm_l0));
    gm_l2 = t7;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l3 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l4;
            uint64_t t10 = gm_l3;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l4;
                        gm_l5 = t12;
                        void * t13 = gm_l2;
                        uint64_t t14 = gm_l5;
                        uint8_t t15 = gm_l1;
                        GM_ST(uint8_t, (((uint8_t *)t13) + (uintptr_t)t14 * 1), t15);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcc24pnihhgkug, 18, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t16 = gm_l4;
            uint64_t t17 = (uint64_t)((uint64_t)t16 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t17;
        }
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_7ulp0g9(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_7ulp0g9 F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 56);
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_58(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_58 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_37g0gks(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_37g0gks F;
    gm_tgbgti82mf879 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_so94vinsu4uib));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(49));
    gm_b16_8 t3 = gm_f_format_fja4j2u((void *)NULL, cx, NULL, &(*(gm_tgbgti82mf879 *)((uint8_t *)a0)), ((void *)&gm_tpllhk8pmjfso1j), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bv13gdl(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_bv13gdl F;
    gm_tgbgti82mf879 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sukbpodfceoe1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_fja4j2u((void *)NULL, cx, NULL, &(*(gm_tgbgti82mf879 *)((uint8_t *)a0)), ((void *)&gm_tpl4bpbmadpmu1i), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e7344u2(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_e7344u2 F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s76i8mdsri6em));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(69));
    gm_b16_8 t4 = gm_f_format_ig8f8pl((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5prdhjdrg194), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jc3ftg7(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_jc3ftg7 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdv3b0kjlrdl2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrgo7romk0g20), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ej7hu(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p0ej7hu F;
    gm_tkpb4kplftgaa gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgooul7ab8sa1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(64));
    gm_b16_8 t3 = gm_f_format_q33vns6((void *)NULL, cx, NULL, &(*(gm_tkpb4kplftgaa *)((uint8_t *)a0)), ((void *)&gm_tplf3e41f3siie3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u3ioj90(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_u3ioj90 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7j165k7b6shl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(31));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tple7ukme0qchh6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_unbcnc5(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_unbcnc5 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sm884rqp4fp7u));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(67));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplcein5d5pq2cs), t2);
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
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_u64_tgpb2vh F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = (t2 <= ((uint64_t)8ULL));
    if (t3) {
        void * t4 = gm_l0;
        gm_b16_8 t5 = gm_l1;
        uint64_t t6 = gm_f_rd_word_8flcq6o(t4, t5);
        gm_l2 = t6;
    } else {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l1;
        unsigned __int128 t9 = gm_f_get_uint_bq8c4b7(t7, t8);
        uint64_t t10 = (uint64_t)t9;
        gm_l2 = t10;
    }
    uint64_t t11 = gm_l2;
    F.ret = t11;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_it449q3(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_it449q3 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)56ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_58));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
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
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ptr_of_b77b4c9 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 104));
    uint64_t t7 = gm_f_us_cuv01fp(t6);
    uint64_t t8 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t4) gm_trap_slice(t8, t9, t4, gm_srcnqtpfma6qe4a, 91, 68);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t3 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    uint64_t t12 = gm_f_get_u64_tgpb2vh(t2, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_64ej4om(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2) {
    struct gm_fr_put_64ej4om F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        uint64_t t3 = gm_l1;
        gm_t1hfnlc9mhrjq t4 = GM_LD(gm_t1hfnlc9mhrjq, ((uint8_t *)a2));
        gm_f_entry_7crpn4t((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        memmove(((uint8_t *)t6), ((uint8_t *)a2), 48);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_put_ptr_188p3mm(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_put_ptr_188p3mm F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* addr */
    GM_STACK_CHECK_SHALLOW(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 104));
    uint64_t t7 = gm_f_us_cuv01fp(t6);
    uint64_t t8 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t4) gm_trap_slice(t8, t9, t4, gm_srcnqtpfma6qe4a, 93, 67);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t3 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    uint64_t t12 = gm_l2;
    gm_f_put_u64_irp77r2(t2, t11, t12);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_put_u64_irp77r2(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_put_u64_irp77r2 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = (t2 <= ((uint64_t)8ULL));
    if (t3) {
        void * t4 = gm_l0;
        gm_b16_8 t5 = gm_l1;
        uint64_t t6 = gm_l2;
        gm_f_wr_word_npte9fs(t4, t5, t6);
    } else {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l1;
        uint64_t t9 = gm_l2;
        unsigned __int128 t10 = (unsigned __int128)t9;
        gm_f_put_uint_cddin99(t7, t8, t10);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_rd_word_8flcq6o F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    uint64_t gm_l3; /* i */
    uint64_t gm_l4; /* v */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* x */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 17));
    if (t11) {
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t13 = ((t12 == ((uint64_t)8ULL)));
        if (t13) {
            void * t14 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t15, gm_srcnqtpfma6qe4a, 314, 36);
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t17 = (uint64_t)t16;
            void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t19, gm_srcnqtpfma6qe4a, 314, 49);
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t21 = (uint64_t)t20;
            unsigned __int128 n22 = (unsigned __int128)((uint64_t)8ULL);
            if (n22 >= 64) gm_trap_shift((uint64_t)n22, "u64", gm_srcnqtpfma6qe4a, 314, 45);
            uint64_t r23 = (uint64_t)((uint64_t)t21 << (int)n22);
            bool o24 = (uint64_t)(r23 >> (int)n22) != t21;
            if (o24) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 45);
            uint64_t t25 = r23;
            uint64_t t26 = (uint64_t)(t17 | t25);
            void * t27 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t28, gm_srcnqtpfma6qe4a, 314, 68);
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t27) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t30 = (uint64_t)t29;
            unsigned __int128 n31 = (unsigned __int128)((uint64_t)16ULL);
            if (n31 >= 64) gm_trap_shift((uint64_t)n31, "u64", gm_srcnqtpfma6qe4a, 314, 64);
            uint64_t r32 = (uint64_t)((uint64_t)t30 << (int)n31);
            bool o33 = (uint64_t)(r32 >> (int)n31) != t30;
            if (o33) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 64);
            uint64_t t34 = r32;
            uint64_t t35 = (uint64_t)(t26 | t34);
            void * t36 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t37, gm_srcnqtpfma6qe4a, 314, 88);
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)t36) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t39 = (uint64_t)t38;
            unsigned __int128 n40 = (unsigned __int128)((uint64_t)24ULL);
            if (n40 >= 64) gm_trap_shift((uint64_t)n40, "u64", gm_srcnqtpfma6qe4a, 314, 84);
            uint64_t r41 = (uint64_t)((uint64_t)t39 << (int)n40);
            bool o42 = (uint64_t)(r41 >> (int)n40) != t39;
            if (o42) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 84);
            uint64_t t43 = r41;
            uint64_t t44 = (uint64_t)(t35 | t43);
            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t46, gm_srcnqtpfma6qe4a, 314, 108);
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t45) + (uintptr_t)((uint64_t)4ULL) * 1));
            uint64_t t48 = (uint64_t)t47;
            unsigned __int128 n49 = (unsigned __int128)((uint64_t)32ULL);
            if (n49 >= 64) gm_trap_shift((uint64_t)n49, "u64", gm_srcnqtpfma6qe4a, 314, 104);
            uint64_t r50 = (uint64_t)((uint64_t)t48 << (int)n49);
            bool o51 = (uint64_t)(r50 >> (int)n49) != t48;
            if (o51) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 104);
            uint64_t t52 = r50;
            uint64_t t53 = (uint64_t)(t44 | t52);
            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t55, gm_srcnqtpfma6qe4a, 314, 128);
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t54) + (uintptr_t)((uint64_t)5ULL) * 1));
            uint64_t t57 = (uint64_t)t56;
            unsigned __int128 n58 = (unsigned __int128)((uint64_t)40ULL);
            if (n58 >= 64) gm_trap_shift((uint64_t)n58, "u64", gm_srcnqtpfma6qe4a, 314, 124);
            uint64_t r59 = (uint64_t)((uint64_t)t57 << (int)n58);
            bool o60 = (uint64_t)(r59 >> (int)n58) != t57;
            if (o60) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 124);
            uint64_t t61 = r59;
            uint64_t t62 = (uint64_t)(t53 | t61);
            void * t63 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t64, gm_srcnqtpfma6qe4a, 314, 148);
            uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)t63) + (uintptr_t)((uint64_t)6ULL) * 1));
            uint64_t t66 = (uint64_t)t65;
            unsigned __int128 n67 = (unsigned __int128)((uint64_t)48ULL);
            if (n67 >= 64) gm_trap_shift((uint64_t)n67, "u64", gm_srcnqtpfma6qe4a, 314, 144);
            uint64_t r68 = (uint64_t)((uint64_t)t66 << (int)n67);
            bool o69 = (uint64_t)(r68 >> (int)n67) != t66;
            if (o69) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 144);
            uint64_t t70 = r68;
            uint64_t t71 = (uint64_t)(t62 | t70);
            void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t73, gm_srcnqtpfma6qe4a, 314, 168);
            uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)t72) + (uintptr_t)((uint64_t)7ULL) * 1));
            uint64_t t75 = (uint64_t)t74;
            unsigned __int128 n76 = (unsigned __int128)((uint64_t)56ULL);
            if (n76 >= 64) gm_trap_shift((uint64_t)n76, "u64", gm_srcnqtpfma6qe4a, 314, 164);
            uint64_t r77 = (uint64_t)((uint64_t)t75 << (int)n76);
            bool o78 = (uint64_t)(r77 >> (int)n76) != t75;
            if (o78) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 164);
            uint64_t t79 = r77;
            uint64_t t80 = (uint64_t)(t71 | t79);
            F.ret = t80;
            goto gm_fret;
        }
        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t82 = ((t81 == ((uint64_t)4ULL)));
        if (t82) {
            void * t83 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t84, gm_srcnqtpfma6qe4a, 315, 36);
            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)t83) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t86 = (uint64_t)t85;
            void * t87 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t88, gm_srcnqtpfma6qe4a, 315, 49);
            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)t87) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t90 = (uint64_t)t89;
            unsigned __int128 n91 = (unsigned __int128)((uint64_t)8ULL);
            if (n91 >= 64) gm_trap_shift((uint64_t)n91, "u64", gm_srcnqtpfma6qe4a, 315, 45);
            uint64_t r92 = (uint64_t)((uint64_t)t90 << (int)n91);
            bool o93 = (uint64_t)(r92 >> (int)n91) != t90;
            if (o93) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 315, 45);
            uint64_t t94 = r92;
            uint64_t t95 = (uint64_t)(t86 | t94);
            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t97, gm_srcnqtpfma6qe4a, 315, 68);
            uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)t96) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t99 = (uint64_t)t98;
            unsigned __int128 n100 = (unsigned __int128)((uint64_t)16ULL);
            if (n100 >= 64) gm_trap_shift((uint64_t)n100, "u64", gm_srcnqtpfma6qe4a, 315, 64);
            uint64_t r101 = (uint64_t)((uint64_t)t99 << (int)n100);
            bool o102 = (uint64_t)(r101 >> (int)n100) != t99;
            if (o102) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 315, 64);
            uint64_t t103 = r101;
            uint64_t t104 = (uint64_t)(t95 | t103);
            void * t105 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t106, gm_srcnqtpfma6qe4a, 315, 88);
            uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t108 = (uint64_t)t107;
            unsigned __int128 n109 = (unsigned __int128)((uint64_t)24ULL);
            if (n109 >= 64) gm_trap_shift((uint64_t)n109, "u64", gm_srcnqtpfma6qe4a, 315, 84);
            uint64_t r110 = (uint64_t)((uint64_t)t108 << (int)n109);
            bool o111 = (uint64_t)(r110 >> (int)n109) != t108;
            if (o111) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 315, 84);
            uint64_t t112 = r110;
            uint64_t t113 = (uint64_t)(t104 | t112);
            F.ret = t113;
            goto gm_fret;
        }
        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t115 = ((t114 == ((uint64_t)1ULL)));
        if (t115) {
            void * t116 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t117, gm_srcnqtpfma6qe4a, 316, 36);
            uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t116) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t119 = (uint64_t)t118;
            F.ret = t119;
            goto gm_fret;
        }
        uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t121 = ((t120 == ((uint64_t)2ULL)));
        if (t121) {
            void * t122 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t123, gm_srcnqtpfma6qe4a, 317, 36);
            uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)t122) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t125 = (uint64_t)t124;
            void * t126 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t127, gm_srcnqtpfma6qe4a, 317, 49);
            uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)t126) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t129 = (uint64_t)t128;
            unsigned __int128 n130 = (unsigned __int128)((uint64_t)8ULL);
            if (n130 >= 64) gm_trap_shift((uint64_t)n130, "u64", gm_srcnqtpfma6qe4a, 317, 45);
            uint64_t r131 = (uint64_t)((uint64_t)t129 << (int)n130);
            bool o132 = (uint64_t)(r131 >> (int)n130) != t129;
            if (o132) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 317, 45);
            uint64_t t133 = r131;
            uint64_t t134 = (uint64_t)(t125 | t133);
            F.ret = t134;
            goto gm_fret;
        }
        gm_l2 = ((uint64_t)0ULL);
        uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l3 = t135;
        {
            for (;;) {
                uint64_t t136 = gm_l3;
                uint8_t t137 = (t136 > ((uint64_t)0ULL));
                if (!t137) {
                    goto gm_lb1;
                }
                {
                    uint64_t t138 = gm_l3;
                    uint64_t x141 = t138;
                    uint64_t r139 = (uint64_t)(x141 - ((uint64_t)1ULL)); bool o140 = r139 > x141;
                    if (o140) gm_trap("integer overflow in `-`", gm_srcnqtpfma6qe4a, 321, 13);
                    uint64_t t142 = r139;
                    gm_l3 = t142;
                    uint64_t t143 = gm_l2;
                    unsigned __int128 n144 = (unsigned __int128)((uint64_t)8ULL);
                    if (n144 >= 64) gm_trap_shift((uint64_t)n144, "u64", gm_srcnqtpfma6qe4a, 322, 18);
                    uint64_t r145 = (uint64_t)((uint64_t)t143 << (int)n144);
                    bool o146 = (uint64_t)(r145 >> (int)n144) != t143;
                    if (o146) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 322, 18);
                    uint64_t t147 = r145;
                    void * t148 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t150 = gm_l3;
                    if ((uintptr_t)t150 >= (uintptr_t)(t149)) gm_trap_index((uintptr_t)t150, t149, gm_srcnqtpfma6qe4a, 322, 32);
                    uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)t148) + (uintptr_t)t150 * 1));
                    uint64_t t152 = (uint64_t)t151;
                    uint64_t t153 = (uint64_t)(t147 | t152);
                    gm_l2 = t153;
                }
gm_lb3:;
            }
        }
gm_lb1:;
        uint64_t t154 = gm_l2;
        F.ret = t154;
        goto gm_fret;
    }
    gm_l4 = ((uint64_t)0ULL);
    gm_b16_8 t155 = gm_l1;
    gm_l5 = t155;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t156 = gm_l6;
            uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t158 = (t156 < t157);
            if (!t158) {
                goto gm_lb4;
            }
            {
                void * t159 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t161 = gm_l6;
                {
                    {
                        uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)t159) + (uintptr_t)t161 * 1));
                        gm_l7 = t162;
                        uint64_t t163 = gm_l4;
                        unsigned __int128 n164 = (unsigned __int128)((uint64_t)8ULL);
                        if (n164 >= 64) gm_trap_shift((uint64_t)n164, "u64", gm_srcnqtpfma6qe4a, 327, 23);
                        uint64_t r165 = (uint64_t)((uint64_t)t163 << (int)n164);
                        bool o166 = (uint64_t)(r165 >> (int)n164) != t163;
                        if (o166) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 23);
                        uint64_t t167 = r165;
                        uint8_t t168 = gm_l7;
                        uint64_t t169 = (uint64_t)t168;
                        uint64_t t170 = (uint64_t)(t167 | t169);
                        gm_l4 = t170;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcnqtpfma6qe4a, 327, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t171 = gm_l6;
            uint64_t t172 = (uint64_t)((uint64_t)t171 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t172;
        }
    }
gm_lb4:;
    uint64_t t173 = gm_l4;
    F.ret = t173;
    goto gm_fret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_tmp_8k6u9c9 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* n */
    void * gm_l2; /* sc */
    gm_b16_8 gm_l3; /* chunk */
    uint64_t gm_l4; /* base */
    uint64_t gm_l5; /* top */
    uint64_t gm_l6; /* size */
    gm_b16_8 gm_l7; /* b */
    GM_STACK_CHECK(&F, 524u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 288);
    gm_l2 = t3;
    void * t4 = gm_l2;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t4) + 8));
    void * t7 = gm_l2;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 40));
    if ((uintptr_t)t8 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t8, t6, gm_srcpit8mdn0781q, 394, 14);
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t5) + (uintptr_t)t8 * 16));
    gm_l3 = t9;
    void * t10 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t11 = (uintptr_t)t10;
    gm_l4 = t11;
    uint64_t t12 = gm_l4;
    void * t13 = gm_l2;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 48));
    uint64_t r15; bool o16 = __builtin_add_overflow(t12, t14, &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 398, 14);
    uint64_t t17 = r15;
    uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)7ULL), &r18);
    if (o19) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 398, 14);
    uint64_t t20 = r18;
    uint64_t t21 = gm_f_us_cuv01fp(((uint64_t)7ULL));
    uint64_t t22 = (uint64_t)~t21;
    uint64_t t23 = (uint64_t)(t20 & t22);
    uint64_t t24 = gm_l4;
    uint64_t x27 = t23;
    uint64_t r25 = (uint64_t)(x27 - t24); bool o26 = r25 > x27;
    if (o26) gm_trap("integer overflow in `-`", gm_srcpit8mdn0781q, 398, 12);
    uint64_t t28 = r25;
    gm_l5 = t28;
    uint64_t t29 = gm_l1;
    uint64_t t30 = gm_f_us_cuv01fp(t29);
    gm_l6 = t30;
    uint64_t t31 = gm_l1;
    uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
    if (t32) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint64_t t33 = gm_l5;
        uint64_t t34 = gm_l6;
        uint64_t r35; bool o36 = __builtin_add_overflow(t33, t34, &r35);
        if (o36) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 400, 18);
        uint64_t t37 = r35;
        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t39 = (t37 > t38);
        gm_l8 = t39;
    }
    uint8_t t40 = gm_l8;
    if (t40) {
        void * t41 = gm_l0;
        uint64_t t42 = gm_l1;
        gm_b16_8 t43 = gm_f_tmp_next_dalgo1f((void *)NULL, cx, NULL, t41, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t43;
        goto gm_fret;
    }
    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t46 = gm_l5;
    uint64_t t47 = gm_l5;
    uint64_t t48 = gm_l6;
    uint64_t r49; bool o50 = __builtin_add_overflow(t47, t48, &r49);
    if (o50) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 401, 21);
    uint64_t t51 = r49;
    uint64_t t52 = (uintptr_t)t46;
    uint64_t t53 = (uintptr_t)t51;
    if (t52 > t53 || t53 > (uintptr_t)t45) gm_trap_slice(t52, t53, t45, gm_srcpit8mdn0781q, 401, 10);
    uint64_t t54 = ((uintptr_t)t51) - (uintptr_t)t46;
    gm_b16_8 t55;
    GM_ST(void *, (uint8_t *)&t55, (void *)(((uint8_t *)t44 + (uintptr_t)t46 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(t54));
    gm_l7 = t55;
    void * t56 = gm_l2;
    uint64_t t57 = gm_l5;
    uint64_t t58 = gm_l6;
    uint64_t r59; bool o60 = __builtin_add_overflow(t57, t58, &r59);
    if (o60) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 402, 14);
    uint64_t t61 = r59;
    GM_ST(uint64_t, (((uint8_t *)t56) + 48), t61);
    gm_b16_8 t62 = gm_l7;
    gm_f_fill_abmf5g5(t62, ((uint8_t)0ULL));
    gm_b16_8 t63 = gm_l7;
    F.ret = t63;
    goto gm_fret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_wr_word_npte9fs(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_wr_word_npte9fs F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    uint64_t gm_l3; /* x */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint64_t gm_l7; /* x */
    uint64_t gm_l8; /* i */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 17));
    if (t11) {
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t13 = ((t12 == ((uint64_t)8ULL)));
        if (t13) {
            void * t14 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t15, gm_srcnqtpfma6qe4a, 336, 13);
            uint64_t t16 = gm_l2;
            uint8_t t17 = (uint8_t)t16;
            GM_ST(uint8_t, (((uint8_t *)t14) + (uintptr_t)((uint64_t)0ULL) * 1), t17);
            void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t19, gm_srcnqtpfma6qe4a, 337, 13);
            uint64_t t20 = gm_l2;
            unsigned __int128 n21 = (unsigned __int128)((uint64_t)8ULL);
            if (n21 >= 64) gm_trap_shift((uint64_t)n21, "u64", gm_srcnqtpfma6qe4a, 337, 21);
            uint64_t t22 = (uint64_t)(t20 >> (int)n21);
            uint8_t t23 = (uint8_t)t22;
            GM_ST(uint8_t, (((uint8_t *)t18) + (uintptr_t)((uint64_t)1ULL) * 1), t23);
            void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t25, gm_srcnqtpfma6qe4a, 338, 13);
            uint64_t t26 = gm_l2;
            unsigned __int128 n27 = (unsigned __int128)((uint64_t)16ULL);
            if (n27 >= 64) gm_trap_shift((uint64_t)n27, "u64", gm_srcnqtpfma6qe4a, 338, 21);
            uint64_t t28 = (uint64_t)(t26 >> (int)n27);
            uint8_t t29 = (uint8_t)t28;
            GM_ST(uint8_t, (((uint8_t *)t24) + (uintptr_t)((uint64_t)2ULL) * 1), t29);
            void * t30 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t31, gm_srcnqtpfma6qe4a, 339, 13);
            uint64_t t32 = gm_l2;
            unsigned __int128 n33 = (unsigned __int128)((uint64_t)24ULL);
            if (n33 >= 64) gm_trap_shift((uint64_t)n33, "u64", gm_srcnqtpfma6qe4a, 339, 21);
            uint64_t t34 = (uint64_t)(t32 >> (int)n33);
            uint8_t t35 = (uint8_t)t34;
            GM_ST(uint8_t, (((uint8_t *)t30) + (uintptr_t)((uint64_t)3ULL) * 1), t35);
            void * t36 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t37, gm_srcnqtpfma6qe4a, 340, 13);
            uint64_t t38 = gm_l2;
            unsigned __int128 n39 = (unsigned __int128)((uint64_t)32ULL);
            if (n39 >= 64) gm_trap_shift((uint64_t)n39, "u64", gm_srcnqtpfma6qe4a, 340, 21);
            uint64_t t40 = (uint64_t)(t38 >> (int)n39);
            uint8_t t41 = (uint8_t)t40;
            GM_ST(uint8_t, (((uint8_t *)t36) + (uintptr_t)((uint64_t)4ULL) * 1), t41);
            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t43, gm_srcnqtpfma6qe4a, 341, 13);
            uint64_t t44 = gm_l2;
            unsigned __int128 n45 = (unsigned __int128)((uint64_t)40ULL);
            if (n45 >= 64) gm_trap_shift((uint64_t)n45, "u64", gm_srcnqtpfma6qe4a, 341, 21);
            uint64_t t46 = (uint64_t)(t44 >> (int)n45);
            uint8_t t47 = (uint8_t)t46;
            GM_ST(uint8_t, (((uint8_t *)t42) + (uintptr_t)((uint64_t)5ULL) * 1), t47);
            void * t48 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t49, gm_srcnqtpfma6qe4a, 342, 13);
            uint64_t t50 = gm_l2;
            unsigned __int128 n51 = (unsigned __int128)((uint64_t)48ULL);
            if (n51 >= 64) gm_trap_shift((uint64_t)n51, "u64", gm_srcnqtpfma6qe4a, 342, 21);
            uint64_t t52 = (uint64_t)(t50 >> (int)n51);
            uint8_t t53 = (uint8_t)t52;
            GM_ST(uint8_t, (((uint8_t *)t48) + (uintptr_t)((uint64_t)6ULL) * 1), t53);
            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t55, gm_srcnqtpfma6qe4a, 343, 13);
            uint64_t t56 = gm_l2;
            unsigned __int128 n57 = (unsigned __int128)((uint64_t)56ULL);
            if (n57 >= 64) gm_trap_shift((uint64_t)n57, "u64", gm_srcnqtpfma6qe4a, 343, 21);
            uint64_t t58 = (uint64_t)(t56 >> (int)n57);
            uint8_t t59 = (uint8_t)t58;
            GM_ST(uint8_t, (((uint8_t *)t54) + (uintptr_t)((uint64_t)7ULL) * 1), t59);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t61 = ((t60 == ((uint64_t)1ULL)));
        if (t61) {
            void * t62 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t63, gm_srcnqtpfma6qe4a, 347, 13);
            uint64_t t64 = gm_l2;
            uint8_t t65 = (uint8_t)t64;
            GM_ST(uint8_t, (((uint8_t *)t62) + (uintptr_t)((uint64_t)0ULL) * 1), t65);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t67 = ((t66 == ((uint64_t)4ULL)));
        if (t67) {
            void * t68 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t69)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t69, gm_srcnqtpfma6qe4a, 351, 13);
            uint64_t t70 = gm_l2;
            uint8_t t71 = (uint8_t)t70;
            GM_ST(uint8_t, (((uint8_t *)t68) + (uintptr_t)((uint64_t)0ULL) * 1), t71);
            void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t73, gm_srcnqtpfma6qe4a, 352, 13);
            uint64_t t74 = gm_l2;
            unsigned __int128 n75 = (unsigned __int128)((uint64_t)8ULL);
            if (n75 >= 64) gm_trap_shift((uint64_t)n75, "u64", gm_srcnqtpfma6qe4a, 352, 21);
            uint64_t t76 = (uint64_t)(t74 >> (int)n75);
            uint8_t t77 = (uint8_t)t76;
            GM_ST(uint8_t, (((uint8_t *)t72) + (uintptr_t)((uint64_t)1ULL) * 1), t77);
            void * t78 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t79)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t79, gm_srcnqtpfma6qe4a, 353, 13);
            uint64_t t80 = gm_l2;
            unsigned __int128 n81 = (unsigned __int128)((uint64_t)16ULL);
            if (n81 >= 64) gm_trap_shift((uint64_t)n81, "u64", gm_srcnqtpfma6qe4a, 353, 21);
            uint64_t t82 = (uint64_t)(t80 >> (int)n81);
            uint8_t t83 = (uint8_t)t82;
            GM_ST(uint8_t, (((uint8_t *)t78) + (uintptr_t)((uint64_t)2ULL) * 1), t83);
            void * t84 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t85, gm_srcnqtpfma6qe4a, 354, 13);
            uint64_t t86 = gm_l2;
            unsigned __int128 n87 = (unsigned __int128)((uint64_t)24ULL);
            if (n87 >= 64) gm_trap_shift((uint64_t)n87, "u64", gm_srcnqtpfma6qe4a, 354, 21);
            uint64_t t88 = (uint64_t)(t86 >> (int)n87);
            uint8_t t89 = (uint8_t)t88;
            GM_ST(uint8_t, (((uint8_t *)t84) + (uintptr_t)((uint64_t)3ULL) * 1), t89);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t91 = ((t90 == ((uint64_t)2ULL)));
        if (t91) {
            void * t92 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t93, gm_srcnqtpfma6qe4a, 358, 13);
            uint64_t t94 = gm_l2;
            uint8_t t95 = (uint8_t)t94;
            GM_ST(uint8_t, (((uint8_t *)t92) + (uintptr_t)((uint64_t)0ULL) * 1), t95);
            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t97, gm_srcnqtpfma6qe4a, 359, 13);
            uint64_t t98 = gm_l2;
            unsigned __int128 n99 = (unsigned __int128)((uint64_t)8ULL);
            if (n99 >= 64) gm_trap_shift((uint64_t)n99, "u64", gm_srcnqtpfma6qe4a, 359, 21);
            uint64_t t100 = (uint64_t)(t98 >> (int)n99);
            uint8_t t101 = (uint8_t)t100;
            GM_ST(uint8_t, (((uint8_t *)t96) + (uintptr_t)((uint64_t)1ULL) * 1), t101);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t102 = gm_l2;
        gm_l3 = t102;
        gm_l5 = ((uint64_t)0ULL);
        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l4 = t103;
        {
            for (;;) {
                uint64_t t104 = gm_l5;
                uint64_t t105 = gm_l4;
                uint8_t t106 = (t104 < t105);
                if (!t106) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t107 = gm_l5;
                            gm_l6 = t107;
                            void * t108 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t110 = gm_l6;
                            uint64_t t111 = gm_l3;
                            uint8_t t112 = (uint8_t)t111;
                            GM_ST(uint8_t, (((uint8_t *)t108) + (uintptr_t)t110 * 1), t112);
                            uint64_t t113 = gm_l3;
                            unsigned __int128 n114 = (unsigned __int128)((uint64_t)8ULL);
                            if (n114 >= 64) gm_trap_shift((uint64_t)n114, "u64", gm_srcnqtpfma6qe4a, 365, 13);
                            uint64_t t115 = (uint64_t)(t113 >> (int)n114);
                            gm_l3 = t115;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcnqtpfma6qe4a, 363, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t116 = gm_l5;
                uint64_t t117 = (uint64_t)((uint64_t)t116 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t117;
            }
        }
gm_lb1:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t118 = gm_l2;
    gm_l7 = t118;
    uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l8 = t119;
    {
        for (;;) {
            uint64_t t120 = gm_l8;
            uint8_t t121 = (t120 > ((uint64_t)0ULL));
            if (!t121) {
                goto gm_lb6;
            }
            {
                uint64_t t122 = gm_l8;
                uint64_t x125 = t122;
                uint64_t r123 = (uint64_t)(x125 - ((uint64_t)1ULL)); bool o124 = r123 > x125;
                if (o124) gm_trap("integer overflow in `-`", gm_srcnqtpfma6qe4a, 372, 9);
                uint64_t t126 = r123;
                gm_l8 = t126;
                void * t127 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t129 = gm_l8;
                if ((uintptr_t)t129 >= (uintptr_t)(t128)) gm_trap_index((uintptr_t)t129, t128, gm_srcnqtpfma6qe4a, 373, 9);
                uint64_t t130 = gm_l7;
                uint8_t t131 = (uint8_t)t130;
                GM_ST(uint8_t, (((uint8_t *)t127) + (uintptr_t)t129 * 1), t131);
                uint64_t t132 = gm_l7;
                unsigned __int128 n133 = (unsigned __int128)((uint64_t)8ULL);
                if (n133 >= 64) gm_trap_shift((uint64_t)n133, "u64", gm_srcnqtpfma6qe4a, 374, 9);
                uint64_t t134 = (uint64_t)(t132 >> (int)n133);
                gm_l7 = t134;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
inline uint64_t gm_hashb2nno7n67r(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint64_t, v));
}
__attribute__((aligned(4))) void gm_f_memory_builtin_9s47dk8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_b16_8 a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6) {
    struct gm_fr_memory_builtin_9s47dk8 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t15hmfia7l7vj gm_l2; /* op */
    gm_b16_8 gm_l3; /* args */
    gm_b16_8 gm_l4; /* v */
    gm_t88rcucg1b7uk gm_l5; /* res_ty */
    gm_b16_8 gm_l6; /* dst */
    uint64_t gm_l7; /* size */
    uint64_t gm_l8; /* al */
    uint64_t gm_l9; /* addr */
    gm_b16_8 gm_l10; /* d */
    gm_t2doi72kmmlil gm_l11; /* pb */
    gm_b16_8 gm_l12; /* p */
    uint64_t gm_l13; /* p */
    uint64_t gm_l14; /* size */
    gm_tilak255t5m34 gm_l15; /* d */
    uint64_t gm_l16; /* p */
    uint64_t gm_l17; /* owner */
    uint64_t gm_l18; /* vt */
    gm_t2lqu8jsj511d gm_l19; /* file */
    uint64_t gm_l20; /* line */
    uint64_t gm_l21; /* column */
    gm_b16_8 gm_l23; /* at */
    gm_b16_8 gm_l24; /* here */
    uint64_t gm_l25; /* addr */
    gm_t88rcucg1b7uk gm_l26; /* ty */
    uint64_t gm_l27; /* al */
    gm_b16_8 gm_l28; /* old */
    gm_t9qkh0rsooc8d gm_l29; /* rmw */
    unsigned __int128 gm_l30; /* x */
    unsigned __int128 gm_l31; /* y */
    uint8_t gm_l32; /* signed */
    unsigned __int128 gm_l33; /* r */
    gm_b16_8 gm_l34; /* nb */
    gm_t88rcucg1b7uk gm_l35; /* elem */
    gm_t2lqu8jsj511d gm_l36; /* d */
    gm_t2lqu8jsj511d gm_l37; /* s */
    uint64_t gm_l38; /* n */
    gm_b16_8 gm_l40; /* src */
    gm_b16_8 gm_l41; /* tmp */
    uint64_t gm_l43; /* p */
    uint64_t gm_l44; /* n */
    gm_b16_8 gm_l46; /* b */
    gm_t88rcucg1b7uk gm_l47; /* vt */
    gm_t2lqu8jsj511d gm_l48; /* sp */
    uint64_t gm_l49; /* n */
    gm_t88rcucg1b7uk gm_l50; /* lane */
    gm_b16_8 gm_l51; /* what */
    uint64_t gm_l52; /* al */
    GM_STACK_CHECK(&F, 7616u);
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
    gm_tcfa6l7reoosn gm_l53;
    gm_t3j6egd6cfnk5 gm_l54;
    gm_t934k1j7u70ct gm_l55;
    gm_tqvpud5umqqp1 gm_l56;
    gm_tm7c53s68971m gm_l57;
    uint8_t gm_l58;
    gm_td0ept12e7q8b gm_l59;
    gm_td0ept12e7q8b gm_l60;
    gm_tcfa6l7reoosn gm_l61;
    gm_tlehlk3mrhb8h gm_l62;
    gm_tcfa6l7reoosn gm_l63;
    gm_tcfa6l7reoosn gm_l64;
    gm_tcfa6l7reoosn gm_l65;
    gm_tcfa6l7reoosn gm_l66;
    gm_tcfa6l7reoosn gm_l67;
    gm_t1ec8br9ddkav gm_l68;
    gm_tcfa6l7reoosn gm_l69;
    gm_ttovhfee8mf28 gm_l70;
    gm_tg5lql6itufk7 gm_l71;
    gm_ttovhfee8mf28 gm_l72;
    unsigned __int128 gm_l73;
    uint8_t gm_l74;
    uint8_t gm_l75;
    uint8_t gm_l76;
    unsigned __int128 gm_l77;
    uint8_t gm_l78;
    uint8_t gm_l79;
    uint8_t gm_l80;
    gm_tcfa6l7reoosn gm_l81;
    gm_tcfa6l7reoosn gm_l82;
    gm_tlehlk3mrhb8h gm_l83;
    gm_t934k1j7u70ct gm_l84;
    gm_tgfdnufetdnfc gm_l85;
    gm_t934k1j7u70ct gm_l86;
    gm_b16_8 gm_l87;
    gm_tcfa6l7reoosn gm_l88;
    gm_tlehlk3mrhb8h gm_l89;
    gm_tcfa6l7reoosn gm_l90;
    gm_tcfa6l7reoosn gm_l91;
    gm_tcfa6l7reoosn gm_l92;
    {
        {
            {
                {
                    uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)78ULL));
                    if (!t73) {
                        goto gm_lb2;
                    }
                    void * t74 = gm_l0;
                    void * t75 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t76, gm_srccp2mbkjs1vn4, 11, 27);
                    gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)t75) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
                    uint64_t t79 = gm_f_get_u64_tgpb2vh(t74, t78);
                    gm_l7 = t79;
                    void * t80 = gm_l0;
                    void * t81 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t82, gm_srccp2mbkjs1vn4, 12, 25);
                    gm_b16_8 t83 = GM_LD(gm_b16_8, (((uint8_t *)t81) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
                    uint64_t t85 = gm_f_get_u64_tgpb2vh(t80, t84);
                    uint64_t t86 = (t85 > ((uint64_t)1ULL) ? t85 : ((uint64_t)1ULL));
                    gm_l8 = t86;
                    uint64_t t87 = gm_l8;
                    uint64_t t88 = gm_l8;
                    uint64_t x91 = t88;
                    uint64_t r89 = (uint64_t)(x91 - ((uint64_t)1ULL)); bool o90 = r89 > x91;
                    if (o90) gm_trap("integer overflow in `-`", gm_srccp2mbkjs1vn4, 13, 18);
                    uint64_t t92 = r89;
                    uint64_t t93 = (uint64_t)(t87 & t92);
                    uint8_t t94 = (!(t93 == ((uint64_t)0ULL)));
                    if (t94) {
                        void * t95 = gm_l0;
                        gm_tl874t2atnlh3 t96 = gm_l1;
                        uint64_t t97 = gm_l8;
                        gm_t4ce0jd3tdro4 t98;
                        GM_ST(uint64_t, ((uint8_t *)&t98 + 0), t97);
                        gm_b16_8 t99 = gm_f_format_jc3ftg7((void *)NULL, cx, NULL, t98);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
                        gm_t76123gfet73g t101;
                        gm_f_trap_qh84l9d((void *)&t101, (void *)NULL, cx, NULL, t95, t96, t100);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t101);
                        goto gm_fdone;
                    }
                    uint64_t t102 = gm_l8;
                    uint8_t t103 = (t102 > ((uint64_t)4294967296ULL));
                    if (t103) {
                        gm_b16_8 t104 = gm_l6;
                        gm_f_fill_abmf5g5(t104, ((uint8_t)0ULL));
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
                    {
                        void * t105 = gm_l0;
                        void * t106 = (void *)(((uint8_t *)t105) + 112);
                        uint64_t t107 = gm_l7;
                        uint64_t t108 = gm_l8;
                        gm_t9qkh0rsooc8d t109;
                        GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)2ULL));
                        gm_f_alloc_bfo8187((void *)&gm_l54, (void *)NULL, cx, NULL, t106, t107, t108, t109, ((uint8_t)1));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t110 = (uint8_t)!((((uint8_t *)&gm_l54))[0] != 0);
                    if (t110) {
                        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                        gm_l9 = t111;
                    } else {
                        gm_b16_8 t112 = gm_l6;
                        gm_f_fill_abmf5g5(t112, ((uint8_t)0ULL));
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
                    {
                        {
                            void * t113 = gm_l0;
                            gm_t9qkh0rsooc8d t114 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t113) + 16));
                            uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&t114) + 0));
                            uint8_t t116 = (uint8_t)((t115 == ((uint8_t)0ULL)));
                            if (!t116) {
                                goto gm_lb4;
                            }
                            uint64_t t117 = gm_l7;
                            uint8_t t118 = (t117 > ((uint64_t)0ULL));
                            if (!t118) {
                                goto gm_lb4;
                            }
                            void * t119 = gm_l0;
                            void * t120 = (void *)(((uint8_t *)t119) + 112);
                            uint64_t t121 = gm_l9;
                            uint64_t t122 = gm_l7;
                            gm_t9qkh0rsooc8d t123;
                            GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)0ULL));
                            gm_f_write_view_pebit6h((void *)&gm_l55, t120, t121, t122, ((uint64_t)1ULL));
                            uint8_t t124 = (uint8_t)!((((uint8_t *)&gm_l55))[0] != 0);
                            if (t124) {
                                gm_b16_8 t125 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l55) + 8));
                                gm_l10 = t125;
                            } else {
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
                            gm_b16_8 t126 = gm_l10;
                            gm_f_fill_abmf5g5(t126, ((uint8_t)170ULL));
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    gm_t2doi72kmmlil t127;
                    GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)0ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t127 + 1), ((uint8_t)0ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t127 + 2), ((uint8_t)0ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t127 + 3), ((uint8_t)0ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t127 + 4), ((uint8_t)0ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t127 + 5), ((uint8_t)0ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t127 + 6), ((uint8_t)0ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t127 + 7), ((uint8_t)0ULL));
                    gm_l11 = t127;
                    void * t128 = (void *)((uint8_t *)&gm_l11);
                    void * t129 = gm_l0;
                    uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)t129) + 104));
                    uint64_t t131 = gm_f_us_cuv01fp(t130);
                    uint64_t t132 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t133 = (uintptr_t)t131;
                    if (t132 > t133 || t133 > (uintptr_t)((uint64_t)8ULL)) gm_trap_slice(t132, t133, ((uint64_t)8ULL), gm_srccp2mbkjs1vn4, 31, 14);
                    uint64_t t134 = ((uintptr_t)t131) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t135;
                    GM_ST(void *, (uint8_t *)&t135, (void *)(((uint8_t *)t128 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(t134));
                    gm_l12 = t135;
                    void * t136 = gm_l0;
                    gm_b16_8 t137 = gm_l12;
                    uint64_t t138 = gm_l9;
                    gm_f_put_ptr_188p3mm(t136, t137, t138);
                    void * t139 = gm_l0;
                    gm_t88rcucg1b7uk t140 = gm_l5;
                    gm_b16_8 t141 = gm_l6;
                    gm_b16_8 t142 = gm_l12;
                    gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)&t142));
                    gm_b0_1 t144 = gm_f_make_some_tvb9ubk((void *)NULL, cx, NULL, t139, t140, t141, t143);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                        ((uint8_t *)&gm_l53)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l53 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t145 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t146 = (uint8_t)(t145 == ((uint8_t)79ULL));
                    if (!t146) {
                        goto gm_lb5;
                    }
                    void * t147 = gm_l0;
                    void * t148 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t149)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t149, gm_srccp2mbkjs1vn4, 36, 23);
                    gm_b16_8 t150 = GM_LD(gm_b16_8, (((uint8_t *)t148) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&t150));
                    uint64_t t152 = gm_f_ptr_of_b77b4c9(t147, t151);
                    gm_l13 = t152;
                    void * t153 = gm_l0;
                    void * t154 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t155)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t155, gm_srccp2mbkjs1vn4, 37, 27);
                    gm_b16_8 t156 = GM_LD(gm_b16_8, (((uint8_t *)t154) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t157 = GM_LD(gm_b16_8, ((uint8_t *)&t156));
                    uint64_t t158 = gm_f_get_u64_tgpb2vh(t153, t157);
                    gm_l14 = t158;
                    {
                        void * t159 = gm_l0;
                        void * t160 = (void *)(((uint8_t *)t159) + 112);
                        uint64_t t161 = gm_l13;
                        gm_f_describe_t62jhnt((void *)&gm_l56, t160, t161);
                    }
                    uint8_t t162 = (uint8_t)((((uint8_t *)&gm_l56))[24] != 0);
                    if (t162) {
                        memmove(((uint8_t *)&gm_l15), ((uint8_t *)&gm_l56), 24);
                    } else {
                        void * t163 = gm_l0;
                        gm_tl874t2atnlh3 t164 = gm_l1;
                        uint64_t t165 = gm_l13;
                        uint64_t t166 = gm_l14;
                        gm_t2lqu8jsj511d t167;
                        GM_ST(uint64_t, ((uint8_t *)&t167 + 0), t165);
                        GM_ST(uint64_t, ((uint8_t *)&t167 + 8), t166);
                        gm_b16_8 t168 = gm_f_format_e7344u2((void *)NULL, cx, NULL, t167);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t169 = GM_LD(gm_b16_8, ((uint8_t *)&t168));
                        gm_t76123gfet73g t170;
                        gm_f_trap_qh84l9d((void *)&t170, (void *)NULL, cx, NULL, t163, t164, t169);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t170);
                        goto gm_fdone;
                    }
                    {
                        {
                            gm_t9qkh0rsooc8d t171 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l15) + 16));
                            uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&t171) + 0));
                            uint8_t t173 = (uint8_t)((t172 == ((uint8_t)2ULL)));
                            if (!t173) {
                                goto gm_lb7;
                            }
                            uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 17));
                            if (!t174) {
                                goto gm_lb7;
                            }
                            uint64_t t175 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                            uint64_t t176 = gm_l13;
                            uint8_t t177 = ((t175 == t176));
                            if (!t177) {
                                goto gm_lb7;
                            }
                            uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t179 = gm_l14;
                            uint8_t t180 = ((t178 == t179));
                            if (!t180) {
                                goto gm_lb7;
                            }
                            void * t181 = gm_l0;
                            void * t182 = (void *)(((uint8_t *)t181) + 112);
                            uint64_t t183 = gm_l13;
                            gm_t9qkh0rsooc8d t184;
                            GM_ST(uint8_t, ((uint8_t *)&t184 + 0), ((uint8_t)2ULL));
                            uint8_t t185 = gm_f_kill_3kcavfd((void *)NULL, cx, NULL, t182, t183);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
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
gm_lb7:;
                    }
gm_lb6:;
                    {
                        {
                            gm_t9qkh0rsooc8d t186 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l15) + 16));
                            uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)&t186) + 0));
                            uint8_t t188 = (uint8_t)((t187 == ((uint8_t)2ULL)));
                            if (!t188) {
                                goto gm_lb9;
                            }
                            uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 17));
                            uint8_t t190 = (uint8_t)!t189;
                            if (!t190) {
                                goto gm_lb9;
                            }
                            {
                                void * t191 = gm_l0;
                                gm_tl874t2atnlh3 t192 = gm_l1;
                                uint64_t t193 = gm_l13;
                                gm_t4ce0jd3tdro4 t194;
                                GM_ST(uint64_t, ((uint8_t *)&t194 + 0), t193);
                                gm_b16_8 t195 = gm_f_format_u3ioj90((void *)NULL, cx, NULL, t194);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t196 = GM_LD(gm_b16_8, ((uint8_t *)&t195));
                                gm_t76123gfet73g t197;
                                gm_f_trap_qh84l9d((void *)&t197, (void *)NULL, cx, NULL, t191, t192, t196);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t197);
                                goto gm_fdone;
                            }
                        }
gm_lb9:;
                    }
gm_lb8:;
                    {
                        {
                            gm_t9qkh0rsooc8d t198 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l15) + 16));
                            uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&t198) + 0));
                            uint8_t t200 = (uint8_t)((t199 == ((uint8_t)2ULL)));
                            if (!t200) {
                                goto gm_lb11;
                            }
                            uint64_t t201 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                            uint64_t t202 = gm_l13;
                            uint8_t t203 = ((t201 == t202));
                            if (!t203) {
                                goto gm_lb11;
                            }
                            {
                                void * t204 = gm_l0;
                                gm_tl874t2atnlh3 t205 = gm_l1;
                                uint64_t t206 = gm_l13;
                                uint64_t t207 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t208 = gm_l14;
                                gm_tkpb4kplftgaa t209;
                                GM_ST(uint64_t, ((uint8_t *)&t209 + 0), t206);
                                GM_ST(uint64_t, ((uint8_t *)&t209 + 8), t207);
                                GM_ST(uint64_t, ((uint8_t *)&t209 + 16), t208);
                                gm_b16_8 t210 = gm_f_format_p0ej7hu((void *)NULL, cx, NULL, &t209);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&t210));
                                gm_t76123gfet73g t212;
                                gm_f_trap_qh84l9d((void *)&t212, (void *)NULL, cx, NULL, t204, t205, t211);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t212);
                                goto gm_fdone;
                            }
                        }
gm_lb11:;
                    }
gm_lb10:;
                    {
                        void * t213 = gm_l0;
                        gm_tl874t2atnlh3 t214 = gm_l1;
                        uint64_t t215 = gm_l13;
                        uint64_t t216 = gm_l14;
                        gm_t2lqu8jsj511d t217;
                        GM_ST(uint64_t, ((uint8_t *)&t217 + 0), t215);
                        GM_ST(uint64_t, ((uint8_t *)&t217 + 8), t216);
                        gm_b16_8 t218 = gm_f_format_e7344u2((void *)NULL, cx, NULL, t217);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t219 = GM_LD(gm_b16_8, ((uint8_t *)&t218));
                        gm_t76123gfet73g t220;
                        gm_f_trap_qh84l9d((void *)&t220, (void *)NULL, cx, NULL, t213, t214, t219);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                        ((uint8_t *)&gm_l53)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l53 + 8), t220);
                    }
                    goto gm_lb1;
                }
gm_lb5:;
            }
            {
                {
                    uint8_t t221 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t222 = (uint8_t)(t221 == ((uint8_t)80ULL));
                    if (!t222) {
                        goto gm_lb12;
                    }
                    gm_b16_8 t223 = gm_l6;
                    gm_f_fill_abmf5g5(t223, ((uint8_t)0ULL));
                    GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                    ((uint8_t *)&gm_l53)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l53 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    uint8_t t224 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t225 = (uint8_t)(t224 == ((uint8_t)81ULL));
                    if (!t225) {
                        goto gm_lb13;
                    }
                    gm_b16_8 t226 = gm_l6;
                    void * t227 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t228)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t228, gm_srccp2mbkjs1vn4, 50, 32);
                    gm_b16_8 t229 = GM_LD(gm_b16_8, (((uint8_t *)t227) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t230 = GM_LD(gm_b16_8, ((uint8_t *)&t229));
                    gm_f_copy_from_f7j6p05(t226, t230);
                    GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                    ((uint8_t *)&gm_l53)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l53 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    {
                        {
                            uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t232 = (uint8_t)(t231 == ((uint8_t)82ULL));
                            if (!t232) {
                                goto gm_lb16;
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                        {
                            uint8_t t233 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t234 = (uint8_t)(t233 == ((uint8_t)83ULL));
                            if (!t234) {
                                goto gm_lb17;
                            }
                            goto gm_lb15;
                        }
gm_lb17:;
                        goto gm_lb14;
                    }
gm_lb15:;
                    GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                    ((uint8_t *)&gm_l53)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l53 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    {
                        {
                            uint8_t t235 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t236 = (uint8_t)(t235 == ((uint8_t)84ULL));
                            if (!t236) {
                                goto gm_lb20;
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        {
                            uint8_t t237 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t238 = (uint8_t)(t237 == ((uint8_t)85ULL));
                            if (!t238) {
                                goto gm_lb21;
                            }
                            goto gm_lb19;
                        }
gm_lb21:;
                        goto gm_lb18;
                    }
gm_lb19:;
                    void * t239 = gm_l0;
                    gm_t9qkh0rsooc8d t240 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t239) + 16));
                    uint8_t t241 = GM_LD(uint8_t, (((uint8_t *)&t240) + 0));
                    uint8_t t242 = (uint8_t)(!(t241 == ((uint8_t)0ULL)));
                    gm_t9qkh0rsooc8d t243;
                    GM_ST(uint8_t, ((uint8_t *)&t243 + 0), ((uint8_t)0ULL));
                    if (t242) {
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
                    void * t244 = gm_l0;
                    void * t245 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t246, gm_srccp2mbkjs1vn4, 54, 23);
                    gm_b16_8 t247 = GM_LD(gm_b16_8, (((uint8_t *)t245) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t248 = GM_LD(gm_b16_8, ((uint8_t *)&t247));
                    uint64_t t249 = gm_f_ptr_of_b77b4c9(t244, t248);
                    gm_l16 = t249;
                    void * t250 = gm_l0;
                    void * t251 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t252 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t252)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t252, gm_srccp2mbkjs1vn4, 55, 27);
                    gm_b16_8 t253 = GM_LD(gm_b16_8, (((uint8_t *)t251) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&t253));
                    uint64_t t255 = gm_f_ptr_of_b77b4c9(t250, t254);
                    gm_l17 = t255;
                    void * t256 = gm_l0;
                    void * t257 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t258)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t258, gm_srccp2mbkjs1vn4, 56, 24);
                    gm_b16_8 t259 = GM_LD(gm_b16_8, (((uint8_t *)t257) + (uintptr_t)((uint64_t)2ULL) * 16));
                    gm_b16_8 t260 = GM_LD(gm_b16_8, ((uint8_t *)&t259));
                    uint64_t t261 = gm_f_ptr_of_b77b4c9(t256, t260);
                    gm_l18 = t261;
                    void * t262 = gm_l0;
                    void * t263 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t264)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t264, gm_srccp2mbkjs1vn4, 57, 31);
                    gm_b16_8 t265 = GM_LD(gm_b16_8, (((uint8_t *)t263) + (uintptr_t)((uint64_t)3ULL) * 16));
                    gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&t265));
                    gm_t2lqu8jsj511d t267 = gm_f_slice_parts_1se5hu4(t262, t266);
                    gm_l19 = t267;
                    void * t268 = gm_l0;
                    void * t269 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t270 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t270)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t270, gm_srccp2mbkjs1vn4, 58, 27);
                    gm_b16_8 t271 = GM_LD(gm_b16_8, (((uint8_t *)t269) + (uintptr_t)((uint64_t)4ULL) * 16));
                    gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&t271));
                    uint64_t t273 = gm_f_get_u64_tgpb2vh(t268, t272);
                    gm_l20 = t273;
                    void * t274 = gm_l0;
                    void * t275 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t276 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t276)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t276, gm_srccp2mbkjs1vn4, 59, 29);
                    gm_b16_8 t277 = GM_LD(gm_b16_8, (((uint8_t *)t275) + (uintptr_t)((uint64_t)5ULL) * 16));
                    gm_b16_8 t278 = GM_LD(gm_b16_8, ((uint8_t *)&t277));
                    uint64_t t279 = gm_f_get_u64_tgpb2vh(t274, t278);
                    gm_l21 = t279;
                    gm_t15hmfia7l7vj t280 = gm_l2;
                    uint8_t t281 = GM_LD(uint8_t, (((uint8_t *)&t280) + 0));
                    uint8_t t282 = (uint8_t)((t281 == ((uint8_t)84ULL)));
                    gm_t15hmfia7l7vj t283;
                    GM_ST(uint8_t, (uint8_t *)&t283 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t283 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t283 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t283 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t283 + 0), ((uint8_t)84ULL));
                    if (t282) {
                        {
                            void * t284 = gm_l0;
                            void * t285 = (void *)(((uint8_t *)t284) + 1232);
                            uint64_t t286 = gm_l16;
                            uint64_t t287 = gm_l17;
                            uint64_t t288 = gm_l18;
                            uint64_t t289 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                            uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                            gm_t2lqu8jsj511d t291;
                            GM_ST(uint64_t, ((uint8_t *)&t291 + 0), t289);
                            GM_ST(uint64_t, ((uint8_t *)&t291 + 8), t290);
                            uint64_t t292 = gm_l20;
                            uint64_t t293 = gm_l21;
                            gm_t1hfnlc9mhrjq t294;
                            GM_ST(uint64_t, ((uint8_t *)&t294 + 0), t287);
                            GM_ST(uint64_t, ((uint8_t *)&t294 + 8), t288);
                            GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t294 + 16), t291);
                            GM_ST(uint64_t, ((uint8_t *)&t294 + 32), t292);
                            GM_ST(uint64_t, ((uint8_t *)&t294 + 40), t293);
                            gm_b0_1 t295 = gm_f_put_64ej4om((void *)NULL, cx, NULL, t285, t286, &t294);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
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
                    {
                        void * t296 = gm_l0;
                        void * t297 = (void *)(((uint8_t *)t296) + 1232);
                        uint64_t t298 = gm_l16;
                        gm_f_get_hd4d6j0((void *)&gm_l57, t297, t298);
                    }
                    uint8_t t299 = (uint8_t)((((uint8_t *)&gm_l57))[48] != 0);
                    if (t299) {
                        memmove(((uint8_t *)&F.l22), ((uint8_t *)&gm_l57), 48);
                    } else {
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
                    {
                        void * t300 = gm_l0;
                        void * t301 = (void *)(((uint8_t *)t300) + 1232);
                        uint64_t t302 = gm_l16;
                        gm_tm7c53s68971m t303;
                        gm_f_remove_gjirbtf((void *)&t303, t301, t302);
                    }
                    uint64_t t304 = GM_LD(uint64_t, ((uint8_t *)&F.l22));
                    uint64_t t305 = gm_l17;
                    uint8_t t306 = (!(t304 == t305));
                    if (t306) {
                        gm_l58 = ((uint8_t)1);
                    } else {
                        uint64_t t307 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
                        uint64_t t308 = gm_l18;
                        uint8_t t309 = (!(t307 == t308));
                        gm_l58 = t309;
                    }
                    uint8_t t310 = gm_l58;
                    if (t310) {
                        {
                            void * t311 = gm_l0;
                            gm_tl874t2atnlh3 t312 = gm_l1;
                            gm_t2lqu8jsj511d t313 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)&F.l22) + 16));
                            uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 32));
                            uint64_t t315 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 40));
                            gm_f_tag_site_msl07u1((void *)&gm_l59, (void *)NULL, cx, NULL, t311, t312, t313, t314, t315);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t316 = (uint8_t)!((((uint8_t *)&gm_l59))[0] != 0);
                        if (t316) {
                        } else {
                            gm_t76123gfet73g t317 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l59) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t317);
                            goto gm_fdone;
                        }
                        gm_b16_8 t318 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l59) + 8));
                        gm_l23 = t318;
                        {
                            void * t319 = gm_l0;
                            gm_tl874t2atnlh3 t320 = gm_l1;
                            uint64_t t321 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                            uint64_t t322 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                            gm_t2lqu8jsj511d t323;
                            GM_ST(uint64_t, ((uint8_t *)&t323 + 0), t321);
                            GM_ST(uint64_t, ((uint8_t *)&t323 + 8), t322);
                            uint64_t t324 = gm_l20;
                            uint64_t t325 = gm_l21;
                            gm_f_tag_site_msl07u1((void *)&gm_l60, (void *)NULL, cx, NULL, t319, t320, t323, t324, t325);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t326 = (uint8_t)!((((uint8_t *)&gm_l60))[0] != 0);
                        if (t326) {
                        } else {
                            gm_t76123gfet73g t327 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l60) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t327);
                            goto gm_fdone;
                        }
                        gm_b16_8 t328 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l60) + 8));
                        gm_l24 = t328;
                        {
                            void * t329 = gm_l0;
                            gm_tl874t2atnlh3 t330 = gm_l1;
                            gm_b16_8 t331 = gm_l23;
                            gm_b16_8 t332 = gm_l24;
                            gm_t6j6smj7qoctu t333;
                            GM_ST(gm_b16_8, ((uint8_t *)&t333 + 0), t331);
                            GM_ST(gm_b16_8, ((uint8_t *)&t333 + 16), t332);
                            gm_b16_8 t334 = gm_f_format_unbcnc5((void *)NULL, cx, NULL, &t333);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&t334));
                            gm_t76123gfet73g t336;
                            gm_f_trap_qh84l9d((void *)&t336, (void *)NULL, cx, NULL, t329, t330, t335);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t336);
                            goto gm_fdone;
                        }
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                        ((uint8_t *)&gm_l53)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l53 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb18:;
            }
            {
                {
                    {
                        {
                            {
                                uint8_t t337 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t338 = (uint8_t)(t337 == ((uint8_t)68ULL));
                                if (!t338) {
                                    goto gm_lb24;
                                }
                                goto gm_lb23;
                            }
gm_lb24:;
                            {
                                uint8_t t339 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t340 = (uint8_t)(t339 == ((uint8_t)69ULL));
                                if (!t340) {
                                    goto gm_lb25;
                                }
                                goto gm_lb23;
                            }
gm_lb25:;
                            {
                                uint8_t t341 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t342 = (uint8_t)(t341 == ((uint8_t)70ULL));
                                if (!t342) {
                                    goto gm_lb26;
                                }
                                goto gm_lb23;
                            }
gm_lb26:;
                            {
                                uint8_t t343 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t344 = (uint8_t)(t343 == ((uint8_t)71ULL));
                                if (!t344) {
                                    goto gm_lb27;
                                }
                                goto gm_lb23;
                            }
gm_lb27:;
                            {
                                uint8_t t345 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t346 = (uint8_t)(t345 == ((uint8_t)72ULL));
                                if (!t346) {
                                    goto gm_lb28;
                                }
                                goto gm_lb23;
                            }
gm_lb28:;
                            {
                                uint8_t t347 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t348 = (uint8_t)(t347 == ((uint8_t)74ULL));
                                if (!t348) {
                                    goto gm_lb29;
                                }
                                goto gm_lb23;
                            }
gm_lb29:;
                            {
                                uint8_t t349 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t350 = (uint8_t)(t349 == ((uint8_t)75ULL));
                                if (!t350) {
                                    goto gm_lb30;
                                }
                                goto gm_lb23;
                            }
gm_lb30:;
                            goto gm_lb22;
                        }
gm_lb23:;
                        void * t351 = gm_l0;
                        void * t352 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t353 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t353)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t353, gm_srccp2mbkjs1vn4, 73, 26);
                        gm_b16_8 t354 = GM_LD(gm_b16_8, (((uint8_t *)t352) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t355 = GM_LD(gm_b16_8, ((uint8_t *)&t354));
                        uint64_t t356 = gm_f_ptr_of_b77b4c9(t351, t355);
                        gm_l25 = t356;
                        {
                            {
                                {
                                    {
                                        void * t357 = gm_l0;
                                        void * t358 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                        uint64_t t359 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t359)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t359, gm_srccp2mbkjs1vn4, 74, 30);
                                        void * t360 = GM_LD(void *, (((uint8_t *)t358) + (uintptr_t)((uint64_t)0ULL) * 8));
                                        gm_t88rcucg1b7uk t361 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t360) + 56));
                                        gm_f_kind_htv6093((void *)&gm_l62, t357, GM_CONV(gm_csguankko4lmhd, t361));
                                        uint8_t t362 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                                        uint8_t t363 = (uint8_t)(t362 == ((uint8_t)8ULL));
                                        if (!t363) {
                                            goto gm_lb32;
                                        }
                                        gm_t88rcucg1b7uk t364 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l62) + 8) + 4));
                                        gm_l26 = t364;
                                        void * t365 = gm_l0;
                                        gm_t88rcucg1b7uk t366 = gm_l26;
                                        uint64_t t367 = gm_f_align_15fjgq1((void *)NULL, cx, NULL, t365, t366);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l27 = t367;
                                        void * t368 = gm_l0;
                                        void * t369 = gm_l0;
                                        gm_t88rcucg1b7uk t370 = gm_l26;
                                        uint64_t t371 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t369, t370);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t372 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t368, t371);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l28 = t372;
                                        void * t373 = gm_l0;
                                        gm_tl874t2atnlh3 t374 = gm_l1;
                                        uint64_t t375 = gm_l25;
                                        uint64_t t376 = gm_l27;
                                        gm_b16_8 t377 = gm_l28;
                                        gm_f_load_at_6u81jcc((void *)&gm_l63, (void *)NULL, cx, NULL, t373, t374, t375, t376, t377);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t378 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                                        if (t378) {
                                        } else {
                                            gm_t76123gfet73g t379 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l63) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t379);
                                            goto gm_fdone;
                                        }
                                        {
                                            {
                                                {
                                                    {
                                                        {
                                                            uint8_t t380 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                            uint8_t t381 = (uint8_t)(t380 == ((uint8_t)68ULL));
                                                            if (!t381) {
                                                                goto gm_lb36;
                                                            }
                                                            goto gm_lb35;
                                                        }
gm_lb36:;
                                                        {
                                                            uint8_t t382 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                            uint8_t t383 = (uint8_t)(t382 == ((uint8_t)74ULL));
                                                            if (!t383) {
                                                                goto gm_lb37;
                                                            }
                                                            goto gm_lb35;
                                                        }
gm_lb37:;
                                                        goto gm_lb34;
                                                    }
gm_lb35:;
                                                    gm_b16_8 t384 = gm_l6;
                                                    gm_b16_8 t385 = gm_l28;
                                                    gm_b16_8 t386 = GM_LD(gm_b16_8, ((uint8_t *)&t385));
                                                    gm_f_copy_from_f7j6p05(t384, t386);
                                                    GM_ST(uint8_t, (uint8_t *)&gm_l64 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&gm_l64 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&gm_l64 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l64 + 8, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l64 + 16, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l64 + 24, 0);
                                                    ((uint8_t *)&gm_l64)[0] = 0;
                                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 8), GM_ZERO(gm_b0_1));
                                                    goto gm_lb33;
                                                }
gm_lb34:;
                                                {
                                                    {
                                                        {
                                                            uint8_t t387 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                            uint8_t t388 = (uint8_t)(t387 == ((uint8_t)69ULL));
                                                            if (!t388) {
                                                                goto gm_lb40;
                                                            }
                                                            goto gm_lb39;
                                                        }
gm_lb40:;
                                                        {
                                                            uint8_t t389 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                            uint8_t t390 = (uint8_t)(t389 == ((uint8_t)75ULL));
                                                            if (!t390) {
                                                                goto gm_lb41;
                                                            }
                                                            goto gm_lb39;
                                                        }
gm_lb41:;
                                                        goto gm_lb38;
                                                    }
gm_lb39:;
                                                    {
                                                        void * t391 = gm_l0;
                                                        gm_tl874t2atnlh3 t392 = gm_l1;
                                                        uint64_t t393 = gm_l25;
                                                        uint64_t t394 = gm_l27;
                                                        void * t395 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                        uint64_t t396 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t396)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t396, gm_srccp2mbkjs1vn4, 80, 78);
                                                        gm_b16_8 t397 = GM_LD(gm_b16_8, (((uint8_t *)t395) + (uintptr_t)((uint64_t)1ULL) * 16));
                                                        gm_b16_8 t398 = GM_LD(gm_b16_8, ((uint8_t *)&t397));
                                                        gm_f_store_at_ktabiji((void *)&gm_l65, (void *)NULL, cx, NULL, t391, t392, t393, t394, t398);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t399 = (uint8_t)!((((uint8_t *)&gm_l65))[0] != 0);
                                                    if (t399) {
                                                    } else {
                                                        gm_t76123gfet73g t400 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l65) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t400);
                                                        goto gm_fdone;
                                                    }
                                                    {
                                                        GM_ST(uint8_t, (uint8_t *)&gm_l64 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&gm_l64 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&gm_l64 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 16, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 24, 0);
                                                        ((uint8_t *)&gm_l64)[0] = 0;
                                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 8), GM_ZERO(gm_b0_1));
                                                    }
                                                    goto gm_lb33;
                                                }
gm_lb38:;
                                                {
                                                    uint8_t t401 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                    uint8_t t402 = (uint8_t)(t401 == ((uint8_t)70ULL));
                                                    if (!t402) {
                                                        goto gm_lb42;
                                                    }
                                                    {
                                                        void * t403 = gm_l0;
                                                        gm_tl874t2atnlh3 t404 = gm_l1;
                                                        uint64_t t405 = gm_l25;
                                                        uint64_t t406 = gm_l27;
                                                        void * t407 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                        uint64_t t408 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t408)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t408, gm_srccp2mbkjs1vn4, 82, 48);
                                                        gm_b16_8 t409 = GM_LD(gm_b16_8, (((uint8_t *)t407) + (uintptr_t)((uint64_t)1ULL) * 16));
                                                        gm_b16_8 t410 = GM_LD(gm_b16_8, ((uint8_t *)&t409));
                                                        gm_f_store_at_ktabiji((void *)&gm_l66, (void *)NULL, cx, NULL, t403, t404, t405, t406, t410);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t411 = (uint8_t)!((((uint8_t *)&gm_l66))[0] != 0);
                                                    if (t411) {
                                                    } else {
                                                        gm_t76123gfet73g t412 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l66) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t412);
                                                        goto gm_fdone;
                                                    }
                                                    gm_b16_8 t413 = gm_l6;
                                                    gm_b16_8 t414 = gm_l28;
                                                    gm_b16_8 t415 = GM_LD(gm_b16_8, ((uint8_t *)&t414));
                                                    gm_f_copy_from_f7j6p05(t413, t415);
                                                    {
                                                        GM_ST(uint8_t, (uint8_t *)&gm_l64 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&gm_l64 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&gm_l64 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 16, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 24, 0);
                                                        ((uint8_t *)&gm_l64)[0] = 0;
                                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 8), GM_ZERO(gm_b0_1));
                                                    }
                                                    goto gm_lb33;
                                                }
gm_lb42:;
                                            }
                                            {
                                                {
                                                    uint8_t t416 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                    uint8_t t417 = (uint8_t)(t416 == ((uint8_t)71ULL));
                                                    if (!t417) {
                                                        goto gm_lb43;
                                                    }
                                                    {
                                                        void * t418 = gm_l0;
                                                        gm_tl874t2atnlh3 t419 = gm_l1;
                                                        gm_t88rcucg1b7uk t420 = gm_l26;
                                                        gm_b16_8 t421 = gm_l28;
                                                        void * t422 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                        uint64_t t423 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t423)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t423, gm_srccp2mbkjs1vn4, 86, 47);
                                                        gm_b16_8 t424 = GM_LD(gm_b16_8, (((uint8_t *)t422) + (uintptr_t)((uint64_t)1ULL) * 16));
                                                        gm_f_equal_e5vf82h((void *)&gm_l68, (void *)NULL, cx, NULL, t418, t419, t420, t421, t424);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t425 = (uint8_t)!((((uint8_t *)&gm_l68))[0] != 0);
                                                    if (t425) {
                                                    } else {
                                                        gm_t76123gfet73g t426 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l68) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t426);
                                                        goto gm_fdone;
                                                    }
                                                    uint8_t t427 = GM_LD(uint8_t, (((uint8_t *)&gm_l68) + 8));
                                                    if (t427) {
                                                        {
                                                            void * t428 = gm_l0;
                                                            gm_tl874t2atnlh3 t429 = gm_l1;
                                                            uint64_t t430 = gm_l25;
                                                            uint64_t t431 = gm_l27;
                                                            void * t432 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                            uint64_t t433 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t433)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t433, gm_srccp2mbkjs1vn4, 87, 52);
                                                            gm_b16_8 t434 = GM_LD(gm_b16_8, (((uint8_t *)t432) + (uintptr_t)((uint64_t)2ULL) * 16));
                                                            gm_b16_8 t435 = GM_LD(gm_b16_8, ((uint8_t *)&t434));
                                                            gm_f_store_at_ktabiji((void *)&gm_l69, (void *)NULL, cx, NULL, t428, t429, t430, t431, t435);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t436 = (uint8_t)!((((uint8_t *)&gm_l69))[0] != 0);
                                                        if (t436) {
                                                        } else {
                                                            gm_t76123gfet73g t437 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l69) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t437);
                                                            goto gm_fdone;
                                                        }
                                                        gm_b16_8 t438 = gm_l6;
                                                        gm_f_fill_abmf5g5(t438, ((uint8_t)0ULL));
                                                        {
                                                            GM_ST(uint8_t, (uint8_t *)&gm_l67 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&gm_l67 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&gm_l67 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&gm_l67 + 8, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&gm_l67 + 16, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&gm_l67 + 24, 0);
                                                            ((uint8_t *)&gm_l67)[0] = 0;
                                                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l67 + 8), GM_ZERO(gm_b0_1));
                                                        }
                                                    } else {
                                                        void * t439 = gm_l0;
                                                        gm_t88rcucg1b7uk t440 = gm_l5;
                                                        gm_b16_8 t441 = gm_l6;
                                                        gm_b16_8 t442 = gm_l28;
                                                        gm_b16_8 t443 = GM_LD(gm_b16_8, ((uint8_t *)&t442));
                                                        gm_b0_1 t444 = gm_f_make_some_tvb9ubk((void *)NULL, cx, NULL, t439, t440, t441, t443);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        GM_ST(uint8_t, (uint8_t *)&gm_l67 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&gm_l67 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&gm_l67 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l67 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l67 + 16, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l67 + 24, 0);
                                                        ((uint8_t *)&gm_l67)[0] = 0;
                                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l67 + 8), GM_ZERO(gm_b0_1));
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&gm_l64), ((uint8_t *)&gm_l67), 32);
                                                    }
                                                    goto gm_lb33;
                                                }
gm_lb43:;
                                                {
                                                    uint8_t t445 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                    uint8_t t446 = (uint8_t)(t445 == ((uint8_t)72ULL));
                                                    if (!t446) {
                                                        goto gm_lb44;
                                                    }
                                                    gm_t9qkh0rsooc8d t447 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 4));
                                                    gm_l29 = t447;
                                                    void * t448 = gm_l0;
                                                    gm_t88rcucg1b7uk t449 = gm_l26;
                                                    gm_b16_8 t450 = gm_l28;
                                                    gm_b16_8 t451 = GM_LD(gm_b16_8, ((uint8_t *)&t450));
                                                    unsigned __int128 t452 = gm_f_get_int_pg7p4gc(t448, GM_CONV(gm_csguankko4lmhd, t449), t451);
                                                    gm_l30 = t452;
                                                    void * t453 = gm_l0;
                                                    gm_t88rcucg1b7uk t454 = gm_l26;
                                                    void * t455 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                    uint64_t t456 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t456)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t456, gm_srccp2mbkjs1vn4, 95, 36);
                                                    gm_b16_8 t457 = GM_LD(gm_b16_8, (((uint8_t *)t455) + (uintptr_t)((uint64_t)1ULL) * 16));
                                                    gm_b16_8 t458 = GM_LD(gm_b16_8, ((uint8_t *)&t457));
                                                    unsigned __int128 t459 = gm_f_get_int_pg7p4gc(t453, GM_CONV(gm_csguankko4lmhd, t454), t458);
                                                    gm_l31 = t459;
                                                    void * t460 = gm_l0;
                                                    gm_t88rcucg1b7uk t461 = gm_l26;
                                                    gm_tg5lql6itufk7 t462 = gm_f_int_info_ulcevdv(t460, GM_CONV(gm_csguankko4lmhd, t461));
                                                    gm_l71 = t462;
                                                    uint8_t t463 = (uint8_t)((((uint8_t *)&gm_l71))[8] != 0);
                                                    if (t463) {
                                                        gm_ttovhfee8mf28 t464 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l71));
                                                        gm_l70 = t464;
                                                    } else {
                                                        gm_ttovhfee8mf28 t465;
                                                        GM_ST(uint8_t, (uint8_t *)&t465 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t465 + 2, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t465 + 0), ((uint8_t)0));
                                                        GM_ST(uint32_t, ((uint8_t *)&t465 + 4), ((uint32_t)0ULL));
                                                        gm_l70 = t465;
                                                    }
                                                    gm_ttovhfee8mf28 t466 = gm_l70;
                                                    gm_l72 = t466;
                                                    uint8_t t467 = GM_LD(uint8_t, ((uint8_t *)&gm_l72));
                                                    gm_l32 = t467;
                                                    {
                                                        {
                                                            uint8_t t468 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                                            uint8_t t469 = (uint8_t)(t468 == ((uint8_t)0ULL));
                                                            if (!t469) {
                                                                goto gm_lb46;
                                                            }
                                                            unsigned __int128 t470 = gm_l30;
                                                            unsigned __int128 t471 = gm_l31;
                                                            unsigned __int128 t472 = (unsigned __int128)((unsigned __int128)t470 + (unsigned __int128)t471);
                                                            gm_l33 = t472;
                                                            goto gm_lb45;
                                                        }
gm_lb46:;
                                                        {
                                                            uint8_t t473 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                                            uint8_t t474 = (uint8_t)(t473 == ((uint8_t)1ULL));
                                                            if (!t474) {
                                                                goto gm_lb47;
                                                            }
                                                            unsigned __int128 t475 = gm_l30;
                                                            unsigned __int128 t476 = gm_l31;
                                                            unsigned __int128 t477 = (unsigned __int128)((unsigned __int128)t475 - (unsigned __int128)t476);
                                                            gm_l33 = t477;
                                                            goto gm_lb45;
                                                        }
gm_lb47:;
                                                        {
                                                            uint8_t t478 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                                            uint8_t t479 = (uint8_t)(t478 == ((uint8_t)2ULL));
                                                            if (!t479) {
                                                                goto gm_lb48;
                                                            }
                                                            unsigned __int128 t480 = gm_l30;
                                                            unsigned __int128 t481 = gm_l31;
                                                            unsigned __int128 t482 = (unsigned __int128)(t480 & t481);
                                                            gm_l33 = t482;
                                                            goto gm_lb45;
                                                        }
gm_lb48:;
                                                        {
                                                            uint8_t t483 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                                            uint8_t t484 = (uint8_t)(t483 == ((uint8_t)3ULL));
                                                            if (!t484) {
                                                                goto gm_lb49;
                                                            }
                                                            unsigned __int128 t485 = gm_l30;
                                                            unsigned __int128 t486 = gm_l31;
                                                            unsigned __int128 t487 = (unsigned __int128)(t485 | t486);
                                                            gm_l33 = t487;
                                                            goto gm_lb45;
                                                        }
gm_lb49:;
                                                        {
                                                            uint8_t t488 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                                            uint8_t t489 = (uint8_t)(t488 == ((uint8_t)4ULL));
                                                            if (!t489) {
                                                                goto gm_lb50;
                                                            }
                                                            unsigned __int128 t490 = gm_l30;
                                                            unsigned __int128 t491 = gm_l31;
                                                            unsigned __int128 t492 = (unsigned __int128)(t490 ^ t491);
                                                            gm_l33 = t492;
                                                            goto gm_lb45;
                                                        }
gm_lb50:;
                                                        {
                                                            uint8_t t493 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                                            uint8_t t494 = (uint8_t)(t493 == ((uint8_t)5ULL));
                                                            if (!t494) {
                                                                goto gm_lb51;
                                                            }
                                                            uint8_t t495 = gm_l32;
                                                            if (t495) {
                                                                unsigned __int128 t496 = gm_l31;
                                                                __int128 t497;
                                                                memset(&t497, 0, sizeof t497); memcpy(&t497, ((uint8_t *)&t496), sizeof t497 < 16 ? sizeof t497 : 16);
                                                                unsigned __int128 t498 = gm_l30;
                                                                __int128 t499;
                                                                memset(&t499, 0, sizeof t499); memcpy(&t499, ((uint8_t *)&t498), sizeof t499 < 16 ? sizeof t499 : 16);
                                                                uint8_t t500 = (t497 > t499);
                                                                gm_l75 = t500;
                                                            } else {
                                                                gm_l75 = ((uint8_t)0);
                                                            }
                                                            uint8_t t501 = gm_l75;
                                                            if (t501) {
                                                                gm_l74 = ((uint8_t)1);
                                                            } else {
                                                                uint8_t t502 = gm_l32;
                                                                uint8_t t503 = (uint8_t)!t502;
                                                                if (t503) {
                                                                    unsigned __int128 t504 = gm_l31;
                                                                    unsigned __int128 t505 = gm_l30;
                                                                    uint8_t t506 = (t504 > t505);
                                                                    gm_l76 = t506;
                                                                } else {
                                                                    gm_l76 = ((uint8_t)0);
                                                                }
                                                                uint8_t t507 = gm_l76;
                                                                gm_l74 = t507;
                                                            }
                                                            uint8_t t508 = gm_l74;
                                                            if (t508) {
                                                                unsigned __int128 t509 = gm_l31;
                                                                gm_l73 = t509;
                                                            } else {
                                                                unsigned __int128 t510 = gm_l30;
                                                                gm_l73 = t510;
                                                            }
                                                            unsigned __int128 t511 = gm_l73;
                                                            gm_l33 = t511;
                                                            goto gm_lb45;
                                                        }
gm_lb51:;
                                                        {
                                                            uint8_t t512 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                                            uint8_t t513 = (uint8_t)(t512 == ((uint8_t)6ULL));
                                                            if (!t513) {
                                                                goto gm_lb52;
                                                            }
                                                            uint8_t t514 = gm_l32;
                                                            if (t514) {
                                                                unsigned __int128 t515 = gm_l31;
                                                                __int128 t516;
                                                                memset(&t516, 0, sizeof t516); memcpy(&t516, ((uint8_t *)&t515), sizeof t516 < 16 ? sizeof t516 : 16);
                                                                unsigned __int128 t517 = gm_l30;
                                                                __int128 t518;
                                                                memset(&t518, 0, sizeof t518); memcpy(&t518, ((uint8_t *)&t517), sizeof t518 < 16 ? sizeof t518 : 16);
                                                                uint8_t t519 = (t516 < t518);
                                                                gm_l79 = t519;
                                                            } else {
                                                                gm_l79 = ((uint8_t)0);
                                                            }
                                                            uint8_t t520 = gm_l79;
                                                            if (t520) {
                                                                gm_l78 = ((uint8_t)1);
                                                            } else {
                                                                uint8_t t521 = gm_l32;
                                                                uint8_t t522 = (uint8_t)!t521;
                                                                if (t522) {
                                                                    unsigned __int128 t523 = gm_l31;
                                                                    unsigned __int128 t524 = gm_l30;
                                                                    uint8_t t525 = (t523 < t524);
                                                                    gm_l80 = t525;
                                                                } else {
                                                                    gm_l80 = ((uint8_t)0);
                                                                }
                                                                uint8_t t526 = gm_l80;
                                                                gm_l78 = t526;
                                                            }
                                                            uint8_t t527 = gm_l78;
                                                            if (t527) {
                                                                unsigned __int128 t528 = gm_l31;
                                                                gm_l77 = t528;
                                                            } else {
                                                                unsigned __int128 t529 = gm_l30;
                                                                gm_l77 = t529;
                                                            }
                                                            unsigned __int128 t530 = gm_l77;
                                                            gm_l33 = t530;
                                                            goto gm_lb45;
                                                        }
gm_lb52:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srccp2mbkjs1vn4, 97, 27);
                                                    }
gm_lb45:;
                                                    void * t531 = gm_l0;
                                                    void * t532 = gm_l0;
                                                    gm_t88rcucg1b7uk t533 = gm_l26;
                                                    uint64_t t534 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t532, t533);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t535 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t531, t534);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l34 = t535;
                                                    void * t536 = gm_l0;
                                                    gm_b16_8 t537 = gm_l34;
                                                    unsigned __int128 t538 = gm_l33;
                                                    gm_f_put_uint_cddin99(t536, t537, t538);
                                                    {
                                                        void * t539 = gm_l0;
                                                        gm_tl874t2atnlh3 t540 = gm_l1;
                                                        uint64_t t541 = gm_l25;
                                                        uint64_t t542 = gm_l27;
                                                        gm_b16_8 t543 = gm_l34;
                                                        gm_b16_8 t544 = GM_LD(gm_b16_8, ((uint8_t *)&t543));
                                                        gm_f_store_at_ktabiji((void *)&gm_l81, (void *)NULL, cx, NULL, t539, t540, t541, t542, t544);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t545 = (uint8_t)!((((uint8_t *)&gm_l81))[0] != 0);
                                                    if (t545) {
                                                    } else {
                                                        gm_t76123gfet73g t546 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l81) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t546);
                                                        goto gm_fdone;
                                                    }
                                                    gm_b16_8 t547 = gm_l6;
                                                    gm_b16_8 t548 = gm_l28;
                                                    gm_b16_8 t549 = GM_LD(gm_b16_8, ((uint8_t *)&t548));
                                                    gm_f_copy_from_f7j6p05(t547, t549);
                                                    {
                                                        GM_ST(uint8_t, (uint8_t *)&gm_l64 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&gm_l64 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&gm_l64 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 16, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 24, 0);
                                                        ((uint8_t *)&gm_l64)[0] = 0;
                                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 8), GM_ZERO(gm_b0_1));
                                                    }
                                                    goto gm_lb33;
                                                }
gm_lb44:;
                                            }
                                            {
                                                {
                                                    GM_ST(uint8_t, (uint8_t *)&gm_l64 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&gm_l64 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&gm_l64 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l64 + 8, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l64 + 16, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l64 + 24, 0);
                                                    ((uint8_t *)&gm_l64)[0] = 0;
                                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 8), GM_ZERO(gm_b0_1));
                                                    goto gm_lb33;
                                                }
gm_lb53:;
                                                gm_trap("no match arm matched the scrutinee", gm_srccp2mbkjs1vn4, 78, 9);
                                            }
                                        }
gm_lb33:;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l61), ((uint8_t *)&gm_l64), 32);
                                        goto gm_lb31;
                                    }
                                }
gm_lb32:;
                            }
                            {
                                void * t550 = gm_l0;
                                gm_tl874t2atnlh3 t551 = gm_l1;
                                gm_b16_8 t552;
                                GM_ST(void *, (uint8_t *)&t552, (void *)(gm_s8pst1ovjhtbk));
                                GM_ST(uintptr_t, (uint8_t *)&t552 + 8, (uintptr_t)(70));
                                gm_t76123gfet73g t553;
                                gm_f_trap_qh84l9d((void *)&t553, (void *)NULL, cx, NULL, t550, t551, t552);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t553);
                                goto gm_fdone;
                                gm_l61 = GM_ZERO(gm_tcfa6l7reoosn);
                            }
                        }
gm_lb31:;
                    }
                    {
                        memmove(((uint8_t *)&gm_l53), ((uint8_t *)&gm_l61), 32);
                        goto gm_lb1;
                    }
                }
gm_lb22:;
            }
            {
                {
                    uint8_t t554 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t555 = (uint8_t)(t554 == ((uint8_t)73ULL));
                    if (!t555) {
                        goto gm_lb54;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                    ((uint8_t *)&gm_l53)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l53 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb54:;
                {
                    uint8_t t556 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t557 = (uint8_t)(t556 == ((uint8_t)86ULL));
                    if (!t557) {
                        goto gm_lb55;
                    }
                    {
                        {
                            {
                                void * t558 = gm_l0;
                                void * t559 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t560 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t560)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t560, gm_srccp2mbkjs1vn4, 116, 34);
                                void * t561 = GM_LD(void *, (((uint8_t *)t559) + (uintptr_t)((uint64_t)0ULL) * 8));
                                gm_t88rcucg1b7uk t562 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t561) + 56));
                                gm_f_kind_htv6093((void *)&gm_l83, t558, GM_CONV(gm_csguankko4lmhd, t562));
                            }
                            uint8_t t563 = GM_LD(uint8_t, (((uint8_t *)&gm_l83) + 0));
                            uint8_t t564 = (uint8_t)(t563 == ((uint8_t)10ULL));
                            if (!t564) {
                                goto gm_lb57;
                            }
                            gm_t88rcucg1b7uk t565 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l83) + 8) + 4));
                            gm_l35 = t565;
                            void * t566 = gm_l0;
                            void * t567 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t568 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t568)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t568, gm_srccp2mbkjs1vn4, 117, 28);
                            gm_b16_8 t569 = GM_LD(gm_b16_8, (((uint8_t *)t567) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_b16_8 t570 = GM_LD(gm_b16_8, ((uint8_t *)&t569));
                            gm_t2lqu8jsj511d t571 = gm_f_slice_parts_1se5hu4(t566, t570);
                            gm_l36 = t571;
                            void * t572 = gm_l0;
                            void * t573 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t574 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t574)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t574, gm_srccp2mbkjs1vn4, 118, 28);
                            gm_b16_8 t575 = GM_LD(gm_b16_8, (((uint8_t *)t573) + (uintptr_t)((uint64_t)1ULL) * 16));
                            gm_b16_8 t576 = GM_LD(gm_b16_8, ((uint8_t *)&t575));
                            gm_t2lqu8jsj511d t577 = gm_f_slice_parts_1se5hu4(t572, t576);
                            gm_l37 = t577;
                            uint64_t t578 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                            void * t579 = gm_l0;
                            gm_t88rcucg1b7uk t580 = gm_l35;
                            uint64_t t581 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t579, t580);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t r582; bool o583 = __builtin_mul_overflow(t578, t581, &r582);
                            if (o583) gm_trap("integer overflow in `*`", gm_srccp2mbkjs1vn4, 119, 14);
                            uint64_t t584 = r582;
                            gm_l38 = t584;
                            uint64_t t585 = gm_l38;
                            uint8_t t586 = ((t585 == ((uint64_t)0ULL)));
                            if (t586) {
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
                            {
                                void * t587 = gm_l0;
                                void * t588 = (void *)(((uint8_t *)t587) + 112);
                                uint64_t t589 = GM_LD(uint64_t, ((uint8_t *)&gm_l37));
                                uint64_t t590 = gm_l38;
                                gm_f_read_u6r4vns((void *)&gm_l84, t588, t589, t590, ((uint64_t)1ULL));
                            }
                            uint8_t t591 = (uint8_t)!((((uint8_t *)&gm_l84))[0] != 0);
                            if (t591) {
                                gm_b16_8 t592 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l84) + 8));
                                gm_l40 = t592;
                            } else {
                                {
                                    memmove(((uint8_t *)&F.l39), (((uint8_t *)&gm_l84) + 8), 40);
                                }
                                {
                                    void * t593 = gm_l0;
                                    gm_tl874t2atnlh3 t594 = gm_l1;
                                    gm_t76123gfet73g t595;
                                    gm_f_mem_trap_ecogko0((void *)&t595, (void *)NULL, cx, NULL, t593, t594, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l39)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t595);
                                    goto gm_fdone;
                                }
                            }
                            void * t596 = gm_l0;
                            uint64_t t597 = gm_l38;
                            gm_b16_8 t598 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t596, t597);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l41 = t598;
                            gm_b16_8 t599 = gm_l41;
                            gm_b16_8 t600 = gm_l40;
                            gm_b16_8 t601 = GM_LD(gm_b16_8, ((uint8_t *)&t600));
                            gm_f_copy_from_f7j6p05(t599, t601);
                            {
                                void * t602 = gm_l0;
                                void * t603 = (void *)(((uint8_t *)t602) + 112);
                                uint64_t t604 = GM_LD(uint64_t, ((uint8_t *)&gm_l36));
                                gm_b16_8 t605 = gm_l41;
                                gm_b16_8 t606 = GM_LD(gm_b16_8, ((uint8_t *)&t605));
                                gm_f_write_5gub0ul((void *)&gm_l85, t603, t604, t606, ((uint64_t)1ULL));
                            }
                            uint8_t t607 = (uint8_t)!((((uint8_t *)&gm_l85))[0] != 0);
                            if (t607) {
                            } else {
                                {
                                    memmove(((uint8_t *)&F.l42), (((uint8_t *)&gm_l85) + 8), 40);
                                }
                                {
                                    void * t608 = gm_l0;
                                    gm_tl874t2atnlh3 t609 = gm_l1;
                                    gm_t76123gfet73g t610;
                                    gm_f_mem_trap_ecogko0((void *)&t610, (void *)NULL, cx, NULL, t608, t609, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l42)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t610);
                                    goto gm_fdone;
                                }
                            }
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l82 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l82 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l82 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l82 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l82 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l82 + 24, 0);
                                ((uint8_t *)&gm_l82)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l82 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb56;
                        }
gm_lb57:;
                        {
                            void * t611 = gm_l0;
                            gm_tl874t2atnlh3 t612 = gm_l1;
                            gm_b16_8 t613;
                            GM_ST(void *, (uint8_t *)&t613, (void *)(gm_sp0ag7curvl4o));
                            GM_ST(uintptr_t, (uint8_t *)&t613 + 8, (uintptr_t)(41));
                            gm_t76123gfet73g t614;
                            gm_f_trap_qh84l9d((void *)&t614, (void *)NULL, cx, NULL, t611, t612, t613);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t614);
                            goto gm_fdone;
                        }
                        gm_l82 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
gm_lb56:;
                    memmove(((uint8_t *)&gm_l53), ((uint8_t *)&gm_l82), 32);
                    goto gm_lb1;
                }
gm_lb55:;
            }
            {
                {
                    uint8_t t615 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t616 = (uint8_t)(t615 == ((uint8_t)64ULL));
                    if (!t616) {
                        goto gm_lb58;
                    }
                    void * t617 = gm_l0;
                    void * t618 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t619 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t619)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t619, gm_srccp2mbkjs1vn4, 128, 23);
                    gm_b16_8 t620 = GM_LD(gm_b16_8, (((uint8_t *)t618) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t621 = GM_LD(gm_b16_8, ((uint8_t *)&t620));
                    uint64_t t622 = gm_f_ptr_of_b77b4c9(t617, t621);
                    gm_l43 = t622;
                    gm_l44 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            if (!((uint8_t)1)) {
                                goto gm_lb59;
                            }
                            {
                                void * t623 = gm_l0;
                                void * t624 = (void *)(((uint8_t *)t623) + 112);
                                uint64_t t625 = gm_l43;
                                uint64_t t626 = gm_l44;
                                uint64_t r627; bool o628 = __builtin_add_overflow(t625, t626, &r627);
                                if (o628) gm_trap("integer overflow in `+`", gm_srccp2mbkjs1vn4, 131, 29);
                                uint64_t t629 = r627;
                                gm_f_read_u6r4vns((void *)&gm_l86, t624, t629, ((uint64_t)1ULL), ((uint64_t)1ULL));
                                uint8_t t630 = (uint8_t)!((((uint8_t *)&gm_l86))[0] != 0);
                                if (t630) {
                                    gm_b16_8 t631 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l86) + 8));
                                    gm_l46 = t631;
                                } else {
                                    {
                                        memmove(((uint8_t *)&F.l45), (((uint8_t *)&gm_l86) + 8), 40);
                                    }
                                    {
                                        void * t632 = gm_l0;
                                        gm_tl874t2atnlh3 t633 = gm_l1;
                                        gm_t76123gfet73g t634;
                                        gm_f_mem_trap_ecogko0((void *)&t634, (void *)NULL, cx, NULL, t632, t633, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l45)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t634);
                                        goto gm_fdone;
                                    }
                                }
                                void * t635 = GM_LD(void *, ((uint8_t *)&gm_l46));
                                uint64_t t636 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t636)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t636, gm_srccp2mbkjs1vn4, 132, 16);
                                uint8_t t637 = GM_LD(uint8_t, (((uint8_t *)t635) + (uintptr_t)((uint64_t)0ULL) * 1));
                                uint8_t t638 = ((t637 == ((uint8_t)0ULL)));
                                if (t638) {
                                    goto gm_lb59;
                                }
                                uint64_t t639 = gm_l44;
                                uint64_t r640; bool o641 = __builtin_add_overflow(t639, ((uint64_t)1ULL), &r640);
                                if (o641) gm_trap("integer overflow in `+`", gm_srccp2mbkjs1vn4, 133, 13);
                                uint64_t t642 = r640;
                                gm_l44 = t642;
                            }
gm_lb61:;
                        }
                    }
gm_lb59:;
                    void * t643 = gm_l0;
                    gm_b16_8 t644 = gm_l6;
                    uint64_t t645 = gm_l44;
                    gm_f_put_u64_irp77r2(t643, t644, t645);
                    GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                    ((uint8_t *)&gm_l53)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l53 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb58:;
                {
                    {
                        {
                            uint8_t t646 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t647 = (uint8_t)(t646 == ((uint8_t)62ULL));
                            if (!t647) {
                                goto gm_lb64;
                            }
                            goto gm_lb63;
                        }
gm_lb64:;
                        {
                            uint8_t t648 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t649 = (uint8_t)(t648 == ((uint8_t)63ULL));
                            if (!t649) {
                                goto gm_lb65;
                            }
                            goto gm_lb63;
                        }
gm_lb65:;
                        goto gm_lb62;
                    }
gm_lb63:;
                    gm_t15hmfia7l7vj t650 = gm_l2;
                    uint8_t t651 = GM_LD(uint8_t, (((uint8_t *)&t650) + 0));
                    uint8_t t652 = (uint8_t)((t651 == ((uint8_t)62ULL)));
                    gm_t15hmfia7l7vj t653;
                    GM_ST(uint8_t, (uint8_t *)&t653 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t653 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t653 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t653 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t653 + 0), ((uint8_t)62ULL));
                    if (t652) {
                        gm_t88rcucg1b7uk t654 = gm_l5;
                        gm_l47 = t654;
                    } else {
                        void * t655 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t656 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t656)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t656, gm_srccp2mbkjs1vn4, 138, 48);
                        void * t657 = GM_LD(void *, (((uint8_t *)t655) + (uintptr_t)((uint64_t)0ULL) * 8));
                        gm_t88rcucg1b7uk t658 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t657) + 56));
                        gm_l47 = t658;
                    }
                    void * t659 = gm_l0;
                    gm_t15hmfia7l7vj t660 = gm_l2;
                    uint8_t t661 = GM_LD(uint8_t, (((uint8_t *)&t660) + 0));
                    uint8_t t662 = (uint8_t)((t661 == ((uint8_t)62ULL)));
                    gm_t15hmfia7l7vj t663;
                    GM_ST(uint8_t, (uint8_t *)&t663 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t663 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t663 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t663 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t663 + 0), ((uint8_t)62ULL));
                    if (t662) {
                        void * t664 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t665 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t665)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t665, gm_srccp2mbkjs1vn4, 139, 50);
                        gm_b16_8 t666 = GM_LD(gm_b16_8, (((uint8_t *)t664) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t667 = GM_LD(gm_b16_8, ((uint8_t *)&t666));
                        gm_l87 = t667;
                    } else {
                        void * t668 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t669 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t669)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t669, gm_srccp2mbkjs1vn4, 139, 60);
                        gm_b16_8 t670 = GM_LD(gm_b16_8, (((uint8_t *)t668) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t671 = GM_LD(gm_b16_8, ((uint8_t *)&t670));
                        gm_l87 = t671;
                    }
                    gm_b16_8 t672 = gm_l87;
                    gm_t2lqu8jsj511d t673 = gm_f_slice_parts_1se5hu4(t659, t672);
                    gm_l48 = t673;
                    {
                        {
                            {
                                void * t674 = gm_l0;
                                gm_t88rcucg1b7uk t675 = gm_l47;
                                gm_f_kind_htv6093((void *)&gm_l89, t674, GM_CONV(gm_csguankko4lmhd, t675));
                            }
                            uint8_t t676 = GM_LD(uint8_t, (((uint8_t *)&gm_l89) + 0));
                            uint8_t t677 = (uint8_t)(t676 == ((uint8_t)11ULL));
                            if (!t677) {
                                goto gm_lb67;
                            }
                            uint64_t t678 = GM_LD(uint64_t, (((uint8_t *)&gm_l89) + 8));
                            gm_l49 = t678;
                            gm_t88rcucg1b7uk t679 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l89) + 8) + 8));
                            gm_l50 = t679;
                            {
                                {
                                    uint64_t t680 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                    uint64_t t681 = gm_l49;
                                    uint8_t t682 = (t680 < t681);
                                    if (!t682) {
                                        goto gm_lb69;
                                    }
                                    void * t683 = gm_l0;
                                    uint8_t t684 = gm_f_fast_23em7sv(t683);
                                    uint8_t t685 = (uint8_t)!t684;
                                    if (!t685) {
                                        goto gm_lb69;
                                    }
                                    gm_t15hmfia7l7vj t686 = gm_l2;
                                    uint8_t t687 = GM_LD(uint8_t, (((uint8_t *)&t686) + 0));
                                    uint8_t t688 = (uint8_t)((t687 == ((uint8_t)62ULL)));
                                    gm_t15hmfia7l7vj t689;
                                    GM_ST(uint8_t, (uint8_t *)&t689 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t689 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t689 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t689 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t689 + 0), ((uint8_t)62ULL));
                                    if (t688) {
                                        gm_b16_8 t690;
                                        GM_ST(void *, (uint8_t *)&t690, (void *)(gm_sqfrv3g5v9m2n));
                                        GM_ST(uintptr_t, (uint8_t *)&t690 + 8, (uintptr_t)(4));
                                        gm_l51 = t690;
                                    } else {
                                        gm_b16_8 t691;
                                        GM_ST(void *, (uint8_t *)&t691, (void *)(gm_s0ugop4l95o1j));
                                        GM_ST(uintptr_t, (uint8_t *)&t691 + 8, (uintptr_t)(5));
                                        gm_l51 = t691;
                                    }
                                    {
                                        void * t692 = gm_l0;
                                        gm_tl874t2atnlh3 t693 = gm_l1;
                                        gm_b16_8 t694 = gm_l51;
                                        uint64_t t695 = gm_l49;
                                        uint64_t t696 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                        gm_tgbgti82mf879 t697;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t697 + 0), t694);
                                        GM_ST(uint64_t, ((uint8_t *)&t697 + 16), t695);
                                        GM_ST(uint64_t, ((uint8_t *)&t697 + 24), t696);
                                        gm_b16_8 t698 = gm_f_format_37g0gks((void *)NULL, cx, NULL, &t697);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t699 = GM_LD(gm_b16_8, ((uint8_t *)&t698));
                                        gm_t76123gfet73g t700;
                                        gm_f_trap_qh84l9d((void *)&t700, (void *)NULL, cx, NULL, t692, t693, t699);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t700);
                                        goto gm_fdone;
                                    }
                                }
gm_lb69:;
                            }
gm_lb68:;
                            void * t701 = gm_l0;
                            gm_t88rcucg1b7uk t702 = gm_l50;
                            uint64_t t703 = gm_f_align_15fjgq1((void *)NULL, cx, NULL, t701, t702);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l52 = t703;
                            gm_t15hmfia7l7vj t704 = gm_l2;
                            uint8_t t705 = GM_LD(uint8_t, (((uint8_t *)&t704) + 0));
                            uint8_t t706 = (uint8_t)((t705 == ((uint8_t)62ULL)));
                            gm_t15hmfia7l7vj t707;
                            GM_ST(uint8_t, (uint8_t *)&t707 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t707 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t707 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t707 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t707 + 0), ((uint8_t)62ULL));
                            if (t706) {
                                {
                                    void * t708 = gm_l0;
                                    gm_tl874t2atnlh3 t709 = gm_l1;
                                    uint64_t t710 = GM_LD(uint64_t, ((uint8_t *)&gm_l48));
                                    uint64_t t711 = gm_l52;
                                    gm_b16_8 t712 = gm_l6;
                                    gm_f_load_at_6u81jcc((void *)&gm_l91, (void *)NULL, cx, NULL, t708, t709, t710, t711, t712);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t713 = (uint8_t)!((((uint8_t *)&gm_l91))[0] != 0);
                                if (t713) {
                                } else {
                                    gm_t76123gfet73g t714 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l91) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t714);
                                    goto gm_fdone;
                                }
                                {
                                    GM_ST(uint8_t, (uint8_t *)&gm_l90 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&gm_l90 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&gm_l90 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l90 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l90 + 16, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l90 + 24, 0);
                                    ((uint8_t *)&gm_l90)[0] = 0;
                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l90 + 8), GM_ZERO(gm_b0_1));
                                }
                            } else {
                                {
                                    void * t715 = gm_l0;
                                    gm_tl874t2atnlh3 t716 = gm_l1;
                                    uint64_t t717 = GM_LD(uint64_t, ((uint8_t *)&gm_l48));
                                    uint64_t t718 = gm_l52;
                                    void * t719 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t720 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t720)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t720, gm_srccp2mbkjs1vn4, 146, 105);
                                    gm_b16_8 t721 = GM_LD(gm_b16_8, (((uint8_t *)t719) + (uintptr_t)((uint64_t)0ULL) * 16));
                                    gm_b16_8 t722 = GM_LD(gm_b16_8, ((uint8_t *)&t721));
                                    gm_f_store_at_ktabiji((void *)&gm_l92, (void *)NULL, cx, NULL, t715, t716, t717, t718, t722);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t723 = (uint8_t)!((((uint8_t *)&gm_l92))[0] != 0);
                                if (t723) {
                                } else {
                                    gm_t76123gfet73g t724 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l92) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t724);
                                    goto gm_fdone;
                                }
                                {
                                    GM_ST(uint8_t, (uint8_t *)&gm_l90 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&gm_l90 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&gm_l90 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l90 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l90 + 16, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l90 + 24, 0);
                                    ((uint8_t *)&gm_l90)[0] = 0;
                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l90 + 8), GM_ZERO(gm_b0_1));
                                }
                            }
                            {
                                memmove(((uint8_t *)&gm_l88), ((uint8_t *)&gm_l90), 32);
                            }
                            goto gm_lb66;
                        }
gm_lb67:;
                        {
                            void * t725 = gm_l0;
                            gm_tl874t2atnlh3 t726 = gm_l1;
                            gm_b16_8 t727;
                            GM_ST(void *, (uint8_t *)&t727, (void *)(gm_s2qp8mqi0c2le));
                            GM_ST(uintptr_t, (uint8_t *)&t727 + 8, (uintptr_t)(47));
                            gm_t76123gfet73g t728;
                            gm_f_trap_qh84l9d((void *)&t728, (void *)NULL, cx, NULL, t725, t726, t727);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t728);
                            goto gm_fdone;
                        }
                        gm_l88 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
gm_lb66:;
                    memmove(((uint8_t *)&gm_l53), ((uint8_t *)&gm_l88), 32);
                    goto gm_lb1;
                }
gm_lb62:;
            }
            {
                {
                    {
                        void * t729 = gm_l0;
                        gm_tl874t2atnlh3 t730 = gm_l1;
                        gm_b16_8 t731;
                        GM_ST(void *, (uint8_t *)&t731, (void *)(gm_s1gjt02j7um1i));
                        GM_ST(uintptr_t, (uint8_t *)&t731 + 8, (uintptr_t)(36));
                        gm_t76123gfet73g t732;
                        gm_f_trap_qh84l9d((void *)&t732, (void *)NULL, cx, NULL, t729, t730, t731);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                        ((uint8_t *)&gm_l53)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l53 + 8), t732);
                    }
                    goto gm_lb1;
                }
gm_lb70:;
                gm_trap("no match arm matched the scrutinee", gm_srccp2mbkjs1vn4, 9, 144);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l53), 32);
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
inline __attribute__((aligned(4))) void gm_f_tag_site_msl07u1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t2lqu8jsj511d a2, uint64_t a3, uint64_t a4) {
    struct gm_fr_tag_site_msl07u1 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t2lqu8jsj511d gm_l2; /* file */
    uint64_t gm_l3; /* line */
    uint64_t gm_l4; /* column */
    gm_b16_8 gm_l6; /* name */
    GM_STACK_CHECK(&F, 378u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_b16_8 gm_l7;
    gm_t934k1j7u70ct gm_l8;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(0));
        gm_l6 = t4;
    } else {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 112);
        uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_f_read_u6r4vns((void *)&gm_l8, t6, t7, t8, ((uint64_t)1ULL));
        uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
        if (t9) {
            gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
            gm_l7 = t10;
        } else {
            {
                memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l8) + 8), 40);
            }
            {
                void * t11 = gm_l0;
                gm_tl874t2atnlh3 t12 = gm_l1;
                gm_t76123gfet73g t13;
                gm_f_mem_trap_ecogko0((void *)&t13, (void *)NULL, cx, NULL, t11, t12, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l5)));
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
        gm_b16_8 t14 = gm_l7;
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        gm_l6 = t15;
    }
    {
        gm_b16_8 t16 = gm_l6;
        uint64_t t17 = gm_l3;
        uint64_t t18 = gm_l4;
        gm_tgbgti82mf879 t19;
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 0), t16);
        GM_ST(uint64_t, ((uint8_t *)&t19 + 16), t17);
        GM_ST(uint64_t, ((uint8_t *)&t19 + 24), t18);
        gm_b16_8 t20 = gm_f_format_bv13gdl((void *)NULL, cx, NULL, &t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 8), t21);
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
