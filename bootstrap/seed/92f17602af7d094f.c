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
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[12]; unsigned __int128 f1; } gm_tl5jbgvjjt15g;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; } gm_tpfol4ocdvoij;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tfbnciphf3261 v1; gm_tl5jbgvjjt15g v2; gm_t88rcucg1b7uk v3; gm_t88rcucg1b7uk v4; } f1; } gm_t7b7esi3n9r90;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tl5jbgvjjt15g) == 32 && _Alignof(gm_tl5jbgvjjt15g) == 16 && offsetof(gm_tl5jbgvjjt15g, f0) == 0 && offsetof(gm_tl5jbgvjjt15g, f1) == 16, "layout of `(ty: Ty, bits: u128)`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { void * f0; void * f1; gm_trqfvmjtt4sij f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_trqfvmjtt4sij f6; uint32_t f7; uint8_t pe[4]; } gm_tp47bve3dmstt;
_Static_assert(sizeof(gm_tpfol4ocdvoij) == 32 && _Alignof(gm_tpfol4ocdvoij) == 8 && offsetof(gm_tpfol4ocdvoij, f0) == 0 && offsetof(gm_tpfol4ocdvoij, f1) == 16 && offsetof(gm_tpfol4ocdvoij, f2) == 28, "layout of `(name: string, span: Span, ty: Ty)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; uint64_t v2; gm_tpfol4ocdvoij v3; uint32_t v4; } f1; } gm_tu78tssgij60g;
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { gm_t7b7esi3n9r90 f0; uint64_t f1; uint8_t pe[8]; } gm_t592joge1j4uv;
_Static_assert(sizeof(gm_t7b7esi3n9r90) == 48 && _Alignof(gm_t7b7esi3n9r90) == 16 && offsetof(gm_t7b7esi3n9r90, f0) == 0 && offsetof(gm_t7b7esi3n9r90, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t419mo45g7j0a v0; gm_t7b7esi3n9r90 v1; } f1; } gm_t9i04n6j2d1gi;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; } gm_tf4lk4crue8vt;
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t pe[15]; } gm_tf8kfhcnval78;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
typedef struct { gm_tu78tssgij60g f0; gm_b16_8 f1; } gm_tlg23kb3oj23s;
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_t7b7esi3n9r90 v1; gm_t419mo45g7j0a v2; } f1; } gm_tllthq21h2f0k;
typedef struct { gm_b16_8 f0; gm_t7b7esi3n9r90 f1; } gm_tmvmieab1acso;
_Static_assert(sizeof(gm_tp47bve3dmstt) == 224 && _Alignof(gm_tp47bve3dmstt) == 8 && offsetof(gm_tp47bve3dmstt, f0) == 0 && offsetof(gm_tp47bve3dmstt, f1) == 8 && offsetof(gm_tp47bve3dmstt, f2) == 16 && offsetof(gm_tp47bve3dmstt, f3) == 56 && offsetof(gm_tp47bve3dmstt, f4) == 96 && offsetof(gm_tp47bve3dmstt, f5) == 136 && offsetof(gm_tp47bve3dmstt, f6) == 176 && offsetof(gm_tp47bve3dmstt, f7) == 216, "layout of `Verifier`");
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
struct gm_fr_check_define_00335ri {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_check_inst_l48k34t {
    gm_frame h;
    gm_t7b7esi3n9r90 l4; /* x */
    gm_tlg23kb3oj23s l6; /* p */
    gm_tlg23kb3oj23s l7; /* p */
    gm_tlg23kb3oj23s l8; /* p */
    gm_tlg23kb3oj23s l9; /* p */
    gm_t7b7esi3n9r90 l10; /* a */
    gm_t7b7esi3n9r90 l11; /* b */
    gm_t7b7esi3n9r90 l12; /* a */
    gm_t7b7esi3n9r90 l13; /* b */
    gm_t7b7esi3n9r90 l14; /* a */
    gm_t7b7esi3n9r90 l15; /* a */
    gm_t7b7esi3n9r90 l20; /* x */
    gm_tllthq21h2f0k l21; /* c */
    gm_t7b7esi3n9r90 l23; /* x */
    gm_t7b7esi3n9r90 l26; /* x */
    gm_tf8kfhcnval78 l27; /* x */
    gm_tf8kfhcnval78 l28; /* x */
    gm_t7b7esi3n9r90 l29; /* y */
    gm_tlg23kb3oj23s l30; /* p */
    gm_t7b7esi3n9r90 l31; /* x */
    gm_tkj0hg83g38nr l32; /* c */
    gm_t7b7esi3n9r90 l33; /* a */
    gm_t7b7esi3n9r90 l34; /* b */
    gm_t7b7esi3n9r90 l36; /* lo */
    gm_t7b7esi3n9r90 l37; /* hi */
    gm_tf8kfhcnval78 l38; /* len */
    gm_t7b7esi3n9r90 l39; /* x */
    gm_t7b7esi3n9r90 l40; /* present */
    gm_tlg23kb3oj23s l41; /* p */
    gm_t7b7esi3n9r90 l42; /* x */
    gm_t7b7esi3n9r90 l43; /* ptr */
    gm_t7b7esi3n9r90 l44; /* lo */
    gm_t7b7esi3n9r90 l45; /* hi */
    gm_t9i04n6j2d1gi l46; /* sink */
    gm_tf8kfhcnval78 l48; /* table */
    gm_t7b7esi3n9r90 l49; /* x */
    gm_t7b7esi3n9r90 l52; /* x */
    gm_t7b7esi3n9r90 l53; /* x */
    gm_t7b7esi3n9r90 l58; /* c */
    gm_t7b7esi3n9r90 l62; /* c */
    gm_tf8kfhcnval78 l64; /* x */
    gm_t7b7esi3n9r90 l65; /* y */
    gm_t7b7esi3n9r90 l67; /* x */
    gm_tf8kfhcnval78 l68; /* x */
    gm_t7b7esi3n9r90 l69; /* y */
    gm_t7b7esi3n9r90 l70; /* a */
    gm_t7b7esi3n9r90 l71; /* b */
    gm_t7b7esi3n9r90 l72; /* a */
    gm_t7b7esi3n9r90 l73; /* b */
    gm_t7b7esi3n9r90 l74; /* a */
    gm_tf8kfhcnval78 l78; /* on */
    gm_t7b7esi3n9r90 l80; /* x */
    gm_tkgci6o4gktbf l81; /* h */
    gm_t7b7esi3n9r90 l82; /* x */
    gm_t7b7esi3n9r90 l83; /* x */
    gm_tf8kfhcnval78 l84; /* x */
    gm_t7b7esi3n9r90 l85; /* y */
    gm_t7b7esi3n9r90 l86; /* k */
    gm_t7b7esi3n9r90 l87; /* x */
    gm_t7b7esi3n9r90 l88; /* k */
    gm_b0_1 ret;
};
struct gm_fr_check_list_0iaa8b5 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* made */
    gm_b0_1 ret;
};
struct gm_fr_check_place_bjmhj7l {
    gm_frame h;
    gm_tlg23kb3oj23s l1; /* p */
    gm_tfqmtuprvunod l6; /* x */
    gm_t7b7esi3n9r90 l7; /* i */
    gm_t7b7esi3n9r90 l8; /* i */
    gm_b0_1 ret;
};
struct gm_fr_check_read_t3fid3k {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_check_target_flebqpd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_check_value_5jn6ef5 {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_d_type_g8gg2r0 {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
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
struct gm_fr_empty_slice_s1lbe5s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fault_c0tu7v0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_2usi0he {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4itqon1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5496f10 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_akc2snl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bg3na43 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_fkd5jf8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_g1tf15c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gi0picn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_q3eb2dn {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_sbobj14 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s83jn2q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_pop_570g79n {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vd1290p {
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
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_run_verifier_g10feug {
    gm_frame h;
    gm_tp47bve3dmstt l2; /* v */
    gm_b16_8 ret;
};
struct gm_fr_same_type_8j3dhk8 {
    gm_frame h;
    gm_tlg23kb3oj23s l2; /* p */
    gm_b0_1 ret;
};
struct gm_fr_show_8uijkbs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_typed_5uool0u {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* x */
    uint8_t ret;
};
struct gm_fr_verify_i7mfe5h {
    gm_frame h;
    gm_b16_8 ret;
};
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_define_00335ri(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_define_00335ri_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_inst_l48k34t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_inst_l48k34t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_list_0iaa8b5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_list_0iaa8b5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_place_bjmhj7l(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_place_bjmhj7l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_read_t3fid3k(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_read_t3fid3k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_target_flebqpd(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_target_flebqpd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_value_5jn6ef5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_value_5jn6ef5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_d_type_g8gg2r0(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_dst_of_c0rv8d0(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fault_c0tu7v0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fault_c0tu7v0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2usi0he(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2usi0he_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4itqon1(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4itqon1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5496f10(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5496f10_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_akc2snl(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_akc2snl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bg3na43(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bg3na43_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fkd5jf8(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fkd5jf8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g1tf15c(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g1tf15c_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gi0picn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gi0picn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q3eb2dn(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q3eb2dn_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sbobj14(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sbobj14_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_place_type_5jm3hnm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_place_type_5jm3hnm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_run_verifier_g10feug(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_run_verifier_g10feug_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_same_type_8j3dhk8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tkn42u7na3t81 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_same_type_8j3dhk8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tkn42u7na3t81 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint8_t gm_f_typed_5uool0u(void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_typed_5uool0u_c(void * a0, gm_t7b7esi3n9r90 a1);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_value_type_p69quvj(void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_verify_i7mfe5h(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_verify_i7mfe5h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
extern const uint8_t gm_s0963m82avtn1[23];
extern const uint8_t gm_s0ugop4l95o1j[6];
extern const uint8_t gm_s2s14jtsb4380[21];
extern const uint8_t gm_s7jf1bc28tar9[38];
extern const uint8_t gm_s94loquj8r6hq[19];
extern const uint8_t gm_s9sakn2pk9s4e[19];
extern const uint8_t gm_sasnane8pan26[33];
extern const uint8_t gm_sjcsd1e8rp9jn[43];
extern const uint8_t gm_sjrj6qdrion32[35];
extern const uint8_t gm_sk8hc0njn930q[43];
extern const uint8_t gm_sq5ab39u4btdn[41];
extern const uint8_t gm_sqbstqdssta1a[48];
extern const uint8_t gm_sqfrv3g5v9m2n[5];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcpafnhrjbrdqq[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_stcivomuinkhh[21];
extern const gm_tmpl gm_tpl265m7jpg5oed;
extern const gm_tmpl gm_tpl5cgoa6ddohcv;
extern const gm_tmpl gm_tpl63djfct0mcad;
extern const gm_tmpl gm_tpl6r9reg6pnruq;
extern const gm_tmpl gm_tple4r1aumd134l;
extern const gm_tmpl gm_tplfmqnc0q3nc41;
extern const gm_tmpl gm_tplkinjhvj7vqlj;
extern const gm_tmpl gm_tpll408251sp58f;
extern const gm_tmpl gm_tplrd8stfk49gik;
extern const gm_tmpl gm_tpls77qni9k09vc;
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_value_5jn6ef5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_check_value_5jn6ef5 F;
    void * gm_l0; /* v */
    uint32_t gm_l2; /* t */
    GM_STACK_CHECK(&F, 30u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l2 = t6;
            void * t7 = gm_l0;
            uint32_t t8 = gm_l2;
            gm_b0_1 t9 = gm_f_check_read_t3fid3k((void *)NULL, cx, NULL, t7, t8);
            if (gm_unw.kind) {
                goto gm_lad;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_value_5jn6ef5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_check_value_5jn6ef5 F;
    void * gm_l0; /* v */
    uint32_t gm_l2; /* t */
    GM_STACK_CHECK(&F, 30u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l2 = t6;
            void * t7 = gm_l0;
            uint32_t t8 = gm_l2;
            gm_b0_1 t9 = gm_f_check_read_t3fid3k_sso7d0d((void *)NULL, cx, NULL, t7, t8);
            if (gm_unw.kind) {
                goto gm_lad;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s1lbe5s F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fault_c0tu7v0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_fault_c0tu7v0 F;
    void * gm_l0; /* v */
    gm_b16_8 gm_l1; /* text */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fault_c0tu7v0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_fault_c0tu7v0 F;
    void * gm_l0; /* v */
    gm_b16_8 gm_l1; /* text */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 16);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2usi0he(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_2usi0he F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2s14jtsb4380));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpll408251sp58f), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2usi0he_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_2usi0he F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2s14jtsb4380));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpll408251sp58f), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4itqon1(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_4itqon1 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s94loquj8r6hq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl63djfct0mcad), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4itqon1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_4itqon1 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s94loquj8r6hq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl63djfct0mcad), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5496f10(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_5496f10 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stcivomuinkhh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl265m7jpg5oed), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5496f10_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_5496f10 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stcivomuinkhh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl265m7jpg5oed), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_akc2snl(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_akc2snl F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0963m82avtn1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tple4r1aumd134l), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_akc2snl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_akc2snl F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0963m82avtn1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tple4r1aumd134l), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bg3na43(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bg3na43 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7jf1bc28tar9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpls77qni9k09vc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bg3na43_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bg3na43 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7jf1bc28tar9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpls77qni9k09vc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fkd5jf8(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_fkd5jf8 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq5ab39u4btdn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplkinjhvj7vqlj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fkd5jf8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_fkd5jf8 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq5ab39u4btdn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplkinjhvj7vqlj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g1tf15c(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_g1tf15c F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sk8hc0njn930q));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(42));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrd8stfk49gik), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g1tf15c_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_g1tf15c F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sk8hc0njn930q));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(42));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrd8stfk49gik), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gi0picn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gi0picn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjcsd1e8rp9jn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(42));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6r9reg6pnruq), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gi0picn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gi0picn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjcsd1e8rp9jn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(42));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6r9reg6pnruq), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q3eb2dn(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_q3eb2dn F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sasnane8pan26));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfmqnc0q3nc41), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q3eb2dn_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_q3eb2dn F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sasnane8pan26));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfmqnc0q3nc41), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sbobj14(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_sbobj14 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9sakn2pk9s4e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5cgoa6ddohcv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sbobj14_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_sbobj14 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9sakn2pk9s4e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5cgoa6ddohcv), t3);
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
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s83jn2q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s1lbe5s();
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
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s83jn2q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s1lbe5s();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_570g79n F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    uint32_t gm_l2; /* x */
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
        gm_t9805qtonbsag t6;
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
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t8) + (uintptr_t)t14 * 4));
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
    uint32_t t29 = gm_l2;
    gm_t9805qtonbsag t30;
    GM_ST(uint8_t, (uint8_t *)&t30 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t30 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t30), t29);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hkmvuvc((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hkmvuvc_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hkmvuvc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hkmvuvc F;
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
inline __attribute__((aligned(4))) uint8_t gm_f_typed_5uool0u(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_typed_5uool0u F;
    void * gm_l0; /* v */
    uint32_t gm_l2; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 59u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l3;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l2 = t6;
            uint32_t t7 = gm_l2;
            uint64_t t8 = (uint64_t)t7;
            void * t9 = gm_l0;
            void * t10 = GM_LD(void *, (((uint8_t *)t9) + 8));
            uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t10) + 24) + 8));
            uint8_t t12 = (t8 < t11);
            gm_l3 = t12;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)1);
        goto gm_fret;
        gm_l3 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t13 = gm_l3;
    F.ret = t13;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_define_00335ri(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_check_define_00335ri F;
    void * gm_l0; /* v */
    uint32_t gm_l1; /* l */
    GM_STACK_CHECK(&F, 194u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 136) + 8));
    uint8_t t6 = (t3 >= t5);
    if (t6) {
        void * t7 = gm_l0;
        uint32_t t8 = gm_l1;
        gm_t88rcucg1b7uk t9;
        GM_ST(uint32_t, ((uint8_t *)&t9 + 0), t8);
        gm_b16_8 t10 = gm_f_format_4itqon1((void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b0_1 t12 = gm_f_fault_c0tu7v0((void *)NULL, cx, NULL, t7, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 136));
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 136) + 8));
    uint32_t t16 = gm_l1;
    if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcpafnhrjbrdqq, 204, 8);
    uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
    if (t17) {
        void * t18 = gm_l0;
        uint32_t t19 = gm_l1;
        gm_t88rcucg1b7uk t20;
        GM_ST(uint32_t, ((uint8_t *)&t20 + 0), t19);
        gm_b16_8 t21 = gm_f_format_5496f10((void *)NULL, cx, NULL, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
        gm_b0_1 t23 = gm_f_fault_c0tu7v0((void *)NULL, cx, NULL, t18, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, (((uint8_t *)t24) + 136));
    uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t24) + 136) + 8));
    uint32_t t27 = gm_l1;
    if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_srcpafnhrjbrdqq, 205, 5);
    GM_ST(uint8_t, (((uint8_t *)t25) + (uintptr_t)t27 * 1), ((uint8_t)1));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_define_00335ri_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_check_define_00335ri F;
    void * gm_l0; /* v */
    uint32_t gm_l1; /* l */
    GM_STACK_CHECK(&F, 194u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 136) + 8));
    uint8_t t6 = (t3 >= t5);
    if (t6) {
        void * t7 = gm_l0;
        uint32_t t8 = gm_l1;
        gm_t88rcucg1b7uk t9;
        GM_ST(uint32_t, ((uint8_t *)&t9 + 0), t8);
        gm_b16_8 t10 = gm_f_format_4itqon1_sso7d0d((void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b0_1 t12 = gm_f_fault_c0tu7v0_sso7d0d((void *)NULL, cx, NULL, t7, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 136));
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 136) + 8));
    uint32_t t16 = gm_l1;
    if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcpafnhrjbrdqq, 204, 8);
    uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
    if (t17) {
        void * t18 = gm_l0;
        uint32_t t19 = gm_l1;
        gm_t88rcucg1b7uk t20;
        GM_ST(uint32_t, ((uint8_t *)&t20 + 0), t19);
        gm_b16_8 t21 = gm_f_format_5496f10_sso7d0d((void *)NULL, cx, NULL, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
        gm_b0_1 t23 = gm_f_fault_c0tu7v0_sso7d0d((void *)NULL, cx, NULL, t18, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, (((uint8_t *)t24) + 136));
    uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t24) + 136) + 8));
    uint32_t t27 = gm_l1;
    if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_srcpafnhrjbrdqq, 205, 5);
    GM_ST(uint8_t, (((uint8_t *)t25) + (uintptr_t)t27 * 1), ((uint8_t)1));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_check_inst_l48k34t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_check_inst_l48k34t F;
    void * gm_l0; /* v */
    void * gm_l1; /* i */
    uint8_t gm_l2; /* block_body */
    uint32_t gm_l3; /* t */
    uint32_t gm_l5; /* d */
    gm_b16_8 gm_l16; /* args */
    gm_b16_8 gm_l17; /* args */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_b16_8 gm_l22; /* args */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    void * gm_l35; /* s */
    gm_b16_8 gm_l47; /* args */
    gm_b16_8 gm_l50; /* <tmp> */
    uint64_t gm_l51; /* <tmp> */
    uint32_t gm_l54; /* l */
    gm_b16_8 gm_l55; /* body */
    uint32_t gm_l56; /* l */
    gm_b16_8 gm_l57; /* body */
    gm_b16_8 gm_l59; /* then */
    gm_b16_8 gm_l60; /* else_ */
    uint32_t gm_l61; /* l */
    uint32_t gm_l63; /* l */
    gm_b16_8 gm_l66; /* body */
    gm_b16_8 gm_l75; /* body */
    uint32_t gm_l76; /* l */
    gm_b16_8 gm_l77; /* install */
    gm_b16_8 gm_l79; /* body */
    GM_STACK_CHECK(&F, 2661u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l89;
    {
        {
            {
                void * t114 = gm_l1;
                void * t115 = (void *)((uint8_t *)t114);
                gm_t9805qtonbsag t116 = gm_f_dst_of_c0rv8d0(t115);
                gm_l89 = t116;
                uint8_t t117 = (uint8_t)((((uint8_t *)&gm_l89))[4] != 0);
                if (!t117) {
                    goto gm_lb2;
                }
                uint32_t t118 = GM_LD(uint32_t, ((uint8_t *)&gm_l89));
                gm_l3 = t118;
                uint32_t t119 = gm_l3;
                uint64_t t120 = (uint64_t)t119;
                void * t121 = gm_l0;
                uint64_t t122 = GM_LD(uint64_t, ((((uint8_t *)t121) + 56) + 8));
                uint8_t t123 = (t120 >= t122);
                if (t123) {
                    void * t124 = gm_l0;
                    uint32_t t125 = gm_l3;
                    gm_t88rcucg1b7uk t126;
                    GM_ST(uint32_t, ((uint8_t *)&t126 + 0), t125);
                    gm_b16_8 t127 = gm_f_format_akc2snl((void *)NULL, cx, NULL, t126);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
                    gm_b0_1 t129 = gm_f_fault_c0tu7v0((void *)NULL, cx, NULL, t124, t128);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    void * t130 = gm_l0;
                    void * t131 = GM_LD(void *, (((uint8_t *)t130) + 56));
                    uint64_t t132 = GM_LD(uint64_t, ((((uint8_t *)t130) + 56) + 8));
                    uint32_t t133 = gm_l3;
                    if ((uintptr_t)t133 >= (uintptr_t)(t132)) gm_trap_index((uintptr_t)t133, t132, gm_srcpafnhrjbrdqq, 75, 19);
                    uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)t131) + (uintptr_t)t133 * 1));
                    if (t134) {
                        void * t135 = gm_l0;
                        uint32_t t136 = gm_l3;
                        gm_t88rcucg1b7uk t137;
                        GM_ST(uint32_t, ((uint8_t *)&t137 + 0), t136);
                        gm_b16_8 t138 = gm_f_format_2usi0he((void *)NULL, cx, NULL, t137);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&t138));
                        gm_b0_1 t140 = gm_f_fault_c0tu7v0((void *)NULL, cx, NULL, t135, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        void * t141 = gm_l0;
                        void * t142 = GM_LD(void *, (((uint8_t *)t141) + 56));
                        uint64_t t143 = GM_LD(uint64_t, ((((uint8_t *)t141) + 56) + 8));
                        uint32_t t144 = gm_l3;
                        if ((uintptr_t)t144 >= (uintptr_t)(t143)) gm_trap_index((uintptr_t)t144, t143, gm_srcpafnhrjbrdqq, 78, 13);
                        GM_ST(uint8_t, (((uint8_t *)t142) + (uintptr_t)t144 * 1), ((uint8_t)1));
                    }
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t145 = gm_l1;
        {
            {
                {
                    uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t147 = (uint8_t)(t146 == ((uint8_t)0ULL));
                    if (!t147) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&F.l4), ((((uint8_t *)t145) + 16) + 16), 48);
                    }
                    {
                        void * t148 = gm_l0;
                        gm_b0_1 t149 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t148, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l4)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t151 = (uint8_t)(t150 == ((uint8_t)1ULL));
                    if (!t151) {
                        goto gm_lb5;
                    }
                    uint32_t t152 = GM_LD(uint32_t, (((uint8_t *)t145) + 16));
                    gm_l5 = t152;
                    {
                        memmove(((uint8_t *)&F.l6), ((((uint8_t *)t145) + 16) + 8), 56);
                    }
                    {
                        void * t153 = gm_l0;
                        gm_b0_1 t154 = gm_f_check_place_bjmhj7l((void *)NULL, cx, NULL, t153, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l6)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t155 = gm_l0;
                        gm_b16_8 t156;
                        GM_ST(void *, (uint8_t *)&t156, (void *)(gm_sqfrv3g5v9m2n));
                        GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(4));
                        void * t157 = gm_l0;
                        uint32_t t158 = gm_l5;
                        gm_tlg23kb3oj23s t159 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l6));
                        gm_tkn42u7na3t81 t160 = gm_f_d_type_g8gg2r0(t157, t158);
                        gm_b0_1 t161 = gm_f_same_type_8j3dhk8((void *)NULL, cx, NULL, t155, t156, &t159, t160);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    {
                        {
                            uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t163 = (uint8_t)(t162 == ((uint8_t)2ULL));
                            if (!t163) {
                                goto gm_lb8;
                            }
                            memmove(((uint8_t *)&F.l7), ((((uint8_t *)t145) + 16) + 8), 56);
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t165 = (uint8_t)(t164 == ((uint8_t)23ULL));
                            if (!t165) {
                                goto gm_lb9;
                            }
                            memmove(((uint8_t *)&F.l7), ((((uint8_t *)t145) + 16) + 8), 56);
                            goto gm_lb7;
                        }
gm_lb9:;
                        {
                            uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t167 = (uint8_t)(t166 == ((uint8_t)24ULL));
                            if (!t167) {
                                goto gm_lb10;
                            }
                            memmove(((uint8_t *)&F.l7), ((((uint8_t *)t145) + 16) + 8), 56);
                            goto gm_lb7;
                        }
gm_lb10:;
                        goto gm_lb6;
                    }
