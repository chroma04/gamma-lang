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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km7q0ie45th_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kosnoascdlb_t;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_b16_8 f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tdu0qimd4ae4c;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tep2drsl9408b;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ts78ca2amthgu;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
typedef struct { gm_tep2drsl9408b f0; uint8_t f1; uint8_t pe[7]; } gm_tdlpv0q69lov1;
_Static_assert(sizeof(gm_tdu0qimd4ae4c) == 32 && _Alignof(gm_tdu0qimd4ae4c) == 8 && offsetof(gm_tdu0qimd4ae4c, f0) == 0 && offsetof(gm_tdu0qimd4ae4c, f1) == 16 && offsetof(gm_tdu0qimd4ae4c, f2) == 20, "layout of `PatBind`");
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tep2drsl9408b) == 24 && _Alignof(gm_tep2drsl9408b) == 8 && offsetof(gm_tep2drsl9408b, f0) == 0 && offsetof(gm_tep2drsl9408b, f1) == 16, "layout of `(addr: string, t: Ty)`");
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_tkaapcii86udk f0; uint64_t f1; } gm_to6glrduves6o;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ts78ca2amthgu) == 40 && _Alignof(gm_ts78ca2amthgu) == 8 && offsetof(gm_ts78ca2amthgu, f0) == 0 && offsetof(gm_ts78ca2amthgu, f1) == 8 && offsetof(gm_ts78ca2amthgu, f2) == 24, "layout of `(ty: Ty, name: string, span: Span)`");
typedef struct { gm_t6j6smj7qoctu f0; uint8_t f1; uint8_t pe[7]; } gm_ttu09lij36f8c;
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; void * v1; gm_tlcl4u558l6p5 v2; void * v3; void * v4; void * v5; gm_tagc77imt2chm v6; gm_b16_8 v7; } f1; } gm_t672h5ilhuiqu;
typedef struct { uint8_t f0; uint8_t p1[15]; union { unsigned __int128 v0; double v1; uint8_t v2; void * v3; gm_tkaapcii86udk v4; gm_to6glrduves6o v5; void * v6; void * v7; void * v8; gm_ttggq7ng4kp3p v9; uint32_t v10; gm_ttggq7ng4kp3p v11; gm_ttggq7ng4kp3p v12; } f1; } gm_t6evimt84lndq;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdlpv0q69lov1) == 32 && _Alignof(gm_tdlpv0q69lov1) == 8 && offsetof(gm_tdlpv0q69lov1, f0) == 0 && offsetof(gm_tdlpv0q69lov1, f1) == 24, "layout of `?(variants: []VariantDef, tag: Ty)`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_to6glrduves6o) == 32 && _Alignof(gm_to6glrduves6o) == 8 && offsetof(gm_to6glrduves6o, f0) == 0 && offsetof(gm_to6glrduves6o, f1) == 24, "layout of `(start: Place, len: u64)`");
typedef struct { gm_t428ue2u3hf5g f0; uint8_t f1; uint8_t pe[7]; } gm_trgmlgt2gmmjs;
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_ttu09lij36f8c) == 40 && _Alignof(gm_ttu09lij36f8c) == 8 && offsetof(gm_ttu09lij36f8c, f0) == 0 && offsetof(gm_ttu09lij36f8c, f1) == 32, "layout of `?Split`");
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_t672h5ilhuiqu) == 40 && _Alignof(gm_t672h5ilhuiqu) == 8 && offsetof(gm_t672h5ilhuiqu, f0) == 0 && offsetof(gm_t672h5ilhuiqu, f1) == 8, "layout of `PatternKind`");
_Static_assert(sizeof(gm_t6evimt84lndq) == 48 && _Alignof(gm_t6evimt84lndq) == 16 && offsetof(gm_t6evimt84lndq, f0) == 0 && offsetof(gm_t6evimt84lndq, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t672h5ilhuiqu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tchftectkig9o;
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; uint8_t f2; uint8_t pe[7]; } gm_tj632li0vm9id;
typedef struct { gm_t6evimt84lndq f0; uint8_t f1; uint8_t pe[15]; } gm_tjoi8o798ne9k;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbil905j7kv47 f2; } gm_tn8h8p6g79tcs;
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_trgmlgt2gmmjs) == 40 && _Alignof(gm_trgmlgt2gmmjs) == 8 && offsetof(gm_trgmlgt2gmmjs, f0) == 0 && offsetof(gm_trgmlgt2gmmjs, f1) == 32, "layout of `?ConstKey`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { gm_tbil905j7kv47 f0; uint8_t f1; uint8_t pe[7]; } gm_tttf9il9dihkp;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
typedef struct { gm_t1s75i08qtptd f0; gm_tchftectkig9o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tadebv0hfcfqk;
_Static_assert(sizeof(gm_tchftectkig9o) == 64 && _Alignof(gm_tchftectkig9o) == 8 && offsetof(gm_tchftectkig9o, f0) == 0 && offsetof(gm_tchftectkig9o, f1) == 8 && offsetof(gm_tchftectkig9o, f2) == 48, "layout of `Pattern`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; gm_t5sshbe29di0m v1; uint8_t v2; } f1; } gm_thpk8dcp27dtj;
_Static_assert(sizeof(gm_tj632li0vm9id) == 104 && _Alignof(gm_tj632li0vm9id) == 8 && offsetof(gm_tj632li0vm9id, f0) == 0 && offsetof(gm_tj632li0vm9id, f1) == 48 && offsetof(gm_tj632li0vm9id, f2) == 96, "layout of `(lo: Int, hi: Int, inclusive: bool)`");
_Static_assert(sizeof(gm_tjoi8o798ne9k) == 64 && _Alignof(gm_tjoi8o798ne9k) == 16 && offsetof(gm_tjoi8o798ne9k, f0) == 0 && offsetof(gm_tjoi8o798ne9k, f1) == 48, "layout of `?Value`");
_Static_assert(sizeof(gm_tn8h8p6g79tcs) == 72 && _Alignof(gm_tn8h8p6g79tcs) == 8 && offsetof(gm_tn8h8p6g79tcs, f0) == 0 && offsetof(gm_tn8h8p6g79tcs, f1) == 16 && offsetof(gm_tn8h8p6g79tcs, f2) == 24, "layout of `VariantDef`");
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
typedef struct { uint64_t f0; gm_tn8h8p6g79tcs f1; } gm_tr07c0cocqm1g;
_Static_assert(sizeof(gm_tttf9il9dihkp) == 56 && _Alignof(gm_tttf9il9dihkp) == 8 && offsetof(gm_tttf9il9dihkp, f0) == 0 && offsetof(gm_tttf9il9dihkp, f1) == 48, "layout of `?Int`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; void * v1; gm_tj632li0vm9id v2; void * v3; void * v4; void * v5; gm_ttggq7ng4kp3p v6; gm_b16_8 v7; gm_b16_8 v8; } f1; } gm_tvuahu231phf3;
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; uint32_t v1; uint32_t v2; uint32_t v3; gm_tiilmfd16v3fc v4; gm_tnpifv20irnph v5; uint32_t v6; gm_tcc1rq4n1avb2 v7; gm_t88rcucg1b7uk v8; gm_thpk8dcp27dtj v9; uint64_t v10; gm_t88rcucg1b7uk v11; } f1; } gm_t6c63nqn0p47o;
_Static_assert(sizeof(gm_tadebv0hfcfqk) == 120 && _Alignof(gm_tadebv0hfcfqk) == 8 && offsetof(gm_tadebv0hfcfqk, f0) == 0 && offsetof(gm_tadebv0hfcfqk, f1) == 40 && offsetof(gm_tadebv0hfcfqk, f2) == 104, "layout of `PatArg`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_thpk8dcp27dtj v1; uint32_t v2; gm_ts78ca2amthgu v3; gm_t88rcucg1b7uk v4; } f1; } gm_tcjjkn504rre8;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tvuahu231phf3 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_teod1ak6paval;
_Static_assert(sizeof(gm_thpk8dcp27dtj) == 104 && _Alignof(gm_thpk8dcp27dtj) == 8 && offsetof(gm_thpk8dcp27dtj, f0) == 0 && offsetof(gm_thpk8dcp27dtj, f1) == 8, "layout of `Untyped`");
_Static_assert(sizeof(gm_tr07c0cocqm1g) == 80 && _Alignof(gm_tr07c0cocqm1g) == 8 && offsetof(gm_tr07c0cocqm1g, f0) == 0 && offsetof(gm_tr07c0cocqm1g, f1) == 8, "layout of `(usize, VariantDef)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_thpk8dcp27dtj v0; } f1; } gm_tvgb0crq0raou;
_Static_assert(sizeof(gm_tvuahu231phf3) == 112 && _Alignof(gm_tvuahu231phf3) == 8 && offsetof(gm_tvuahu231phf3, f0) == 0 && offsetof(gm_tvuahu231phf3, f1) == 8, "layout of `PatKind`");
_Static_assert(sizeof(gm_t6c63nqn0p47o) == 112 && _Alignof(gm_t6c63nqn0p47o) == 8 && offsetof(gm_t6c63nqn0p47o, f0) == 0 && offsetof(gm_t6c63nqn0p47o, f1) == 8, "layout of `DeclValue`");
_Static_assert(sizeof(gm_tcjjkn504rre8) == 112 && _Alignof(gm_tcjjkn504rre8) == 8 && offsetof(gm_tcjjkn504rre8, f0) == 0 && offsetof(gm_tcjjkn504rre8, f1) == 8, "layout of `LocalBinding`");
_Static_assert(sizeof(gm_teod1ak6paval) == 136 && _Alignof(gm_teod1ak6paval) == 8 && offsetof(gm_teod1ak6paval, f0) == 0 && offsetof(gm_teod1ak6paval, f1) == 8 && offsetof(gm_teod1ak6paval, f2) == 120, "layout of `Pat`");
typedef struct { gm_tvgb0crq0raou f0; uint8_t f1; uint8_t pe[7]; } gm_tg26h3dilu03m;
typedef struct { gm_tcjjkn504rre8 f0; uint8_t f1; uint8_t pe[7]; } gm_tj1k2redtkk85;
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_tvgb0crq0raou) == 112 && _Alignof(gm_tvgb0crq0raou) == 8 && offsetof(gm_tvgb0crq0raou, f0) == 0 && offsetof(gm_tvgb0crq0raou, f1) == 8, "layout of `UntypedResult`");
_Static_assert(sizeof(gm_tg26h3dilu03m) == 120 && _Alignof(gm_tg26h3dilu03m) == 8 && offsetof(gm_tg26h3dilu03m, f0) == 0 && offsetof(gm_tg26h3dilu03m, f1) == 112, "layout of `?UntypedResult`");
_Static_assert(sizeof(gm_tj1k2redtkk85) == 120 && _Alignof(gm_tj1k2redtkk85) == 8 && offsetof(gm_tj1k2redtkk85, f0) == 0 && offsetof(gm_tj1k2redtkk85, f1) == 112, "layout of `?LocalBinding`");
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_bind_pattern_3potkvo {
    gm_frame h;
    void * ret;
};
struct gm_fr_bind_unchecked_5nngm43 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_bits_lr3of4i {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint64_t ret;
};
struct gm_fr_bound_n051ued {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_c_union_match_2tgsktr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_cmp_i1knrgu {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    int32_t ret;
};
struct gm_fr_compare_uncu8t8 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    int32_t ret;
};
struct gm_fr_const_pattern_value_kf1he7o {
    gm_frame h;
    gm_tbil905j7kv47 l5; /* i */
    gm_t6evimt84lndq l6; /* c */
    gm_tbil905j7kv47 l10; /* n */
    void * ret;
};
struct gm_fr_copy_pmkg67r {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbci5ospk5nnn l1; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_declare_binds_rk1ncsj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ilis91k {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r9g5q6n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_uda0n0p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_error_89glhjr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_error_9huj44a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_error_count_omtt6qd {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_error_ki8i3k6 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_format_18lv8vg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5k1v0hr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_67q8e18 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6nnjhja {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_7gj4ti9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_81ifu7p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9bu8r25 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9dhbtp7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_b3e91bl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_chnm9ud {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_cqh7lia {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_dd92ata {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_eb4sgm9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_i4872o7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ktbu9b9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l002mid {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l7hthr8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lcm4k53 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_m9kjvp2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_npjtqgc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_qc7md97 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_qm09p7m {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_th78uhq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tn4egi5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_v40sfri {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vcvtacd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_integer_pattern_ty_ovv2ftb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_c_union_p1r4eve {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_i33ccm0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ttksl9g {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_literal_pattern_qio1dmp {
    gm_frame h;
    gm_tbil905j7kv47 l8; /* v */
    void * ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_mk_pat_hr2l6c4 {
    gm_frame h;
    gm_tvuahu231phf3 l1; /* kind */
    void * ret;
};
struct gm_fr_names_constant_m4v5hk8 {
    gm_frame h;
    gm_tcjjkn504rre8 l2; /* b */
    uint8_t ret;
};
struct gm_fr_neg_agd5c5k {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_neg_qphmfdv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_path_pattern_l6sl3lm {
    gm_frame h;
    gm_t4gut2c9fj1kt l14; /* d */
    void * ret;
};
struct gm_fr_pattern_5gn6kid {
    gm_frame h;
    void * ret;
};
struct gm_fr_pattern_here_fg1q9vt {
    gm_frame h;
    gm_tbil905j7kv47 l14; /* l */
    gm_tbil905j7kv47 l15; /* h */
    void * ret;
};
struct gm_fr_pattern_int_pp4f5ak {
    gm_frame h;
    gm_tbil905j7kv47 l3; /* v */
    gm_tg26h3dilu03m l7; /* r */
    gm_tvgb0crq0raou l8; /* x */
    gm_thpk8dcp27dtj l9; /* u */
    gm_tbil905j7kv47 l10; /* i */
    gm_tbil905j7kv47 l13; /* i */
    gm_tttf9il9dihkp ret;
};
struct gm_fr_payload_pattern_28pvmeh {
    gm_frame h;
    gm_t4gut2c9fj1kt l8; /* d */
    void * ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_31airv7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_l74t9rq {
    gm_frame h;
    gm_tadebv0hfcfqk l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_qg9npma {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_br5lm9l {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_mktnnke {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_t5pgl2t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_shape_pattern_622oq5u {
    gm_frame h;
    gm_t4gut2c9fj1kt l8; /* d */
    gm_t4gut2c9fj1kt l11; /* d */
    void * ret;
};
struct gm_fr_show_8uijkbs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_fsnl6fa {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_int_ub6npub {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* v */
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_slice_5dt9121 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_string_ty_j74ff0o {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_struct_pattern_4ln2pok {
    gm_frame h;
    gm_trqfvmjtt4sij l12; /* names */
    gm_trqfvmjtt4sij l13; /* ftys */
    gm_t0mglksrkfa5e l16; /* f */
    gm_trqfvmjtt4sij l17; /* args */
    gm_tadebv0hfcfqk l20; /* a */
    gm_t1s75i08qtptd l21; /* shorthand */
    gm_tadebv0hfcfqk l26; /* a */
    void * ret;
};
struct gm_fr_sub_patterns_jr84m36 {
    gm_frame h;
    gm_trqfvmjtt4sij l8; /* out */
    gm_b16_8 ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_u8_ty_afkvj25 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_variant_pattern_8aa0fg2 {
    gm_frame h;
    gm_t4gut2c9fj1kt l9; /* d */
    gm_tn8h8p6g79tcs l15; /* v */
    void * ret;
};
struct gm_fr_write_decimal_ke367ab {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_b0_1 ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq5307j5k9ms(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_equ1rt9sffme(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_bind_pattern_3potkvo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_bind_pattern_3potkvo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_unchecked_5nngm43(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_unchecked_5nngm43_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, void * a3);
__attribute__((aligned(4))) uint64_t gm_f_bit_len_d9k8v6t(const void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_bound_n051ued(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_c_union_match_2tgsktr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_c_union_match_2tgsktr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_const_pattern_value_kf1he7o(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_const_pattern_value_kf1he7o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_3l5mhoj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_3l5mhoj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_binds_rk1ncsj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_binds_rk1ncsj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ilis91k(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r9g5q6n(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_uda0n0p(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_error_count_omtt6qd(void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_evaluate_ukvgal2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_evaluate_ukvgal2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_18lv8vg(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_18lv8vg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2bh0ost(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2bh0ost_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_67q8e18(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_67q8e18_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6nnjhja(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6nnjhja_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7gj4ti9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7gj4ti9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_81ifu7p(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_81ifu7p_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9bu8r25(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9bu8r25_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9dhbtp7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9dhbtp7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_b3e91bl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_b3e91bl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_chnm9ud(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_chnm9ud_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cqh7lia(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cqh7lia_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dd92ata(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dd92ata_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eb4sgm9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eb4sgm9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i4872o7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i4872o7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktbu9b9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktbu9b9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l002mid(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l002mid_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l7hthr8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l7hthr8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lcm4k53(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lcm4k53_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m9kjvp2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m9kjvp2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_npjtqgc(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_npjtqgc_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qc7md97(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qc7md97_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qm09p7m(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qm09p7m_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_th78uhq(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_th78uhq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tn4egi5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tn4egi5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v40sfri(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v40sfri_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vcvtacd(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vcvtacd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
__attribute__((aligned(4))) void gm_f_hidden_field_u7uao2s(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_o9r57ha(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) uint8_t gm_f_int_fits_imbqv0c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_int_fits_imbqv0c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_integer_pattern_ty_ovv2ftb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_integer_pattern_ty_ovv2ftb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_c_union_p1r4eve(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_key_int_pqscuvn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_key_int_pqscuvn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_i33ccm0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_i33ccm0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ttksl9g(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ttksl9g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_literal_pattern_qio1dmp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_literal_pattern_qio1dmp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_lookup_local_6f38t7p(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_module_name_cukfp7t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_module_name_cukfp7t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_4n5ua3o(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_module_of_n0d5f6n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_module_of_n0d5f6n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_names_constant_m4v5hk8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_names_constant_m4v5hk8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_qphmfdv(void * a0);
__attribute__((aligned(4))) void * gm_f_new_1b2khgi(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_1b2khgi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_norm_2c73j8u(void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_char_u3pd81h(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_char_u3pd81h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_path_pattern_l6sl3lm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_t9qkh0rsooc8d a4, void * a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) void * gm_f_path_pattern_l6sl3lm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_t9qkh0rsooc8d a4, void * a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) void * gm_f_pattern_5gn6kid(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4);
__attribute__((aligned(4))) void * gm_f_pattern_5gn6kid_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4);
__attribute__((aligned(4))) void * gm_f_pattern_here_fg1q9vt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4);
__attribute__((aligned(4))) void * gm_f_pattern_here_fg1q9vt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4);
__attribute__((aligned(4))) void gm_f_pattern_int_pp4f5ak(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_pattern_int_pp4f5ak_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_payload_pattern_28pvmeh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tkn42u7na3t81 a1, const void * a2, const void * a3, gm_t9qkh0rsooc8d a4, void * a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) void * gm_f_payload_pattern_28pvmeh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tkn42u7na3t81 a1, const void * a2, const void * a3, gm_t9qkh0rsooc8d a4, void * a5, gm_tl874t2atnlh3 a6);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_31airv7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttggq7ng4kp3p a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_31airv7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttggq7ng4kp3p a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l74t9rq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l74t9rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_qg9npma(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_qg9npma_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_br5lm9l(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_br5lm9l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mktnnke(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mktnnke_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t5pgl2t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t5pgl2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_require_integer_66qj2qi(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_require_integer_66qj2qi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_ty_uk6c1lp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_ty_uk6c1lp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_shape_pattern_622oq5u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4);
__attribute__((aligned(4))) void * gm_f_shape_pattern_622oq5u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_struct_fields_chqu3it(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_struct_pattern_4ln2pok(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t9qkh0rsooc8d a5, void * a6, gm_tl874t2atnlh3 a7);
__attribute__((aligned(4))) void * gm_f_struct_pattern_4ln2pok_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t9qkh0rsooc8d a5, void * a6, gm_tl874t2atnlh3 a7);
__attribute__((aligned(4))) gm_b16_8 gm_f_sub_patterns_jr84m36(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_t9qkh0rsooc8d a4, void * a5, gm_tl874t2atnlh3 a6, uint8_t a7);
__attribute__((aligned(4))) gm_b16_8 gm_f_sub_patterns_jr84m36_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_t9qkh0rsooc8d a4, void * a5, gm_tl874t2atnlh3 a6, uint8_t a7);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_try_untyped_8j8up35(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_try_untyped_8j8up35_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_of_name_oqtujpn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_of_name_oqtujpn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_union_variants_a7khaqp(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_value_key_vki574i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_value_key_vki574i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_var_kind_1sl5sig(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_var_kind_1sl5sig_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_variant_pattern_8aa0fg2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t9qkh0rsooc8d a5, void * a6, gm_tl874t2atnlh3 a7);
__attribute__((aligned(4))) void * gm_f_variant_pattern_8aa0fg2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t9qkh0rsooc8d a5, void * a6, gm_tl874t2atnlh3 a7);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern const gm_km7q0ie45th_t gm_km7q0ie45th[1] __attribute__((aligned(8)));
extern const gm_kosnoascdlb_t gm_kosnoascdlb[1] __attribute__((aligned(8)));
extern const uint8_t gm_s026u6q948evn[5];
extern const uint8_t gm_s07uh61s060o9[25];
extern const uint8_t gm_s0f4hcujnvqta[95];
extern const uint8_t gm_s297r0ooe1bmq[29];
extern const uint8_t gm_s2aov9df7ef50[53];
extern const uint8_t gm_s2b0c82djj6s1[48];
extern const uint8_t gm_s2hgdf6b9d53s[5];
extern const uint8_t gm_s2upl3ge3hsl1[141];
extern const uint8_t gm_s3fj8brek97co[86];
extern const uint8_t gm_s3s5u5e6aukj7[48];
extern const uint8_t gm_s3sv7ungvk2dm[10];
extern const uint8_t gm_s4b7rupj9231c[111];
extern const uint8_t gm_s4mghosb8ogmj[56];
extern const uint8_t gm_s58677q369vuo[50];
extern const uint8_t gm_s67lg9pjq86ie[55];
extern const uint8_t gm_s6cmbp3c9g09j[61];
extern const uint8_t gm_s6kke10o4lf1a[153];
extern const uint8_t gm_s7ennks0q0vis[51];
extern const uint8_t gm_s8288s7ch1tvu[75];
extern const uint8_t gm_s89j7s4avcmfs[28];
extern const uint8_t gm_s9d2uvo0cndd7[4];
extern const uint8_t gm_s9omga3p3drmu[51];
extern const uint8_t gm_s9rhhj2j5hs2v[36];
extern const uint8_t gm_sa9ukgikn2pki[26];
extern const uint8_t gm_saeed1dnph0jk[52];
extern const uint8_t gm_savtbnmf9bjnr[17];
extern const uint8_t gm_sb03flnhs22vb[3];
extern const uint8_t gm_sbapuchngtvak[28];
extern const uint8_t gm_sbb9s6r01b7r1[10];
extern const uint8_t gm_sd7ar5jm4rru0[48];
extern const uint8_t gm_sd7guj32ltqh8[47];
extern const uint8_t gm_sem5pak34704h[35];
extern const uint8_t gm_setnqjs5cth99[45];
extern const uint8_t gm_sf9a2kg3eo1gs[2];
extern const uint8_t gm_sfqk3rro4g7t0[2];
extern const uint8_t gm_sgcuckp03jlhp[23];
extern const uint8_t gm_sglgjrjci6t1d[25];
extern const uint8_t gm_sha819aic5lkk[22];
extern const uint8_t gm_shq89iblo3j6k[51];
extern const uint8_t gm_siq422vplpm2h[54];
extern const uint8_t gm_sks5ueb3h9e10[24];
extern const uint8_t gm_smbkn5defd9ht[48];
extern const uint8_t gm_snti96ut68ga4[120];
extern const uint8_t gm_sp7me12frc01v[22];
extern const uint8_t gm_spi29usah9aa9[106];
extern const uint8_t gm_spr58rf5jem6i[58];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcoov8ipalkii5[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcsk3h2du2ldnc[];
extern const uint8_t gm_srqehfttj6ngk[4];
extern const uint8_t gm_srv8c2gciqkuj[48];
extern const uint8_t gm_ssdho4pv9rajn[55];
extern const gm_tmpl gm_tpl0gp8c85b2lf5;
extern const gm_tmpl gm_tpl13591hp4g6qh;
extern const gm_tmpl gm_tpl17l9mok2be4a;
extern const gm_tmpl gm_tpl1ige45obm306;
extern const gm_tmpl gm_tpl3dk57j0u1551;
extern const gm_tmpl gm_tpl43ga74tkr85q;
extern const gm_tmpl gm_tpl6104ee3qfshr;
extern const gm_tmpl gm_tpl6186pbdul6ge;
extern const gm_tmpl gm_tpl6u21hsinpli4;
extern const gm_tmpl gm_tpl7cjap0b34jjm;
extern const gm_tmpl gm_tpl9l4fqsojrjsa;
extern const gm_tmpl gm_tplbaonrrpbr1uh;
extern const gm_tmpl gm_tplbj3gvifc61li;
extern const gm_tmpl gm_tpldqr3c69jgnqi;
extern const gm_tmpl gm_tplf0dvnr2mq4ft;
extern const gm_tmpl gm_tplg575kk57c4i8;
extern const gm_tmpl gm_tplhdrbi5vdvbe6;
extern const gm_tmpl gm_tplhpkbpbdl6lee;
extern const gm_tmpl gm_tpllddo4nlukosd;
extern const gm_tmpl gm_tpllsaus03ne167;
extern const gm_tmpl gm_tpln4t9g9do4qg7;
extern const gm_tmpl gm_tplq5eond7ctc71;
extern const gm_tmpl gm_tplqhs9rq8p7che;
extern const gm_tmpl gm_tplsj9mr6c7bq9f;
extern const gm_tmpl gm_tplu0n2ra1s30o8;
extern const gm_tmpl gm_tplvle6f1rmlmjh;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq5307j5k9ms(const uint8_t *a, const uint8_t *b) {
    if (a[1] != b[1]) return false;
    return !a[1] || gm_equ1rt9sffme(a, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_equ1rt9sffme(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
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
inline __attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bits_lr3of4i F;
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_bit_len_d9k8v6t(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    uint64_t t3 = (uint64_t)t2;
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_c_union_match_2tgsktr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_c_union_match_2tgsktr F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
    gm_b16_8 t6 = gm_f_format_9bu8r25((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_c_union_match_2tgsktr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_c_union_match_2tgsktr F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
    gm_b16_8 t6 = gm_f_format_9bu8r25_sso7d0d((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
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
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cmp_i1knrgu F;
    GM_STACK_CHECK_SHALLOW(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t t2 = gm_f_compare_uncu8t8(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_compare_uncu8t8 F;
    int32_t gm_l2; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t gm_l3;
    int32_t gm_l4;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (!(t2 == t3));
    if (t4) {
        uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)a0));
        if (t5) {
            gm_l3 = ((int32_t)-1LL);
        } else {
            gm_l3 = ((int32_t)1LL);
        }
        int32_t t6 = gm_l3;
        F.ret = t6;
        goto gm_fret;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
    int32_t t11 = gm_f_mag_cmp_4n5ua3o(t8, t10);
    gm_l2 = t11;
    uint8_t t12 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t12) {
        int32_t t13 = gm_l2;
        if (t13 == ((int32_t)-2147483648LL)) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 174, 22);
        int32_t t14 = (int32_t)((uint32_t)0 - (uint32_t)t13);
        gm_l4 = t14;
    } else {
        int32_t t15 = gm_l2;
        gm_l4 = t15;
    }
    int32_t t16 = gm_l4;
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_copy_pmkg67r F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbci5ospk5nnn t2;
        gm_f_new_20tfatq((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_set_ikc6iap((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_tbci5ospk5nnn t5 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l1));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t5);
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
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_copy_pmkg67r F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbci5ospk5nnn t2;
        gm_f_new_20tfatq_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_set_ikc6iap_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_tbci5ospk5nnn t5 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l1));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_emit_dph5v1e F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_b0_1 t5 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t4, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_emit_dph5v1e F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_b0_1 t5 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t4, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ilis91k(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ilis91k F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r9g5q6n(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_r9g5q6n F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 120)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_uda0n0p(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_uda0n0p F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_error_89glhjr F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_tl874t2atnlh3 t5 = gm_l1;
    gm_b16_8 t6 = gm_l2;
    gm_b0_1 t7 = gm_f_report_eardf07((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_error_89glhjr F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_tl874t2atnlh3 t5 = gm_l1;
    gm_b16_8 t6 = gm_l2;
    gm_b0_1 t7 = gm_f_report_eardf07_sso7d0d((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_error_9huj44a F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* msg */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_b0_1 t6 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_error_9huj44a F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* msg */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_b0_1 t6 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_error_count_omtt6qd(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_error_count_omtt6qd F;
    void * gm_l0; /* ds */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 48));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_error_ki8i3k6 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)27ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_error_ki8i3k6 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)27ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_18lv8vg(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_18lv8vg F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_snti96ut68ga4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(119));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpln4t9g9do4qg7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_18lv8vg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_18lv8vg F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_snti96ut68ga4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(119));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpln4t9g9do4qg7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_5k1v0hr F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_savtbnmf9bjnr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvle6f1rmlmjh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_5k1v0hr F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_savtbnmf9bjnr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvle6f1rmlmjh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_67q8e18(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_67q8e18 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4mghosb8ogmj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(55));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplu0n2ra1s30o8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_67q8e18_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_67q8e18 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4mghosb8ogmj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(55));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplu0n2ra1s30o8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6nnjhja(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6nnjhja F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0f4hcujnvqta));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(94));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplhdrbi5vdvbe6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6nnjhja_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6nnjhja F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0f4hcujnvqta));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(94));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplhdrbi5vdvbe6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7gj4ti9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7gj4ti9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s58677q369vuo));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl43ga74tkr85q), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7gj4ti9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7gj4ti9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s58677q369vuo));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl43ga74tkr85q), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_81ifu7p(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_81ifu7p F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sd7ar5jm4rru0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(47));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplf0dvnr2mq4ft), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_81ifu7p_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_81ifu7p F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sd7ar5jm4rru0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(47));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplf0dvnr2mq4ft), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9bu8r25(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9bu8r25 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4b7rupj9231c));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(110));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3dk57j0u1551), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9bu8r25_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9bu8r25 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4b7rupj9231c));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(110));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3dk57j0u1551), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9dhbtp7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9dhbtp7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7ennks0q0vis));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqhs9rq8p7che), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9dhbtp7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9dhbtp7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7ennks0q0vis));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqhs9rq8p7che), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_b3e91bl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_b3e91bl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9rhhj2j5hs2v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(35));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhpkbpbdl6lee), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_b3e91bl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_b3e91bl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9rhhj2j5hs2v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(35));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhpkbpbdl6lee), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_chnm9ud(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_chnm9ud F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srv8c2gciqkuj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(47));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbj3gvifc61li), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_chnm9ud_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_chnm9ud F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srv8c2gciqkuj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(47));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbj3gvifc61li), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cqh7lia(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_cqh7lia F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3s5u5e6aukj7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(47));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl13591hp4g6qh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cqh7lia_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_cqh7lia F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3s5u5e6aukj7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(47));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl13591hp4g6qh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dd92ata(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dd92ata F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sa9ukgikn2pki));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbaonrrpbr1uh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dd92ata_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dd92ata F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sa9ukgikn2pki));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbaonrrpbr1uh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eb4sgm9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_eb4sgm9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9omga3p3drmu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0gp8c85b2lf5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eb4sgm9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_eb4sgm9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9omga3p3drmu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0gp8c85b2lf5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i4872o7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_i4872o7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_saeed1dnph0jk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllsaus03ne167), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i4872o7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_i4872o7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_saeed1dnph0jk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllsaus03ne167), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktbu9b9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ktbu9b9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbapuchngtvak));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq5eond7ctc71), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktbu9b9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ktbu9b9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbapuchngtvak));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq5eond7ctc71), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l002mid(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l002mid F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sglgjrjci6t1d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplg575kk57c4i8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l002mid_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l002mid F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sglgjrjci6t1d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplg575kk57c4i8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l7hthr8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_l7hthr8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3fj8brek97co));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(85));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6u21hsinpli4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l7hthr8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_l7hthr8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3fj8brek97co));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(85));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6u21hsinpli4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lcm4k53(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_lcm4k53 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_siq422vplpm2h));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6104ee3qfshr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lcm4k53_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_lcm4k53 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_siq422vplpm2h));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6104ee3qfshr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m9kjvp2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_m9kjvp2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smbkn5defd9ht));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(47));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7cjap0b34jjm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m9kjvp2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_m9kjvp2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smbkn5defd9ht));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(47));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7cjap0b34jjm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_npjtqgc(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_npjtqgc F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2aov9df7ef50));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9l4fqsojrjsa), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_npjtqgc_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_npjtqgc F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2aov9df7ef50));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9l4fqsojrjsa), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qc7md97(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qc7md97 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spi29usah9aa9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(105));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllddo4nlukosd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qc7md97_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qc7md97 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spi29usah9aa9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(105));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllddo4nlukosd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qm09p7m(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_qm09p7m F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sks5ueb3h9e10));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1ige45obm306), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qm09p7m_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_qm09p7m F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sks5ueb3h9e10));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1ige45obm306), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_th78uhq(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_th78uhq F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2b0c82djj6s1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(47));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsj9mr6c7bq9f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_th78uhq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_th78uhq F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2b0c82djj6s1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(47));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsj9mr6c7bq9f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tn4egi5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_tn4egi5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssdho4pv9rajn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldqr3c69jgnqi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tn4egi5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_tn4egi5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssdho4pv9rajn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldqr3c69jgnqi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v40sfri(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_v40sfri F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sha819aic5lkk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(21));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl17l9mok2be4a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v40sfri_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_v40sfri F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sha819aic5lkk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(21));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl17l9mok2be4a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vcvtacd(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_vcvtacd F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shq89iblo3j6k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_2bh0ost((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6186pbdul6ge), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vcvtacd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_vcvtacd F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shq89iblo3j6k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_2bh0ost_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6186pbdul6ge), t3);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2) {
    struct gm_fr_int_ci6airg F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* signed */
    uint16_t gm_l2; /* bits */
    GM_STACK_CHECK(&F, 94u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    uint16_t t4 = gm_l2;
    gm_tjcj4j2gbh6c8 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(uint16_t, ((uint8_t *)&t5 + 2), t4);
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
    GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t6 + 8), t5);
    gm_t88rcucg1b7uk t7 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t6);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2) {
    struct gm_fr_int_ci6airg F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* signed */
    uint16_t gm_l2; /* bits */
    GM_STACK_CHECK(&F, 94u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    uint16_t t4 = gm_l2;
    gm_tjcj4j2gbh6c8 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(uint16_t, ((uint8_t *)&t5 + 2), t4);
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
    GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t6 + 8), t5);
    gm_t88rcucg1b7uk t7 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t6);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_error_8k27gd1 F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 140u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_tlehlk3mrhb8h t4;
    gm_f_kind_jcnt4hm((void *)&t4, t2, GM_CONV(gm_csguankko4lmhd, t3));
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t6 = (uint8_t)((t5 == ((uint8_t)27ULL)));
    gm_tlehlk3mrhb8h t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)27ULL));
    F.ret = t6;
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
inline __attribute__((aligned(4))) void gm_f_list_i33ccm0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_i33ccm0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_uda0n0p();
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
inline __attribute__((aligned(4))) void gm_f_list_i33ccm0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_i33ccm0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_uda0n0p();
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
inline __attribute__((aligned(4))) void gm_f_list_ttksl9g(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ttksl9g F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r9g5q6n();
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
inline __attribute__((aligned(4))) void gm_f_list_ttksl9g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ttksl9g F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r9g5q6n();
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
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_9bc97fd F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_t2utdmquh0c0o t4 = GM_LD(gm_t2utdmquh0c0o, ((uint8_t *)&F.l1));
    gm_tu9od693vb52r t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 84, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 72), t3);
    void * t6 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_km7q0ie45th)));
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
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_9bc97fd F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_t2utdmquh0c0o t4 = GM_LD(gm_t2utdmquh0c0o, ((uint8_t *)&F.l1));
    gm_tu9od693vb52r t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 84, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 72), t3);
    void * t6 = gm_f_new_ve8bb01_2_sso7d0d((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_km7q0ie45th)));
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
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_pat_hr2l6c4 F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 304u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_tvuahu231phf3 t4 = GM_LD(gm_tvuahu231phf3, ((uint8_t *)&F.l1));
    gm_teod1ak6paval t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 132, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_tvuahu231phf3, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 120), t3);
    void * t6 = gm_f_new_1b2khgi((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kosnoascdlb)));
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
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_pat_hr2l6c4 F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 304u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_tvuahu231phf3 t4 = GM_LD(gm_tvuahu231phf3, ((uint8_t *)&F.l1));
    gm_teod1ak6paval t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 132, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_tvuahu231phf3, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 120), t3);
    void * t6 = gm_f_new_1b2khgi_sso7d0d((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kosnoascdlb)));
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
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_agd5c5k F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_f_neg_qphmfdv(t3);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_agd5c5k F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_f_neg_qphmfdv(t3);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
inline __attribute__((aligned(4))) void gm_f_neg_qphmfdv(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_neg_qphmfdv F;
    void * gm_l0; /* z */
    GM_STACK_CHECK_SHALLOW(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)t3));
    uint8_t t5 = (uint8_t)!t4;
    GM_ST(uint8_t, ((uint8_t *)t2), t5);
    void * t6 = gm_l0;
    gm_f_norm_2c73j8u(t6);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_31airv7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttggq7ng4kp3p a1) {
    struct gm_fr_push_31airv7 F;
    void * gm_l0; /* l */
    gm_ttggq7ng4kp3p gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_uda0n0p();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_br5lm9l((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_ttggq7ng4kp3p t15 = gm_l1;
    GM_ST(gm_ttggq7ng4kp3p, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_31airv7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttggq7ng4kp3p a1) {
    struct gm_fr_push_31airv7 F;
    void * gm_l0; /* l */
    gm_ttggq7ng4kp3p gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_uda0n0p();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_br5lm9l_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_ttggq7ng4kp3p t15 = gm_l1;
    GM_ST(gm_ttggq7ng4kp3p, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l74t9rq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l74t9rq F;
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
        gm_b16_8 t9 = gm_f_empty_slice_r9g5q6n();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_t5pgl2t((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 120), ((uint8_t *)&F.l1), 120);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 120)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l74t9rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l74t9rq F;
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
        gm_b16_8 t9 = gm_f_empty_slice_r9g5q6n();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_t5pgl2t_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 120), ((uint8_t *)&F.l1), 120);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 120)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_qg9npma(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_qg9npma F;
    void * gm_l0; /* l */
    gm_tdu0qimd4ae4c gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_ilis91k();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_mktnnke((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_qg9npma_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_qg9npma F;
    void * gm_l0; /* l */
    gm_tdu0qimd4ae4c gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_ilis91k();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_mktnnke_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_br5lm9l(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_br5lm9l F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_br5lm9l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_br5lm9l F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mktnnke(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_mktnnke F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mktnnke_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_mktnnke F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t5pgl2t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_t5pgl2t F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)120ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t5pgl2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_t5pgl2t F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)120ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_fsnl6fa F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b16_8 t5 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_fsnl6fa F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b16_8 t5 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_show_int_ub6npub F;
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        uint64_t t2 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        uint8_t t3 = (t2 <= ((uint64_t)512ULL));
        if (t3) {
            gm_b16_8 t4 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
            F.ret = t5;
            goto gm_fret;
        }
    }
    {
        uint64_t t6 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        gm_t4ce0jd3tdro4 t7;
        GM_ST(uint64_t, ((uint8_t *)&t7 + 0), t6);
        gm_b16_8 t8 = gm_f_format_5k1v0hr((void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        F.ret = t9;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_show_int_ub6npub F;
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        uint64_t t2 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        uint8_t t3 = (t2 <= ((uint64_t)512ULL));
        if (t3) {
            gm_b16_8 t4 = gm_f_to_decimal_8bshn5b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
            F.ret = t5;
            goto gm_fret;
        }
    }
    {
        uint64_t t6 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        gm_t4ce0jd3tdro4 t7;
        GM_ST(uint64_t, ((uint8_t *)&t7 + 0), t6);
        gm_b16_8 t8 = gm_f_format_5k1v0hr_sso7d0d((void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        F.ret = t9;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_slice_5dt9121 F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* is_const */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    GM_STACK_CHECK(&F, 102u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_tbngattl1fo51 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 4), t4);
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)10ULL));
    GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t6 + 8), t5);
    gm_t88rcucg1b7uk t7 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t6);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_slice_5dt9121 F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* is_const */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    GM_STACK_CHECK(&F, 102u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_tbngattl1fo51 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 4), t4);
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)10ULL));
    GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t6 + 8), t5);
    gm_t88rcucg1b7uk t7 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t6);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_string_ty_j74ff0o F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_f_u8_ty_afkvj25((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t5 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t2, ((uint8_t)1), t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_string_ty_j74ff0o F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_f_u8_ty_afkvj25_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t5 = gm_f_slice_5dt9121_sso7d0d((void *)NULL, cx, NULL, t2, ((uint8_t)1), t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_u8_ty_afkvj25 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t2, ((uint8_t)0), ((uint16_t)8ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_u8_ty_afkvj25 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_f_int_ci6airg_sso7d0d((void *)NULL, cx, NULL, t2, ((uint8_t)0), ((uint16_t)8ULL));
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2;
    gm_f_new_20tfatq((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2;
    gm_f_new_20tfatq_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void * gm_f_bind_pattern_3potkvo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_bind_pattern_3potkvo F;
    void * gm_l0; /* cx */
    gm_t08olq97rscn3 gm_l1; /* name */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_t9qkh0rsooc8d gm_l3; /* ctx */
    void * gm_l4; /* binds */
    gm_tl874t2atnlh3 gm_l5; /* span */
    uint32_t gm_l6; /* id */
    GM_STACK_CHECK(&F, 796u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t9qkh0rsooc8d t2 = gm_l3;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)&t2) + 0));
    uint8_t t4 = (uint8_t)((t3 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)2ULL));
    if (t4) {
        void * t6 = gm_l0;
        gm_tl874t2atnlh3 t7 = gm_l5;
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_s8288s7ch1tvu));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(74));
        gm_b0_1 t9 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t6, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t10 = gm_l2;
        gm_tl874t2atnlh3 t11 = gm_l5;
        gm_tvuahu231phf3 t12;
        memset(&t12, 0, sizeof t12);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
        void * t13 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t10, &t12, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t13;
        goto gm_fret;
    }
    void * t14 = gm_l0;
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    uint8_t t16 = gm_f_names_constant_m4v5hk8((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t16) {
        void * t17 = gm_l0;
        gm_tl874t2atnlh3 t18 = gm_l5;
        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_t6j6smj7qoctu t21;
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t19);
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 16), t20);
        gm_b16_8 t22 = gm_f_format_18lv8vg((void *)NULL, cx, NULL, &t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
        gm_b0_1 t24 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t17, t18, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t25 = gm_l0;
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    gm_t88rcucg1b7uk t27 = gm_l2;
    gm_tl874t2atnlh3 t28 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 16));
    uint32_t t29 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t25, t26, t27, ((uint8_t)0), t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t29;
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, ((uint8_t *)t30));
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t30) + 8));
    uint32_t t33 = gm_l6;
    if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcsk3h2du2ldnc, 117, 5);
    gm_t9qkh0rsooc8d t34;
    GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)2ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t31) + (uintptr_t)t33 * 40) + 36), t34);
    void * t35 = gm_l4;
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    uint8_t t37 = gm_f_bound_n051ued(t35, t36);
    if (t37) {
        void * t38 = gm_l0;
        gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 16));
        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_tnpifv20irnph t41;
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t40);
        gm_b16_8 t42 = gm_f_format_b3e91bl((void *)NULL, cx, NULL, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
        gm_b0_1 t44 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t38, t39, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t45 = gm_l4;
        gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        uint32_t t47 = gm_l6;
        gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 16));
        gm_tdu0qimd4ae4c t49;
        GM_ST(gm_b16_8, ((uint8_t *)&t49 + 0), t46);
        GM_ST(uint32_t, ((uint8_t *)&t49 + 16), t47);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t49 + 20), t48);
        gm_b0_1 t50 = gm_f_push_qg9npma((void *)NULL, cx, NULL, t45, &t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t88rcucg1b7uk t51 = gm_l2;
    uint32_t t52 = gm_l6;
    gm_tl874t2atnlh3 t53 = gm_l5;
    gm_tvuahu231phf3 t54;
    memset(&t54, 0, sizeof t54);
    GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t54 + 8), t52);
    void * t55 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t51, &t54, t53);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void * gm_f_bind_pattern_3potkvo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_bind_pattern_3potkvo F;
    void * gm_l0; /* cx */
    gm_t08olq97rscn3 gm_l1; /* name */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_t9qkh0rsooc8d gm_l3; /* ctx */
    void * gm_l4; /* binds */
    gm_tl874t2atnlh3 gm_l5; /* span */
    uint32_t gm_l6; /* id */
    GM_STACK_CHECK(&F, 796u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t9qkh0rsooc8d t2 = gm_l3;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)&t2) + 0));
    uint8_t t4 = (uint8_t)((t3 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)2ULL));
    if (t4) {
        void * t6 = gm_l0;
        gm_tl874t2atnlh3 t7 = gm_l5;
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_s8288s7ch1tvu));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(74));
        gm_b0_1 t9 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t6, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t10 = gm_l2;
        gm_tl874t2atnlh3 t11 = gm_l5;
        gm_tvuahu231phf3 t12;
        memset(&t12, 0, sizeof t12);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
        void * t13 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t10, &t12, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t13;
        goto gm_fret;
    }
    void * t14 = gm_l0;
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    uint8_t t16 = gm_f_names_constant_m4v5hk8_sso7d0d((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t16) {
        void * t17 = gm_l0;
        gm_tl874t2atnlh3 t18 = gm_l5;
        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_t6j6smj7qoctu t21;
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t19);
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 16), t20);
        gm_b16_8 t22 = gm_f_format_18lv8vg_sso7d0d((void *)NULL, cx, NULL, &t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
        gm_b0_1 t24 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t17, t18, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t25 = gm_l0;
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    gm_t88rcucg1b7uk t27 = gm_l2;
    gm_tl874t2atnlh3 t28 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 16));
    uint32_t t29 = gm_f_new_local_003h9es_sso7d0d((void *)NULL, cx, NULL, t25, t26, t27, ((uint8_t)0), t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t29;
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, ((uint8_t *)t30));
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t30) + 8));
    uint32_t t33 = gm_l6;
    if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcsk3h2du2ldnc, 117, 5);
    gm_t9qkh0rsooc8d t34;
    GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)2ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t31) + (uintptr_t)t33 * 40) + 36), t34);
    void * t35 = gm_l4;
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    uint8_t t37 = gm_f_bound_n051ued(t35, t36);
    if (t37) {
        void * t38 = gm_l0;
        gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 16));
        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_tnpifv20irnph t41;
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t40);
        gm_b16_8 t42 = gm_f_format_b3e91bl_sso7d0d((void *)NULL, cx, NULL, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
        gm_b0_1 t44 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t38, t39, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t45 = gm_l4;
        gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        uint32_t t47 = gm_l6;
        gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 16));
        gm_tdu0qimd4ae4c t49;
        GM_ST(gm_b16_8, ((uint8_t *)&t49 + 0), t46);
        GM_ST(uint32_t, ((uint8_t *)&t49 + 16), t47);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t49 + 20), t48);
        gm_b0_1 t50 = gm_f_push_qg9npma_sso7d0d((void *)NULL, cx, NULL, t45, &t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t88rcucg1b7uk t51 = gm_l2;
    uint32_t t52 = gm_l6;
    gm_tl874t2atnlh3 t53 = gm_l5;
    gm_tvuahu231phf3 t54;
    memset(&t54, 0, sizeof t54);
    GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t54 + 8), t52);
    void * t55 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t51, &t54, t53);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_unchecked_5nngm43(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, void * a3) {
    struct gm_fr_bind_unchecked_5nngm43 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* p */
    gm_t9qkh0rsooc8d gm_l2; /* ctx */
    void * gm_l3; /* binds */
    gm_t08olq97rscn3 gm_l4; /* name */
    uint32_t gm_l5; /* id */
    void * gm_l6; /* inner */
    void * gm_l7; /* inner */
    void * gm_l8; /* inner */
    gm_tagc77imt2chm gm_l9; /* pp */
    gm_b16_8 gm_l10; /* args */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    gm_b16_8 gm_l14; /* args */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* i */
    GM_STACK_CHECK(&F, 694u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t26 = gm_l1;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
            if (!t28) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l4), ((((uint8_t *)t26) + 8) + 8), 32);
            {
                {
                    gm_t9qkh0rsooc8d t29 = gm_l2;
                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&t29) + 0));
                    uint8_t t31 = (uint8_t)(!(t30 == ((uint8_t)2ULL)));
                    if (!t31) {
                        goto gm_lb4;
                    }
                    void * t32 = gm_l3;
                    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                    gm_t9qkh0rsooc8d t34;
                    GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)2ULL));
                    uint8_t t35 = gm_f_bound_n051ued(t32, t33);
                    uint8_t t36 = (uint8_t)!t35;
                    if (!t36) {
                        goto gm_lb4;
                    }
                    void * t37 = gm_l0;
                    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                    void * t39 = gm_l0;
                    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 384));
                    void * t41 = (void *)(((uint8_t *)t40) + 8);
                    gm_t88rcucg1b7uk t42 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t41);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 16));
                    uint32_t t44 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t37, t38, t42, ((uint8_t)0), t43);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l5 = t44;
                    void * t45 = gm_l0;
                    void * t46 = GM_LD(void *, ((uint8_t *)t45));
                    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)t45) + 8));
                    uint32_t t48 = gm_l5;
                    if ((uintptr_t)t48 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t48, t47, gm_srcsk3h2du2ldnc, 29, 13);
                    gm_t9qkh0rsooc8d t49;
                    GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t46) + (uintptr_t)t48 * 40) + 36), t49);
                    void * t50 = gm_l3;
                    gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                    uint32_t t52 = gm_l5;
                    gm_tl874t2atnlh3 t53 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 16));
                    gm_tdu0qimd4ae4c t54;
                    GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t51);
                    GM_ST(uint32_t, ((uint8_t *)&t54 + 16), t52);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t54 + 20), t53);
                    gm_b0_1 t55 = gm_f_push_qg9npma((void *)NULL, cx, NULL, t50, &t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
                    uint8_t t57 = (uint8_t)(t56 == ((uint8_t)5ULL));
                    if (!t57) {
                        goto gm_lb7;
                    }
                    void * t58 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
                    gm_l6 = t58;
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    uint8_t t59 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
                    uint8_t t60 = (uint8_t)(t59 == ((uint8_t)6ULL));
                    if (!t60) {
                        goto gm_lb8;
                    }
                    void * t61 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
                    gm_l6 = t61;
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
                    uint8_t t63 = (uint8_t)(t62 == ((uint8_t)7ULL));
                    if (!t63) {
                        goto gm_lb9;
                    }
                    void * t64 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
                    gm_l6 = t64;
                    goto gm_lb6;
                }
gm_lb9:;
                goto gm_lb5;
            }
gm_lb6:;
            void * t65 = gm_l0;
            void * t66 = gm_l6;
            gm_t9qkh0rsooc8d t67 = gm_l2;
            void * t68 = gm_l3;
            gm_b0_1 t69 = gm_f_bind_unchecked_5nngm43((void *)NULL, cx, NULL, t65, t66, t67, t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)8ULL));
            if (!t71) {
                goto gm_lb10;
            }
            memmove(((uint8_t *)&gm_l9), ((((uint8_t *)t26) + 8) + 8), 32);
            {
                {
                    uint8_t t72 = (uint8_t)(((((uint8_t *)&gm_l9) + 8))[16] != 0);
                    if (!t72) {
                        goto gm_lb12;
                    }
                    gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                    gm_l10 = t73;
                    gm_l12 = ((uint64_t)0ULL);
                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    gm_l11 = t74;
                    {
                        for (;;) {
                            uint64_t t75 = gm_l12;
                            uint64_t t76 = gm_l11;
                            uint8_t t77 = (t75 < t76);
                            if (!t77) {
                                goto gm_lb13;
                            }
                            {
                                {
                                    {
                                        uint64_t t78 = gm_l12;
                                        gm_l13 = t78;
                                        void * t79 = gm_l0;
                                        void * t80 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                        uint64_t t82 = gm_l13;
                                        void * t83 = (void *)((((uint8_t *)t80) + (uintptr_t)t82 * 120) + 40);
                                        gm_t9qkh0rsooc8d t84 = gm_l2;
                                        void * t85 = gm_l3;
                                        gm_b0_1 t86 = gm_f_bind_unchecked_5nngm43((void *)NULL, cx, NULL, t79, t83, t84, t85);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 34, 13);
                                }
gm_lb16:;
                            }
gm_lb15:;
                            uint64_t t87 = gm_l12;
                            uint64_t t88 = (uint64_t)((uint64_t)t87 + (uint64_t)((uint64_t)1ULL));
                            gm_l12 = t88;
                        }
                    }
gm_lb13:;
                    goto gm_lb11;
                }
gm_lb12:;
            }
gm_lb11:;
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)9ULL));
            if (!t90) {
                goto gm_lb18;
            }
            gm_b16_8 t91 = GM_LD(gm_b16_8, ((((uint8_t *)t26) + 8) + 8));
            gm_l14 = t91;
            gm_l16 = ((uint64_t)0ULL);
            uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            gm_l15 = t92;
            {
                for (;;) {
                    uint64_t t93 = gm_l16;
                    uint64_t t94 = gm_l15;
                    uint8_t t95 = (t93 < t94);
                    if (!t95) {
                        goto gm_lb19;
                    }
                    {
                        {
                            {
                                uint64_t t96 = gm_l16;
                                gm_l17 = t96;
                                void * t97 = gm_l0;
                                void * t98 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                uint64_t t100 = gm_l17;
                                void * t101 = (void *)((((uint8_t *)t98) + (uintptr_t)t100 * 120) + 40);
                                gm_t9qkh0rsooc8d t102 = gm_l2;
                                void * t103 = gm_l3;
                                gm_b0_1 t104 = gm_f_bind_unchecked_5nngm43((void *)NULL, cx, NULL, t97, t101, t102, t103);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb22;
                            }
gm_lb23:;
                            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 36, 25);
                        }
gm_lb22:;
                    }
gm_lb21:;
                    uint64_t t105 = gm_l16;
                    uint64_t t106 = (uint64_t)((uint64_t)t105 + (uint64_t)((uint64_t)1ULL));
                    gm_l16 = t106;
                }
            }
gm_lb19:;
            goto gm_lb1;
        }
gm_lb18:;
        {
            goto gm_lb1;
        }
gm_lb24:;
        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 26, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_unchecked_5nngm43_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, void * a3) {
    struct gm_fr_bind_unchecked_5nngm43 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* p */
    gm_t9qkh0rsooc8d gm_l2; /* ctx */
    void * gm_l3; /* binds */
    gm_t08olq97rscn3 gm_l4; /* name */
    uint32_t gm_l5; /* id */
    void * gm_l6; /* inner */
    void * gm_l7; /* inner */
    void * gm_l8; /* inner */
    gm_tagc77imt2chm gm_l9; /* pp */
    gm_b16_8 gm_l10; /* args */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    gm_b16_8 gm_l14; /* args */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* i */
    GM_STACK_CHECK(&F, 694u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t26 = gm_l1;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
            if (!t28) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l4), ((((uint8_t *)t26) + 8) + 8), 32);
            {
                {
                    gm_t9qkh0rsooc8d t29 = gm_l2;
                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&t29) + 0));
                    uint8_t t31 = (uint8_t)(!(t30 == ((uint8_t)2ULL)));
                    if (!t31) {
                        goto gm_lb4;
                    }
                    void * t32 = gm_l3;
                    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                    gm_t9qkh0rsooc8d t34;
                    GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)2ULL));
                    uint8_t t35 = gm_f_bound_n051ued(t32, t33);
                    uint8_t t36 = (uint8_t)!t35;
                    if (!t36) {
                        goto gm_lb4;
                    }
                    void * t37 = gm_l0;
                    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                    void * t39 = gm_l0;
                    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 384));
                    void * t41 = (void *)(((uint8_t *)t40) + 8);
                    gm_t88rcucg1b7uk t42 = gm_f_error_ki8i3k6_sso7d0d((void *)NULL, cx, NULL, t41);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 16));
                    uint32_t t44 = gm_f_new_local_003h9es_sso7d0d((void *)NULL, cx, NULL, t37, t38, t42, ((uint8_t)0), t43);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l5 = t44;
                    void * t45 = gm_l0;
                    void * t46 = GM_LD(void *, ((uint8_t *)t45));
                    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)t45) + 8));
                    uint32_t t48 = gm_l5;
                    if ((uintptr_t)t48 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t48, t47, gm_srcsk3h2du2ldnc, 29, 13);
                    gm_t9qkh0rsooc8d t49;
                    GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t46) + (uintptr_t)t48 * 40) + 36), t49);
                    void * t50 = gm_l3;
                    gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                    uint32_t t52 = gm_l5;
                    gm_tl874t2atnlh3 t53 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 16));
                    gm_tdu0qimd4ae4c t54;
                    GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t51);
                    GM_ST(uint32_t, ((uint8_t *)&t54 + 16), t52);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t54 + 20), t53);
                    gm_b0_1 t55 = gm_f_push_qg9npma_sso7d0d((void *)NULL, cx, NULL, t50, &t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
                    uint8_t t57 = (uint8_t)(t56 == ((uint8_t)5ULL));
                    if (!t57) {
                        goto gm_lb7;
                    }
                    void * t58 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
                    gm_l6 = t58;
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    uint8_t t59 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
                    uint8_t t60 = (uint8_t)(t59 == ((uint8_t)6ULL));
                    if (!t60) {
                        goto gm_lb8;
                    }
                    void * t61 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
                    gm_l6 = t61;
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
                    uint8_t t63 = (uint8_t)(t62 == ((uint8_t)7ULL));
                    if (!t63) {
                        goto gm_lb9;
                    }
                    void * t64 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
                    gm_l6 = t64;
                    goto gm_lb6;
                }
gm_lb9:;
                goto gm_lb5;
            }
gm_lb6:;
            void * t65 = gm_l0;
            void * t66 = gm_l6;
            gm_t9qkh0rsooc8d t67 = gm_l2;
            void * t68 = gm_l3;
            gm_b0_1 t69 = gm_f_bind_unchecked_5nngm43_sso7d0d((void *)NULL, cx, NULL, t65, t66, t67, t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)8ULL));
            if (!t71) {
                goto gm_lb10;
            }
            memmove(((uint8_t *)&gm_l9), ((((uint8_t *)t26) + 8) + 8), 32);
            {
                {
                    uint8_t t72 = (uint8_t)(((((uint8_t *)&gm_l9) + 8))[16] != 0);
                    if (!t72) {
                        goto gm_lb12;
                    }
                    gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                    gm_l10 = t73;
                    gm_l12 = ((uint64_t)0ULL);
                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    gm_l11 = t74;
                    {
                        for (;;) {
                            uint64_t t75 = gm_l12;
                            uint64_t t76 = gm_l11;
                            uint8_t t77 = (t75 < t76);
                            if (!t77) {
                                goto gm_lb13;
                            }
                            {
                                {
                                    {
                                        uint64_t t78 = gm_l12;
                                        gm_l13 = t78;
                                        void * t79 = gm_l0;
                                        void * t80 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                        uint64_t t82 = gm_l13;
                                        void * t83 = (void *)((((uint8_t *)t80) + (uintptr_t)t82 * 120) + 40);
                                        gm_t9qkh0rsooc8d t84 = gm_l2;
                                        void * t85 = gm_l3;
                                        gm_b0_1 t86 = gm_f_bind_unchecked_5nngm43_sso7d0d((void *)NULL, cx, NULL, t79, t83, t84, t85);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 34, 13);
                                }
gm_lb16:;
                            }
gm_lb15:;
                            uint64_t t87 = gm_l12;
                            uint64_t t88 = (uint64_t)((uint64_t)t87 + (uint64_t)((uint64_t)1ULL));
                            gm_l12 = t88;
                        }
                    }
gm_lb13:;
                    goto gm_lb11;
                }
gm_lb12:;
            }
gm_lb11:;
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)9ULL));
            if (!t90) {
                goto gm_lb18;
            }
            gm_b16_8 t91 = GM_LD(gm_b16_8, ((((uint8_t *)t26) + 8) + 8));
            gm_l14 = t91;
            gm_l16 = ((uint64_t)0ULL);
            uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            gm_l15 = t92;
            {
                for (;;) {
                    uint64_t t93 = gm_l16;
                    uint64_t t94 = gm_l15;
                    uint8_t t95 = (t93 < t94);
                    if (!t95) {
                        goto gm_lb19;
                    }
                    {
                        {
                            {
                                uint64_t t96 = gm_l16;
                                gm_l17 = t96;
                                void * t97 = gm_l0;
                                void * t98 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                uint64_t t100 = gm_l17;
                                void * t101 = (void *)((((uint8_t *)t98) + (uintptr_t)t100 * 120) + 40);
                                gm_t9qkh0rsooc8d t102 = gm_l2;
                                void * t103 = gm_l3;
                                gm_b0_1 t104 = gm_f_bind_unchecked_5nngm43_sso7d0d((void *)NULL, cx, NULL, t97, t101, t102, t103);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb22;
                            }
gm_lb23:;
                            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 36, 25);
                        }
gm_lb22:;
                    }
gm_lb21:;
                    uint64_t t105 = gm_l16;
                    uint64_t t106 = (uint64_t)((uint64_t)t105 + (uint64_t)((uint64_t)1ULL));
                    gm_l16 = t106;
                }
            }
gm_lb19:;
            goto gm_lb1;
        }
gm_lb18:;
        {
            goto gm_lb1;
        }
gm_lb24:;
        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 26, 5);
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
inline __attribute__((aligned(4))) uint8_t gm_f_bound_n051ued(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bound_n051ued F;
    void * gm_l0; /* binds */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tdu0qimd4ae4c gm_l4; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 196u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t12) + (uintptr_t)t14 * 32), 32);
                        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                        gm_b16_8 t16 = gm_l1;
                        uint8_t t17 = (gm_eq0iqiubfm7e(((uint8_t *)&t15), ((uint8_t *)&t16)));
                        if (t17) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 42, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t18 = gm_l3;
            uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t19;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_c_union_match_2tgsktr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_c_union_match_2tgsktr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_const_pattern_value_kf1he7o(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_const_pattern_value_kf1he7o F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    void * gm_l3; /* tys */
    void * gm_l4; /* v */
    gm_t428ue2u3hf5g gm_l7; /* key */
    gm_b16_8 gm_l8; /* b */
    gm_b16_8 gm_l9; /* b */
    GM_STACK_CHECK(&F, 1765u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l11;
    uint8_t gm_l12;
    gm_tjoi8o798ne9k gm_l13;
    gm_trgmlgt2gmmjs gm_l14;
    void * gm_l15;
    uint8_t gm_l16;
    gm_tttf9il9dihkp gm_l17;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 384));
    void * t10 = (void *)(((uint8_t *)t9) + 8);
    gm_l3 = t10;
    void * t11 = gm_l0;
    void * t12 = gm_l1;
    gm_t88rcucg1b7uk t13 = gm_l2;
    gm_tkn42u7na3t81 t14;
    GM_ST(uint8_t, (uint8_t *)&t14 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t14 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t14), t13);
    ((uint8_t *)&t14)[4] = 1;
    void * t15 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t11, t12, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t15;
    void * t16 = gm_l3;
    void * t17 = gm_l4;
    gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t17));
    uint8_t t19 = gm_f_is_error_8k27gd1(t16, GM_CONV(gm_csguankko4lmhd, t18));
    if (t19) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        {
            {
                void * t20 = gm_l4;
                uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t20) + 8) + 0));
                uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
                if (!t22) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l5), ((((uint8_t *)t20) + 8) + 8), 48);
            }
            void * t23 = gm_l3;
            gm_t88rcucg1b7uk t24 = gm_l2;
            uint8_t t25 = gm_f_is_integer_8d4f9ek(t23, GM_CONV(gm_csguankko4lmhd, t24));
            if (!t25) {
                goto gm_lb2;
            }
            {
                void * t26 = gm_l0;
                void * t27 = GM_LD(void *, (((uint8_t *)t26) + 384));
                gm_t88rcucg1b7uk t28 = gm_l2;
                uint8_t t29 = gm_f_int_fits_imbqv0c((void *)NULL, cx, NULL, t27, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l5)), t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t30 = (uint8_t)!t29;
                if (t30) {
                    {
                        void * t31 = gm_l0;
                        void * t32 = gm_l1;
                        gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t32) + 80));
                        gm_b16_8 t34 = gm_f_show_int_ub6npub((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l5)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t35 = gm_l0;
                        gm_t88rcucg1b7uk t36 = gm_l2;
                        gm_b16_8 t37 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t35, t36);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t38;
                        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 0), t34);
                        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 16), t37);
                        gm_b16_8 t39 = gm_f_format_qm09p7m((void *)NULL, cx, NULL, &t38);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
                        gm_b0_1 t41 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t31, t33, t40);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    F.ret = ((void *)0);
                    goto gm_fret;
                }
            }
            {
                gm_t88rcucg1b7uk t42 = gm_l2;
                gm_tbil905j7kv47 t43 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l5));
                void * t44 = gm_l1;
                gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t44) + 80));
                gm_t2utdmquh0c0o t46;
                GM_ST(uint8_t, (uint8_t *)&t46 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t46 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t46 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t46 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t46 + 8), t43);
                void * t47 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t42, &t46, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t47;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t48 = gm_l0;
    void * t49 = gm_l4;
    gm_t88rcucg1b7uk t50 = gm_l2;
    void * t51 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t48, t49, t50);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t51;
    void * t52 = gm_l3;
    gm_t88rcucg1b7uk t53 = gm_l2;
    uint8_t t54 = gm_f_is_integer_8d4f9ek(t52, GM_CONV(gm_csguankko4lmhd, t53));
    if (t54) {
        gm_l12 = ((uint8_t)1);
    } else {
        void * t55 = gm_l3;
        gm_t88rcucg1b7uk t56 = gm_l2;
        gm_tlehlk3mrhb8h t57;
        gm_f_kind_jcnt4hm((void *)&t57, t55, GM_CONV(gm_csguankko4lmhd, t56));
        uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&t57) + 0));
        uint8_t t59 = (uint8_t)((t58 == ((uint8_t)4ULL)));
        gm_tlehlk3mrhb8h t60;
        memset(&t60, 0, sizeof t60);
        GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)4ULL));
        gm_l12 = t59;
    }
    uint8_t t61 = gm_l12;
    if (t61) {
        gm_l11 = ((uint8_t)1);
    } else {
        gm_t88rcucg1b7uk t62 = gm_l2;
        void * t63 = gm_l3;
        gm_t88rcucg1b7uk t64 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t65 = (gm_eq9m6mvtmgde(((uint8_t *)&t62), ((uint8_t *)&t64)));
        gm_l11 = t65;
    }
    uint8_t t66 = gm_l11;
    uint8_t t67 = (uint8_t)!t66;
    if (t67) {
        void * t68 = gm_l0;
        void * t69 = gm_l1;
        gm_tl874t2atnlh3 t70 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t69) + 80));
        void * t71 = gm_l0;
        gm_t88rcucg1b7uk t72 = gm_l2;
        gm_b16_8 t73 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t71, t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t74;
        GM_ST(gm_b16_8, ((uint8_t *)&t74 + 0), t73);
        gm_b16_8 t75 = gm_f_format_l7hthr8((void *)NULL, cx, NULL, t74);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
        gm_b0_1 t77 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t68, t70, t76);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        void * t78 = gm_l0;
        void * t79 = GM_LD(void *, (((uint8_t *)t78) + 384));
        void * t80 = gm_l4;
        void * t81 = gm_l0;
        void * t82 = GM_LD(void *, (((uint8_t *)t81) + 384));
        uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)t82) + 3096));
        gm_f_evaluate_ukvgal2((void *)&gm_l13, (void *)NULL, cx, NULL, t79, t80, t83);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l13))[48] != 0);
    if (t84) {
        memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l13), 48);
    } else {
        void * t85 = gm_l0;
        void * t86 = gm_l1;
        gm_tl874t2atnlh3 t87 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t86) + 80));
        gm_b16_8 t88;
        GM_ST(void *, (uint8_t *)&t88, (void *)(gm_s07uh61s060o9));
        GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(24));
        gm_b0_1 t89 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t85, t87, t88);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        void * t90 = gm_l0;
        void * t91 = GM_LD(void *, (((uint8_t *)t90) + 384));
        gm_t88rcucg1b7uk t92 = gm_l2;
        void * t93 = gm_l1;
        gm_tl874t2atnlh3 t94 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t93) + 80));
        gm_t6evimt84lndq t95 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l6));
        gm_f_value_key_vki574i((void *)&gm_l14, (void *)NULL, cx, NULL, t91, &t95, t92, t94);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t96 = (uint8_t)((((uint8_t *)&gm_l14))[32] != 0);
    if (t96) {
        memmove(((uint8_t *)&gm_l7), ((uint8_t *)&gm_l14), 32);
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        {
            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t98 = (uint8_t)(t97 == ((uint8_t)3ULL));
            if (!t98) {
                goto gm_lb4;
            }
            gm_b16_8 t99 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
            gm_l8 = t99;
            gm_t88rcucg1b7uk t100 = gm_l2;
            gm_b16_8 t101 = gm_l8;
            void * t102 = gm_l1;
            gm_tl874t2atnlh3 t103 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t102) + 80));
            gm_t2utdmquh0c0o t104;
            memset(&t104, 0, sizeof t104);
            GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)4ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&t104 + 8), t101);
            void * t105 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t100, &t104, t103);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t105;
            goto gm_lb3;
        }
gm_lb4:;
        {
            uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t107 = (uint8_t)(t106 == ((uint8_t)0ULL));
            if (!t107) {
                goto gm_lb5;
            }
            gm_b16_8 t108 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l7) + 8) + 8));
            gm_l9 = t108;
            {
                void * t109 = gm_l3;
                gm_t88rcucg1b7uk t110 = gm_l2;
                gm_tlehlk3mrhb8h t111;
                gm_f_kind_jcnt4hm((void *)&t111, t109, GM_CONV(gm_csguankko4lmhd, t110));
                uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&t111) + 0));
                uint8_t t113 = (uint8_t)((t112 == ((uint8_t)4ULL)));
                gm_tlehlk3mrhb8h t114;
                memset(&t114, 0, sizeof t114);
                GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)4ULL));
                if (t113) {
                    gm_t88rcucg1b7uk t115 = gm_l2;
                    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t117 = (t116 > ((uint64_t)0ULL));
                    if (t117) {
                        void * t118 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)t118) + (uintptr_t)((uint64_t)0ULL) * 1));
                        uint8_t t121 = ((t120 == ((uint8_t)1ULL)));
                        gm_l16 = t121;
                    } else {
                        gm_l16 = ((uint8_t)0);
                    }
                    uint8_t t122 = gm_l16;
                    void * t123 = gm_l1;
                    gm_tl874t2atnlh3 t124 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t123) + 80));
                    gm_t2utdmquh0c0o t125;
                    memset(&t125, 0, sizeof t125);
                    GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)3ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t125 + 8), t122);
                    void * t126 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t115, &t125, t124);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t126;
                    goto gm_fret;
                }
            }
            {
                void * t127 = gm_l0;
                void * t128 = GM_LD(void *, (((uint8_t *)t127) + 384));
                gm_t428ue2u3hf5g t129 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)&gm_l7));
                gm_f_key_int_pqscuvn((void *)&gm_l17, (void *)NULL, cx, NULL, t128, &t129);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t130 = (uint8_t)((((uint8_t *)&gm_l17))[48] != 0);
            if (t130) {
                memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l17), 48);
            } else {
                F.ret = ((void *)0);
                goto gm_fret;
            }
            {
                gm_t88rcucg1b7uk t131 = gm_l2;
                gm_tbil905j7kv47 t132 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l10));
                void * t133 = gm_l1;
                gm_tl874t2atnlh3 t134 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t133) + 80));
                gm_t2utdmquh0c0o t135;
                GM_ST(uint8_t, (uint8_t *)&t135 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t135 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t135 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t135 + 8), t132);
                void * t136 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t131, &t135, t134);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l15 = t136;
            }
            goto gm_lb3;
        }
gm_lb5:;
        {
            gm_l15 = ((void *)0);
            goto gm_lb3;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 304, 5);
    }
gm_lb3:;
    void * t137 = gm_l15;
    F.ret = t137;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_const_pattern_value_kf1he7o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_const_pattern_value_kf1he7o F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    void * gm_l3; /* tys */
    void * gm_l4; /* v */
    gm_t428ue2u3hf5g gm_l7; /* key */
    gm_b16_8 gm_l8; /* b */
    gm_b16_8 gm_l9; /* b */
    GM_STACK_CHECK(&F, 1765u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l11;
    uint8_t gm_l12;
    gm_tjoi8o798ne9k gm_l13;
    gm_trgmlgt2gmmjs gm_l14;
    void * gm_l15;
    uint8_t gm_l16;
    gm_tttf9il9dihkp gm_l17;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 384));
    void * t10 = (void *)(((uint8_t *)t9) + 8);
    gm_l3 = t10;
    void * t11 = gm_l0;
    void * t12 = gm_l1;
    gm_t88rcucg1b7uk t13 = gm_l2;
    gm_tkn42u7na3t81 t14;
    GM_ST(uint8_t, (uint8_t *)&t14 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t14 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t14), t13);
    ((uint8_t *)&t14)[4] = 1;
    void * t15 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t11, t12, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t15;
    void * t16 = gm_l3;
    void * t17 = gm_l4;
    gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t17));
    uint8_t t19 = gm_f_is_error_8k27gd1(t16, GM_CONV(gm_csguankko4lmhd, t18));
    if (t19) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        {
            {
                void * t20 = gm_l4;
                uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t20) + 8) + 0));
                uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
                if (!t22) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l5), ((((uint8_t *)t20) + 8) + 8), 48);
            }
            void * t23 = gm_l3;
            gm_t88rcucg1b7uk t24 = gm_l2;
            uint8_t t25 = gm_f_is_integer_8d4f9ek(t23, GM_CONV(gm_csguankko4lmhd, t24));
            if (!t25) {
                goto gm_lb2;
            }
            {
                void * t26 = gm_l0;
                void * t27 = GM_LD(void *, (((uint8_t *)t26) + 384));
                gm_t88rcucg1b7uk t28 = gm_l2;
                uint8_t t29 = gm_f_int_fits_imbqv0c_sso7d0d((void *)NULL, cx, NULL, t27, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l5)), t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t30 = (uint8_t)!t29;
                if (t30) {
                    {
                        void * t31 = gm_l0;
                        void * t32 = gm_l1;
                        gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t32) + 80));
                        gm_b16_8 t34 = gm_f_show_int_ub6npub_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l5)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t35 = gm_l0;
                        gm_t88rcucg1b7uk t36 = gm_l2;
                        gm_b16_8 t37 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t35, t36);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t38;
                        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 0), t34);
                        GM_ST(gm_b16_8, ((uint8_t *)&t38 + 16), t37);
                        gm_b16_8 t39 = gm_f_format_qm09p7m_sso7d0d((void *)NULL, cx, NULL, &t38);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
                        gm_b0_1 t41 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t31, t33, t40);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    F.ret = ((void *)0);
                    goto gm_fret;
                }
            }
            {
                gm_t88rcucg1b7uk t42 = gm_l2;
                gm_tbil905j7kv47 t43 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l5));
                void * t44 = gm_l1;
                gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t44) + 80));
                gm_t2utdmquh0c0o t46;
                GM_ST(uint8_t, (uint8_t *)&t46 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t46 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t46 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t46 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t46 + 8), t43);
                void * t47 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t42, &t46, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t47;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t48 = gm_l0;
    void * t49 = gm_l4;
    gm_t88rcucg1b7uk t50 = gm_l2;
    void * t51 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t48, t49, t50);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t51;
    void * t52 = gm_l3;
    gm_t88rcucg1b7uk t53 = gm_l2;
    uint8_t t54 = gm_f_is_integer_8d4f9ek(t52, GM_CONV(gm_csguankko4lmhd, t53));
    if (t54) {
        gm_l12 = ((uint8_t)1);
    } else {
        void * t55 = gm_l3;
        gm_t88rcucg1b7uk t56 = gm_l2;
        gm_tlehlk3mrhb8h t57;
        gm_f_kind_jcnt4hm((void *)&t57, t55, GM_CONV(gm_csguankko4lmhd, t56));
        uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&t57) + 0));
        uint8_t t59 = (uint8_t)((t58 == ((uint8_t)4ULL)));
        gm_tlehlk3mrhb8h t60;
        memset(&t60, 0, sizeof t60);
        GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)4ULL));
        gm_l12 = t59;
    }
    uint8_t t61 = gm_l12;
    if (t61) {
        gm_l11 = ((uint8_t)1);
    } else {
        gm_t88rcucg1b7uk t62 = gm_l2;
        void * t63 = gm_l3;
        gm_t88rcucg1b7uk t64 = gm_f_string_ty_j74ff0o_sso7d0d((void *)NULL, cx, NULL, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t65 = (gm_eq9m6mvtmgde(((uint8_t *)&t62), ((uint8_t *)&t64)));
        gm_l11 = t65;
    }
    uint8_t t66 = gm_l11;
    uint8_t t67 = (uint8_t)!t66;
    if (t67) {
        void * t68 = gm_l0;
        void * t69 = gm_l1;
        gm_tl874t2atnlh3 t70 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t69) + 80));
        void * t71 = gm_l0;
        gm_t88rcucg1b7uk t72 = gm_l2;
        gm_b16_8 t73 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t71, t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t74;
        GM_ST(gm_b16_8, ((uint8_t *)&t74 + 0), t73);
        gm_b16_8 t75 = gm_f_format_l7hthr8_sso7d0d((void *)NULL, cx, NULL, t74);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
        gm_b0_1 t77 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t68, t70, t76);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        void * t78 = gm_l0;
        void * t79 = GM_LD(void *, (((uint8_t *)t78) + 384));
        void * t80 = gm_l4;
        void * t81 = gm_l0;
        void * t82 = GM_LD(void *, (((uint8_t *)t81) + 384));
        uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)t82) + 3096));
        gm_f_evaluate_ukvgal2_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, t79, t80, t83);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l13))[48] != 0);
    if (t84) {
        memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l13), 48);
    } else {
        void * t85 = gm_l0;
        void * t86 = gm_l1;
        gm_tl874t2atnlh3 t87 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t86) + 80));
        gm_b16_8 t88;
        GM_ST(void *, (uint8_t *)&t88, (void *)(gm_s07uh61s060o9));
        GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(24));
        gm_b0_1 t89 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t85, t87, t88);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        void * t90 = gm_l0;
        void * t91 = GM_LD(void *, (((uint8_t *)t90) + 384));
        gm_t88rcucg1b7uk t92 = gm_l2;
        void * t93 = gm_l1;
        gm_tl874t2atnlh3 t94 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t93) + 80));
        gm_t6evimt84lndq t95 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l6));
        gm_f_value_key_vki574i_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t91, &t95, t92, t94);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t96 = (uint8_t)((((uint8_t *)&gm_l14))[32] != 0);
    if (t96) {
        memmove(((uint8_t *)&gm_l7), ((uint8_t *)&gm_l14), 32);
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        {
            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t98 = (uint8_t)(t97 == ((uint8_t)3ULL));
            if (!t98) {
                goto gm_lb4;
            }
            gm_b16_8 t99 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
            gm_l8 = t99;
            gm_t88rcucg1b7uk t100 = gm_l2;
            gm_b16_8 t101 = gm_l8;
            void * t102 = gm_l1;
            gm_tl874t2atnlh3 t103 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t102) + 80));
            gm_t2utdmquh0c0o t104;
            memset(&t104, 0, sizeof t104);
            GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)4ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&t104 + 8), t101);
            void * t105 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t100, &t104, t103);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t105;
            goto gm_lb3;
        }
gm_lb4:;
        {
            uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t107 = (uint8_t)(t106 == ((uint8_t)0ULL));
            if (!t107) {
                goto gm_lb5;
            }
            gm_b16_8 t108 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l7) + 8) + 8));
            gm_l9 = t108;
            {
                void * t109 = gm_l3;
                gm_t88rcucg1b7uk t110 = gm_l2;
                gm_tlehlk3mrhb8h t111;
                gm_f_kind_jcnt4hm((void *)&t111, t109, GM_CONV(gm_csguankko4lmhd, t110));
                uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&t111) + 0));
                uint8_t t113 = (uint8_t)((t112 == ((uint8_t)4ULL)));
                gm_tlehlk3mrhb8h t114;
                memset(&t114, 0, sizeof t114);
                GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)4ULL));
                if (t113) {
                    gm_t88rcucg1b7uk t115 = gm_l2;
                    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t117 = (t116 > ((uint64_t)0ULL));
                    if (t117) {
                        void * t118 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)t118) + (uintptr_t)((uint64_t)0ULL) * 1));
                        uint8_t t121 = ((t120 == ((uint8_t)1ULL)));
                        gm_l16 = t121;
                    } else {
                        gm_l16 = ((uint8_t)0);
                    }
                    uint8_t t122 = gm_l16;
                    void * t123 = gm_l1;
                    gm_tl874t2atnlh3 t124 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t123) + 80));
                    gm_t2utdmquh0c0o t125;
                    memset(&t125, 0, sizeof t125);
                    GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)3ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t125 + 8), t122);
                    void * t126 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t115, &t125, t124);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t126;
                    goto gm_fret;
                }
            }
            {
                void * t127 = gm_l0;
                void * t128 = GM_LD(void *, (((uint8_t *)t127) + 384));
                gm_t428ue2u3hf5g t129 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)&gm_l7));
                gm_f_key_int_pqscuvn_sso7d0d((void *)&gm_l17, (void *)NULL, cx, NULL, t128, &t129);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t130 = (uint8_t)((((uint8_t *)&gm_l17))[48] != 0);
            if (t130) {
                memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l17), 48);
            } else {
                F.ret = ((void *)0);
                goto gm_fret;
            }
            {
                gm_t88rcucg1b7uk t131 = gm_l2;
                gm_tbil905j7kv47 t132 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l10));
                void * t133 = gm_l1;
                gm_tl874t2atnlh3 t134 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t133) + 80));
                gm_t2utdmquh0c0o t135;
                GM_ST(uint8_t, (uint8_t *)&t135 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t135 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t135 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t135 + 8), t132);
                void * t136 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t131, &t135, t134);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l15 = t136;
            }
            goto gm_lb3;
        }
gm_lb5:;
        {
            gm_l15 = ((void *)0);
            goto gm_lb3;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 304, 5);
    }
gm_lb3:;
    void * t137 = gm_l15;
    F.ret = t137;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_declare_binds_rk1ncsj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_declare_binds_rk1ncsj F;
    void * gm_l0; /* cx */
    void * gm_l1; /* binds */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tdu0qimd4ae4c gm_l4; /* b */
    GM_STACK_CHECK(&F, 305u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l1;
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l4), (((uint8_t *)t12) + (uintptr_t)t14 * 32), 32);
                        }
                        {
                            void * t15 = gm_l0;
                            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                            uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 16));
                            gm_tl874t2atnlh3 t18 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 20));
                            gm_tcjjkn504rre8 t19;
                            memset(&t19, 0, sizeof t19);
                            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t19 + 8), t17);
                            gm_b0_1 t20 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t15, t16, &t19, t18);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 511, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l3;
            uint64_t t22 = (uint64_t)((uint64_t)t21 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t22;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_declare_binds_rk1ncsj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_declare_binds_rk1ncsj F;
    void * gm_l0; /* cx */
    void * gm_l1; /* binds */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tdu0qimd4ae4c gm_l4; /* b */
    GM_STACK_CHECK(&F, 305u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l1;
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l4), (((uint8_t *)t12) + (uintptr_t)t14 * 32), 32);
                        }
                        {
                            void * t15 = gm_l0;
                            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                            uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 16));
                            gm_tl874t2atnlh3 t18 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 20));
                            gm_tcjjkn504rre8 t19;
                            memset(&t19, 0, sizeof t19);
                            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t19 + 8), t17);
                            gm_b0_1 t20 = gm_f_declare_3l5mhoj_sso7d0d((void *)NULL, cx, NULL, t15, t16, &t19, t18);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 511, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l3;
            uint64_t t22 = (uint64_t)((uint64_t)t21 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t22;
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
inline __attribute__((aligned(4))) uint8_t gm_f_integer_pattern_ty_ovv2ftb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_integer_pattern_ty_ovv2ftb F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK(&F, 140u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_integer_8d4f9ek(t4, GM_CONV(gm_csguankko4lmhd, t5));
    if (t6) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 440);
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 384));
    void * t11 = (void *)(((uint8_t *)t10) + 8);
    gm_t88rcucg1b7uk t12 = gm_l1;
    gm_taari1s0m51a7 t13 = gm_f_var_kind_1sl5sig((void *)NULL, cx, NULL, t8, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0ULL));
    gm_taari1s0m51a7 t15;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15), t14);
    ((uint8_t *)&t15)[1] = 1;
    uint8_t t16 = (gm_eq5307j5k9ms(((uint8_t *)&t13), ((uint8_t *)&t15)));
    if (t16) {
        void * t17 = gm_l0;
        void * t18 = (void *)(((uint8_t *)t17) + 440);
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
        void * t21 = (void *)(((uint8_t *)t20) + 8);
        gm_t88rcucg1b7uk t22 = gm_l1;
        uint8_t t23 = gm_f_require_integer_66qj2qi((void *)NULL, cx, NULL, t18, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t23;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t24 = gm_l2;
    F.ret = t24;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_integer_pattern_ty_ovv2ftb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_integer_pattern_ty_ovv2ftb F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK(&F, 140u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_integer_8d4f9ek(t4, GM_CONV(gm_csguankko4lmhd, t5));
    if (t6) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 440);
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 384));
    void * t11 = (void *)(((uint8_t *)t10) + 8);
    gm_t88rcucg1b7uk t12 = gm_l1;
    gm_taari1s0m51a7 t13 = gm_f_var_kind_1sl5sig_sso7d0d((void *)NULL, cx, NULL, t8, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0ULL));
    gm_taari1s0m51a7 t15;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15), t14);
    ((uint8_t *)&t15)[1] = 1;
    uint8_t t16 = (gm_eq5307j5k9ms(((uint8_t *)&t13), ((uint8_t *)&t15)));
    if (t16) {
        void * t17 = gm_l0;
        void * t18 = (void *)(((uint8_t *)t17) + 440);
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
        void * t21 = (void *)(((uint8_t *)t20) + 8);
        gm_t88rcucg1b7uk t22 = gm_l1;
        uint8_t t23 = gm_f_require_integer_66qj2qi_sso7d0d((void *)NULL, cx, NULL, t18, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t23;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t24 = gm_l2;
    F.ret = t24;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_c_union_p1r4eve(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_c_union_p1r4eve F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 150u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    uint8_t gm_l5;
    {
        {
            void * t7 = gm_l0;
            void * t8 = GM_LD(void *, (((uint8_t *)t7) + 384));
            void * t9 = (void *)(((uint8_t *)t8) + 8);
            gm_t88rcucg1b7uk t10 = gm_l1;
            gm_f_kind_jcnt4hm((void *)&gm_l4, t9, GM_CONV(gm_csguankko4lmhd, t10));
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)17ULL));
            if (!t12) {
                goto gm_lb2;
            }
            uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t13;
            void * t14 = gm_l0;
            void * t15 = GM_LD(void *, (((uint8_t *)t14) + 384));
            void * t16 = GM_LD(void *, (((uint8_t *)t15) + 1200));
            uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 1200) + 8));
            uint32_t t18 = gm_l2;
            if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srcsk3h2du2ldnc, 517, 5);
            {
                {
                    uint8_t t19 = GM_LD(uint8_t, (((((uint8_t *)t16) + (uintptr_t)t18 * 208) + 24) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)2ULL));
                    if (!t20) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 517, 5);
            }
gm_lb3:;
            uint8_t t21 = gm_l5;
            gm_l3 = t21;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l3 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t22 = gm_l3;
    F.ret = t22;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_literal_pattern_qio1dmp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_literal_pattern_qio1dmp F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_tibupt4dmcqai gm_l5; /* s */
    uint8_t gm_l6; /* b */
    void * gm_l7; /* operand */
    GM_STACK_CHECK(&F, 2041u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l9;
    gm_tttf9il9dihkp gm_l10;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 384));
    void * t13 = (void *)(((uint8_t *)t12) + 8);
    gm_l4 = t13;
    void * t14 = gm_l1;
    {
        {
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)2ULL));
            if (!t16) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l5), ((((uint8_t *)t14) + 8) + 8), 24);
            }
            gm_t88rcucg1b7uk t17 = gm_l2;
            void * t18 = gm_l4;
            gm_t88rcucg1b7uk t19 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t20 = (!gm_eq9m6mvtmgde(((uint8_t *)&t17), ((uint8_t *)&t19)));
            if (t20) {
                void * t21 = gm_l0;
                gm_tl874t2atnlh3 t22 = gm_l3;
                void * t23 = gm_l0;
                gm_t88rcucg1b7uk t24 = gm_l2;
                gm_b16_8 t25 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t23, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t26;
                GM_ST(gm_b16_8, ((uint8_t *)&t26 + 0), t25);
                gm_b16_8 t27 = gm_f_format_i4872o7((void *)NULL, cx, NULL, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
                gm_b0_1 t29 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t21, t22, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_t88rcucg1b7uk t30 = gm_l2;
                gm_t88rcucg1b7uk t31 = gm_l2;
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                gm_tl874t2atnlh3 t34 = gm_l3;
                gm_t2utdmquh0c0o t35;
                memset(&t35, 0, sizeof t35);
                GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)4ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t35 + 8), t33);
                void * t36 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t31, &t35, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tl874t2atnlh3 t37 = gm_l3;
                gm_tvuahu231phf3 t38;
                memset(&t38, 0, sizeof t38);
                GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)2ULL));
                GM_ST(void *, ((uint8_t *)&t38 + 8), t36);
                void * t39 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t30, &t38, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t39;
                goto gm_fret;
            }
        }
gm_lb2:;
        {
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)3ULL));
            if (!t41) {
                goto gm_lb3;
            }
            uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 8));
            gm_l6 = t42;
            {
                void * t43 = gm_l4;
                gm_t88rcucg1b7uk t44 = gm_l2;
                gm_tlehlk3mrhb8h t45;
                gm_f_kind_jcnt4hm((void *)&t45, t43, GM_CONV(gm_csguankko4lmhd, t44));
                uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&t45) + 0));
                uint8_t t47 = (uint8_t)(!(t46 == ((uint8_t)4ULL)));
                gm_tlehlk3mrhb8h t48;
                memset(&t48, 0, sizeof t48);
                GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)4ULL));
                if (t47) {
                    void * t49 = gm_l0;
                    gm_tl874t2atnlh3 t50 = gm_l3;
                    void * t51 = gm_l0;
                    gm_t88rcucg1b7uk t52 = gm_l2;
                    gm_b16_8 t53 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t51, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t54;
                    GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t53);
                    gm_b16_8 t55 = gm_f_format_eb4sgm9((void *)NULL, cx, NULL, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                    gm_b0_1 t57 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t49, t50, t56);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            {
                gm_t88rcucg1b7uk t58 = gm_l2;
                gm_t88rcucg1b7uk t59 = gm_l2;
                uint8_t t60 = gm_l6;
                gm_tl874t2atnlh3 t61 = gm_l3;
                gm_t2utdmquh0c0o t62;
                memset(&t62, 0, sizeof t62);
                GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)3ULL));
                GM_ST(uint8_t, ((uint8_t *)&t62 + 8), t60);
                void * t63 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t59, &t62, t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tl874t2atnlh3 t64 = gm_l3;
                gm_tvuahu231phf3 t65;
                memset(&t65, 0, sizeof t65);
                GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)2ULL));
                GM_ST(void *, ((uint8_t *)&t65 + 8), t63);
                void * t66 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t58, &t65, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t66;
                goto gm_fret;
            }
        }
gm_lb3:;
        {
            uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)1ULL));
            if (!t68) {
                goto gm_lb4;
            }
            void * t69 = gm_l0;
            gm_tl874t2atnlh3 t70 = gm_l3;
            gm_b16_8 t71;
            GM_ST(void *, (uint8_t *)&t71, (void *)(gm_s6cmbp3c9g09j));
            GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(60));
            gm_b0_1 t72 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t69, t70, t71);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t88rcucg1b7uk t73 = gm_l2;
            gm_tl874t2atnlh3 t74 = gm_l3;
            gm_tvuahu231phf3 t75;
            memset(&t75, 0, sizeof t75);
            GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)0ULL));
            void * t76 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t73, &t75, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t76;
            goto gm_fret;
        }
gm_lb4:;
        {
            uint8_t t77 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)12ULL));
            if (!t78) {
                goto gm_lb5;
            }
            void * t79 = GM_LD(void *, (((((uint8_t *)t14) + 8) + 8) + 8));
            gm_l7 = t79;
            void * t80 = gm_l7;
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, ((((uint8_t *)t80) + 8) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)1ULL));
                    if (!t82) {
                        goto gm_lb7;
                    }
                    gm_l9 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    gm_l9 = ((uint8_t)0);
                    goto gm_lb6;
                }
gm_lb8:;
                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 220, 34);
            }
gm_lb6:;
            uint8_t t83 = gm_l9;
            if (t83) {
                void * t84 = gm_l0;
                gm_tl874t2atnlh3 t85 = gm_l3;
                gm_b16_8 t86;
                GM_ST(void *, (uint8_t *)&t86, (void *)(gm_s6cmbp3c9g09j));
                GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(60));
                gm_b0_1 t87 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t84, t85, t86);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t88rcucg1b7uk t88 = gm_l2;
                gm_tl874t2atnlh3 t89 = gm_l3;
                gm_tvuahu231phf3 t90;
                memset(&t90, 0, sizeof t90);
                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)0ULL));
                void * t91 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t88, &t90, t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t91;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 203, 5);
    }
gm_lb1:;
    void * t92 = gm_l0;
    gm_t88rcucg1b7uk t93 = gm_l2;
    uint8_t t94 = gm_f_integer_pattern_ty_ovv2ftb((void *)NULL, cx, NULL, t92, t93);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t95 = (uint8_t)!t94;
    if (t95) {
        void * t96 = gm_l0;
        gm_tl874t2atnlh3 t97 = gm_l3;
        void * t98 = gm_l0;
        gm_t88rcucg1b7uk t99 = gm_l2;
        gm_b16_8 t100 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t98, t99);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t101;
        GM_ST(gm_b16_8, ((uint8_t *)&t101 + 0), t100);
        gm_b16_8 t102 = gm_f_format_lcm4k53((void *)NULL, cx, NULL, t101);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)&t102));
        gm_b0_1 t104 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t96, t97, t103);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t105 = gm_l2;
        gm_tl874t2atnlh3 t106 = gm_l3;
        gm_tvuahu231phf3 t107;
        memset(&t107, 0, sizeof t107);
        GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)0ULL));
        void * t108 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t105, &t107, t106);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t108;
        goto gm_fret;
    }
    {
        void * t109 = gm_l0;
        void * t110 = gm_l1;
        gm_t88rcucg1b7uk t111 = gm_l2;
        gm_f_pattern_int_pp4f5ak((void *)&gm_l10, (void *)NULL, cx, NULL, t109, t110, t111);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t112 = (uint8_t)((((uint8_t *)&gm_l10))[48] != 0);
    if (t112) {
        memmove(((uint8_t *)&F.l8), ((uint8_t *)&gm_l10), 48);
    } else {
        gm_t88rcucg1b7uk t113 = gm_l2;
        gm_tl874t2atnlh3 t114 = gm_l3;
        gm_tvuahu231phf3 t115;
        memset(&t115, 0, sizeof t115);
        GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)0ULL));
        void * t116 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t113, &t115, t114);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t116;
        goto gm_fret;
    }
    {
        gm_t88rcucg1b7uk t117 = gm_l2;
        gm_t88rcucg1b7uk t118 = gm_l2;
        gm_tbil905j7kv47 t119 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l8));
        gm_tl874t2atnlh3 t120 = gm_l3;
        gm_t2utdmquh0c0o t121;
        GM_ST(uint8_t, (uint8_t *)&t121 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t121 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t121 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t121 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t121 + 8), t119);
        void * t122 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t118, &t121, t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t123 = gm_l3;
        gm_tvuahu231phf3 t124;
        memset(&t124, 0, sizeof t124);
        GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t124 + 8), t122);
        void * t125 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t117, &t124, t123);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t125;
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
__attribute__((aligned(4))) void * gm_f_literal_pattern_qio1dmp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_literal_pattern_qio1dmp F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_tibupt4dmcqai gm_l5; /* s */
    uint8_t gm_l6; /* b */
    void * gm_l7; /* operand */
    GM_STACK_CHECK(&F, 2041u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l9;
    gm_tttf9il9dihkp gm_l10;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 384));
    void * t13 = (void *)(((uint8_t *)t12) + 8);
    gm_l4 = t13;
    void * t14 = gm_l1;
    {
        {
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)2ULL));
            if (!t16) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l5), ((((uint8_t *)t14) + 8) + 8), 24);
            }
            gm_t88rcucg1b7uk t17 = gm_l2;
            void * t18 = gm_l4;
            gm_t88rcucg1b7uk t19 = gm_f_string_ty_j74ff0o_sso7d0d((void *)NULL, cx, NULL, t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t20 = (!gm_eq9m6mvtmgde(((uint8_t *)&t17), ((uint8_t *)&t19)));
            if (t20) {
                void * t21 = gm_l0;
                gm_tl874t2atnlh3 t22 = gm_l3;
                void * t23 = gm_l0;
                gm_t88rcucg1b7uk t24 = gm_l2;
                gm_b16_8 t25 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t23, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t26;
                GM_ST(gm_b16_8, ((uint8_t *)&t26 + 0), t25);
                gm_b16_8 t27 = gm_f_format_i4872o7_sso7d0d((void *)NULL, cx, NULL, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
                gm_b0_1 t29 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t21, t22, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_t88rcucg1b7uk t30 = gm_l2;
                gm_t88rcucg1b7uk t31 = gm_l2;
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                gm_tl874t2atnlh3 t34 = gm_l3;
                gm_t2utdmquh0c0o t35;
                memset(&t35, 0, sizeof t35);
                GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)4ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t35 + 8), t33);
                void * t36 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t31, &t35, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tl874t2atnlh3 t37 = gm_l3;
                gm_tvuahu231phf3 t38;
                memset(&t38, 0, sizeof t38);
                GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)2ULL));
                GM_ST(void *, ((uint8_t *)&t38 + 8), t36);
                void * t39 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t30, &t38, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t39;
                goto gm_fret;
            }
        }
gm_lb2:;
        {
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)3ULL));
            if (!t41) {
                goto gm_lb3;
            }
            uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 8));
            gm_l6 = t42;
            {
                void * t43 = gm_l4;
                gm_t88rcucg1b7uk t44 = gm_l2;
                gm_tlehlk3mrhb8h t45;
                gm_f_kind_jcnt4hm((void *)&t45, t43, GM_CONV(gm_csguankko4lmhd, t44));
                uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&t45) + 0));
                uint8_t t47 = (uint8_t)(!(t46 == ((uint8_t)4ULL)));
                gm_tlehlk3mrhb8h t48;
                memset(&t48, 0, sizeof t48);
                GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)4ULL));
                if (t47) {
                    void * t49 = gm_l0;
                    gm_tl874t2atnlh3 t50 = gm_l3;
                    void * t51 = gm_l0;
                    gm_t88rcucg1b7uk t52 = gm_l2;
                    gm_b16_8 t53 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t51, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t54;
                    GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t53);
                    gm_b16_8 t55 = gm_f_format_eb4sgm9_sso7d0d((void *)NULL, cx, NULL, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                    gm_b0_1 t57 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t49, t50, t56);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            {
                gm_t88rcucg1b7uk t58 = gm_l2;
                gm_t88rcucg1b7uk t59 = gm_l2;
                uint8_t t60 = gm_l6;
                gm_tl874t2atnlh3 t61 = gm_l3;
                gm_t2utdmquh0c0o t62;
                memset(&t62, 0, sizeof t62);
                GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)3ULL));
                GM_ST(uint8_t, ((uint8_t *)&t62 + 8), t60);
                void * t63 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t59, &t62, t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tl874t2atnlh3 t64 = gm_l3;
                gm_tvuahu231phf3 t65;
                memset(&t65, 0, sizeof t65);
                GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)2ULL));
                GM_ST(void *, ((uint8_t *)&t65 + 8), t63);
                void * t66 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t58, &t65, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t66;
                goto gm_fret;
            }
        }
gm_lb3:;
        {
            uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)1ULL));
            if (!t68) {
                goto gm_lb4;
            }
            void * t69 = gm_l0;
            gm_tl874t2atnlh3 t70 = gm_l3;
            gm_b16_8 t71;
            GM_ST(void *, (uint8_t *)&t71, (void *)(gm_s6cmbp3c9g09j));
            GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(60));
            gm_b0_1 t72 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t69, t70, t71);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t88rcucg1b7uk t73 = gm_l2;
            gm_tl874t2atnlh3 t74 = gm_l3;
            gm_tvuahu231phf3 t75;
            memset(&t75, 0, sizeof t75);
            GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)0ULL));
            void * t76 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t73, &t75, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t76;
            goto gm_fret;
        }
gm_lb4:;
        {
            uint8_t t77 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)12ULL));
            if (!t78) {
                goto gm_lb5;
            }
            void * t79 = GM_LD(void *, (((((uint8_t *)t14) + 8) + 8) + 8));
            gm_l7 = t79;
            void * t80 = gm_l7;
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, ((((uint8_t *)t80) + 8) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)1ULL));
                    if (!t82) {
                        goto gm_lb7;
                    }
                    gm_l9 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    gm_l9 = ((uint8_t)0);
                    goto gm_lb6;
                }
gm_lb8:;
                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 220, 34);
            }
gm_lb6:;
            uint8_t t83 = gm_l9;
            if (t83) {
                void * t84 = gm_l0;
                gm_tl874t2atnlh3 t85 = gm_l3;
                gm_b16_8 t86;
                GM_ST(void *, (uint8_t *)&t86, (void *)(gm_s6cmbp3c9g09j));
                GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(60));
                gm_b0_1 t87 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t84, t85, t86);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t88rcucg1b7uk t88 = gm_l2;
                gm_tl874t2atnlh3 t89 = gm_l3;
                gm_tvuahu231phf3 t90;
                memset(&t90, 0, sizeof t90);
                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)0ULL));
                void * t91 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t88, &t90, t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t91;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 203, 5);
    }
gm_lb1:;
    void * t92 = gm_l0;
    gm_t88rcucg1b7uk t93 = gm_l2;
    uint8_t t94 = gm_f_integer_pattern_ty_ovv2ftb_sso7d0d((void *)NULL, cx, NULL, t92, t93);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t95 = (uint8_t)!t94;
    if (t95) {
        void * t96 = gm_l0;
        gm_tl874t2atnlh3 t97 = gm_l3;
        void * t98 = gm_l0;
        gm_t88rcucg1b7uk t99 = gm_l2;
        gm_b16_8 t100 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t98, t99);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t101;
        GM_ST(gm_b16_8, ((uint8_t *)&t101 + 0), t100);
        gm_b16_8 t102 = gm_f_format_lcm4k53_sso7d0d((void *)NULL, cx, NULL, t101);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)&t102));
        gm_b0_1 t104 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t96, t97, t103);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t105 = gm_l2;
        gm_tl874t2atnlh3 t106 = gm_l3;
        gm_tvuahu231phf3 t107;
        memset(&t107, 0, sizeof t107);
        GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)0ULL));
        void * t108 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t105, &t107, t106);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t108;
        goto gm_fret;
    }
    {
        void * t109 = gm_l0;
        void * t110 = gm_l1;
        gm_t88rcucg1b7uk t111 = gm_l2;
        gm_f_pattern_int_pp4f5ak_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t109, t110, t111);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t112 = (uint8_t)((((uint8_t *)&gm_l10))[48] != 0);
    if (t112) {
        memmove(((uint8_t *)&F.l8), ((uint8_t *)&gm_l10), 48);
    } else {
        gm_t88rcucg1b7uk t113 = gm_l2;
        gm_tl874t2atnlh3 t114 = gm_l3;
        gm_tvuahu231phf3 t115;
        memset(&t115, 0, sizeof t115);
        GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)0ULL));
        void * t116 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t113, &t115, t114);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t116;
        goto gm_fret;
    }
    {
        gm_t88rcucg1b7uk t117 = gm_l2;
        gm_t88rcucg1b7uk t118 = gm_l2;
        gm_tbil905j7kv47 t119 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l8));
        gm_tl874t2atnlh3 t120 = gm_l3;
        gm_t2utdmquh0c0o t121;
        GM_ST(uint8_t, (uint8_t *)&t121 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t121 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t121 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t121 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t121 + 8), t119);
        void * t122 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t118, &t121, t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t123 = gm_l3;
        gm_tvuahu231phf3 t124;
        memset(&t124, 0, sizeof t124);
        GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t124 + 8), t122);
        void * t125 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t117, &t124, t123);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t125;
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
inline __attribute__((aligned(4))) uint8_t gm_f_names_constant_m4v5hk8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_names_constant_m4v5hk8 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    uint64_t gm_l3; /* d */
    gm_t88rcucg1b7uk gm_l4; /* t */
    void * gm_l5; /* tys */
    GM_STACK_CHECK(&F, 671u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tj1k2redtkk85 gm_l6;
    uint8_t gm_l7;
    gm_tf5srh4mp4b3i gm_l8;
    uint8_t gm_l9;
    gm_t6c63nqn0p47o gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    gm_tdlpv0q69lov1 gm_l15;
    {
        {
            {
                void * t14 = gm_l0;
                gm_b16_8 t15 = gm_l1;
                gm_f_lookup_local_6f38t7p((void *)&gm_l6, t14, t15);
            }
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l6))[112] != 0);
            if (!t16) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l6), 112);
            }
            {
                {
                    uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t18 = (uint8_t)(t17 == ((uint8_t)1ULL));
                    if (!t18) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 189, 44);
            }
gm_lb3:;
            uint8_t t19 = gm_l7;
            F.ret = t19;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 392));
    gm_b16_8 t24 = gm_l1;
    gm_tf5srh4mp4b3i t25 = gm_f_lookup_module_name_cukfp7t((void *)NULL, cx, NULL, t21, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t25;
    uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
    if (t26) {
        uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
        gm_l3 = t27;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 384));
    uint64_t t30 = gm_l3;
    gm_f_resolve_decl_pus042v((void *)&gm_l10, (void *)NULL, cx, NULL, t29, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)9ULL));
            if (!t32) {
                goto gm_lb7;
            }
            gm_l9 = ((uint8_t)1);
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)8ULL));
            if (!t34) {
                goto gm_lb8;
            }
            gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l10) + 8));
            gm_l4 = t35;
            void * t36 = gm_l0;
            void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
            void * t38 = (void *)(((uint8_t *)t37) + 8);
            gm_l5 = t38;
            void * t39 = gm_l5;
            gm_t88rcucg1b7uk t40 = gm_l4;
            uint8_t t41 = gm_f_is_integer_8d4f9ek(t39, GM_CONV(gm_csguankko4lmhd, t40));
            if (t41) {
                gm_l13 = ((uint8_t)1);
            } else {
                void * t42 = gm_l5;
                gm_t88rcucg1b7uk t43 = gm_l4;
                gm_tlehlk3mrhb8h t44;
                gm_f_kind_jcnt4hm((void *)&t44, t42, GM_CONV(gm_csguankko4lmhd, t43));
                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&t44) + 0));
                uint8_t t46 = (uint8_t)((t45 == ((uint8_t)4ULL)));
                gm_tlehlk3mrhb8h t47;
                memset(&t47, 0, sizeof t47);
                GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)4ULL));
                gm_l13 = t46;
            }
            uint8_t t48 = gm_l13;
            if (t48) {
                gm_l12 = ((uint8_t)1);
            } else {
                gm_t88rcucg1b7uk t49 = gm_l4;
                void * t50 = gm_l5;
                gm_t88rcucg1b7uk t51 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t52 = (gm_eq9m6mvtmgde(((uint8_t *)&t49), ((uint8_t *)&t51)));
                gm_l12 = t52;
            }
            uint8_t t53 = gm_l12;
            if (t53) {
                gm_l11 = ((uint8_t)1);
            } else {
                void * t54 = gm_l0;
                void * t55 = GM_LD(void *, (((uint8_t *)t54) + 384));
                gm_t88rcucg1b7uk t56 = gm_l4;
                gm_f_union_variants_a7khaqp((void *)&gm_l15, t55, GM_CONV(gm_csguankko4lmhd, t56));
                {
                    {
                        uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l15))[24] != 0);
                        if (t57) {
                            goto gm_lb10;
                        }
                        gm_l14 = ((uint8_t)0);
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        gm_l14 = ((uint8_t)1);
                        goto gm_lb9;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 195, 82);
                }
gm_lb9:;
                uint8_t t58 = gm_l14;
                gm_l11 = t58;
            }
            uint8_t t59 = gm_l11;
            gm_l9 = t59;
            goto gm_lb6;
        }
gm_lb8:;
        {
            gm_l9 = ((uint8_t)0);
            goto gm_lb6;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 191, 5);
    }
gm_lb6:;
    uint8_t t60 = gm_l9;
    F.ret = t60;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_names_constant_m4v5hk8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_names_constant_m4v5hk8 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    uint64_t gm_l3; /* d */
    gm_t88rcucg1b7uk gm_l4; /* t */
    void * gm_l5; /* tys */
    GM_STACK_CHECK(&F, 671u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tj1k2redtkk85 gm_l6;
    uint8_t gm_l7;
    gm_tf5srh4mp4b3i gm_l8;
    uint8_t gm_l9;
    gm_t6c63nqn0p47o gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    gm_tdlpv0q69lov1 gm_l15;
    {
        {
            {
                void * t14 = gm_l0;
                gm_b16_8 t15 = gm_l1;
                gm_f_lookup_local_6f38t7p((void *)&gm_l6, t14, t15);
            }
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l6))[112] != 0);
            if (!t16) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l6), 112);
            }
            {
                {
                    uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t18 = (uint8_t)(t17 == ((uint8_t)1ULL));
                    if (!t18) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 189, 44);
            }
gm_lb3:;
            uint8_t t19 = gm_l7;
            F.ret = t19;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 392));
    gm_b16_8 t24 = gm_l1;
    gm_tf5srh4mp4b3i t25 = gm_f_lookup_module_name_cukfp7t_sso7d0d((void *)NULL, cx, NULL, t21, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t25;
    uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
    if (t26) {
        uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
        gm_l3 = t27;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 384));
    uint64_t t30 = gm_l3;
    gm_f_resolve_decl_pus042v_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t29, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)9ULL));
            if (!t32) {
                goto gm_lb7;
            }
            gm_l9 = ((uint8_t)1);
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)8ULL));
            if (!t34) {
                goto gm_lb8;
            }
            gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l10) + 8));
            gm_l4 = t35;
            void * t36 = gm_l0;
            void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
            void * t38 = (void *)(((uint8_t *)t37) + 8);
            gm_l5 = t38;
            void * t39 = gm_l5;
            gm_t88rcucg1b7uk t40 = gm_l4;
            uint8_t t41 = gm_f_is_integer_8d4f9ek(t39, GM_CONV(gm_csguankko4lmhd, t40));
            if (t41) {
                gm_l13 = ((uint8_t)1);
            } else {
                void * t42 = gm_l5;
                gm_t88rcucg1b7uk t43 = gm_l4;
                gm_tlehlk3mrhb8h t44;
                gm_f_kind_jcnt4hm((void *)&t44, t42, GM_CONV(gm_csguankko4lmhd, t43));
                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&t44) + 0));
                uint8_t t46 = (uint8_t)((t45 == ((uint8_t)4ULL)));
                gm_tlehlk3mrhb8h t47;
                memset(&t47, 0, sizeof t47);
                GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)4ULL));
                gm_l13 = t46;
            }
            uint8_t t48 = gm_l13;
            if (t48) {
                gm_l12 = ((uint8_t)1);
            } else {
                gm_t88rcucg1b7uk t49 = gm_l4;
                void * t50 = gm_l5;
                gm_t88rcucg1b7uk t51 = gm_f_string_ty_j74ff0o_sso7d0d((void *)NULL, cx, NULL, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t52 = (gm_eq9m6mvtmgde(((uint8_t *)&t49), ((uint8_t *)&t51)));
                gm_l12 = t52;
            }
            uint8_t t53 = gm_l12;
            if (t53) {
                gm_l11 = ((uint8_t)1);
            } else {
                void * t54 = gm_l0;
                void * t55 = GM_LD(void *, (((uint8_t *)t54) + 384));
                gm_t88rcucg1b7uk t56 = gm_l4;
                gm_f_union_variants_a7khaqp((void *)&gm_l15, t55, GM_CONV(gm_csguankko4lmhd, t56));
                {
                    {
                        uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l15))[24] != 0);
                        if (t57) {
                            goto gm_lb10;
                        }
                        gm_l14 = ((uint8_t)0);
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        gm_l14 = ((uint8_t)1);
                        goto gm_lb9;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 195, 82);
                }
gm_lb9:;
                uint8_t t58 = gm_l14;
                gm_l11 = t58;
            }
            uint8_t t59 = gm_l11;
            gm_l9 = t59;
            goto gm_lb6;
        }
gm_lb8:;
        {
            gm_l9 = ((uint8_t)0);
            goto gm_lb6;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 191, 5);
    }
gm_lb6:;
    uint8_t t60 = gm_l9;
    F.ret = t60;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_path_pattern_l6sl3lm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_t9qkh0rsooc8d a4, void * a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_path_pattern_l6sl3lm F;
    void * gm_l0; /* cx */
    void * gm_l1; /* path */
    gm_th2lqbo77pvsc gm_l2; /* args */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    gm_t9qkh0rsooc8d gm_l4; /* ctx */
    void * gm_l5; /* binds */
    gm_tl874t2atnlh3 gm_l6; /* span */
    void * gm_l7; /* wild */
    gm_t08olq97rscn3 gm_l8; /* n */
    void * gm_l9; /* base */
    gm_t08olq97rscn3 gm_l10; /* name */
    gm_t88rcucg1b7uk gm_l11; /* t */
    void * gm_l12; /* v */
    gm_t88rcucg1b7uk gm_l13; /* t */
    gm_t08olq97rscn3 gm_l15; /* id */
    gm_t88rcucg1b7uk gm_l16; /* t */
    GM_STACK_CHECK(&F, 1804u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    void * gm_l17;
    gm_tkn42u7na3t81 gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_tf5srh4mp4b3i gm_l21;
    void * gm_l22;
    uint8_t gm_l23;
    gm_tkn42u7na3t81 gm_l24;
    uint8_t gm_l25;
    gm_th2lqbo77pvsc gm_l26;
    uint8_t gm_l27;
    gm_tj1k2redtkk85 gm_l28;
    gm_tkn42u7na3t81 gm_l29;
    {
        gm_t88rcucg1b7uk t31 = gm_l3;
        gm_tl874t2atnlh3 t32 = gm_l6;
        gm_tvuahu231phf3 t33;
        memset(&t33, 0, sizeof t33);
        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)0ULL));
        void * t34 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t31, &t33, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t34;
        void * t35 = gm_l1;
        {
            {
                {
                    uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t37 = (uint8_t)(t36 == ((uint8_t)8ULL));
                    if (!t37) {
                        goto gm_lb2;
                    }
                    {
                        memmove(((uint8_t *)&gm_l8), ((((uint8_t *)t35) + 8) + 8), 32);
                    }
                    {
                        void * t38 = gm_l0;
                        gm_t88rcucg1b7uk t39 = gm_l3;
                        gm_t88rcucg1b7uk t40 = gm_l3;
                        gm_t9qkh0rsooc8d t41 = gm_l4;
                        void * t42 = gm_l5;
                        gm_tl874t2atnlh3 t43 = gm_l6;
                        void * t44 = gm_f_variant_pattern_8aa0fg2((void *)NULL, cx, NULL, t38, t39, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l8)), &(*(gm_th2lqbo77pvsc *)((uint8_t *)a2)), t40, t41, t42, t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t44;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t45 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t46 = (uint8_t)(t45 == ((uint8_t)21ULL));
                    if (!t46) {
                        goto gm_lb3;
                    }
                    void * t47 = GM_LD(void *, ((((uint8_t *)t35) + 8) + 8));
                    gm_l9 = t47;
                    {
                        memmove(((uint8_t *)&gm_l10), (((((uint8_t *)t35) + 8) + 8) + 8), 32);
                    }
                    {
                        {
                            void * t48 = gm_l0;
                            void * t49 = gm_l9;
                            gm_tkn42u7na3t81 t50 = gm_f_type_of_name_oqtujpn((void *)NULL, cx, NULL, t48, t49);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t50;
                            uint8_t t51 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                            if (!t51) {
                                goto gm_lb5;
                            }
                            gm_t88rcucg1b7uk t52 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l18));
                            gm_l11 = t52;
                            gm_t88rcucg1b7uk t53 = gm_l11;
                            gm_t88rcucg1b7uk t54 = gm_l3;
                            uint8_t t55 = (!gm_eq9m6mvtmgde(((uint8_t *)&t53), ((uint8_t *)&t54)));
                            if (t55) {
                                void * t56 = gm_l0;
                                gm_tl874t2atnlh3 t57 = gm_l6;
                                void * t58 = gm_l0;
                                gm_t88rcucg1b7uk t59 = gm_l11;
                                gm_b16_8 t60 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t58, t59);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t61 = gm_l0;
                                gm_t88rcucg1b7uk t62 = gm_l3;
                                gm_b16_8 t63 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t61, t62);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t64;
                                GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t60);
                                GM_ST(gm_b16_8, ((uint8_t *)&t64 + 16), t63);
                                gm_b16_8 t65 = gm_f_format_81ifu7p((void *)NULL, cx, NULL, &t64);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                                gm_b0_1 t67 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t56, t57, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t68 = gm_l7;
                                F.ret = t68;
                                goto gm_fret;
                            }
                            {
                                void * t69 = gm_l0;
                                gm_t88rcucg1b7uk t70 = gm_l11;
                                gm_t88rcucg1b7uk t71 = gm_l3;
                                gm_t9qkh0rsooc8d t72 = gm_l4;
                                void * t73 = gm_l5;
                                gm_tl874t2atnlh3 t74 = gm_l6;
                                void * t75 = gm_f_variant_pattern_8aa0fg2((void *)NULL, cx, NULL, t69, t70, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l10)), &(*(gm_th2lqbo77pvsc *)((uint8_t *)a2)), t71, t72, t73, t74);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t75;
                                goto gm_fret;
                            }
                        }
gm_lb5:;
                    }
gm_lb4:;
                    {
                        {
                            {
                                {
                                    uint8_t t76 = (uint8_t)((((uint8_t *)a2))[16] != 0);
                                    if (t76) {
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
                                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 413, 16);
                            }
gm_lb8:;
                            uint8_t t77 = gm_l19;
                            if (!t77) {
                                goto gm_lb7;
                            }
                            void * t78 = gm_l0;
                            void * t79 = gm_l9;
                            gm_tf5srh4mp4b3i t80 = gm_f_module_of_n0d5f6n((void *)NULL, cx, NULL, t78, t79);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l21 = t80;
                            {
                                {
                                    uint8_t t81 = (uint8_t)((((uint8_t *)&gm_l21))[8] != 0);
                                    if (t81) {
                                        goto gm_lb12;
                                    }
                                    gm_l20 = ((uint8_t)0);
                                    goto gm_lb11;
                                }
gm_lb12:;
                                {
                                    gm_l20 = ((uint8_t)1);
                                    goto gm_lb11;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 413, 33);
                            }
gm_lb11:;
                            uint8_t t82 = gm_l20;
                            if (!t82) {
                                goto gm_lb7;
                            }
                            void * t83 = gm_l0;
                            void * t84 = gm_l1;
                            gm_t88rcucg1b7uk t85 = gm_l3;
                            void * t86 = gm_f_const_pattern_value_kf1he7o((void *)NULL, cx, NULL, t83, t84, t85);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l22 = t86;
                            uint8_t t87 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l22)) != 0);
                            if (t87) {
                                void * t88 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                gm_l12 = t88;
                            } else {
                                void * t89 = gm_l7;
                                F.ret = t89;
                                goto gm_fret;
                            }
                            gm_t88rcucg1b7uk t90 = gm_l3;
                            void * t91 = gm_l12;
                            gm_tl874t2atnlh3 t92 = gm_l6;
                            gm_tvuahu231phf3 t93;
                            memset(&t93, 0, sizeof t93);
                            GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)2ULL));
                            GM_ST(void *, ((uint8_t *)&t93 + 8), t91);
                            void * t94 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t90, &t93, t92);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t94;
                            goto gm_fret;
                        }
gm_lb7:;
                    }
gm_lb6:;
                    {
                        {
                            uint8_t t95 = (uint8_t)((((uint8_t *)a2))[16] != 0);
                            if (t95) {
                                goto gm_lb15;
                            }
                            gm_l23 = ((uint8_t)0);
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            gm_l23 = ((uint8_t)1);
                            goto gm_lb14;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 418, 16);
                    }
gm_lb14:;
                    uint8_t t96 = gm_l23;
                    if (t96) {
                        {
                            {
                                void * t97 = gm_l0;
                                void * t98 = gm_l1;
                                gm_tkn42u7na3t81 t99 = gm_f_type_of_name_oqtujpn((void *)NULL, cx, NULL, t97, t98);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l24 = t99;
                                uint8_t t100 = (uint8_t)((((uint8_t *)&gm_l24))[4] != 0);
                                if (!t100) {
                                    goto gm_lb18;
                                }
                                gm_t88rcucg1b7uk t101 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l24));
                                gm_l13 = t101;
                                {
                                    void * t102 = gm_l0;
                                    void * t103 = GM_LD(void *, (((uint8_t *)t102) + 384));
                                    gm_t88rcucg1b7uk t104 = gm_l13;
                                    gm_f_struct_fields_chqu3it((void *)&gm_l26, t103, GM_CONV(gm_csguankko4lmhd, t104));
                                }
                                {
                                    {
                                        uint8_t t105 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
                                        if (t105) {
                                            goto gm_lb20;
                                        }
                                        gm_l25 = ((uint8_t)0);
                                        goto gm_lb19;
                                    }
gm_lb20:;
                                    {
                                        gm_l25 = ((uint8_t)1);
                                        goto gm_lb19;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 419, 51);
                                }
gm_lb19:;
                                uint8_t t106 = gm_l25;
                                if (!t106) {
                                    goto gm_lb18;
                                }
                                {
                                    void * t107 = gm_l0;
                                    void * t108 = gm_l1;
                                    gm_t88rcucg1b7uk t109 = gm_l13;
                                    gm_tkn42u7na3t81 t110;
                                    GM_ST(uint8_t, (uint8_t *)&t110 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t110 + 6, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t110), t109);
                                    ((uint8_t *)&t110)[4] = 1;
                                    gm_t88rcucg1b7uk t111 = gm_l3;
                                    gm_t9qkh0rsooc8d t112 = gm_l4;
                                    void * t113 = gm_l5;
                                    gm_tl874t2atnlh3 t114 = gm_l6;
                                    void * t115 = gm_f_struct_pattern_4ln2pok((void *)NULL, cx, NULL, t107, t108, t110, &(*(gm_th2lqbo77pvsc *)((uint8_t *)a2)), t111, t112, t113, t114);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t115;
                                    goto gm_fret;
                                }
                            }
gm_lb18:;
                        }
gm_lb17:;
                    }
                    {
                        void * t116 = gm_l1;
                        gm_tl874t2atnlh3 t117 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t116) + 80));
                        gm_b16_8 t118;
                        GM_ST(void *, (uint8_t *)&t118, (void *)(gm_spr58rf5jem6i));
                        GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(57));
                        gm_t4gut2c9fj1kt t119;
                        gm_f_error_s6hn871((void *)&t119, (void *)NULL, cx, NULL, t117, t118);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l14 = t119;
                    }
                    {
                        {
                            {
                                void * t120 = gm_l9;
                                uint8_t t121 = GM_LD(uint8_t, ((((uint8_t *)t120) + 8) + 0));
                                uint8_t t122 = (uint8_t)(t121 == ((uint8_t)6ULL));
                                if (!t122) {
                                    goto gm_lb23;
                                }
                                memmove(((uint8_t *)&gm_l15), ((((uint8_t *)t120) + 8) + 8), 32);
                            }
                            {
                                void * t123 = gm_l0;
                                gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l15));
                                gm_f_lookup_local_6f38t7p((void *)&gm_l28, t123, t124);
                            }
                            {
                                {
                                    uint8_t t125 = (uint8_t)((((uint8_t *)&gm_l28))[112] != 0);
                                    if (t125) {
                                        goto gm_lb25;
                                    }
                                    gm_l27 = ((uint8_t)0);
                                    goto gm_lb24;
                                }
gm_lb25:;
                                {
                                    gm_l27 = ((uint8_t)1);
                                    goto gm_lb24;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 426, 43);
                            }
gm_lb24:;
                            uint8_t t126 = gm_l27;
                            if (!t126) {
                                goto gm_lb23;
                            }
                            void * t127 = (void *)((uint8_t *)&F.l14);
                            gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l15));
                            gm_tnpifv20irnph t129;
                            GM_ST(gm_b16_8, ((uint8_t *)&t129 + 0), t128);
                            gm_b16_8 t130 = gm_f_format_qc7md97((void *)NULL, cx, NULL, t129);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&t130));
                            gm_b0_1 t132 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t127, t131);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                    }
gm_lb22:;
                    {
                        void * t133 = gm_l0;
                        void * t134 = GM_LD(void *, (((uint8_t *)t133) + 384));
                        gm_b0_1 t135 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t134, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l14)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t136 = gm_l7;
                    gm_l17 = t136;
                    goto gm_lb1;
                }
gm_lb3:;
            }
            {
                {
                    uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t138 = (uint8_t)(t137 == ((uint8_t)6ULL));
                    if (!t138) {
                        goto gm_lb27;
                    }
                    void * t139 = gm_l0;
                    void * t140 = gm_l1;
                    void * t141 = gm_l0;
                    void * t142 = gm_l1;
                    gm_tkn42u7na3t81 t143 = gm_f_type_of_name_oqtujpn((void *)NULL, cx, NULL, t141, t142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t88rcucg1b7uk t144 = gm_l3;
                    gm_t9qkh0rsooc8d t145 = gm_l4;
                    void * t146 = gm_l5;
                    gm_tl874t2atnlh3 t147 = gm_l6;
                    void * t148 = gm_f_struct_pattern_4ln2pok((void *)NULL, cx, NULL, t139, t140, t143, &(*(gm_th2lqbo77pvsc *)((uint8_t *)a2)), t144, t145, t146, t147);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l17 = t148;
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    uint8_t t149 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t150 = (uint8_t)(t149 == ((uint8_t)18ULL));
                    if (!t150) {
                        goto gm_lb28;
                    }
                    void * t151 = gm_l0;
                    void * t152 = gm_l1;
                    gm_t88rcucg1b7uk t153 = gm_f_resolve_ty_uk6c1lp((void *)NULL, cx, NULL, t151, t152);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l16 = t153;
                    void * t154 = gm_l0;
                    void * t155 = gm_l1;
                    void * t156 = gm_l0;
                    void * t157 = GM_LD(void *, (((uint8_t *)t156) + 384));
                    void * t158 = (void *)(((uint8_t *)t157) + 8);
                    gm_t88rcucg1b7uk t159 = gm_l16;
                    uint8_t t160 = gm_f_is_error_8k27gd1(t158, GM_CONV(gm_csguankko4lmhd, t159));
                    if (t160) {
                        gm_tkn42u7na3t81 t161;
                        memset(&t161, 0, sizeof t161);
                        gm_l29 = t161;
                    } else {
                        gm_t88rcucg1b7uk t162 = gm_l16;
                        gm_tkn42u7na3t81 t163;
                        GM_ST(uint8_t, (uint8_t *)&t163 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t163 + 6, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t163), t162);
                        ((uint8_t *)&t163)[4] = 1;
                        gm_l29 = t163;
                    }
                    gm_tkn42u7na3t81 t164 = gm_l29;
                    gm_t88rcucg1b7uk t165 = gm_l3;
                    gm_t9qkh0rsooc8d t166 = gm_l4;
                    void * t167 = gm_l5;
                    gm_tl874t2atnlh3 t168 = gm_l6;
                    void * t169 = gm_f_struct_pattern_4ln2pok((void *)NULL, cx, NULL, t154, t155, t164, &(*(gm_th2lqbo77pvsc *)((uint8_t *)a2)), t165, t166, t167, t168);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l17 = t169;
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    void * t170 = gm_l0;
                    void * t171 = gm_l1;
                    gm_tl874t2atnlh3 t172 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t171) + 80));
                    gm_b16_8 t173;
                    GM_ST(void *, (uint8_t *)&t173, (void *)(gm_sd7guj32ltqh8));
                    GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(46));
                    gm_b0_1 t174 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t170, t172, t173);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t175 = gm_l7;
                    gm_l17 = t175;
                    goto gm_lb1;
                }
gm_lb29:;
                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 402, 5);
            }
        }
gm_lb1:;
    }
    {
        void * t176 = gm_l17;
        F.ret = t176;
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
__attribute__((aligned(4))) void * gm_f_path_pattern_l6sl3lm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_t9qkh0rsooc8d a4, void * a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_path_pattern_l6sl3lm F;
    void * gm_l0; /* cx */
    void * gm_l1; /* path */
    gm_th2lqbo77pvsc gm_l2; /* args */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    gm_t9qkh0rsooc8d gm_l4; /* ctx */
    void * gm_l5; /* binds */
    gm_tl874t2atnlh3 gm_l6; /* span */
    void * gm_l7; /* wild */
    gm_t08olq97rscn3 gm_l8; /* n */
    void * gm_l9; /* base */
    gm_t08olq97rscn3 gm_l10; /* name */
    gm_t88rcucg1b7uk gm_l11; /* t */
    void * gm_l12; /* v */
    gm_t88rcucg1b7uk gm_l13; /* t */
    gm_t08olq97rscn3 gm_l15; /* id */
    gm_t88rcucg1b7uk gm_l16; /* t */
    GM_STACK_CHECK(&F, 1804u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    void * gm_l17;
    gm_tkn42u7na3t81 gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_tf5srh4mp4b3i gm_l21;
    void * gm_l22;
    uint8_t gm_l23;
    gm_tkn42u7na3t81 gm_l24;
    uint8_t gm_l25;
    gm_th2lqbo77pvsc gm_l26;
    uint8_t gm_l27;
    gm_tj1k2redtkk85 gm_l28;
    gm_tkn42u7na3t81 gm_l29;
    {
        gm_t88rcucg1b7uk t31 = gm_l3;
        gm_tl874t2atnlh3 t32 = gm_l6;
        gm_tvuahu231phf3 t33;
        memset(&t33, 0, sizeof t33);
        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)0ULL));
        void * t34 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t31, &t33, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t34;
        void * t35 = gm_l1;
        {
            {
                {
                    uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t37 = (uint8_t)(t36 == ((uint8_t)8ULL));
                    if (!t37) {
                        goto gm_lb2;
                    }
                    {
                        memmove(((uint8_t *)&gm_l8), ((((uint8_t *)t35) + 8) + 8), 32);
                    }
                    {
                        void * t38 = gm_l0;
                        gm_t88rcucg1b7uk t39 = gm_l3;
                        gm_t88rcucg1b7uk t40 = gm_l3;
                        gm_t9qkh0rsooc8d t41 = gm_l4;
                        void * t42 = gm_l5;
                        gm_tl874t2atnlh3 t43 = gm_l6;
                        void * t44 = gm_f_variant_pattern_8aa0fg2_sso7d0d((void *)NULL, cx, NULL, t38, t39, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l8)), &(*(gm_th2lqbo77pvsc *)((uint8_t *)a2)), t40, t41, t42, t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t44;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t45 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t46 = (uint8_t)(t45 == ((uint8_t)21ULL));
                    if (!t46) {
                        goto gm_lb3;
                    }
                    void * t47 = GM_LD(void *, ((((uint8_t *)t35) + 8) + 8));
                    gm_l9 = t47;
                    {
                        memmove(((uint8_t *)&gm_l10), (((((uint8_t *)t35) + 8) + 8) + 8), 32);
                    }
                    {
                        {
                            void * t48 = gm_l0;
                            void * t49 = gm_l9;
                            gm_tkn42u7na3t81 t50 = gm_f_type_of_name_oqtujpn_sso7d0d((void *)NULL, cx, NULL, t48, t49);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t50;
                            uint8_t t51 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                            if (!t51) {
                                goto gm_lb5;
                            }
                            gm_t88rcucg1b7uk t52 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l18));
                            gm_l11 = t52;
                            gm_t88rcucg1b7uk t53 = gm_l11;
                            gm_t88rcucg1b7uk t54 = gm_l3;
                            uint8_t t55 = (!gm_eq9m6mvtmgde(((uint8_t *)&t53), ((uint8_t *)&t54)));
                            if (t55) {
                                void * t56 = gm_l0;
                                gm_tl874t2atnlh3 t57 = gm_l6;
                                void * t58 = gm_l0;
                                gm_t88rcucg1b7uk t59 = gm_l11;
                                gm_b16_8 t60 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t58, t59);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t61 = gm_l0;
                                gm_t88rcucg1b7uk t62 = gm_l3;
                                gm_b16_8 t63 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t61, t62);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t64;
                                GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t60);
                                GM_ST(gm_b16_8, ((uint8_t *)&t64 + 16), t63);
                                gm_b16_8 t65 = gm_f_format_81ifu7p_sso7d0d((void *)NULL, cx, NULL, &t64);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                                gm_b0_1 t67 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t56, t57, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t68 = gm_l7;
                                F.ret = t68;
                                goto gm_fret;
                            }
                            {
                                void * t69 = gm_l0;
                                gm_t88rcucg1b7uk t70 = gm_l11;
                                gm_t88rcucg1b7uk t71 = gm_l3;
                                gm_t9qkh0rsooc8d t72 = gm_l4;
                                void * t73 = gm_l5;
                                gm_tl874t2atnlh3 t74 = gm_l6;
                                void * t75 = gm_f_variant_pattern_8aa0fg2_sso7d0d((void *)NULL, cx, NULL, t69, t70, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l10)), &(*(gm_th2lqbo77pvsc *)((uint8_t *)a2)), t71, t72, t73, t74);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t75;
                                goto gm_fret;
                            }
                        }
gm_lb5:;
                    }
gm_lb4:;
                    {
                        {
                            {
                                {
                                    uint8_t t76 = (uint8_t)((((uint8_t *)a2))[16] != 0);
                                    if (t76) {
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
                                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 413, 16);
                            }
gm_lb8:;
                            uint8_t t77 = gm_l19;
                            if (!t77) {
                                goto gm_lb7;
                            }
                            void * t78 = gm_l0;
                            void * t79 = gm_l9;
                            gm_tf5srh4mp4b3i t80 = gm_f_module_of_n0d5f6n_sso7d0d((void *)NULL, cx, NULL, t78, t79);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l21 = t80;
                            {
                                {
                                    uint8_t t81 = (uint8_t)((((uint8_t *)&gm_l21))[8] != 0);
                                    if (t81) {
                                        goto gm_lb12;
                                    }
                                    gm_l20 = ((uint8_t)0);
                                    goto gm_lb11;
                                }
gm_lb12:;
                                {
                                    gm_l20 = ((uint8_t)1);
                                    goto gm_lb11;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 413, 33);
                            }
gm_lb11:;
                            uint8_t t82 = gm_l20;
                            if (!t82) {
                                goto gm_lb7;
                            }
                            void * t83 = gm_l0;
                            void * t84 = gm_l1;
                            gm_t88rcucg1b7uk t85 = gm_l3;
                            void * t86 = gm_f_const_pattern_value_kf1he7o_sso7d0d((void *)NULL, cx, NULL, t83, t84, t85);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l22 = t86;
                            uint8_t t87 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l22)) != 0);
                            if (t87) {
                                void * t88 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                gm_l12 = t88;
                            } else {
                                void * t89 = gm_l7;
                                F.ret = t89;
                                goto gm_fret;
                            }
                            gm_t88rcucg1b7uk t90 = gm_l3;
                            void * t91 = gm_l12;
                            gm_tl874t2atnlh3 t92 = gm_l6;
                            gm_tvuahu231phf3 t93;
                            memset(&t93, 0, sizeof t93);
                            GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)2ULL));
                            GM_ST(void *, ((uint8_t *)&t93 + 8), t91);
                            void * t94 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t90, &t93, t92);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t94;
                            goto gm_fret;
                        }
gm_lb7:;
                    }
gm_lb6:;
                    {
                        {
                            uint8_t t95 = (uint8_t)((((uint8_t *)a2))[16] != 0);
                            if (t95) {
                                goto gm_lb15;
                            }
                            gm_l23 = ((uint8_t)0);
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            gm_l23 = ((uint8_t)1);
                            goto gm_lb14;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 418, 16);
                    }
gm_lb14:;
                    uint8_t t96 = gm_l23;
                    if (t96) {
                        {
                            {
                                void * t97 = gm_l0;
                                void * t98 = gm_l1;
                                gm_tkn42u7na3t81 t99 = gm_f_type_of_name_oqtujpn_sso7d0d((void *)NULL, cx, NULL, t97, t98);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l24 = t99;
                                uint8_t t100 = (uint8_t)((((uint8_t *)&gm_l24))[4] != 0);
                                if (!t100) {
                                    goto gm_lb18;
                                }
                                gm_t88rcucg1b7uk t101 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l24));
                                gm_l13 = t101;
                                {
                                    void * t102 = gm_l0;
                                    void * t103 = GM_LD(void *, (((uint8_t *)t102) + 384));
                                    gm_t88rcucg1b7uk t104 = gm_l13;
                                    gm_f_struct_fields_chqu3it((void *)&gm_l26, t103, GM_CONV(gm_csguankko4lmhd, t104));
                                }
                                {
                                    {
                                        uint8_t t105 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
                                        if (t105) {
                                            goto gm_lb20;
                                        }
                                        gm_l25 = ((uint8_t)0);
                                        goto gm_lb19;
                                    }
gm_lb20:;
                                    {
                                        gm_l25 = ((uint8_t)1);
                                        goto gm_lb19;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 419, 51);
                                }
gm_lb19:;
                                uint8_t t106 = gm_l25;
                                if (!t106) {
                                    goto gm_lb18;
                                }
                                {
                                    void * t107 = gm_l0;
                                    void * t108 = gm_l1;
                                    gm_t88rcucg1b7uk t109 = gm_l13;
                                    gm_tkn42u7na3t81 t110;
                                    GM_ST(uint8_t, (uint8_t *)&t110 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t110 + 6, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t110), t109);
                                    ((uint8_t *)&t110)[4] = 1;
                                    gm_t88rcucg1b7uk t111 = gm_l3;
                                    gm_t9qkh0rsooc8d t112 = gm_l4;
                                    void * t113 = gm_l5;
                                    gm_tl874t2atnlh3 t114 = gm_l6;
                                    void * t115 = gm_f_struct_pattern_4ln2pok_sso7d0d((void *)NULL, cx, NULL, t107, t108, t110, &(*(gm_th2lqbo77pvsc *)((uint8_t *)a2)), t111, t112, t113, t114);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t115;
                                    goto gm_fret;
                                }
                            }
gm_lb18:;
                        }
gm_lb17:;
                    }
                    {
                        void * t116 = gm_l1;
                        gm_tl874t2atnlh3 t117 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t116) + 80));
                        gm_b16_8 t118;
                        GM_ST(void *, (uint8_t *)&t118, (void *)(gm_spr58rf5jem6i));
                        GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(57));
                        gm_t4gut2c9fj1kt t119;
                        gm_f_error_s6hn871_sso7d0d((void *)&t119, (void *)NULL, cx, NULL, t117, t118);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l14 = t119;
                    }
                    {
                        {
                            {
                                void * t120 = gm_l9;
                                uint8_t t121 = GM_LD(uint8_t, ((((uint8_t *)t120) + 8) + 0));
                                uint8_t t122 = (uint8_t)(t121 == ((uint8_t)6ULL));
                                if (!t122) {
                                    goto gm_lb23;
                                }
                                memmove(((uint8_t *)&gm_l15), ((((uint8_t *)t120) + 8) + 8), 32);
                            }
                            {
                                void * t123 = gm_l0;
                                gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l15));
                                gm_f_lookup_local_6f38t7p((void *)&gm_l28, t123, t124);
                            }
                            {
                                {
                                    uint8_t t125 = (uint8_t)((((uint8_t *)&gm_l28))[112] != 0);
                                    if (t125) {
                                        goto gm_lb25;
                                    }
                                    gm_l27 = ((uint8_t)0);
                                    goto gm_lb24;
                                }
gm_lb25:;
                                {
                                    gm_l27 = ((uint8_t)1);
                                    goto gm_lb24;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 426, 43);
                            }
gm_lb24:;
                            uint8_t t126 = gm_l27;
                            if (!t126) {
                                goto gm_lb23;
                            }
                            void * t127 = (void *)((uint8_t *)&F.l14);
                            gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l15));
                            gm_tnpifv20irnph t129;
                            GM_ST(gm_b16_8, ((uint8_t *)&t129 + 0), t128);
                            gm_b16_8 t130 = gm_f_format_qc7md97_sso7d0d((void *)NULL, cx, NULL, t129);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&t130));
                            gm_b0_1 t132 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t127, t131);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                    }
gm_lb22:;
                    {
                        void * t133 = gm_l0;
                        void * t134 = GM_LD(void *, (((uint8_t *)t133) + 384));
                        gm_b0_1 t135 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t134, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l14)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t136 = gm_l7;
                    gm_l17 = t136;
                    goto gm_lb1;
                }
gm_lb3:;
            }
            {
                {
                    uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t138 = (uint8_t)(t137 == ((uint8_t)6ULL));
                    if (!t138) {
                        goto gm_lb27;
                    }
                    void * t139 = gm_l0;
                    void * t140 = gm_l1;
                    void * t141 = gm_l0;
                    void * t142 = gm_l1;
                    gm_tkn42u7na3t81 t143 = gm_f_type_of_name_oqtujpn_sso7d0d((void *)NULL, cx, NULL, t141, t142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t88rcucg1b7uk t144 = gm_l3;
                    gm_t9qkh0rsooc8d t145 = gm_l4;
                    void * t146 = gm_l5;
                    gm_tl874t2atnlh3 t147 = gm_l6;
                    void * t148 = gm_f_struct_pattern_4ln2pok_sso7d0d((void *)NULL, cx, NULL, t139, t140, t143, &(*(gm_th2lqbo77pvsc *)((uint8_t *)a2)), t144, t145, t146, t147);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l17 = t148;
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    uint8_t t149 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t150 = (uint8_t)(t149 == ((uint8_t)18ULL));
                    if (!t150) {
                        goto gm_lb28;
                    }
                    void * t151 = gm_l0;
                    void * t152 = gm_l1;
                    gm_t88rcucg1b7uk t153 = gm_f_resolve_ty_uk6c1lp_sso7d0d((void *)NULL, cx, NULL, t151, t152);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l16 = t153;
                    void * t154 = gm_l0;
                    void * t155 = gm_l1;
                    void * t156 = gm_l0;
                    void * t157 = GM_LD(void *, (((uint8_t *)t156) + 384));
                    void * t158 = (void *)(((uint8_t *)t157) + 8);
                    gm_t88rcucg1b7uk t159 = gm_l16;
                    uint8_t t160 = gm_f_is_error_8k27gd1(t158, GM_CONV(gm_csguankko4lmhd, t159));
                    if (t160) {
                        gm_tkn42u7na3t81 t161;
                        memset(&t161, 0, sizeof t161);
                        gm_l29 = t161;
                    } else {
                        gm_t88rcucg1b7uk t162 = gm_l16;
                        gm_tkn42u7na3t81 t163;
                        GM_ST(uint8_t, (uint8_t *)&t163 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t163 + 6, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t163), t162);
                        ((uint8_t *)&t163)[4] = 1;
                        gm_l29 = t163;
                    }
                    gm_tkn42u7na3t81 t164 = gm_l29;
                    gm_t88rcucg1b7uk t165 = gm_l3;
                    gm_t9qkh0rsooc8d t166 = gm_l4;
                    void * t167 = gm_l5;
                    gm_tl874t2atnlh3 t168 = gm_l6;
                    void * t169 = gm_f_struct_pattern_4ln2pok_sso7d0d((void *)NULL, cx, NULL, t154, t155, t164, &(*(gm_th2lqbo77pvsc *)((uint8_t *)a2)), t165, t166, t167, t168);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l17 = t169;
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    void * t170 = gm_l0;
                    void * t171 = gm_l1;
                    gm_tl874t2atnlh3 t172 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t171) + 80));
                    gm_b16_8 t173;
                    GM_ST(void *, (uint8_t *)&t173, (void *)(gm_sd7guj32ltqh8));
                    GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(46));
                    gm_b0_1 t174 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t170, t172, t173);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t175 = gm_l7;
                    gm_l17 = t175;
                    goto gm_lb1;
                }
gm_lb29:;
                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 402, 5);
            }
        }
gm_lb1:;
    }
    {
        void * t176 = gm_l17;
        F.ret = t176;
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
__attribute__((aligned(4))) void * gm_f_pattern_5gn6kid(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4) {
    struct gm_fr_pattern_5gn6kid F;
    void * gm_l0; /* cx */
    void * gm_l1; /* p */
    gm_t88rcucg1b7uk gm_l2; /* ty0 */
    gm_t9qkh0rsooc8d gm_l3; /* ctx */
    void * gm_l4; /* binds */
    void * gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* ty */
    gm_t08olq97rscn3 gm_l7; /* name */
    void * gm_l8; /* r */
    gm_t88rcucg1b7uk gm_l9; /* inner */
    gm_t88rcucg1b7uk gm_l10; /* ok */
    GM_STACK_CHECK(&F, 1117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l11;
    gm_tlehlk3mrhb8h gm_l12;
    uint8_t gm_l13;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 384));
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_l5 = t19;
    void * t20 = gm_l0;
    void * t21 = (void *)(((uint8_t *)t20) + 440);
    void * t22 = gm_l0;
    void * t23 = GM_LD(void *, (((uint8_t *)t22) + 384));
    gm_t88rcucg1b7uk t24 = gm_l2;
    gm_t88rcucg1b7uk t25 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t21, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t25;
    void * t26 = gm_l5;
    gm_t88rcucg1b7uk t27 = gm_l6;
    uint8_t t28 = gm_f_is_error_8k27gd1(t26, GM_CONV(gm_csguankko4lmhd, t27));
    if (t28) {
        void * t29 = gm_l0;
        void * t30 = gm_l1;
        gm_t9qkh0rsooc8d t31 = gm_l3;
        void * t32 = gm_l4;
        gm_b0_1 t33 = gm_f_bind_unchecked_5nngm43((void *)NULL, cx, NULL, t29, t30, t31, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t34 = gm_l6;
        void * t35 = gm_l1;
        gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t35) + 48));
        gm_tvuahu231phf3 t37;
        memset(&t37, 0, sizeof t37);
        GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)0ULL));
        void * t38 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t34, &t37, t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t38;
        goto gm_fret;
    }
    {
        {
            {
                void * t39 = gm_l1;
                uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
                uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
                if (!t41) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t39) + 8) + 8), 32);
            }
            {
                void * t42 = gm_l0;
                gm_t88rcucg1b7uk t43 = gm_l6;
                gm_t9qkh0rsooc8d t44 = gm_l3;
                void * t45 = gm_l4;
                void * t46 = gm_l1;
                gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t46) + 48));
                void * t48 = gm_f_bind_pattern_3potkvo((void *)NULL, cx, NULL, t42, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l7)), t43, t44, t45, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t48;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t49 = gm_l0;
            void * t50 = gm_l1;
            gm_t88rcucg1b7uk t51 = gm_l6;
            gm_t9qkh0rsooc8d t52 = gm_l3;
            void * t53 = gm_l4;
            void * t54 = gm_f_shape_pattern_622oq5u((void *)NULL, cx, NULL, t49, t50, t51, t52, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t54;
            uint8_t t55 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l11)) != 0);
            if (!t55) {
                goto gm_lb4;
            }
            void * t56 = GM_LD(void *, ((uint8_t *)&gm_l11));
            gm_l8 = t56;
            void * t57 = gm_l8;
            F.ret = t57;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    gm_t9qkh0rsooc8d t58 = gm_l3;
    uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&t58) + 0));
    uint8_t t60 = (uint8_t)(!(t59 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t61;
    GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)1ULL));
    if (t60) {
        void * t62 = gm_l5;
        gm_t88rcucg1b7uk t63 = gm_l6;
        gm_f_kind_jcnt4hm((void *)&gm_l12, t62, GM_CONV(gm_csguankko4lmhd, t63));
        {
            {
                uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                uint8_t t65 = (uint8_t)(t64 == ((uint8_t)13ULL));
                if (!t65) {
                    goto gm_lb6;
                }
                gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 8));
                gm_l9 = t66;
                {
                    {
                        {
                            void * t67 = gm_l1;
                            gm_t672h5ilhuiqu t68 = GM_LD(gm_t672h5ilhuiqu, (((uint8_t *)t67) + 8));
                            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&t68) + 0));
                            uint8_t t70 = (uint8_t)(!(t69 == ((uint8_t)3ULL)));
                            if (!t70) {
                                goto gm_lb8;
                            }
                        }
                        {
                            void * t71 = gm_l1;
                            gm_t672h5ilhuiqu t72 = GM_LD(gm_t672h5ilhuiqu, (((uint8_t *)t71) + 8));
                            uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&t72) + 0));
                            uint8_t t74 = (uint8_t)(!(t73 == ((uint8_t)0ULL)));
                            if (!t74) {
                                goto gm_lb8;
                            }
                        }
                        {
                            gm_t88rcucg1b7uk t75 = gm_l6;
                            void * t76 = gm_l0;
                            void * t77 = gm_l1;
                            gm_t88rcucg1b7uk t78 = gm_l9;
                            gm_t9qkh0rsooc8d t79 = gm_l3;
                            void * t80 = gm_l4;
                            void * t81 = gm_f_pattern_5gn6kid((void *)NULL, cx, NULL, t76, t77, t78, t79, t80);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t82 = gm_l1;
                            gm_tl874t2atnlh3 t83 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t82) + 48));
                            gm_tvuahu231phf3 t84;
                            memset(&t84, 0, sizeof t84);
                            GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)5ULL));
                            GM_ST(void *, ((uint8_t *)&t84 + 8), t81);
                            void * t85 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t75, &t84, t83);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t85;
                            goto gm_fret;
                        }
                    }
gm_lb8:;
                }
gm_lb7:;
                goto gm_lb5;
            }
gm_lb6:;
            {
                uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                uint8_t t87 = (uint8_t)(t86 == ((uint8_t)14ULL));
                if (!t87) {
                    goto gm_lb9;
                }
                gm_t88rcucg1b7uk t88 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l12) + 8) + 4));
                gm_l10 = t88;
                {
                    {
                        void * t89 = gm_l1;
                        {
                            {
                                uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t89) + 8) + 0));
                                uint8_t t91 = (uint8_t)(t90 == ((uint8_t)5ULL));
                                if (!t91) {
                                    goto gm_lb13;
                                }
                                gm_l13 = ((uint8_t)0);
                                goto gm_lb12;
                            }
gm_lb13:;
                            {
                                gm_l13 = ((uint8_t)1);
                                goto gm_lb12;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 69, 34);
                        }
gm_lb12:;
                        uint8_t t92 = gm_l13;
                        if (!t92) {
                            goto gm_lb11;
                        }
                        {
                            void * t93 = gm_l1;
                            gm_t672h5ilhuiqu t94 = GM_LD(gm_t672h5ilhuiqu, (((uint8_t *)t93) + 8));
                            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&t94) + 0));
                            uint8_t t96 = (uint8_t)(!(t95 == ((uint8_t)0ULL)));
                            if (!t96) {
                                goto gm_lb11;
                            }
                        }
                        {
                            gm_t88rcucg1b7uk t97 = gm_l6;
                            void * t98 = gm_l0;
                            void * t99 = gm_l1;
                            gm_t88rcucg1b7uk t100 = gm_l10;
                            gm_t9qkh0rsooc8d t101 = gm_l3;
                            void * t102 = gm_l4;
                            void * t103 = gm_f_pattern_5gn6kid((void *)NULL, cx, NULL, t98, t99, t100, t101, t102);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t104 = gm_l1;
                            gm_tl874t2atnlh3 t105 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t104) + 48));
                            gm_tvuahu231phf3 t106;
                            memset(&t106, 0, sizeof t106);
                            GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)6ULL));
                            GM_ST(void *, ((uint8_t *)&t106 + 8), t103);
                            void * t107 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t97, &t106, t105);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t107;
                            goto gm_fret;
                        }
                    }
gm_lb11:;
                }
gm_lb10:;
                goto gm_lb5;
            }
gm_lb9:;
            {
                goto gm_lb5;
            }
gm_lb15:;
            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 65, 9);
        }
gm_lb5:;
    }
    void * t108 = gm_l0;
    void * t109 = gm_l1;
    gm_t88rcucg1b7uk t110 = gm_l6;
    gm_t9qkh0rsooc8d t111 = gm_l3;
    void * t112 = gm_l4;
    void * t113 = gm_f_pattern_here_fg1q9vt((void *)NULL, cx, NULL, t108, t109, t110, t111, t112);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t113;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_pattern_5gn6kid_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4) {
    struct gm_fr_pattern_5gn6kid F;
    void * gm_l0; /* cx */
    void * gm_l1; /* p */
    gm_t88rcucg1b7uk gm_l2; /* ty0 */
    gm_t9qkh0rsooc8d gm_l3; /* ctx */
    void * gm_l4; /* binds */
    void * gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* ty */
    gm_t08olq97rscn3 gm_l7; /* name */
    void * gm_l8; /* r */
    gm_t88rcucg1b7uk gm_l9; /* inner */
    gm_t88rcucg1b7uk gm_l10; /* ok */
    GM_STACK_CHECK(&F, 1117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l11;
    gm_tlehlk3mrhb8h gm_l12;
    uint8_t gm_l13;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 384));
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_l5 = t19;
    void * t20 = gm_l0;
    void * t21 = (void *)(((uint8_t *)t20) + 440);
    void * t22 = gm_l0;
    void * t23 = GM_LD(void *, (((uint8_t *)t22) + 384));
    gm_t88rcucg1b7uk t24 = gm_l2;
    gm_t88rcucg1b7uk t25 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t21, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t25;
    void * t26 = gm_l5;
    gm_t88rcucg1b7uk t27 = gm_l6;
    uint8_t t28 = gm_f_is_error_8k27gd1(t26, GM_CONV(gm_csguankko4lmhd, t27));
    if (t28) {
        void * t29 = gm_l0;
        void * t30 = gm_l1;
        gm_t9qkh0rsooc8d t31 = gm_l3;
        void * t32 = gm_l4;
        gm_b0_1 t33 = gm_f_bind_unchecked_5nngm43_sso7d0d((void *)NULL, cx, NULL, t29, t30, t31, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t34 = gm_l6;
        void * t35 = gm_l1;
        gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t35) + 48));
        gm_tvuahu231phf3 t37;
        memset(&t37, 0, sizeof t37);
        GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)0ULL));
        void * t38 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t34, &t37, t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t38;
        goto gm_fret;
    }
    {
        {
            {
                void * t39 = gm_l1;
                uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t39) + 8) + 0));
                uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
                if (!t41) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t39) + 8) + 8), 32);
            }
            {
                void * t42 = gm_l0;
                gm_t88rcucg1b7uk t43 = gm_l6;
                gm_t9qkh0rsooc8d t44 = gm_l3;
                void * t45 = gm_l4;
                void * t46 = gm_l1;
                gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t46) + 48));
                void * t48 = gm_f_bind_pattern_3potkvo_sso7d0d((void *)NULL, cx, NULL, t42, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l7)), t43, t44, t45, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t48;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t49 = gm_l0;
            void * t50 = gm_l1;
            gm_t88rcucg1b7uk t51 = gm_l6;
            gm_t9qkh0rsooc8d t52 = gm_l3;
            void * t53 = gm_l4;
            void * t54 = gm_f_shape_pattern_622oq5u_sso7d0d((void *)NULL, cx, NULL, t49, t50, t51, t52, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t54;
            uint8_t t55 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l11)) != 0);
            if (!t55) {
                goto gm_lb4;
            }
            void * t56 = GM_LD(void *, ((uint8_t *)&gm_l11));
            gm_l8 = t56;
            void * t57 = gm_l8;
            F.ret = t57;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    gm_t9qkh0rsooc8d t58 = gm_l3;
    uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&t58) + 0));
    uint8_t t60 = (uint8_t)(!(t59 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t61;
    GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)1ULL));
    if (t60) {
        void * t62 = gm_l5;
        gm_t88rcucg1b7uk t63 = gm_l6;
        gm_f_kind_jcnt4hm((void *)&gm_l12, t62, GM_CONV(gm_csguankko4lmhd, t63));
        {
            {
                uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                uint8_t t65 = (uint8_t)(t64 == ((uint8_t)13ULL));
                if (!t65) {
                    goto gm_lb6;
                }
                gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 8));
                gm_l9 = t66;
                {
                    {
                        {
                            void * t67 = gm_l1;
                            gm_t672h5ilhuiqu t68 = GM_LD(gm_t672h5ilhuiqu, (((uint8_t *)t67) + 8));
                            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&t68) + 0));
                            uint8_t t70 = (uint8_t)(!(t69 == ((uint8_t)3ULL)));
                            if (!t70) {
                                goto gm_lb8;
                            }
                        }
                        {
                            void * t71 = gm_l1;
                            gm_t672h5ilhuiqu t72 = GM_LD(gm_t672h5ilhuiqu, (((uint8_t *)t71) + 8));
                            uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&t72) + 0));
                            uint8_t t74 = (uint8_t)(!(t73 == ((uint8_t)0ULL)));
                            if (!t74) {
                                goto gm_lb8;
                            }
                        }
                        {
                            gm_t88rcucg1b7uk t75 = gm_l6;
                            void * t76 = gm_l0;
                            void * t77 = gm_l1;
                            gm_t88rcucg1b7uk t78 = gm_l9;
                            gm_t9qkh0rsooc8d t79 = gm_l3;
                            void * t80 = gm_l4;
                            void * t81 = gm_f_pattern_5gn6kid_sso7d0d((void *)NULL, cx, NULL, t76, t77, t78, t79, t80);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t82 = gm_l1;
                            gm_tl874t2atnlh3 t83 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t82) + 48));
                            gm_tvuahu231phf3 t84;
                            memset(&t84, 0, sizeof t84);
                            GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)5ULL));
                            GM_ST(void *, ((uint8_t *)&t84 + 8), t81);
                            void * t85 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t75, &t84, t83);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t85;
                            goto gm_fret;
                        }
                    }
gm_lb8:;
                }
gm_lb7:;
                goto gm_lb5;
            }
gm_lb6:;
            {
                uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                uint8_t t87 = (uint8_t)(t86 == ((uint8_t)14ULL));
                if (!t87) {
                    goto gm_lb9;
                }
                gm_t88rcucg1b7uk t88 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l12) + 8) + 4));
                gm_l10 = t88;
                {
                    {
                        void * t89 = gm_l1;
                        {
                            {
                                uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t89) + 8) + 0));
                                uint8_t t91 = (uint8_t)(t90 == ((uint8_t)5ULL));
                                if (!t91) {
                                    goto gm_lb13;
                                }
                                gm_l13 = ((uint8_t)0);
                                goto gm_lb12;
                            }
gm_lb13:;
                            {
                                gm_l13 = ((uint8_t)1);
                                goto gm_lb12;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 69, 34);
                        }
gm_lb12:;
                        uint8_t t92 = gm_l13;
                        if (!t92) {
                            goto gm_lb11;
                        }
                        {
                            void * t93 = gm_l1;
                            gm_t672h5ilhuiqu t94 = GM_LD(gm_t672h5ilhuiqu, (((uint8_t *)t93) + 8));
                            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&t94) + 0));
                            uint8_t t96 = (uint8_t)(!(t95 == ((uint8_t)0ULL)));
                            if (!t96) {
                                goto gm_lb11;
                            }
                        }
                        {
                            gm_t88rcucg1b7uk t97 = gm_l6;
                            void * t98 = gm_l0;
                            void * t99 = gm_l1;
                            gm_t88rcucg1b7uk t100 = gm_l10;
                            gm_t9qkh0rsooc8d t101 = gm_l3;
                            void * t102 = gm_l4;
                            void * t103 = gm_f_pattern_5gn6kid_sso7d0d((void *)NULL, cx, NULL, t98, t99, t100, t101, t102);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t104 = gm_l1;
                            gm_tl874t2atnlh3 t105 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t104) + 48));
                            gm_tvuahu231phf3 t106;
                            memset(&t106, 0, sizeof t106);
                            GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)6ULL));
                            GM_ST(void *, ((uint8_t *)&t106 + 8), t103);
                            void * t107 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t97, &t106, t105);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t107;
                            goto gm_fret;
                        }
                    }
gm_lb11:;
                }
gm_lb10:;
                goto gm_lb5;
            }
gm_lb9:;
            {
                goto gm_lb5;
            }
gm_lb15:;
            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 65, 9);
        }
gm_lb5:;
    }
    void * t108 = gm_l0;
    void * t109 = gm_l1;
    gm_t88rcucg1b7uk t110 = gm_l6;
    gm_t9qkh0rsooc8d t111 = gm_l3;
    void * t112 = gm_l4;
    void * t113 = gm_f_pattern_here_fg1q9vt_sso7d0d((void *)NULL, cx, NULL, t108, t109, t110, t111, t112);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t113;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_pattern_here_fg1q9vt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4) {
    struct gm_fr_pattern_here_fg1q9vt F;
    void * gm_l0; /* cx */
    void * gm_l1; /* p */
    gm_t88rcucg1b7uk gm_l2; /* ty0 */
    gm_t9qkh0rsooc8d gm_l3; /* ctx */
    void * gm_l4; /* binds */
    void * gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* ty */
    gm_tl874t2atnlh3 gm_l7; /* span */
    void * gm_l8; /* wild */
    gm_t08olq97rscn3 gm_l9; /* name */
    void * gm_l10; /* e */
    void * gm_l11; /* lo */
    void * gm_l12; /* hi */
    uint8_t gm_l13; /* inclusive */
    void * gm_l16; /* inner */
    gm_t88rcucg1b7uk gm_l17; /* err */
    void * gm_l18; /* ip */
    gm_b16_8 gm_l19; /* args */
    gm_b16_8 gm_l20; /* elems */
    gm_b16_8 gm_l21; /* names */
    gm_b16_8 gm_l22; /* fields */
    gm_tagc77imt2chm gm_l23; /* pp */
    uint64_t gm_l24; /* errors */
    uint64_t gm_l25; /* nbinds */
    void * gm_l26; /* r */
    gm_b16_8 gm_l27; /* args */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* i */
    GM_STACK_CHECK(&F, 3060u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l31;
    void * gm_l32;
    void * gm_l33;
    uint8_t gm_l34;
    gm_tlehlk3mrhb8h gm_l35;
    gm_tttf9il9dihkp gm_l36;
    gm_tttf9il9dihkp gm_l37;
    uint8_t gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    void * gm_l41;
    gm_tlehlk3mrhb8h gm_l42;
    void * gm_l43;
    gm_tlehlk3mrhb8h gm_l44;
    {
        void * t31 = gm_l0;
        void * t32 = GM_LD(void *, (((uint8_t *)t31) + 384));
        void * t33 = (void *)(((uint8_t *)t32) + 8);
        gm_l5 = t33;
        void * t34 = gm_l0;
        void * t35 = (void *)(((uint8_t *)t34) + 440);
        void * t36 = gm_l0;
        void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
        gm_t88rcucg1b7uk t38 = gm_l2;
        gm_t88rcucg1b7uk t39 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t35, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t39;
        void * t40 = gm_l1;
        gm_tl874t2atnlh3 t41 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t40) + 48));
        gm_l7 = t41;
        gm_t88rcucg1b7uk t42 = gm_l6;
        gm_tl874t2atnlh3 t43 = gm_l7;
        gm_tvuahu231phf3 t44;
        memset(&t44, 0, sizeof t44);
        GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
        void * t45 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t42, &t44, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t45;
        void * t46 = gm_l1;
        {
            {
                {
                    uint8_t t47 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t48 = (uint8_t)(t47 == ((uint8_t)0ULL));
                    if (!t48) {
                        goto gm_lb2;
                    }
                    void * t49 = gm_l8;
                    gm_l31 = t49;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)1ULL));
                    if (!t51) {
                        goto gm_lb3;
                    }
                    {
                        memmove(((uint8_t *)&gm_l9), ((((uint8_t *)t46) + 8) + 8), 32);
                    }
                    {
                        void * t52 = gm_l0;
                        gm_t88rcucg1b7uk t53 = gm_l6;
                        gm_t9qkh0rsooc8d t54 = gm_l3;
                        void * t55 = gm_l4;
                        gm_tl874t2atnlh3 t56 = gm_l7;
                        void * t57 = gm_f_bind_pattern_3potkvo((void *)NULL, cx, NULL, t52, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l9)), t53, t54, t55, t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l31 = t57;
                    }
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    {
                        {
                            uint8_t t58 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)6ULL));
                            if (!t59) {
                                goto gm_lb6;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t60 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                            uint8_t t61 = (uint8_t)(t60 == ((uint8_t)7ULL));
                            if (!t61) {
                                goto gm_lb7;
                            }
                            goto gm_lb5;
                        }
gm_lb7:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t62 = gm_l0;
                    void * t63 = gm_l1;
                    gm_t88rcucg1b7uk t64 = gm_l6;
                    gm_t9qkh0rsooc8d t65 = gm_l3;
                    void * t66 = gm_l4;
                    void * t67 = gm_f_shape_pattern_622oq5u((void *)NULL, cx, NULL, t62, t63, t64, t65, t66);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l33 = t67;
                    uint8_t t68 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l33)) != 0);
                    if (t68) {
                        void * t69 = GM_LD(void *, ((uint8_t *)&gm_l33));
                        gm_l32 = t69;
                    } else {
                        void * t70 = gm_l8;
                        gm_l32 = t70;
                    }
                    void * t71 = gm_l32;
                    gm_l31 = t71;
                    goto gm_lb1;
                }
gm_lb4:;
                {
                    uint8_t t72 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)3ULL));
                    if (!t73) {
                        goto gm_lb8;
                    }
                    {
                        void * t74 = gm_l5;
                        gm_t88rcucg1b7uk t75 = gm_l6;
                        gm_f_kind_jcnt4hm((void *)&gm_l35, t74, GM_CONV(gm_csguankko4lmhd, t75));
                    }
                    {
                        {
                            uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                            uint8_t t77 = (uint8_t)(t76 == ((uint8_t)13ULL));
                            if (!t77) {
                                goto gm_lb10;
                            }
                            gm_l34 = ((uint8_t)0);
                            goto gm_lb9;
                        }
gm_lb10:;
                        {
                            gm_l34 = ((uint8_t)1);
                            goto gm_lb9;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 138, 16);
                    }
gm_lb9:;
                    uint8_t t78 = gm_l34;
                    if (t78) {
                        void * t79 = gm_l0;
                        gm_tl874t2atnlh3 t80 = gm_l7;
                        void * t81 = gm_l0;
                        gm_t88rcucg1b7uk t82 = gm_l6;
                        gm_b16_8 t83 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t81, t82);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t84;
                        GM_ST(gm_b16_8, ((uint8_t *)&t84 + 0), t83);
                        gm_b16_8 t85 = gm_f_format_m9kjvp2((void *)NULL, cx, NULL, t84);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
                        gm_b0_1 t87 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t79, t80, t86);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_t88rcucg1b7uk t88 = gm_l6;
                        gm_tl874t2atnlh3 t89 = gm_l7;
                        gm_tvuahu231phf3 t90;
                        memset(&t90, 0, sizeof t90);
                        GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)4ULL));
                        void * t91 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t88, &t90, t89);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l31 = t91;
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t92 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t93 = (uint8_t)(t92 == ((uint8_t)2ULL));
                    if (!t93) {
                        goto gm_lb12;
                    }
                    void * t94 = GM_LD(void *, ((((uint8_t *)t46) + 8) + 8));
                    gm_l10 = t94;
                    void * t95 = gm_l0;
                    void * t96 = gm_l10;
                    gm_t88rcucg1b7uk t97 = gm_l6;
                    gm_tl874t2atnlh3 t98 = gm_l7;
                    void * t99 = gm_f_literal_pattern_qio1dmp((void *)NULL, cx, NULL, t95, t96, t97, t98);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l31 = t99;
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    uint8_t t100 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t101 = (uint8_t)(t100 == ((uint8_t)4ULL));
                    if (!t101) {
                        goto gm_lb13;
                    }
                    void * t102 = GM_LD(void *, ((((uint8_t *)t46) + 8) + 8));
                    gm_l11 = t102;
                    void * t103 = GM_LD(void *, (((((uint8_t *)t46) + 8) + 8) + 8));
                    gm_l12 = t103;
                    uint8_t t104 = GM_LD(uint8_t, (((((uint8_t *)t46) + 8) + 8) + 16));
                    gm_l13 = t104;
                    void * t105 = gm_l0;
                    gm_t88rcucg1b7uk t106 = gm_l6;
                    uint8_t t107 = gm_f_integer_pattern_ty_ovv2ftb((void *)NULL, cx, NULL, t105, t106);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t108 = (uint8_t)!t107;
                    if (t108) {
                        void * t109 = gm_l0;
                        gm_tl874t2atnlh3 t110 = gm_l7;
                        void * t111 = gm_l0;
                        gm_t88rcucg1b7uk t112 = gm_l6;
                        gm_b16_8 t113 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t111, t112);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t114;
                        GM_ST(gm_b16_8, ((uint8_t *)&t114 + 0), t113);
                        gm_b16_8 t115 = gm_f_format_cqh7lia((void *)NULL, cx, NULL, t114);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
                        gm_b0_1 t117 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t109, t110, t116);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t118 = gm_l8;
                        F.ret = t118;
                        goto gm_fret;
                    }
                    {
                        void * t119 = gm_l0;
                        void * t120 = gm_l11;
                        gm_t88rcucg1b7uk t121 = gm_l6;
                        gm_f_pattern_int_pp4f5ak((void *)&gm_l36, (void *)NULL, cx, NULL, t119, t120, t121);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t122 = (uint8_t)((((uint8_t *)&gm_l36))[48] != 0);
                    if (t122) {
                        memmove(((uint8_t *)&F.l14), ((uint8_t *)&gm_l36), 48);
                    } else {
                        void * t123 = gm_l8;
                        F.ret = t123;
                        goto gm_fret;
                    }
                    {
                        void * t124 = gm_l0;
                        void * t125 = gm_l12;
                        gm_t88rcucg1b7uk t126 = gm_l6;
                        gm_f_pattern_int_pp4f5ak((void *)&gm_l37, (void *)NULL, cx, NULL, t124, t125, t126);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t127 = (uint8_t)((((uint8_t *)&gm_l37))[48] != 0);
                    if (t127) {
                        memmove(((uint8_t *)&F.l15), ((uint8_t *)&gm_l37), 48);
                    } else {
                        void * t128 = gm_l8;
                        F.ret = t128;
                        goto gm_fret;
                    }
                    uint8_t t129 = gm_l13;
                    if (t129) {
                        int32_t t130 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l14)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l15)));
                        uint8_t t131 = (t130 > ((int32_t)0LL));
                        gm_l39 = t131;
                    } else {
                        gm_l39 = ((uint8_t)0);
                    }
                    uint8_t t132 = gm_l39;
                    if (t132) {
                        gm_l38 = ((uint8_t)1);
                    } else {
                        uint8_t t133 = gm_l13;
                        uint8_t t134 = (uint8_t)!t133;
                        if (t134) {
                            int32_t t135 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l14)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l15)));
                            uint8_t t136 = (t135 >= ((int32_t)0LL));
                            gm_l40 = t136;
                        } else {
                            gm_l40 = ((uint8_t)0);
                        }
                        uint8_t t137 = gm_l40;
                        gm_l38 = t137;
                    }
                    uint8_t t138 = gm_l38;
                    if (t138) {
                        void * t139 = gm_l0;
                        gm_tl874t2atnlh3 t140 = gm_l7;
                        gm_b16_8 t141;
                        GM_ST(void *, (uint8_t *)&t141, (void *)(gm_sem5pak34704h));
                        GM_ST(uintptr_t, (uint8_t *)&t141 + 8, (uintptr_t)(34));
                        gm_b0_1 t142 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t139, t140, t141);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_t88rcucg1b7uk t143 = gm_l6;
                        uint8_t t144 = gm_l13;
                        gm_tbil905j7kv47 t145 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l14));
                        gm_tbil905j7kv47 t146 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l15));
                        gm_tj632li0vm9id t147;
                        GM_ST(uint8_t, (uint8_t *)&t147 + 97, 0);
                        GM_ST(uint16_t, (uint8_t *)&t147 + 98, 0);
                        GM_ST(uint32_t, (uint8_t *)&t147 + 100, 0);
                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t147 + 0), t145);
                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t147 + 48), t146);
                        GM_ST(uint8_t, ((uint8_t *)&t147 + 96), t144);
                        gm_tl874t2atnlh3 t148 = gm_l7;
                        gm_tvuahu231phf3 t149;
                        GM_ST(uint8_t, (uint8_t *)&t149 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t149 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t149 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_tj632li0vm9id, ((uint8_t *)&t149 + 8), t147);
                        void * t150 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t143, &t149, t148);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l31 = t150;
                    }
                    goto gm_lb1;
                }
gm_lb13:;
            }
            {
                {
                    uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t152 = (uint8_t)(t151 == ((uint8_t)5ULL));
                    if (!t152) {
                        goto gm_lb14;
                    }
                    void * t153 = GM_LD(void *, ((((uint8_t *)t46) + 8) + 8));
                    gm_l16 = t153;
                    {
                        {
                            {
                                void * t154 = gm_l5;
                                gm_t88rcucg1b7uk t155 = gm_l6;
                                gm_f_kind_jcnt4hm((void *)&gm_l42, t154, GM_CONV(gm_csguankko4lmhd, t155));
                            }
                            uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                            uint8_t t157 = (uint8_t)(t156 == ((uint8_t)14ULL));
                            if (!t157) {
                                goto gm_lb16;
                            }
                            gm_t88rcucg1b7uk t158 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l42) + 8));
                            gm_l17 = t158;
                            void * t159 = gm_l0;
                            void * t160 = gm_l16;
                            gm_t88rcucg1b7uk t161 = gm_l17;
                            gm_t9qkh0rsooc8d t162 = gm_l3;
                            void * t163 = gm_l4;
                            void * t164 = gm_f_pattern_5gn6kid((void *)NULL, cx, NULL, t159, t160, t161, t162, t163);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t164;
                            {
                                gm_t88rcucg1b7uk t165 = gm_l6;
                                void * t166 = gm_l18;
                                gm_tl874t2atnlh3 t167 = gm_l7;
                                gm_tvuahu231phf3 t168;
                                memset(&t168, 0, sizeof t168);
                                GM_ST(uint8_t, ((uint8_t *)&t168 + 0), ((uint8_t)7ULL));
                                GM_ST(void *, ((uint8_t *)&t168 + 8), t166);
                                void * t169 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t165, &t168, t167);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l41 = t169;
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                        void * t170 = gm_l0;
                        gm_tl874t2atnlh3 t171 = gm_l7;
                        void * t172 = gm_l0;
                        gm_t88rcucg1b7uk t173 = gm_l6;
                        gm_b16_8 t174 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t172, t173);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t175;
                        GM_ST(gm_b16_8, ((uint8_t *)&t175 + 0), t174);
                        gm_b16_8 t176 = gm_f_format_npjtqgc((void *)NULL, cx, NULL, t175);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
                        gm_b0_1 t178 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t170, t171, t177);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t179 = gm_l8;
                        F.ret = t179;
                        goto gm_fret;
                        gm_l41 = ((void *)0);
                    }
gm_lb15:;
                    void * t180 = gm_l41;
                    gm_l31 = t180;
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t181 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t182 = (uint8_t)(t181 == ((uint8_t)9ULL));
                    if (!t182) {
                        goto gm_lb17;
                    }
                    gm_b16_8 t183 = GM_LD(gm_b16_8, ((((uint8_t *)t46) + 8) + 8));
                    gm_l19 = t183;
                    {
                        {
                            {
                                void * t184 = gm_l5;
                                gm_t88rcucg1b7uk t185 = gm_l6;
                                gm_f_kind_jcnt4hm((void *)&gm_l44, t184, GM_CONV(gm_csguankko4lmhd, t185));
                            }
                            uint8_t t186 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                            uint8_t t187 = (uint8_t)(t186 == ((uint8_t)12ULL));
                            if (!t187) {
                                goto gm_lb19;
                            }
                            gm_b16_8 t188 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l44) + 8));
                            gm_l20 = t188;
                            gm_b16_8 t189 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l44) + 8) + 16));
                            gm_l21 = t189;
                            void * t190 = gm_l0;
                            gm_b16_8 t191 = gm_l19;
                            gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&t191));
                            gm_b16_8 t193 = gm_l20;
                            gm_b16_8 t194 = gm_l21;
                            gm_t9qkh0rsooc8d t195 = gm_l3;
                            void * t196 = gm_l4;
                            gm_tl874t2atnlh3 t197 = gm_l7;
                            gm_b16_8 t198 = gm_f_sub_patterns_jr84m36((void *)NULL, cx, NULL, t190, t192, t193, t194, t195, t196, t197, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l22 = t198;
                            {
                                gm_t88rcucg1b7uk t199 = gm_l6;
                                gm_b16_8 t200 = gm_l22;
                                gm_tl874t2atnlh3 t201 = gm_l7;
                                gm_tvuahu231phf3 t202;
                                memset(&t202, 0, sizeof t202);
                                GM_ST(uint8_t, ((uint8_t *)&t202 + 0), ((uint8_t)9ULL));
                                GM_ST(gm_b16_8, ((uint8_t *)&t202 + 8), t200);
                                void * t203 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t199, &t202, t201);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l43 = t203;
                            }
                            goto gm_lb18;
                        }
gm_lb19:;
                        void * t204 = gm_l0;
                        gm_tl874t2atnlh3 t205 = gm_l7;
                        void * t206 = gm_l0;
                        gm_t88rcucg1b7uk t207 = gm_l6;
                        gm_b16_8 t208 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t206, t207);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t209;
                        GM_ST(gm_b16_8, ((uint8_t *)&t209 + 0), t208);
                        gm_b16_8 t210 = gm_f_format_chnm9ud((void *)NULL, cx, NULL, t209);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&t210));
                        gm_b0_1 t212 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t204, t205, t211);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t213 = gm_l8;
                        F.ret = t213;
                        goto gm_fret;
                        gm_l43 = ((void *)0);
                    }
gm_lb18:;
                    void * t214 = gm_l43;
                    gm_l31 = t214;
                    goto gm_lb1;
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t215 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t216 = (uint8_t)(t215 == ((uint8_t)8ULL));
                    if (!t216) {
                        goto gm_lb20;
                    }
                    {
                        memmove(((uint8_t *)&gm_l23), ((((uint8_t *)t46) + 8) + 8), 32);
                    }
                    void * t217 = gm_l0;
                    void * t218 = GM_LD(void *, (((uint8_t *)t217) + 384));
                    void * t219 = GM_LD(void *, ((uint8_t *)t218));
                    void * t220 = GM_LD(void *, (((uint8_t *)t219) + 8));
                    uint64_t t221 = gm_f_error_count_omtt6qd(t220);
                    gm_l24 = t221;
                    void * t222 = gm_l4;
                    uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)t222) + 8));
                    gm_l25 = t223;
                    {
                        void * t224 = gm_l0;
                        void * t225 = GM_LD(void *, ((uint8_t *)&gm_l23));
                        gm_t88rcucg1b7uk t226 = gm_l6;
                        gm_t9qkh0rsooc8d t227 = gm_l3;
                        void * t228 = gm_l4;
                        gm_tl874t2atnlh3 t229 = gm_l7;
                        void * t230 = gm_f_path_pattern_l6sl3lm((void *)NULL, cx, NULL, t224, t225, &(*(gm_th2lqbo77pvsc *)(((uint8_t *)&gm_l23) + 8)), t226, t227, t228, t229);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l26 = t230;
                    }
                    {
                        {
                            {
                                void * t231 = gm_l26;
                                gm_tvuahu231phf3 t232 = GM_LD(gm_tvuahu231phf3, (((uint8_t *)t231) + 8));
                                uint8_t t233 = GM_LD(uint8_t, (((uint8_t *)&t232) + 0));
                                uint8_t t234 = (uint8_t)((t233 == ((uint8_t)0ULL)));
                                if (!t234) {
                                    goto gm_lb22;
                                }
                            }
                            void * t235 = gm_l0;
                            void * t236 = GM_LD(void *, (((uint8_t *)t235) + 384));
                            void * t237 = GM_LD(void *, ((uint8_t *)t236));
                            void * t238 = GM_LD(void *, (((uint8_t *)t237) + 8));
                            uint64_t t239 = gm_f_error_count_omtt6qd(t238);
                            uint64_t t240 = gm_l24;
                            uint8_t t241 = (t239 > t240);
                            if (!t241) {
                                goto gm_lb22;
                            }
                            void * t242 = gm_l4;
                            uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)t242) + 8));
                            uint64_t t244 = gm_l25;
                            uint8_t t245 = ((t243 == t244));
                            if (!t245) {
                                goto gm_lb22;
                            }
                            {
                                {
                                    uint8_t t246 = (uint8_t)(((((uint8_t *)&gm_l23) + 8))[16] != 0);
                                    if (!t246) {
                                        goto gm_lb24;
                                    }
                                    gm_b16_8 t247 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l23) + 8));
                                    gm_l27 = t247;
                                    gm_l29 = ((uint64_t)0ULL);
                                    uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                    gm_l28 = t248;
                                    {
                                        for (;;) {
                                            uint64_t t249 = gm_l29;
                                            uint64_t t250 = gm_l28;
                                            uint8_t t251 = (t249 < t250);
                                            if (!t251) {
                                                goto gm_lb25;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t252 = gm_l29;
                                                        gm_l30 = t252;
                                                        void * t253 = gm_l0;
                                                        void * t254 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                        uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                        uint64_t t256 = gm_l30;
                                                        void * t257 = (void *)((((uint8_t *)t254) + (uintptr_t)t256 * 120) + 40);
                                                        gm_t9qkh0rsooc8d t258 = gm_l3;
                                                        void * t259 = gm_l4;
                                                        gm_b0_1 t260 = gm_f_bind_unchecked_5nngm43((void *)NULL, cx, NULL, t253, t257, t258, t259);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb28;
                                                    }
gm_lb29:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 179, 21);
                                                }
gm_lb28:;
                                            }
gm_lb27:;
                                            uint64_t t261 = gm_l29;
                                            uint64_t t262 = (uint64_t)((uint64_t)t261 + (uint64_t)((uint64_t)1ULL));
                                            gm_l29 = t262;
                                        }
                                    }
gm_lb25:;
                                    goto gm_lb23;
                                }
gm_lb24:;
                            }
gm_lb23:;
                            goto gm_lb21;
                        }
gm_lb22:;
                    }
gm_lb21:;
                    void * t263 = gm_l26;
                    gm_l31 = t263;
                    goto gm_lb1;
                }
gm_lb20:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 133, 5);
            }
        }
gm_lb1:;
    }
    {
        void * t264 = gm_l31;
        F.ret = t264;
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
__attribute__((aligned(4))) void * gm_f_pattern_here_fg1q9vt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4) {
    struct gm_fr_pattern_here_fg1q9vt F;
    void * gm_l0; /* cx */
    void * gm_l1; /* p */
    gm_t88rcucg1b7uk gm_l2; /* ty0 */
    gm_t9qkh0rsooc8d gm_l3; /* ctx */
    void * gm_l4; /* binds */
    void * gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* ty */
    gm_tl874t2atnlh3 gm_l7; /* span */
    void * gm_l8; /* wild */
    gm_t08olq97rscn3 gm_l9; /* name */
    void * gm_l10; /* e */
    void * gm_l11; /* lo */
    void * gm_l12; /* hi */
    uint8_t gm_l13; /* inclusive */
    void * gm_l16; /* inner */
    gm_t88rcucg1b7uk gm_l17; /* err */
    void * gm_l18; /* ip */
    gm_b16_8 gm_l19; /* args */
    gm_b16_8 gm_l20; /* elems */
    gm_b16_8 gm_l21; /* names */
    gm_b16_8 gm_l22; /* fields */
    gm_tagc77imt2chm gm_l23; /* pp */
    uint64_t gm_l24; /* errors */
    uint64_t gm_l25; /* nbinds */
    void * gm_l26; /* r */
    gm_b16_8 gm_l27; /* args */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* i */
    GM_STACK_CHECK(&F, 3060u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l31;
    void * gm_l32;
    void * gm_l33;
    uint8_t gm_l34;
    gm_tlehlk3mrhb8h gm_l35;
    gm_tttf9il9dihkp gm_l36;
    gm_tttf9il9dihkp gm_l37;
    uint8_t gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    void * gm_l41;
    gm_tlehlk3mrhb8h gm_l42;
    void * gm_l43;
    gm_tlehlk3mrhb8h gm_l44;
    {
        void * t31 = gm_l0;
        void * t32 = GM_LD(void *, (((uint8_t *)t31) + 384));
        void * t33 = (void *)(((uint8_t *)t32) + 8);
        gm_l5 = t33;
        void * t34 = gm_l0;
        void * t35 = (void *)(((uint8_t *)t34) + 440);
        void * t36 = gm_l0;
        void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
        gm_t88rcucg1b7uk t38 = gm_l2;
        gm_t88rcucg1b7uk t39 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t35, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t39;
        void * t40 = gm_l1;
        gm_tl874t2atnlh3 t41 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t40) + 48));
        gm_l7 = t41;
        gm_t88rcucg1b7uk t42 = gm_l6;
        gm_tl874t2atnlh3 t43 = gm_l7;
        gm_tvuahu231phf3 t44;
        memset(&t44, 0, sizeof t44);
        GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
        void * t45 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t42, &t44, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t45;
        void * t46 = gm_l1;
        {
            {
                {
                    uint8_t t47 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t48 = (uint8_t)(t47 == ((uint8_t)0ULL));
                    if (!t48) {
                        goto gm_lb2;
                    }
                    void * t49 = gm_l8;
                    gm_l31 = t49;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)1ULL));
                    if (!t51) {
                        goto gm_lb3;
                    }
                    {
                        memmove(((uint8_t *)&gm_l9), ((((uint8_t *)t46) + 8) + 8), 32);
                    }
                    {
                        void * t52 = gm_l0;
                        gm_t88rcucg1b7uk t53 = gm_l6;
                        gm_t9qkh0rsooc8d t54 = gm_l3;
                        void * t55 = gm_l4;
                        gm_tl874t2atnlh3 t56 = gm_l7;
                        void * t57 = gm_f_bind_pattern_3potkvo_sso7d0d((void *)NULL, cx, NULL, t52, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l9)), t53, t54, t55, t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l31 = t57;
                    }
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    {
                        {
                            uint8_t t58 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)6ULL));
                            if (!t59) {
                                goto gm_lb6;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t60 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                            uint8_t t61 = (uint8_t)(t60 == ((uint8_t)7ULL));
                            if (!t61) {
                                goto gm_lb7;
                            }
                            goto gm_lb5;
                        }
gm_lb7:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t62 = gm_l0;
                    void * t63 = gm_l1;
                    gm_t88rcucg1b7uk t64 = gm_l6;
                    gm_t9qkh0rsooc8d t65 = gm_l3;
                    void * t66 = gm_l4;
                    void * t67 = gm_f_shape_pattern_622oq5u_sso7d0d((void *)NULL, cx, NULL, t62, t63, t64, t65, t66);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l33 = t67;
                    uint8_t t68 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l33)) != 0);
                    if (t68) {
                        void * t69 = GM_LD(void *, ((uint8_t *)&gm_l33));
                        gm_l32 = t69;
                    } else {
                        void * t70 = gm_l8;
                        gm_l32 = t70;
                    }
                    void * t71 = gm_l32;
                    gm_l31 = t71;
                    goto gm_lb1;
                }
gm_lb4:;
                {
                    uint8_t t72 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)3ULL));
                    if (!t73) {
                        goto gm_lb8;
                    }
                    {
                        void * t74 = gm_l5;
                        gm_t88rcucg1b7uk t75 = gm_l6;
                        gm_f_kind_jcnt4hm((void *)&gm_l35, t74, GM_CONV(gm_csguankko4lmhd, t75));
                    }
                    {
                        {
                            uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                            uint8_t t77 = (uint8_t)(t76 == ((uint8_t)13ULL));
                            if (!t77) {
                                goto gm_lb10;
                            }
                            gm_l34 = ((uint8_t)0);
                            goto gm_lb9;
                        }
gm_lb10:;
                        {
                            gm_l34 = ((uint8_t)1);
                            goto gm_lb9;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 138, 16);
                    }
gm_lb9:;
                    uint8_t t78 = gm_l34;
                    if (t78) {
                        void * t79 = gm_l0;
                        gm_tl874t2atnlh3 t80 = gm_l7;
                        void * t81 = gm_l0;
                        gm_t88rcucg1b7uk t82 = gm_l6;
                        gm_b16_8 t83 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t81, t82);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t84;
                        GM_ST(gm_b16_8, ((uint8_t *)&t84 + 0), t83);
                        gm_b16_8 t85 = gm_f_format_m9kjvp2_sso7d0d((void *)NULL, cx, NULL, t84);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
                        gm_b0_1 t87 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t79, t80, t86);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_t88rcucg1b7uk t88 = gm_l6;
                        gm_tl874t2atnlh3 t89 = gm_l7;
                        gm_tvuahu231phf3 t90;
                        memset(&t90, 0, sizeof t90);
                        GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)4ULL));
                        void * t91 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t88, &t90, t89);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l31 = t91;
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t92 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t93 = (uint8_t)(t92 == ((uint8_t)2ULL));
                    if (!t93) {
                        goto gm_lb12;
                    }
                    void * t94 = GM_LD(void *, ((((uint8_t *)t46) + 8) + 8));
                    gm_l10 = t94;
                    void * t95 = gm_l0;
                    void * t96 = gm_l10;
                    gm_t88rcucg1b7uk t97 = gm_l6;
                    gm_tl874t2atnlh3 t98 = gm_l7;
                    void * t99 = gm_f_literal_pattern_qio1dmp_sso7d0d((void *)NULL, cx, NULL, t95, t96, t97, t98);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l31 = t99;
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    uint8_t t100 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t101 = (uint8_t)(t100 == ((uint8_t)4ULL));
                    if (!t101) {
                        goto gm_lb13;
                    }
                    void * t102 = GM_LD(void *, ((((uint8_t *)t46) + 8) + 8));
                    gm_l11 = t102;
                    void * t103 = GM_LD(void *, (((((uint8_t *)t46) + 8) + 8) + 8));
                    gm_l12 = t103;
                    uint8_t t104 = GM_LD(uint8_t, (((((uint8_t *)t46) + 8) + 8) + 16));
                    gm_l13 = t104;
                    void * t105 = gm_l0;
                    gm_t88rcucg1b7uk t106 = gm_l6;
                    uint8_t t107 = gm_f_integer_pattern_ty_ovv2ftb_sso7d0d((void *)NULL, cx, NULL, t105, t106);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t108 = (uint8_t)!t107;
                    if (t108) {
                        void * t109 = gm_l0;
                        gm_tl874t2atnlh3 t110 = gm_l7;
                        void * t111 = gm_l0;
                        gm_t88rcucg1b7uk t112 = gm_l6;
                        gm_b16_8 t113 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t111, t112);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t114;
                        GM_ST(gm_b16_8, ((uint8_t *)&t114 + 0), t113);
                        gm_b16_8 t115 = gm_f_format_cqh7lia_sso7d0d((void *)NULL, cx, NULL, t114);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
                        gm_b0_1 t117 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t109, t110, t116);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t118 = gm_l8;
                        F.ret = t118;
                        goto gm_fret;
                    }
                    {
                        void * t119 = gm_l0;
                        void * t120 = gm_l11;
                        gm_t88rcucg1b7uk t121 = gm_l6;
                        gm_f_pattern_int_pp4f5ak_sso7d0d((void *)&gm_l36, (void *)NULL, cx, NULL, t119, t120, t121);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t122 = (uint8_t)((((uint8_t *)&gm_l36))[48] != 0);
                    if (t122) {
                        memmove(((uint8_t *)&F.l14), ((uint8_t *)&gm_l36), 48);
                    } else {
                        void * t123 = gm_l8;
                        F.ret = t123;
                        goto gm_fret;
                    }
                    {
                        void * t124 = gm_l0;
                        void * t125 = gm_l12;
                        gm_t88rcucg1b7uk t126 = gm_l6;
                        gm_f_pattern_int_pp4f5ak_sso7d0d((void *)&gm_l37, (void *)NULL, cx, NULL, t124, t125, t126);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t127 = (uint8_t)((((uint8_t *)&gm_l37))[48] != 0);
                    if (t127) {
                        memmove(((uint8_t *)&F.l15), ((uint8_t *)&gm_l37), 48);
                    } else {
                        void * t128 = gm_l8;
                        F.ret = t128;
                        goto gm_fret;
                    }
                    uint8_t t129 = gm_l13;
                    if (t129) {
                        int32_t t130 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l14)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l15)));
                        uint8_t t131 = (t130 > ((int32_t)0LL));
                        gm_l39 = t131;
                    } else {
                        gm_l39 = ((uint8_t)0);
                    }
                    uint8_t t132 = gm_l39;
                    if (t132) {
                        gm_l38 = ((uint8_t)1);
                    } else {
                        uint8_t t133 = gm_l13;
                        uint8_t t134 = (uint8_t)!t133;
                        if (t134) {
                            int32_t t135 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l14)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l15)));
                            uint8_t t136 = (t135 >= ((int32_t)0LL));
                            gm_l40 = t136;
                        } else {
                            gm_l40 = ((uint8_t)0);
                        }
                        uint8_t t137 = gm_l40;
                        gm_l38 = t137;
                    }
                    uint8_t t138 = gm_l38;
                    if (t138) {
                        void * t139 = gm_l0;
                        gm_tl874t2atnlh3 t140 = gm_l7;
                        gm_b16_8 t141;
                        GM_ST(void *, (uint8_t *)&t141, (void *)(gm_sem5pak34704h));
                        GM_ST(uintptr_t, (uint8_t *)&t141 + 8, (uintptr_t)(34));
                        gm_b0_1 t142 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t139, t140, t141);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_t88rcucg1b7uk t143 = gm_l6;
                        uint8_t t144 = gm_l13;
                        gm_tbil905j7kv47 t145 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l14));
                        gm_tbil905j7kv47 t146 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l15));
                        gm_tj632li0vm9id t147;
                        GM_ST(uint8_t, (uint8_t *)&t147 + 97, 0);
                        GM_ST(uint16_t, (uint8_t *)&t147 + 98, 0);
                        GM_ST(uint32_t, (uint8_t *)&t147 + 100, 0);
                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t147 + 0), t145);
                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t147 + 48), t146);
                        GM_ST(uint8_t, ((uint8_t *)&t147 + 96), t144);
                        gm_tl874t2atnlh3 t148 = gm_l7;
                        gm_tvuahu231phf3 t149;
                        GM_ST(uint8_t, (uint8_t *)&t149 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t149 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t149 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_tj632li0vm9id, ((uint8_t *)&t149 + 8), t147);
                        void * t150 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t143, &t149, t148);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l31 = t150;
                    }
                    goto gm_lb1;
                }
gm_lb13:;
            }
            {
                {
                    uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t152 = (uint8_t)(t151 == ((uint8_t)5ULL));
                    if (!t152) {
                        goto gm_lb14;
                    }
                    void * t153 = GM_LD(void *, ((((uint8_t *)t46) + 8) + 8));
                    gm_l16 = t153;
                    {
                        {
                            {
                                void * t154 = gm_l5;
                                gm_t88rcucg1b7uk t155 = gm_l6;
                                gm_f_kind_jcnt4hm((void *)&gm_l42, t154, GM_CONV(gm_csguankko4lmhd, t155));
                            }
                            uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                            uint8_t t157 = (uint8_t)(t156 == ((uint8_t)14ULL));
                            if (!t157) {
                                goto gm_lb16;
                            }
                            gm_t88rcucg1b7uk t158 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l42) + 8));
                            gm_l17 = t158;
                            void * t159 = gm_l0;
                            void * t160 = gm_l16;
                            gm_t88rcucg1b7uk t161 = gm_l17;
                            gm_t9qkh0rsooc8d t162 = gm_l3;
                            void * t163 = gm_l4;
                            void * t164 = gm_f_pattern_5gn6kid_sso7d0d((void *)NULL, cx, NULL, t159, t160, t161, t162, t163);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t164;
                            {
                                gm_t88rcucg1b7uk t165 = gm_l6;
                                void * t166 = gm_l18;
                                gm_tl874t2atnlh3 t167 = gm_l7;
                                gm_tvuahu231phf3 t168;
                                memset(&t168, 0, sizeof t168);
                                GM_ST(uint8_t, ((uint8_t *)&t168 + 0), ((uint8_t)7ULL));
                                GM_ST(void *, ((uint8_t *)&t168 + 8), t166);
                                void * t169 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t165, &t168, t167);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l41 = t169;
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                        void * t170 = gm_l0;
                        gm_tl874t2atnlh3 t171 = gm_l7;
                        void * t172 = gm_l0;
                        gm_t88rcucg1b7uk t173 = gm_l6;
                        gm_b16_8 t174 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t172, t173);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t175;
                        GM_ST(gm_b16_8, ((uint8_t *)&t175 + 0), t174);
                        gm_b16_8 t176 = gm_f_format_npjtqgc_sso7d0d((void *)NULL, cx, NULL, t175);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
                        gm_b0_1 t178 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t170, t171, t177);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t179 = gm_l8;
                        F.ret = t179;
                        goto gm_fret;
                        gm_l41 = ((void *)0);
                    }
gm_lb15:;
                    void * t180 = gm_l41;
                    gm_l31 = t180;
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t181 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t182 = (uint8_t)(t181 == ((uint8_t)9ULL));
                    if (!t182) {
                        goto gm_lb17;
                    }
                    gm_b16_8 t183 = GM_LD(gm_b16_8, ((((uint8_t *)t46) + 8) + 8));
                    gm_l19 = t183;
                    {
                        {
                            {
                                void * t184 = gm_l5;
                                gm_t88rcucg1b7uk t185 = gm_l6;
                                gm_f_kind_jcnt4hm((void *)&gm_l44, t184, GM_CONV(gm_csguankko4lmhd, t185));
                            }
                            uint8_t t186 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                            uint8_t t187 = (uint8_t)(t186 == ((uint8_t)12ULL));
                            if (!t187) {
                                goto gm_lb19;
                            }
                            gm_b16_8 t188 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l44) + 8));
                            gm_l20 = t188;
                            gm_b16_8 t189 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l44) + 8) + 16));
                            gm_l21 = t189;
                            void * t190 = gm_l0;
                            gm_b16_8 t191 = gm_l19;
                            gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&t191));
                            gm_b16_8 t193 = gm_l20;
                            gm_b16_8 t194 = gm_l21;
                            gm_t9qkh0rsooc8d t195 = gm_l3;
                            void * t196 = gm_l4;
                            gm_tl874t2atnlh3 t197 = gm_l7;
                            gm_b16_8 t198 = gm_f_sub_patterns_jr84m36_sso7d0d((void *)NULL, cx, NULL, t190, t192, t193, t194, t195, t196, t197, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l22 = t198;
                            {
                                gm_t88rcucg1b7uk t199 = gm_l6;
                                gm_b16_8 t200 = gm_l22;
                                gm_tl874t2atnlh3 t201 = gm_l7;
                                gm_tvuahu231phf3 t202;
                                memset(&t202, 0, sizeof t202);
                                GM_ST(uint8_t, ((uint8_t *)&t202 + 0), ((uint8_t)9ULL));
                                GM_ST(gm_b16_8, ((uint8_t *)&t202 + 8), t200);
                                void * t203 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t199, &t202, t201);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l43 = t203;
                            }
                            goto gm_lb18;
                        }
gm_lb19:;
                        void * t204 = gm_l0;
                        gm_tl874t2atnlh3 t205 = gm_l7;
                        void * t206 = gm_l0;
                        gm_t88rcucg1b7uk t207 = gm_l6;
                        gm_b16_8 t208 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t206, t207);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t209;
                        GM_ST(gm_b16_8, ((uint8_t *)&t209 + 0), t208);
                        gm_b16_8 t210 = gm_f_format_chnm9ud_sso7d0d((void *)NULL, cx, NULL, t209);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&t210));
                        gm_b0_1 t212 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t204, t205, t211);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t213 = gm_l8;
                        F.ret = t213;
                        goto gm_fret;
                        gm_l43 = ((void *)0);
                    }
gm_lb18:;
                    void * t214 = gm_l43;
                    gm_l31 = t214;
                    goto gm_lb1;
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t215 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 0));
                    uint8_t t216 = (uint8_t)(t215 == ((uint8_t)8ULL));
                    if (!t216) {
                        goto gm_lb20;
                    }
                    {
                        memmove(((uint8_t *)&gm_l23), ((((uint8_t *)t46) + 8) + 8), 32);
                    }
                    void * t217 = gm_l0;
                    void * t218 = GM_LD(void *, (((uint8_t *)t217) + 384));
                    void * t219 = GM_LD(void *, ((uint8_t *)t218));
                    void * t220 = GM_LD(void *, (((uint8_t *)t219) + 8));
                    uint64_t t221 = gm_f_error_count_omtt6qd(t220);
                    gm_l24 = t221;
                    void * t222 = gm_l4;
                    uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)t222) + 8));
                    gm_l25 = t223;
                    {
                        void * t224 = gm_l0;
                        void * t225 = GM_LD(void *, ((uint8_t *)&gm_l23));
                        gm_t88rcucg1b7uk t226 = gm_l6;
                        gm_t9qkh0rsooc8d t227 = gm_l3;
                        void * t228 = gm_l4;
                        gm_tl874t2atnlh3 t229 = gm_l7;
                        void * t230 = gm_f_path_pattern_l6sl3lm_sso7d0d((void *)NULL, cx, NULL, t224, t225, &(*(gm_th2lqbo77pvsc *)(((uint8_t *)&gm_l23) + 8)), t226, t227, t228, t229);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l26 = t230;
                    }
                    {
                        {
                            {
                                void * t231 = gm_l26;
                                gm_tvuahu231phf3 t232 = GM_LD(gm_tvuahu231phf3, (((uint8_t *)t231) + 8));
                                uint8_t t233 = GM_LD(uint8_t, (((uint8_t *)&t232) + 0));
                                uint8_t t234 = (uint8_t)((t233 == ((uint8_t)0ULL)));
                                if (!t234) {
                                    goto gm_lb22;
                                }
                            }
                            void * t235 = gm_l0;
                            void * t236 = GM_LD(void *, (((uint8_t *)t235) + 384));
                            void * t237 = GM_LD(void *, ((uint8_t *)t236));
                            void * t238 = GM_LD(void *, (((uint8_t *)t237) + 8));
                            uint64_t t239 = gm_f_error_count_omtt6qd(t238);
                            uint64_t t240 = gm_l24;
                            uint8_t t241 = (t239 > t240);
                            if (!t241) {
                                goto gm_lb22;
                            }
                            void * t242 = gm_l4;
                            uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)t242) + 8));
                            uint64_t t244 = gm_l25;
                            uint8_t t245 = ((t243 == t244));
                            if (!t245) {
                                goto gm_lb22;
                            }
                            {
                                {
                                    uint8_t t246 = (uint8_t)(((((uint8_t *)&gm_l23) + 8))[16] != 0);
                                    if (!t246) {
                                        goto gm_lb24;
                                    }
                                    gm_b16_8 t247 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l23) + 8));
                                    gm_l27 = t247;
                                    gm_l29 = ((uint64_t)0ULL);
                                    uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                    gm_l28 = t248;
                                    {
                                        for (;;) {
                                            uint64_t t249 = gm_l29;
                                            uint64_t t250 = gm_l28;
                                            uint8_t t251 = (t249 < t250);
                                            if (!t251) {
                                                goto gm_lb25;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t252 = gm_l29;
                                                        gm_l30 = t252;
                                                        void * t253 = gm_l0;
                                                        void * t254 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                        uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                        uint64_t t256 = gm_l30;
                                                        void * t257 = (void *)((((uint8_t *)t254) + (uintptr_t)t256 * 120) + 40);
                                                        gm_t9qkh0rsooc8d t258 = gm_l3;
                                                        void * t259 = gm_l4;
                                                        gm_b0_1 t260 = gm_f_bind_unchecked_5nngm43_sso7d0d((void *)NULL, cx, NULL, t253, t257, t258, t259);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb28;
                                                    }
gm_lb29:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 179, 21);
                                                }
gm_lb28:;
                                            }
gm_lb27:;
                                            uint64_t t261 = gm_l29;
                                            uint64_t t262 = (uint64_t)((uint64_t)t261 + (uint64_t)((uint64_t)1ULL));
                                            gm_l29 = t262;
                                        }
                                    }
gm_lb25:;
                                    goto gm_lb23;
                                }
gm_lb24:;
                            }
gm_lb23:;
                            goto gm_lb21;
                        }
gm_lb22:;
                    }
gm_lb21:;
                    void * t263 = gm_l26;
                    gm_l31 = t263;
                    goto gm_lb1;
                }
gm_lb20:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 133, 5);
            }
        }
gm_lb1:;
    }
    {
        void * t264 = gm_l31;
        F.ret = t264;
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
__attribute__((aligned(4))) void gm_f_pattern_int_pp4f5ak(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_pattern_int_pp4f5ak F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    void * gm_l4; /* l */
    void * gm_l5; /* operand */
    void * gm_l6; /* l */
    void * gm_l11; /* base */
    void * gm_l12; /* c */
    GM_STACK_CHECK(&F, 735u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l14;
    gm_tf5srh4mp4b3i gm_l15;
    void * gm_l16;
    uint8_t gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    {
        gm_f_zero_s25l990((void *)&F.l3, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t22 = gm_l1;
    {
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)0ULL));
            if (!t24) {
                goto gm_lb2;
            }
            void * t25 = GM_LD(void *, ((((uint8_t *)t22) + 8) + 8));
            gm_l4 = t25;
            void * t26 = gm_l0;
            void * t27 = gm_l4;
            void * t28 = gm_l1;
            gm_tl874t2atnlh3 t29 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t28) + 80));
            gm_b0_1 t30 = gm_f_note_char_u3pd81h((void *)NULL, cx, NULL, t26, t27, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t31 = gm_l4;
            memmove(((uint8_t *)&F.l3), ((uint8_t *)t31), 48);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)12ULL));
            if (!t33) {
                goto gm_lb3;
            }
            uint8_t t34 = GM_LD(uint8_t, (((((uint8_t *)t22) + 8) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
            if (!t35) {
                goto gm_lb3;
            }
            void * t36 = GM_LD(void *, (((((uint8_t *)t22) + 8) + 8) + 8));
            gm_l5 = t36;
            {
                {
                    void * t37 = gm_l5;
                    uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t37) + 8) + 0));
                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)0ULL));
                    if (!t39) {
                        goto gm_lb5;
                    }
                    void * t40 = GM_LD(void *, ((((uint8_t *)t37) + 8) + 8));
                    gm_l6 = t40;
                    {
                        void * t41 = gm_l6;
                        gm_tbil905j7kv47 t42 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)t41));
                        gm_f_neg_agd5c5k((void *)&F.l3, (void *)NULL, cx, NULL, &t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                void * t43 = gm_l0;
                void * t44 = gm_l5;
                gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t44) + 80));
                gm_b16_8 t46;
                GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s89j7s4avcmfs));
                GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(27));
                gm_b0_1 t47 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t43, t45, t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
                goto gm_fdone;
            }
gm_lb4:;
            goto gm_lb1;
        }
gm_lb3:;
        {
            void * t48 = gm_l0;
            void * t49 = gm_l1;
            gm_f_try_untyped_8j8up35((void *)&F.l7, (void *)NULL, cx, NULL, t48, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t50 = (uint8_t)((((uint8_t *)&F.l7))[112] != 0);
                    if (!t50) {
                        goto gm_lb8;
                    }
                    {
                        memmove(((uint8_t *)&F.l8), ((uint8_t *)&F.l7), 112);
                    }
                    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)0ULL));
                    if (!t52) {
                        goto gm_lb8;
                    }
                    {
                        memmove(((uint8_t *)&F.l9), (((uint8_t *)&F.l8) + 8), 104);
                    }
                    uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 0));
                    uint8_t t54 = (uint8_t)(t53 == ((uint8_t)0ULL));
                    if (!t54) {
                        goto gm_lb8;
                    }
                    {
                        memmove(((uint8_t *)&F.l10), (((uint8_t *)&F.l9) + 8), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l3), ((uint8_t *)&F.l10), 48);
                    }
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    {
                        void * t55 = gm_l1;
                        uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)t55) + 8) + 0));
                        uint8_t t57 = (uint8_t)(t56 == ((uint8_t)21ULL));
                        if (!t57) {
                            goto gm_lb10;
                        }
                        void * t58 = GM_LD(void *, ((((uint8_t *)t55) + 8) + 8));
                        gm_l11 = t58;
                        void * t59 = gm_l0;
                        void * t60 = gm_l11;
                        gm_tf5srh4mp4b3i t61 = gm_f_module_of_n0d5f6n((void *)NULL, cx, NULL, t59, t60);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l15 = t61;
                        {
                            {
                                uint8_t t62 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                                if (t62) {
                                    goto gm_lb12;
                                }
                                gm_l14 = ((uint8_t)0);
                                goto gm_lb11;
                            }
gm_lb12:;
                            {
                                gm_l14 = ((uint8_t)1);
                                goto gm_lb11;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 254, 52);
                        }
gm_lb11:;
                        uint8_t t63 = gm_l14;
                        if (!t63) {
                            goto gm_lb10;
                        }
                        void * t64 = gm_l0;
                        void * t65 = gm_l1;
                        gm_t88rcucg1b7uk t66 = gm_l2;
                        void * t67 = gm_f_const_pattern_value_kf1he7o((void *)NULL, cx, NULL, t64, t65, t66);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l16 = t67;
                        uint8_t t68 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
                        if (t68) {
                            void * t69 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            gm_l12 = t69;
                        } else {
                            memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
                            goto gm_fdone;
                        }
                        {
                            {
                                {
                                    void * t70 = gm_l12;
                                    uint8_t t71 = GM_LD(uint8_t, ((((uint8_t *)t70) + 8) + 0));
                                    uint8_t t72 = (uint8_t)(t71 == ((uint8_t)0ULL));
                                    if (!t72) {
                                        goto gm_lb15;
                                    }
                                    memmove(((uint8_t *)&F.l13), ((((uint8_t *)t70) + 8) + 8), 48);
                                }
                                {
                                    memmove(((uint8_t *)&F.l3), ((uint8_t *)&F.l13), 48);
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                            memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
                            goto gm_fdone;
                        }
gm_lb14:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    void * t73 = gm_l0;
                    void * t74 = gm_l1;
                    gm_tl874t2atnlh3 t75 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t74) + 80));
                    gm_b16_8 t76;
                    GM_ST(void *, (uint8_t *)&t76, (void *)(gm_setnqjs5cth99));
                    GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(44));
                    gm_b0_1 t77 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t73, t75, t76);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
                    goto gm_fdone;
                }
gm_lb9:;
            }
gm_lb7:;
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 238, 5);
    }
gm_lb1:;
    {
        {
            {
                void * t78 = gm_l0;
                void * t79 = GM_LD(void *, (((uint8_t *)t78) + 384));
                void * t80 = (void *)(((uint8_t *)t79) + 8);
                gm_t88rcucg1b7uk t81 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l18, t80, GM_CONV(gm_csguankko4lmhd, t81));
            }
            {
                {
                    uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)24ULL));
                    if (!t83) {
                        goto gm_lb19;
                    }
                    gm_l17 = ((uint8_t)0);
                    goto gm_lb18;
                }
gm_lb19:;
                {
                    gm_l17 = ((uint8_t)1);
                    goto gm_lb18;
                }
gm_lb20:;
                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 266, 8);
            }
gm_lb18:;
            uint8_t t84 = gm_l17;
            if (!t84) {
                goto gm_lb17;
            }
            {
                void * t85 = gm_l0;
                void * t86 = GM_LD(void *, (((uint8_t *)t85) + 384));
                gm_t88rcucg1b7uk t87 = gm_l2;
                uint8_t t88 = gm_f_int_fits_imbqv0c((void *)NULL, cx, NULL, t86, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l3)), t87);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t89 = (uint8_t)!t88;
                if (!t89) {
                    goto gm_lb17;
                }
            }
            {
                void * t90 = gm_l0;
                void * t91 = gm_l1;
                gm_tl874t2atnlh3 t92 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t91) + 80));
                gm_b16_8 t93 = gm_f_show_int_ub6npub((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l3)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t94 = gm_l0;
                gm_t88rcucg1b7uk t95 = gm_l2;
                gm_b16_8 t96 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t94, t95);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t97;
                GM_ST(gm_b16_8, ((uint8_t *)&t97 + 0), t93);
                GM_ST(gm_b16_8, ((uint8_t *)&t97 + 16), t96);
                gm_b16_8 t98 = gm_f_format_qm09p7m((void *)NULL, cx, NULL, &t97);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&t98));
                gm_b0_1 t100 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t90, t92, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
                goto gm_fdone;
            }
        }
gm_lb17:;
    }
gm_lb16:;
    {
        gm_tbil905j7kv47 t101 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out) + 52, 0);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out)), t101);
        ((uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out))[48] = 1;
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
__attribute__((aligned(4))) void gm_f_pattern_int_pp4f5ak_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_pattern_int_pp4f5ak F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    void * gm_l4; /* l */
    void * gm_l5; /* operand */
    void * gm_l6; /* l */
    void * gm_l11; /* base */
    void * gm_l12; /* c */
    GM_STACK_CHECK(&F, 735u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l14;
    gm_tf5srh4mp4b3i gm_l15;
    void * gm_l16;
    uint8_t gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    {
        gm_f_zero_s25l990_sso7d0d((void *)&F.l3, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t22 = gm_l1;
    {
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)0ULL));
            if (!t24) {
                goto gm_lb2;
            }
            void * t25 = GM_LD(void *, ((((uint8_t *)t22) + 8) + 8));
            gm_l4 = t25;
            void * t26 = gm_l0;
            void * t27 = gm_l4;
            void * t28 = gm_l1;
            gm_tl874t2atnlh3 t29 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t28) + 80));
            gm_b0_1 t30 = gm_f_note_char_u3pd81h_sso7d0d((void *)NULL, cx, NULL, t26, t27, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t31 = gm_l4;
            memmove(((uint8_t *)&F.l3), ((uint8_t *)t31), 48);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)12ULL));
            if (!t33) {
                goto gm_lb3;
            }
            uint8_t t34 = GM_LD(uint8_t, (((((uint8_t *)t22) + 8) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
            if (!t35) {
                goto gm_lb3;
            }
            void * t36 = GM_LD(void *, (((((uint8_t *)t22) + 8) + 8) + 8));
            gm_l5 = t36;
            {
                {
                    void * t37 = gm_l5;
                    uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t37) + 8) + 0));
                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)0ULL));
                    if (!t39) {
                        goto gm_lb5;
                    }
                    void * t40 = GM_LD(void *, ((((uint8_t *)t37) + 8) + 8));
                    gm_l6 = t40;
                    {
                        void * t41 = gm_l6;
                        gm_tbil905j7kv47 t42 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)t41));
                        gm_f_neg_agd5c5k_sso7d0d((void *)&F.l3, (void *)NULL, cx, NULL, &t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                void * t43 = gm_l0;
                void * t44 = gm_l5;
                gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t44) + 80));
                gm_b16_8 t46;
                GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s89j7s4avcmfs));
                GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(27));
                gm_b0_1 t47 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t43, t45, t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
                goto gm_fdone;
            }
gm_lb4:;
            goto gm_lb1;
        }
gm_lb3:;
        {
            void * t48 = gm_l0;
            void * t49 = gm_l1;
            gm_f_try_untyped_8j8up35_sso7d0d((void *)&F.l7, (void *)NULL, cx, NULL, t48, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t50 = (uint8_t)((((uint8_t *)&F.l7))[112] != 0);
                    if (!t50) {
                        goto gm_lb8;
                    }
                    {
                        memmove(((uint8_t *)&F.l8), ((uint8_t *)&F.l7), 112);
                    }
                    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)0ULL));
                    if (!t52) {
                        goto gm_lb8;
                    }
                    {
                        memmove(((uint8_t *)&F.l9), (((uint8_t *)&F.l8) + 8), 104);
                    }
                    uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 0));
                    uint8_t t54 = (uint8_t)(t53 == ((uint8_t)0ULL));
                    if (!t54) {
                        goto gm_lb8;
                    }
                    {
                        memmove(((uint8_t *)&F.l10), (((uint8_t *)&F.l9) + 8), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l3), ((uint8_t *)&F.l10), 48);
                    }
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    {
                        void * t55 = gm_l1;
                        uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)t55) + 8) + 0));
                        uint8_t t57 = (uint8_t)(t56 == ((uint8_t)21ULL));
                        if (!t57) {
                            goto gm_lb10;
                        }
                        void * t58 = GM_LD(void *, ((((uint8_t *)t55) + 8) + 8));
                        gm_l11 = t58;
                        void * t59 = gm_l0;
                        void * t60 = gm_l11;
                        gm_tf5srh4mp4b3i t61 = gm_f_module_of_n0d5f6n_sso7d0d((void *)NULL, cx, NULL, t59, t60);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l15 = t61;
                        {
                            {
                                uint8_t t62 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                                if (t62) {
                                    goto gm_lb12;
                                }
                                gm_l14 = ((uint8_t)0);
                                goto gm_lb11;
                            }
gm_lb12:;
                            {
                                gm_l14 = ((uint8_t)1);
                                goto gm_lb11;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 254, 52);
                        }
gm_lb11:;
                        uint8_t t63 = gm_l14;
                        if (!t63) {
                            goto gm_lb10;
                        }
                        void * t64 = gm_l0;
                        void * t65 = gm_l1;
                        gm_t88rcucg1b7uk t66 = gm_l2;
                        void * t67 = gm_f_const_pattern_value_kf1he7o_sso7d0d((void *)NULL, cx, NULL, t64, t65, t66);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l16 = t67;
                        uint8_t t68 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
                        if (t68) {
                            void * t69 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            gm_l12 = t69;
                        } else {
                            memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
                            goto gm_fdone;
                        }
                        {
                            {
                                {
                                    void * t70 = gm_l12;
                                    uint8_t t71 = GM_LD(uint8_t, ((((uint8_t *)t70) + 8) + 0));
                                    uint8_t t72 = (uint8_t)(t71 == ((uint8_t)0ULL));
                                    if (!t72) {
                                        goto gm_lb15;
                                    }
                                    memmove(((uint8_t *)&F.l13), ((((uint8_t *)t70) + 8) + 8), 48);
                                }
                                {
                                    memmove(((uint8_t *)&F.l3), ((uint8_t *)&F.l13), 48);
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                            memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
                            goto gm_fdone;
                        }
gm_lb14:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    void * t73 = gm_l0;
                    void * t74 = gm_l1;
                    gm_tl874t2atnlh3 t75 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t74) + 80));
                    gm_b16_8 t76;
                    GM_ST(void *, (uint8_t *)&t76, (void *)(gm_setnqjs5cth99));
                    GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(44));
                    gm_b0_1 t77 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t73, t75, t76);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
                    goto gm_fdone;
                }
gm_lb9:;
            }
gm_lb7:;
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 238, 5);
    }
gm_lb1:;
    {
        {
            {
                void * t78 = gm_l0;
                void * t79 = GM_LD(void *, (((uint8_t *)t78) + 384));
                void * t80 = (void *)(((uint8_t *)t79) + 8);
                gm_t88rcucg1b7uk t81 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l18, t80, GM_CONV(gm_csguankko4lmhd, t81));
            }
            {
                {
                    uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)24ULL));
                    if (!t83) {
                        goto gm_lb19;
                    }
                    gm_l17 = ((uint8_t)0);
                    goto gm_lb18;
                }
gm_lb19:;
                {
                    gm_l17 = ((uint8_t)1);
                    goto gm_lb18;
                }
gm_lb20:;
                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 266, 8);
            }
gm_lb18:;
            uint8_t t84 = gm_l17;
            if (!t84) {
                goto gm_lb17;
            }
            {
                void * t85 = gm_l0;
                void * t86 = GM_LD(void *, (((uint8_t *)t85) + 384));
                gm_t88rcucg1b7uk t87 = gm_l2;
                uint8_t t88 = gm_f_int_fits_imbqv0c_sso7d0d((void *)NULL, cx, NULL, t86, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l3)), t87);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t89 = (uint8_t)!t88;
                if (!t89) {
                    goto gm_lb17;
                }
            }
            {
                void * t90 = gm_l0;
                void * t91 = gm_l1;
                gm_tl874t2atnlh3 t92 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t91) + 80));
                gm_b16_8 t93 = gm_f_show_int_ub6npub_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l3)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t94 = gm_l0;
                gm_t88rcucg1b7uk t95 = gm_l2;
                gm_b16_8 t96 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t94, t95);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t97;
                GM_ST(gm_b16_8, ((uint8_t *)&t97 + 0), t93);
                GM_ST(gm_b16_8, ((uint8_t *)&t97 + 16), t96);
                gm_b16_8 t98 = gm_f_format_qm09p7m_sso7d0d((void *)NULL, cx, NULL, &t97);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&t98));
                gm_b0_1 t100 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t90, t92, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
                goto gm_fdone;
            }
        }
gm_lb17:;
    }
gm_lb16:;
    {
        gm_tbil905j7kv47 t101 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out) + 52, 0);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out)), t101);
        ((uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out))[48] = 1;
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
__attribute__((aligned(4))) void * gm_f_payload_pattern_28pvmeh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tkn42u7na3t81 a1, const void * a2, const void * a3, gm_t9qkh0rsooc8d a4, void * a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_payload_pattern_28pvmeh F;
    void * gm_l0; /* cx */
    gm_tkn42u7na3t81 gm_l1; /* payload_ty */
    gm_t08olq97rscn3 gm_l2; /* vname */
    gm_th2lqbo77pvsc gm_l3; /* args0 */
    gm_t9qkh0rsooc8d gm_l4; /* ctx */
    void * gm_l5; /* binds */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_t88rcucg1b7uk gm_l7; /* pt */
    gm_b16_8 gm_l9; /* args */
    uint8_t gm_l10; /* one */
    gm_b16_8 gm_l11; /* elems */
    gm_b16_8 gm_l12; /* names */
    gm_b16_8 gm_l13; /* fs */
    GM_STACK_CHECK(&F, 1630u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_tlehlk3mrhb8h gm_l17;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l1))[4] != 0);
    if (t14) {
        gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l1));
        gm_l7 = t15;
    } else {
        {
            {
                uint8_t t16 = (uint8_t)((((uint8_t *)a3))[16] != 0);
                if (t16) {
                    goto gm_lb2;
                }
                gm_l14 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l14 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 482, 12);
        }
gm_lb1:;
        uint8_t t17 = gm_l14;
        if (t17) {
            void * t18 = gm_l0;
            gm_tl874t2atnlh3 t19 = gm_l6;
            gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            gm_tnpifv20irnph t21;
            GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
            gm_b16_8 t22 = gm_f_format_ktbu9b9((void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_b0_1 t24 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t18, t19, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        F.ret = ((void *)0);
        goto gm_fret;
    }
    uint8_t t25 = (uint8_t)((((uint8_t *)a3))[16] != 0);
    if (t25) {
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)a3));
        gm_l9 = t26;
    } else {
        gm_t9qkh0rsooc8d t27 = gm_l4;
        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&t27) + 0));
        uint8_t t29 = (uint8_t)(!(t28 == ((uint8_t)2ULL)));
        gm_t9qkh0rsooc8d t30;
        GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)2ULL));
        if (t29) {
            {
                gm_tl874t2atnlh3 t31 = gm_l6;
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_t6j6smj7qoctu t34;
                GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t32);
                GM_ST(gm_b16_8, ((uint8_t *)&t34 + 16), t33);
                gm_b16_8 t35 = gm_f_format_67q8e18((void *)NULL, cx, NULL, &t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
                gm_t4gut2c9fj1kt t37;
                gm_f_error_s6hn871((void *)&t37, (void *)NULL, cx, NULL, t31, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l8 = t37;
            }
            void * t38 = (void *)((uint8_t *)&F.l8);
            gm_b16_8 t39;
            GM_ST(void *, (uint8_t *)&t39, (void *)(gm_s297r0ooe1bmq));
            GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(28));
            uint32_t t40 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
            uint32_t t41 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
            uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
            gm_tl874t2atnlh3 t43;
            GM_ST(uint32_t, ((uint8_t *)&t43 + 0), t40);
            GM_ST(uint32_t, ((uint8_t *)&t43 + 4), t41);
            GM_ST(uint32_t, ((uint8_t *)&t43 + 8), t42);
            gm_b16_8 t44;
            GM_ST(void *, (uint8_t *)&t44, (void *)(gm_s9d2uvo0cndd7));
            GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(3));
            gm_b0_1 t45 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t38, t39, t43, t44);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t46 = gm_l0;
                void * t47 = GM_LD(void *, (((uint8_t *)t46) + 384));
                gm_b0_1 t48 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t47, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
        F.ret = ((void *)0);
        goto gm_fret;
    }
    gm_b16_8 t49 = gm_l9;
    gm_l9 = t49;
    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
    uint8_t t51 = ((t50 == ((uint64_t)1ULL)));
    if (t51) {
        void * t52 = GM_LD(void *, ((uint8_t *)&gm_l9));
        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t53, gm_srcsk3h2du2ldnc, 493, 30);
        {
            {
                uint8_t t54 = (uint8_t)(((((uint8_t *)t52) + (uintptr_t)((uint64_t)0ULL) * 120))[32] != 0);
                if (t54) {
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
            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 493, 30);
        }
gm_lb4:;
        uint8_t t55 = gm_l16;
        gm_l15 = t55;
    } else {
        gm_l15 = ((uint8_t)0);
    }
    uint8_t t56 = gm_l15;
    gm_l10 = t56;
    {
        {
            uint8_t t57 = gm_l10;
            if (!t57) {
                goto gm_lb8;
            }
            {
                void * t58 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t59, gm_srcsk3h2du2ldnc, 495, 16);
                gm_t672h5ilhuiqu t60 = GM_LD(gm_t672h5ilhuiqu, (((((uint8_t *)t58) + (uintptr_t)((uint64_t)0ULL) * 120) + 40) + 8));
                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&t60) + 0));
                uint8_t t62 = (uint8_t)((t61 == ((uint8_t)0ULL)));
                if (!t62) {
                    goto gm_lb8;
                }
            }
            {
                gm_t88rcucg1b7uk t63 = gm_l7;
                gm_tl874t2atnlh3 t64 = gm_l6;
                gm_tvuahu231phf3 t65;
                memset(&t65, 0, sizeof t65);
                GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)0ULL));
                void * t66 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t63, &t65, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t66;
                goto gm_fret;
            }
        }
gm_lb8:;
    }
gm_lb7:;
    {
        {
            {
                void * t67 = gm_l0;
                void * t68 = GM_LD(void *, (((uint8_t *)t67) + 384));
                void * t69 = (void *)(((uint8_t *)t68) + 8);
                gm_t88rcucg1b7uk t70 = gm_l7;
                gm_f_kind_jcnt4hm((void *)&gm_l17, t69, GM_CONV(gm_csguankko4lmhd, t70));
            }
            uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
            uint8_t t72 = (uint8_t)(t71 == ((uint8_t)12ULL));
            if (!t72) {
                goto gm_lb10;
            }
            gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l17) + 8));
            gm_l11 = t73;
            gm_b16_8 t74 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l17) + 8) + 16));
            gm_l12 = t74;
            {
                {
                    uint8_t t75 = gm_l10;
                    if (!t75) {
                        goto gm_lb12;
                    }
                    uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t77 = (!(t76 == ((uint64_t)1ULL)));
                    if (!t77) {
                        goto gm_lb12;
                    }
                    void * t78 = gm_l0;
                    void * t79 = GM_LD(void *, ((uint8_t *)&gm_l9));
                    uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t80, gm_srcsk3h2du2ldnc, 499, 60);
                    void * t81 = (void *)((((uint8_t *)t79) + (uintptr_t)((uint64_t)0ULL) * 120) + 40);
                    gm_t88rcucg1b7uk t82 = gm_l7;
                    gm_t9qkh0rsooc8d t83 = gm_l4;
                    void * t84 = gm_l5;
                    void * t85 = gm_f_pattern_5gn6kid((void *)NULL, cx, NULL, t78, t81, t82, t83, t84);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t85;
                    goto gm_fret;
                }
gm_lb12:;
            }
gm_lb11:;
            void * t86 = gm_l0;
            gm_b16_8 t87 = gm_l9;
            gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&t87));
            gm_b16_8 t89 = gm_l11;
            gm_b16_8 t90 = gm_l12;
            gm_t9qkh0rsooc8d t91 = gm_l4;
            void * t92 = gm_l5;
            gm_tl874t2atnlh3 t93 = gm_l6;
            gm_b16_8 t94 = gm_f_sub_patterns_jr84m36((void *)NULL, cx, NULL, t86, t88, t89, t90, t91, t92, t93, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t94;
            {
                gm_t88rcucg1b7uk t95 = gm_l7;
                gm_b16_8 t96 = gm_l13;
                gm_tl874t2atnlh3 t97 = gm_l6;
                gm_tvuahu231phf3 t98;
                memset(&t98, 0, sizeof t98);
                GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)9ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t98 + 8), t96);
                void * t99 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t95, &t98, t97);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t99;
                goto gm_fret;
            }
        }
gm_lb10:;
    }
gm_lb9:;
    uint8_t t100 = gm_l10;
    uint8_t t101 = (uint8_t)!t100;
    if (t101) {
        void * t102 = gm_l0;
        gm_tl874t2atnlh3 t103 = gm_l6;
        gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        gm_tnpifv20irnph t105;
        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t104);
        gm_b16_8 t106 = gm_f_format_tn4egi5((void *)NULL, cx, NULL, t105);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
        gm_b0_1 t108 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t102, t103, t107);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
    uint8_t t110 = ((t109 == ((uint64_t)0ULL)));
    if (t110) {
        gm_t88rcucg1b7uk t111 = gm_l7;
        gm_tl874t2atnlh3 t112 = gm_l6;
        gm_tvuahu231phf3 t113;
        memset(&t113, 0, sizeof t113);
        GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)0ULL));
        void * t114 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t111, &t113, t112);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t114;
        goto gm_fret;
    }
    void * t115 = gm_l0;
    void * t116 = GM_LD(void *, ((uint8_t *)&gm_l9));
    uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t117, gm_srcsk3h2du2ldnc, 506, 17);
    void * t118 = (void *)((((uint8_t *)t116) + (uintptr_t)((uint64_t)0ULL) * 120) + 40);
    gm_t88rcucg1b7uk t119 = gm_l7;
    gm_t9qkh0rsooc8d t120 = gm_l4;
    void * t121 = gm_l5;
    void * t122 = gm_f_pattern_5gn6kid((void *)NULL, cx, NULL, t115, t118, t119, t120, t121);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t122;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_payload_pattern_28pvmeh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tkn42u7na3t81 a1, const void * a2, const void * a3, gm_t9qkh0rsooc8d a4, void * a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_payload_pattern_28pvmeh F;
    void * gm_l0; /* cx */
    gm_tkn42u7na3t81 gm_l1; /* payload_ty */
    gm_t08olq97rscn3 gm_l2; /* vname */
    gm_th2lqbo77pvsc gm_l3; /* args0 */
    gm_t9qkh0rsooc8d gm_l4; /* ctx */
    void * gm_l5; /* binds */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_t88rcucg1b7uk gm_l7; /* pt */
    gm_b16_8 gm_l9; /* args */
    uint8_t gm_l10; /* one */
    gm_b16_8 gm_l11; /* elems */
    gm_b16_8 gm_l12; /* names */
    gm_b16_8 gm_l13; /* fs */
    GM_STACK_CHECK(&F, 1630u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_tlehlk3mrhb8h gm_l17;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l1))[4] != 0);
    if (t14) {
        gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l1));
        gm_l7 = t15;
    } else {
        {
            {
                uint8_t t16 = (uint8_t)((((uint8_t *)a3))[16] != 0);
                if (t16) {
                    goto gm_lb2;
                }
                gm_l14 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l14 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 482, 12);
        }
gm_lb1:;
        uint8_t t17 = gm_l14;
        if (t17) {
            void * t18 = gm_l0;
            gm_tl874t2atnlh3 t19 = gm_l6;
            gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            gm_tnpifv20irnph t21;
            GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
            gm_b16_8 t22 = gm_f_format_ktbu9b9_sso7d0d((void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_b0_1 t24 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t18, t19, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        F.ret = ((void *)0);
        goto gm_fret;
    }
    uint8_t t25 = (uint8_t)((((uint8_t *)a3))[16] != 0);
    if (t25) {
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)a3));
        gm_l9 = t26;
    } else {
        gm_t9qkh0rsooc8d t27 = gm_l4;
        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&t27) + 0));
        uint8_t t29 = (uint8_t)(!(t28 == ((uint8_t)2ULL)));
        gm_t9qkh0rsooc8d t30;
        GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)2ULL));
        if (t29) {
            {
                gm_tl874t2atnlh3 t31 = gm_l6;
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_t6j6smj7qoctu t34;
                GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t32);
                GM_ST(gm_b16_8, ((uint8_t *)&t34 + 16), t33);
                gm_b16_8 t35 = gm_f_format_67q8e18_sso7d0d((void *)NULL, cx, NULL, &t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
                gm_t4gut2c9fj1kt t37;
                gm_f_error_s6hn871_sso7d0d((void *)&t37, (void *)NULL, cx, NULL, t31, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l8 = t37;
            }
            void * t38 = (void *)((uint8_t *)&F.l8);
            gm_b16_8 t39;
            GM_ST(void *, (uint8_t *)&t39, (void *)(gm_s297r0ooe1bmq));
            GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(28));
            uint32_t t40 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
            uint32_t t41 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
            uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
            gm_tl874t2atnlh3 t43;
            GM_ST(uint32_t, ((uint8_t *)&t43 + 0), t40);
            GM_ST(uint32_t, ((uint8_t *)&t43 + 4), t41);
            GM_ST(uint32_t, ((uint8_t *)&t43 + 8), t42);
            gm_b16_8 t44;
            GM_ST(void *, (uint8_t *)&t44, (void *)(gm_s9d2uvo0cndd7));
            GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(3));
            gm_b0_1 t45 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t38, t39, t43, t44);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t46 = gm_l0;
                void * t47 = GM_LD(void *, (((uint8_t *)t46) + 384));
                gm_b0_1 t48 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t47, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
        F.ret = ((void *)0);
        goto gm_fret;
    }
    gm_b16_8 t49 = gm_l9;
    gm_l9 = t49;
    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
    uint8_t t51 = ((t50 == ((uint64_t)1ULL)));
    if (t51) {
        void * t52 = GM_LD(void *, ((uint8_t *)&gm_l9));
        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t53, gm_srcsk3h2du2ldnc, 493, 30);
        {
            {
                uint8_t t54 = (uint8_t)(((((uint8_t *)t52) + (uintptr_t)((uint64_t)0ULL) * 120))[32] != 0);
                if (t54) {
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
            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 493, 30);
        }
gm_lb4:;
        uint8_t t55 = gm_l16;
        gm_l15 = t55;
    } else {
        gm_l15 = ((uint8_t)0);
    }
    uint8_t t56 = gm_l15;
    gm_l10 = t56;
    {
        {
            uint8_t t57 = gm_l10;
            if (!t57) {
                goto gm_lb8;
            }
            {
                void * t58 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t59, gm_srcsk3h2du2ldnc, 495, 16);
                gm_t672h5ilhuiqu t60 = GM_LD(gm_t672h5ilhuiqu, (((((uint8_t *)t58) + (uintptr_t)((uint64_t)0ULL) * 120) + 40) + 8));
                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&t60) + 0));
                uint8_t t62 = (uint8_t)((t61 == ((uint8_t)0ULL)));
                if (!t62) {
                    goto gm_lb8;
                }
            }
            {
                gm_t88rcucg1b7uk t63 = gm_l7;
                gm_tl874t2atnlh3 t64 = gm_l6;
                gm_tvuahu231phf3 t65;
                memset(&t65, 0, sizeof t65);
                GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)0ULL));
                void * t66 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t63, &t65, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t66;
                goto gm_fret;
            }
        }
gm_lb8:;
    }
gm_lb7:;
    {
        {
            {
                void * t67 = gm_l0;
                void * t68 = GM_LD(void *, (((uint8_t *)t67) + 384));
                void * t69 = (void *)(((uint8_t *)t68) + 8);
                gm_t88rcucg1b7uk t70 = gm_l7;
                gm_f_kind_jcnt4hm((void *)&gm_l17, t69, GM_CONV(gm_csguankko4lmhd, t70));
            }
            uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
            uint8_t t72 = (uint8_t)(t71 == ((uint8_t)12ULL));
            if (!t72) {
                goto gm_lb10;
            }
            gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l17) + 8));
            gm_l11 = t73;
            gm_b16_8 t74 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l17) + 8) + 16));
            gm_l12 = t74;
            {
                {
                    uint8_t t75 = gm_l10;
                    if (!t75) {
                        goto gm_lb12;
                    }
                    uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t77 = (!(t76 == ((uint64_t)1ULL)));
                    if (!t77) {
                        goto gm_lb12;
                    }
                    void * t78 = gm_l0;
                    void * t79 = GM_LD(void *, ((uint8_t *)&gm_l9));
                    uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t80, gm_srcsk3h2du2ldnc, 499, 60);
                    void * t81 = (void *)((((uint8_t *)t79) + (uintptr_t)((uint64_t)0ULL) * 120) + 40);
                    gm_t88rcucg1b7uk t82 = gm_l7;
                    gm_t9qkh0rsooc8d t83 = gm_l4;
                    void * t84 = gm_l5;
                    void * t85 = gm_f_pattern_5gn6kid_sso7d0d((void *)NULL, cx, NULL, t78, t81, t82, t83, t84);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t85;
                    goto gm_fret;
                }
gm_lb12:;
            }
gm_lb11:;
            void * t86 = gm_l0;
            gm_b16_8 t87 = gm_l9;
            gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&t87));
            gm_b16_8 t89 = gm_l11;
            gm_b16_8 t90 = gm_l12;
            gm_t9qkh0rsooc8d t91 = gm_l4;
            void * t92 = gm_l5;
            gm_tl874t2atnlh3 t93 = gm_l6;
            gm_b16_8 t94 = gm_f_sub_patterns_jr84m36_sso7d0d((void *)NULL, cx, NULL, t86, t88, t89, t90, t91, t92, t93, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t94;
            {
                gm_t88rcucg1b7uk t95 = gm_l7;
                gm_b16_8 t96 = gm_l13;
                gm_tl874t2atnlh3 t97 = gm_l6;
                gm_tvuahu231phf3 t98;
                memset(&t98, 0, sizeof t98);
                GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)9ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t98 + 8), t96);
                void * t99 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t95, &t98, t97);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t99;
                goto gm_fret;
            }
        }
gm_lb10:;
    }
gm_lb9:;
    uint8_t t100 = gm_l10;
    uint8_t t101 = (uint8_t)!t100;
    if (t101) {
        void * t102 = gm_l0;
        gm_tl874t2atnlh3 t103 = gm_l6;
        gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        gm_tnpifv20irnph t105;
        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t104);
        gm_b16_8 t106 = gm_f_format_tn4egi5_sso7d0d((void *)NULL, cx, NULL, t105);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
        gm_b0_1 t108 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t102, t103, t107);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
    uint8_t t110 = ((t109 == ((uint64_t)0ULL)));
    if (t110) {
        gm_t88rcucg1b7uk t111 = gm_l7;
        gm_tl874t2atnlh3 t112 = gm_l6;
        gm_tvuahu231phf3 t113;
        memset(&t113, 0, sizeof t113);
        GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)0ULL));
        void * t114 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t111, &t113, t112);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t114;
        goto gm_fret;
    }
    void * t115 = gm_l0;
    void * t116 = GM_LD(void *, ((uint8_t *)&gm_l9));
    uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t117, gm_srcsk3h2du2ldnc, 506, 17);
    void * t118 = (void *)((((uint8_t *)t116) + (uintptr_t)((uint64_t)0ULL) * 120) + 40);
    gm_t88rcucg1b7uk t119 = gm_l7;
    gm_t9qkh0rsooc8d t120 = gm_l4;
    void * t121 = gm_l5;
    void * t122 = gm_f_pattern_5gn6kid_sso7d0d((void *)NULL, cx, NULL, t115, t118, t119, t120, t121);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t122;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_shape_pattern_622oq5u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4) {
    struct gm_fr_shape_pattern_622oq5u F;
    void * gm_l0; /* cx */
    void * gm_l1; /* p */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_t9qkh0rsooc8d gm_l3; /* ctx */
    void * gm_l4; /* binds */
    void * gm_l5; /* tys */
    void * gm_l6; /* inner */
    gm_t88rcucg1b7uk gm_l7; /* t */
    void * gm_l9; /* inner */
    gm_t88rcucg1b7uk gm_l10; /* ok */
    GM_STACK_CHECK(&F, 1945u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l12;
    void * gm_l13;
    gm_tlehlk3mrhb8h gm_l14;
    uint8_t gm_l15;
    gm_tlehlk3mrhb8h gm_l16;
    void * gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    uint8_t gm_l19;
    gm_tlehlk3mrhb8h gm_l20;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 384));
    void * t18 = (void *)(((uint8_t *)t17) + 8);
    gm_l5 = t18;
    void * t19 = gm_l1;
    {
        {
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)6ULL));
            if (!t21) {
                goto gm_lb2;
            }
            void * t22 = GM_LD(void *, ((((uint8_t *)t19) + 8) + 8));
            gm_l6 = t22;
            {
                {
                    {
                        void * t23 = gm_l5;
                        gm_t88rcucg1b7uk t24 = gm_l2;
                        gm_f_kind_jcnt4hm((void *)&gm_l14, t23, GM_CONV(gm_csguankko4lmhd, t24));
                    }
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)13ULL));
                    if (!t26) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 8));
                    gm_l7 = t27;
                    {
                        gm_t88rcucg1b7uk t28 = gm_l2;
                        void * t29 = gm_l0;
                        void * t30 = gm_l6;
                        gm_t88rcucg1b7uk t31 = gm_l7;
                        gm_t9qkh0rsooc8d t32 = gm_l3;
                        void * t33 = gm_l4;
                        void * t34 = gm_f_pattern_5gn6kid((void *)NULL, cx, NULL, t29, t30, t31, t32, t33);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t35 = gm_l1;
                        gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t35) + 48));
                        gm_tvuahu231phf3 t37;
                        memset(&t37, 0, sizeof t37);
                        GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)5ULL));
                        GM_ST(void *, ((uint8_t *)&t37 + 8), t34);
                        void * t38 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t28, &t37, t36);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t38;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    void * t39 = gm_l1;
                    gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t39) + 48));
                    void * t41 = gm_l0;
                    gm_t88rcucg1b7uk t42 = gm_l2;
                    gm_b16_8 t43 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t41, t42);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t44;
                    GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t43);
                    gm_b16_8 t45 = gm_f_format_7gj4ti9((void *)NULL, cx, NULL, t44);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
                    gm_t4gut2c9fj1kt t47;
                    gm_f_error_s6hn871((void *)&t47, (void *)NULL, cx, NULL, t40, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l8 = t47;
                }
                {
                    void * t48 = gm_l5;
                    gm_t88rcucg1b7uk t49 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l16, t48, GM_CONV(gm_csguankko4lmhd, t49));
                }
                {
                    {
                        uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
                        uint8_t t51 = (uint8_t)(t50 == ((uint8_t)14ULL));
                        if (!t51) {
                            goto gm_lb6;
                        }
                        gm_l15 = ((uint8_t)1);
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        gm_l15 = ((uint8_t)0);
                        goto gm_lb5;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 86, 20);
                }
gm_lb5:;
                uint8_t t52 = gm_l15;
                if (t52) {
                    void * t53 = (void *)((uint8_t *)&F.l8);
                    gm_b16_8 t54;
                    GM_ST(void *, (uint8_t *)&t54, (void *)(gm_s3sv7ungvk2dm));
                    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(9));
                    void * t55 = gm_l1;
                    uint32_t t56 = GM_LD(uint32_t, (((uint8_t *)t55) + 48));
                    void * t57 = gm_l1;
                    uint32_t t58 = GM_LD(uint32_t, ((((uint8_t *)t57) + 48) + 8));
                    uint32_t x61 = t58;
                    uint32_t r59 = (uint32_t)(x61 - ((uint32_t)1ULL)); bool o60 = r59 > x61;
                    if (o60) gm_trap("integer overflow in `-`", gm_srcsk3h2du2ldnc, 86, 107);
                    uint32_t t62 = r59;
                    void * t63 = gm_l1;
                    uint32_t t64 = GM_LD(uint32_t, ((((uint8_t *)t63) + 48) + 8));
                    gm_tl874t2atnlh3 t65;
                    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t56);
                    GM_ST(uint32_t, ((uint8_t *)&t65 + 4), t62);
                    GM_ST(uint32_t, ((uint8_t *)&t65 + 8), t64);
                    gm_b16_8 t66;
                    GM_ST(void *, (uint8_t *)&t66, (void *)(gm_sf9a2kg3eo1gs));
                    GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(1));
                    gm_b0_1 t67 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t53, t54, t65, t66);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t68 = gm_l0;
                    void * t69 = GM_LD(void *, (((uint8_t *)t68) + 384));
                    gm_b0_1 t70 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t69, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t71 = gm_l0;
                void * t72 = gm_l6;
                gm_t9qkh0rsooc8d t73 = gm_l3;
                void * t74 = gm_l4;
                gm_b0_1 t75 = gm_f_bind_unchecked_5nngm43((void *)NULL, cx, NULL, t71, t72, t73, t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    gm_t88rcucg1b7uk t76 = gm_l2;
                    void * t77 = gm_l1;
                    gm_tl874t2atnlh3 t78 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t77) + 48));
                    gm_tvuahu231phf3 t79;
                    memset(&t79, 0, sizeof t79);
                    GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)0ULL));
                    void * t80 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t76, &t79, t78);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t80;
                    goto gm_fret;
                }
                gm_l13 = ((void *)0);
            }
gm_lb3:;
            void * t81 = gm_l13;
            gm_l12 = t81;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t82 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
            uint8_t t83 = (uint8_t)(t82 == ((uint8_t)7ULL));
            if (!t83) {
                goto gm_lb8;
            }
            void * t84 = GM_LD(void *, ((((uint8_t *)t19) + 8) + 8));
            gm_l9 = t84;
            {
                {
                    {
                        void * t85 = gm_l5;
                        gm_t88rcucg1b7uk t86 = gm_l2;
                        gm_f_kind_jcnt4hm((void *)&gm_l18, t85, GM_CONV(gm_csguankko4lmhd, t86));
                    }
                    uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t88 = (uint8_t)(t87 == ((uint8_t)14ULL));
                    if (!t88) {
                        goto gm_lb10;
                    }
                    gm_t88rcucg1b7uk t89 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l18) + 8) + 4));
                    gm_l10 = t89;
                    {
                        gm_t88rcucg1b7uk t90 = gm_l2;
                        void * t91 = gm_l0;
                        void * t92 = gm_l9;
                        gm_t88rcucg1b7uk t93 = gm_l10;
                        gm_t9qkh0rsooc8d t94 = gm_l3;
                        void * t95 = gm_l4;
                        void * t96 = gm_f_pattern_5gn6kid((void *)NULL, cx, NULL, t91, t92, t93, t94, t95);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t97 = gm_l1;
                        gm_tl874t2atnlh3 t98 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t97) + 48));
                        gm_tvuahu231phf3 t99;
                        memset(&t99, 0, sizeof t99);
                        GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)6ULL));
                        GM_ST(void *, ((uint8_t *)&t99 + 8), t96);
                        void * t100 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t90, &t99, t98);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t100;
                    }
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    void * t101 = gm_l1;
                    gm_tl874t2atnlh3 t102 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t101) + 48));
                    void * t103 = gm_l0;
                    gm_t88rcucg1b7uk t104 = gm_l2;
                    gm_b16_8 t105 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t103, t104);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t106;
                    GM_ST(gm_b16_8, ((uint8_t *)&t106 + 0), t105);
                    gm_b16_8 t107 = gm_f_format_9dhbtp7((void *)NULL, cx, NULL, t106);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
                    gm_t4gut2c9fj1kt t109;
                    gm_f_error_s6hn871((void *)&t109, (void *)NULL, cx, NULL, t102, t108);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l11 = t109;
                }
                {
                    void * t110 = gm_l5;
                    gm_t88rcucg1b7uk t111 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l20, t110, GM_CONV(gm_csguankko4lmhd, t111));
                }
                {
                    {
                        uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                        uint8_t t113 = (uint8_t)(t112 == ((uint8_t)13ULL));
                        if (!t113) {
                            goto gm_lb12;
                        }
                        gm_l19 = ((uint8_t)1);
                        goto gm_lb11;
                    }
gm_lb12:;
                    {
                        gm_l19 = ((uint8_t)0);
                        goto gm_lb11;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 96, 20);
                }
gm_lb11:;
                uint8_t t114 = gm_l19;
                if (t114) {
                    void * t115 = (void *)((uint8_t *)&F.l11);
                    gm_b16_8 t116;
                    GM_ST(void *, (uint8_t *)&t116, (void *)(gm_sbb9s6r01b7r1));
                    GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(9));
                    void * t117 = gm_l1;
                    uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)t117) + 48));
                    void * t119 = gm_l1;
                    uint32_t t120 = GM_LD(uint32_t, ((((uint8_t *)t119) + 48) + 8));
                    uint32_t x123 = t120;
                    uint32_t r121 = (uint32_t)(x123 - ((uint32_t)1ULL)); bool o122 = r121 > x123;
                    if (o122) gm_trap("integer overflow in `-`", gm_srcsk3h2du2ldnc, 96, 109);
                    uint32_t t124 = r121;
                    void * t125 = gm_l1;
                    uint32_t t126 = GM_LD(uint32_t, ((((uint8_t *)t125) + 48) + 8));
                    gm_tl874t2atnlh3 t127;
                    GM_ST(uint32_t, ((uint8_t *)&t127 + 0), t118);
                    GM_ST(uint32_t, ((uint8_t *)&t127 + 4), t124);
                    GM_ST(uint32_t, ((uint8_t *)&t127 + 8), t126);
                    gm_b16_8 t128;
                    GM_ST(void *, (uint8_t *)&t128, (void *)(gm_sfqk3rro4g7t0));
                    GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(1));
                    gm_b0_1 t129 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t115, t116, t127, t128);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t130 = gm_l0;
                    void * t131 = GM_LD(void *, (((uint8_t *)t130) + 384));
                    gm_b0_1 t132 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t131, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l11)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t133 = gm_l0;
                void * t134 = gm_l9;
                gm_t9qkh0rsooc8d t135 = gm_l3;
                void * t136 = gm_l4;
                gm_b0_1 t137 = gm_f_bind_unchecked_5nngm43((void *)NULL, cx, NULL, t133, t134, t135, t136);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    gm_t88rcucg1b7uk t138 = gm_l2;
                    void * t139 = gm_l1;
                    gm_tl874t2atnlh3 t140 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t139) + 48));
                    gm_tvuahu231phf3 t141;
                    memset(&t141, 0, sizeof t141);
                    GM_ST(uint8_t, ((uint8_t *)&t141 + 0), ((uint8_t)0ULL));
                    void * t142 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t138, &t141, t140);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t142;
                    goto gm_fret;
                }
                gm_l17 = ((void *)0);
            }
gm_lb9:;
            void * t143 = gm_l17;
            gm_l12 = t143;
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_l12 = ((void *)0);
            goto gm_lb1;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 82, 5);
    }
gm_lb1:;
    void * t144 = gm_l12;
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
__attribute__((aligned(4))) void * gm_f_shape_pattern_622oq5u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4) {
    struct gm_fr_shape_pattern_622oq5u F;
    void * gm_l0; /* cx */
    void * gm_l1; /* p */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_t9qkh0rsooc8d gm_l3; /* ctx */
    void * gm_l4; /* binds */
    void * gm_l5; /* tys */
    void * gm_l6; /* inner */
    gm_t88rcucg1b7uk gm_l7; /* t */
    void * gm_l9; /* inner */
    gm_t88rcucg1b7uk gm_l10; /* ok */
    GM_STACK_CHECK(&F, 1945u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l12;
    void * gm_l13;
    gm_tlehlk3mrhb8h gm_l14;
    uint8_t gm_l15;
    gm_tlehlk3mrhb8h gm_l16;
    void * gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    uint8_t gm_l19;
    gm_tlehlk3mrhb8h gm_l20;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 384));
    void * t18 = (void *)(((uint8_t *)t17) + 8);
    gm_l5 = t18;
    void * t19 = gm_l1;
    {
        {
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)6ULL));
            if (!t21) {
                goto gm_lb2;
            }
            void * t22 = GM_LD(void *, ((((uint8_t *)t19) + 8) + 8));
            gm_l6 = t22;
            {
                {
                    {
                        void * t23 = gm_l5;
                        gm_t88rcucg1b7uk t24 = gm_l2;
                        gm_f_kind_jcnt4hm((void *)&gm_l14, t23, GM_CONV(gm_csguankko4lmhd, t24));
                    }
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)13ULL));
                    if (!t26) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 8));
                    gm_l7 = t27;
                    {
                        gm_t88rcucg1b7uk t28 = gm_l2;
                        void * t29 = gm_l0;
                        void * t30 = gm_l6;
                        gm_t88rcucg1b7uk t31 = gm_l7;
                        gm_t9qkh0rsooc8d t32 = gm_l3;
                        void * t33 = gm_l4;
                        void * t34 = gm_f_pattern_5gn6kid_sso7d0d((void *)NULL, cx, NULL, t29, t30, t31, t32, t33);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t35 = gm_l1;
                        gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t35) + 48));
                        gm_tvuahu231phf3 t37;
                        memset(&t37, 0, sizeof t37);
                        GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)5ULL));
                        GM_ST(void *, ((uint8_t *)&t37 + 8), t34);
                        void * t38 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t28, &t37, t36);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t38;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    void * t39 = gm_l1;
                    gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t39) + 48));
                    void * t41 = gm_l0;
                    gm_t88rcucg1b7uk t42 = gm_l2;
                    gm_b16_8 t43 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t41, t42);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t44;
                    GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t43);
                    gm_b16_8 t45 = gm_f_format_7gj4ti9_sso7d0d((void *)NULL, cx, NULL, t44);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
                    gm_t4gut2c9fj1kt t47;
                    gm_f_error_s6hn871_sso7d0d((void *)&t47, (void *)NULL, cx, NULL, t40, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l8 = t47;
                }
                {
                    void * t48 = gm_l5;
                    gm_t88rcucg1b7uk t49 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l16, t48, GM_CONV(gm_csguankko4lmhd, t49));
                }
                {
                    {
                        uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
                        uint8_t t51 = (uint8_t)(t50 == ((uint8_t)14ULL));
                        if (!t51) {
                            goto gm_lb6;
                        }
                        gm_l15 = ((uint8_t)1);
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        gm_l15 = ((uint8_t)0);
                        goto gm_lb5;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 86, 20);
                }
gm_lb5:;
                uint8_t t52 = gm_l15;
                if (t52) {
                    void * t53 = (void *)((uint8_t *)&F.l8);
                    gm_b16_8 t54;
                    GM_ST(void *, (uint8_t *)&t54, (void *)(gm_s3sv7ungvk2dm));
                    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(9));
                    void * t55 = gm_l1;
                    uint32_t t56 = GM_LD(uint32_t, (((uint8_t *)t55) + 48));
                    void * t57 = gm_l1;
                    uint32_t t58 = GM_LD(uint32_t, ((((uint8_t *)t57) + 48) + 8));
                    uint32_t x61 = t58;
                    uint32_t r59 = (uint32_t)(x61 - ((uint32_t)1ULL)); bool o60 = r59 > x61;
                    if (o60) gm_trap("integer overflow in `-`", gm_srcsk3h2du2ldnc, 86, 107);
                    uint32_t t62 = r59;
                    void * t63 = gm_l1;
                    uint32_t t64 = GM_LD(uint32_t, ((((uint8_t *)t63) + 48) + 8));
                    gm_tl874t2atnlh3 t65;
                    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t56);
                    GM_ST(uint32_t, ((uint8_t *)&t65 + 4), t62);
                    GM_ST(uint32_t, ((uint8_t *)&t65 + 8), t64);
                    gm_b16_8 t66;
                    GM_ST(void *, (uint8_t *)&t66, (void *)(gm_sf9a2kg3eo1gs));
                    GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(1));
                    gm_b0_1 t67 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t53, t54, t65, t66);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t68 = gm_l0;
                    void * t69 = GM_LD(void *, (((uint8_t *)t68) + 384));
                    gm_b0_1 t70 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t69, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t71 = gm_l0;
                void * t72 = gm_l6;
                gm_t9qkh0rsooc8d t73 = gm_l3;
                void * t74 = gm_l4;
                gm_b0_1 t75 = gm_f_bind_unchecked_5nngm43_sso7d0d((void *)NULL, cx, NULL, t71, t72, t73, t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    gm_t88rcucg1b7uk t76 = gm_l2;
                    void * t77 = gm_l1;
                    gm_tl874t2atnlh3 t78 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t77) + 48));
                    gm_tvuahu231phf3 t79;
                    memset(&t79, 0, sizeof t79);
                    GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)0ULL));
                    void * t80 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t76, &t79, t78);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t80;
                    goto gm_fret;
                }
                gm_l13 = ((void *)0);
            }
gm_lb3:;
            void * t81 = gm_l13;
            gm_l12 = t81;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t82 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
            uint8_t t83 = (uint8_t)(t82 == ((uint8_t)7ULL));
            if (!t83) {
                goto gm_lb8;
            }
            void * t84 = GM_LD(void *, ((((uint8_t *)t19) + 8) + 8));
            gm_l9 = t84;
            {
                {
                    {
                        void * t85 = gm_l5;
                        gm_t88rcucg1b7uk t86 = gm_l2;
                        gm_f_kind_jcnt4hm((void *)&gm_l18, t85, GM_CONV(gm_csguankko4lmhd, t86));
                    }
                    uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t88 = (uint8_t)(t87 == ((uint8_t)14ULL));
                    if (!t88) {
                        goto gm_lb10;
                    }
                    gm_t88rcucg1b7uk t89 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l18) + 8) + 4));
                    gm_l10 = t89;
                    {
                        gm_t88rcucg1b7uk t90 = gm_l2;
                        void * t91 = gm_l0;
                        void * t92 = gm_l9;
                        gm_t88rcucg1b7uk t93 = gm_l10;
                        gm_t9qkh0rsooc8d t94 = gm_l3;
                        void * t95 = gm_l4;
                        void * t96 = gm_f_pattern_5gn6kid_sso7d0d((void *)NULL, cx, NULL, t91, t92, t93, t94, t95);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t97 = gm_l1;
                        gm_tl874t2atnlh3 t98 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t97) + 48));
                        gm_tvuahu231phf3 t99;
                        memset(&t99, 0, sizeof t99);
                        GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)6ULL));
                        GM_ST(void *, ((uint8_t *)&t99 + 8), t96);
                        void * t100 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t90, &t99, t98);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t100;
                    }
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    void * t101 = gm_l1;
                    gm_tl874t2atnlh3 t102 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t101) + 48));
                    void * t103 = gm_l0;
                    gm_t88rcucg1b7uk t104 = gm_l2;
                    gm_b16_8 t105 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t103, t104);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t106;
                    GM_ST(gm_b16_8, ((uint8_t *)&t106 + 0), t105);
                    gm_b16_8 t107 = gm_f_format_9dhbtp7_sso7d0d((void *)NULL, cx, NULL, t106);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
                    gm_t4gut2c9fj1kt t109;
                    gm_f_error_s6hn871_sso7d0d((void *)&t109, (void *)NULL, cx, NULL, t102, t108);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l11 = t109;
                }
                {
                    void * t110 = gm_l5;
                    gm_t88rcucg1b7uk t111 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l20, t110, GM_CONV(gm_csguankko4lmhd, t111));
                }
                {
                    {
                        uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                        uint8_t t113 = (uint8_t)(t112 == ((uint8_t)13ULL));
                        if (!t113) {
                            goto gm_lb12;
                        }
                        gm_l19 = ((uint8_t)1);
                        goto gm_lb11;
                    }
gm_lb12:;
                    {
                        gm_l19 = ((uint8_t)0);
                        goto gm_lb11;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 96, 20);
                }
gm_lb11:;
                uint8_t t114 = gm_l19;
                if (t114) {
                    void * t115 = (void *)((uint8_t *)&F.l11);
                    gm_b16_8 t116;
                    GM_ST(void *, (uint8_t *)&t116, (void *)(gm_sbb9s6r01b7r1));
                    GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(9));
                    void * t117 = gm_l1;
                    uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)t117) + 48));
                    void * t119 = gm_l1;
                    uint32_t t120 = GM_LD(uint32_t, ((((uint8_t *)t119) + 48) + 8));
                    uint32_t x123 = t120;
                    uint32_t r121 = (uint32_t)(x123 - ((uint32_t)1ULL)); bool o122 = r121 > x123;
                    if (o122) gm_trap("integer overflow in `-`", gm_srcsk3h2du2ldnc, 96, 109);
                    uint32_t t124 = r121;
                    void * t125 = gm_l1;
                    uint32_t t126 = GM_LD(uint32_t, ((((uint8_t *)t125) + 48) + 8));
                    gm_tl874t2atnlh3 t127;
                    GM_ST(uint32_t, ((uint8_t *)&t127 + 0), t118);
                    GM_ST(uint32_t, ((uint8_t *)&t127 + 4), t124);
                    GM_ST(uint32_t, ((uint8_t *)&t127 + 8), t126);
                    gm_b16_8 t128;
                    GM_ST(void *, (uint8_t *)&t128, (void *)(gm_sfqk3rro4g7t0));
                    GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(1));
                    gm_b0_1 t129 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t115, t116, t127, t128);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t130 = gm_l0;
                    void * t131 = GM_LD(void *, (((uint8_t *)t130) + 384));
                    gm_b0_1 t132 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t131, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l11)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t133 = gm_l0;
                void * t134 = gm_l9;
                gm_t9qkh0rsooc8d t135 = gm_l3;
                void * t136 = gm_l4;
                gm_b0_1 t137 = gm_f_bind_unchecked_5nngm43_sso7d0d((void *)NULL, cx, NULL, t133, t134, t135, t136);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    gm_t88rcucg1b7uk t138 = gm_l2;
                    void * t139 = gm_l1;
                    gm_tl874t2atnlh3 t140 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t139) + 48));
                    gm_tvuahu231phf3 t141;
                    memset(&t141, 0, sizeof t141);
                    GM_ST(uint8_t, ((uint8_t *)&t141 + 0), ((uint8_t)0ULL));
                    void * t142 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t138, &t141, t140);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t142;
                    goto gm_fret;
                }
                gm_l17 = ((void *)0);
            }
gm_lb9:;
            void * t143 = gm_l17;
            gm_l12 = t143;
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_l12 = ((void *)0);
            goto gm_lb1;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 82, 5);
    }
gm_lb1:;
    void * t144 = gm_l12;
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
__attribute__((aligned(4))) void * gm_f_struct_pattern_4ln2pok(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t9qkh0rsooc8d a5, void * a6, gm_tl874t2atnlh3 a7) {
    struct gm_fr_struct_pattern_4ln2pok F;
    void * gm_l0; /* cx */
    void * gm_l1; /* path */
    gm_tkn42u7na3t81 gm_l2; /* t0 */
    gm_th2lqbo77pvsc gm_l3; /* args0 */
    gm_t88rcucg1b7uk gm_l4; /* ty */
    gm_t9qkh0rsooc8d gm_l5; /* ctx */
    void * gm_l6; /* binds */
    gm_tl874t2atnlh3 gm_l7; /* span */
    void * gm_l8; /* wild */
    gm_t88rcucg1b7uk gm_l9; /* t */
    gm_b16_8 gm_l10; /* fields */
    gm_t6j6smj7qoctu gm_l11; /* h */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_t08olq97rscn3 gm_l22; /* n */
    gm_t08olq97rscn3 gm_l23; /* n */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    gm_b16_8 gm_l27; /* fs */
    GM_STACK_CHECK(&F, 2131u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    gm_th2lqbo77pvsc gm_l28;
    gm_ttu09lij36f8c gm_l29;
    uint8_t gm_l30;
    gm_t1s75i08qtptd gm_l31;
    uint8_t gm_l32;
    {
        gm_t88rcucg1b7uk t30 = gm_l4;
        gm_tl874t2atnlh3 t31 = gm_l7;
        gm_tvuahu231phf3 t32;
        memset(&t32, 0, sizeof t32);
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)0ULL));
        void * t33 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t30, &t32, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t33;
    }
    uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l2))[4] != 0);
    if (t34) {
        gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l2));
        gm_l9 = t35;
    } else {
        void * t36 = gm_l0;
        void * t37 = gm_l1;
        gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t37) + 80));
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sgcuckp03jlhp));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(22));
        gm_b0_1 t40 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t36, t38, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t41 = gm_l8;
        F.ret = t41;
        goto gm_fret;
    }
    gm_t88rcucg1b7uk t42 = gm_l9;
    gm_t88rcucg1b7uk t43 = gm_l4;
    uint8_t t44 = (!gm_eq9m6mvtmgde(((uint8_t *)&t42), ((uint8_t *)&t43)));
    if (t44) {
        void * t45 = gm_l0;
        gm_tl874t2atnlh3 t46 = gm_l7;
        void * t47 = gm_l0;
        gm_t88rcucg1b7uk t48 = gm_l9;
        gm_b16_8 t49 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t47, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t50 = gm_l0;
        gm_t88rcucg1b7uk t51 = gm_l4;
        gm_b16_8 t52 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t50, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t53;
        GM_ST(gm_b16_8, ((uint8_t *)&t53 + 0), t49);
        GM_ST(gm_b16_8, ((uint8_t *)&t53 + 16), t52);
        gm_b16_8 t54 = gm_f_format_81ifu7p((void *)NULL, cx, NULL, &t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&t54));
        gm_b0_1 t56 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t45, t46, t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t57 = gm_l8;
        F.ret = t57;
        goto gm_fret;
    }
    {
        void * t58 = gm_l0;
        void * t59 = GM_LD(void *, (((uint8_t *)t58) + 384));
        gm_t88rcucg1b7uk t60 = gm_l9;
        gm_f_struct_fields_chqu3it((void *)&gm_l28, t59, GM_CONV(gm_csguankko4lmhd, t60));
    }
    uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l28))[16] != 0);
    if (t61) {
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l28));
        gm_l10 = t62;
    } else {
        void * t63 = gm_l0;
        void * t64 = gm_l1;
        gm_tl874t2atnlh3 t65 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t64) + 80));
        void * t66 = gm_l0;
        gm_t88rcucg1b7uk t67 = gm_l9;
        gm_b16_8 t68 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t66, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t69;
        GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t68);
        gm_b16_8 t70 = gm_f_format_dd92ata((void *)NULL, cx, NULL, t69);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
        gm_b0_1 t72 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t63, t65, t71);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t73 = gm_l8;
        F.ret = t73;
        goto gm_fret;
    }
    {
        {
            {
                void * t74 = gm_l0;
                gm_t88rcucg1b7uk t75 = gm_l9;
                gm_f_hidden_field_u7uao2s((void *)&gm_l29, t74, GM_CONV(gm_csguankko4lmhd, t75));
            }
            uint8_t t76 = (uint8_t)((((uint8_t *)&gm_l29))[32] != 0);
            if (!t76) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l11), ((uint8_t *)&gm_l29), 32);
            }
            {
                void * t77 = gm_l0;
                gm_tl874t2atnlh3 t78 = gm_l7;
                void * t79 = gm_l0;
                gm_t88rcucg1b7uk t80 = gm_l9;
                gm_b16_8 t81 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t79, t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 16));
                gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                gm_tfeab279c16rr t84;
                GM_ST(gm_b16_8, ((uint8_t *)&t84 + 0), t81);
                GM_ST(gm_b16_8, ((uint8_t *)&t84 + 16), t82);
                GM_ST(gm_b16_8, ((uint8_t *)&t84 + 32), t83);
                gm_b16_8 t85 = gm_f_format_6nnjhja((void *)NULL, cx, NULL, &t84);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
                gm_b0_1 t87 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t77, t78, t86);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t88 = gm_l8;
            F.ret = t88;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t89;
        gm_f_list_epvducg((void *)&t89, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t89;
    }
    {
        gm_trqfvmjtt4sij t90;
        gm_f_list_nof7vfj((void *)&t90, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l13 = t90;
    }
    gm_b16_8 t91 = gm_l10;
    gm_l14 = t91;
    gm_l15 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t92 = gm_l15;
            uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            uint8_t t94 = (t92 < t93);
            if (!t94) {
                goto gm_lb3;
            }
            {
                void * t95 = GM_LD(void *, ((uint8_t *)&gm_l14));
                uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint64_t t97 = gm_l15;
                {
                    {
                        memmove(((uint8_t *)&F.l16), (((uint8_t *)t95) + (uintptr_t)t97 * 40), 40);
                        void * t98 = (void *)((uint8_t *)&F.l12);
                        gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                        gm_b0_1 t100 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t98, t99);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t101 = (void *)((uint8_t *)&F.l13);
                        gm_t88rcucg1b7uk t102 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l16) + 16));
                        gm_b0_1 t103 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t101, t102);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 369, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t104 = gm_l15;
            uint64_t t105 = (uint64_t)((uint64_t)t104 + (uint64_t)((uint64_t)1ULL));
            gm_l15 = t105;
        }
    }
gm_lb3:;
    {
        gm_trqfvmjtt4sij t106;
        gm_f_list_ttksl9g((void *)&t106, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l17 = t106;
    }
    uint8_t t107 = (uint8_t)((((uint8_t *)a3))[16] != 0);
    if (t107) {
        gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)a3));
        gm_l18 = t108;
    } else {
        gm_b16_8 t109 = gm_f_empty_slice_r9g5q6n();
        gm_l18 = t109;
    }
    gm_l19 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t110 = gm_l19;
            uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
            uint8_t t112 = (t110 < t111);
            if (!t112) {
                goto gm_lb8;
            }
            {
                void * t113 = GM_LD(void *, ((uint8_t *)&gm_l18));
                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint64_t t115 = gm_l19;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l20), (((uint8_t *)t113) + (uintptr_t)t115 * 120), 120);
                        }
                        {
                            memset(&F.l21, 0, sizeof F.l21);
                        }
                        {
                            {
                                uint8_t t116 = (uint8_t)((((uint8_t *)&F.l20))[32] != 0);
                                if (t116) {
                                    goto gm_lb14;
                                }
                                gm_l30 = ((uint8_t)1);
                                goto gm_lb13;
                            }
gm_lb14:;
                            {
                                gm_l30 = ((uint8_t)0);
                                goto gm_lb13;
                            }
gm_lb15:;
                            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 377, 12);
                        }
gm_lb13:;
                        uint8_t t117 = gm_l30;
                        if (t117) {
                            {
                                {
                                    uint8_t t118 = GM_LD(uint8_t, (((((uint8_t *)&F.l20) + 40) + 8) + 0));
                                    uint8_t t119 = (uint8_t)(t118 == ((uint8_t)1ULL));
                                    if (!t119) {
                                        goto gm_lb17;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l22), (((((uint8_t *)&F.l20) + 40) + 8) + 8), 32);
                                    }
                                    {
                                        gm_t08olq97rscn3 t120 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l22));
                                        GM_ST(uint8_t, (uint8_t *)&gm_l31 + 33, 0);
                                        GM_ST(uint16_t, (uint8_t *)&gm_l31 + 34, 0);
                                        GM_ST(uint32_t, (uint8_t *)&gm_l31 + 36, 0);
                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l31), t120);
                                        ((uint8_t *)&gm_l31)[32] = 1;
                                    }
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    memset(&gm_l31, 0, sizeof gm_l31);
                                    goto gm_lb16;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 378, 25);
                            }
gm_lb16:;
                            memmove(((uint8_t *)&F.l21), ((uint8_t *)&gm_l31), 40);
                        }
                        {
                            {
                                uint8_t t121 = (uint8_t)((((uint8_t *)&F.l21))[32] != 0);
                                if (!t121) {
                                    goto gm_lb20;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l23), ((uint8_t *)&F.l21), 32);
                                }
                                {
                                    void * t122 = (void *)((uint8_t *)&F.l17);
                                    gm_t08olq97rscn3 t123 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l23));
                                    gm_t1s75i08qtptd t124;
                                    GM_ST(uint8_t, (uint8_t *)&t124 + 33, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t124 + 34, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t124 + 36, 0);
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t124), t123);
                                    ((uint8_t *)&t124)[32] = 1;
                                    gm_tl874t2atnlh3 t125 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l20) + 104));
                                    gm_tchftectkig9o t126 = GM_LD(gm_tchftectkig9o, (((uint8_t *)&F.l20) + 40));
                                    gm_tadebv0hfcfqk t127;
                                    GM_ST(uint32_t, (uint8_t *)&t127 + 116, 0);
                                    GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t127 + 0), t124);
                                    GM_ST(gm_tchftectkig9o, ((uint8_t *)&t127 + 40), t126);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t127 + 104), t125);
                                    gm_b0_1 t128 = gm_f_push_l74t9rq((void *)NULL, cx, NULL, t122, &t127);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb19;
                            }
gm_lb20:;
                            void * t129 = (void *)((uint8_t *)&F.l17);
                            gm_b0_1 t130 = gm_f_push_l74t9rq((void *)NULL, cx, NULL, t129, &(*(gm_tadebv0hfcfqk *)((uint8_t *)&F.l20)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb19:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 375, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t131 = gm_l19;
            uint64_t t132 = (uint64_t)((uint64_t)t131 + (uint64_t)((uint64_t)1ULL));
            gm_l19 = t132;
        }
    }
gm_lb8:;
    gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
    gm_l24 = t133;
    gm_l25 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t134 = gm_l25;
            uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
            uint8_t t136 = (t134 < t135);
            if (!t136) {
                goto gm_lb21;
            }
            {
                void * t137 = GM_LD(void *, ((uint8_t *)&gm_l24));
                uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                uint64_t t139 = gm_l25;
                {
                    {
                        memmove(((uint8_t *)&F.l26), (((uint8_t *)t137) + (uintptr_t)t139 * 120), 120);
                        {
                            {
                                uint8_t t140 = (uint8_t)((((uint8_t *)&F.l26))[32] != 0);
                                if (t140) {
                                    goto gm_lb27;
                                }
                                gm_l32 = ((uint8_t)1);
                                goto gm_lb26;
                            }
gm_lb27:;
                            {
                                gm_l32 = ((uint8_t)0);
                                goto gm_lb26;
                            }
gm_lb28:;
                            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 390, 12);
                        }
gm_lb26:;
                        uint8_t t141 = gm_l32;
                        if (t141) {
                            void * t142 = gm_l0;
                            gm_tl874t2atnlh3 t143 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l26) + 104));
                            gm_b16_8 t144;
                            GM_ST(void *, (uint8_t *)&t144, (void *)(gm_s67lg9pjq86ie));
                            GM_ST(uintptr_t, (uint8_t *)&t144 + 8, (uintptr_t)(54));
                            gm_b0_1 t145 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t142, t143, t144);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb21;
                        }
                        goto gm_lb24;
                    }
gm_lb25:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 389, 5);
                }
gm_lb24:;
            }
gm_lb23:;
            uint64_t t146 = gm_l25;
            uint64_t t147 = (uint64_t)((uint64_t)t146 + (uint64_t)((uint64_t)1ULL));
            gm_l25 = t147;
        }
    }
gm_lb21:;
    void * t148 = gm_l0;
    gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
    gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&t149));
    gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
    gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&t151));
    gm_b16_8 t153 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
    gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&t153));
    gm_t9qkh0rsooc8d t155 = gm_l5;
    void * t156 = gm_l6;
    gm_tl874t2atnlh3 t157 = gm_l7;
    gm_b16_8 t158 = gm_f_sub_patterns_jr84m36((void *)NULL, cx, NULL, t148, t150, t152, t154, t155, t156, t157, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l27 = t158;
    {
        gm_t88rcucg1b7uk t159 = gm_l4;
        gm_b16_8 t160 = gm_l27;
        gm_tl874t2atnlh3 t161 = gm_l7;
        gm_tvuahu231phf3 t162;
        memset(&t162, 0, sizeof t162);
        GM_ST(uint8_t, ((uint8_t *)&t162 + 0), ((uint8_t)9ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t162 + 8), t160);
        void * t163 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t159, &t162, t161);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t163;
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
__attribute__((aligned(4))) void * gm_f_struct_pattern_4ln2pok_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t9qkh0rsooc8d a5, void * a6, gm_tl874t2atnlh3 a7) {
    struct gm_fr_struct_pattern_4ln2pok F;
    void * gm_l0; /* cx */
    void * gm_l1; /* path */
    gm_tkn42u7na3t81 gm_l2; /* t0 */
    gm_th2lqbo77pvsc gm_l3; /* args0 */
    gm_t88rcucg1b7uk gm_l4; /* ty */
    gm_t9qkh0rsooc8d gm_l5; /* ctx */
    void * gm_l6; /* binds */
    gm_tl874t2atnlh3 gm_l7; /* span */
    void * gm_l8; /* wild */
    gm_t88rcucg1b7uk gm_l9; /* t */
    gm_b16_8 gm_l10; /* fields */
    gm_t6j6smj7qoctu gm_l11; /* h */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_t08olq97rscn3 gm_l22; /* n */
    gm_t08olq97rscn3 gm_l23; /* n */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    gm_b16_8 gm_l27; /* fs */
    GM_STACK_CHECK(&F, 2131u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    gm_th2lqbo77pvsc gm_l28;
    gm_ttu09lij36f8c gm_l29;
    uint8_t gm_l30;
    gm_t1s75i08qtptd gm_l31;
    uint8_t gm_l32;
    {
        gm_t88rcucg1b7uk t30 = gm_l4;
        gm_tl874t2atnlh3 t31 = gm_l7;
        gm_tvuahu231phf3 t32;
        memset(&t32, 0, sizeof t32);
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)0ULL));
        void * t33 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t30, &t32, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t33;
    }
    uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l2))[4] != 0);
    if (t34) {
        gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l2));
        gm_l9 = t35;
    } else {
        void * t36 = gm_l0;
        void * t37 = gm_l1;
        gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t37) + 80));
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sgcuckp03jlhp));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(22));
        gm_b0_1 t40 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t36, t38, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t41 = gm_l8;
        F.ret = t41;
        goto gm_fret;
    }
    gm_t88rcucg1b7uk t42 = gm_l9;
    gm_t88rcucg1b7uk t43 = gm_l4;
    uint8_t t44 = (!gm_eq9m6mvtmgde(((uint8_t *)&t42), ((uint8_t *)&t43)));
    if (t44) {
        void * t45 = gm_l0;
        gm_tl874t2atnlh3 t46 = gm_l7;
        void * t47 = gm_l0;
        gm_t88rcucg1b7uk t48 = gm_l9;
        gm_b16_8 t49 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t47, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t50 = gm_l0;
        gm_t88rcucg1b7uk t51 = gm_l4;
        gm_b16_8 t52 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t50, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t53;
        GM_ST(gm_b16_8, ((uint8_t *)&t53 + 0), t49);
        GM_ST(gm_b16_8, ((uint8_t *)&t53 + 16), t52);
        gm_b16_8 t54 = gm_f_format_81ifu7p_sso7d0d((void *)NULL, cx, NULL, &t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&t54));
        gm_b0_1 t56 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t45, t46, t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t57 = gm_l8;
        F.ret = t57;
        goto gm_fret;
    }
    {
        void * t58 = gm_l0;
        void * t59 = GM_LD(void *, (((uint8_t *)t58) + 384));
        gm_t88rcucg1b7uk t60 = gm_l9;
        gm_f_struct_fields_chqu3it((void *)&gm_l28, t59, GM_CONV(gm_csguankko4lmhd, t60));
    }
    uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l28))[16] != 0);
    if (t61) {
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l28));
        gm_l10 = t62;
    } else {
        void * t63 = gm_l0;
        void * t64 = gm_l1;
        gm_tl874t2atnlh3 t65 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t64) + 80));
        void * t66 = gm_l0;
        gm_t88rcucg1b7uk t67 = gm_l9;
        gm_b16_8 t68 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t66, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t69;
        GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t68);
        gm_b16_8 t70 = gm_f_format_dd92ata_sso7d0d((void *)NULL, cx, NULL, t69);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
        gm_b0_1 t72 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t63, t65, t71);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t73 = gm_l8;
        F.ret = t73;
        goto gm_fret;
    }
    {
        {
            {
                void * t74 = gm_l0;
                gm_t88rcucg1b7uk t75 = gm_l9;
                gm_f_hidden_field_u7uao2s((void *)&gm_l29, t74, GM_CONV(gm_csguankko4lmhd, t75));
            }
            uint8_t t76 = (uint8_t)((((uint8_t *)&gm_l29))[32] != 0);
            if (!t76) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l11), ((uint8_t *)&gm_l29), 32);
            }
            {
                void * t77 = gm_l0;
                gm_tl874t2atnlh3 t78 = gm_l7;
                void * t79 = gm_l0;
                gm_t88rcucg1b7uk t80 = gm_l9;
                gm_b16_8 t81 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t79, t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 16));
                gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                gm_tfeab279c16rr t84;
                GM_ST(gm_b16_8, ((uint8_t *)&t84 + 0), t81);
                GM_ST(gm_b16_8, ((uint8_t *)&t84 + 16), t82);
                GM_ST(gm_b16_8, ((uint8_t *)&t84 + 32), t83);
                gm_b16_8 t85 = gm_f_format_6nnjhja_sso7d0d((void *)NULL, cx, NULL, &t84);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
                gm_b0_1 t87 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t77, t78, t86);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t88 = gm_l8;
            F.ret = t88;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t89;
        gm_f_list_epvducg_sso7d0d((void *)&t89, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t89;
    }
    {
        gm_trqfvmjtt4sij t90;
        gm_f_list_nof7vfj_sso7d0d((void *)&t90, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l13 = t90;
    }
    gm_b16_8 t91 = gm_l10;
    gm_l14 = t91;
    gm_l15 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t92 = gm_l15;
            uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            uint8_t t94 = (t92 < t93);
            if (!t94) {
                goto gm_lb3;
            }
            {
                void * t95 = GM_LD(void *, ((uint8_t *)&gm_l14));
                uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint64_t t97 = gm_l15;
                {
                    {
                        memmove(((uint8_t *)&F.l16), (((uint8_t *)t95) + (uintptr_t)t97 * 40), 40);
                        void * t98 = (void *)((uint8_t *)&F.l12);
                        gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                        gm_b0_1 t100 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t98, t99);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t101 = (void *)((uint8_t *)&F.l13);
                        gm_t88rcucg1b7uk t102 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l16) + 16));
                        gm_b0_1 t103 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t101, t102);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 369, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t104 = gm_l15;
            uint64_t t105 = (uint64_t)((uint64_t)t104 + (uint64_t)((uint64_t)1ULL));
            gm_l15 = t105;
        }
    }
gm_lb3:;
    {
        gm_trqfvmjtt4sij t106;
        gm_f_list_ttksl9g_sso7d0d((void *)&t106, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l17 = t106;
    }
    uint8_t t107 = (uint8_t)((((uint8_t *)a3))[16] != 0);
    if (t107) {
        gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)a3));
        gm_l18 = t108;
    } else {
        gm_b16_8 t109 = gm_f_empty_slice_r9g5q6n();
        gm_l18 = t109;
    }
    gm_l19 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t110 = gm_l19;
            uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
            uint8_t t112 = (t110 < t111);
            if (!t112) {
                goto gm_lb8;
            }
            {
                void * t113 = GM_LD(void *, ((uint8_t *)&gm_l18));
                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint64_t t115 = gm_l19;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l20), (((uint8_t *)t113) + (uintptr_t)t115 * 120), 120);
                        }
                        {
                            memset(&F.l21, 0, sizeof F.l21);
                        }
                        {
                            {
                                uint8_t t116 = (uint8_t)((((uint8_t *)&F.l20))[32] != 0);
                                if (t116) {
                                    goto gm_lb14;
                                }
                                gm_l30 = ((uint8_t)1);
                                goto gm_lb13;
                            }
gm_lb14:;
                            {
                                gm_l30 = ((uint8_t)0);
                                goto gm_lb13;
                            }
gm_lb15:;
                            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 377, 12);
                        }
gm_lb13:;
                        uint8_t t117 = gm_l30;
                        if (t117) {
                            {
                                {
                                    uint8_t t118 = GM_LD(uint8_t, (((((uint8_t *)&F.l20) + 40) + 8) + 0));
                                    uint8_t t119 = (uint8_t)(t118 == ((uint8_t)1ULL));
                                    if (!t119) {
                                        goto gm_lb17;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l22), (((((uint8_t *)&F.l20) + 40) + 8) + 8), 32);
                                    }
                                    {
                                        gm_t08olq97rscn3 t120 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l22));
                                        GM_ST(uint8_t, (uint8_t *)&gm_l31 + 33, 0);
                                        GM_ST(uint16_t, (uint8_t *)&gm_l31 + 34, 0);
                                        GM_ST(uint32_t, (uint8_t *)&gm_l31 + 36, 0);
                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l31), t120);
                                        ((uint8_t *)&gm_l31)[32] = 1;
                                    }
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    memset(&gm_l31, 0, sizeof gm_l31);
                                    goto gm_lb16;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 378, 25);
                            }
gm_lb16:;
                            memmove(((uint8_t *)&F.l21), ((uint8_t *)&gm_l31), 40);
                        }
                        {
                            {
                                uint8_t t121 = (uint8_t)((((uint8_t *)&F.l21))[32] != 0);
                                if (!t121) {
                                    goto gm_lb20;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l23), ((uint8_t *)&F.l21), 32);
                                }
                                {
                                    void * t122 = (void *)((uint8_t *)&F.l17);
                                    gm_t08olq97rscn3 t123 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l23));
                                    gm_t1s75i08qtptd t124;
                                    GM_ST(uint8_t, (uint8_t *)&t124 + 33, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t124 + 34, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t124 + 36, 0);
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t124), t123);
                                    ((uint8_t *)&t124)[32] = 1;
                                    gm_tl874t2atnlh3 t125 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l20) + 104));
                                    gm_tchftectkig9o t126 = GM_LD(gm_tchftectkig9o, (((uint8_t *)&F.l20) + 40));
                                    gm_tadebv0hfcfqk t127;
                                    GM_ST(uint32_t, (uint8_t *)&t127 + 116, 0);
                                    GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t127 + 0), t124);
                                    GM_ST(gm_tchftectkig9o, ((uint8_t *)&t127 + 40), t126);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t127 + 104), t125);
                                    gm_b0_1 t128 = gm_f_push_l74t9rq_sso7d0d((void *)NULL, cx, NULL, t122, &t127);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb19;
                            }
gm_lb20:;
                            void * t129 = (void *)((uint8_t *)&F.l17);
                            gm_b0_1 t130 = gm_f_push_l74t9rq_sso7d0d((void *)NULL, cx, NULL, t129, &(*(gm_tadebv0hfcfqk *)((uint8_t *)&F.l20)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb19:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 375, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t131 = gm_l19;
            uint64_t t132 = (uint64_t)((uint64_t)t131 + (uint64_t)((uint64_t)1ULL));
            gm_l19 = t132;
        }
    }
gm_lb8:;
    gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
    gm_l24 = t133;
    gm_l25 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t134 = gm_l25;
            uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
            uint8_t t136 = (t134 < t135);
            if (!t136) {
                goto gm_lb21;
            }
            {
                void * t137 = GM_LD(void *, ((uint8_t *)&gm_l24));
                uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                uint64_t t139 = gm_l25;
                {
                    {
                        memmove(((uint8_t *)&F.l26), (((uint8_t *)t137) + (uintptr_t)t139 * 120), 120);
                        {
                            {
                                uint8_t t140 = (uint8_t)((((uint8_t *)&F.l26))[32] != 0);
                                if (t140) {
                                    goto gm_lb27;
                                }
                                gm_l32 = ((uint8_t)1);
                                goto gm_lb26;
                            }
gm_lb27:;
                            {
                                gm_l32 = ((uint8_t)0);
                                goto gm_lb26;
                            }
gm_lb28:;
                            gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 390, 12);
                        }
gm_lb26:;
                        uint8_t t141 = gm_l32;
                        if (t141) {
                            void * t142 = gm_l0;
                            gm_tl874t2atnlh3 t143 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l26) + 104));
                            gm_b16_8 t144;
                            GM_ST(void *, (uint8_t *)&t144, (void *)(gm_s67lg9pjq86ie));
                            GM_ST(uintptr_t, (uint8_t *)&t144 + 8, (uintptr_t)(54));
                            gm_b0_1 t145 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t142, t143, t144);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb21;
                        }
                        goto gm_lb24;
                    }
gm_lb25:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 389, 5);
                }
gm_lb24:;
            }
gm_lb23:;
            uint64_t t146 = gm_l25;
            uint64_t t147 = (uint64_t)((uint64_t)t146 + (uint64_t)((uint64_t)1ULL));
            gm_l25 = t147;
        }
    }
gm_lb21:;
    void * t148 = gm_l0;
    gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
    gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&t149));
    gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
    gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&t151));
    gm_b16_8 t153 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
    gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&t153));
    gm_t9qkh0rsooc8d t155 = gm_l5;
    void * t156 = gm_l6;
    gm_tl874t2atnlh3 t157 = gm_l7;
    gm_b16_8 t158 = gm_f_sub_patterns_jr84m36_sso7d0d((void *)NULL, cx, NULL, t148, t150, t152, t154, t155, t156, t157, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l27 = t158;
    {
        gm_t88rcucg1b7uk t159 = gm_l4;
        gm_b16_8 t160 = gm_l27;
        gm_tl874t2atnlh3 t161 = gm_l7;
        gm_tvuahu231phf3 t162;
        memset(&t162, 0, sizeof t162);
        GM_ST(uint8_t, ((uint8_t *)&t162 + 0), ((uint8_t)9ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t162 + 8), t160);
        void * t163 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t159, &t162, t161);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t163;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_sub_patterns_jr84m36(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_t9qkh0rsooc8d a4, void * a5, gm_tl874t2atnlh3 a6, uint8_t a7) {
    struct gm_fr_sub_patterns_jr84m36 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_b16_8 gm_l2; /* elems */
    gm_b16_8 gm_l3; /* names */
    gm_t9qkh0rsooc8d gm_l4; /* ctx */
    void * gm_l5; /* binds */
    gm_tl874t2atnlh3 gm_l6; /* span */
    uint8_t gm_l7; /* partial */
    uint64_t gm_l9; /* next */
    uint8_t gm_l10; /* all_positional */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    void * gm_l14; /* a */
    uint64_t gm_l15; /* idx */
    gm_t08olq97rscn3 gm_l16; /* n */
    uint64_t gm_l17; /* found */
    void * gm_l18; /* p */
    GM_STACK_CHECK(&F, 820u);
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
    gm_l7 = a7;
    gm_tf5srh4mp4b3i gm_l19;
    gm_trqfvmjtt4sij t11;
    gm_f_list_i33ccm0((void *)&t11, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l8 = t11;
    gm_l9 = ((uint64_t)0ULL);
    gm_l10 = ((uint8_t)1);
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l11 = t12;
    {
        for (;;) {
            uint64_t t13 = gm_l12;
            uint64_t t14 = gm_l11;
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t16 = gm_l12;
                        gm_l13 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t19 = gm_l13;
                        void * t20 = (void *)(((uint8_t *)t17) + (uintptr_t)t19 * 120);
                        gm_l14 = t20;
                        gm_l15 = ((uint64_t)0ULL);
                        {
                            {
                                void * t21 = gm_l14;
                                uint8_t t22 = (uint8_t)((((uint8_t *)t21))[32] != 0);
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&gm_l16), ((uint8_t *)t21), 32);
                                gm_l10 = ((uint8_t)0);
                                gm_b16_8 t23 = gm_l3;
                                gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                gm_tf5srh4mp4b3i t25 = gm_f_index_of_o9r57ha(t23, t24);
                                gm_l19 = t25;
                                uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
                                if (t26) {
                                    uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                                    gm_l17 = t27;
                                } else {
                                    void * t28 = gm_l0;
                                    gm_tl874t2atnlh3 t29 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l16) + 16));
                                    gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                    gm_tnpifv20irnph t31;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t30);
                                    gm_b16_8 t32 = gm_f_format_v40sfri((void *)NULL, cx, NULL, t31);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                                    gm_b0_1 t34 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t28, t29, t33);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb3;
                                }
                                uint64_t t35 = gm_l17;
                                gm_l15 = t35;
                                goto gm_lb6;
                            }
gm_lb7:;
                            uint64_t t36 = gm_l9;
                            gm_l15 = t36;
                            uint64_t t37 = gm_l9;
                            uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
                            if (o39) gm_trap("integer overflow in `+`", gm_srcsk3h2du2ldnc, 332, 13);
                            uint64_t t40 = r38;
                            gm_l9 = t40;
                            uint64_t t41 = gm_l15;
                            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint8_t t43 = (t41 >= t42);
                            if (t43) {
                                void * t44 = gm_l0;
                                void * t45 = gm_l14;
                                gm_tl874t2atnlh3 t46 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t45) + 104));
                                gm_b16_8 t47;
                                GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sp7me12frc01v));
                                GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(21));
                                gm_b0_1 t48 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t44, t46, t47);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb3;
                            }
                        }
gm_lb6:;
                        void * t49 = gm_l0;
                        void * t50 = gm_l14;
                        void * t51 = (void *)(((uint8_t *)t50) + 40);
                        void * t52 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t54 = gm_l15;
                        if ((uintptr_t)t54 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t54, t53, gm_srcsk3h2du2ldnc, 338, 33);
                        gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t52) + (uintptr_t)t54 * 4));
                        gm_t9qkh0rsooc8d t56 = gm_l4;
                        void * t57 = gm_l5;
                        void * t58 = gm_f_pattern_5gn6kid((void *)NULL, cx, NULL, t49, t51, t55, t56, t57);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l18 = t58;
                        void * t59 = (void *)((uint8_t *)&F.l8);
                        uint64_t t60 = gm_l15;
                        if (!((uint64_t)(t60) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcsk3h2du2ldnc, 339, 38);
                        uint32_t t61 = (uint32_t)t60;
                        void * t62 = gm_l18;
                        gm_ttggq7ng4kp3p t63;
                        GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t63 + 0), t61);
                        GM_ST(void *, ((uint8_t *)&t63 + 8), t62);
                        gm_b0_1 t64 = gm_f_push_31airv7((void *)NULL, cx, NULL, t59, t63);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 320, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t65 = gm_l12;
            uint64_t t66 = (uint64_t)((uint64_t)t65 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t66;
        }
    }
gm_lb1:;
    {
        {
            uint8_t t67 = gm_l7;
            uint8_t t68 = (uint8_t)!t67;
            if (!t68) {
                goto gm_lb9;
            }
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
            uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t71 = (t69 < t70);
            if (!t71) {
                goto gm_lb9;
            }
            uint8_t t72 = gm_l10;
            if (!t72) {
                goto gm_lb9;
            }
            void * t73 = gm_l0;
            gm_tl874t2atnlh3 t74 = gm_l6;
            uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            gm_t2lqu8jsj511d t77;
            GM_ST(uint64_t, ((uint8_t *)&t77 + 0), t75);
            GM_ST(uint64_t, ((uint8_t *)&t77 + 8), t76);
            gm_b16_8 t78 = gm_f_format_vcvtacd((void *)NULL, cx, NULL, t77);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
            gm_b0_1 t80 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t73, t74, t79);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
    F.ret = t81;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_sub_patterns_jr84m36_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_t9qkh0rsooc8d a4, void * a5, gm_tl874t2atnlh3 a6, uint8_t a7) {
    struct gm_fr_sub_patterns_jr84m36 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_b16_8 gm_l2; /* elems */
    gm_b16_8 gm_l3; /* names */
    gm_t9qkh0rsooc8d gm_l4; /* ctx */
    void * gm_l5; /* binds */
    gm_tl874t2atnlh3 gm_l6; /* span */
    uint8_t gm_l7; /* partial */
    uint64_t gm_l9; /* next */
    uint8_t gm_l10; /* all_positional */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    void * gm_l14; /* a */
    uint64_t gm_l15; /* idx */
    gm_t08olq97rscn3 gm_l16; /* n */
    uint64_t gm_l17; /* found */
    void * gm_l18; /* p */
    GM_STACK_CHECK(&F, 820u);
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
    gm_l7 = a7;
    gm_tf5srh4mp4b3i gm_l19;
    gm_trqfvmjtt4sij t11;
    gm_f_list_i33ccm0_sso7d0d((void *)&t11, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l8 = t11;
    gm_l9 = ((uint64_t)0ULL);
    gm_l10 = ((uint8_t)1);
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l11 = t12;
    {
        for (;;) {
            uint64_t t13 = gm_l12;
            uint64_t t14 = gm_l11;
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t16 = gm_l12;
                        gm_l13 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t19 = gm_l13;
                        void * t20 = (void *)(((uint8_t *)t17) + (uintptr_t)t19 * 120);
                        gm_l14 = t20;
                        gm_l15 = ((uint64_t)0ULL);
                        {
                            {
                                void * t21 = gm_l14;
                                uint8_t t22 = (uint8_t)((((uint8_t *)t21))[32] != 0);
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&gm_l16), ((uint8_t *)t21), 32);
                                gm_l10 = ((uint8_t)0);
                                gm_b16_8 t23 = gm_l3;
                                gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                gm_tf5srh4mp4b3i t25 = gm_f_index_of_o9r57ha(t23, t24);
                                gm_l19 = t25;
                                uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
                                if (t26) {
                                    uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                                    gm_l17 = t27;
                                } else {
                                    void * t28 = gm_l0;
                                    gm_tl874t2atnlh3 t29 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l16) + 16));
                                    gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                    gm_tnpifv20irnph t31;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t30);
                                    gm_b16_8 t32 = gm_f_format_v40sfri_sso7d0d((void *)NULL, cx, NULL, t31);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                                    gm_b0_1 t34 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t28, t29, t33);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb3;
                                }
                                uint64_t t35 = gm_l17;
                                gm_l15 = t35;
                                goto gm_lb6;
                            }
gm_lb7:;
                            uint64_t t36 = gm_l9;
                            gm_l15 = t36;
                            uint64_t t37 = gm_l9;
                            uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
                            if (o39) gm_trap("integer overflow in `+`", gm_srcsk3h2du2ldnc, 332, 13);
                            uint64_t t40 = r38;
                            gm_l9 = t40;
                            uint64_t t41 = gm_l15;
                            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint8_t t43 = (t41 >= t42);
                            if (t43) {
                                void * t44 = gm_l0;
                                void * t45 = gm_l14;
                                gm_tl874t2atnlh3 t46 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t45) + 104));
                                gm_b16_8 t47;
                                GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sp7me12frc01v));
                                GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(21));
                                gm_b0_1 t48 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t44, t46, t47);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb3;
                            }
                        }
gm_lb6:;
                        void * t49 = gm_l0;
                        void * t50 = gm_l14;
                        void * t51 = (void *)(((uint8_t *)t50) + 40);
                        void * t52 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t54 = gm_l15;
                        if ((uintptr_t)t54 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t54, t53, gm_srcsk3h2du2ldnc, 338, 33);
                        gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t52) + (uintptr_t)t54 * 4));
                        gm_t9qkh0rsooc8d t56 = gm_l4;
                        void * t57 = gm_l5;
                        void * t58 = gm_f_pattern_5gn6kid_sso7d0d((void *)NULL, cx, NULL, t49, t51, t55, t56, t57);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l18 = t58;
                        void * t59 = (void *)((uint8_t *)&F.l8);
                        uint64_t t60 = gm_l15;
                        if (!((uint64_t)(t60) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcsk3h2du2ldnc, 339, 38);
                        uint32_t t61 = (uint32_t)t60;
                        void * t62 = gm_l18;
                        gm_ttggq7ng4kp3p t63;
                        GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t63 + 0), t61);
                        GM_ST(void *, ((uint8_t *)&t63 + 8), t62);
                        gm_b0_1 t64 = gm_f_push_31airv7_sso7d0d((void *)NULL, cx, NULL, t59, t63);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 320, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t65 = gm_l12;
            uint64_t t66 = (uint64_t)((uint64_t)t65 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t66;
        }
    }
gm_lb1:;
    {
        {
            uint8_t t67 = gm_l7;
            uint8_t t68 = (uint8_t)!t67;
            if (!t68) {
                goto gm_lb9;
            }
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
            uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t71 = (t69 < t70);
            if (!t71) {
                goto gm_lb9;
            }
            uint8_t t72 = gm_l10;
            if (!t72) {
                goto gm_lb9;
            }
            void * t73 = gm_l0;
            gm_tl874t2atnlh3 t74 = gm_l6;
            uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            gm_t2lqu8jsj511d t77;
            GM_ST(uint64_t, ((uint8_t *)&t77 + 0), t75);
            GM_ST(uint64_t, ((uint8_t *)&t77 + 8), t76);
            gm_b16_8 t78 = gm_f_format_vcvtacd_sso7d0d((void *)NULL, cx, NULL, t77);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
            gm_b0_1 t80 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t73, t74, t79);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
    F.ret = t81;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_variant_pattern_8aa0fg2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t9qkh0rsooc8d a5, void * a6, gm_tl874t2atnlh3 a7) {
    struct gm_fr_variant_pattern_8aa0fg2 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* u */
    gm_t08olq97rscn3 gm_l2; /* vname */
    gm_th2lqbo77pvsc gm_l3; /* args */
    gm_t88rcucg1b7uk gm_l4; /* ty */
    gm_t9qkh0rsooc8d gm_l5; /* ctx */
    void * gm_l6; /* binds */
    gm_tl874t2atnlh3 gm_l7; /* span */
    void * gm_l8; /* wild */
    gm_tep2drsl9408b gm_l10; /* uv */
    gm_tf5srh4mp4b3i gm_l11; /* idx */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    uint64_t gm_l16; /* i */
    void * gm_l17; /* payload */
    GM_STACK_CHECK(&F, 1727u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    gm_tdlpv0q69lov1 gm_l18;
    gm_tr07c0cocqm1g gm_l19;
    {
        gm_t88rcucg1b7uk t7 = gm_l4;
        gm_tl874t2atnlh3 t8 = gm_l7;
        gm_tvuahu231phf3 t9;
        memset(&t9, 0, sizeof t9);
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)0ULL));
        void * t10 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t7, &t9, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t10;
    }
    {
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, (((uint8_t *)t11) + 384));
        gm_t88rcucg1b7uk t13 = gm_l1;
        gm_f_union_variants_a7khaqp((void *)&gm_l18, t12, GM_CONV(gm_csguankko4lmhd, t13));
    }
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l18))[24] != 0);
    if (t14) {
        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l18), 24);
    } else {
        void * t15 = gm_l0;
        gm_t88rcucg1b7uk t16 = gm_l1;
        uint8_t t17 = gm_f_is_c_union_p1r4eve(t15, GM_CONV(gm_csguankko4lmhd, t16));
        if (t17) {
            void * t18 = gm_l0;
            gm_tl874t2atnlh3 t19 = gm_l7;
            void * t20 = gm_l0;
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
            gm_t88rcucg1b7uk t22 = gm_l1;
            gm_b16_8 t23 = gm_f_c_union_match_2tgsktr((void *)NULL, cx, NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t24 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t18, t19, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t25 = gm_l8;
            F.ret = t25;
            goto gm_fret;
        }
        {
            gm_tl874t2atnlh3 t26 = gm_l7;
            gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            void * t28 = gm_l0;
            gm_t88rcucg1b7uk t29 = gm_l1;
            gm_b16_8 t30 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t31;
            GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t27);
            GM_ST(gm_b16_8, ((uint8_t *)&t31 + 16), t30);
            gm_b16_8 t32 = gm_f_format_th78uhq((void *)NULL, cx, NULL, &t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
            gm_t4gut2c9fj1kt t34;
            gm_f_error_s6hn871((void *)&t34, (void *)NULL, cx, NULL, t26, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l9 = t34;
        }
        {
            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            gm_b16_8 t36;
            GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sb03flnhs22vb));
            GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(2));
            gm_b16_8 t37;
            GM_ST(void *, (uint8_t *)&t37, (void *)(gm_srqehfttj6ngk));
            GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(3));
            gm_t6j6smj7qoctu t38;
            GM_ST(gm_b16_8, ((uint8_t *)&t38 + 0), t36);
            GM_ST(gm_b16_8, ((uint8_t *)&t38 + 16), t37);
            uint8_t t39 = 0;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t38) + 0, ((uint8_t *)&t35))) t39 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t38) + 16, ((uint8_t *)&t35))) t39 = 1;
            uint8_t t40 = (uint8_t)(t39);
            if (t40) {
                void * t41 = (void *)((uint8_t *)&F.l9);
                gm_b16_8 t42;
                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_s6kke10o4lf1a));
                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(152));
                gm_b0_1 t43 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t41, t42);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_b16_8 t45;
                GM_ST(void *, (uint8_t *)&t45, (void *)(gm_s2hgdf6b9d53s));
                GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(4));
                gm_b16_8 t46;
                GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s026u6q948evn));
                GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(4));
                gm_t6j6smj7qoctu t47;
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t45);
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 16), t46);
                uint8_t t48 = 0;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t47) + 0, ((uint8_t *)&t44))) t48 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t47) + 16, ((uint8_t *)&t44))) t48 = 1;
                uint8_t t49 = (uint8_t)(t48);
                if (t49) {
                    void * t50 = (void *)((uint8_t *)&F.l9);
                    gm_b16_8 t51;
                    GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s2upl3ge3hsl1));
                    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(140));
                    gm_b0_1 t52 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t50, t51);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
        }
        {
            void * t53 = gm_l0;
            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 384));
            gm_b0_1 t55 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t54, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l9)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t56 = gm_l8;
        F.ret = t56;
        goto gm_fret;
    }
    {
        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l10), 24);
    }
    gm_tf5srh4mp4b3i t57;
    memset(&t57, 0, sizeof t57);
    gm_l11 = t57;
    gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
    gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
    gm_l12 = t59;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t60 = gm_l13;
            uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t62 = (t60 < t61);
            if (!t62) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t63 = gm_l13;
                    void * t64 = GM_LD(void *, ((uint8_t *)&gm_l12));
                    uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint64_t t66 = gm_l13;
                    gm_tn8h8p6g79tcs t67 = GM_LD(gm_tn8h8p6g79tcs, (((uint8_t *)t64) + (uintptr_t)t66 * 72));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l19 + 0), t63);
                    GM_ST(gm_tn8h8p6g79tcs, ((uint8_t *)&gm_l19 + 8), t67);
                }
                {
                    {
                        uint64_t t68 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                        gm_l14 = t68;
                        memmove(((uint8_t *)&F.l15), (((uint8_t *)&gm_l19) + 8), 72);
                        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                        gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                        uint8_t t71 = (gm_eq0iqiubfm7e(((uint8_t *)&t69), ((uint8_t *)&t70)));
                        if (t71) {
                            uint64_t t72 = gm_l14;
                            gm_tf5srh4mp4b3i t73;
                            GM_ST(uint8_t, (uint8_t *)&t73 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t73 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t73 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t73), t72);
                            ((uint8_t *)&t73)[8] = 1;
                            gm_l11 = t73;
                            goto gm_lb1;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 464, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t74 = gm_l13;
            uint64_t t75 = (uint64_t)((uint64_t)t74 + (uint64_t)((uint64_t)1ULL));
            gm_l13 = t75;
        }
    }
gm_lb1:;
    uint8_t t76 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
    if (t76) {
        uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
        gm_l16 = t77;
    } else {
        void * t78 = gm_l0;
        gm_tl874t2atnlh3 t79 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
        void * t80 = gm_l0;
        gm_t88rcucg1b7uk t81 = gm_l1;
        gm_b16_8 t82 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t80, t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        gm_t6j6smj7qoctu t84;
        GM_ST(gm_b16_8, ((uint8_t *)&t84 + 0), t82);
        GM_ST(gm_b16_8, ((uint8_t *)&t84 + 16), t83);
        gm_b16_8 t85 = gm_f_format_l002mid((void *)NULL, cx, NULL, &t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
        gm_b0_1 t87 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t78, t79, t86);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t88 = gm_l8;
        F.ret = t88;
        goto gm_fret;
    }
    {
        void * t89 = gm_l0;
        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l10));
        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
        uint64_t t92 = gm_l16;
        if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srcsk3h2du2ldnc, 474, 35);
        gm_tkn42u7na3t81 t93 = GM_LD(gm_tkn42u7na3t81, ((((uint8_t *)t90) + (uintptr_t)t92 * 72) + 16));
        gm_t9qkh0rsooc8d t94 = gm_l5;
        void * t95 = gm_l6;
        gm_tl874t2atnlh3 t96 = gm_l7;
        void * t97 = gm_f_payload_pattern_28pvmeh((void *)NULL, cx, NULL, t89, t93, &(*(gm_t08olq97rscn3 *)((uint8_t *)a2)), &(*(gm_th2lqbo77pvsc *)((uint8_t *)a3)), t94, t95, t96);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t97;
    }
    {
        gm_t88rcucg1b7uk t98 = gm_l4;
        uint64_t t99 = gm_l16;
        if (!((uint64_t)(t99) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcsk3h2du2ldnc, 475, 29);
        uint32_t t100 = (uint32_t)t99;
        void * t101 = gm_l17;
        gm_ttggq7ng4kp3p t102;
        GM_ST(uint32_t, (uint8_t *)&t102 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t102 + 0), t100);
        GM_ST(void *, ((uint8_t *)&t102 + 8), t101);
        gm_tl874t2atnlh3 t103 = gm_l7;
        gm_tvuahu231phf3 t104;
        memset(&t104, 0, sizeof t104);
        GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)8ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t104 + 8), t102);
        void * t105 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t98, &t104, t103);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t105;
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
__attribute__((aligned(4))) void * gm_f_variant_pattern_8aa0fg2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t9qkh0rsooc8d a5, void * a6, gm_tl874t2atnlh3 a7) {
    struct gm_fr_variant_pattern_8aa0fg2 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* u */
    gm_t08olq97rscn3 gm_l2; /* vname */
    gm_th2lqbo77pvsc gm_l3; /* args */
    gm_t88rcucg1b7uk gm_l4; /* ty */
    gm_t9qkh0rsooc8d gm_l5; /* ctx */
    void * gm_l6; /* binds */
    gm_tl874t2atnlh3 gm_l7; /* span */
    void * gm_l8; /* wild */
    gm_tep2drsl9408b gm_l10; /* uv */
    gm_tf5srh4mp4b3i gm_l11; /* idx */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    uint64_t gm_l16; /* i */
    void * gm_l17; /* payload */
    GM_STACK_CHECK(&F, 1727u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    gm_tdlpv0q69lov1 gm_l18;
    gm_tr07c0cocqm1g gm_l19;
    {
        gm_t88rcucg1b7uk t7 = gm_l4;
        gm_tl874t2atnlh3 t8 = gm_l7;
        gm_tvuahu231phf3 t9;
        memset(&t9, 0, sizeof t9);
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)0ULL));
        void * t10 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t7, &t9, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t10;
    }
    {
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, (((uint8_t *)t11) + 384));
        gm_t88rcucg1b7uk t13 = gm_l1;
        gm_f_union_variants_a7khaqp((void *)&gm_l18, t12, GM_CONV(gm_csguankko4lmhd, t13));
    }
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l18))[24] != 0);
    if (t14) {
        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l18), 24);
    } else {
        void * t15 = gm_l0;
        gm_t88rcucg1b7uk t16 = gm_l1;
        uint8_t t17 = gm_f_is_c_union_p1r4eve(t15, GM_CONV(gm_csguankko4lmhd, t16));
        if (t17) {
            void * t18 = gm_l0;
            gm_tl874t2atnlh3 t19 = gm_l7;
            void * t20 = gm_l0;
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
            gm_t88rcucg1b7uk t22 = gm_l1;
            gm_b16_8 t23 = gm_f_c_union_match_2tgsktr_sso7d0d((void *)NULL, cx, NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t24 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t18, t19, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t25 = gm_l8;
            F.ret = t25;
            goto gm_fret;
        }
        {
            gm_tl874t2atnlh3 t26 = gm_l7;
            gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            void * t28 = gm_l0;
            gm_t88rcucg1b7uk t29 = gm_l1;
            gm_b16_8 t30 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t31;
            GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t27);
            GM_ST(gm_b16_8, ((uint8_t *)&t31 + 16), t30);
            gm_b16_8 t32 = gm_f_format_th78uhq_sso7d0d((void *)NULL, cx, NULL, &t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
            gm_t4gut2c9fj1kt t34;
            gm_f_error_s6hn871_sso7d0d((void *)&t34, (void *)NULL, cx, NULL, t26, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l9 = t34;
        }
        {
            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            gm_b16_8 t36;
            GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sb03flnhs22vb));
            GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(2));
            gm_b16_8 t37;
            GM_ST(void *, (uint8_t *)&t37, (void *)(gm_srqehfttj6ngk));
            GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(3));
            gm_t6j6smj7qoctu t38;
            GM_ST(gm_b16_8, ((uint8_t *)&t38 + 0), t36);
            GM_ST(gm_b16_8, ((uint8_t *)&t38 + 16), t37);
            uint8_t t39 = 0;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t38) + 0, ((uint8_t *)&t35))) t39 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t38) + 16, ((uint8_t *)&t35))) t39 = 1;
            uint8_t t40 = (uint8_t)(t39);
            if (t40) {
                void * t41 = (void *)((uint8_t *)&F.l9);
                gm_b16_8 t42;
                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_s6kke10o4lf1a));
                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(152));
                gm_b0_1 t43 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t41, t42);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_b16_8 t45;
                GM_ST(void *, (uint8_t *)&t45, (void *)(gm_s2hgdf6b9d53s));
                GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(4));
                gm_b16_8 t46;
                GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s026u6q948evn));
                GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(4));
                gm_t6j6smj7qoctu t47;
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t45);
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 16), t46);
                uint8_t t48 = 0;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t47) + 0, ((uint8_t *)&t44))) t48 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t47) + 16, ((uint8_t *)&t44))) t48 = 1;
                uint8_t t49 = (uint8_t)(t48);
                if (t49) {
                    void * t50 = (void *)((uint8_t *)&F.l9);
                    gm_b16_8 t51;
                    GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s2upl3ge3hsl1));
                    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(140));
                    gm_b0_1 t52 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t50, t51);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
        }
        {
            void * t53 = gm_l0;
            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 384));
            gm_b0_1 t55 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t54, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l9)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t56 = gm_l8;
        F.ret = t56;
        goto gm_fret;
    }
    {
        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l10), 24);
    }
    gm_tf5srh4mp4b3i t57;
    memset(&t57, 0, sizeof t57);
    gm_l11 = t57;
    gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
    gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
    gm_l12 = t59;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t60 = gm_l13;
            uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t62 = (t60 < t61);
            if (!t62) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t63 = gm_l13;
                    void * t64 = GM_LD(void *, ((uint8_t *)&gm_l12));
                    uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint64_t t66 = gm_l13;
                    gm_tn8h8p6g79tcs t67 = GM_LD(gm_tn8h8p6g79tcs, (((uint8_t *)t64) + (uintptr_t)t66 * 72));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l19 + 0), t63);
                    GM_ST(gm_tn8h8p6g79tcs, ((uint8_t *)&gm_l19 + 8), t67);
                }
                {
                    {
                        uint64_t t68 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                        gm_l14 = t68;
                        memmove(((uint8_t *)&F.l15), (((uint8_t *)&gm_l19) + 8), 72);
                        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                        gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                        uint8_t t71 = (gm_eq0iqiubfm7e(((uint8_t *)&t69), ((uint8_t *)&t70)));
                        if (t71) {
                            uint64_t t72 = gm_l14;
                            gm_tf5srh4mp4b3i t73;
                            GM_ST(uint8_t, (uint8_t *)&t73 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t73 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t73 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t73), t72);
                            ((uint8_t *)&t73)[8] = 1;
                            gm_l11 = t73;
                            goto gm_lb1;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcsk3h2du2ldnc, 464, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t74 = gm_l13;
            uint64_t t75 = (uint64_t)((uint64_t)t74 + (uint64_t)((uint64_t)1ULL));
            gm_l13 = t75;
        }
    }
gm_lb1:;
    uint8_t t76 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
    if (t76) {
        uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
        gm_l16 = t77;
    } else {
        void * t78 = gm_l0;
        gm_tl874t2atnlh3 t79 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
        void * t80 = gm_l0;
        gm_t88rcucg1b7uk t81 = gm_l1;
        gm_b16_8 t82 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t80, t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        gm_t6j6smj7qoctu t84;
        GM_ST(gm_b16_8, ((uint8_t *)&t84 + 0), t82);
        GM_ST(gm_b16_8, ((uint8_t *)&t84 + 16), t83);
        gm_b16_8 t85 = gm_f_format_l002mid_sso7d0d((void *)NULL, cx, NULL, &t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
        gm_b0_1 t87 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t78, t79, t86);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t88 = gm_l8;
        F.ret = t88;
        goto gm_fret;
    }
    {
        void * t89 = gm_l0;
        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l10));
        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
        uint64_t t92 = gm_l16;
        if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srcsk3h2du2ldnc, 474, 35);
        gm_tkn42u7na3t81 t93 = GM_LD(gm_tkn42u7na3t81, ((((uint8_t *)t90) + (uintptr_t)t92 * 72) + 16));
        gm_t9qkh0rsooc8d t94 = gm_l5;
        void * t95 = gm_l6;
        gm_tl874t2atnlh3 t96 = gm_l7;
        void * t97 = gm_f_payload_pattern_28pvmeh_sso7d0d((void *)NULL, cx, NULL, t89, t93, &(*(gm_t08olq97rscn3 *)((uint8_t *)a2)), &(*(gm_th2lqbo77pvsc *)((uint8_t *)a3)), t94, t95, t96);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t97;
    }
    {
        gm_t88rcucg1b7uk t98 = gm_l4;
        uint64_t t99 = gm_l16;
        if (!((uint64_t)(t99) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcsk3h2du2ldnc, 475, 29);
        uint32_t t100 = (uint32_t)t99;
        void * t101 = gm_l17;
        gm_ttggq7ng4kp3p t102;
        GM_ST(uint32_t, (uint8_t *)&t102 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t102 + 0), t100);
        GM_ST(void *, ((uint8_t *)&t102 + 8), t101);
        gm_tl874t2atnlh3 t103 = gm_l7;
        gm_tvuahu231phf3 t104;
        memset(&t104, 0, sizeof t104);
        GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)8ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t104 + 8), t102);
        void * t105 = gm_f_mk_pat_hr2l6c4_sso7d0d((void *)NULL, cx, NULL, t98, &t104, t103);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t105;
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