gm_lb7:;
                    void * t168 = gm_l0;
                    gm_b0_1 t169 = gm_f_check_place_bjmhj7l((void *)NULL, cx, NULL, t168, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l7)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    {
                        {
                            uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t171 = (uint8_t)(t170 == ((uint8_t)3ULL));
                            if (!t171) {
                                goto gm_lb13;
                            }
                            {
                                memmove(((uint8_t *)&F.l10), ((((uint8_t *)t145) + 16) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l11), ((((uint8_t *)t145) + 16) + 64), 48);
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t173 = (uint8_t)(t172 == ((uint8_t)5ULL));
                            if (!t173) {
                                goto gm_lb14;
                            }
                            {
                                memmove(((uint8_t *)&F.l10), ((((uint8_t *)t145) + 16) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l11), ((((uint8_t *)t145) + 16) + 64), 48);
                            }
                            goto gm_lb12;
                        }
gm_lb14:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    {
                        void * t174 = gm_l0;
                        gm_b0_1 t175 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t174, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t176 = gm_l0;
                        gm_b0_1 t177 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t176, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l11)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb11:;
            }
            {
                {
                    {
                        {
                            uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t179 = (uint8_t)(t178 == ((uint8_t)4ULL));
                            if (!t179) {
                                goto gm_lb17;
                            }
                            memmove(((uint8_t *)&F.l14), ((((uint8_t *)t145) + 16) + 16), 48);
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t181 = (uint8_t)(t180 == ((uint8_t)6ULL));
                            if (!t181) {
                                goto gm_lb18;
                            }
                            memmove(((uint8_t *)&F.l14), ((((uint8_t *)t145) + 16) + 16), 48);
                            goto gm_lb16;
                        }
gm_lb18:;
                        goto gm_lb15;
                    }
gm_lb16:;
                    void * t182 = gm_l0;
                    gm_b0_1 t183 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t182, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l14)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb15:;
                {
                    {
                        {
                            uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t185 = (uint8_t)(t184 == ((uint8_t)7ULL));
                            if (!t185) {
                                goto gm_lb21;
                            }
                            gm_b16_8 t186 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 24));
                            gm_l16 = t186;
                            goto gm_lb20;
                        }
gm_lb21:;
                        {
                            uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t188 = (uint8_t)(t187 == ((uint8_t)9ULL));
                            if (!t188) {
                                goto gm_lb22;
                            }
                            gm_b16_8 t189 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 8));
                            gm_l16 = t189;
                            goto gm_lb20;
                        }
gm_lb22:;
                        goto gm_lb19;
                    }
gm_lb20:;
                    gm_b16_8 t190 = gm_l16;
                    gm_l18 = t190;
                    gm_l19 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t191 = gm_l19;
                            uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                            uint8_t t193 = (t191 < t192);
                            if (!t193) {
                                goto gm_lb23;
                            }
                            {
                                void * t194 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                uint64_t t196 = gm_l19;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l20), (((uint8_t *)t194) + (uintptr_t)t196 * 48), 48);
                                        }
                                        {
                                            void * t197 = gm_l0;
                                            gm_b0_1 t198 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t197, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l20)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb26;
                                    }
gm_lb27:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 93, 56);
                                }
gm_lb26:;
                            }
gm_lb25:;
                            uint64_t t199 = gm_l19;
                            uint64_t t200 = (uint64_t)((uint64_t)t199 + (uint64_t)((uint64_t)1ULL));
                            gm_l19 = t200;
                        }
                    }
gm_lb23:;
                    goto gm_lb3;
                }
gm_lb19:;
                {
                    uint8_t t201 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t202 = (uint8_t)(t201 == ((uint8_t)8ULL));
                    if (!t202) {
                        goto gm_lb28;
                    }
                    memmove(((uint8_t *)&F.l21), ((((uint8_t *)t145) + 16) + 16), 64);
                    gm_b16_8 t203 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 80));
                    gm_l22 = t203;
                    {
                        {
                            uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&F.l21) + 0));
                            uint8_t t205 = (uint8_t)(t204 == ((uint8_t)1ULL));
                            if (!t205) {
                                goto gm_lb30;
                            }
                            {
                                memmove(((uint8_t *)&F.l23), (((uint8_t *)&F.l21) + 16), 48);
                            }
                            {
                                void * t206 = gm_l0;
                                gm_b0_1 t207 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t206, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l23)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                    }
gm_lb29:;
                    gm_b16_8 t208 = gm_l22;
                    gm_l24 = t208;
                    gm_l25 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t209 = gm_l25;
                            uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            uint8_t t211 = (t209 < t210);
                            if (!t211) {
                                goto gm_lb31;
                            }
                            {
                                void * t212 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                uint64_t t214 = gm_l25;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l26), (((uint8_t *)t212) + (uintptr_t)t214 * 48), 48);
                                        }
                                        {
                                            void * t215 = gm_l0;
                                            gm_b0_1 t216 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t215, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l26)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 96, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t217 = gm_l25;
                            uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)1ULL));
                            gm_l25 = t218;
                        }
                    }
gm_lb31:;
                    goto gm_lb3;
                }
gm_lb28:;
            }
            {
                {
                    {
                        {
                            uint8_t t219 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t220 = (uint8_t)(t219 == ((uint8_t)14ULL));
                            if (!t220) {
                                goto gm_lb38;
                            }
                            memmove(((uint8_t *)&F.l27), ((((uint8_t *)t145) + 16) + 16), 64);
                            goto gm_lb37;
                        }
gm_lb38:;
                        {
                            uint8_t t221 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t222 = (uint8_t)(t221 == ((uint8_t)15ULL));
                            if (!t222) {
                                goto gm_lb39;
                            }
                            memmove(((uint8_t *)&F.l27), ((((uint8_t *)t145) + 16) + 16), 64);
                            goto gm_lb37;
                        }
gm_lb39:;
                        goto gm_lb36;
                    }
gm_lb37:;
                    {
                        {
                            uint8_t t223 = (uint8_t)((((uint8_t *)&F.l27))[48] != 0);
                            if (!t223) {
                                goto gm_lb41;
                            }
                            {
                                memmove(((uint8_t *)&F.l29), ((uint8_t *)&F.l27), 48);
                            }
                            {
                                void * t224 = gm_l0;
                                gm_b0_1 t225 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t224, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l29)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb40;
                        }
gm_lb41:;
                    }
gm_lb40:;
                    goto gm_lb3;
                }
gm_lb36:;
                {
                    uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t227 = (uint8_t)(t226 == ((uint8_t)25ULL));
                    if (!t227) {
                        goto gm_lb42;
                    }
                    {
                        memmove(((uint8_t *)&F.l30), (((uint8_t *)t145) + 16), 56);
                    }
                    {
                        memmove(((uint8_t *)&F.l31), ((((uint8_t *)t145) + 16) + 64), 48);
                    }
                    {
                        void * t228 = gm_l0;
                        gm_b0_1 t229 = gm_f_check_place_bjmhj7l((void *)NULL, cx, NULL, t228, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l30)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t230 = gm_l0;
                        gm_b0_1 t231 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t230, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l31)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t232 = gm_l0;
                        uint8_t t233 = gm_f_typed_5uool0u(t232, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l31)));
                        if (t233) {
                            void * t234 = gm_l0;
                            gm_b16_8 t235;
                            GM_ST(void *, (uint8_t *)&t235, (void *)(gm_s0ugop4l95o1j));
                            GM_ST(uintptr_t, (uint8_t *)&t235 + 8, (uintptr_t)(5));
                            void * t236 = gm_l0;
                            void * t237 = GM_LD(void *, (((uint8_t *)t236) + 8));
                            gm_tlg23kb3oj23s t238 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l30));
                            gm_t88rcucg1b7uk t239 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t237, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l31))));
                            gm_tkn42u7na3t81 t240;
                            GM_ST(uint8_t, (uint8_t *)&t240 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t240 + 6, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t240), t239);
                            ((uint8_t *)&t240)[4] = 1;
                            gm_b0_1 t241 = gm_f_same_type_8j3dhk8((void *)NULL, cx, NULL, t234, t235, &t238, t240);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb3;
                }
gm_lb42:;
                {
                    uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t243 = (uint8_t)(t242 == ((uint8_t)26ULL));
                    if (!t243) {
                        goto gm_lb43;
                    }
                    memmove(((uint8_t *)&F.l32), (((uint8_t *)t145) + 16), 192);
                    {
                        {
                            uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)&F.l32) + 0));
                            uint8_t t245 = (uint8_t)(t244 == ((uint8_t)0ULL));
                            if (!t245) {
                                goto gm_lb45;
                            }
                            {
                                memmove(((uint8_t *)&F.l33), (((uint8_t *)&F.l32) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l34), ((((uint8_t *)&F.l32) + 16) + 48), 48);
                            }
                            {
                                void * t246 = gm_l0;
                                gm_b0_1 t247 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t246, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l33)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t248 = gm_l0;
                                gm_b0_1 t249 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t248, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l34)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                {
                                    void * t250 = gm_l0;
                                    uint8_t t251 = (uint8_t)(GM_LD(void *, ((uint8_t *)t250)) != 0);
                                    if (!t251) {
                                        goto gm_lb47;
                                    }
                                    void * t252 = GM_LD(void *, ((uint8_t *)t250));
                                    gm_l35 = t252;
                                    {
                                        {
                                            {
                                                void * t253 = gm_l0;
                                                uint8_t t254 = gm_f_typed_5uool0u(t253, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l33)));
                                                if (!t254) {
                                                    goto gm_lb49;
                                                }
                                            }
                                            {
                                                void * t255 = gm_l35;
                                                void * t256 = (void *)(((uint8_t *)t255) + 8);
                                                void * t257 = gm_l0;
                                                void * t258 = GM_LD(void *, (((uint8_t *)t257) + 8));
                                                gm_t88rcucg1b7uk t259 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t258, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l33))));
                                                uint8_t t260 = gm_f_is_integer_8d4f9ek(t256, GM_CONV(gm_csguankko4lmhd, t259));
                                                uint8_t t261 = (uint8_t)!t260;
                                                if (!t261) {
                                                    goto gm_lb49;
                                                }
                                            }
                                            {
                                                void * t262 = gm_l0;
                                                void * t263 = gm_l35;
                                                void * t264 = gm_l0;
                                                void * t265 = GM_LD(void *, (((uint8_t *)t264) + 8));
                                                gm_t88rcucg1b7uk t266 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t265, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l33))));
                                                gm_b16_8 t267 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t263, t266);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tnpifv20irnph t268;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t268 + 0), t267);
                                                gm_b16_8 t269 = gm_f_format_bg3na43((void *)NULL, cx, NULL, t268);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&t269));
                                                gm_b0_1 t271 = gm_f_fault_c0tu7v0((void *)NULL, cx, NULL, t262, t270);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb48;
                                        }
gm_lb49:;
                                    }
gm_lb48:;
                                    {
                                        {
                                            {
                                                void * t272 = gm_l0;
                                                uint8_t t273 = gm_f_typed_5uool0u(t272, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l34)));
                                                if (!t273) {
                                                    goto gm_lb51;
                                                }
                                            }
                                            {
                                                void * t274 = gm_l35;
                                                void * t275 = (void *)(((uint8_t *)t274) + 8);
                                                void * t276 = gm_l0;
                                                void * t277 = GM_LD(void *, (((uint8_t *)t276) + 8));
                                                gm_t88rcucg1b7uk t278 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t277, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l34))));
                                                gm_tlehlk3mrhb8h t279;
                                                gm_f_kind_jcnt4hm((void *)&t279, t275, GM_CONV(gm_csguankko4lmhd, t278));
                                                uint8_t t280 = GM_LD(uint8_t, (((uint8_t *)&t279) + 0));
                                                uint8_t t281 = (uint8_t)(!(t280 == ((uint8_t)1ULL)));
                                                if (!t281) {
                                                    goto gm_lb51;
                                                }
                                            }
                                            {
                                                void * t282 = gm_l0;
                                                void * t283 = gm_l35;
                                                void * t284 = gm_l0;
                                                void * t285 = GM_LD(void *, (((uint8_t *)t284) + 8));
                                                gm_t88rcucg1b7uk t286 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t285, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l34))));
                                                gm_b16_8 t287 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t283, t286);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tnpifv20irnph t288;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t288 + 0), t287);
                                                gm_b16_8 t289 = gm_f_format_gi0picn((void *)NULL, cx, NULL, t288);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t290 = GM_LD(gm_b16_8, ((uint8_t *)&t289));
                                                gm_b0_1 t291 = gm_f_fault_c0tu7v0((void *)NULL, cx, NULL, t282, t290);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb50;
                                        }
gm_lb51:;
                                    }
gm_lb50:;
                                    goto gm_lb46;
                                }
gm_lb47:;
                            }
gm_lb46:;
                            goto gm_lb44;
                        }
gm_lb45:;
                        {
                            uint8_t t292 = GM_LD(uint8_t, (((uint8_t *)&F.l32) + 0));
                            uint8_t t293 = (uint8_t)(t292 == ((uint8_t)1ULL));
                            if (!t293) {
                                goto gm_lb52;
                            }
                            {
                                memmove(((uint8_t *)&F.l36), (((uint8_t *)&F.l32) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l37), ((((uint8_t *)&F.l32) + 16) + 48), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l38), ((((uint8_t *)&F.l32) + 16) + 96), 64);
                            }
                            {
                                void * t294 = gm_l0;
                                gm_b0_1 t295 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t294, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l36)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t296 = gm_l0;
                                gm_b0_1 t297 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t296, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l37)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                {
                                    uint8_t t298 = (uint8_t)((((uint8_t *)&F.l38))[48] != 0);
                                    if (!t298) {
                                        goto gm_lb54;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l39), ((uint8_t *)&F.l38), 48);
                                    }
                                    {
                                        void * t299 = gm_l0;
                                        gm_b0_1 t300 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t299, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l39)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb53;
                                }
gm_lb54:;
                            }
gm_lb53:;
                            goto gm_lb44;
                        }
gm_lb52:;
                        {
                            uint8_t t301 = GM_LD(uint8_t, (((uint8_t *)&F.l32) + 0));
                            uint8_t t302 = (uint8_t)(t301 == ((uint8_t)2ULL));
                            if (!t302) {
                                goto gm_lb55;
                            }
                            {
                                memmove(((uint8_t *)&F.l40), (((uint8_t *)&F.l32) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l41), ((((uint8_t *)&F.l32) + 16) + 48), 56);
                            }
                            {
                                void * t303 = gm_l0;
                                gm_b0_1 t304 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t303, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l40)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t305 = gm_l0;
                                gm_b0_1 t306 = gm_f_check_place_bjmhj7l((void *)NULL, cx, NULL, t305, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l41)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb44;
                        }
gm_lb55:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 104, 22);
                    }
gm_lb44:;
                    goto gm_lb3;
                }
gm_lb43:;
            }
            {
                {
                    {
                        {
                            uint8_t t307 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t308 = (uint8_t)(t307 == ((uint8_t)10ULL));
                            if (!t308) {
                                goto gm_lb58;
                            }
                            goto gm_lb57;
                        }
gm_lb58:;
                        {
                            uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t310 = (uint8_t)(t309 == ((uint8_t)19ULL));
                            if (!t310) {
                                goto gm_lb59;
                            }
                            goto gm_lb57;
                        }
gm_lb59:;
                        {
                            uint8_t t311 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t312 = (uint8_t)(t311 == ((uint8_t)16ULL));
                            if (!t312) {
                                goto gm_lb60;
                            }
                            goto gm_lb57;
                        }
gm_lb60:;
                        {
                            uint8_t t313 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t314 = (uint8_t)(t313 == ((uint8_t)17ULL));
                            if (!t314) {
                                goto gm_lb61;
                            }
                            goto gm_lb57;
                        }
gm_lb61:;
                        {
                            uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t316 = (uint8_t)(t315 == ((uint8_t)18ULL));
                            if (!t316) {
                                goto gm_lb62;
                            }
                            goto gm_lb57;
                        }
gm_lb62:;
                        {
                            uint8_t t317 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t318 = (uint8_t)(t317 == ((uint8_t)42ULL));
                            if (!t318) {
                                goto gm_lb63;
                            }
                            goto gm_lb57;
                        }
gm_lb63:;
                        {
                            uint8_t t319 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t320 = (uint8_t)(t319 == ((uint8_t)43ULL));
                            if (!t320) {
                                goto gm_lb64;
                            }
                            goto gm_lb57;
                        }
gm_lb64:;
                        {
                            uint8_t t321 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t322 = (uint8_t)(t321 == ((uint8_t)44ULL));
                            if (!t322) {
                                goto gm_lb65;
                            }
                            goto gm_lb57;
                        }
gm_lb65:;
                        {
                            uint8_t t323 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t324 = (uint8_t)(t323 == ((uint8_t)45ULL));
                            if (!t324) {
                                goto gm_lb66;
                            }
                            goto gm_lb57;
                        }
gm_lb66:;
                        goto gm_lb56;
                    }
gm_lb57:;
                    goto gm_lb3;
                }
gm_lb56:;
                {
                    uint8_t t325 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t326 = (uint8_t)(t325 == ((uint8_t)11ULL));
                    if (!t326) {
                        goto gm_lb67;
                    }
                    {
                        memmove(((uint8_t *)&F.l42), ((((uint8_t *)t145) + 16) + 16), 48);
                    }
                    {
                        void * t327 = gm_l0;
                        gm_b0_1 t328 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t327, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l42)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb67:;
                {
                    uint8_t t329 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t330 = (uint8_t)(t329 == ((uint8_t)12ULL));
                    if (!t330) {
                        goto gm_lb68;
                    }
                    {
                        memmove(((uint8_t *)&F.l43), ((((uint8_t *)t145) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l44), ((((uint8_t *)t145) + 16) + 64), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l45), ((((uint8_t *)t145) + 16) + 112), 48);
                    }
                    {
                        void * t331 = gm_l0;
                        gm_b0_1 t332 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t331, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l43)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t333 = gm_l0;
                        gm_b0_1 t334 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t333, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l44)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t335 = gm_l0;
                        gm_b0_1 t336 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t335, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l45)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb68:;
            }
            {
                {
                    uint8_t t337 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t338 = (uint8_t)(t337 == ((uint8_t)13ULL));
                    if (!t338) {
                        goto gm_lb69;
                    }
                    {
                        memmove(((uint8_t *)&F.l46), (((uint8_t *)t145) + 16), 64);
                    }
                    gm_b16_8 t339 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 96));
                    gm_l47 = t339;
                    {
                        memmove(((uint8_t *)&F.l48), ((((uint8_t *)t145) + 16) + 112), 64);
                    }
                    {
                        {
                            uint8_t t340 = GM_LD(uint8_t, (((uint8_t *)&F.l46) + 0));
                            uint8_t t341 = (uint8_t)(t340 == ((uint8_t)1ULL));
                            if (!t341) {
                                goto gm_lb71;
                            }
                            {
                                memmove(((uint8_t *)&F.l49), (((uint8_t *)&F.l46) + 16), 48);
                            }
                            {
                                void * t342 = gm_l0;
                                gm_b0_1 t343 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t342, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l49)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb70;
                        }
gm_lb71:;
                    }
gm_lb70:;
                    gm_b16_8 t344 = gm_l47;
                    gm_l50 = t344;
                    gm_l51 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t345 = gm_l51;
                            uint64_t t346 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                            uint8_t t347 = (t345 < t346);
                            if (!t347) {
                                goto gm_lb72;
                            }
                            {
                                void * t348 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                uint64_t t349 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                uint64_t t350 = gm_l51;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l52), (((uint8_t *)t348) + (uintptr_t)t350 * 48), 48);
                                        }
                                        {
                                            void * t351 = gm_l0;
                                            gm_b0_1 t352 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t351, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l52)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb75;
                                    }
gm_lb76:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 132, 13);
                                }
gm_lb75:;
                            }
gm_lb74:;
                            uint64_t t353 = gm_l51;
                            uint64_t t354 = (uint64_t)((uint64_t)t353 + (uint64_t)((uint64_t)1ULL));
                            gm_l51 = t354;
                        }
                    }
gm_lb72:;
                    {
                        {
                            uint8_t t355 = (uint8_t)((((uint8_t *)&F.l48))[48] != 0);
                            if (!t355) {
                                goto gm_lb78;
                            }
                            {
                                memmove(((uint8_t *)&F.l53), ((uint8_t *)&F.l48), 48);
                            }
                            {
                                void * t356 = gm_l0;
                                gm_b0_1 t357 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t356, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l53)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb77;
                        }
gm_lb78:;
                    }
gm_lb77:;
                    goto gm_lb3;
                }
gm_lb69:;
                {
                    uint8_t t358 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t359 = (uint8_t)(t358 == ((uint8_t)27ULL));
                    if (!t359) {
                        goto gm_lb79;
                    }
                    uint32_t t360 = GM_LD(uint32_t, (((uint8_t *)t145) + 16));
                    gm_l54 = t360;
                    gm_b16_8 t361 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 8));
                    gm_l55 = t361;
                    void * t362 = gm_l0;
                    uint32_t t363 = gm_l54;
                    gm_b0_1 t364 = gm_f_check_define_00335ri((void *)NULL, cx, NULL, t362, t363);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t365 = gm_l0;
                    void * t366 = (void *)(((uint8_t *)t365) + 176);
                    uint32_t t367 = gm_l54;
                    gm_b0_1 t368 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t366, t367);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t369 = gm_l0;
                    gm_b16_8 t370 = gm_l55;
                    gm_b16_8 t371 = GM_LD(gm_b16_8, ((uint8_t *)&t370));
                    gm_b0_1 t372 = gm_f_check_list_0iaa8b5((void *)NULL, cx, NULL, t369, t371, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t373 = gm_l0;
                    void * t374 = (void *)(((uint8_t *)t373) + 176);
                    gm_t9805qtonbsag t375 = gm_f_pop_570g79n(t374);
                    goto gm_lb3;
                }
gm_lb79:;
            }
            {
                {
                    uint8_t t376 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t377 = (uint8_t)(t376 == ((uint8_t)28ULL));
                    if (!t377) {
                        goto gm_lb80;
                    }
                    uint32_t t378 = GM_LD(uint32_t, (((uint8_t *)t145) + 16));
                    gm_l56 = t378;
                    gm_b16_8 t379 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 8));
                    gm_l57 = t379;
                    void * t380 = gm_l0;
                    uint32_t t381 = gm_l56;
                    gm_b0_1 t382 = gm_f_check_define_00335ri((void *)NULL, cx, NULL, t380, t381);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t383 = gm_l0;
                    void * t384 = (void *)(((uint8_t *)t383) + 176);
                    uint32_t x387 = ((uint32_t)4294967295ULL);
                    uint32_t r385 = (uint32_t)(x387 - ((uint32_t)1ULL)); bool o386 = r385 > x387;
                    if (o386) gm_trap("integer overflow in `-`", gm_srcpafnhrjbrdqq, 144, 25);
                    uint32_t t388 = r385;
                    gm_b0_1 t389 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t384, t388);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t390 = gm_l0;
                    gm_b16_8 t391 = gm_l57;
                    gm_b16_8 t392 = GM_LD(gm_b16_8, ((uint8_t *)&t391));
                    gm_b0_1 t393 = gm_f_check_list_0iaa8b5((void *)NULL, cx, NULL, t390, t392, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t394 = gm_l0;
                    void * t395 = (void *)(((uint8_t *)t394) + 176);
                    gm_t9805qtonbsag t396 = gm_f_pop_570g79n(t395);
                    goto gm_lb3;
                }
gm_lb80:;
                {
                    uint8_t t397 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t398 = (uint8_t)(t397 == ((uint8_t)29ULL));
                    if (!t398) {
                        goto gm_lb81;
                    }
                    {
                        memmove(((uint8_t *)&F.l58), (((uint8_t *)t145) + 16), 48);
                    }
                    gm_b16_8 t399 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 48));
                    gm_l59 = t399;
                    gm_b16_8 t400 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 64));
                    gm_l60 = t400;
                    {
                        void * t401 = gm_l0;
                        gm_b0_1 t402 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t401, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l58)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t403 = gm_l0;
                    gm_b16_8 t404 = gm_l59;
                    gm_b16_8 t405 = GM_LD(gm_b16_8, ((uint8_t *)&t404));
                    gm_b0_1 t406 = gm_f_check_list_0iaa8b5((void *)NULL, cx, NULL, t403, t405, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t407 = gm_l0;
                    gm_b16_8 t408 = gm_l60;
                    gm_b16_8 t409 = GM_LD(gm_b16_8, ((uint8_t *)&t408));
                    gm_b0_1 t410 = gm_f_check_list_0iaa8b5((void *)NULL, cx, NULL, t407, t409, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb81:;
                {
                    uint8_t t411 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t412 = (uint8_t)(t411 == ((uint8_t)30ULL));
                    if (!t412) {
                        goto gm_lb82;
                    }
                    uint32_t t413 = GM_LD(uint32_t, (((uint8_t *)t145) + 16));
                    gm_l61 = t413;
                    void * t414 = gm_l0;
                    uint32_t t415 = gm_l61;
                    gm_b0_1 t416 = gm_f_check_target_flebqpd((void *)NULL, cx, NULL, t414, t415);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb82:;
                {
                    uint8_t t417 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t418 = (uint8_t)(t417 == ((uint8_t)31ULL));
                    if (!t418) {
                        goto gm_lb83;
                    }
                    {
                        memmove(((uint8_t *)&F.l62), (((uint8_t *)t145) + 16), 48);
                    }
                    uint32_t t419 = GM_LD(uint32_t, ((((uint8_t *)t145) + 16) + 52));
                    gm_l63 = t419;
                    {
                        void * t420 = gm_l0;
                        gm_b0_1 t421 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t420, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l62)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t422 = gm_l0;
                    uint32_t t423 = gm_l63;
                    gm_b0_1 t424 = gm_f_check_target_flebqpd((void *)NULL, cx, NULL, t422, t423);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb83:;
            }
            {
                {
                    uint8_t t425 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t426 = (uint8_t)(t425 == ((uint8_t)32ULL));
                    if (!t426) {
                        goto gm_lb84;
                    }
                    memmove(((uint8_t *)&F.l64), (((uint8_t *)t145) + 16), 64);
                    {
                        {
                            uint8_t t427 = (uint8_t)((((uint8_t *)&F.l64))[48] != 0);
                            if (!t427) {
                                goto gm_lb86;
                            }
                            {
                                memmove(((uint8_t *)&F.l65), ((uint8_t *)&F.l64), 48);
                            }
                            {
                                void * t428 = gm_l0;
                                gm_b0_1 t429 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t428, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l65)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb85;
                        }
gm_lb86:;
                    }
gm_lb85:;
                    goto gm_lb3;
                }
gm_lb84:;
                {
                    uint8_t t430 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t431 = (uint8_t)(t430 == ((uint8_t)33ULL));
                    if (!t431) {
                        goto gm_lb87;
                    }
                    gm_b16_8 t432 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 8));
                    gm_l66 = t432;
                    uint8_t t433 = gm_l2;
                    uint8_t t434 = (uint8_t)!t433;
                    if (t434) {
                        void * t435 = gm_l0;
                        gm_b16_8 t436;
                        GM_ST(void *, (uint8_t *)&t436, (void *)(gm_sjrj6qdrion32));
                        GM_ST(uintptr_t, (uint8_t *)&t436 + 8, (uintptr_t)(34));
                        gm_b0_1 t437 = gm_f_fault_c0tu7v0((void *)NULL, cx, NULL, t435, t436);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t438 = gm_l0;
                    void * t439 = (void *)(((uint8_t *)t438) + 176);
                    gm_b0_1 t440 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t439, ((uint32_t)4294967295ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t441 = gm_l0;
                    gm_b16_8 t442 = gm_l66;
                    gm_b16_8 t443 = GM_LD(gm_b16_8, ((uint8_t *)&t442));
                    gm_b0_1 t444 = gm_f_check_list_0iaa8b5((void *)NULL, cx, NULL, t441, t443, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t445 = gm_l0;
                    void * t446 = (void *)(((uint8_t *)t445) + 176);
                    gm_t9805qtonbsag t447 = gm_f_pop_570g79n(t446);
                    goto gm_lb3;
                }
gm_lb87:;
                {
                    uint8_t t448 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t449 = (uint8_t)(t448 == ((uint8_t)34ULL));
                    if (!t449) {
                        goto gm_lb88;
                    }
                    {
                        memmove(((uint8_t *)&F.l67), (((uint8_t *)t145) + 16), 48);
                    }
                    {
                        void * t450 = gm_l0;
                        gm_b0_1 t451 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t450, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l67)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb88:;
                {
                    uint8_t t452 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t453 = (uint8_t)(t452 == ((uint8_t)35ULL));
                    if (!t453) {
                        goto gm_lb89;
                    }
                    memmove(((uint8_t *)&F.l68), (((uint8_t *)t145) + 16), 64);
                    {
                        {
                            uint8_t t454 = (uint8_t)((((uint8_t *)&F.l68))[48] != 0);
                            if (!t454) {
                                goto gm_lb91;
                            }
                            {
                                memmove(((uint8_t *)&F.l69), ((uint8_t *)&F.l68), 48);
                            }
                            {
                                void * t455 = gm_l0;
                                gm_b0_1 t456 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t455, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l69)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb90;
                        }
gm_lb91:;
                    }
gm_lb90:;
                    goto gm_lb3;
                }
gm_lb89:;
                {
                    {
                        {
                            uint8_t t457 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t458 = (uint8_t)(t457 == ((uint8_t)20ULL));
                            if (!t458) {
                                goto gm_lb94;
                            }
                            {
                                memmove(((uint8_t *)&F.l70), ((((uint8_t *)t145) + 16) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l71), ((((uint8_t *)t145) + 16) + 64), 48);
                            }
                            goto gm_lb93;
                        }
gm_lb94:;
                        {
                            uint8_t t459 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t460 = (uint8_t)(t459 == ((uint8_t)22ULL));
                            if (!t460) {
                                goto gm_lb95;
                            }
                            {
                                memmove(((uint8_t *)&F.l70), ((((uint8_t *)t145) + 16) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l71), ((((uint8_t *)t145) + 16) + 80), 48);
                            }
                            goto gm_lb93;
                        }
gm_lb95:;
                        goto gm_lb92;
                    }
gm_lb93:;
                    {
                        void * t461 = gm_l0;
                        gm_b0_1 t462 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t461, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l70)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t463 = gm_l0;
                        gm_b0_1 t464 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t463, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l71)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb92:;
            }
            {
                {
                    uint8_t t465 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t466 = (uint8_t)(t465 == ((uint8_t)21ULL));
                    if (!t466) {
                        goto gm_lb96;
                    }
                    {
                        memmove(((uint8_t *)&F.l74), ((((uint8_t *)t145) + 16) + 16), 48);
                    }
                    {
                        void * t467 = gm_l0;
                        gm_b0_1 t468 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t467, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l74)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb96:;
                {
                    uint8_t t469 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t470 = (uint8_t)(t469 == ((uint8_t)36ULL));
                    if (!t470) {
                        goto gm_lb97;
                    }
                    gm_b16_8 t471 = GM_LD(gm_b16_8, (((uint8_t *)t145) + 16));
                    gm_l75 = t471;
                    void * t472 = gm_l0;
                    gm_b16_8 t473 = gm_l75;
                    gm_b16_8 t474 = GM_LD(gm_b16_8, ((uint8_t *)&t473));
                    gm_b0_1 t475 = gm_f_check_list_0iaa8b5((void *)NULL, cx, NULL, t472, t474, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb97:;
                {
                    uint8_t t476 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t477 = (uint8_t)(t476 == ((uint8_t)37ULL));
                    if (!t477) {
                        goto gm_lb98;
                    }
                    uint32_t t478 = GM_LD(uint32_t, (((uint8_t *)t145) + 16));
                    gm_l76 = t478;
                    gm_b16_8 t479 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 8));
                    gm_l77 = t479;
                    memmove(((uint8_t *)&F.l78), ((((uint8_t *)t145) + 16) + 32), 64);
                    gm_b16_8 t480 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 96));
                    gm_l79 = t480;
                    {
                        {
                            uint8_t t481 = (uint8_t)((((uint8_t *)&F.l78))[48] != 0);
                            if (!t481) {
                                goto gm_lb100;
                            }
                            {
                                memmove(((uint8_t *)&F.l80), ((uint8_t *)&F.l78), 48);
                            }
                            {
                                void * t482 = gm_l0;
                                gm_b0_1 t483 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t482, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l80)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb99;
                        }
gm_lb100:;
                    }
gm_lb99:;
                    void * t484 = gm_l0;
                    uint32_t t485 = gm_l76;
                    gm_b0_1 t486 = gm_f_check_define_00335ri((void *)NULL, cx, NULL, t484, t485);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t487 = gm_l0;
                    void * t488 = (void *)(((uint8_t *)t487) + 176);
                    uint32_t t489 = gm_l76;
                    gm_b0_1 t490 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t488, t489);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t491 = gm_l0;
                    void * t492 = gm_l0;
                    uint32_t t493 = GM_LD(uint32_t, (((uint8_t *)t492) + 216));
                    uint32_t r494; bool o495 = __builtin_add_overflow(t493, ((uint32_t)1ULL), &r494);
                    if (o495) gm_trap("integer overflow in `+`", gm_srcpafnhrjbrdqq, 177, 13);
                    uint32_t t496 = r494;
                    GM_ST(uint32_t, (((uint8_t *)t491) + 216), t496);
                    void * t497 = gm_l0;
                    gm_b16_8 t498 = gm_l77;
                    gm_b16_8 t499 = GM_LD(gm_b16_8, ((uint8_t *)&t498));
                    gm_b0_1 t500 = gm_f_check_list_0iaa8b5((void *)NULL, cx, NULL, t497, t499, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t501 = gm_l0;
                    void * t502 = gm_l0;
                    uint32_t t503 = GM_LD(uint32_t, (((uint8_t *)t502) + 216));
                    uint32_t x506 = t503;
                    uint32_t r504 = (uint32_t)(x506 - ((uint32_t)1ULL)); bool o505 = r504 > x506;
                    if (o505) gm_trap("integer overflow in `-`", gm_srcpafnhrjbrdqq, 179, 13);
                    uint32_t t507 = r504;
                    GM_ST(uint32_t, (((uint8_t *)t501) + 216), t507);
                    void * t508 = gm_l0;
                    gm_b16_8 t509 = gm_l79;
                    gm_b16_8 t510 = GM_LD(gm_b16_8, ((uint8_t *)&t509));
                    gm_b0_1 t511 = gm_f_check_list_0iaa8b5((void *)NULL, cx, NULL, t508, t510, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t512 = gm_l0;
                    void * t513 = (void *)(((uint8_t *)t512) + 176);
                    gm_t9805qtonbsag t514 = gm_f_pop_570g79n(t513);
                    goto gm_lb3;
                }
gm_lb98:;
            }
            {
                {
                    uint8_t t515 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t516 = (uint8_t)(t515 == ((uint8_t)38ULL));
                    if (!t516) {
                        goto gm_lb101;
                    }
                    memmove(((uint8_t *)&F.l81), (((uint8_t *)t145) + 16), 80);
                    void * t517 = gm_l0;
                    uint32_t t518 = GM_LD(uint32_t, (((uint8_t *)t517) + 216));
                    uint8_t t519 = ((t518 == ((uint32_t)0ULL)));
                    if (t519) {
                        void * t520 = gm_l0;
                        gm_b16_8 t521;
                        GM_ST(void *, (uint8_t *)&t521, (void *)(gm_sqbstqdssta1a));
                        GM_ST(uintptr_t, (uint8_t *)&t521 + 8, (uintptr_t)(47));
                        gm_b0_1 t522 = gm_f_fault_c0tu7v0((void *)NULL, cx, NULL, t520, t521);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t523 = GM_LD(uint8_t, (((uint8_t *)&F.l81) + 0));
                            uint8_t t524 = (uint8_t)(t523 == ((uint8_t)0ULL));
                            if (!t524) {
                                goto gm_lb103;
                            }
                            goto gm_lb102;
                        }
gm_lb103:;
                        {
                            {
                                {
                                    uint8_t t525 = GM_LD(uint8_t, (((uint8_t *)&F.l81) + 0));
                                    uint8_t t526 = (uint8_t)(t525 == ((uint8_t)1ULL));
                                    if (!t526) {
                                        goto gm_lb106;
                                    }
                                    memmove(((uint8_t *)&F.l82), ((((uint8_t *)&F.l81) + 16) + 16), 48);
                                    goto gm_lb105;
                                }
gm_lb106:;
                                {
                                    uint8_t t527 = GM_LD(uint8_t, (((uint8_t *)&F.l81) + 0));
                                    uint8_t t528 = (uint8_t)(t527 == ((uint8_t)2ULL));
                                    if (!t528) {
                                        goto gm_lb107;
                                    }
                                    memmove(((uint8_t *)&F.l82), ((((uint8_t *)&F.l81) + 16) + 16), 48);
                                    goto gm_lb105;
                                }
gm_lb107:;
                                goto gm_lb104;
                            }
gm_lb105:;
                            void * t529 = gm_l0;
                            gm_b0_1 t530 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t529, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l82)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb102;
                        }
gm_lb104:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 185, 13);
                    }
gm_lb102:;
                    goto gm_lb3;
                }
gm_lb101:;
                {
                    uint8_t t531 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t532 = (uint8_t)(t531 == ((uint8_t)39ULL));
                    if (!t532) {
                        goto gm_lb108;
                    }
                    memmove(((uint8_t *)&F.l84), ((((uint8_t *)t145) + 16) + 16), 64);
                    {
                        {
                            uint8_t t533 = (uint8_t)((((uint8_t *)&F.l84))[48] != 0);
                            if (!t533) {
                                goto gm_lb110;
                            }
                            {
                                memmove(((uint8_t *)&F.l85), ((uint8_t *)&F.l84), 48);
                            }
                            {
                                void * t534 = gm_l0;
                                gm_b0_1 t535 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t534, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l85)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb109;
                        }
gm_lb110:;
                    }
gm_lb109:;
                    goto gm_lb3;
                }
gm_lb108:;
                {
                    uint8_t t536 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t537 = (uint8_t)(t536 == ((uint8_t)40ULL));
                    if (!t537) {
                        goto gm_lb111;
                    }
                    {
                        memmove(((uint8_t *)&F.l86), (((uint8_t *)t145) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l87), ((((uint8_t *)t145) + 16) + 48), 48);
                    }
                    {
                        void * t538 = gm_l0;
                        gm_b0_1 t539 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t538, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l86)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t540 = gm_l0;
                        gm_b0_1 t541 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t540, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l87)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb111:;
            }
            {
                {
                    uint8_t t542 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t543 = (uint8_t)(t542 == ((uint8_t)41ULL));
                    if (!t543) {
                        goto gm_lb112;
                    }
                    {
                        memmove(((uint8_t *)&F.l88), (((uint8_t *)t145) + 16), 48);
                    }
                    {
                        void * t544 = gm_l0;
                        gm_b0_1 t545 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t544, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l88)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb112:;
                gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 81, 5);
            }
        }
gm_lb3:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_check_inst_l48k34t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_check_inst_l48k34t F;
    void * gm_l0; /* v */
    void * gm_l1; /* i */
    uint8_t gm_l2; /* block_body */
    uint32_t gm_l3; /* t */
    uint32_t gm_l5; /* d */
    gm_b16_8 gm_l16; /* args */
    gm_b16_8 gm_l17; /* args */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_b16_8 gm_l22; /* args */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    void * gm_l35; /* s */
    gm_b16_8 gm_l47; /* args */
    gm_b16_8 gm_l50; /* <tmp> */
    uint64_t gm_l51; /* <tmp> */
    uint32_t gm_l54; /* l */
    gm_b16_8 gm_l55; /* body */
    uint32_t gm_l56; /* l */
    gm_b16_8 gm_l57; /* body */
    gm_b16_8 gm_l59; /* then */
    gm_b16_8 gm_l60; /* else_ */
    uint32_t gm_l61; /* l */
    uint32_t gm_l63; /* l */
    gm_b16_8 gm_l66; /* body */
    gm_b16_8 gm_l75; /* body */
    uint32_t gm_l76; /* l */
    gm_b16_8 gm_l77; /* install */
    gm_b16_8 gm_l79; /* body */
    GM_STACK_CHECK(&F, 2661u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l89;
    {
        {
            {
                void * t114 = gm_l1;
                void * t115 = (void *)((uint8_t *)t114);
                gm_t9805qtonbsag t116 = gm_f_dst_of_c0rv8d0(t115);
                gm_l89 = t116;
                uint8_t t117 = (uint8_t)((((uint8_t *)&gm_l89))[4] != 0);
                if (!t117) {
                    goto gm_lb2;
                }
                uint32_t t118 = GM_LD(uint32_t, ((uint8_t *)&gm_l89));
                gm_l3 = t118;
                uint32_t t119 = gm_l3;
                uint64_t t120 = (uint64_t)t119;
                void * t121 = gm_l0;
                uint64_t t122 = GM_LD(uint64_t, ((((uint8_t *)t121) + 56) + 8));
                uint8_t t123 = (t120 >= t122);
                if (t123) {
                    void * t124 = gm_l0;
                    uint32_t t125 = gm_l3;
                    gm_t88rcucg1b7uk t126;
                    GM_ST(uint32_t, ((uint8_t *)&t126 + 0), t125);
                    gm_b16_8 t127 = gm_f_format_akc2snl_sso7d0d((void *)NULL, cx, NULL, t126);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
                    gm_b0_1 t129 = gm_f_fault_c0tu7v0_sso7d0d((void *)NULL, cx, NULL, t124, t128);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    void * t130 = gm_l0;
                    void * t131 = GM_LD(void *, (((uint8_t *)t130) + 56));
                    uint64_t t132 = GM_LD(uint64_t, ((((uint8_t *)t130) + 56) + 8));
                    uint32_t t133 = gm_l3;
                    if ((uintptr_t)t133 >= (uintptr_t)(t132)) gm_trap_index((uintptr_t)t133, t132, gm_srcpafnhrjbrdqq, 75, 19);
                    uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)t131) + (uintptr_t)t133 * 1));
                    if (t134) {
                        void * t135 = gm_l0;
                        uint32_t t136 = gm_l3;
                        gm_t88rcucg1b7uk t137;
                        GM_ST(uint32_t, ((uint8_t *)&t137 + 0), t136);
                        gm_b16_8 t138 = gm_f_format_2usi0he_sso7d0d((void *)NULL, cx, NULL, t137);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&t138));
                        gm_b0_1 t140 = gm_f_fault_c0tu7v0_sso7d0d((void *)NULL, cx, NULL, t135, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        void * t141 = gm_l0;
                        void * t142 = GM_LD(void *, (((uint8_t *)t141) + 56));
                        uint64_t t143 = GM_LD(uint64_t, ((((uint8_t *)t141) + 56) + 8));
                        uint32_t t144 = gm_l3;
                        if ((uintptr_t)t144 >= (uintptr_t)(t143)) gm_trap_index((uintptr_t)t144, t143, gm_srcpafnhrjbrdqq, 78, 13);
                        GM_ST(uint8_t, (((uint8_t *)t142) + (uintptr_t)t144 * 1), ((uint8_t)1));
                    }
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t145 = gm_l1;
        {
            {
                {
                    uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t147 = (uint8_t)(t146 == ((uint8_t)0ULL));
                    if (!t147) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&F.l4), ((((uint8_t *)t145) + 16) + 16), 48);
                    }
                    {
                        void * t148 = gm_l0;
                        gm_b0_1 t149 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t148, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l4)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t151 = (uint8_t)(t150 == ((uint8_t)1ULL));
                    if (!t151) {
                        goto gm_lb5;
                    }
                    uint32_t t152 = GM_LD(uint32_t, (((uint8_t *)t145) + 16));
                    gm_l5 = t152;
                    {
                        memmove(((uint8_t *)&F.l6), ((((uint8_t *)t145) + 16) + 8), 56);
                    }
                    {
                        void * t153 = gm_l0;
                        gm_b0_1 t154 = gm_f_check_place_bjmhj7l_sso7d0d((void *)NULL, cx, NULL, t153, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l6)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t155 = gm_l0;
                        gm_b16_8 t156;
                        GM_ST(void *, (uint8_t *)&t156, (void *)(gm_sqfrv3g5v9m2n));
                        GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(4));
                        void * t157 = gm_l0;
                        uint32_t t158 = gm_l5;
                        gm_tlg23kb3oj23s t159 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l6));
                        gm_tkn42u7na3t81 t160 = gm_f_d_type_g8gg2r0(t157, t158);
                        gm_b0_1 t161 = gm_f_same_type_8j3dhk8_sso7d0d((void *)NULL, cx, NULL, t155, t156, &t159, t160);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    {
                        {
                            uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t163 = (uint8_t)(t162 == ((uint8_t)2ULL));
                            if (!t163) {
                                goto gm_lb8;
                            }
                            memmove(((uint8_t *)&F.l7), ((((uint8_t *)t145) + 16) + 8), 56);
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t165 = (uint8_t)(t164 == ((uint8_t)23ULL));
                            if (!t165) {
                                goto gm_lb9;
                            }
                            memmove(((uint8_t *)&F.l7), ((((uint8_t *)t145) + 16) + 8), 56);
                            goto gm_lb7;
                        }
gm_lb9:;
                        {
                            uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t167 = (uint8_t)(t166 == ((uint8_t)24ULL));
                            if (!t167) {
                                goto gm_lb10;
                            }
                            memmove(((uint8_t *)&F.l7), ((((uint8_t *)t145) + 16) + 8), 56);
                            goto gm_lb7;
                        }
gm_lb10:;
                        goto gm_lb6;
                    }
gm_lb7:;
                    void * t168 = gm_l0;
                    gm_b0_1 t169 = gm_f_check_place_bjmhj7l_sso7d0d((void *)NULL, cx, NULL, t168, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l7)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    {
                        {
                            uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t171 = (uint8_t)(t170 == ((uint8_t)3ULL));
                            if (!t171) {
                                goto gm_lb13;
                            }
                            {
                                memmove(((uint8_t *)&F.l10), ((((uint8_t *)t145) + 16) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l11), ((((uint8_t *)t145) + 16) + 64), 48);
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t173 = (uint8_t)(t172 == ((uint8_t)5ULL));
                            if (!t173) {
                                goto gm_lb14;
                            }
                            {
                                memmove(((uint8_t *)&F.l10), ((((uint8_t *)t145) + 16) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l11), ((((uint8_t *)t145) + 16) + 64), 48);
                            }
                            goto gm_lb12;
                        }
gm_lb14:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    {
                        void * t174 = gm_l0;
                        gm_b0_1 t175 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t174, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t176 = gm_l0;
                        gm_b0_1 t177 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t176, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l11)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb11:;
            }
            {
                {
                    {
                        {
                            uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t179 = (uint8_t)(t178 == ((uint8_t)4ULL));
                            if (!t179) {
                                goto gm_lb17;
                            }
                            memmove(((uint8_t *)&F.l14), ((((uint8_t *)t145) + 16) + 16), 48);
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t181 = (uint8_t)(t180 == ((uint8_t)6ULL));
                            if (!t181) {
                                goto gm_lb18;
                            }
                            memmove(((uint8_t *)&F.l14), ((((uint8_t *)t145) + 16) + 16), 48);
                            goto gm_lb16;
                        }
gm_lb18:;
                        goto gm_lb15;
                    }
gm_lb16:;
                    void * t182 = gm_l0;
                    gm_b0_1 t183 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t182, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l14)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb15:;
                {
                    {
                        {
                            uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t185 = (uint8_t)(t184 == ((uint8_t)7ULL));
                            if (!t185) {
                                goto gm_lb21;
                            }
                            gm_b16_8 t186 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 24));
                            gm_l16 = t186;
                            goto gm_lb20;
                        }
gm_lb21:;
                        {
                            uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t188 = (uint8_t)(t187 == ((uint8_t)9ULL));
                            if (!t188) {
                                goto gm_lb22;
                            }
                            gm_b16_8 t189 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 8));
                            gm_l16 = t189;
                            goto gm_lb20;
                        }
gm_lb22:;
                        goto gm_lb19;
                    }
gm_lb20:;
                    gm_b16_8 t190 = gm_l16;
                    gm_l18 = t190;
                    gm_l19 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t191 = gm_l19;
                            uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                            uint8_t t193 = (t191 < t192);
                            if (!t193) {
                                goto gm_lb23;
                            }
                            {
                                void * t194 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                uint64_t t196 = gm_l19;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l20), (((uint8_t *)t194) + (uintptr_t)t196 * 48), 48);
                                        }
                                        {
                                            void * t197 = gm_l0;
                                            gm_b0_1 t198 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t197, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l20)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb26;
                                    }
gm_lb27:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 93, 56);
                                }
gm_lb26:;
                            }
gm_lb25:;
                            uint64_t t199 = gm_l19;
                            uint64_t t200 = (uint64_t)((uint64_t)t199 + (uint64_t)((uint64_t)1ULL));
                            gm_l19 = t200;
                        }
                    }
gm_lb23:;
                    goto gm_lb3;
                }
gm_lb19:;
                {
                    uint8_t t201 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t202 = (uint8_t)(t201 == ((uint8_t)8ULL));
                    if (!t202) {
                        goto gm_lb28;
                    }
                    memmove(((uint8_t *)&F.l21), ((((uint8_t *)t145) + 16) + 16), 64);
                    gm_b16_8 t203 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 80));
                    gm_l22 = t203;
                    {
                        {
                            uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&F.l21) + 0));
                            uint8_t t205 = (uint8_t)(t204 == ((uint8_t)1ULL));
                            if (!t205) {
                                goto gm_lb30;
                            }
                            {
                                memmove(((uint8_t *)&F.l23), (((uint8_t *)&F.l21) + 16), 48);
                            }
                            {
                                void * t206 = gm_l0;
                                gm_b0_1 t207 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t206, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l23)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                    }
gm_lb29:;
                    gm_b16_8 t208 = gm_l22;
                    gm_l24 = t208;
                    gm_l25 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t209 = gm_l25;
                            uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            uint8_t t211 = (t209 < t210);
                            if (!t211) {
                                goto gm_lb31;
                            }
                            {
                                void * t212 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                uint64_t t214 = gm_l25;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l26), (((uint8_t *)t212) + (uintptr_t)t214 * 48), 48);
                                        }
                                        {
                                            void * t215 = gm_l0;
                                            gm_b0_1 t216 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t215, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l26)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 96, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t217 = gm_l25;
                            uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)1ULL));
                            gm_l25 = t218;
                        }
                    }
gm_lb31:;
                    goto gm_lb3;
                }
gm_lb28:;
            }
            {
                {
                    {
                        {
                            uint8_t t219 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t220 = (uint8_t)(t219 == ((uint8_t)14ULL));
                            if (!t220) {
                                goto gm_lb38;
                            }
                            memmove(((uint8_t *)&F.l27), ((((uint8_t *)t145) + 16) + 16), 64);
                            goto gm_lb37;
                        }
gm_lb38:;
                        {
                            uint8_t t221 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t222 = (uint8_t)(t221 == ((uint8_t)15ULL));
                            if (!t222) {
                                goto gm_lb39;
                            }
                            memmove(((uint8_t *)&F.l27), ((((uint8_t *)t145) + 16) + 16), 64);
                            goto gm_lb37;
                        }
gm_lb39:;
                        goto gm_lb36;
                    }
gm_lb37:;
                    {
                        {
                            uint8_t t223 = (uint8_t)((((uint8_t *)&F.l27))[48] != 0);
                            if (!t223) {
                                goto gm_lb41;
                            }
                            {
                                memmove(((uint8_t *)&F.l29), ((uint8_t *)&F.l27), 48);
                            }
                            {
                                void * t224 = gm_l0;
                                gm_b0_1 t225 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t224, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l29)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb40;
                        }
gm_lb41:;
                    }
gm_lb40:;
                    goto gm_lb3;
                }
gm_lb36:;
                {
                    uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t227 = (uint8_t)(t226 == ((uint8_t)25ULL));
                    if (!t227) {
                        goto gm_lb42;
                    }
                    {
                        memmove(((uint8_t *)&F.l30), (((uint8_t *)t145) + 16), 56);
                    }
                    {
                        memmove(((uint8_t *)&F.l31), ((((uint8_t *)t145) + 16) + 64), 48);
                    }
                    {
                        void * t228 = gm_l0;
                        gm_b0_1 t229 = gm_f_check_place_bjmhj7l_sso7d0d((void *)NULL, cx, NULL, t228, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l30)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t230 = gm_l0;
                        gm_b0_1 t231 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t230, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l31)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t232 = gm_l0;
                        uint8_t t233 = gm_f_typed_5uool0u(t232, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l31)));
                        if (t233) {
                            void * t234 = gm_l0;
                            gm_b16_8 t235;
                            GM_ST(void *, (uint8_t *)&t235, (void *)(gm_s0ugop4l95o1j));
                            GM_ST(uintptr_t, (uint8_t *)&t235 + 8, (uintptr_t)(5));
                            void * t236 = gm_l0;
                            void * t237 = GM_LD(void *, (((uint8_t *)t236) + 8));
                            gm_tlg23kb3oj23s t238 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l30));
                            gm_t88rcucg1b7uk t239 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t237, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l31))));
                            gm_tkn42u7na3t81 t240;
                            GM_ST(uint8_t, (uint8_t *)&t240 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t240 + 6, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t240), t239);
                            ((uint8_t *)&t240)[4] = 1;
                            gm_b0_1 t241 = gm_f_same_type_8j3dhk8_sso7d0d((void *)NULL, cx, NULL, t234, t235, &t238, t240);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb3;
                }
gm_lb42:;
                {
                    uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t243 = (uint8_t)(t242 == ((uint8_t)26ULL));
                    if (!t243) {
                        goto gm_lb43;
                    }
                    memmove(((uint8_t *)&F.l32), (((uint8_t *)t145) + 16), 192);
                    {
                        {
                            uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)&F.l32) + 0));
                            uint8_t t245 = (uint8_t)(t244 == ((uint8_t)0ULL));
                            if (!t245) {
                                goto gm_lb45;
                            }
                            {
                                memmove(((uint8_t *)&F.l33), (((uint8_t *)&F.l32) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l34), ((((uint8_t *)&F.l32) + 16) + 48), 48);
                            }
                            {
                                void * t246 = gm_l0;
                                gm_b0_1 t247 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t246, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l33)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t248 = gm_l0;
                                gm_b0_1 t249 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t248, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l34)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                {
                                    void * t250 = gm_l0;
                                    uint8_t t251 = (uint8_t)(GM_LD(void *, ((uint8_t *)t250)) != 0);
                                    if (!t251) {
                                        goto gm_lb47;
                                    }
                                    void * t252 = GM_LD(void *, ((uint8_t *)t250));
                                    gm_l35 = t252;
                                    {
                                        {
                                            {
                                                void * t253 = gm_l0;
                                                uint8_t t254 = gm_f_typed_5uool0u(t253, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l33)));
                                                if (!t254) {
                                                    goto gm_lb49;
                                                }
                                            }
                                            {
                                                void * t255 = gm_l35;
                                                void * t256 = (void *)(((uint8_t *)t255) + 8);
                                                void * t257 = gm_l0;
                                                void * t258 = GM_LD(void *, (((uint8_t *)t257) + 8));
                                                gm_t88rcucg1b7uk t259 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t258, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l33))));
                                                uint8_t t260 = gm_f_is_integer_8d4f9ek(t256, GM_CONV(gm_csguankko4lmhd, t259));
                                                uint8_t t261 = (uint8_t)!t260;
                                                if (!t261) {
                                                    goto gm_lb49;
                                                }
                                            }
                                            {
                                                void * t262 = gm_l0;
                                                void * t263 = gm_l35;
                                                void * t264 = gm_l0;
                                                void * t265 = GM_LD(void *, (((uint8_t *)t264) + 8));
                                                gm_t88rcucg1b7uk t266 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t265, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l33))));
                                                gm_b16_8 t267 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t263, t266);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tnpifv20irnph t268;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t268 + 0), t267);
                                                gm_b16_8 t269 = gm_f_format_bg3na43_sso7d0d((void *)NULL, cx, NULL, t268);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&t269));
                                                gm_b0_1 t271 = gm_f_fault_c0tu7v0_sso7d0d((void *)NULL, cx, NULL, t262, t270);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb48;
                                        }
gm_lb49:;
                                    }
gm_lb48:;
                                    {
                                        {
                                            {
                                                void * t272 = gm_l0;
                                                uint8_t t273 = gm_f_typed_5uool0u(t272, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l34)));
                                                if (!t273) {
                                                    goto gm_lb51;
                                                }
                                            }
                                            {
                                                void * t274 = gm_l35;
                                                void * t275 = (void *)(((uint8_t *)t274) + 8);
                                                void * t276 = gm_l0;
                                                void * t277 = GM_LD(void *, (((uint8_t *)t276) + 8));
                                                gm_t88rcucg1b7uk t278 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t277, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l34))));
                                                gm_tlehlk3mrhb8h t279;
                                                gm_f_kind_jcnt4hm((void *)&t279, t275, GM_CONV(gm_csguankko4lmhd, t278));
                                                uint8_t t280 = GM_LD(uint8_t, (((uint8_t *)&t279) + 0));
                                                uint8_t t281 = (uint8_t)(!(t280 == ((uint8_t)1ULL)));
                                                if (!t281) {
                                                    goto gm_lb51;
                                                }
                                            }
                                            {
                                                void * t282 = gm_l0;
                                                void * t283 = gm_l35;
                                                void * t284 = gm_l0;
                                                void * t285 = GM_LD(void *, (((uint8_t *)t284) + 8));
                                                gm_t88rcucg1b7uk t286 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t285, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l34))));
                                                gm_b16_8 t287 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t283, t286);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tnpifv20irnph t288;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t288 + 0), t287);
                                                gm_b16_8 t289 = gm_f_format_gi0picn_sso7d0d((void *)NULL, cx, NULL, t288);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t290 = GM_LD(gm_b16_8, ((uint8_t *)&t289));
                                                gm_b0_1 t291 = gm_f_fault_c0tu7v0_sso7d0d((void *)NULL, cx, NULL, t282, t290);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb50;
                                        }
gm_lb51:;
                                    }
gm_lb50:;
                                    goto gm_lb46;
                                }
gm_lb47:;
                            }
gm_lb46:;
                            goto gm_lb44;
                        }
gm_lb45:;
                        {
                            uint8_t t292 = GM_LD(uint8_t, (((uint8_t *)&F.l32) + 0));
                            uint8_t t293 = (uint8_t)(t292 == ((uint8_t)1ULL));
                            if (!t293) {
                                goto gm_lb52;
                            }
                            {
                                memmove(((uint8_t *)&F.l36), (((uint8_t *)&F.l32) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l37), ((((uint8_t *)&F.l32) + 16) + 48), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l38), ((((uint8_t *)&F.l32) + 16) + 96), 64);
                            }
                            {
                                void * t294 = gm_l0;
                                gm_b0_1 t295 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t294, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l36)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t296 = gm_l0;
                                gm_b0_1 t297 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t296, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l37)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                {
                                    uint8_t t298 = (uint8_t)((((uint8_t *)&F.l38))[48] != 0);
                                    if (!t298) {
                                        goto gm_lb54;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l39), ((uint8_t *)&F.l38), 48);
                                    }
                                    {
                                        void * t299 = gm_l0;
                                        gm_b0_1 t300 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t299, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l39)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb53;
                                }
gm_lb54:;
                            }
gm_lb53:;
                            goto gm_lb44;
                        }
gm_lb52:;
                        {
                            uint8_t t301 = GM_LD(uint8_t, (((uint8_t *)&F.l32) + 0));
                            uint8_t t302 = (uint8_t)(t301 == ((uint8_t)2ULL));
                            if (!t302) {
                                goto gm_lb55;
                            }
                            {
                                memmove(((uint8_t *)&F.l40), (((uint8_t *)&F.l32) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l41), ((((uint8_t *)&F.l32) + 16) + 48), 56);
                            }
                            {
                                void * t303 = gm_l0;
                                gm_b0_1 t304 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t303, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l40)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t305 = gm_l0;
                                gm_b0_1 t306 = gm_f_check_place_bjmhj7l_sso7d0d((void *)NULL, cx, NULL, t305, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l41)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb44;
                        }
gm_lb55:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 104, 22);
                    }
gm_lb44:;
                    goto gm_lb3;
                }
gm_lb43:;
            }
            {
                {
                    {
                        {
                            uint8_t t307 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t308 = (uint8_t)(t307 == ((uint8_t)10ULL));
                            if (!t308) {
                                goto gm_lb58;
                            }
                            goto gm_lb57;
                        }
gm_lb58:;
                        {
                            uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t310 = (uint8_t)(t309 == ((uint8_t)19ULL));
                            if (!t310) {
                                goto gm_lb59;
                            }
                            goto gm_lb57;
                        }
gm_lb59:;
                        {
                            uint8_t t311 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t312 = (uint8_t)(t311 == ((uint8_t)16ULL));
                            if (!t312) {
                                goto gm_lb60;
                            }
                            goto gm_lb57;
                        }
gm_lb60:;
                        {
                            uint8_t t313 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t314 = (uint8_t)(t313 == ((uint8_t)17ULL));
                            if (!t314) {
                                goto gm_lb61;
                            }
                            goto gm_lb57;
                        }
gm_lb61:;
                        {
                            uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t316 = (uint8_t)(t315 == ((uint8_t)18ULL));
                            if (!t316) {
                                goto gm_lb62;
                            }
                            goto gm_lb57;
                        }
gm_lb62:;
                        {
                            uint8_t t317 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t318 = (uint8_t)(t317 == ((uint8_t)42ULL));
                            if (!t318) {
                                goto gm_lb63;
                            }
                            goto gm_lb57;
                        }
gm_lb63:;
                        {
                            uint8_t t319 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t320 = (uint8_t)(t319 == ((uint8_t)43ULL));
                            if (!t320) {
                                goto gm_lb64;
                            }
                            goto gm_lb57;
                        }
gm_lb64:;
                        {
                            uint8_t t321 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t322 = (uint8_t)(t321 == ((uint8_t)44ULL));
                            if (!t322) {
                                goto gm_lb65;
                            }
                            goto gm_lb57;
                        }
gm_lb65:;
                        {
                            uint8_t t323 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t324 = (uint8_t)(t323 == ((uint8_t)45ULL));
                            if (!t324) {
                                goto gm_lb66;
                            }
                            goto gm_lb57;
                        }
gm_lb66:;
                        goto gm_lb56;
                    }
gm_lb57:;
                    goto gm_lb3;
                }
gm_lb56:;
                {
                    uint8_t t325 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t326 = (uint8_t)(t325 == ((uint8_t)11ULL));
                    if (!t326) {
                        goto gm_lb67;
                    }
                    {
                        memmove(((uint8_t *)&F.l42), ((((uint8_t *)t145) + 16) + 16), 48);
                    }
                    {
                        void * t327 = gm_l0;
                        gm_b0_1 t328 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t327, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l42)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb67:;
                {
                    uint8_t t329 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t330 = (uint8_t)(t329 == ((uint8_t)12ULL));
                    if (!t330) {
                        goto gm_lb68;
                    }
                    {
                        memmove(((uint8_t *)&F.l43), ((((uint8_t *)t145) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l44), ((((uint8_t *)t145) + 16) + 64), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l45), ((((uint8_t *)t145) + 16) + 112), 48);
                    }
                    {
                        void * t331 = gm_l0;
                        gm_b0_1 t332 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t331, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l43)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t333 = gm_l0;
                        gm_b0_1 t334 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t333, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l44)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t335 = gm_l0;
                        gm_b0_1 t336 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t335, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l45)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb68:;
            }
            {
                {
                    uint8_t t337 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t338 = (uint8_t)(t337 == ((uint8_t)13ULL));
                    if (!t338) {
                        goto gm_lb69;
                    }
                    {
                        memmove(((uint8_t *)&F.l46), (((uint8_t *)t145) + 16), 64);
                    }
                    gm_b16_8 t339 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 96));
                    gm_l47 = t339;
                    {
                        memmove(((uint8_t *)&F.l48), ((((uint8_t *)t145) + 16) + 112), 64);
                    }
                    {
                        {
                            uint8_t t340 = GM_LD(uint8_t, (((uint8_t *)&F.l46) + 0));
                            uint8_t t341 = (uint8_t)(t340 == ((uint8_t)1ULL));
                            if (!t341) {
                                goto gm_lb71;
                            }
                            {
                                memmove(((uint8_t *)&F.l49), (((uint8_t *)&F.l46) + 16), 48);
                            }
                            {
                                void * t342 = gm_l0;
                                gm_b0_1 t343 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t342, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l49)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb70;
                        }
gm_lb71:;
                    }
gm_lb70:;
                    gm_b16_8 t344 = gm_l47;
                    gm_l50 = t344;
                    gm_l51 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t345 = gm_l51;
                            uint64_t t346 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                            uint8_t t347 = (t345 < t346);
                            if (!t347) {
                                goto gm_lb72;
                            }
                            {
                                void * t348 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                uint64_t t349 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                uint64_t t350 = gm_l51;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l52), (((uint8_t *)t348) + (uintptr_t)t350 * 48), 48);
                                        }
                                        {
                                            void * t351 = gm_l0;
                                            gm_b0_1 t352 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t351, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l52)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb75;
                                    }
gm_lb76:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 132, 13);
                                }
gm_lb75:;
                            }
gm_lb74:;
                            uint64_t t353 = gm_l51;
                            uint64_t t354 = (uint64_t)((uint64_t)t353 + (uint64_t)((uint64_t)1ULL));
                            gm_l51 = t354;
                        }
                    }
gm_lb72:;
                    {
                        {
                            uint8_t t355 = (uint8_t)((((uint8_t *)&F.l48))[48] != 0);
                            if (!t355) {
                                goto gm_lb78;
                            }
                            {
                                memmove(((uint8_t *)&F.l53), ((uint8_t *)&F.l48), 48);
                            }
                            {
                                void * t356 = gm_l0;
                                gm_b0_1 t357 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t356, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l53)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb77;
                        }
gm_lb78:;
                    }
gm_lb77:;
                    goto gm_lb3;
                }
gm_lb69:;
                {
                    uint8_t t358 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t359 = (uint8_t)(t358 == ((uint8_t)27ULL));
                    if (!t359) {
                        goto gm_lb79;
                    }
                    uint32_t t360 = GM_LD(uint32_t, (((uint8_t *)t145) + 16));
                    gm_l54 = t360;
                    gm_b16_8 t361 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 8));
                    gm_l55 = t361;
                    void * t362 = gm_l0;
                    uint32_t t363 = gm_l54;
                    gm_b0_1 t364 = gm_f_check_define_00335ri_sso7d0d((void *)NULL, cx, NULL, t362, t363);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t365 = gm_l0;
                    void * t366 = (void *)(((uint8_t *)t365) + 176);
                    uint32_t t367 = gm_l54;
                    gm_b0_1 t368 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t366, t367);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t369 = gm_l0;
                    gm_b16_8 t370 = gm_l55;
                    gm_b16_8 t371 = GM_LD(gm_b16_8, ((uint8_t *)&t370));
                    gm_b0_1 t372 = gm_f_check_list_0iaa8b5_sso7d0d((void *)NULL, cx, NULL, t369, t371, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t373 = gm_l0;
                    void * t374 = (void *)(((uint8_t *)t373) + 176);
                    gm_t9805qtonbsag t375 = gm_f_pop_570g79n(t374);
                    goto gm_lb3;
                }
gm_lb79:;
            }
            {
                {
                    uint8_t t376 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t377 = (uint8_t)(t376 == ((uint8_t)28ULL));
                    if (!t377) {
                        goto gm_lb80;
                    }
                    uint32_t t378 = GM_LD(uint32_t, (((uint8_t *)t145) + 16));
                    gm_l56 = t378;
                    gm_b16_8 t379 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 8));
                    gm_l57 = t379;
                    void * t380 = gm_l0;
                    uint32_t t381 = gm_l56;
                    gm_b0_1 t382 = gm_f_check_define_00335ri_sso7d0d((void *)NULL, cx, NULL, t380, t381);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t383 = gm_l0;
                    void * t384 = (void *)(((uint8_t *)t383) + 176);
                    uint32_t x387 = ((uint32_t)4294967295ULL);
                    uint32_t r385 = (uint32_t)(x387 - ((uint32_t)1ULL)); bool o386 = r385 > x387;
                    if (o386) gm_trap("integer overflow in `-`", gm_srcpafnhrjbrdqq, 144, 25);
                    uint32_t t388 = r385;
                    gm_b0_1 t389 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t384, t388);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t390 = gm_l0;
                    gm_b16_8 t391 = gm_l57;
                    gm_b16_8 t392 = GM_LD(gm_b16_8, ((uint8_t *)&t391));
                    gm_b0_1 t393 = gm_f_check_list_0iaa8b5_sso7d0d((void *)NULL, cx, NULL, t390, t392, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t394 = gm_l0;
                    void * t395 = (void *)(((uint8_t *)t394) + 176);
                    gm_t9805qtonbsag t396 = gm_f_pop_570g79n(t395);
                    goto gm_lb3;
                }
gm_lb80:;
                {
                    uint8_t t397 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t398 = (uint8_t)(t397 == ((uint8_t)29ULL));
                    if (!t398) {
                        goto gm_lb81;
                    }
                    {
                        memmove(((uint8_t *)&F.l58), (((uint8_t *)t145) + 16), 48);
                    }
                    gm_b16_8 t399 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 48));
                    gm_l59 = t399;
                    gm_b16_8 t400 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 64));
                    gm_l60 = t400;
                    {
                        void * t401 = gm_l0;
                        gm_b0_1 t402 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t401, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l58)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t403 = gm_l0;
                    gm_b16_8 t404 = gm_l59;
                    gm_b16_8 t405 = GM_LD(gm_b16_8, ((uint8_t *)&t404));
                    gm_b0_1 t406 = gm_f_check_list_0iaa8b5_sso7d0d((void *)NULL, cx, NULL, t403, t405, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t407 = gm_l0;
                    gm_b16_8 t408 = gm_l60;
                    gm_b16_8 t409 = GM_LD(gm_b16_8, ((uint8_t *)&t408));
                    gm_b0_1 t410 = gm_f_check_list_0iaa8b5_sso7d0d((void *)NULL, cx, NULL, t407, t409, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb81:;
                {
                    uint8_t t411 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t412 = (uint8_t)(t411 == ((uint8_t)30ULL));
                    if (!t412) {
                        goto gm_lb82;
                    }
                    uint32_t t413 = GM_LD(uint32_t, (((uint8_t *)t145) + 16));
                    gm_l61 = t413;
                    void * t414 = gm_l0;
                    uint32_t t415 = gm_l61;
                    gm_b0_1 t416 = gm_f_check_target_flebqpd_sso7d0d((void *)NULL, cx, NULL, t414, t415);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb82:;
                {
                    uint8_t t417 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t418 = (uint8_t)(t417 == ((uint8_t)31ULL));
                    if (!t418) {
                        goto gm_lb83;
                    }
                    {
                        memmove(((uint8_t *)&F.l62), (((uint8_t *)t145) + 16), 48);
                    }
                    uint32_t t419 = GM_LD(uint32_t, ((((uint8_t *)t145) + 16) + 52));
                    gm_l63 = t419;
                    {
                        void * t420 = gm_l0;
                        gm_b0_1 t421 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t420, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l62)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t422 = gm_l0;
                    uint32_t t423 = gm_l63;
                    gm_b0_1 t424 = gm_f_check_target_flebqpd_sso7d0d((void *)NULL, cx, NULL, t422, t423);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb83:;
            }
            {
                {
                    uint8_t t425 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t426 = (uint8_t)(t425 == ((uint8_t)32ULL));
                    if (!t426) {
                        goto gm_lb84;
                    }
                    memmove(((uint8_t *)&F.l64), (((uint8_t *)t145) + 16), 64);
                    {
                        {
                            uint8_t t427 = (uint8_t)((((uint8_t *)&F.l64))[48] != 0);
                            if (!t427) {
                                goto gm_lb86;
                            }
                            {
                                memmove(((uint8_t *)&F.l65), ((uint8_t *)&F.l64), 48);
                            }
                            {
                                void * t428 = gm_l0;
                                gm_b0_1 t429 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t428, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l65)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb85;
                        }
gm_lb86:;
                    }
gm_lb85:;
                    goto gm_lb3;
                }
gm_lb84:;
                {
                    uint8_t t430 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t431 = (uint8_t)(t430 == ((uint8_t)33ULL));
                    if (!t431) {
                        goto gm_lb87;
                    }
                    gm_b16_8 t432 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 8));
                    gm_l66 = t432;
                    uint8_t t433 = gm_l2;
                    uint8_t t434 = (uint8_t)!t433;
                    if (t434) {
                        void * t435 = gm_l0;
                        gm_b16_8 t436;
                        GM_ST(void *, (uint8_t *)&t436, (void *)(gm_sjrj6qdrion32));
                        GM_ST(uintptr_t, (uint8_t *)&t436 + 8, (uintptr_t)(34));
                        gm_b0_1 t437 = gm_f_fault_c0tu7v0_sso7d0d((void *)NULL, cx, NULL, t435, t436);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t438 = gm_l0;
                    void * t439 = (void *)(((uint8_t *)t438) + 176);
                    gm_b0_1 t440 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t439, ((uint32_t)4294967295ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t441 = gm_l0;
                    gm_b16_8 t442 = gm_l66;
                    gm_b16_8 t443 = GM_LD(gm_b16_8, ((uint8_t *)&t442));
                    gm_b0_1 t444 = gm_f_check_list_0iaa8b5_sso7d0d((void *)NULL, cx, NULL, t441, t443, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t445 = gm_l0;
                    void * t446 = (void *)(((uint8_t *)t445) + 176);
                    gm_t9805qtonbsag t447 = gm_f_pop_570g79n(t446);
                    goto gm_lb3;
                }
gm_lb87:;
                {
                    uint8_t t448 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t449 = (uint8_t)(t448 == ((uint8_t)34ULL));
                    if (!t449) {
                        goto gm_lb88;
                    }
                    {
                        memmove(((uint8_t *)&F.l67), (((uint8_t *)t145) + 16), 48);
                    }
                    {
                        void * t450 = gm_l0;
                        gm_b0_1 t451 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t450, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l67)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb88:;
                {
                    uint8_t t452 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t453 = (uint8_t)(t452 == ((uint8_t)35ULL));
                    if (!t453) {
                        goto gm_lb89;
                    }
                    memmove(((uint8_t *)&F.l68), (((uint8_t *)t145) + 16), 64);
                    {
                        {
                            uint8_t t454 = (uint8_t)((((uint8_t *)&F.l68))[48] != 0);
                            if (!t454) {
                                goto gm_lb91;
                            }
                            {
                                memmove(((uint8_t *)&F.l69), ((uint8_t *)&F.l68), 48);
                            }
                            {
                                void * t455 = gm_l0;
                                gm_b0_1 t456 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t455, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l69)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb90;
                        }
gm_lb91:;
                    }
gm_lb90:;
                    goto gm_lb3;
                }
gm_lb89:;
                {
                    {
                        {
                            uint8_t t457 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t458 = (uint8_t)(t457 == ((uint8_t)20ULL));
                            if (!t458) {
                                goto gm_lb94;
                            }
                            {
                                memmove(((uint8_t *)&F.l70), ((((uint8_t *)t145) + 16) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l71), ((((uint8_t *)t145) + 16) + 64), 48);
                            }
                            goto gm_lb93;
                        }
gm_lb94:;
                        {
                            uint8_t t459 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                            uint8_t t460 = (uint8_t)(t459 == ((uint8_t)22ULL));
                            if (!t460) {
                                goto gm_lb95;
                            }
                            {
                                memmove(((uint8_t *)&F.l70), ((((uint8_t *)t145) + 16) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l71), ((((uint8_t *)t145) + 16) + 80), 48);
                            }
                            goto gm_lb93;
                        }
gm_lb95:;
                        goto gm_lb92;
                    }
gm_lb93:;
                    {
                        void * t461 = gm_l0;
                        gm_b0_1 t462 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t461, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l70)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t463 = gm_l0;
                        gm_b0_1 t464 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t463, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l71)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb92:;
            }
            {
                {
                    uint8_t t465 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t466 = (uint8_t)(t465 == ((uint8_t)21ULL));
                    if (!t466) {
                        goto gm_lb96;
                    }
                    {
                        memmove(((uint8_t *)&F.l74), ((((uint8_t *)t145) + 16) + 16), 48);
                    }
                    {
                        void * t467 = gm_l0;
                        gm_b0_1 t468 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t467, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l74)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb96:;
                {
                    uint8_t t469 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t470 = (uint8_t)(t469 == ((uint8_t)36ULL));
                    if (!t470) {
                        goto gm_lb97;
                    }
                    gm_b16_8 t471 = GM_LD(gm_b16_8, (((uint8_t *)t145) + 16));
                    gm_l75 = t471;
                    void * t472 = gm_l0;
                    gm_b16_8 t473 = gm_l75;
                    gm_b16_8 t474 = GM_LD(gm_b16_8, ((uint8_t *)&t473));
                    gm_b0_1 t475 = gm_f_check_list_0iaa8b5_sso7d0d((void *)NULL, cx, NULL, t472, t474, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb97:;
                {
                    uint8_t t476 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t477 = (uint8_t)(t476 == ((uint8_t)37ULL));
                    if (!t477) {
                        goto gm_lb98;
                    }
                    uint32_t t478 = GM_LD(uint32_t, (((uint8_t *)t145) + 16));
                    gm_l76 = t478;
                    gm_b16_8 t479 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 8));
                    gm_l77 = t479;
                    memmove(((uint8_t *)&F.l78), ((((uint8_t *)t145) + 16) + 32), 64);
                    gm_b16_8 t480 = GM_LD(gm_b16_8, ((((uint8_t *)t145) + 16) + 96));
                    gm_l79 = t480;
                    {
                        {
                            uint8_t t481 = (uint8_t)((((uint8_t *)&F.l78))[48] != 0);
                            if (!t481) {
                                goto gm_lb100;
                            }
                            {
                                memmove(((uint8_t *)&F.l80), ((uint8_t *)&F.l78), 48);
                            }
                            {
                                void * t482 = gm_l0;
                                gm_b0_1 t483 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t482, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l80)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb99;
                        }
gm_lb100:;
                    }
gm_lb99:;
                    void * t484 = gm_l0;
                    uint32_t t485 = gm_l76;
                    gm_b0_1 t486 = gm_f_check_define_00335ri_sso7d0d((void *)NULL, cx, NULL, t484, t485);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t487 = gm_l0;
                    void * t488 = (void *)(((uint8_t *)t487) + 176);
                    uint32_t t489 = gm_l76;
                    gm_b0_1 t490 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t488, t489);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t491 = gm_l0;
                    void * t492 = gm_l0;
                    uint32_t t493 = GM_LD(uint32_t, (((uint8_t *)t492) + 216));
                    uint32_t r494; bool o495 = __builtin_add_overflow(t493, ((uint32_t)1ULL), &r494);
                    if (o495) gm_trap("integer overflow in `+`", gm_srcpafnhrjbrdqq, 177, 13);
                    uint32_t t496 = r494;
                    GM_ST(uint32_t, (((uint8_t *)t491) + 216), t496);
                    void * t497 = gm_l0;
                    gm_b16_8 t498 = gm_l77;
                    gm_b16_8 t499 = GM_LD(gm_b16_8, ((uint8_t *)&t498));
                    gm_b0_1 t500 = gm_f_check_list_0iaa8b5_sso7d0d((void *)NULL, cx, NULL, t497, t499, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t501 = gm_l0;
                    void * t502 = gm_l0;
                    uint32_t t503 = GM_LD(uint32_t, (((uint8_t *)t502) + 216));
                    uint32_t x506 = t503;
                    uint32_t r504 = (uint32_t)(x506 - ((uint32_t)1ULL)); bool o505 = r504 > x506;
                    if (o505) gm_trap("integer overflow in `-`", gm_srcpafnhrjbrdqq, 179, 13);
                    uint32_t t507 = r504;
                    GM_ST(uint32_t, (((uint8_t *)t501) + 216), t507);
                    void * t508 = gm_l0;
                    gm_b16_8 t509 = gm_l79;
                    gm_b16_8 t510 = GM_LD(gm_b16_8, ((uint8_t *)&t509));
                    gm_b0_1 t511 = gm_f_check_list_0iaa8b5_sso7d0d((void *)NULL, cx, NULL, t508, t510, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t512 = gm_l0;
                    void * t513 = (void *)(((uint8_t *)t512) + 176);
                    gm_t9805qtonbsag t514 = gm_f_pop_570g79n(t513);
                    goto gm_lb3;
                }
gm_lb98:;
            }
            {
                {
                    uint8_t t515 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t516 = (uint8_t)(t515 == ((uint8_t)38ULL));
                    if (!t516) {
                        goto gm_lb101;
                    }
                    memmove(((uint8_t *)&F.l81), (((uint8_t *)t145) + 16), 80);
                    void * t517 = gm_l0;
                    uint32_t t518 = GM_LD(uint32_t, (((uint8_t *)t517) + 216));
                    uint8_t t519 = ((t518 == ((uint32_t)0ULL)));
                    if (t519) {
                        void * t520 = gm_l0;
                        gm_b16_8 t521;
                        GM_ST(void *, (uint8_t *)&t521, (void *)(gm_sqbstqdssta1a));
                        GM_ST(uintptr_t, (uint8_t *)&t521 + 8, (uintptr_t)(47));
                        gm_b0_1 t522 = gm_f_fault_c0tu7v0_sso7d0d((void *)NULL, cx, NULL, t520, t521);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t523 = GM_LD(uint8_t, (((uint8_t *)&F.l81) + 0));
                            uint8_t t524 = (uint8_t)(t523 == ((uint8_t)0ULL));
                            if (!t524) {
                                goto gm_lb103;
                            }
                            goto gm_lb102;
                        }
gm_lb103:;
                        {
                            {
                                {
                                    uint8_t t525 = GM_LD(uint8_t, (((uint8_t *)&F.l81) + 0));
                                    uint8_t t526 = (uint8_t)(t525 == ((uint8_t)1ULL));
                                    if (!t526) {
                                        goto gm_lb106;
                                    }
                                    memmove(((uint8_t *)&F.l82), ((((uint8_t *)&F.l81) + 16) + 16), 48);
                                    goto gm_lb105;
                                }
gm_lb106:;
                                {
                                    uint8_t t527 = GM_LD(uint8_t, (((uint8_t *)&F.l81) + 0));
                                    uint8_t t528 = (uint8_t)(t527 == ((uint8_t)2ULL));
                                    if (!t528) {
                                        goto gm_lb107;
                                    }
                                    memmove(((uint8_t *)&F.l82), ((((uint8_t *)&F.l81) + 16) + 16), 48);
                                    goto gm_lb105;
                                }
gm_lb107:;
                                goto gm_lb104;
                            }
gm_lb105:;
                            void * t529 = gm_l0;
                            gm_b0_1 t530 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t529, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l82)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb102;
                        }
gm_lb104:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 185, 13);
                    }
gm_lb102:;
                    goto gm_lb3;
                }
gm_lb101:;
                {
                    uint8_t t531 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t532 = (uint8_t)(t531 == ((uint8_t)39ULL));
                    if (!t532) {
                        goto gm_lb108;
                    }
                    memmove(((uint8_t *)&F.l84), ((((uint8_t *)t145) + 16) + 16), 64);
                    {
                        {
                            uint8_t t533 = (uint8_t)((((uint8_t *)&F.l84))[48] != 0);
                            if (!t533) {
                                goto gm_lb110;
                            }
                            {
                                memmove(((uint8_t *)&F.l85), ((uint8_t *)&F.l84), 48);
                            }
                            {
                                void * t534 = gm_l0;
                                gm_b0_1 t535 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t534, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l85)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb109;
                        }
gm_lb110:;
                    }
gm_lb109:;
                    goto gm_lb3;
                }
gm_lb108:;
                {
                    uint8_t t536 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t537 = (uint8_t)(t536 == ((uint8_t)40ULL));
                    if (!t537) {
                        goto gm_lb111;
                    }
                    {
                        memmove(((uint8_t *)&F.l86), (((uint8_t *)t145) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l87), ((((uint8_t *)t145) + 16) + 48), 48);
                    }
                    {
                        void * t538 = gm_l0;
                        gm_b0_1 t539 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t538, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l86)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t540 = gm_l0;
                        gm_b0_1 t541 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t540, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l87)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb111:;
            }
            {
                {
                    uint8_t t542 = GM_LD(uint8_t, (((uint8_t *)t145) + 0));
                    uint8_t t543 = (uint8_t)(t542 == ((uint8_t)41ULL));
                    if (!t543) {
                        goto gm_lb112;
                    }
                    {
                        memmove(((uint8_t *)&F.l88), (((uint8_t *)t145) + 16), 48);
                    }
                    {
                        void * t544 = gm_l0;
                        gm_b0_1 t545 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t544, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l88)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb112:;
                gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 81, 5);
            }
        }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_list_0iaa8b5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_check_list_0iaa8b5 F;
    void * gm_l0; /* v */
    gm_b16_8 gm_l1; /* insts */
    uint8_t gm_l2; /* block_body */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint32_t gm_l7; /* t */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint32_t gm_l10; /* t */
    GM_STACK_CHECK(&F, 438u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l11;
    gm_trqfvmjtt4sij t14;
    gm_f_list_go2qg0b((void *)&t14, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t14;
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t15;
    {
        for (;;) {
            uint64_t t16 = gm_l5;
            uint64_t t17 = gm_l4;
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t19 = gm_l5;
                        gm_l6 = t19;
                        void * t20 = gm_l0;
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t23 = gm_l6;
                        void * t24 = (void *)(((uint8_t *)t21) + (uintptr_t)t23 * 224);
                        uint8_t t25 = gm_l2;
                        gm_b0_1 t26 = gm_f_check_inst_l48k34t((void *)NULL, cx, NULL, t20, t24, t25);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            {
                                void * t27 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t29 = gm_l6;
                                void * t30 = (void *)(((uint8_t *)t27) + (uintptr_t)t29 * 224);
                                gm_t9805qtonbsag t31 = gm_f_dst_of_c0rv8d0(t30);
                                gm_l11 = t31;
                                uint8_t t32 = (uint8_t)((((uint8_t *)&gm_l11))[4] != 0);
                                if (!t32) {
                                    goto gm_lb7;
                                }
                                uint32_t t33 = GM_LD(uint32_t, ((uint8_t *)&gm_l11));
                                gm_l7 = t33;
                                uint32_t t34 = gm_l7;
                                uint64_t t35 = (uint64_t)t34;
                                void * t36 = gm_l0;
                                uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t36) + 96) + 8));
                                uint8_t t38 = (t35 < t37);
                                if (t38) {
                                    void * t39 = gm_l0;
                                    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 96));
                                    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 96) + 8));
                                    uint32_t t42 = gm_l7;
                                    if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srcpafnhrjbrdqq, 63, 17);
                                    GM_ST(uint8_t, (((uint8_t *)t40) + (uintptr_t)t42 * 1), ((uint8_t)1));
                                    void * t43 = (void *)((uint8_t *)&F.l3);
                                    uint32_t t44 = gm_l7;
                                    gm_b0_1 t45 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t43, t44);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 59, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t46 = gm_l5;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t47;
        }
    }
gm_lb1:;
    gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_l8 = t48;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t49 = gm_l9;
            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t51 = (t49 < t50);
            if (!t51) {
                goto gm_lb8;
            }
            {
                void * t52 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t54 = gm_l9;
                {
                    {
                        uint32_t t55 = GM_LD(uint32_t, (((uint8_t *)t52) + (uintptr_t)t54 * 4));
                        gm_l10 = t55;
                        void * t56 = gm_l0;
                        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 96));
                        uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t56) + 96) + 8));
                        uint32_t t59 = gm_l10;
                        if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_srcpafnhrjbrdqq, 68, 21);
                        GM_ST(uint8_t, (((uint8_t *)t57) + (uintptr_t)t59 * 1), ((uint8_t)0));
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 68, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t60 = gm_l9;
            uint64_t t61 = (uint64_t)((uint64_t)t60 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t61;
        }
    }
gm_lb8:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_list_0iaa8b5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_check_list_0iaa8b5 F;
    void * gm_l0; /* v */
    gm_b16_8 gm_l1; /* insts */
    uint8_t gm_l2; /* block_body */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint32_t gm_l7; /* t */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint32_t gm_l10; /* t */
    GM_STACK_CHECK(&F, 438u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l11;
    gm_trqfvmjtt4sij t14;
    gm_f_list_go2qg0b_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t14;
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t15;
    {
        for (;;) {
            uint64_t t16 = gm_l5;
            uint64_t t17 = gm_l4;
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t19 = gm_l5;
                        gm_l6 = t19;
                        void * t20 = gm_l0;
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t23 = gm_l6;
                        void * t24 = (void *)(((uint8_t *)t21) + (uintptr_t)t23 * 224);
                        uint8_t t25 = gm_l2;
                        gm_b0_1 t26 = gm_f_check_inst_l48k34t_sso7d0d((void *)NULL, cx, NULL, t20, t24, t25);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            {
                                void * t27 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t29 = gm_l6;
                                void * t30 = (void *)(((uint8_t *)t27) + (uintptr_t)t29 * 224);
                                gm_t9805qtonbsag t31 = gm_f_dst_of_c0rv8d0(t30);
                                gm_l11 = t31;
                                uint8_t t32 = (uint8_t)((((uint8_t *)&gm_l11))[4] != 0);
                                if (!t32) {
                                    goto gm_lb7;
                                }
                                uint32_t t33 = GM_LD(uint32_t, ((uint8_t *)&gm_l11));
                                gm_l7 = t33;
                                uint32_t t34 = gm_l7;
                                uint64_t t35 = (uint64_t)t34;
                                void * t36 = gm_l0;
                                uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t36) + 96) + 8));
                                uint8_t t38 = (t35 < t37);
                                if (t38) {
                                    void * t39 = gm_l0;
                                    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 96));
                                    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 96) + 8));
                                    uint32_t t42 = gm_l7;
                                    if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srcpafnhrjbrdqq, 63, 17);
                                    GM_ST(uint8_t, (((uint8_t *)t40) + (uintptr_t)t42 * 1), ((uint8_t)1));
                                    void * t43 = (void *)((uint8_t *)&F.l3);
                                    uint32_t t44 = gm_l7;
                                    gm_b0_1 t45 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t43, t44);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 59, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t46 = gm_l5;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t47;
        }
    }
gm_lb1:;
    gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_l8 = t48;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t49 = gm_l9;
            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t51 = (t49 < t50);
            if (!t51) {
                goto gm_lb8;
            }
            {
                void * t52 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t54 = gm_l9;
                {
                    {
                        uint32_t t55 = GM_LD(uint32_t, (((uint8_t *)t52) + (uintptr_t)t54 * 4));
                        gm_l10 = t55;
                        void * t56 = gm_l0;
                        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 96));
                        uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t56) + 96) + 8));
                        uint32_t t59 = gm_l10;
                        if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_srcpafnhrjbrdqq, 68, 21);
                        GM_ST(uint8_t, (((uint8_t *)t57) + (uintptr_t)t59 * 1), ((uint8_t)0));
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 68, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t60 = gm_l9;
            uint64_t t61 = (uint64_t)((uint64_t)t60 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t61;
        }
    }
gm_lb8:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_place_bjmhj7l(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_check_place_bjmhj7l F;
    void * gm_l0; /* v */
    uint32_t gm_l2; /* l */
    uint32_t gm_l3; /* t */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 240u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
            if (!t22) {
                goto gm_lb2;
            }
            uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
            gm_l2 = t23;
            uint32_t t24 = gm_l2;
            uint64_t t25 = (uint64_t)t24;
            void * t26 = gm_l0;
            void * t27 = GM_LD(void *, (((uint8_t *)t26) + 8));
            uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
            uint8_t t29 = (t25 >= t28);
            if (t29) {
                void * t30 = gm_l0;
                uint32_t t31 = gm_l2;
                gm_t88rcucg1b7uk t32;
                GM_ST(uint32_t, ((uint8_t *)&t32 + 0), t31);
                gm_b16_8 t33 = gm_f_format_sbobj14((void *)NULL, cx, NULL, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
                gm_b0_1 t35 = gm_f_fault_c0tu7v0((void *)NULL, cx, NULL, t30, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)4ULL));
            if (!t37) {
                goto gm_lb3;
            }
            uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
            gm_l3 = t38;
            void * t39 = gm_l0;
            uint32_t t40 = gm_l3;
            gm_b0_1 t41 = gm_f_check_read_t3fid3k((void *)NULL, cx, NULL, t39, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            {
                {
                    uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)1ULL));
                    if (!t43) {
                        goto gm_lb6;
                    }
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)2ULL));
                    if (!t45) {
                        goto gm_lb7;
                    }
                    goto gm_lb5;
                }
gm_lb7:;
                {
                    uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)3ULL));
                    if (!t47) {
                        goto gm_lb8;
                    }
                    goto gm_lb5;
                }
gm_lb8:;
                goto gm_lb4;
            }
gm_lb5:;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 234, 5);
    }
gm_lb1:;
    gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 40));
    gm_l4 = t48;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t49 = gm_l5;
            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t51 = (t49 < t50);
            if (!t51) {
                goto gm_lb9;
            }
            {
                void * t52 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t54 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t52) + (uintptr_t)t54 * 80), 80);
                        {
                            {
                                {
                                    {
                                        uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                        uint8_t t56 = (uint8_t)(t55 == ((uint8_t)1ULL));
                                        if (!t56) {
                                            goto gm_lb17;
                                        }
                                        memmove(((uint8_t *)&F.l7), (((uint8_t *)&F.l6) + 16), 48);
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    {
                                        uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                        uint8_t t58 = (uint8_t)(t57 == ((uint8_t)2ULL));
                                        if (!t58) {
                                            goto gm_lb18;
                                        }
                                        memmove(((uint8_t *)&F.l7), (((uint8_t *)&F.l6) + 16), 48);
                                        goto gm_lb16;
                                    }
gm_lb18:;
                                    goto gm_lb15;
                                }
gm_lb16:;
                                void * t59 = gm_l0;
                                gm_b0_1 t60 = gm_f_check_value_5jn6ef5((void *)NULL, cx, NULL, t59, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l7)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                            {
                                goto gm_lb14;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 240, 9);
                        }
gm_lb14:;
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 239, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t61 = gm_l5;
            uint64_t t62 = (uint64_t)((uint64_t)t61 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t62;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_place_bjmhj7l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_check_place_bjmhj7l F;
    void * gm_l0; /* v */
    uint32_t gm_l2; /* l */
    uint32_t gm_l3; /* t */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 240u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
            if (!t22) {
                goto gm_lb2;
            }
            uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
            gm_l2 = t23;
            uint32_t t24 = gm_l2;
            uint64_t t25 = (uint64_t)t24;
            void * t26 = gm_l0;
            void * t27 = GM_LD(void *, (((uint8_t *)t26) + 8));
            uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
            uint8_t t29 = (t25 >= t28);
            if (t29) {
                void * t30 = gm_l0;
                uint32_t t31 = gm_l2;
                gm_t88rcucg1b7uk t32;
                GM_ST(uint32_t, ((uint8_t *)&t32 + 0), t31);
                gm_b16_8 t33 = gm_f_format_sbobj14_sso7d0d((void *)NULL, cx, NULL, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
                gm_b0_1 t35 = gm_f_fault_c0tu7v0_sso7d0d((void *)NULL, cx, NULL, t30, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)4ULL));
            if (!t37) {
                goto gm_lb3;
            }
            uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
            gm_l3 = t38;
            void * t39 = gm_l0;
            uint32_t t40 = gm_l3;
            gm_b0_1 t41 = gm_f_check_read_t3fid3k_sso7d0d((void *)NULL, cx, NULL, t39, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            {
                {
                    uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)1ULL));
                    if (!t43) {
                        goto gm_lb6;
                    }
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)2ULL));
                    if (!t45) {
                        goto gm_lb7;
                    }
                    goto gm_lb5;
                }
gm_lb7:;
                {
                    uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)3ULL));
                    if (!t47) {
                        goto gm_lb8;
                    }
                    goto gm_lb5;
                }
gm_lb8:;
                goto gm_lb4;
            }
gm_lb5:;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 234, 5);
    }
gm_lb1:;
    gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 40));
    gm_l4 = t48;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t49 = gm_l5;
            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t51 = (t49 < t50);
            if (!t51) {
                goto gm_lb9;
            }
            {
                void * t52 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t54 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t52) + (uintptr_t)t54 * 80), 80);
                        {
                            {
                                {
                                    {
                                        uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                        uint8_t t56 = (uint8_t)(t55 == ((uint8_t)1ULL));
                                        if (!t56) {
                                            goto gm_lb17;
                                        }
                                        memmove(((uint8_t *)&F.l7), (((uint8_t *)&F.l6) + 16), 48);
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    {
                                        uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                        uint8_t t58 = (uint8_t)(t57 == ((uint8_t)2ULL));
                                        if (!t58) {
                                            goto gm_lb18;
                                        }
                                        memmove(((uint8_t *)&F.l7), (((uint8_t *)&F.l6) + 16), 48);
                                        goto gm_lb16;
                                    }
gm_lb18:;
                                    goto gm_lb15;
                                }
gm_lb16:;
                                void * t59 = gm_l0;
                                gm_b0_1 t60 = gm_f_check_value_5jn6ef5_sso7d0d((void *)NULL, cx, NULL, t59, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l7)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                            {
                                goto gm_lb14;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 240, 9);
                        }
gm_lb14:;
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 239, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t61 = gm_l5;
            uint64_t t62 = (uint64_t)((uint64_t)t61 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t62;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_read_t3fid3k(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_check_read_t3fid3k F;
    void * gm_l0; /* v */
    uint32_t gm_l1; /* t */
    GM_STACK_CHECK(&F, 167u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 96) + 8));
    uint8_t t6 = (t3 >= t5);
    if (t6) {
        void * t7 = gm_l0;
        uint32_t t8 = gm_l1;
        gm_t88rcucg1b7uk t9;
        GM_ST(uint32_t, ((uint8_t *)&t9 + 0), t8);
        gm_b16_8 t10 = gm_f_format_akc2snl((void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b0_1 t12 = gm_f_fault_c0tu7v0((void *)NULL, cx, NULL, t7, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t13 = gm_l0;
        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 96));
        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 96) + 8));
        uint32_t t16 = gm_l1;
        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcpafnhrjbrdqq, 228, 19);
        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
        uint8_t t18 = (uint8_t)!t17;
        if (t18) {
            void * t19 = gm_l0;
            uint32_t t20 = gm_l1;
            gm_t88rcucg1b7uk t21;
            GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t20);
            gm_b16_8 t22 = gm_f_format_g1tf15c((void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_b0_1 t24 = gm_f_fault_c0tu7v0((void *)NULL, cx, NULL, t19, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_read_t3fid3k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_check_read_t3fid3k F;
    void * gm_l0; /* v */
    uint32_t gm_l1; /* t */
    GM_STACK_CHECK(&F, 167u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 96) + 8));
    uint8_t t6 = (t3 >= t5);
    if (t6) {
        void * t7 = gm_l0;
        uint32_t t8 = gm_l1;
        gm_t88rcucg1b7uk t9;
        GM_ST(uint32_t, ((uint8_t *)&t9 + 0), t8);
        gm_b16_8 t10 = gm_f_format_akc2snl_sso7d0d((void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b0_1 t12 = gm_f_fault_c0tu7v0_sso7d0d((void *)NULL, cx, NULL, t7, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t13 = gm_l0;
        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 96));
        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 96) + 8));
        uint32_t t16 = gm_l1;
        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcpafnhrjbrdqq, 228, 19);
        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
        uint8_t t18 = (uint8_t)!t17;
        if (t18) {
            void * t19 = gm_l0;
            uint32_t t20 = gm_l1;
            gm_t88rcucg1b7uk t21;
            GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t20);
            gm_b16_8 t22 = gm_f_format_g1tf15c_sso7d0d((void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_b0_1 t24 = gm_f_fault_c0tu7v0_sso7d0d((void *)NULL, cx, NULL, t19, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_target_flebqpd(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_check_target_flebqpd F;
    void * gm_l0; /* v */
    uint32_t gm_l1; /* l */
    uint64_t gm_l2; /* i */
    uint32_t gm_l3; /* x */
    GM_STACK_CHECK(&F, 163u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 176) + 8));
    gm_l2 = t6;
    {
        for (;;) {
            uint64_t t7 = gm_l2;
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (!t8) {
                goto gm_lb1;
            }
            {
                uint64_t t9 = gm_l2;
                uint64_t x12 = t9;
                uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
                if (o11) gm_trap("integer overflow in `-`", gm_srcpafnhrjbrdqq, 212, 9);
                uint64_t t13 = r10;
                gm_l2 = t13;
                void * t14 = gm_l0;
                void * t15 = GM_LD(void *, (((uint8_t *)t14) + 176));
                uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 176) + 8));
                uint64_t t17 = gm_l2;
                if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_srcpafnhrjbrdqq, 213, 14);
                uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)t15) + (uintptr_t)t17 * 4));
                gm_l3 = t18;
                uint32_t t19 = gm_l3;
                uint8_t t20 = ((t19 == ((uint32_t)4294967295ULL)));
                if (t20) {
                    goto gm_lb1;
                }
                uint32_t t21 = gm_l3;
                uint32_t t22 = gm_l1;
                uint8_t t23 = ((t21 == t22));
                if (t23) {
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t24 = gm_l0;
    uint32_t t25 = gm_l1;
    gm_t88rcucg1b7uk t26;
    GM_ST(uint32_t, ((uint8_t *)&t26 + 0), t25);
    gm_b16_8 t27 = gm_f_format_fkd5jf8((void *)NULL, cx, NULL, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
    gm_b0_1 t29 = gm_f_fault_c0tu7v0((void *)NULL, cx, NULL, t24, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_target_flebqpd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_check_target_flebqpd F;
    void * gm_l0; /* v */
    uint32_t gm_l1; /* l */
    uint64_t gm_l2; /* i */
    uint32_t gm_l3; /* x */
    GM_STACK_CHECK(&F, 163u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 176) + 8));
    gm_l2 = t6;
    {
        for (;;) {
            uint64_t t7 = gm_l2;
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (!t8) {
                goto gm_lb1;
            }
            {
                uint64_t t9 = gm_l2;
                uint64_t x12 = t9;
                uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
                if (o11) gm_trap("integer overflow in `-`", gm_srcpafnhrjbrdqq, 212, 9);
                uint64_t t13 = r10;
                gm_l2 = t13;
                void * t14 = gm_l0;
                void * t15 = GM_LD(void *, (((uint8_t *)t14) + 176));
                uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 176) + 8));
                uint64_t t17 = gm_l2;
                if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_srcpafnhrjbrdqq, 213, 14);
                uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)t15) + (uintptr_t)t17 * 4));
                gm_l3 = t18;
                uint32_t t19 = gm_l3;
                uint8_t t20 = ((t19 == ((uint32_t)4294967295ULL)));
                if (t20) {
                    goto gm_lb1;
                }
                uint32_t t21 = gm_l3;
                uint32_t t22 = gm_l1;
                uint8_t t23 = ((t21 == t22));
                if (t23) {
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t24 = gm_l0;
    uint32_t t25 = gm_l1;
    gm_t88rcucg1b7uk t26;
    GM_ST(uint32_t, ((uint8_t *)&t26 + 0), t25);
    gm_b16_8 t27 = gm_f_format_fkd5jf8_sso7d0d((void *)NULL, cx, NULL, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
    gm_b0_1 t29 = gm_f_fault_c0tu7v0_sso7d0d((void *)NULL, cx, NULL, t24, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_check_value_5jn6ef5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_check_value_5jn6ef5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_d_type_g8gg2r0(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_d_type_g8gg2r0 F;
    void * gm_l0; /* v */
    uint32_t gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tkn42u7na3t81 gm_l2;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 8));
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 24) + 8));
    uint8_t t7 = (t3 < t6);
    if (t7) {
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 8));
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 24));
        uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 24) + 8));
        uint32_t t12 = gm_l1;
        if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srcpafnhrjbrdqq, 254, 77);
        gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t10) + (uintptr_t)t12 * 4));
        gm_tkn42u7na3t81 t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t14), t13);
        ((uint8_t *)&t14)[4] = 1;
        gm_l2 = t14;
    } else {
        gm_tkn42u7na3t81 t15;
        memset(&t15, 0, sizeof t15);
        gm_l2 = t15;
    }
    gm_tkn42u7na3t81 t16 = gm_l2;
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fault_c0tu7v0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fault_c0tu7v0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_run_verifier_g10feug(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_run_verifier_g10feug F;
    void * gm_l0; /* s */
    void * gm_l1; /* f */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l5; /* <tmp> */
    uint32_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 678u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t12 = gm_l0;
        void * t13 = gm_l1;
        gm_trqfvmjtt4sij t14;
        gm_f_list_epvducg((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t15;
        gm_f_list_s83jn2q((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t16;
        gm_f_list_s83jn2q((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t17;
        gm_f_list_s83jn2q((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t18;
        gm_f_list_go2qg0b((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tp47bve3dmstt t19;
        GM_ST(uint32_t, (uint8_t *)&t19 + 220, 0);
        GM_ST(void *, ((uint8_t *)&t19 + 0), t12);
        GM_ST(void *, ((uint8_t *)&t19 + 8), t13);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t19 + 16), t14);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t19 + 56), t15);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t19 + 96), t16);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t19 + 136), t17);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t19 + 176), t18);
        GM_ST(uint32_t, ((uint8_t *)&t19 + 216), ((uint32_t)0ULL));
        F.l2 = t19;
    }
    gm_l4 = ((uint64_t)0ULL);
    void * t20 = gm_l1;
    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t20) + 24) + 8));
    gm_l3 = t21;
    {
        for (;;) {
            uint64_t t22 = gm_l4;
            uint64_t t23 = gm_l3;
            uint8_t t24 = (t22 < t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t25 = (void *)(((uint8_t *)&F.l2) + 56);
                        gm_b0_1 t26 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t25, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t27 = (void *)(((uint8_t *)&F.l2) + 96);
                        gm_b0_1 t28 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t27, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 22, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l4;
            uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t30;
        }
    }
gm_lb1:;
    gm_l6 = ((uint32_t)0ULL);
    void * t31 = gm_l1;
    uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)t31) + 64));
    gm_l5 = t32;
    {
        for (;;) {
            uint32_t t33 = gm_l6;
            uint32_t t34 = gm_l5;
            uint8_t t35 = (t33 < t34);
            if (!t35) {
                goto gm_lb6;
            }
            {
                {
                    {
                        void * t36 = (void *)(((uint8_t *)&F.l2) + 136);
                        gm_b0_1 t37 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t36, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 26, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint32_t t38 = gm_l6;
            uint32_t t39 = (uint32_t)((uint32_t)t38 + (uint32_t)((uint32_t)1ULL));
            gm_l6 = t39;
        }
    }
gm_lb6:;
    void * t40 = (void *)((uint8_t *)&F.l2);
    void * t41 = gm_l1;
    gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t41) + 48));
    gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
    gm_b0_1 t44 = gm_f_check_list_0iaa8b5((void *)NULL, cx, NULL, t40, t43, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
    F.ret = t45;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_run_verifier_g10feug_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_run_verifier_g10feug F;
    void * gm_l0; /* s */
    void * gm_l1; /* f */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l5; /* <tmp> */
    uint32_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 678u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t12 = gm_l0;
        void * t13 = gm_l1;
        gm_trqfvmjtt4sij t14;
        gm_f_list_epvducg_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t15;
        gm_f_list_s83jn2q_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t16;
        gm_f_list_s83jn2q_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t17;
        gm_f_list_s83jn2q_sso7d0d((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t18;
        gm_f_list_go2qg0b_sso7d0d((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tp47bve3dmstt t19;
        GM_ST(uint32_t, (uint8_t *)&t19 + 220, 0);
        GM_ST(void *, ((uint8_t *)&t19 + 0), t12);
        GM_ST(void *, ((uint8_t *)&t19 + 8), t13);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t19 + 16), t14);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t19 + 56), t15);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t19 + 96), t16);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t19 + 136), t17);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t19 + 176), t18);
        GM_ST(uint32_t, ((uint8_t *)&t19 + 216), ((uint32_t)0ULL));
        F.l2 = t19;
    }
    gm_l4 = ((uint64_t)0ULL);
    void * t20 = gm_l1;
    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t20) + 24) + 8));
    gm_l3 = t21;
    {
        for (;;) {
            uint64_t t22 = gm_l4;
            uint64_t t23 = gm_l3;
            uint8_t t24 = (t22 < t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t25 = (void *)(((uint8_t *)&F.l2) + 56);
                        gm_b0_1 t26 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t25, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t27 = (void *)(((uint8_t *)&F.l2) + 96);
                        gm_b0_1 t28 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t27, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 22, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l4;
            uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t30;
        }
    }
gm_lb1:;
    gm_l6 = ((uint32_t)0ULL);
    void * t31 = gm_l1;
    uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)t31) + 64));
    gm_l5 = t32;
    {
        for (;;) {
            uint32_t t33 = gm_l6;
            uint32_t t34 = gm_l5;
            uint8_t t35 = (t33 < t34);
            if (!t35) {
                goto gm_lb6;
            }
            {
                {
                    {
                        void * t36 = (void *)(((uint8_t *)&F.l2) + 136);
                        gm_b0_1 t37 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t36, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpafnhrjbrdqq, 26, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint32_t t38 = gm_l6;
            uint32_t t39 = (uint32_t)((uint32_t)t38 + (uint32_t)((uint32_t)1ULL));
            gm_l6 = t39;
        }
    }
gm_lb6:;
    void * t40 = (void *)((uint8_t *)&F.l2);
    void * t41 = gm_l1;
    gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t41) + 48));
    gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
    gm_b0_1 t44 = gm_f_check_list_0iaa8b5_sso7d0d((void *)NULL, cx, NULL, t40, t43, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
    F.ret = t45;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_same_type_8j3dhk8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tkn42u7na3t81 a3) {
    struct gm_fr_same_type_8j3dhk8 F;
    void * gm_l0; /* v */
    gm_b16_8 gm_l1; /* what */
    gm_tkn42u7na3t81 gm_l3; /* t */
    void * gm_l4; /* s */
    gm_t88rcucg1b7uk gm_l5; /* vt */
    gm_t88rcucg1b7uk gm_l6; /* pt */
    GM_STACK_CHECK(&F, 292u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    gm_tkn42u7na3t81 gm_l7;
    void * t2 = gm_l0;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)t2)) != 0);
    if (t3) {
        void * t4 = GM_LD(void *, ((uint8_t *)t2));
        gm_l4 = t4;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
    if (t5) {
        gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
        gm_l5 = t6;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t7 = gm_l4;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 8));
    void * t10 = (void *)((uint8_t *)&F.l2);
    gm_tkn42u7na3t81 t11 = gm_f_place_type_5jm3hnm((void *)NULL, cx, NULL, t7, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t11;
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l7))[4] != 0);
    if (t12) {
        gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l7));
        gm_l6 = t13;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_t88rcucg1b7uk t14 = gm_l6;
    gm_t88rcucg1b7uk t15 = gm_l5;
    uint8_t t16 = (!gm_eq9m6mvtmgde(((uint8_t *)&t14), ((uint8_t *)&t15)));
    if (t16) {
        void * t17 = gm_l0;
        gm_b16_8 t18 = gm_l1;
        void * t19 = gm_l4;
        gm_t88rcucg1b7uk t20 = gm_l5;
        gm_b16_8 t21 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t22 = gm_l4;
        gm_t88rcucg1b7uk t23 = gm_l6;
        gm_b16_8 t24 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t22, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tfeab279c16rr t25;
        GM_ST(gm_b16_8, ((uint8_t *)&t25 + 0), t18);
        GM_ST(gm_b16_8, ((uint8_t *)&t25 + 16), t21);
        GM_ST(gm_b16_8, ((uint8_t *)&t25 + 32), t24);
        gm_b16_8 t26 = gm_f_format_q3eb2dn((void *)NULL, cx, NULL, &t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
        gm_b0_1 t28 = gm_f_fault_c0tu7v0((void *)NULL, cx, NULL, t17, t27);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_same_type_8j3dhk8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tkn42u7na3t81 a3) {
    struct gm_fr_same_type_8j3dhk8 F;
    void * gm_l0; /* v */
    gm_b16_8 gm_l1; /* what */
    gm_tkn42u7na3t81 gm_l3; /* t */
    void * gm_l4; /* s */
    gm_t88rcucg1b7uk gm_l5; /* vt */
    gm_t88rcucg1b7uk gm_l6; /* pt */
    GM_STACK_CHECK(&F, 292u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    gm_tkn42u7na3t81 gm_l7;
    void * t2 = gm_l0;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)t2)) != 0);
    if (t3) {
        void * t4 = GM_LD(void *, ((uint8_t *)t2));
        gm_l4 = t4;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
    if (t5) {
        gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
        gm_l5 = t6;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t7 = gm_l4;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 8));
    void * t10 = (void *)((uint8_t *)&F.l2);
    gm_tkn42u7na3t81 t11 = gm_f_place_type_5jm3hnm_sso7d0d((void *)NULL, cx, NULL, t7, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t11;
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l7))[4] != 0);
    if (t12) {
        gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l7));
        gm_l6 = t13;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_t88rcucg1b7uk t14 = gm_l6;
    gm_t88rcucg1b7uk t15 = gm_l5;
    uint8_t t16 = (!gm_eq9m6mvtmgde(((uint8_t *)&t14), ((uint8_t *)&t15)));
    if (t16) {
        void * t17 = gm_l0;
        gm_b16_8 t18 = gm_l1;
        void * t19 = gm_l4;
        gm_t88rcucg1b7uk t20 = gm_l5;
        gm_b16_8 t21 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t22 = gm_l4;
        gm_t88rcucg1b7uk t23 = gm_l6;
        gm_b16_8 t24 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t22, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tfeab279c16rr t25;
        GM_ST(gm_b16_8, ((uint8_t *)&t25 + 0), t18);
        GM_ST(gm_b16_8, ((uint8_t *)&t25 + 16), t21);
        GM_ST(gm_b16_8, ((uint8_t *)&t25 + 32), t24);
        gm_b16_8 t26 = gm_f_format_q3eb2dn_sso7d0d((void *)NULL, cx, NULL, &t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
        gm_b0_1 t28 = gm_f_fault_c0tu7v0_sso7d0d((void *)NULL, cx, NULL, t17, t27);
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
extern __attribute__((aligned(4))) uint8_t gm_f_typed_5uool0u(void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_typed_5uool0u_c(void * a0, gm_t7b7esi3n9r90 a1) { return gm_f_typed_5uool0u(a0, &a1); }
extern __attribute__((aligned(4))) gm_b16_8 gm_f_verify_i7mfe5h(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_verify_i7mfe5h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
