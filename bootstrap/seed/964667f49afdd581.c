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
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; } gm_c4tbnbi68ao_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_16_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_ch3g3buh6cp_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cka88d5t8lu_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; } gm_cl03rhutns3_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cojk58d4vkf_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1reb3emj9h_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1scni137cj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4v9vhi2n29_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k5ulajp1jom_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k79b62192ea_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8es5nuetm8_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8fruav5okp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8jj7v26652_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8u55k3h423_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9j32p9pcho_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9t763nmkvm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kaau0akm9gd_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kanv0updc4e_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kapes9g35cv_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kc7rsq95ghd_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdmnkqtfldp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdtei2fajat_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_keqkvqk13jo_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kg0bpgb5ov5_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kgt4bto0tmt_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kh32t1gv3ed_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_khp5ombcao0_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ki4lich9lsn_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kiiubtvdrqu_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kj0l2sa0a21_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kkauija9iev_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kl08oprie5i_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km587c7vp87_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kmfdnu2ouj4_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ko4lm8b7o6b_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_koehblt2jl7_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kp338cjivec_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kpcg405k59t_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kpecu49r5m3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kppba70426l_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kqhb3pdvd8o_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kqrod09tec6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_krikhke02ie_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_krj2g1q1tns_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktrpnmts6qh_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kuok24in62e_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kv17k6a87tq_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; int64_t f1; gm_b16_8 f2; } gm_tqj9esv5ukti3;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_b16_8 f0; gm_tqj9esv5ukti3 f1; } gm_tggvvh3lncvcg;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tqj9esv5ukti3) == 40 && _Alignof(gm_tqj9esv5ukti3) == 8 && offsetof(gm_tqj9esv5ukti3, f0) == 0 && offsetof(gm_tqj9esv5ukti3, f1) == 16 && offsetof(gm_tqj9esv5ukti3, f2) == 24, "layout of `Doc`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tggvvh3lncvcg) == 56 && _Alignof(gm_tggvvh3lncvcg) == 8 && offsetof(gm_tggvvh3lncvcg, f0) == 0 && offsetof(gm_tggvvh3lncvcg, f1) == 16, "layout of `Slot(string, Doc)`");
struct gm_fr_current_entt2ho {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_dir_of_ho73hue {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_for_body_48j23nk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_7vg4st5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_rb4acgi {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* parts */
    gm_b0_1 ret;
    gm_b0_1 w0;
};
struct gm_fr_for_body_ur77iss {
    gm_frame h;
    gm_tggvvh3lncvcg l0; /* <item> */
    gm_tggvvh3lncvcg l1; /* kv */
    gm_b0_1 ret;
};
struct gm_fr_heap_alloc_3fj7sbi {
    gm_frame h;
    void * ret;
};
struct gm_fr_heap_free_5m809t7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_heap_remap_c8h22n9 {
    gm_frame h;
    void * ret;
};
struct gm_fr_heap_resize_493jqcr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_open_dirs_9ud02ot {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* dirs */
    gm_trqfvmjtt4sij ret;
    gm_b0_1 w0;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_terms_gfuh3dq {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* words */
    gm_trqfvmjtt4sij l3; /* content */
    gm_trqfvmjtt4sij l8; /* out */
    gm_b16_8 l12; /* w */
    gm_trqfvmjtt4sij l13; /* alts */
    uint8_t l17; /* in_group */
    gm_trqfvmjtt4sij ret;
    gm_b0_1 w0;
    gm_b0_1 w4;
    gm_b0_1 w5;
};
gm_t3mf58gv9kf3n gm_dt3t1u951rul_seekqe9_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dt3t1u951rul_seekqe9_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_entt2ho(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dir_of_ho73hue(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_rvvnnor(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_48j23nk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_7vg4st5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_d6q592e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_fiq7rf4(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_ur77iss(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void * gm_f_heap_alloc_3fj7sbi(void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) void gm_f_heap_free_5m809t7(void * a0, void * a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) void * gm_f_heap_remap_c8h22n9(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4);
inline __attribute__((aligned(4))) uint8_t gm_f_heap_resize_493jqcr(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) void gm_f_parent_lk0iero(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
extern const uint8_t gm_c01amogfnq1[3] __attribute__((aligned(1)));
extern const uint8_t gm_c099vnnrl4k[25] __attribute__((aligned(1)));
extern const uint8_t gm_c09u74kvf9h[13] __attribute__((aligned(1)));
extern const uint8_t gm_c0a12hgb92j[36] __attribute__((aligned(1)));
extern const uint8_t gm_c0f5fp79l63[14] __attribute__((aligned(1)));
extern const uint8_t gm_c0n5n0ghkru[13] __attribute__((aligned(1)));
extern const uint8_t gm_c0oup9g43ut[18] __attribute__((aligned(1)));
extern const uint8_t gm_c13tbvpfvpd[13] __attribute__((aligned(1)));
extern const uint8_t gm_c19g30clc28[5] __attribute__((aligned(1)));
extern const uint8_t gm_c19ui46kit7[10] __attribute__((aligned(1)));
extern const uint8_t gm_c1eoad251h1[10] __attribute__((aligned(1)));
extern const uint8_t gm_c1unedu7mai[18] __attribute__((aligned(1)));
extern const uint8_t gm_c29etqincf4[17] __attribute__((aligned(1)));
extern const uint8_t gm_c2k1f2jhbqh[10] __attribute__((aligned(1)));
extern const uint8_t gm_c2qasjcr5qo[6] __attribute__((aligned(1)));
extern const uint8_t gm_c2t090pipq3[17] __attribute__((aligned(1)));
extern const uint8_t gm_c31001stuup[13] __attribute__((aligned(1)));
extern const uint8_t gm_c3r46h2npg4[32] __attribute__((aligned(1)));
extern const uint8_t gm_c40fejj7lfq[17] __attribute__((aligned(1)));
extern const uint8_t gm_c433keo1ggm[5] __attribute__((aligned(1)));
extern const uint8_t gm_c43425hq04q[13] __attribute__((aligned(1)));
extern const uint8_t gm_c49vbslcnv7[4] __attribute__((aligned(1)));
extern const uint8_t gm_c4eiqep2n0u[9] __attribute__((aligned(1)));
extern const uint8_t gm_c4jhf5b930d[17] __attribute__((aligned(1)));
extern const gm_c4tbnbi68ao_t gm_c4tbnbi68ao[1] __attribute__((aligned(8)));
extern const uint8_t gm_c51evv17gqp[13] __attribute__((aligned(1)));
extern const uint8_t gm_c54msktltch[10] __attribute__((aligned(1)));
extern const uint8_t gm_c56m9jg65kg[3] __attribute__((aligned(1)));
extern const uint8_t gm_c5dhf54lj9h[1] __attribute__((aligned(1)));
extern const uint8_t gm_c5j5af0nq8n[13] __attribute__((aligned(1)));
extern const uint8_t gm_c5kurbprf62[22] __attribute__((aligned(1)));
extern const uint8_t gm_c5led8t7730[39] __attribute__((aligned(1)));
extern const uint8_t gm_c5lrgm5j673[5] __attribute__((aligned(1)));
extern const uint8_t gm_c5plf4d35dk[13] __attribute__((aligned(1)));
extern const uint8_t gm_c6j4khopbdp[82] __attribute__((aligned(1)));
extern const uint8_t gm_c6m08ftea2t[6] __attribute__((aligned(1)));
extern const uint8_t gm_c6s0f6lbp98[6] __attribute__((aligned(1)));
extern const uint8_t gm_c6s67f069bl[16] __attribute__((aligned(1)));
extern const uint8_t gm_c78abmca03o[13] __attribute__((aligned(1)));
extern const uint8_t gm_c78tgi0epnk[2] __attribute__((aligned(1)));
extern const uint8_t gm_c79658jb5vb[3] __attribute__((aligned(1)));
extern const uint8_t gm_c79qa1s1lpv[1] __attribute__((aligned(1)));
extern const uint8_t gm_c7dp33o2jfc[6] __attribute__((aligned(1)));
extern const uint8_t gm_c7eeuhrqkm5[6] __attribute__((aligned(1)));
extern const uint8_t gm_c7jikq4ggbu[8] __attribute__((aligned(1)));
extern const uint8_t gm_c7ltnjoj7h0[12] __attribute__((aligned(1)));
extern const uint8_t gm_c7uv1c2frp6[7] __attribute__((aligned(1)));
extern const uint8_t gm_c8a5rud5775[3] __attribute__((aligned(1)));
extern const uint8_t gm_c8ig4llkt6o[13] __attribute__((aligned(1)));
extern const uint8_t gm_c92s8l3kjvj[16] __attribute__((aligned(1)));
extern const uint8_t gm_c98lb46hl68[14] __attribute__((aligned(1)));
extern const uint8_t gm_c9c6qa3epb5[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9cmqrb5nuj[10] __attribute__((aligned(1)));
extern const uint8_t gm_c9gbtic0o97[5] __attribute__((aligned(1)));
extern const uint8_t gm_camiggm5l2j[9] __attribute__((aligned(1)));
extern const uint8_t gm_capvqjk6u1v[2] __attribute__((aligned(1)));
extern const uint8_t gm_cavsou3kqt1[18] __attribute__((aligned(1)));
extern const uint8_t gm_cbir49ice2h[18] __attribute__((aligned(1)));
extern const uint8_t gm_cbk7fb0v4v2[9] __attribute__((aligned(1)));
extern const uint8_t gm_cbs3m8uig2i[11] __attribute__((aligned(1)));
extern const uint8_t gm_cc6fpo8p7e9[2] __attribute__((aligned(1)));
extern const uint8_t gm_ccvnkvpsr0h[21] __attribute__((aligned(1)));
extern const uint8_t gm_cd3asp9tet0[13] __attribute__((aligned(1)));
extern const uint8_t gm_cdtkluc7a3s[14] __attribute__((aligned(1)));
extern const uint8_t gm_cea6pgnr9af[14] __attribute__((aligned(1)));
extern const uint8_t gm_ceo50ect6mt[5] __attribute__((aligned(1)));
extern const uint8_t gm_cepccru8ka8[6] __attribute__((aligned(1)));
extern const uint8_t gm_cfgpouj1tf2[7] __attribute__((aligned(1)));
extern const uint8_t gm_cfslp7hoejg[3] __attribute__((aligned(1)));
extern const uint8_t gm_cg10piafls0[6] __attribute__((aligned(1)));
extern const uint8_t gm_cg5b54h69cm[3] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_6[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg8fuu8b6b5[3] __attribute__((aligned(1)));
extern const void *const gm_cgd1khc5sal[4] __attribute__((aligned(8)));
extern const uint8_t gm_cgn29r9e0i5[17] __attribute__((aligned(1)));
extern const uint8_t gm_cgoj4ekd4vv[17] __attribute__((aligned(1)));
extern const uint8_t gm_cgqsormmsi7[12] __attribute__((aligned(1)));
extern const gm_cgsmfcq937e_16_t gm_cgsmfcq937e_16[1] __attribute__((aligned(8)));
extern const gm_ch3g3buh6cp_t gm_ch3g3buh6cp[1] __attribute__((aligned(8)));
extern const uint8_t gm_ch5ml6cehoi[7] __attribute__((aligned(1)));
extern const uint8_t gm_ch6j88vtkil[2] __attribute__((aligned(1)));
extern const uint8_t gm_chcoqf48huj[1] __attribute__((aligned(1)));
extern const uint8_t gm_ci0eqhs9uu4[5] __attribute__((aligned(1)));
extern const uint8_t gm_cibj93j92q4[17] __attribute__((aligned(1)));
extern const uint8_t gm_cibude7cge7[14] __attribute__((aligned(1)));
extern const uint8_t gm_cj0misocctt[13] __attribute__((aligned(1)));
extern const uint8_t gm_cjafjj2b83a[2] __attribute__((aligned(1)));
extern const uint8_t gm_cjfbjq1704v[15] __attribute__((aligned(1)));
extern const uint8_t gm_cjlmdi2jlvk[1] __attribute__((aligned(1)));
extern const uint8_t gm_cjo53irmdpb[71] __attribute__((aligned(1)));
extern const uint8_t gm_cjut1evranu[9] __attribute__((aligned(1)));
extern const uint8_t gm_cjvp6fhb4up[11] __attribute__((aligned(1)));
extern const gm_cka88d5t8lu_t gm_cka88d5t8lu[1] __attribute__((aligned(8)));
extern const uint8_t gm_ckahn0ehf27[1] __attribute__((aligned(8)));
extern const uint8_t gm_ckfl9pu50jq[13] __attribute__((aligned(1)));
extern const gm_cl03rhutns3_t gm_cl03rhutns3[1] __attribute__((aligned(8)));
extern const uint8_t gm_cl30u28dqtc[17] __attribute__((aligned(1)));
extern const uint8_t gm_cl9mf80irg3[3] __attribute__((aligned(1)));
extern const uint8_t gm_cm0cjka0fpf[11] __attribute__((aligned(1)));
extern const uint8_t gm_cm3o5mqhcim[3] __attribute__((aligned(1)));
extern const uint8_t gm_cmcrncrr89v[12] __attribute__((aligned(1)));
extern const uint8_t gm_cmmq284mvbk[7] __attribute__((aligned(1)));
extern const uint8_t gm_cmq9in3i5gq[3] __attribute__((aligned(1)));
extern const uint8_t gm_cn2c0dgg5e8[4] __attribute__((aligned(1)));
extern const uint8_t gm_cnlq7csqqrf[1] __attribute__((aligned(8)));
extern const uint8_t gm_cno26of5a7u[8] __attribute__((aligned(1)));
extern const uint8_t gm_cnupg9tkv4t[4] __attribute__((aligned(1)));
extern const uint8_t gm_co0amvig9ac[7] __attribute__((aligned(1)));
extern const uint8_t gm_cofcoj2h5tm[3] __attribute__((aligned(1)));
extern const uint8_t gm_cofnjhgl7i4[23] __attribute__((aligned(1)));
extern const uint8_t gm_cohiu0r57ve[14] __attribute__((aligned(1)));
extern const uint8_t gm_coj5ig90obd[5] __attribute__((aligned(1)));
extern const gm_cojk58d4vkf_t gm_cojk58d4vkf[1] __attribute__((aligned(8)));
extern const uint8_t gm_coobb7mgu3c[11] __attribute__((aligned(1)));
extern const uint8_t gm_cov4nkdc3a1[7] __attribute__((aligned(1)));
extern const uint8_t gm_cp10508qfq2[9] __attribute__((aligned(1)));
extern const uint8_t gm_cpeh52lo85r[12] __attribute__((aligned(1)));
extern const uint8_t gm_cpk106ndf0n[5] __attribute__((aligned(1)));
extern const uint8_t gm_cps1bptmplv[146] __attribute__((aligned(1)));
extern const uint8_t gm_cq4ob0s8643[13] __attribute__((aligned(1)));
extern const uint8_t gm_cqmdcpksict[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqmh9ctmru3[8] __attribute__((aligned(1)));
extern const uint8_t gm_crd2ge22119[6] __attribute__((aligned(1)));
extern const uint8_t gm_crqc5o85pbm[14] __attribute__((aligned(1)));
extern const uint8_t gm_crthrtmpk9i[2] __attribute__((aligned(1)));
extern const uint8_t gm_csa6iplph6u[7] __attribute__((aligned(1)));
extern const uint8_t gm_csoii12j71c[5] __attribute__((aligned(1)));
extern const uint8_t gm_csrkakoja9p[11] __attribute__((aligned(1)));
extern const uint8_t gm_ct1odh8b6pq[12] __attribute__((aligned(1)));
extern const uint8_t gm_ct7d9bu26ct[11] __attribute__((aligned(1)));
extern const uint8_t gm_cta94eldhtr[24] __attribute__((aligned(1)));
extern const uint8_t gm_ctabu3cd9nt[6] __attribute__((aligned(1)));
extern const uint8_t gm_ctaqhd83op0[12] __attribute__((aligned(1)));
extern const uint8_t gm_ctd8je0lupn[60] __attribute__((aligned(1)));
extern const uint8_t gm_ctpnchchr9h[8] __attribute__((aligned(1)));
extern const uint8_t gm_cts0mdk4d1m[2] __attribute__((aligned(1)));
extern const uint8_t gm_ctsgq16sumf[3] __attribute__((aligned(1)));
extern const uint8_t gm_cu7epimqni2[3] __attribute__((aligned(1)));
extern const uint8_t gm_cuk7s23am23[4] __attribute__((aligned(1)));
extern const uint8_t gm_cutlkg8309m[9] __attribute__((aligned(1)));
extern const uint8_t gm_cuuf7a203o7[1] __attribute__((aligned(1)));
extern const uint8_t gm_cvb3726geh8[3] __attribute__((aligned(1)));
extern const uint8_t gm_cvs3lg2tirg[9] __attribute__((aligned(1)));
extern const uint8_t gm_cvutccafhbd[13] __attribute__((aligned(1)));
extern void *const gm_hd3t1u951rul_seekqe9[];
extern void *const gm_hl5d2pdimfj1_sso7d0d[];
extern void *const gm_hl6q8d6alfsa[];
extern void *const gm_hlfhtq9vee81_sso7d0d[];
extern void *const gm_hlkh6elnidvb_sso7d0d[];
extern void *const gm_hlkhfo3tqf44[];
extern void *const gm_hlqsc89159l1[];
extern const gm_k1reb3emj9h_t gm_k1reb3emj9h[1] __attribute__((aligned(8)));
extern const gm_k1scni137cj_t gm_k1scni137cj[1] __attribute__((aligned(8)));
extern const gm_k4v9vhi2n29_t gm_k4v9vhi2n29[1] __attribute__((aligned(8)));
extern const gm_k5ulajp1jom_t gm_k5ulajp1jom[1] __attribute__((aligned(8)));
extern const gm_k79b62192ea_t gm_k79b62192ea[1] __attribute__((aligned(8)));
extern const gm_k8es5nuetm8_t gm_k8es5nuetm8[1] __attribute__((aligned(8)));
extern const gm_k8fruav5okp_t gm_k8fruav5okp[1] __attribute__((aligned(8)));
extern const gm_k8jj7v26652_t gm_k8jj7v26652[1] __attribute__((aligned(8)));
extern const gm_k8u55k3h423_t gm_k8u55k3h423[1] __attribute__((aligned(8)));
extern const gm_k9j32p9pcho_t gm_k9j32p9pcho[1] __attribute__((aligned(8)));
extern const gm_k9t763nmkvm_t gm_k9t763nmkvm[1] __attribute__((aligned(8)));
extern const gm_kaau0akm9gd_t gm_kaau0akm9gd[1] __attribute__((aligned(8)));
extern const gm_kanv0updc4e_t gm_kanv0updc4e[1] __attribute__((aligned(8)));
extern const gm_kapes9g35cv_t gm_kapes9g35cv[1] __attribute__((aligned(8)));
extern const gm_kc7rsq95ghd_t gm_kc7rsq95ghd[1] __attribute__((aligned(8)));
extern const gm_kdmnkqtfldp_t gm_kdmnkqtfldp[1] __attribute__((aligned(8)));
extern const gm_kdtei2fajat_t gm_kdtei2fajat[1] __attribute__((aligned(8)));
extern const gm_keqkvqk13jo_t gm_keqkvqk13jo[1] __attribute__((aligned(8)));
extern const gm_kg0bpgb5ov5_t gm_kg0bpgb5ov5[1] __attribute__((aligned(8)));
extern const gm_kgt4bto0tmt_t gm_kgt4bto0tmt[1] __attribute__((aligned(8)));
extern const gm_kh32t1gv3ed_t gm_kh32t1gv3ed[1] __attribute__((aligned(8)));
extern const gm_khp5ombcao0_t gm_khp5ombcao0[1] __attribute__((aligned(8)));
extern const gm_ki4lich9lsn_t gm_ki4lich9lsn[1] __attribute__((aligned(8)));
extern const gm_kiiubtvdrqu_t gm_kiiubtvdrqu[1] __attribute__((aligned(8)));
extern const gm_kj0l2sa0a21_t gm_kj0l2sa0a21[1] __attribute__((aligned(8)));
extern const gm_kkauija9iev_t gm_kkauija9iev[1] __attribute__((aligned(8)));
extern const gm_kl08oprie5i_t gm_kl08oprie5i[1] __attribute__((aligned(8)));
extern const gm_km587c7vp87_t gm_km587c7vp87[1] __attribute__((aligned(8)));
extern const gm_kmfdnu2ouj4_t gm_kmfdnu2ouj4[1] __attribute__((aligned(8)));
extern const gm_ko4lm8b7o6b_t gm_ko4lm8b7o6b[1] __attribute__((aligned(8)));
extern const gm_koehblt2jl7_t gm_koehblt2jl7[1] __attribute__((aligned(8)));
extern const gm_kp338cjivec_t gm_kp338cjivec[1] __attribute__((aligned(8)));
extern const gm_kpcg405k59t_t gm_kpcg405k59t[1] __attribute__((aligned(8)));
extern const gm_kpecu49r5m3_t gm_kpecu49r5m3[1] __attribute__((aligned(8)));
extern const gm_kppba70426l_t gm_kppba70426l[1] __attribute__((aligned(8)));
extern const gm_kqhb3pdvd8o_t gm_kqhb3pdvd8o[1] __attribute__((aligned(8)));
extern const gm_kqrod09tec6_t gm_kqrod09tec6[1] __attribute__((aligned(8)));
extern const gm_krikhke02ie_t gm_krikhke02ie[1] __attribute__((aligned(8)));
extern const gm_krj2g1q1tns_t gm_krj2g1q1tns[1] __attribute__((aligned(8)));
extern const gm_ktrpnmts6qh_t gm_ktrpnmts6qh[1] __attribute__((aligned(8)));
extern const gm_kuok24in62e_t gm_kuok24in62e[1] __attribute__((aligned(8)));
extern const gm_kv17k6a87tq_t gm_kv17k6a87tq[1] __attribute__((aligned(8)));
extern const uint8_t gm_s03c24qg7i06q[13];
extern const uint8_t gm_s03itq0fotubb[14];
extern const uint8_t gm_s05336tfii06a[18];
extern const uint8_t gm_s0711tosuonfc[111];
extern const uint8_t gm_s08qu1nakvept[22];
extern const uint8_t gm_s098k4lu72kkr[6];
extern const uint8_t gm_s09rebkngh86a[34];
extern const uint8_t gm_s0a1978iad5c9[5];
extern const uint8_t gm_s0ajsem4h8nft[58];
extern const uint8_t gm_s0aqhubr4upni[7];
extern const uint8_t gm_s0b795193rvs2[7];
extern const uint8_t gm_s0bc9s1qderg8[70];
extern const uint8_t gm_s0dtioet3p4f6[23];
extern const uint8_t gm_s0eipmcrsllno[8];
extern const uint8_t gm_s0ekdv2e29auo[58];
extern const uint8_t gm_s0f4hcujnvqta[95];
extern const uint8_t gm_s0i5jt569non3[41];
extern const uint8_t gm_s0ibfi39mcc7n[9];
extern const uint8_t gm_s0johk446liuj[28];
extern const uint8_t gm_s0l23cihh74d7[24];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0m3gh47554ab[6];
extern const uint8_t gm_s0mm4r75od12l[7];
extern const uint8_t gm_s0qfhsu29ohf6[14];
extern const uint8_t gm_s0s0aq2lhn254[22];
extern const uint8_t gm_s0s45q9kur545[15];
extern const uint8_t gm_s0tt0537if3ve[29];
extern const uint8_t gm_s10iv34fu7qe7[3];
extern const uint8_t gm_s10qn2lc8ck56[78];
extern const uint8_t gm_s110h94f6afmb[10];
extern const uint8_t gm_s117vpht2ap2c[34];
extern const uint8_t gm_s11md0m8iil36[10];
extern const uint8_t gm_s13vssup4nqsr[12];
extern const uint8_t gm_s147lrab6u68i[29];
extern const uint8_t gm_s15c9j2vv1d2a[39];
extern const uint8_t gm_s15tjb1oda5hu[6];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1b0nuksrh572[29];
extern const uint8_t gm_s1bpuqd44lur7[7];
extern const uint8_t gm_s1ecdmpgj8faq[24];
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s1fshvu7vb9i4[16];
extern const uint8_t gm_s1hspsqta2g4h[9];
extern const uint8_t gm_s1i00i6e3g77j[3];
extern const uint8_t gm_s1k6vrpuaktdj[13];
extern const uint8_t gm_s1l7s35k2bj17[8];
extern const uint8_t gm_s1lhcbtcsfti8[10];
extern const uint8_t gm_s1mc2427h3p1h[9];
extern const uint8_t gm_s1mpnj2pft90s[13];
extern const uint8_t gm_s1nvbb638rr96[8];
extern const uint8_t gm_s1o0cl13ab3oc[18];
extern const uint8_t gm_s1p5ld7i8mkfu[10];
extern const uint8_t gm_s1r4msb7spg8n[4];
extern const uint8_t gm_s1r58jmps9mcc[7];
extern const uint8_t gm_s1rpc945q7l9o[15];
extern const uint8_t gm_s1tfd03l0gv6e[14];
extern const uint8_t gm_s1utcdes4r8ku[7];
extern const uint8_t gm_s20mq4dk47bdd[4];
extern const uint8_t gm_s234c3ipgrtdk[23];
extern const uint8_t gm_s23n3pek53qm1[24];
extern const uint8_t gm_s24et6r4rgifd[16];
extern const uint8_t gm_s24mra5tninbk[15];
extern const uint8_t gm_s26gmgbksn2pm[61];
extern const uint8_t gm_s274psem80gbe[10];
extern const uint8_t gm_s276s8986o4r3[23];
extern const uint8_t gm_s27jprdv4pn6e[10];
extern const uint8_t gm_s27tupsc0esm0[17];
extern const uint8_t gm_s2896q8ilkoo5[13];
extern const uint8_t gm_s2a79sijj7npo[89];
extern const uint8_t gm_s2a85dvpmjp4u[14];
extern const uint8_t gm_s2ajd99amm26t[22];
extern const uint8_t gm_s2b0c82djj6s1[48];
extern const uint8_t gm_s2buj1uhvd9a3[12];
extern const uint8_t gm_s2bumqed39p41[17];
extern const uint8_t gm_s2esennel4fsa[38];
extern const uint8_t gm_s2gasbe9l6j77[33];
extern const uint8_t gm_s2ha7brjf2gmp[7];
extern const uint8_t gm_s2j5j1obh5p7l[6];
extern const uint8_t gm_s2j8t1jqamft8[5];
extern const uint8_t gm_s2ki7bbh8vr1r[36];
extern const uint8_t gm_s2kubr08sqj72[15];
extern const uint8_t gm_s2lvi3hi0vkjl[30];
extern const uint8_t gm_s2m4r2316r14d[11];
extern const uint8_t gm_s2n2cdbc6724t[10];
extern const uint8_t gm_s2ne1bsose7md[36];
extern const uint8_t gm_s2njr10ukn00m[75];
extern const uint8_t gm_s2o9ogopuec6c[108];
extern const uint8_t gm_s2oqp92hnbubt[11];
extern const uint8_t gm_s2u39v9cvqcq0[7];
extern const uint8_t gm_s2u46tincrqmv[25];
extern const uint8_t gm_s2u7e0bju5qb8[28];
extern const uint8_t gm_s2umangg4hn1g[15];
extern const uint8_t gm_s2urait735ofq[5];
extern const uint8_t gm_s2vj6kgk19dag[32];
extern const uint8_t gm_s3347hvco05di[6];
extern const uint8_t gm_s33hvuvcdjs1b[11];
extern const uint8_t gm_s37fd9b6cijks[4];
extern const uint8_t gm_s38t0si42sbdd[49];
extern const uint8_t gm_s38tls6kgrac3[19];
extern const uint8_t gm_s3bkmscn5fi56[3];
extern const uint8_t gm_s3duthvmnjluh[148];
extern const uint8_t gm_s3ea3k3og84ri[9];
extern const uint8_t gm_s3gqldvcud6t6[17];
extern const uint8_t gm_s3hg5go4uihat[52];
extern const uint8_t gm_s3horpa2mrqbe[18];
extern const uint8_t gm_s3jllttnltak3[26];
extern const uint8_t gm_s3js9g3l46oiv[40];
extern const uint8_t gm_s3ku3d0vbon9r[12];
extern const uint8_t gm_s3l29dojrpo6a[12];
extern const uint8_t gm_s3lqm9addfamn[56];
extern const uint8_t gm_s3m12mc3q4gpj[71];
extern const uint8_t gm_s3nhq46nogqdt[12];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3p8gug7bvl1p[3];
extern const uint8_t gm_s3q858hngo0ho[39];
extern const uint8_t gm_s3t2d4i4t34ct[74];
extern const uint8_t gm_s3tqkqetpkgjr[84];
extern const uint8_t gm_s3vboaodpmi9a[4];
extern const uint8_t gm_s41bap0m04tt9[12];
extern const uint8_t gm_s41h7dv6tes4i[57];
extern const uint8_t gm_s42atdm90l4do[14];
extern const uint8_t gm_s42pvrkgmckub[58];
extern const uint8_t gm_s47vkvk3kjf2j[21];
extern const uint8_t gm_s48n17gh1k2md[3];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4bcn9pd0h83n[48];
extern const uint8_t gm_s4bf0cndbl9lv[3];
extern const uint8_t gm_s4cess8gum6i7[6];
extern const uint8_t gm_s4gt1buiaiaiq[3];
extern const uint8_t gm_s4hebgv4lrlsa[74];
extern const uint8_t gm_s4i1t9tcolakn[48];
extern const uint8_t gm_s4jglh3q4fib8[12];
extern const uint8_t gm_s4jmvuc273b30[12];
extern const uint8_t gm_s4l3p0f0c6mmc[44];
extern const uint8_t gm_s4l8gsliehera[17];
extern const uint8_t gm_s4lj2bemc87jp[3];
extern const uint8_t gm_s4lmdtjb9rnah[70];
extern const uint8_t gm_s4n8c66u7mg94[19];
extern const uint8_t gm_s4o541hcfllua[9];
extern const uint8_t gm_s4oil3epcv041[3];
extern const uint8_t gm_s4onckds802vc[101];
extern const uint8_t gm_s4pv32nkh7r2r[11];
extern const uint8_t gm_s4qdnvncmlkvc[11];
extern const uint8_t gm_s4qg9pu9r16jq[7];
extern const uint8_t gm_s4rugtmn8jarn[57];
extern const uint8_t gm_s4uu8ali3icr8[40];
extern const uint8_t gm_s542rn9shphg8[16];
extern const uint8_t gm_s57kk096d0ite[45];
extern const uint8_t gm_s57qe8p5hq2v9[13];
extern const uint8_t gm_s5aj93skvhpnl[17];
extern const uint8_t gm_s5dln0neuav6j[11];
extern const uint8_t gm_s5ekjpc01hg0v[6];
extern const uint8_t gm_s5epronuu4280[7];
extern const uint8_t gm_s5i5916q14n4u[11];
extern const uint8_t gm_s5lqhiu2bn6of[8];
extern const uint8_t gm_s5m8hf43qu2i7[27];
extern const uint8_t gm_s5m8rkq92eohf[82];
extern const uint8_t gm_s5m9qimbv7e8k[3];
extern const uint8_t gm_s5pra70i8o734[14];
extern const uint8_t gm_s5s1m7053mh3n[8];
extern const uint8_t gm_s5sdmhb4570qm[20];
extern const uint8_t gm_s5u1jd4mc0941[32];
extern const uint8_t gm_s5u5a7gd2hl9p[6];
extern const uint8_t gm_s5udr3eget84q[6];
extern const uint8_t gm_s5url3si4frr2[69];
extern const uint8_t gm_s65dghs61r7cp[13];
extern const uint8_t gm_s65mpkcbhj822[97];
extern const uint8_t gm_s66ph0gfa95db[14];
extern const uint8_t gm_s675qdc57vqo0[49];
extern const uint8_t gm_s688e8m4pgcda[6];
extern const uint8_t gm_s698f88psjcgf[12];
extern const uint8_t gm_s6aprmc3mqp0t[2];
extern const uint8_t gm_s6d57grm686e3[27];
extern const uint8_t gm_s6g1vvoofsgo5[21];
extern const uint8_t gm_s6hq50r4rk7e6[26];
extern const uint8_t gm_s6irgfsq8fqgh[6];
extern const uint8_t gm_s6kvnpuo6o71f[26];
extern const uint8_t gm_s6l05ht8j7sia[50];
extern const uint8_t gm_s6lr92ekld44s[13];
extern const uint8_t gm_s6m1a6s4q8cuh[50];
extern const uint8_t gm_s6nsj8sc6uhgg[17];
extern const uint8_t gm_s6pe06l7iops0[5];
extern const uint8_t gm_s6q7rsv30u3ma[34];
extern const uint8_t gm_s6rmjmkjior9j[13];
extern const uint8_t gm_s6t4r831mukdr[3];
extern const uint8_t gm_s6u6c6o8c4lg0[5];
extern const uint8_t gm_s6unagr666v56[22];
extern const uint8_t gm_s72l6okdj2d3g[95];
extern const uint8_t gm_s72spi38glhvs[10];
extern const uint8_t gm_s786i8duem00q[27];
extern const uint8_t gm_s78m4481dj77r[9];
extern const uint8_t gm_s78naq2blbmbt[32];
extern const uint8_t gm_s7a0708p0cdgv[38];
extern const uint8_t gm_s7a42e93eb2m6[15];
extern const uint8_t gm_s7ask116vkbm5[20];
extern const uint8_t gm_s7cks7bv4b1j4[28];
extern const uint8_t gm_s7eippa38tft8[7];
extern const uint8_t gm_s7fpdr39r789h[15];
extern const uint8_t gm_s7h9qsm54pb7m[6];
extern const uint8_t gm_s7ifc1fku673p[5];
extern const uint8_t gm_s7jj9572hd242[6];
extern const uint8_t gm_s7jvhfqq2rri8[30];
extern const uint8_t gm_s7k7e85fbm8fr[56];
extern const uint8_t gm_s7qbqthgde8lk[29];
extern const uint8_t gm_s7svim2n95chf[25];
extern const uint8_t gm_s7ttvgqmjpk0c[43];
extern const uint8_t gm_s7uuha79fcmn5[18];
extern const uint8_t gm_s7vsso7k8tg8d[25];
extern const uint8_t gm_s81l00c48rg4v[26];
extern const uint8_t gm_s81ppjm26jd5s[148];
extern const uint8_t gm_s82k80d9jrgm6[4];
extern const uint8_t gm_s84hftqv0533g[5];
extern const uint8_t gm_s85jtgs7au5b5[9];
extern const uint8_t gm_s866ofni9sb8u[7];
extern const uint8_t gm_s88u2nt2tl9hi[11];
extern const uint8_t gm_s8becutukvgrh[17];
extern const uint8_t gm_s8druhlk4o596[6];
extern const uint8_t gm_s8hhhdlan8pqr[8];
extern const uint8_t gm_s8kdr7os4gj7h[7];
extern const uint8_t gm_s8lkvs6vt88ur[20];
extern const uint8_t gm_s8lmgjh8bsvgp[26];
extern const uint8_t gm_s8n08u0jdt15m[14];
extern const uint8_t gm_s8n2bs6jikgsm[4];
extern const uint8_t gm_s8n858pjjep3e[10];
extern const uint8_t gm_s8nqtbn86t1qf[16];
extern const uint8_t gm_s8pjrp7ublsfs[171];
extern const uint8_t gm_s8r46csif2nbi[4];
extern const uint8_t gm_s8rm42n03sfss[4];
extern const uint8_t gm_s8sgunk80orlb[26];
extern const uint8_t gm_s8toi1vce6sq1[5];
extern const uint8_t gm_s8vjpeo1vp60m[16];
extern const uint8_t gm_s903nhsp8hiug[14];
extern const uint8_t gm_s90aivk1p6or5[16];
extern const uint8_t gm_s91vt5u8rghg3[3];
extern const uint8_t gm_s92bsau1tocac[12];
extern const uint8_t gm_s92nfbpklold8[41];
extern const uint8_t gm_s93ft79mfnlvp[10];
extern const uint8_t gm_s948vtbtkq957[32];
extern const uint8_t gm_s95cbsclgo7gk[36];
extern const uint8_t gm_s95gukpblkpua[33];
extern const uint8_t gm_s95mebpka6h6s[31];
extern const uint8_t gm_s97nfli622uqg[5];
extern const uint8_t gm_s98novtk49ooh[28];
extern const uint8_t gm_s9aub50aknp8k[11];
extern const uint8_t gm_s9cb6j5ok7bdk[3];
extern const uint8_t gm_s9dh9d8gs6a16[9];
extern const uint8_t gm_s9e3360r5ee0o[7];
extern const uint8_t gm_s9fseescjm8u4[25];
extern const uint8_t gm_s9h5rbrpdfo3a[14];
extern const uint8_t gm_s9hf7095lm0g2[46];
extern const uint8_t gm_s9indmpqvpug4[58];
extern const uint8_t gm_s9jqgpofojve4[35];
extern const uint8_t gm_s9kh4fss59pii[11];
extern const uint8_t gm_s9kudvjpckcsm[10];
extern const uint8_t gm_s9lnrb1hhb4ab[37];
extern const uint8_t gm_s9maignb4f4tn[16];
extern const uint8_t gm_s9npjns7bnqaj[19];
extern const uint8_t gm_s9o2c36nosv54[41];
extern const uint8_t gm_s9ol82jrvi3ma[4];
extern const uint8_t gm_s9oo6ammv0sch[17];
extern const uint8_t gm_s9rm2mbmo3nku[7];
extern const uint8_t gm_s9vg8k4mbj38f[22];
extern const uint8_t gm_sa29cuhpvu442[54];
extern const uint8_t gm_sa3c069mg7627[239];
extern const uint8_t gm_sa7c621p9d7mr[13];
extern const uint8_t gm_sa7chm2nt7fsk[27];
extern const uint8_t gm_sa8gjfvck9d40[30];
extern const uint8_t gm_sa8mtcad5rfmf[26];
extern const uint8_t gm_sa8neoommnpov[24];
extern const uint8_t gm_sa9pve8r9407o[35];
extern const uint8_t gm_sacb3se3fesb8[29];
extern const uint8_t gm_saeed1dnph0jk[52];
extern const uint8_t gm_sajhc6og5bv8v[59];
extern const uint8_t gm_sajso5sujsruj[47];
extern const uint8_t gm_san68r6np95il[6];
extern const uint8_t gm_sanjdmvf4jkel[75];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_sapo478crafsp[47];
extern const uint8_t gm_sasea0sobfkrs[8];
extern const uint8_t gm_sat505mlqphna[26];
extern const uint8_t gm_saveva62qedei[8];
extern const uint8_t gm_sb11lrfd85gub[14];
extern const uint8_t gm_sb22ajpcscr7v[41];
extern const uint8_t gm_sb3o36rmuvj28[56];
extern const uint8_t gm_sb51su7k16jou[13];
extern const uint8_t gm_sb6smklmjl60o[7];
extern const uint8_t gm_sb745qqv6kdrg[11];
extern const uint8_t gm_sb7e7uf3pvdko[26];
extern const uint8_t gm_sb895t6tk3m9h[6];
extern const uint8_t gm_sb9bgabg66tgj[42];
extern const uint8_t gm_sb9ccvcdlp6nm[25];
extern const uint8_t gm_sba0bp6ej30io[30];
extern const uint8_t gm_sba5bd40hlon5[12];
extern const uint8_t gm_sba60r64q4l0i[31];
extern const uint8_t gm_sbanjlvk3n14i[4];
extern const uint8_t gm_sbb1ri5er9djq[4];
extern const uint8_t gm_sbc7a60c47o3n[19];
extern const uint8_t gm_sbdno1ojbbrbs[45];
extern const uint8_t gm_sbfrljd432t1u[18];
extern const uint8_t gm_sbgbo6kv938k3[19];
extern const uint8_t gm_sbk9dggcntbu6[100];
extern const uint8_t gm_sbkdsdb6p9kk7[4];
extern const uint8_t gm_sbvutvpa8pe3d[3];
extern const uint8_t gm_sc0mj6111f7cc[10];
extern const uint8_t gm_sc4hsc9atc69r[33];
extern const uint8_t gm_sc6q0k23tchab[27];
extern const uint8_t gm_sc758i4r41ge5[128];
extern const uint8_t gm_sc7ertn8kmtl3[4];
extern const uint8_t gm_scbch1b3qo8hr[9];
extern const uint8_t gm_scc54gv4a7k04[6];
extern const uint8_t gm_scduvjunh0oei[9];
extern const uint8_t gm_scgahod5hue9b[56];
extern const uint8_t gm_scggk20ev553e[28];
extern const uint8_t gm_schmrvl8mk83l[9];
extern const uint8_t gm_schvua5hkahp9[16];
extern const uint8_t gm_scj618tc62815[15];
extern const uint8_t gm_scl23lh8vt0j3[15];
extern const uint8_t gm_scl6o9c83k1ou[23];
extern const uint8_t gm_scmgj2ccom9v4[40];
extern const uint8_t gm_sco2cuc9ab3nm[20];
extern const uint8_t gm_scq06n33arhgv[5];
extern const uint8_t gm_scr08b2q68vji[8];
extern const uint8_t gm_scr60nbumsj2h[25];
extern const uint8_t gm_scs28q27cdacb[10];
extern const uint8_t gm_scsl23nf1o7fu[13];
extern const uint8_t gm_scstf5n5q8s7v[13];
extern const uint8_t gm_scu9777ipe83b[28];
extern const uint8_t gm_sd3a1d85elk1a[19];
extern const uint8_t gm_sd4acv3sskto5[26];
extern const uint8_t gm_sd4ofobg476gr[13];
extern const uint8_t gm_sd7cce7oc21kr[36];
extern const uint8_t gm_sdaknqn35hokt[9];
extern const uint8_t gm_sdam23bqvafqn[18];
extern const uint8_t gm_sdbvtaeiovn59[102];
extern const uint8_t gm_sdc36oketvdk3[4];
extern const uint8_t gm_sdd3tgfm6qqms[22];
extern const uint8_t gm_sddnsndqgnosl[31];
extern const uint8_t gm_sdf1o8jga4hc6[38];
extern const uint8_t gm_sdg7s5c89ve6u[64];
extern const uint8_t gm_sdgdb59na1854[23];
extern const uint8_t gm_sdhddtlu453l5[13];
extern const uint8_t gm_sdhedd0fbtpu0[48];
extern const uint8_t gm_sdhelph0q09tv[5];
extern const uint8_t gm_sdi3k3oc2kq9i[15];
extern const uint8_t gm_sdnh9bi444ml9[14];
extern const uint8_t gm_sdpo2hjlq8e9b[31];
extern const uint8_t gm_sdqgviehbfoad[6];
extern const uint8_t gm_sdrh772m6ss0c[6];
extern const uint8_t gm_sdsrgeer0a855[41];
extern const uint8_t gm_sdu3h28udk8s9[13];
extern const uint8_t gm_sdvp5f4riom9f[3];
extern const uint8_t gm_se006k0nbfdeg[8];
extern const uint8_t gm_se04n7tgfgnvh[6];
extern const uint8_t gm_se08n5d1gngu7[5];
extern const uint8_t gm_se0plntg0il3g[14];
extern const uint8_t gm_se1vpqq70qbgs[10];
extern const uint8_t gm_se3md9tm534o5[33];
extern const uint8_t gm_se78cvrt2o6gk[149];
extern const uint8_t gm_se7kda46rm021[107];
extern const uint8_t gm_se7oqjo2sonp9[9];
extern const uint8_t gm_se8v3b7tfvt0e[23];
extern const uint8_t gm_sech7am46drki[16];
extern const uint8_t gm_seednm51oq6em[102];
extern const uint8_t gm_seefsbidjvdu0[37];
extern const uint8_t gm_seina22am0ekq[9];
extern const uint8_t gm_sej6t944fna3a[61];
extern const uint8_t gm_sejinh96g1530[26];
extern const uint8_t gm_selatfetsf85i[10];
extern const uint8_t gm_sem2htac3j4np[66];
extern const uint8_t gm_semhbv8seph85[21];
extern const uint8_t gm_seo41mk3n3ro5[13];
extern const uint8_t gm_seor1k5gntiuc[52];
extern const uint8_t gm_sep8ve6ec8tv7[24];
extern const uint8_t gm_sepmad5fu1s0n[8];
extern const uint8_t gm_ser747td9jt8d[41];
extern const uint8_t gm_seu5ju7gt1ma5[18];
extern const uint8_t gm_seuvbccnpe8q7[9];
extern const uint8_t gm_sevf8q26aov70[6];
extern const uint8_t gm_sevq170q9077q[42];
extern const uint8_t gm_sf0p9o7g7fr6l[7];
extern const uint8_t gm_sf1f5se9222sg[35];
extern const uint8_t gm_sf3kc6ftec6at[166];
extern const uint8_t gm_sf42bd5sk6816[26];
extern const uint8_t gm_sf6pbim706kre[4];
extern const uint8_t gm_sf8bp31mrq32l[19];
extern const uint8_t gm_sfa3rhi9o7p3f[21];
extern const uint8_t gm_sfali8nl85hc9[25];
extern const uint8_t gm_sfbr39r30psvt[4];
extern const uint8_t gm_sfc0aek8lt25a[5];
extern const uint8_t gm_sfd0mn3sol25u[4];
extern const uint8_t gm_sfdj0c5vltira[31];
extern const uint8_t gm_sfelk2428ha3h[19];
extern const uint8_t gm_sfeo7g7huf2q1[17];
extern const uint8_t gm_sfftb05vrc1qn[81];
extern const uint8_t gm_sfh7t0gvf9bnt[5];
extern const uint8_t gm_sfhct1r6m1qqo[11];
extern const uint8_t gm_sfi2ha42r1nr2[2];
extern const uint8_t gm_sfjc41f66fqb2[10];
extern const uint8_t gm_sfjsmf1lebgp7[14];
extern const uint8_t gm_sfk3r5va3vobm[5];
extern const uint8_t gm_sfl0j5tlur0e6[55];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfmm1kh41nanh[15];
extern const uint8_t gm_sfna4d5mnmoa8[30];
extern const uint8_t gm_sfpeqbitcbq42[6];
extern const uint8_t gm_sfpg6jsb3cfp6[23];
extern const uint8_t gm_sfqvfcch1r23o[175];
extern const uint8_t gm_sfr85ju00e9hk[138];
extern const uint8_t gm_sfusuld9q5ekv[44];
extern const uint8_t gm_sfvn4unsbtbrh[56];
extern const uint8_t gm_sg1s2lngtt92k[13];
extern const uint8_t gm_sg2r3pcbg3kr2[32];
extern const uint8_t gm_sg398rgmck67b[4];
extern const uint8_t gm_sg3dnv3iaqhkk[8];
extern const uint8_t gm_sg550i4fp569j[55];
extern const uint8_t gm_sg5e6vqb8nie3[18];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg5n0glcljcci[33];
extern const uint8_t gm_sg682q89tn2cf[19];
extern const uint8_t gm_sg7of7eks8a5u[7];
extern const uint8_t gm_sg7ronlh5k7js[84];
extern const uint8_t gm_sg9102k54psou[16];
extern const uint8_t gm_sgc7crh43q9tj[6];
extern const uint8_t gm_sgcku4bq4407l[19];
extern const uint8_t gm_sgcporqt2gqqg[16];
extern const uint8_t gm_sges6pnr4b3t3[19];
extern const uint8_t gm_sgfrcimthamdn[10];
extern const uint8_t gm_sgfufhs3psibd[4];
extern const uint8_t gm_sggk1pnih9f2m[23];
extern const uint8_t gm_sgh1o65rai9bu[8];
extern const uint8_t gm_sghh3jr7dlapd[66];
extern const uint8_t gm_sgi6la00bpjt2[15];
extern const uint8_t gm_sgj27kshutcn8[29];
extern const uint8_t gm_sgmn23so20vv9[33];
extern const uint8_t gm_sgnue6os4vmvd[29];
extern const uint8_t gm_sgpbh21omcikf[41];
extern const uint8_t gm_sgq8hfs47hogb[9];
extern const uint8_t gm_sgqm14lko9hkq[75];
extern const uint8_t gm_sgrdu6jn9jtpr[35];
extern const uint8_t gm_sgu6lo0f3s7dm[115];
extern const uint8_t gm_sgukm1evmrjal[4];
extern const uint8_t gm_sgurqv8kb2rs7[32];
extern const uint8_t gm_sh00ruc3m501e[42];
extern const uint8_t gm_sh08f8dq9lenu[41];
extern const uint8_t gm_sh16qm7deqse5[7];
extern const uint8_t gm_sh1bhfq1aiqkg[6];
extern const uint8_t gm_sh2l5nl06vsci[23];
extern const uint8_t gm_sh43ha2gokssk[18];
extern const uint8_t gm_sh4r0fq5alj61[14];
extern const uint8_t gm_sh57gpir0vvh2[24];
extern const uint8_t gm_sh7nnj9mbol9t[6];
extern const uint8_t gm_shb3q445ql7i6[25];
extern const uint8_t gm_shbaullahutpe[37];
extern const uint8_t gm_shda201svb9eg[119];
extern const uint8_t gm_shfckrpors679[49];
extern const uint8_t gm_shhtc33mlfd4u[31];
extern const uint8_t gm_shhugap3t1rkg[41];
extern const uint8_t gm_shi7nidbc64qf[4];
extern const uint8_t gm_shl6ef6if4a86[80];
extern const uint8_t gm_shmljg64c376t[7];
extern const uint8_t gm_shmpls8n0g8h9[4];
extern const uint8_t gm_shnp9b6k2mab8[5];
extern const uint8_t gm_shntnl6m6g3am[27];
extern const uint8_t gm_shrc3j552p60m[9];
extern const uint8_t gm_shrjcq19uf7hi[78];
extern const uint8_t gm_shrlc4g1vtjsu[47];
extern const uint8_t gm_shrq42dntcbrd[19];
extern const uint8_t gm_shsdg9ubh16t2[9];
extern const uint8_t gm_shv04g3m44q7n[17];
extern const uint8_t gm_shv2qb39iqelf[31];
extern const uint8_t gm_si413smv36ejf[7];
extern const uint8_t gm_si79ifa4rrmhl[17];
extern const uint8_t gm_siamquc19uikr[2];
extern const uint8_t gm_sibmp9mck7osv[13];
extern const uint8_t gm_sic6qqim15h1p[15];
extern const uint8_t gm_sicq0s9qknrke[25];
extern const uint8_t gm_sidpdvffdra02[14];
extern const uint8_t gm_sif59l16kubo3[17];
extern const uint8_t gm_sifiecpi6vdsm[11];
extern const uint8_t gm_sig2adm7e9t55[79];
extern const uint8_t gm_sig2nnitvlrl8[140];
extern const uint8_t gm_sighahslvsc1i[11];
extern const uint8_t gm_sigoiei37ooh3[24];
extern const uint8_t gm_sigup1gvr7a13[5];
extern const uint8_t gm_sihdt3ld7f53j[16];
extern const uint8_t gm_sihs6d097ocev[5];
extern const uint8_t gm_sij5o3c83dah7[11];
extern const uint8_t gm_sikpqtja8pqpv[3];
extern const uint8_t gm_sinascreuruqm[31];
extern const uint8_t gm_siooblm685vmo[16];
extern const uint8_t gm_siotufd8s66oj[21];
extern const uint8_t gm_siqfg68f4ud6j[16];
extern const uint8_t gm_sispshg9ka3u6[9];
extern const uint8_t gm_sj0uei3j5t44n[24];
extern const uint8_t gm_sj1gcl0qo4i9p[7];
extern const uint8_t gm_sj39blr73eth2[21];
extern const uint8_t gm_sj3latd2s2af2[5];
extern const uint8_t gm_sj3lr8nodpfh9[61];
extern const uint8_t gm_sj3ug62t7s271[14];
extern const uint8_t gm_sj4cbut2umg1f[35];
extern const uint8_t gm_sj5ha5gvjvdal[27];
extern const uint8_t gm_sj5ke3qalt8me[9];
extern const uint8_t gm_sj7cc74b29dv3[14];
extern const uint8_t gm_sj7kfef17i9q2[9];
extern const uint8_t gm_sj9krj49k3580[10];
extern const uint8_t gm_sj9t4d2ku5m56[47];
extern const uint8_t gm_sjac221bnk353[8];
extern const uint8_t gm_sjb8gf8n3vsft[42];
extern const uint8_t gm_sjbhqu0o8ebub[6];
extern const uint8_t gm_sjdk7e5fs4top[6];
extern const uint8_t gm_sjdmecn43mg7g[5];
extern const uint8_t gm_sje4rbc88csdu[7];
extern const uint8_t gm_sjgrq0dv175qo[30];
extern const uint8_t gm_sjil3d717dq6h[63];
extern const uint8_t gm_sjjgdcl2trlee[13];
extern const uint8_t gm_sjlktf1otofg9[10];
extern const uint8_t gm_sjlmp2c5i8dip[10];
extern const uint8_t gm_sjmhgc2b6rnks[10];
extern const uint8_t gm_sjmk41k41gtlj[11];
extern const uint8_t gm_sjmk6gldfn3dv[155];
extern const uint8_t gm_sjn7r8164ej3q[132];
extern const uint8_t gm_sjog510n2ftg8[6];
extern const uint8_t gm_sjpr4fvui63qj[13];
extern const uint8_t gm_sjqp7nokhg4lk[5];
extern const uint8_t gm_sjrcmga748cdu[24];
extern const uint8_t gm_sjtfkltao8c2o[49];
extern const uint8_t gm_sjtmb379rteji[25];
extern const uint8_t gm_sjvb17co9jlff[15];
extern const uint8_t gm_sk01103sqa2lh[36];
extern const uint8_t gm_sk0qegfrnee00[4];
extern const uint8_t gm_sk2nrl11c01gj[20];
extern const uint8_t gm_skbgm82aqj3q0[6];
extern const uint8_t gm_skdgk7g9hikg0[25];
extern const uint8_t gm_skdp6utdhjvjq[27];
extern const uint8_t gm_skf7p5rvjvl7f[27];
extern const uint8_t gm_skgi9mukd7uaa[4];
extern const uint8_t gm_ski66jdm8e243[9];
extern const uint8_t gm_skii82egqlkje[123];
extern const uint8_t gm_skiqr6ckq7kq3[12];
extern const uint8_t gm_sko4cgkdijve3[57];
extern const uint8_t gm_skoknukg0cv3p[41];
extern const uint8_t gm_skq2uj9oi1243[41];
extern const uint8_t gm_skrdl5pdcve8g[43];
extern const uint8_t gm_sksh6i7obnq40[8];
extern const uint8_t gm_skv53e6m2c88s[10];
extern const uint8_t gm_skvak5nkmd757[5];
extern const uint8_t gm_sl1i90dj8g464[103];
extern const uint8_t gm_sl2duuimsvf7p[4];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl538146r80j4[27];
extern const uint8_t gm_sl5jkfh6104lp[5];
extern const uint8_t gm_sl7doakbaoimv[7];
extern const uint8_t gm_sld9l7nonn4o9[17];
extern const uint8_t gm_slgu49nv3o8e7[12];
extern const uint8_t gm_slhsp4invn4vh[7];
extern const uint8_t gm_slilkr4rsqrjg[32];
extern const uint8_t gm_slle0r1j7r7r5[22];
extern const uint8_t gm_slmlefe4cpf5e[15];
extern const uint8_t gm_sloeu62tmfgqn[9];
extern const uint8_t gm_slopv2r8r4od2[5];
extern const uint8_t gm_slpd42s8rcbm0[8];
extern const uint8_t gm_slqq08j0fro21[31];
extern const uint8_t gm_sltejl1fekbag[6];
extern const uint8_t gm_sltjg0sbhbo73[13];
extern const uint8_t gm_slu6nnvsgea2t[41];
extern const uint8_t gm_slu92ianijdhp[7];
extern const uint8_t gm_sm2svh9erg1jf[8];
extern const uint8_t gm_sm45hr1ii6g4s[28];
extern const uint8_t gm_sm56lhobvb6g5[6];
extern const uint8_t gm_sm5be4659ulci[2];
extern const uint8_t gm_sm6ac029silrn[10];
extern const uint8_t gm_sm7179tmr0nhi[27];
extern const uint8_t gm_sm7hp6cgh4jle[6];
extern const uint8_t gm_sm8ts7ft09f8h[27];
extern const uint8_t gm_sm8uf6b4m0n7p[8];
extern const uint8_t gm_sma6ellkcmke6[26];
extern const uint8_t gm_smaqn3dnro8sl[14];
extern const uint8_t gm_smb26scn4pkm1[49];
extern const uint8_t gm_smb8nsuj9ie93[15];
extern const uint8_t gm_smbgfcmcr0r8n[11];
extern const uint8_t gm_smbls870q1nm0[16];
extern const uint8_t gm_smc854k364mj6[21];
extern const uint8_t gm_smddipuf83u9j[3];
extern const uint8_t gm_smfsg9nudphci[118];
extern const uint8_t gm_smhjrt0kub63u[15];
extern const uint8_t gm_smjno80261835[14];
extern const uint8_t gm_smjvp084v6i1p[3];
extern const uint8_t gm_smk6fmrgs1hnc[6];
extern const uint8_t gm_smo8ffg4jq2d6[45];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smovt8m5cpa13[7];
extern const uint8_t gm_smpde4t8bsefo[14];
extern const uint8_t gm_smpmbscbko3gk[4];
extern const uint8_t gm_smqhtg33814q9[23];
extern const uint8_t gm_smror2m9tsk7v[8];
extern const uint8_t gm_smveofvji3v9j[27];
extern const uint8_t gm_sn275ucdkgsk6[82];
extern const uint8_t gm_sn2t7jm5mf8pm[5];
extern const uint8_t gm_sn35ih51dmdii[45];
extern const uint8_t gm_sn3osb5mv0jn7[28];
extern const uint8_t gm_sn3tcnrle7f4r[4];
extern const uint8_t gm_sn4utba4jl66l[9];
extern const uint8_t gm_sn5k2cp73cmi0[59];
extern const uint8_t gm_snbb2gfh3k17u[26];
extern const uint8_t gm_snbrjpgiqf592[6];
extern const uint8_t gm_sneh1858d1bko[20];
extern const uint8_t gm_sng74f4gmsb1a[41];
extern const uint8_t gm_snh0sl2cdagdn[13];
extern const uint8_t gm_snh2jpqenu534[17];
extern const uint8_t gm_snjq35j2j9d3c[113];
extern const uint8_t gm_snkicgjk51hem[13];
extern const uint8_t gm_sno069vrt5g9q[4];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_snukl6jqep6jf[4];
extern const uint8_t gm_snv0i92n56sv0[11];
extern const uint8_t gm_so05t2goj6895[24];
extern const uint8_t gm_so2kq3p0d6524[32];
extern const uint8_t gm_so43rnba8j5pb[35];
extern const uint8_t gm_so44j4cr69vhs[16];
extern const uint8_t gm_so4acijgbtr2b[34];
extern const uint8_t gm_so4pbfab3r5oj[39];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so5p8rnf116kd[34];
extern const uint8_t gm_so6vnjso26a5e[9];
extern const uint8_t gm_so70siafe1e7a[13];
extern const uint8_t gm_so77flgm8klar[52];
extern const uint8_t gm_so7qmna0fo4so[6];
extern const uint8_t gm_so7svtiv1a8q1[5];
extern const uint8_t gm_so9fi6r28770a[3];
extern const uint8_t gm_so9iri5sgtvgk[8];
extern const uint8_t gm_soa5tg48qb85s[22];
extern const uint8_t gm_soah6d9unb7uo[32];
extern const uint8_t gm_soc54rohqhn3p[24];
extern const uint8_t gm_socknrofaf9dl[22];
extern const uint8_t gm_soddt1qk53ki9[8];
extern const uint8_t gm_sodg3e7aummvt[8];
extern const uint8_t gm_sodq6lf7v3uc2[11];
extern const uint8_t gm_soechff4t3q96[9];
extern const uint8_t gm_sog2vuuvk361m[22];
extern const uint8_t gm_sog6ie61bmisu[7];
extern const uint8_t gm_soh8b8t1v3pmj[56];
extern const uint8_t gm_sohov54q15uqf[24];
extern const uint8_t gm_soimgd0jo62fr[28];
extern const uint8_t gm_sokol7c4qt12p[6];
extern const uint8_t gm_solksblcvl3qp[11];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_somhu4vltiil1[4];
extern const uint8_t gm_soogmlptfncs1[12];
extern const uint8_t gm_soreld657hea2[25];
extern const uint8_t gm_sos7rilr21per[7];
extern const uint8_t gm_sosa5l0k6d34c[15];
extern const uint8_t gm_sottk452c14qm[56];
extern const uint8_t gm_sovtt6julbcd8[12];
extern const uint8_t gm_sp02qqgucmpt7[3];
extern const uint8_t gm_sp0l171g2m7ho[25];
extern const uint8_t gm_sp13ju5l53585[24];
extern const uint8_t gm_sp21r812mg46a[4];
extern const uint8_t gm_sp33bek143l58[23];
extern const uint8_t gm_sp4l42tpo6btg[11];
extern const uint8_t gm_sp625mljmvm7d[11];
extern const uint8_t gm_sp6f2rgoi8toe[7];
extern const uint8_t gm_sp6kchj0tqlt4[15];
extern const uint8_t gm_sp75410cl55v2[13];
extern const uint8_t gm_sp7cdd0n91vli[8];
extern const uint8_t gm_sp7ec3ksfdilk[5];
extern const uint8_t gm_sp8jfj95g4f47[7];
extern const uint8_t gm_spajg3q27hr58[15];
extern const uint8_t gm_spdntfv7vkd2t[17];
extern const uint8_t gm_spg4d1df6jnji[7];
extern const uint8_t gm_spgfhj218uj9k[8];
extern const uint8_t gm_spj9rva8kb5ar[3];
extern const uint8_t gm_spjfgtrrvac57[14];
extern const uint8_t gm_spkmab860bh4d[9];
extern const uint8_t gm_splv67uudsbdi[23];
extern const uint8_t gm_spm4139orpkvm[10];
extern const uint8_t gm_spni6j7splqto[8];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_spp0mb1aidgi1[13];
extern const uint8_t gm_sppn2t3g9eo6g[24];
extern const uint8_t gm_sprjap6m25asa[7];
extern const uint8_t gm_spskd7qirpoe3[25];
extern const uint8_t gm_spsmb3vs9hclh[14];
extern const uint8_t gm_spv8m2lsihcg7[16];
extern const uint8_t gm_sq1rqv8ou3vsv[14];
extern const uint8_t gm_sq2nq633vln39[18];
extern const uint8_t gm_sq3jr80otu7tj[3];
extern const uint8_t gm_sq3oimi1i4re9[27];
extern const uint8_t gm_sq46ggh5ab6k1[20];
extern const uint8_t gm_sq5ab39u4btdn[41];
extern const uint8_t gm_sq5p8t05ccn5h[24];
extern const uint8_t gm_sq74a8ckacjn2[41];
extern const uint8_t gm_sq7k03hesnac1[30];
extern const uint8_t gm_sq7ohh8h77bn7[26];
extern const uint8_t gm_sq94kuvk30n36[6];
extern const uint8_t gm_sq95m8isfa7vd[2];
extern const uint8_t gm_sq99f4u8gmi6n[28];
extern const uint8_t gm_sqa6gfa8omk7o[4];
extern const uint8_t gm_sqbuqmutur6lc[16];
extern const uint8_t gm_sqc2or5f1575b[31];
extern const uint8_t gm_sqcj2s8m7mpqj[38];
extern const uint8_t gm_sqdfr4k3vea5p[4];
extern const uint8_t gm_sqdjjj1odavib[34];
extern const uint8_t gm_sqdlvct4e14ug[65];
extern const uint8_t gm_sqdvt3ooptrnc[5];
extern const uint8_t gm_sqen1asili489[52];
extern const uint8_t gm_sqfc0qpl56rfm[7];
extern const uint8_t gm_sqh06nbksvl8i[17];
extern const uint8_t gm_sqi8p231a61h6[12];
extern const uint8_t gm_sqjlosotosjfp[18];
extern const uint8_t gm_sqlorrkumh3an[23];
extern const uint8_t gm_sqmdp2p6trv1l[18];
extern const uint8_t gm_sqme2g4a016kr[86];
extern const uint8_t gm_sqnathr6pbque[38];
extern const uint8_t gm_sqnf6qh8bibsu[18];
extern const uint8_t gm_sqqtsglgb4lu3[28];
extern const uint8_t gm_sqs53tta31njn[41];
extern const uint8_t gm_sqtdrs7a8a9fj[5];
extern const uint8_t gm_squ1rl0dbtrtr[59];
extern const uint8_t gm_squ28hiip8ira[13];
extern const uint8_t gm_sqvepl1893o5g[3];
extern const uint8_t gm_sr249jcbafdbm[8];
extern const uint8_t gm_sr3et5tffndla[28];
extern const uint8_t gm_sr499ju9p7ks2[23];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr899mamktpvo[7];
extern const uint8_t gm_sra71lq51089p[33];
extern const char gm_src4o48ksu43djd[];
extern const char gm_src5cfou479ljhn[];
extern const char gm_src86hrpo8kpcjh[];
extern const char gm_src92rfidruvalq[];
extern const char gm_srcasnif7dmoivn[];
extern const char gm_srcb2bqqsnukmrd[];
extern const char gm_srcb3t5fii3khrp[];
extern const char gm_srcbq9k9kvdokbf[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcdds6vrrht3m4[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcfpg6jsb3cfp6[];
extern const char gm_srcfsgd7am8l08o[];
extern const char gm_srcgksioc7kn741[];
extern const char gm_srch60fnu12bsq9[];
extern const char gm_srchr4oir69c7p9[];
extern const char gm_srcjrcmga748cdu[];
extern const char gm_srck89elqhmqqdc[];
extern const char gm_srcp8o48ld4n4jq[];
extern const char gm_srcpit8mdn0781q[];
extern const char gm_srcq1k9f0klj1q6[];
extern const char gm_srcq7ohh8h77bn7[];
extern const char gm_srcqod65l394oc8[];
extern const char gm_srcqtrdhljiapb8[];
extern const char gm_srcruugaa9g5kd5[];
extern const char gm_srcstmd1b5da98l[];
extern const char gm_srct8vis9r8b4d9[];
extern const char gm_srcv5ocddemulil[];
extern const uint8_t gm_sref3vm42341v[63];
extern const uint8_t gm_sreprot2s508e[3];
extern const uint8_t gm_srfcp96u5v1ui[37];
extern const uint8_t gm_srhrn3fa70ni4[38];
extern const uint8_t gm_sri1evmj58dr5[5];
extern const uint8_t gm_sri6fceeqvrql[19];
extern const uint8_t gm_srj9vrlard0qi[14];
extern const uint8_t gm_srkvn420e4huu[26];
extern const uint8_t gm_srlpdrobo1i0e[38];
extern const uint8_t gm_srnn7fn5ngpbk[17];
extern const uint8_t gm_srorgjlg51brd[26];
extern const uint8_t gm_srp5cji88najc[10];
extern const uint8_t gm_srp6tpaiaeunu[8];
extern const uint8_t gm_srplcc0p49iui[9];
extern const uint8_t gm_srq5utruoa2v3[28];
extern const uint8_t gm_srr265jubn979[13];
extern const uint8_t gm_srru08fvlq5r0[19];
extern const uint8_t gm_srru5vqet7hl3[11];
extern const uint8_t gm_srtm6s969i45s[22];
extern const uint8_t gm_sru7itami12tv[8];
extern const uint8_t gm_srucsf9466hv7[5];
extern const uint8_t gm_srv4dcfccuset[3];
extern const uint8_t gm_srvgp776ipjtg[30];
extern const uint8_t gm_ss0lfp5dp4qgs[25];
extern const uint8_t gm_ss2v2ursd8pms[4];
extern const uint8_t gm_ss42hvrprenkk[26];
extern const uint8_t gm_ss4tls6jr9q3m[10];
extern const uint8_t gm_ss558hlhv1kah[31];
extern const uint8_t gm_ss7o0fh7vmtvb[20];
extern const uint8_t gm_ss8em0v7lfkr2[43];
extern const uint8_t gm_ss9d6rvgfqq53[13];
extern const uint8_t gm_ssac51i2hapg3[12];
extern const uint8_t gm_sscekt5vbls0f[18];
extern const uint8_t gm_sse16dr2qj0im[3];
extern const uint8_t gm_ssfg877iegnma[4];
extern const uint8_t gm_ssga7g3v3nnl7[10];
extern const uint8_t gm_ssgi5pf7b3d3h[33];
extern const uint8_t gm_ssj8r83l87dr2[16];
extern const uint8_t gm_ssk8mqd1u6nn7[52];
extern const uint8_t gm_sskv7tavvjk2l[23];
extern const uint8_t gm_sslm2oq18gln3[6];
extern const uint8_t gm_ssnsddtjt3gpa[35];
extern const uint8_t gm_sso4tmqr8gin2[20];
extern const uint8_t gm_sso6pgmtg5r11[3];
extern const uint8_t gm_ssoop4uttr1t0[43];
extern const uint8_t gm_sspjpttikh668[27];
extern const uint8_t gm_ssqglqhjvmqos[4];
extern const uint8_t gm_ssqt22rph287b[4];
extern const uint8_t gm_ssr6vk8erbj18[13];
extern const uint8_t gm_ssv5povjldd7c[3];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const uint8_t gm_st7se8tk1b317[23];
extern const uint8_t gm_st803nqm7iok0[17];
extern const uint8_t gm_st8vis9r8b4d9[31];
extern const uint8_t gm_st9f93lco88fg[3];
extern const uint8_t gm_st9mtka6mhfd9[29];
extern const uint8_t gm_sta73b3lmod6c[30];
extern const uint8_t gm_stafskn6bv24f[2];
extern const uint8_t gm_stbtfovn5dhm4[5];
extern const uint8_t gm_stco696vp9tto[14];
extern const uint8_t gm_stdn30j733cgu[9];
extern const uint8_t gm_stevggi5tvq7c[18];
extern const uint8_t gm_sti3dlq1ol3rp[77];
extern const uint8_t gm_sti3uf1in4h6r[22];
extern const uint8_t gm_sti61120eur38[59];
extern const uint8_t gm_stkm2m8f3okk8[18];
extern const uint8_t gm_stmg18u2tvso0[18];
extern const uint8_t gm_stmsadvf54k73[3];
extern const uint8_t gm_sto310q1gi1de[12];
extern const uint8_t gm_sto6ssj6r66e3[30];
extern const uint8_t gm_sto8li44rv2ou[8];
extern const uint8_t gm_stqiimqtsnd8d[9];
extern const uint8_t gm_stqplj9i5b38b[28];
extern const uint8_t gm_stqvtvp1hc371[12];
extern const uint8_t gm_stsft9ek0152p[31];
extern const uint8_t gm_stshdb5m6rl63[5];
extern const uint8_t gm_stsr1tpfadro2[15];
extern const uint8_t gm_stu0uvs5p21oc[17];
extern const uint8_t gm_stucn95m8hs6h[9];
extern const uint8_t gm_stugmrojdno85[6];
extern const uint8_t gm_stvci3fthpt8h[47];
extern const uint8_t gm_su8nnhdqkf7vp[15];
extern const uint8_t gm_sua0n2tdbtos7[40];
extern const uint8_t gm_sub7l8h1sjc33[12];
extern const uint8_t gm_suc4qnmfafm5d[4];
extern const uint8_t gm_sucoj11hr978o[14];
extern const uint8_t gm_sue4ionbe9lgh[21];
extern const uint8_t gm_suftl0kath3th[21];
extern const uint8_t gm_suifusi0pb6s0[12];
extern const uint8_t gm_sujqb5peare4g[6];
extern const uint8_t gm_suklu1i9clb5l[48];
extern const uint8_t gm_sumgmkmso5sgi[8];
extern const uint8_t gm_summega2vonc9[6];
extern const uint8_t gm_suqsoolo29or4[24];
extern const uint8_t gm_suuq26jjqhul4[7];
extern const uint8_t gm_suvdbfrf7ic6c[10];
extern const uint8_t gm_suvqp6gfgf12d[127];
extern const uint8_t gm_sv0fp97skuiju[3];
extern const uint8_t gm_sv2qh30031o3v[5];
extern const uint8_t gm_sv397f5vej3g7[30];
extern const uint8_t gm_sv44r8pinka4e[13];
extern const uint8_t gm_sv732pptj1lih[10];
extern const uint8_t gm_sv8lr20bqpljh[12];
extern const uint8_t gm_sv8s0ogr3iflj[8];
extern const uint8_t gm_sv9r24hv88dfr[33];
extern const uint8_t gm_svb0o9boa5j7e[29];
extern const uint8_t gm_svbftsm94r0bv[7];
extern const uint8_t gm_svdodmni8et3b[15];
extern const uint8_t gm_sve2u8a7eapjo[18];
extern const uint8_t gm_sveg1mb15s1b2[18];
extern const uint8_t gm_sveguffvp7vd6[15];
extern const uint8_t gm_svfn64lgobnrm[48];
extern const uint8_t gm_svgk3n4sk1uat[9];
extern const uint8_t gm_svhavo13qha5k[4];
extern const uint8_t gm_svi6c6nnkemmt[13];
extern const uint8_t gm_svibd635thud3[12];
extern const uint8_t gm_svkdb6kaja59r[7];
extern const uint8_t gm_svkk03nujpn4k[8];
extern const uint8_t gm_svksed7nkdegg[25];
extern const uint8_t gm_svl0gta90bsdr[49];
extern const uint8_t gm_svl13be5ca8rt[5];
extern const uint8_t gm_svpf3kbht0fr3[14];
extern const uint8_t gm_svs91tvrok38m[7];
extern const uint8_t gm_svsiu4jgdp97c[12];
extern const uint8_t gm_svthrqc59hf0v[21];
extern const uint8_t gm_svu77b52s0646[10];
extern const uint8_t gm_svutc5hf6cgiv[2];
extern const uint8_t gm_svvf5qhjb1oan[11];
extern const uint32_t gm_tpl005eoei82778_i[];
extern const gm_tmpl gm_tpl00cra9g0k45s;
extern const uint32_t gm_tpl00cra9g0k45s_i[];
extern const gm_tmpl_piece gm_tpl00cra9g0k45s_p[];
extern const gm_spec *const gm_tpl00cra9g0k45s_s[];
extern const gm_tmpl gm_tpl02lckpq8ae01;
extern const uint32_t gm_tpl02lckpq8ae01_i[];
extern const gm_tmpl_piece gm_tpl02lckpq8ae01_p[];
extern const gm_spec *const gm_tpl02lckpq8ae01_s[];
extern const gm_tmpl_piece gm_tpl06vq09a1bq44_p[];
extern const gm_spec *const gm_tpl086m1ajg247c_s[];
extern const gm_tmpl gm_tpl0aluqdlmv333;
extern const uint32_t gm_tpl0aluqdlmv333_i[];
extern const gm_tmpl_piece gm_tpl0aluqdlmv333_p[];
extern const gm_spec *const gm_tpl0aluqdlmv333_s[];
extern const gm_spec *const gm_tpl0c7sat2t7j6v_s[];
extern const gm_tmpl gm_tpl0emlhhlpmv0s;
extern const uint32_t gm_tpl0emlhhlpmv0s_i[];
extern const gm_tmpl_piece gm_tpl0emlhhlpmv0s_p[];
extern const gm_spec *const gm_tpl0emlhhlpmv0s_s[];
extern const gm_tmpl gm_tpl0eumfheo3vtt;
extern const uint32_t gm_tpl0eumfheo3vtt_i[];
extern const gm_tmpl_piece gm_tpl0eumfheo3vtt_p[];
extern const gm_spec *const gm_tpl0eumfheo3vtt_s[];
extern const gm_tmpl_piece gm_tpl0f11vet24cfp_p[];
extern const gm_spec *const gm_tpl0fpifsdum8e8_s[];
extern const gm_tmpl gm_tpl0i84pimg5s48;
extern const uint32_t gm_tpl0i84pimg5s48_i[];
extern const gm_tmpl_piece gm_tpl0i84pimg5s48_p[];
extern const gm_spec *const gm_tpl0i84pimg5s48_s[];
extern const uint32_t gm_tpl0ke3r8fiia4r_i[];
extern const uint32_t gm_tpl0l1eib2605up_i[];
extern const gm_spec *const gm_tpl0ouup31b2m3a_s[];
extern const gm_tmpl gm_tpl0p9msdiklpek;
extern const uint32_t gm_tpl0p9msdiklpek_i[];
extern const gm_tmpl_piece gm_tpl0p9msdiklpek_p[];
extern const gm_spec *const gm_tpl0p9msdiklpek_s[];
extern const gm_spec *const gm_tpl0pva6pvhuq6i_s[];
extern const uint32_t gm_tpl0qtvff8tbmrk_i[];
extern const gm_tmpl_piece gm_tpl0qtvff8tbmrk_p[];
extern const gm_spec *const gm_tpl0qtvff8tbmrk_s[];
extern const gm_tmpl_piece gm_tpl0rhldcdavmcg_p[];
extern const gm_tmpl_piece gm_tpl0s5pedus6lo1_p[];
extern const gm_tmpl_piece gm_tpl0tljhf3n7k2p_p[];
extern const gm_spec *const gm_tpl0tr163o4bba1_s[];
extern const gm_tmpl gm_tpl0v0dinrpdv6d;
extern const uint32_t gm_tpl0v0dinrpdv6d_i[];
extern const gm_tmpl_piece gm_tpl0v0dinrpdv6d_p[];
extern const gm_spec *const gm_tpl0v0dinrpdv6d_s[];
extern const uint32_t gm_tpl1063t2ivhtlr_i[];
extern const gm_tmpl_piece gm_tpl14b6qietv6bm_p[];
extern const uint32_t gm_tpl16petnrgdcd0_i[];
extern const uint32_t gm_tpl17v0tkf1pke1_i[];
extern const uint32_t gm_tpl1a3usdkusvtq_i[];
extern const gm_spec *const gm_tpl1ab83ujsuesa_s[];
extern const gm_tmpl gm_tpl1bh0s5ll1m9j;
extern const uint32_t gm_tpl1bh0s5ll1m9j_i[];
extern const gm_tmpl_piece gm_tpl1bh0s5ll1m9j_p[];
extern const gm_spec *const gm_tpl1bh0s5ll1m9j_s[];
extern const gm_spec *const gm_tpl1c0b1s109fa4_s[];
extern const uint32_t gm_tpl1c419vqpem2n_i[];
extern const uint32_t gm_tpl1dirc8ldrsao_i[];
extern const gm_spec *const gm_tpl1dirc8ldrsao_s[];
extern const gm_tmpl gm_tpl1irt5kietk82;
extern const uint32_t gm_tpl1irt5kietk82_i[];
extern const gm_tmpl_piece gm_tpl1irt5kietk82_p[];
extern const gm_spec *const gm_tpl1irt5kietk82_s[];
extern const gm_spec *const gm_tpl1lvejpvpq0qh_s[];
extern const uint32_t gm_tpl1m8i6hjdkujp_i[];
extern const gm_tmpl_piece gm_tpl1na3pd9egd42_p[];
extern const uint32_t gm_tpl1oodsdaf08oj_i[];
extern const gm_spec *const gm_tpl1pfe6dsac6dr_s[];
extern const gm_spec *const gm_tpl1q6o13b940dg_s[];
extern const gm_tmpl_piece gm_tpl1uf3f46uq3oj_p[];
extern const gm_spec *const gm_tpl1uf3f46uq3oj_s[];
extern const gm_spec *const gm_tpl1vbgcviqausd_s[];
extern const uint32_t gm_tpl21lvst2ss96k_i[];
extern const uint32_t gm_tpl233lm3m83499_i[];
extern const gm_tmpl gm_tpl23tf2r4e24qa;
extern const uint32_t gm_tpl23tf2r4e24qa_i[];
extern const gm_tmpl_piece gm_tpl23tf2r4e24qa_p[];
extern const gm_spec *const gm_tpl23tf2r4e24qa_s[];
extern const gm_tmpl_piece gm_tpl2a7pmi7aq67m_p[];
extern const gm_spec *const gm_tpl2a8tmpvk11vt_s[];
extern const gm_tmpl_piece gm_tpl2dia2gbnfh9l_p[];
extern const gm_tmpl_piece gm_tpl2fb8qlpeqlet_p[];
extern const gm_tmpl_piece gm_tpl2gebin91ghlu_p[];
extern const gm_tmpl gm_tpl2jsq89buriv9;
extern const uint32_t gm_tpl2jsq89buriv9_i[];
extern const gm_tmpl_piece gm_tpl2jsq89buriv9_p[];
extern const gm_spec *const gm_tpl2jsq89buriv9_s[];
extern const uint32_t gm_tpl2qal2i0dmdum_i[];
extern const gm_tmpl gm_tpl313mu5t4735i;
extern const uint32_t gm_tpl313mu5t4735i_i[];
extern const gm_tmpl_piece gm_tpl313mu5t4735i_p[];
extern const gm_spec *const gm_tpl313mu5t4735i_s[];
extern const uint32_t gm_tpl31lgghh3mal3_i[];
extern const gm_spec *const gm_tpl33cj32n4e96e_s[];
extern const uint32_t gm_tpl33em4maossan_i[];
extern const gm_spec *const gm_tpl33jf6q62dk07_s[];
extern const gm_tmpl_piece gm_tpl352s0p85j412_p[];
extern const gm_tmpl_piece gm_tpl37q9cimrglbm_p[];
extern const gm_tmpl gm_tpl37tn8qet01om;
extern const uint32_t gm_tpl37tn8qet01om_i[];
extern const gm_tmpl_piece gm_tpl37tn8qet01om_p[];
extern const gm_spec *const gm_tpl37tn8qet01om_s[];
extern const uint32_t gm_tpl386j11hdkrib_i[];
extern const gm_spec *const gm_tpl3crcnfsq9afg_s[];
extern const gm_tmpl_piece gm_tpl3gep2a57gf23_p[];
extern const gm_spec *const gm_tpl3lqpj3d2egtb_s[];
extern const uint32_t gm_tpl3m6tjsa4flq8_i[];
extern const gm_tmpl_piece gm_tpl3mqfas2fo4ue_p[];
extern const uint32_t gm_tpl3ssq6hkk3qrj_i[];
extern const gm_spec *const gm_tpl3tcah2c39gjk_s[];
extern const uint32_t gm_tpl3vfd4n54b4lf_i[];
extern const gm_tmpl gm_tpl40m4ah8dc3ae;
extern const uint32_t gm_tpl40m4ah8dc3ae_i[];
extern const gm_tmpl_piece gm_tpl40m4ah8dc3ae_p[];
extern const gm_spec *const gm_tpl40m4ah8dc3ae_s[];
extern const gm_tmpl gm_tpl43224j8old0s;
extern const uint32_t gm_tpl43224j8old0s_i[];
extern const gm_tmpl_piece gm_tpl43224j8old0s_p[];
extern const gm_spec *const gm_tpl43224j8old0s_s[];
extern const uint32_t gm_tpl4476c5bksft1_i[];
extern const uint32_t gm_tpl44lhnt293q4f_i[];
extern const uint32_t gm_tpl461nvut9qmgp_i[];
extern const gm_spec *const gm_tpl48l20a2sm5r0_s[];
extern const gm_tmpl gm_tpl4agldel7o6b2;
extern const uint32_t gm_tpl4agldel7o6b2_i[];
extern const gm_tmpl_piece gm_tpl4agldel7o6b2_p[];
extern const gm_spec *const gm_tpl4agldel7o6b2_s[];
extern const gm_tmpl_piece gm_tpl4bj6lgqq92ev_p[];
extern const gm_tmpl gm_tpl4cbbis3gd1k3;
extern const uint32_t gm_tpl4cbbis3gd1k3_i[];
extern const gm_tmpl_piece gm_tpl4cbbis3gd1k3_p[];
extern const gm_spec *const gm_tpl4cbbis3gd1k3_s[];
extern const gm_tmpl gm_tpl4clb07vpsm45;
extern const uint32_t gm_tpl4clb07vpsm45_i[];
extern const gm_tmpl_piece gm_tpl4clb07vpsm45_p[];
extern const gm_spec *const gm_tpl4clb07vpsm45_s[];
extern const gm_spec *const gm_tpl4eg9pptom3ij_s[];
extern const gm_spec *const gm_tpl4fsqp48pmnd1_s[];
extern const uint32_t gm_tpl4id1qqro5ieq_i[];
extern const gm_tmpl gm_tpl4l75up1u8gpg;
extern const uint32_t gm_tpl4l75up1u8gpg_i[];
extern const gm_tmpl_piece gm_tpl4l75up1u8gpg_p[];
extern const gm_spec *const gm_tpl4l75up1u8gpg_s[];
extern const gm_tmpl_piece gm_tpl4lt7abhi3ej4_p[];
extern const uint32_t gm_tpl4qnmv5o1ceod_i[];
extern const uint32_t gm_tpl4t11fkqh738f_i[];
extern const gm_tmpl gm_tpl4u6a7su34sch;
extern const uint32_t gm_tpl4u6a7su34sch_i[];
extern const gm_tmpl_piece gm_tpl4u6a7su34sch_p[];
extern const gm_spec *const gm_tpl4u6a7su34sch_s[];
extern const gm_tmpl gm_tpl4v50lsgojquh;
extern const uint32_t gm_tpl4v50lsgojquh_i[];
extern const gm_tmpl_piece gm_tpl4v50lsgojquh_p[];
extern const gm_spec *const gm_tpl4v50lsgojquh_s[];
extern const gm_tmpl_piece gm_tpl51u3ki3ilqou_p[];
extern const gm_tmpl_piece gm_tpl52qe1v3f7tr8_p[];
extern const gm_tmpl gm_tpl57885m6mq8et;
extern const uint32_t gm_tpl57885m6mq8et_i[];
extern const gm_tmpl_piece gm_tpl57885m6mq8et_p[];
extern const gm_spec *const gm_tpl57885m6mq8et_s[];
extern const gm_tmpl gm_tpl57cbaklhraah;
extern const uint32_t gm_tpl57cbaklhraah_i[];
extern const gm_tmpl_piece gm_tpl57cbaklhraah_p[];
extern const gm_spec *const gm_tpl57cbaklhraah_s[];
extern const uint32_t gm_tpl59s4m8f706c9_i[];
extern const gm_tmpl_piece gm_tpl5b7905cihaqk_p[];
extern const uint32_t gm_tpl5i8vi7ph4hfi_i[];
extern const gm_tmpl gm_tpl5j4ccpkfjf0e;
extern const uint32_t gm_tpl5j4ccpkfjf0e_i[];
extern const gm_tmpl_piece gm_tpl5j4ccpkfjf0e_p[];
extern const gm_spec *const gm_tpl5j4ccpkfjf0e_s[];
extern const gm_tmpl gm_tpl5jb9rn2u95g6;
extern const uint32_t gm_tpl5jb9rn2u95g6_i[];
extern const gm_tmpl_piece gm_tpl5jb9rn2u95g6_p[];
extern const gm_spec *const gm_tpl5jb9rn2u95g6_s[];
extern const gm_tmpl gm_tpl5o8dcpa0ctot;
extern const uint32_t gm_tpl5o8dcpa0ctot_i[];
extern const gm_tmpl_piece gm_tpl5o8dcpa0ctot_p[];
extern const gm_spec *const gm_tpl5o8dcpa0ctot_s[];
extern const uint32_t gm_tpl5q4rr3nd9637_i[];
extern const gm_tmpl gm_tpl5q9oi9aqgs43;
extern const uint32_t gm_tpl5q9oi9aqgs43_i[];
extern const gm_tmpl_piece gm_tpl5q9oi9aqgs43_p[];
extern const gm_spec *const gm_tpl5q9oi9aqgs43_s[];
extern const gm_tmpl gm_tpl5qm9nkkj1gjg;
extern const uint32_t gm_tpl5qm9nkkj1gjg_i[];
extern const gm_tmpl_piece gm_tpl5qm9nkkj1gjg_p[];
extern const gm_spec *const gm_tpl5qm9nkkj1gjg_s[];
extern const uint32_t gm_tpl5uqj3jbiq5f0_i[];
extern const gm_tmpl gm_tpl60i3afd6fgrq;
extern const uint32_t gm_tpl60i3afd6fgrq_i[];
extern const gm_tmpl_piece gm_tpl60i3afd6fgrq_p[];
extern const gm_spec *const gm_tpl60i3afd6fgrq_s[];
extern const gm_tmpl_piece gm_tpl65tpfh2uj3bg_p[];
extern const gm_spec *const gm_tpl65tpfh2uj3bg_s[];
extern const gm_tmpl_piece gm_tpl6a59mrfvoo09_p[];
extern const gm_spec *const gm_tpl6boglt2rkmh4_s[];
extern const gm_tmpl gm_tpl6d7dqphpmhs7;
extern const uint32_t gm_tpl6d7dqphpmhs7_i[];
extern const gm_tmpl_piece gm_tpl6d7dqphpmhs7_p[];
extern const gm_spec *const gm_tpl6d7dqphpmhs7_s[];
extern const gm_tmpl_piece gm_tpl6e64glr8mpiv_p[];
extern const gm_spec *const gm_tpl6hqg4qptvadc_s[];
extern const gm_tmpl gm_tpl6ilgcn878l74;
extern const uint32_t gm_tpl6ilgcn878l74_i[];
extern const gm_tmpl_piece gm_tpl6ilgcn878l74_p[];
extern const gm_spec *const gm_tpl6ilgcn878l74_s[];
extern const gm_tmpl_piece gm_tpl6mra39d4fo2s_p[];
extern const gm_tmpl gm_tpl6sma3t7grktc;
extern const uint32_t gm_tpl6sma3t7grktc_i[];
extern const gm_tmpl_piece gm_tpl6sma3t7grktc_p[];
extern const gm_spec *const gm_tpl6sma3t7grktc_s[];
extern const gm_tmpl_piece gm_tpl6tu8f1h1mg85_p[];
extern const uint32_t gm_tpl6vbod7vja73l_i[];
extern const uint32_t gm_tpl713oonjl3hb2_i[];
extern const gm_tmpl_piece gm_tpl713oonjl3hb2_p[];
extern const gm_spec *const gm_tpl7175jbhg181a_s[];
extern const gm_tmpl_piece gm_tpl72mtfkpkabvi_p[];
extern const uint32_t gm_tpl73dfrd33duqe_i[];
extern const gm_tmpl_piece gm_tpl74dmth5ruhtv_p[];
extern const gm_spec *const gm_tpl74mr52kbqst5_s[];
extern const uint32_t gm_tpl75h0vbo3vani_i[];
extern const gm_spec *const gm_tpl76mlv2nmth18_s[];
extern const uint32_t gm_tpl7dh44jmr11le_i[];
extern const uint32_t gm_tpl7e5tr64a0u6e_i[];
extern const gm_tmpl gm_tpl7ilj5n9objtq;
extern const uint32_t gm_tpl7ilj5n9objtq_i[];
extern const gm_tmpl_piece gm_tpl7ilj5n9objtq_p[];
extern const gm_spec *const gm_tpl7ilj5n9objtq_s[];
extern const gm_tmpl_piece gm_tpl7o4acs2tt6pp_p[];
extern const gm_tmpl gm_tpl7sqjangpsngf;
extern const uint32_t gm_tpl7sqjangpsngf_i[];
extern const gm_tmpl_piece gm_tpl7sqjangpsngf_p[];
extern const gm_spec *const gm_tpl7sqjangpsngf_s[];
extern const gm_spec *const gm_tpl7ufg84gs1lc7_s[];
extern const gm_spec *const gm_tpl7vtkjsp2pa8b_s[];
extern const gm_tmpl_piece gm_tpl81nunf5qvo6u_p[];
extern const gm_tmpl_piece gm_tpl83abvjjf3qd1_p[];
extern const uint32_t gm_tpl84h7350ko1q9_i[];
extern const uint32_t gm_tpl8eifhruu514e_i[];
extern const gm_tmpl gm_tpl8nqn0hncnfd4;
extern const uint32_t gm_tpl8nqn0hncnfd4_i[];
extern const gm_tmpl_piece gm_tpl8nqn0hncnfd4_p[];
extern const gm_spec *const gm_tpl8nqn0hncnfd4_s[];
extern const gm_tmpl gm_tpl8oih2eq1r49d;
extern const uint32_t gm_tpl8oih2eq1r49d_i[];
extern const gm_tmpl_piece gm_tpl8oih2eq1r49d_p[];
extern const gm_spec *const gm_tpl8oih2eq1r49d_s[];
extern const gm_tmpl_piece gm_tpl8s6ujt4ukpnr_p[];
extern const gm_tmpl_piece gm_tpl8ssnfo686ogd_p[];
extern const gm_tmpl_piece gm_tpl8un0qv11eeom_p[];
extern const gm_tmpl_piece gm_tpl8un84v07fkn8_p[];
extern const gm_spec *const gm_tpl8urde81v7030_s[];
extern const uint32_t gm_tpl953juq2iaklp_i[];
extern const gm_spec *const gm_tpl9900stiqclaj_s[];
extern const gm_spec *const gm_tpl9bim66fl3b37_s[];
extern const gm_spec *const gm_tpl9d1siq0c9pir_s[];
extern const gm_spec *const gm_tpl9e18q8to9md2_s[];
extern const gm_spec *const gm_tpl9fn8oj7nnnsq_s[];
extern const gm_spec *const gm_tpl9fvss98clvrp_s[];
extern const uint32_t gm_tpl9gmvk2gm4l5h_i[];
extern const gm_tmpl_piece gm_tpl9jrfnomsrfk1_p[];
extern const uint32_t gm_tpl9l9rgf8juo7o_i[];
extern const gm_tmpl gm_tpl9q5j6bisf2fa;
extern const uint32_t gm_tpl9q5j6bisf2fa_i[];
extern const gm_tmpl_piece gm_tpl9q5j6bisf2fa_p[];
extern const gm_spec *const gm_tpl9q5j6bisf2fa_s[];
extern const gm_tmpl_piece gm_tpl9sifsarv7t06_p[];
extern const gm_tmpl gm_tpl9ufa4j1b7kal;
extern const uint32_t gm_tpl9ufa4j1b7kal_i[];
extern const gm_tmpl_piece gm_tpl9ufa4j1b7kal_p[];
extern const gm_spec *const gm_tpl9ufa4j1b7kal_s[];
extern const uint32_t gm_tpl9uslg4i3oo2s_i[];
extern const uint32_t gm_tpl9v7lb7n4a602_i[];
extern const gm_tmpl gm_tpl9va1ubk8bean;
extern const uint32_t gm_tpl9va1ubk8bean_i[];
extern const gm_tmpl_piece gm_tpl9va1ubk8bean_p[];
extern const gm_spec *const gm_tpl9va1ubk8bean_s[];
extern const gm_spec *const gm_tpl9vu8tqcv1d9s_s[];
extern const gm_tmpl gm_tpla0a5a633lqve;
extern const uint32_t gm_tpla0a5a633lqve_i[];
extern const gm_tmpl_piece gm_tpla0a5a633lqve_p[];
extern const gm_spec *const gm_tpla0a5a633lqve_s[];
extern const gm_tmpl_piece gm_tpla0dc0a9b9i8b_p[];
extern const gm_spec *const gm_tpla40c8v3ugupi_s[];
extern const gm_spec *const gm_tpla67mmq1id2h3_s[];
extern const gm_tmpl gm_tpla6sajpp07b9l;
extern const uint32_t gm_tpla6sajpp07b9l_i[];
extern const gm_tmpl_piece gm_tpla6sajpp07b9l_p[];
extern const gm_spec *const gm_tpla6sajpp07b9l_s[];
extern const uint32_t gm_tpla93ou7df923g_i[];
extern const gm_tmpl_piece gm_tplacb81m1n6g9e_p[];
extern const gm_tmpl_piece gm_tplad75mid9f0qe_p[];
extern const uint32_t gm_tplae28pp9b49u1_i[];
extern const gm_spec *const gm_tplae6k9mv0s1dm_s[];
extern const uint32_t gm_tplaemahh05v026_i[];
extern const uint32_t gm_tplaggdk85jgg2m_i[];
extern const gm_tmpl_piece gm_tplaggdk85jgg2m_p[];
extern const gm_tmpl_piece gm_tplancpnb63qiq5_p[];
extern const gm_spec *const gm_tplancpnb63qiq5_s[];
extern const gm_spec *const gm_tplaos6tmpdtrie_s[];
extern const gm_tmpl gm_tplastf5j9ge45b;
extern const uint32_t gm_tplastf5j9ge45b_i[];
extern const gm_tmpl_piece gm_tplastf5j9ge45b_p[];
extern const gm_spec *const gm_tplastf5j9ge45b_s[];
extern const gm_tmpl gm_tplb043ibme104j;
extern const uint32_t gm_tplb043ibme104j_i[];
extern const gm_tmpl_piece gm_tplb043ibme104j_p[];
extern const gm_spec *const gm_tplb043ibme104j_s[];
extern const gm_tmpl gm_tplb2s3lfi50rhi;
extern const uint32_t gm_tplb2s3lfi50rhi_i[];
extern const gm_tmpl_piece gm_tplb2s3lfi50rhi_p[];
extern const gm_spec *const gm_tplb2s3lfi50rhi_s[];
extern const gm_tmpl gm_tplbathm90qd36n;
extern const uint32_t gm_tplbathm90qd36n_i[];
extern const gm_tmpl_piece gm_tplbathm90qd36n_p[];
extern const gm_spec *const gm_tplbathm90qd36n_s[];
extern const gm_tmpl gm_tplbj4npuroda3f;
extern const uint32_t gm_tplbj4npuroda3f_i[];
extern const gm_tmpl_piece gm_tplbj4npuroda3f_p[];
extern const gm_spec *const gm_tplbj4npuroda3f_s[];
extern const uint32_t gm_tplbm5ip0ejsndh_i[];
extern const gm_spec *const gm_tplbm5ip0ejsndh_s[];
extern const uint32_t gm_tplbmf4neusqbo5_i[];
extern const gm_tmpl gm_tplbpcqejou2sao;
extern const uint32_t gm_tplbpcqejou2sao_i[];
extern const gm_tmpl_piece gm_tplbpcqejou2sao_p[];
extern const gm_spec *const gm_tplbpcqejou2sao_s[];
extern const uint32_t gm_tplbppmjhpd8ol0_i[];
extern const gm_tmpl gm_tplbr5d1kr4l84u;
extern const uint32_t gm_tplbr5d1kr4l84u_i[];
extern const gm_tmpl_piece gm_tplbr5d1kr4l84u_p[];
extern const gm_spec *const gm_tplbr5d1kr4l84u_s[];
extern const gm_tmpl gm_tplbtqgdimqhkr1;
extern const uint32_t gm_tplbtqgdimqhkr1_i[];
extern const gm_tmpl_piece gm_tplbtqgdimqhkr1_p[];
extern const gm_spec *const gm_tplbtqgdimqhkr1_s[];
extern const gm_spec *const gm_tplbulo51k20om4_s[];
extern const gm_tmpl_piece gm_tplc2ir650ohv3d_p[];
extern const gm_spec *const gm_tplc602b53sq3fq_s[];
extern const gm_spec *const gm_tplc809u7fr7kg6_s[];
extern const gm_tmpl_piece gm_tplc90dj04km0n5_p[];
extern const gm_spec *const gm_tplc9e3pb6cfpe5_s[];
extern const gm_tmpl_piece gm_tplcddb08maq348_p[];
extern const gm_spec *const gm_tplcef5l6cvp5lt_s[];
extern const gm_spec *const gm_tplceqrbdtcd9p5_s[];
extern const gm_tmpl gm_tplcic56vj3l629;
extern const uint32_t gm_tplcic56vj3l629_i[];
extern const gm_tmpl_piece gm_tplcic56vj3l629_p[];
extern const gm_spec *const gm_tplcic56vj3l629_s[];
extern const uint32_t gm_tplcilp3mvhfo4n_i[];
extern const gm_tmpl gm_tplckqdtjm5kt6s;
extern const uint32_t gm_tplckqdtjm5kt6s_i[];
extern const gm_tmpl_piece gm_tplckqdtjm5kt6s_p[];
extern const gm_spec *const gm_tplckqdtjm5kt6s_s[];
extern const uint32_t gm_tplcn6kjl2krl42_i[];
extern const uint32_t gm_tplcne9d7171tqp_i[];
extern const gm_tmpl gm_tplcodktjps2a5r;
extern const uint32_t gm_tplcodktjps2a5r_i[];
extern const gm_tmpl_piece gm_tplcodktjps2a5r_p[];
extern const gm_spec *const gm_tplcodktjps2a5r_s[];
extern const gm_spec *const gm_tplcoet0p57pg4s_s[];
extern const gm_spec *const gm_tplcouqld11oeil_s[];
extern const uint32_t gm_tplcpa735d0vjnu_i[];
extern const gm_tmpl gm_tplcq107msa8ktd;
extern const uint32_t gm_tplcq107msa8ktd_i[];
extern const gm_tmpl_piece gm_tplcq107msa8ktd_p[];
extern const gm_spec *const gm_tplcq107msa8ktd_s[];
extern const gm_spec *const gm_tplcre592qvlrqu_s[];
extern const gm_tmpl gm_tplcs33nfcb37s3;
extern const uint32_t gm_tplcs33nfcb37s3_i[];
extern const gm_tmpl_piece gm_tplcs33nfcb37s3_p[];
extern const gm_spec *const gm_tplcs33nfcb37s3_s[];
extern const gm_tmpl gm_tplcseelhcfsg75;
extern const uint32_t gm_tplcseelhcfsg75_i[];
extern const gm_tmpl_piece gm_tplcseelhcfsg75_p[];
extern const gm_spec *const gm_tplcseelhcfsg75_s[];
extern const gm_tmpl_piece gm_tplcvnbkkkji94u_p[];
extern const gm_tmpl gm_tpld0t14m1fld0p;
extern const uint32_t gm_tpld0t14m1fld0p_i[];
extern const gm_tmpl_piece gm_tpld0t14m1fld0p_p[];
extern const gm_spec *const gm_tpld0t14m1fld0p_s[];
extern const gm_tmpl gm_tpld1hhk0kef14l;
extern const uint32_t gm_tpld1hhk0kef14l_i[];
extern const gm_tmpl_piece gm_tpld1hhk0kef14l_p[];
extern const gm_spec *const gm_tpld1hhk0kef14l_s[];
extern const gm_spec *const gm_tpld2oe6ri57dvm_s[];
extern const uint32_t gm_tpld47p9te8ar36_i[];
extern const gm_tmpl gm_tpld7d7u7to2a7u;
extern const uint32_t gm_tpld7d7u7to2a7u_i[];
extern const gm_tmpl_piece gm_tpld7d7u7to2a7u_p[];
extern const gm_spec *const gm_tpld7d7u7to2a7u_s[];
extern const gm_spec *const gm_tplde4760b0jcjn_s[];
extern const gm_tmpl gm_tpldff5gvnhne6f;
extern const uint32_t gm_tpldff5gvnhne6f_i[];
extern const gm_tmpl_piece gm_tpldff5gvnhne6f_p[];
extern const gm_spec *const gm_tpldff5gvnhne6f_s[];
extern const gm_tmpl_piece gm_tpldfm52le63mtn_p[];
extern const gm_tmpl gm_tpldhof7u5v5b2c;
extern const uint32_t gm_tpldhof7u5v5b2c_i[];
extern const gm_tmpl_piece gm_tpldhof7u5v5b2c_p[];
extern const gm_spec *const gm_tpldhof7u5v5b2c_s[];
extern const gm_tmpl_piece gm_tpldi9jj8a80irn_p[];
extern const gm_tmpl gm_tpldiue2fuur0b4;
extern const uint32_t gm_tpldiue2fuur0b4_i[];
extern const gm_tmpl_piece gm_tpldiue2fuur0b4_p[];
extern const gm_spec *const gm_tpldiue2fuur0b4_s[];
extern const gm_tmpl_piece gm_tpldj14c3jgvlnb_p[];
extern const gm_tmpl_piece gm_tpldjbe17jhbkpg_p[];
extern const uint32_t gm_tpldlrsentitfg3_i[];
extern const uint32_t gm_tpldpt1hqga90r2_i[];
extern const gm_tmpl gm_tpldqconulnsb88;
extern const uint32_t gm_tpldqconulnsb88_i[];
extern const gm_tmpl_piece gm_tpldqconulnsb88_p[];
extern const gm_spec *const gm_tpldqconulnsb88_s[];
extern const uint32_t gm_tpldrcjvgmk3ig3_i[];
extern const gm_spec *const gm_tpldrlq7uo0cbrm_s[];
extern const uint32_t gm_tpldtaonf5laaam_i[];
extern const gm_tmpl gm_tpldueenbh2sgd4;
extern const uint32_t gm_tpldueenbh2sgd4_i[];
extern const gm_tmpl_piece gm_tpldueenbh2sgd4_p[];
extern const gm_spec *const gm_tpldueenbh2sgd4_s[];
extern const uint32_t gm_tplduhq10oq213m_i[];
extern const gm_spec *const gm_tplduhq10oq213m_s[];
extern const uint32_t gm_tpldunbbu9dpisn_i[];
extern const uint32_t gm_tplduutdqd8m5r5_i[];
extern const uint32_t gm_tple377dkn6pj7u_i[];
extern const gm_tmpl_piece gm_tple6jpca094i2j_p[];
extern const uint32_t gm_tple75bobdc6q0g_i[];
extern const gm_spec *const gm_tple7msnncsq0hr_s[];
extern const gm_tmpl gm_tple7ukme0qchh6;
extern const uint32_t gm_tple7ukme0qchh6_i[];
extern const gm_tmpl_piece gm_tple7ukme0qchh6_p[];
extern const gm_spec *const gm_tple7ukme0qchh6_s[];
extern const gm_tmpl_piece gm_tplee1qkrn1cq16_p[];
extern const gm_spec *const gm_tplei9v853i04sp_s[];
extern const gm_tmpl gm_tplej21mtlj140h;
extern const uint32_t gm_tplej21mtlj140h_i[];
extern const gm_tmpl_piece gm_tplej21mtlj140h_p[];
extern const gm_spec *const gm_tplej21mtlj140h_s[];
extern const gm_tmpl gm_tplejlojqust5va;
extern const uint32_t gm_tplejlojqust5va_i[];
extern const gm_tmpl_piece gm_tplejlojqust5va_p[];
extern const gm_spec *const gm_tplejlojqust5va_s[];
extern const gm_tmpl_piece gm_tplekdseqnnupsj_p[];
extern const gm_spec *const gm_tplekdseqnnupsj_s[];
extern const uint32_t gm_tplekqf1nlvckrn_i[];
extern const gm_tmpl gm_tplellk9btkq1f2;
extern const uint32_t gm_tplellk9btkq1f2_i[];
extern const gm_tmpl_piece gm_tplellk9btkq1f2_p[];
extern const gm_spec *const gm_tplellk9btkq1f2_s[];
extern const gm_spec *const gm_tplemb9urr8jmq6_s[];
extern const gm_tmpl_piece gm_tplenbiibap8tk7_p[];
extern const gm_tmpl gm_tpleoabj1u2rb54;
extern const uint32_t gm_tpleoabj1u2rb54_i[];
extern const gm_tmpl_piece gm_tpleoabj1u2rb54_p[];
extern const gm_spec *const gm_tpleoabj1u2rb54_s[];
extern const gm_tmpl_piece gm_tplep2l66hmuvrc_p[];
extern const gm_spec *const gm_tples1m1m9iv6b0_s[];
extern const gm_spec *const gm_tplevafblg3gmq9_s[];
extern const gm_tmpl gm_tplf28d52hmmd2n;
extern const uint32_t gm_tplf28d52hmmd2n_i[];
extern const gm_tmpl_piece gm_tplf28d52hmmd2n_p[];
extern const gm_spec *const gm_tplf28d52hmmd2n_s[];
extern const gm_tmpl gm_tplf48rihumtlpr;
extern const uint32_t gm_tplf48rihumtlpr_i[];
extern const gm_tmpl_piece gm_tplf48rihumtlpr_p[];
extern const gm_spec *const gm_tplf48rihumtlpr_s[];
extern const gm_tmpl gm_tplf5ru0la4s49h;
extern const uint32_t gm_tplf5ru0la4s49h_i[];
extern const gm_tmpl_piece gm_tplf5ru0la4s49h_p[];
extern const gm_spec *const gm_tplf5ru0la4s49h_s[];
extern const gm_tmpl gm_tplf8er2klne616;
extern const uint32_t gm_tplf8er2klne616_i[];
extern const gm_tmpl_piece gm_tplf8er2klne616_p[];
extern const gm_spec *const gm_tplf8er2klne616_s[];
extern const gm_tmpl gm_tplf9434bnahqi1;
extern const uint32_t gm_tplf9434bnahqi1_i[];
extern const gm_tmpl_piece gm_tplf9434bnahqi1_p[];
extern const gm_spec *const gm_tplf9434bnahqi1_s[];
extern const gm_tmpl gm_tplfbtlvu2isf2h;
extern const uint32_t gm_tplfbtlvu2isf2h_i[];
extern const gm_tmpl_piece gm_tplfbtlvu2isf2h_p[];
extern const gm_spec *const gm_tplfbtlvu2isf2h_s[];
extern const gm_spec *const gm_tplfe6giveqr9e1_s[];
extern const gm_tmpl gm_tplff72i6ku4gld;
extern const uint32_t gm_tplff72i6ku4gld_i[];
extern const gm_tmpl_piece gm_tplff72i6ku4gld_p[];
extern const gm_spec *const gm_tplff72i6ku4gld_s[];
extern const gm_spec *const gm_tplfft5kohcphn8_s[];
extern const gm_tmpl gm_tplfj93s0hv9u0k;
extern const uint32_t gm_tplfj93s0hv9u0k_i[];
extern const gm_tmpl_piece gm_tplfj93s0hv9u0k_p[];
extern const gm_spec *const gm_tplfj93s0hv9u0k_s[];
extern const gm_tmpl_piece gm_tplfkugp8hqqhvu_p[];
extern const uint32_t gm_tplfpi7koctqa7b_i[];
extern const gm_tmpl_piece gm_tplfrm74l83ht8l_p[];
extern const gm_spec *const gm_tplfsk62pc25cdb_s[];
extern const gm_tmpl gm_tplftchh41b473r;
extern const uint32_t gm_tplftchh41b473r_i[];
extern const gm_tmpl_piece gm_tplftchh41b473r_p[];
extern const gm_spec *const gm_tplftchh41b473r_s[];
extern const gm_tmpl gm_tplfvv1qe6os0le;
extern const uint32_t gm_tplfvv1qe6os0le_i[];
extern const gm_tmpl_piece gm_tplfvv1qe6os0le_p[];
extern const gm_spec *const gm_tplfvv1qe6os0le_s[];
extern const gm_spec *const gm_tplg21ilonldhva_s[];
extern const gm_tmpl_piece gm_tplg21rd4as3ph6_p[];
extern const gm_tmpl gm_tplg2qlrjk1sunc;
extern const uint32_t gm_tplg2qlrjk1sunc_i[];
extern const gm_tmpl_piece gm_tplg2qlrjk1sunc_p[];
extern const gm_spec *const gm_tplg2qlrjk1sunc_s[];
extern const gm_tmpl gm_tplg33trjjbevq2;
extern const uint32_t gm_tplg33trjjbevq2_i[];
extern const gm_tmpl_piece gm_tplg33trjjbevq2_p[];
extern const gm_spec *const gm_tplg33trjjbevq2_s[];
extern const gm_spec *const gm_tplg4k0uitmfhf0_s[];
extern const gm_tmpl gm_tplgavllsav46n0;
extern const uint32_t gm_tplgavllsav46n0_i[];
extern const gm_tmpl_piece gm_tplgavllsav46n0_p[];
extern const gm_spec *const gm_tplgavllsav46n0_s[];
extern const gm_tmpl_piece gm_tplgeqcgpvi6n7p_p[];
extern const uint32_t gm_tplgi2upbkvrmlf_i[];
extern const gm_spec *const gm_tplgja2nber62dc_s[];
extern const gm_spec *const gm_tplgnobkmf75b9i_s[];
extern const uint32_t gm_tplgqohfqetaph7_i[];
extern const gm_spec *const gm_tplgt6vkfjdh8cd_s[];
extern const gm_tmpl_piece gm_tplgv981r1ornoo_p[];
extern const uint32_t gm_tplgv9va17kt7ll_i[];
extern const gm_spec *const gm_tplgvbr3vejj74c_s[];
extern const uint32_t gm_tplh2sse9mocm92_i[];
extern const uint32_t gm_tplh44tsrebev3j_i[];
extern const gm_spec *const gm_tplhatoh83mi4is_s[];
extern const gm_tmpl gm_tplhdl77lh496h8;
extern const uint32_t gm_tplhdl77lh496h8_i[];
extern const gm_tmpl_piece gm_tplhdl77lh496h8_p[];
extern const gm_spec *const gm_tplhdl77lh496h8_s[];
extern const gm_tmpl_piece gm_tplhi0fd9nctd4b_p[];
extern const gm_spec *const gm_tplhksbien67lqe_s[];
extern const gm_spec *const gm_tplho1kg74nlm64_s[];
extern const uint32_t gm_tplht122d0ji4km_i[];
extern const gm_tmpl gm_tplhtbs9350pjmq;
extern const uint32_t gm_tplhtbs9350pjmq_i[];
extern const gm_tmpl_piece gm_tplhtbs9350pjmq_p[];
extern const gm_spec *const gm_tplhtbs9350pjmq_s[];
extern const gm_spec *const gm_tpli1qpa76dm073_s[];
extern const uint32_t gm_tpli4rfoi75onhj_i[];
extern const gm_tmpl gm_tpli7f4oqov8ksb;
extern const uint32_t gm_tpli7f4oqov8ksb_i[];
extern const gm_tmpl_piece gm_tpli7f4oqov8ksb_p[];
extern const gm_spec *const gm_tpli7f4oqov8ksb_s[];
extern const uint32_t gm_tpli9foo8ib8qrk_i[];
extern const gm_tmpl_piece gm_tpli9foo8ib8qrk_p[];
extern const gm_spec *const gm_tpli9uflldtkfq3_s[];
extern const gm_tmpl gm_tpligbj3kvvunpr;
extern const uint32_t gm_tpligbj3kvvunpr_i[];
extern const gm_tmpl_piece gm_tpligbj3kvvunpr_p[];
extern const gm_spec *const gm_tpligbj3kvvunpr_s[];
extern const uint32_t gm_tpliig5tr0gjn5a_i[];
extern const gm_tmpl_piece gm_tplim7pg0q4u4tg_p[];
extern const gm_spec *const gm_tplin004j5gtkru_s[];
extern const gm_tmpl_piece gm_tpliqi7pna59a9o_p[];
extern const uint32_t gm_tpliqop9b6n8puu_i[];
extern const gm_tmpl_piece gm_tplit8jkrg5bt3p_p[];
extern const uint32_t gm_tplj0t0s73b2v4j_i[];
extern const gm_tmpl gm_tplj0vaqlfn7orc;
extern const uint32_t gm_tplj0vaqlfn7orc_i[];
extern const gm_tmpl_piece gm_tplj0vaqlfn7orc_p[];
extern const gm_spec *const gm_tplj0vaqlfn7orc_s[];
extern const uint32_t gm_tplj16n1o03849r_i[];
extern const gm_tmpl_piece gm_tplj2qf541fmi6f_p[];
extern const gm_tmpl gm_tplj3vfuklvht3e;
extern const uint32_t gm_tplj3vfuklvht3e_i[];
extern const gm_tmpl_piece gm_tplj3vfuklvht3e_p[];
extern const gm_spec *const gm_tplj3vfuklvht3e_s[];
extern const uint32_t gm_tplj57b11lvidge_i[];
extern const gm_tmpl gm_tplj59nljfnis09;
extern const uint32_t gm_tplj59nljfnis09_i[];
extern const gm_tmpl_piece gm_tplj59nljfnis09_p[];
extern const gm_spec *const gm_tplj59nljfnis09_s[];
extern const gm_tmpl gm_tplj6bgc315nev3;
extern const uint32_t gm_tplj6bgc315nev3_i[];
extern const gm_tmpl_piece gm_tplj6bgc315nev3_p[];
extern const gm_spec *const gm_tplj6bgc315nev3_s[];
extern const uint32_t gm_tplj6ss1j7sgouf_i[];
extern const gm_tmpl gm_tplj7j0vuugbh2u;
extern const uint32_t gm_tplj7j0vuugbh2u_i[];
extern const gm_tmpl_piece gm_tplj7j0vuugbh2u_p[];
extern const gm_spec *const gm_tplj7j0vuugbh2u_s[];
extern const gm_tmpl_piece gm_tpljc7kqi31f4d2_p[];
extern const gm_tmpl_piece gm_tpljlq7g92vhf83_p[];
extern const gm_tmpl gm_tpljolucd3polp5;
extern const uint32_t gm_tpljolucd3polp5_i[];
extern const gm_tmpl_piece gm_tpljolucd3polp5_p[];
extern const gm_spec *const gm_tpljolucd3polp5_s[];
extern const gm_spec *const gm_tplk13976gpibvh_s[];
extern const gm_tmpl_piece gm_tplk1bfcgi2onam_p[];
extern const gm_tmpl gm_tplk1dctbs79mmk;
extern const uint32_t gm_tplk1dctbs79mmk_i[];
extern const gm_tmpl_piece gm_tplk1dctbs79mmk_p[];
extern const gm_spec *const gm_tplk1dctbs79mmk_s[];
extern const gm_tmpl_piece gm_tplk4i636uhvi9m_p[];
extern const uint32_t gm_tplk5aa8gu60p68_i[];
extern const uint32_t gm_tplkfag0fic60vv_i[];
extern const gm_tmpl gm_tplkh4k0ikfsmp6;
extern const uint32_t gm_tplkh4k0ikfsmp6_i[];
extern const gm_tmpl_piece gm_tplkh4k0ikfsmp6_p[];
extern const gm_spec *const gm_tplkh4k0ikfsmp6_s[];
extern const uint32_t gm_tplkhlcq331nni9_i[];
extern const gm_tmpl_piece gm_tplkhlcq331nni9_p[];
extern const uint32_t gm_tplkhnuvgfhr9v5_i[];
extern const gm_tmpl gm_tplkjc1g73er3ub;
extern const uint32_t gm_tplkjc1g73er3ub_i[];
extern const gm_tmpl_piece gm_tplkjc1g73er3ub_p[];
extern const gm_spec *const gm_tplkjc1g73er3ub_s[];
extern const gm_spec *const gm_tplkk98947i5b3i_s[];
extern const gm_spec *const gm_tplkm7hvhnk1mpd_s[];
extern const gm_tmpl gm_tplknfbq49i74sp;
extern const uint32_t gm_tplknfbq49i74sp_i[];
extern const gm_tmpl_piece gm_tplknfbq49i74sp_p[];
extern const gm_spec *const gm_tplknfbq49i74sp_s[];
extern const gm_tmpl gm_tplkokmqjs81d4g;
extern const uint32_t gm_tplkokmqjs81d4g_i[];
extern const gm_tmpl_piece gm_tplkokmqjs81d4g_p[];
extern const gm_spec *const gm_tplkokmqjs81d4g_s[];
extern const gm_tmpl gm_tplkr4062p8a8bi;
extern const uint32_t gm_tplkr4062p8a8bi_i[];
extern const gm_tmpl_piece gm_tplkr4062p8a8bi_p[];
extern const gm_spec *const gm_tplkr4062p8a8bi_s[];
extern const gm_spec *const gm_tplktj7cco9lq40_s[];
extern const gm_tmpl gm_tpll487d6t52m4g;
extern const uint32_t gm_tpll487d6t52m4g_i[];
extern const gm_tmpl_piece gm_tpll487d6t52m4g_p[];
extern const gm_spec *const gm_tpll487d6t52m4g_s[];
extern const gm_tmpl gm_tpll4f2ihchoe9c;
extern const uint32_t gm_tpll4f2ihchoe9c_i[];
extern const gm_tmpl_piece gm_tpll4f2ihchoe9c_p[];
extern const gm_spec *const gm_tpll4f2ihchoe9c_s[];
extern const gm_tmpl gm_tpll6ilme09pr0p;
extern const uint32_t gm_tpll6ilme09pr0p_i[];
extern const gm_tmpl_piece gm_tpll6ilme09pr0p_p[];
extern const gm_spec *const gm_tpll6ilme09pr0p_s[];
extern const gm_tmpl_piece gm_tpll6udkhd3c609_p[];
extern const gm_spec *const gm_tpll9g0ell7ocpk_s[];
extern const gm_spec *const gm_tpllak8uc09ui7v_s[];
extern const gm_tmpl_piece gm_tplld0dt78h0tum_p[];
extern const gm_tmpl gm_tpllikrj1hgkvih;
extern const uint32_t gm_tpllikrj1hgkvih_i[];
extern const gm_tmpl_piece gm_tpllikrj1hgkvih_p[];
extern const gm_spec *const gm_tpllikrj1hgkvih_s[];
extern const gm_spec *const gm_tpllmk6lj8ru3s2_s[];
extern const uint32_t gm_tpllo1j5d36u8hp_i[];
extern const gm_tmpl_piece gm_tpllp788bsiqs1r_p[];
extern const gm_tmpl gm_tpllqboe50ngs7g;
extern const uint32_t gm_tpllqboe50ngs7g_i[];
extern const gm_tmpl_piece gm_tpllqboe50ngs7g_p[];
extern const gm_spec *const gm_tpllqboe50ngs7g_s[];
extern const gm_tmpl gm_tplls606vhvqojp;
extern const uint32_t gm_tplls606vhvqojp_i[];
extern const gm_tmpl_piece gm_tplls606vhvqojp_p[];
extern const gm_spec *const gm_tplls606vhvqojp_s[];
extern const uint32_t gm_tpllsaus03ne167_i[];
extern const gm_tmpl_piece gm_tplm1fuloaqnfv4_p[];
extern const gm_tmpl_piece gm_tplm2m182mt5ljj_p[];
extern const uint32_t gm_tplm3dvc32djhr7_i[];
extern const gm_tmpl_piece gm_tplm6eva47f6qld_p[];
extern const gm_tmpl gm_tplm9t4pej720h2;
extern const uint32_t gm_tplm9t4pej720h2_i[];
extern const gm_tmpl_piece gm_tplm9t4pej720h2_p[];
extern const gm_spec *const gm_tplm9t4pej720h2_s[];
extern const gm_spec *const gm_tplmaqqdmni75bf_s[];
extern const gm_spec *const gm_tplmjmservvuqtp_s[];
extern const gm_spec *const gm_tplmkgblgbo7imb_s[];
extern const gm_tmpl_piece gm_tplmm8hld32929h_p[];
extern const gm_tmpl gm_tplmnat7396cfm2;
extern const uint32_t gm_tplmnat7396cfm2_i[];
extern const gm_tmpl_piece gm_tplmnat7396cfm2_p[];
extern const gm_spec *const gm_tplmnat7396cfm2_s[];
extern const gm_tmpl_piece gm_tplmo1fik79j6ea_p[];
extern const gm_spec *const gm_tplmoo8v17lb0ql_s[];
extern const uint32_t gm_tplmqflu0tp0eas_i[];
extern const uint32_t gm_tplmr9p697ovoo7_i[];
extern const gm_tmpl_piece gm_tplmr9p697ovoo7_p[];
extern const gm_tmpl gm_tplmt4a97qd5cta;
extern const uint32_t gm_tplmt4a97qd5cta_i[];
extern const gm_tmpl_piece gm_tplmt4a97qd5cta_p[];
extern const gm_spec *const gm_tplmt4a97qd5cta_s[];
extern const gm_spec *const gm_tplmtg92v4cesud_s[];
extern const uint32_t gm_tplmurfi7rvdamc_i[];
extern const gm_spec *const gm_tplmurfi7rvdamc_s[];
extern const uint32_t gm_tplmvdorhbvm2qt_i[];
extern const uint32_t gm_tpln1d9amhhlm2o_i[];
extern const uint32_t gm_tpln3j86kdpqd7a_i[];
extern const uint32_t gm_tpln4hlddpv31vi_i[];
extern const gm_tmpl_piece gm_tpln4t06vgusdj4_p[];
extern const gm_tmpl_piece gm_tpln92q8vfbc4aq_p[];
extern const gm_spec *const gm_tplnbsaptme3355_s[];
extern const gm_tmpl gm_tplnc4en2s3t0da;
extern const uint32_t gm_tplnc4en2s3t0da_i[];
extern const gm_tmpl_piece gm_tplnc4en2s3t0da_p[];
extern const gm_spec *const gm_tplnc4en2s3t0da_s[];
extern const gm_spec *const gm_tplngsd5kcuu6fv_s[];
extern const uint32_t gm_tplnj647l00ku7g_i[];
extern const gm_tmpl_piece gm_tplnkb386hrc6va_p[];
extern const gm_tmpl gm_tplnnlu3i25296k;
extern const uint32_t gm_tplnnlu3i25296k_i[];
extern const gm_tmpl_piece gm_tplnnlu3i25296k_p[];
extern const gm_spec *const gm_tplnnlu3i25296k_s[];
extern const uint32_t gm_tplnodn319tb55r_i[];
extern const gm_tmpl gm_tplnqsd884dfb2a;
extern const uint32_t gm_tplnqsd884dfb2a_i[];
extern const gm_tmpl_piece gm_tplnqsd884dfb2a_p[];
extern const gm_spec *const gm_tplnqsd884dfb2a_s[];
extern const gm_spec *const gm_tplnr9pmjldkl35_s[];
extern const gm_tmpl gm_tplnrs6u0h2oc92;
extern const uint32_t gm_tplnrs6u0h2oc92_i[];
extern const gm_tmpl_piece gm_tplnrs6u0h2oc92_p[];
extern const gm_spec *const gm_tplnrs6u0h2oc92_s[];
extern const uint32_t gm_tplnrt3ito76b2v_i[];
extern const gm_tmpl gm_tplnv6l3ecgreid;
extern const uint32_t gm_tplnv6l3ecgreid_i[];
extern const gm_tmpl_piece gm_tplnv6l3ecgreid_p[];
extern const gm_spec *const gm_tplnv6l3ecgreid_s[];
extern const gm_spec *const gm_tplo08f1kg3k97n_s[];
extern const gm_tmpl gm_tplo38nq02vgfo5;
extern const uint32_t gm_tplo38nq02vgfo5_i[];
extern const gm_tmpl_piece gm_tplo38nq02vgfo5_p[];
extern const gm_spec *const gm_tplo38nq02vgfo5_s[];
extern const gm_tmpl gm_tplo481o6n7og1g;
extern const uint32_t gm_tplo481o6n7og1g_i[];
extern const gm_tmpl_piece gm_tplo481o6n7og1g_p[];
extern const gm_spec *const gm_tplo481o6n7og1g_s[];
extern const gm_tmpl_piece gm_tplo5614u5649ka_p[];
extern const gm_spec *const gm_tploa995k06npbj_s[];
extern const gm_spec *const gm_tplod6iso1fh3co_s[];
extern const gm_tmpl_piece gm_tplodl7i2apj0bs_p[];
extern const uint32_t gm_tploik9nhlf98dm_i[];
extern const uint32_t gm_tplolnkad3lslng_i[];
extern const gm_tmpl_piece gm_tplolsc5tfmth66_p[];
extern const gm_spec *const gm_tplooqfb0umhrq0_s[];
extern const gm_spec *const gm_tplopmhgmch9jsj_s[];
extern const gm_spec *const gm_tploqolhbpuoj57_s[];
extern const gm_spec *const gm_tplp3l2s17nqpoi_s[];
extern const gm_tmpl gm_tplp3rnngb19vkd;
extern const uint32_t gm_tplp3rnngb19vkd_i[];
extern const gm_tmpl_piece gm_tplp3rnngb19vkd_p[];
extern const gm_spec *const gm_tplp3rnngb19vkd_s[];
extern const gm_tmpl gm_tplp5vf6lb9j092;
extern const uint32_t gm_tplp5vf6lb9j092_i[];
extern const gm_tmpl_piece gm_tplp5vf6lb9j092_p[];
extern const gm_spec *const gm_tplp5vf6lb9j092_s[];
extern const gm_tmpl gm_tplp7faum694g3u;
extern const uint32_t gm_tplp7faum694g3u_i[];
extern const gm_tmpl_piece gm_tplp7faum694g3u_p[];
extern const gm_spec *const gm_tplp7faum694g3u_s[];
extern const gm_tmpl gm_tplp7r8om0fn81o;
extern const uint32_t gm_tplp7r8om0fn81o_i[];
extern const gm_tmpl_piece gm_tplp7r8om0fn81o_p[];
extern const gm_spec *const gm_tplp7r8om0fn81o_s[];
extern const uint32_t gm_tplp81h2rbu9gd2_i[];
extern const gm_tmpl gm_tplp98fsht4k706;
extern const uint32_t gm_tplp98fsht4k706_i[];
extern const gm_tmpl_piece gm_tplp98fsht4k706_p[];
extern const gm_spec *const gm_tplp98fsht4k706_s[];
extern const gm_spec *const gm_tplpa2ap60lqeo8_s[];
extern const gm_spec *const gm_tplpav1vs8t9nu9_s[];
extern const uint32_t gm_tplpcqqtntqphus_i[];
extern const gm_tmpl_piece gm_tplpcqqtntqphus_p[];
extern const gm_spec *const gm_tplpcqqtntqphus_s[];
extern const gm_tmpl gm_tplpe5hifub5ms7;
extern const uint32_t gm_tplpe5hifub5ms7_i[];
extern const gm_tmpl_piece gm_tplpe5hifub5ms7_p[];
extern const gm_spec *const gm_tplpe5hifub5ms7_s[];
extern const gm_tmpl_piece gm_tplpehi2hdi7j7m_p[];
extern const gm_tmpl_piece gm_tplph8v0nbmofpg_p[];
extern const gm_tmpl_piece gm_tplpjjba8pqbhe2_p[];
extern const gm_spec *const gm_tplpog54do9oh2a_s[];
extern const uint32_t gm_tplpr87249imr2e_i[];
extern const gm_tmpl gm_tplptgaia3s19c9;
extern const uint32_t gm_tplptgaia3s19c9_i[];
extern const gm_tmpl_piece gm_tplptgaia3s19c9_p[];
extern const gm_spec *const gm_tplptgaia3s19c9_s[];
extern const gm_tmpl gm_tplpuv9c7er9lrc;
extern const uint32_t gm_tplpuv9c7er9lrc_i[];
extern const gm_tmpl_piece gm_tplpuv9c7er9lrc_p[];
extern const gm_spec *const gm_tplpuv9c7er9lrc_s[];
extern const gm_tmpl_piece gm_tplpvh6srii84sj_p[];
extern const gm_tmpl_piece gm_tplq3ra7ik9ej59_p[];
extern const uint32_t gm_tplq7f1db7of7bn_i[];
extern const gm_tmpl_piece gm_tplq7f1db7of7bn_p[];
extern const gm_tmpl gm_tplq7vstpm0lgda;
extern const uint32_t gm_tplq7vstpm0lgda_i[];
extern const gm_tmpl_piece gm_tplq7vstpm0lgda_p[];
extern const gm_spec *const gm_tplq7vstpm0lgda_s[];
extern const uint32_t gm_tplqc6j3ejcoft6_i[];
extern const gm_tmpl gm_tplqci9e677opav;
extern const uint32_t gm_tplqci9e677opav_i[];
extern const gm_tmpl_piece gm_tplqci9e677opav_p[];
extern const gm_spec *const gm_tplqci9e677opav_s[];
extern const gm_tmpl_piece gm_tplqfgvjo31nom3_p[];
extern const gm_spec *const gm_tplqg96fkttb2pf_s[];
extern const gm_tmpl_piece gm_tplqh3e2aojp71u_p[];
extern const gm_spec *const gm_tplqijsf4gm2gj7_s[];
extern const gm_spec *const gm_tplql7vfevun5ae_s[];
extern const gm_tmpl_piece gm_tplqrbhvccemc9k_p[];
extern const gm_tmpl gm_tplqt9e8rihgogv;
extern const uint32_t gm_tplqt9e8rihgogv_i[];
extern const gm_tmpl_piece gm_tplqt9e8rihgogv_p[];
extern const gm_spec *const gm_tplqt9e8rihgogv_s[];
extern const gm_spec *const gm_tplr1if0cs3oolt_s[];
extern const gm_tmpl gm_tplr1l6j6lijfer;
extern const uint32_t gm_tplr1l6j6lijfer_i[];
extern const gm_tmpl_piece gm_tplr1l6j6lijfer_p[];
extern const gm_spec *const gm_tplr1l6j6lijfer_s[];
extern const uint32_t gm_tplr35nagqnpmad_i[];
extern const gm_tmpl gm_tplr6gpvg4qprtn;
extern const uint32_t gm_tplr6gpvg4qprtn_i[];
extern const gm_tmpl_piece gm_tplr6gpvg4qprtn_p[];
extern const gm_spec *const gm_tplr6gpvg4qprtn_s[];
extern const gm_tmpl_piece gm_tplrfab517u4o97_p[];
extern const gm_spec *const gm_tplrfab517u4o97_s[];
extern const gm_tmpl_piece gm_tplrfnb607u5hvd_p[];
extern const gm_tmpl gm_tplrggmhh3aoo5s;
extern const uint32_t gm_tplrggmhh3aoo5s_i[];
extern const gm_tmpl_piece gm_tplrggmhh3aoo5s_p[];
extern const gm_spec *const gm_tplrggmhh3aoo5s_s[];
extern const gm_tmpl_piece gm_tplrmkc8hrdtbfh_p[];
extern const gm_tmpl gm_tplrnntb2r7ns40;
extern const uint32_t gm_tplrnntb2r7ns40_i[];
extern const gm_tmpl_piece gm_tplrnntb2r7ns40_p[];
extern const gm_spec *const gm_tplrnntb2r7ns40_s[];
extern const gm_tmpl gm_tplrpvalpqjvipe;
extern const uint32_t gm_tplrpvalpqjvipe_i[];
extern const gm_tmpl_piece gm_tplrpvalpqjvipe_p[];
extern const gm_spec *const gm_tplrpvalpqjvipe_s[];
extern const gm_spec *const gm_tplrq1qj3euarkk_s[];
extern const gm_tmpl_piece gm_tplrsdjn4cifhr9_p[];
extern const gm_spec *const gm_tplrsdjn4cifhr9_s[];
extern const uint32_t gm_tplrtgv8em132rl_i[];
extern const gm_spec *const gm_tplru5t7oahrjah_s[];
extern const gm_tmpl gm_tplrveq8m992ml7;
extern const uint32_t gm_tplrveq8m992ml7_i[];
extern const gm_tmpl_piece gm_tplrveq8m992ml7_p[];
extern const gm_spec *const gm_tplrveq8m992ml7_s[];
extern const uint32_t gm_tplrvl1hqu8hbkh_i[];
extern const uint32_t gm_tpls6cg1uub8gfo_i[];
extern const uint32_t gm_tpls6dj3unub5ff_i[];
extern const gm_spec *const gm_tpls6f1h1hgtqgb_s[];
extern const gm_tmpl_piece gm_tplsb0p88vlp4a0_p[];
extern const gm_tmpl_piece gm_tplseoa473k1gbu_p[];
extern const gm_tmpl gm_tplsj9mr6c7bq9f;
extern const uint32_t gm_tplsj9mr6c7bq9f_i[];
extern const gm_tmpl_piece gm_tplsj9mr6c7bq9f_p[];
extern const gm_spec *const gm_tplsj9mr6c7bq9f_s[];
extern const uint32_t gm_tplsl1s2bnhtmnn_i[];
extern const gm_tmpl gm_tplsnrba0kus10a;
extern const uint32_t gm_tplsnrba0kus10a_i[];
extern const gm_tmpl_piece gm_tplsnrba0kus10a_p[];
extern const gm_spec *const gm_tplsnrba0kus10a_s[];
extern const uint32_t gm_tplsns868vihk0u_i[];
extern const gm_tmpl gm_tplspgpn4qu6rd4;
extern const uint32_t gm_tplspgpn4qu6rd4_i[];
extern const gm_tmpl_piece gm_tplspgpn4qu6rd4_p[];
extern const gm_spec *const gm_tplspgpn4qu6rd4_s[];
extern const gm_tmpl gm_tplspitfnqc8il0;
extern const uint32_t gm_tplspitfnqc8il0_i[];
extern const gm_tmpl_piece gm_tplspitfnqc8il0_p[];
extern const gm_spec *const gm_tplspitfnqc8il0_s[];
extern const gm_tmpl gm_tplsprcf029gsqc;
extern const uint32_t gm_tplsprcf029gsqc_i[];
extern const gm_tmpl_piece gm_tplsprcf029gsqc_p[];
extern const gm_spec *const gm_tplsprcf029gsqc_s[];
extern const gm_tmpl gm_tplsrmv18emggok;
extern const uint32_t gm_tplsrmv18emggok_i[];
extern const gm_tmpl_piece gm_tplsrmv18emggok_p[];
extern const gm_spec *const gm_tplsrmv18emggok_s[];
extern const gm_tmpl gm_tplssaa10hmu9hg;
extern const uint32_t gm_tplssaa10hmu9hg_i[];
extern const gm_tmpl_piece gm_tplssaa10hmu9hg_p[];
extern const gm_spec *const gm_tplssaa10hmu9hg_s[];
extern const gm_spec *const gm_tplt1i3tc7bfdhf_s[];
extern const uint32_t gm_tplt2babpet96ij_i[];
extern const gm_tmpl_piece gm_tplt2f11tnnmi9m_p[];
extern const gm_tmpl gm_tplt5ks894658kl;
extern const uint32_t gm_tplt5ks894658kl_i[];
extern const gm_tmpl_piece gm_tplt5ks894658kl_p[];
extern const gm_spec *const gm_tplt5ks894658kl_s[];
extern const gm_spec *const gm_tplt9d80smn1kum_s[];
extern const gm_spec *const gm_tpltd6qpgnq21q3_s[];
extern const gm_spec *const gm_tpltfirffnkp263_s[];
extern const gm_tmpl gm_tplthg442mtbm34;
extern const uint32_t gm_tplthg442mtbm34_i[];
extern const gm_tmpl_piece gm_tplthg442mtbm34_p[];
extern const gm_spec *const gm_tplthg442mtbm34_s[];
extern const gm_spec *const gm_tplthkeg7jngn6q_s[];
extern const uint32_t gm_tpltj7umjd53udq_i[];
extern const uint32_t gm_tpltktipp7m43tk_i[];
extern const gm_tmpl gm_tpltlq1bga4cgul;
extern const uint32_t gm_tpltlq1bga4cgul_i[];
extern const gm_tmpl_piece gm_tpltlq1bga4cgul_p[];
extern const gm_spec *const gm_tpltlq1bga4cgul_s[];
extern const uint32_t gm_tpltm9r5n97je13_i[];
extern const gm_tmpl_piece gm_tpltpd3ap2ql1ip_p[];
extern const gm_spec *const gm_tpltpd3ap2ql1ip_s[];
extern const uint32_t gm_tpltur94fmrrcmk_i[];
extern const gm_tmpl_piece gm_tplu0h8mqm004jg_p[];
extern const uint32_t gm_tplu272587ugnvi_i[];
extern const gm_tmpl gm_tplu65cpe6nhlbb;
extern const uint32_t gm_tplu65cpe6nhlbb_i[];
extern const gm_tmpl_piece gm_tplu65cpe6nhlbb_p[];
extern const gm_spec *const gm_tplu65cpe6nhlbb_s[];
extern const gm_tmpl gm_tplu76evoc63de2;
extern const uint32_t gm_tplu76evoc63de2_i[];
extern const gm_tmpl_piece gm_tplu76evoc63de2_p[];
extern const gm_spec *const gm_tplu76evoc63de2_s[];
extern const gm_spec *const gm_tplu7gq2cm8aanh_s[];
extern const gm_spec *const gm_tplu7k4jvnnpqko_s[];
extern const uint32_t gm_tplu9669cm9mqja_i[];
extern const gm_tmpl gm_tplue2kdcikgcof;
extern const uint32_t gm_tplue2kdcikgcof_i[];
extern const gm_tmpl_piece gm_tplue2kdcikgcof_p[];
extern const gm_spec *const gm_tplue2kdcikgcof_s[];
extern const gm_tmpl_piece gm_tplue5m5sk8b446_p[];
extern const gm_spec *const gm_tpluf8termqcruk_s[];
extern const uint32_t gm_tplugrpoiqe5r59_i[];
extern const gm_tmpl gm_tpluguraohl9kn4;
extern const uint32_t gm_tpluguraohl9kn4_i[];
extern const gm_tmpl_piece gm_tpluguraohl9kn4_p[];
extern const gm_spec *const gm_tpluguraohl9kn4_s[];
extern const uint32_t gm_tplujib2v17rmil_i[];
extern const uint32_t gm_tplum1i7fq87rvg_i[];
extern const uint32_t gm_tplumuahjb5m8m8_i[];
extern const gm_spec *const gm_tplup0bf5d2eopf_s[];
extern const gm_tmpl gm_tplutqqv99j7af9;
extern const uint32_t gm_tplutqqv99j7af9_i[];
extern const gm_tmpl_piece gm_tplutqqv99j7af9_p[];
extern const gm_spec *const gm_tplutqqv99j7af9_s[];
extern const uint32_t gm_tpluuts50bm11md_i[];
extern const gm_spec *const gm_tpluuts50bm11md_s[];
extern const gm_tmpl_piece gm_tpluuvn3e79ch3o_p[];
extern const uint32_t gm_tpluvp47iqcj4uv_i[];
extern const gm_tmpl gm_tplv23k7silrvnp;
extern const uint32_t gm_tplv23k7silrvnp_i[];
extern const gm_tmpl_piece gm_tplv23k7silrvnp_p[];
extern const gm_spec *const gm_tplv23k7silrvnp_s[];
extern const uint32_t gm_tplv2usruqglqv9_i[];
extern const gm_tmpl_piece gm_tplv2usruqglqv9_p[];
extern const gm_tmpl gm_tplv8ckuk7p1s8m;
extern const uint32_t gm_tplv8ckuk7p1s8m_i[];
extern const gm_tmpl_piece gm_tplv8ckuk7p1s8m_p[];
extern const gm_spec *const gm_tplv8ckuk7p1s8m_s[];
extern const uint32_t gm_tplv8tr74mkc11s_i[];
extern const gm_spec *const gm_tplv9sqjp27m76e_s[];
extern const gm_spec *const gm_tplvbotf15ps5s5_s[];
extern const gm_tmpl_piece gm_tplvc9hnrt45n6d_p[];
extern const uint32_t gm_tplvdft4iatcp17_i[];
extern const gm_tmpl_piece gm_tplver5rcnpckae_p[];
extern const gm_tmpl_piece gm_tplvk1pmcp9tr4p_p[];
extern const gm_tmpl_piece gm_tplvqpq1chrhvno_p[];
extern const gm_tmpl_piece gm_tplvr86go2496c7_p[];
extern const gm_tmpl gm_tplvuahs93lrft8;
extern const uint32_t gm_tplvuahs93lrft8_i[];
extern const gm_tmpl_piece gm_tplvuahs93lrft8_p[];
extern const gm_spec *const gm_tplvuahs93lrft8_s[];
extern const uint32_t gm_tplvvtt1jk959m0_i[];
extern const gm_type gm_ty0lfe1s2pin;
extern const gm_field gm_ty0lfe1s2pin_f[];
extern const gm_variant gm_tyasplg81cl8_v[];
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_entt2ho(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_current_entt2ho F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_node *pn2 = gm_find(cx, 587034433);
    if (!pn2) gm_trap("no handler installed for effect `Alloc`", gm_srcq7ohh8h77bn7, 131, 26);
    gm_t3mf58gv9kf3n t3;
    t3 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn2->clauses[0])(pn2->env, pn2->hctx, pn2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dir_of_ho73hue(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_dir_of_ho73hue F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_th2lqbo77pvsc gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_f_parent_lk0iero((void *)&gm_l2, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
        gm_l1 = t4;
    } else {
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(0));
        gm_l1 = t5;
    }
    gm_b16_8 t6 = gm_l1;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_48j23nk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_48j23nk F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* p */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_for_body_rb4acgi *)((&F.h)->up))->l2);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 136, 9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_7vg4st5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_7vg4st5 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* g */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            gm_b16_8 t5 = gm_l1;
            gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l12));
            uint8_t t7 = (!gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
            if (t7) {
                void * t8 = (void *)((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l13);
                gm_b16_8 t9 = gm_l1;
                gm_b0_1 t10 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t8, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 100, 17);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_ur77iss(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_for_body_ur77iss F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        {
            memmove(((uint8_t *)&F.l1), ((uint8_t *)&F.l0), 56);
            void * t4 = (void *)((uint8_t *)&((struct gm_fr_open_dirs_9ud02ot *)((&F.h)->up))->l1);
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
            gm_b16_8 t6 = gm_f_dir_of_ho73hue((void *)NULL, cx, NULL, t5);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t4, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfpg6jsb3cfp6, 375, 5);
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
inline __attribute__((aligned(4))) void * gm_f_heap_alloc_3fj7sbi(void * a0, uint64_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_heap_alloc_3fj7sbi F;
    void * gm_l0; /* data */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l2;
    if ((t3) == 0 || ((t3) & ((t3) - 1)) != 0) gm_trap("allocation alignment is not a power of two", gm_srcf5u59b6eh8ac, 78, 65);
    void * t4 = gm_heap_alloc(t2, t3);
    void * t5 = t4;
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_heap_free_5m809t7(void * a0, void * a1, uint64_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_heap_free_5m809t7 F;
    void * gm_l0; /* data */
    void * gm_l1; /* p */
    uint64_t gm_l2; /* size */
    uint64_t gm_l3; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l1;
    uint64_t t3 = gm_l2;
    uint64_t t4 = gm_l3;
    gm_heap_free(t2, t3, t4, gm_srcf5u59b6eh8ac, 83, 5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void * gm_f_heap_remap_c8h22n9(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_heap_remap_c8h22n9 F;
    void * gm_l0; /* data */
    void * gm_l1; /* p */
    uint64_t gm_l2; /* old */
    uint64_t gm_l3; /* new */
    uint64_t gm_l4; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l1;
    uint64_t t3 = gm_l2;
    uint64_t t4 = gm_l3;
    uint64_t t5 = gm_l4;
    void * t6 = gm_heap_remap(t2, t3, t4, t5);
    void * t7 = t6;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_heap_resize_493jqcr(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_heap_resize_493jqcr F;
    void * gm_l0; /* data */
    void * gm_l1; /* p */
    uint64_t gm_l2; /* old */
    uint64_t gm_l3; /* new */
    uint64_t gm_l4; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 42u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    F.ret = ((uint8_t)0);
    goto gm_fret;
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
const char gm_src4o48ksu43djd[] = "compiler/load/target.gm";
const char gm_src5cfou479ljhn[] = "compiler/check/array_ctor.gm";
const char gm_src86hrpo8kpcjh[] = "compiler/native/licm.gm";
const char gm_src92rfidruvalq[] = "compiler/cgen/spec.gm";
const char gm_srcasnif7dmoivn[] = "compiler/native/cpu.gm";
const char gm_srcb2bqqsnukmrd[] = "compiler/check/dangling.gm";
const char gm_srcb3t5fii3khrp[] = "compiler/pkg/scaffold.gm";
const char gm_srcc24pnihhgkug[] = "<core>/slice.gm";
const char gm_srcdds6vrrht3m4[] = "lib/std/math/math.gm";
const char gm_srcgksioc7kn741[] = "compiler/tir/clone.gm";
const char gm_srch60fnu12bsq9[] = "compiler/native/sroa.gm";
const char gm_srchr4oir69c7p9[] = "compiler/native/emit_x64.gm";
const char gm_srcjrcmga748cdu[] = "compiler/interp/node.gm";
const char gm_srck89elqhmqqdc[] = "compiler/sema/vector.gm";
const char gm_srcp8o48ld4n4jq[] = "compiler/parse/types.gm";
const char gm_srcpit8mdn0781q[] = "compiler/interp/interp.gm";
const char gm_srcq1k9f0klj1q6[] = "compiler/sema/frame.gm";
const char gm_srcqod65l394oc8[] = "compiler/interp/intarith.gm";
const char gm_srcqtrdhljiapb8[] = "lib/std/io/io.gm";
const char gm_srcruugaa9g5kd5[] = "compiler/check/intrinsics.gm";
const char gm_srcstmd1b5da98l[] = "compiler/check/consts.gm";
const char gm_srct8vis9r8b4d9[] = "compiler/interp/vm_lir_inst.gm";
const char gm_srcv5ocddemulil[] = "lib/std/json/parse.gm";
const gm_c4tbnbi68ao_t gm_c4tbnbi68ao[1] __attribute__((aligned(8))) = {{(const void *)(gm_cn2c0dgg5e8), {4,0,0,0,0,0,0,0}, (const void *)(gm_ch5ml6cehoi), {7,0,0,0,0,0,0,0}, (const void *)(gm_c56m9jg65kg), {3,0,0,0,0,0,0,0}, (const void *)(gm_cmq9in3i5gq), {3,0,0,0,0,0,0,0}, (const void *)(gm_cfslp7hoejg), {3,0,0,0,0,0,0,0}, (const void *)(gm_cg5b54h69cm), {3,0,0,0,0,0,0,0}, (const void *)(gm_ctsgq16sumf), {3,0,0,0,0,0,0,0}, (const void *)(gm_c01amogfnq1), {3,0,0,0,0,0,0,0}, (const void *)(gm_c78tgi0epnk), {2,0,0,0,0,0,0,0}, (const void *)(gm_c19g30clc28), {5,0,0,0,0,0,0,0}, (const void *)(gm_c9gbtic0o97), {5,0,0,0,0,0,0,0}, (const void *)(gm_c7eeuhrqkm5), {6,0,0,0,0,0,0,0}, (const void *)(gm_cnupg9tkv4t), {4,0,0,0,0,0,0,0}, (const void *)(gm_cepccru8ka8), {6,0,0,0,0,0,0,0}, (const void *)(gm_cuk7s23am23), {4,0,0,0,0,0,0,0}, (const void *)(gm_c8a5rud5775), {3,0,0,0,0,0,0,0}, (const void *)(gm_cl9mf80irg3), {3,0,0,0,0,0,0,0}, (const void *)(gm_cvb3726geh8), {3,0,0,0,0,0,0,0}, (const void *)(gm_capvqjk6u1v), {2,0,0,0,0,0,0,0}, (const void *)(gm_c433keo1ggm), {5,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_16_t gm_cgsmfcq937e_16[1] __attribute__((aligned(8))) = {{(const void *)(gm_chcoqf48huj), {0,0,0,0,0,0,0,0}}};
const gm_ch3g3buh6cp_t gm_ch3g3buh6cp[1] __attribute__((aligned(8))) = {{(const void *)(gm_ckahn0ehf27), {0,0,0,0,0,0,0,0}}};
const gm_cka88d5t8lu_t gm_cka88d5t8lu[1] __attribute__((aligned(8))) = {{(const void *)(gm_cnlq7csqqrf), {0,0,0,0,0,0,0,0}}};
const gm_cl03rhutns3_t gm_cl03rhutns3[1] __attribute__((aligned(8))) = {{(const void *)(gm_ctpnchchr9h), {8,0,0,0,0,0,0,0}, (const void *)(gm_cu7epimqni2), {3,0,0,0,0,0,0,0}, (const void *)(gm_co0amvig9ac), {7,0,0,0,0,0,0,0}, (const void *)(gm_crthrtmpk9i), {2,0,0,0,0,0,0,0}, (const void *)(gm_coobb7mgu3c), {11,0,0,0,0,0,0,0}, (const void *)(gm_cjafjj2b83a), {2,0,0,0,0,0,0,0}, (const void *)(gm_cta94eldhtr), {24,0,0,0,0,0,0,0}}};
const gm_cojk58d4vkf_t gm_cojk58d4vkf[1] __attribute__((aligned(8))) = {{(const void *)(gm_c3r46h2npg4), {32,0,0,0,0,0,0,0}}};
const gm_k1reb3emj9h_t gm_k1reb3emj9h[1] __attribute__((aligned(8))) = {{(const void *)(gm_sppn2t3g9eo6g), {23,0,0,0,0,0,0,0,107,0,0,0,32,0,0,0}, (const void *)(gm_sumgmkmso5sgi), {7,0,0,0,0,0,0,0}}};
const gm_k1scni137cj_t gm_k1scni137cj[1] __attribute__((aligned(8))) = {{(const void *)(gm_sh2l5nl06vsci), {22,0,0,0,0,0,0,0,206,0,0,0,42,0,0,0}, (const void *)(gm_s72spi38glhvs), {9,0,0,0,0,0,0,0}}};
const gm_k4v9vhi2n29_t gm_k4v9vhi2n29[1] __attribute__((aligned(8))) = {{(const void *)(gm_shntnl6m6g3am), {26,0,0,0,0,0,0,0,63,1,0,0,10,0,0,0}, (const void *)(gm_sic6qqim15h1p), {14,0,0,0,0,0,0,0}}};
const gm_k5ulajp1jom_t gm_k5ulajp1jom[1] __attribute__((aligned(8))) = {{(const void *)(gm_s0dtioet3p4f6), {22,0,0,0,0,0,0,0,108,3,0,0,16,0,0,0}, (const void *)(gm_s4l8gsliehera), {16,0,0,0,0,0,0,0}}};
const gm_k79b62192ea_t gm_k79b62192ea[1] __attribute__((aligned(8))) = {{(const void *)(gm_ss0lfp5dp4qgs), {24,0,0,0,0,0,0,0,80,0,0,0,38,0,0,0}, (const void *)(gm_skvak5nkmd757), {4,0,0,0,0,0,0,0}}};
const gm_k8es5nuetm8_t gm_k8es5nuetm8[1] __attribute__((aligned(8))) = {{(const void *)(gm_sfpg6jsb3cfp6), {22,0,0,0,0,0,0,0,237,0,0,0,68,0,0,0}, (const void *)(gm_sj5ke3qalt8me), {8,0,0,0,0,0,0,0}}};
const gm_k8fruav5okp_t gm_k8fruav5okp[1] __attribute__((aligned(8))) = {{(const void *)(gm_sigoiei37ooh3), {23,0,0,0,0,0,0,0,93,0,0,0,13,0,0,0}, (const void *)(gm_sij5o3c83dah7), {10,0,0,0,0,0,0,0}}};
const gm_k8jj7v26652_t gm_k8jj7v26652[1] __attribute__((aligned(8))) = {{(const void *)(gm_skdgk7g9hikg0), {24,0,0,0,0,0,0,0,17,1,0,0,115,0,0,0}, (const void *)(gm_s2buj1uhvd9a3), {11,0,0,0,0,0,0,0}}};
const gm_k8u55k3h423_t gm_k8u55k3h423[1] __attribute__((aligned(8))) = {{(const void *)(gm_shb3q445ql7i6), {24,0,0,0,0,0,0,0,17,0,0,0,11,0,0,0}, (const void *)(gm_sb51su7k16jou), {12,0,0,0,0,0,0,0}}};
const gm_k9j32p9pcho_t gm_k9j32p9pcho[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp33bek143l58), {22,0,0,0,0,0,0,0,225,0,0,0,21,0,0,0}, (const void *)(gm_snv0i92n56sv0), {10,0,0,0,0,0,0,0}}};
const gm_k9t763nmkvm_t gm_k9t763nmkvm[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7svim2n95chf), {24,0,0,0,0,0,0,0,77,0,0,0,14,0,0,0}, (const void *)(gm_s92bsau1tocac), {11,0,0,0,0,0,0,0}}};
const gm_kaau0akm9gd_t gm_kaau0akm9gd[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,186,0,0,0,21,0,0,0}, (const void *)(gm_srucsf9466hv7), {4,0,0,0,0,0,0,0}}};
const gm_kanv0updc4e_t gm_kanv0updc4e[1] __attribute__((aligned(8))) = {{(const void *)(gm_soa5tg48qb85s), {21,0,0,0,0,0,0,0,21,1,0,0,14,0,0,0}, (const void *)(gm_sj7kfef17i9q2), {8,0,0,0,0,0,0,0}}};
const gm_kapes9g35cv_t gm_kapes9g35cv[1] __attribute__((aligned(8))) = {{(const void *)(gm_sejinh96g1530), {25,0,0,0,0,0,0,0,202,0,0,0,16,0,0,0}, (const void *)(gm_sog6ie61bmisu), {6,0,0,0,0,0,0,0}}};
const gm_kc7rsq95ghd_t gm_kc7rsq95ghd[1] __attribute__((aligned(8))) = {{(const void *)(gm_s234c3ipgrtdk), {22,0,0,0,0,0,0,0,8,0,0,0,13,0,0,0}, (const void *)(gm_s2896q8ilkoo5), {12,0,0,0,0,0,0,0}}};
const gm_kdmnkqtfldp_t gm_kdmnkqtfldp[1] __attribute__((aligned(8))) = {{(const void *)(gm_s2lvi3hi0vkjl), {29,0,0,0,0,0,0,0,117,2,0,0,36,0,0,0}, (const void *)(gm_soddt1qk53ki9), {7,0,0,0,0,0,0,0}}};
const gm_kdtei2fajat_t gm_kdtei2fajat[1] __attribute__((aligned(8))) = {{(const void *)(gm_s0s0aq2lhn254), {21,0,0,0,0,0,0,0,106,0,0,0,19,0,0,0}, (const void *)(gm_ssac51i2hapg3), {11,0,0,0,0,0,0,0}}};
const gm_keqkvqk13jo_t gm_keqkvqk13jo[1] __attribute__((aligned(8))) = {{(const void *)(gm_st8vis9r8b4d9), {30,0,0,0,0,0,0,0,70,3,0,0,29,0,0,0}, (const void *)(gm_scr08b2q68vji), {7,0,0,0,0,0,0,0}}};
const gm_kg0bpgb5ov5_t gm_kg0bpgb5ov5[1] __attribute__((aligned(8))) = {{(const void *)(gm_srorgjlg51brd), {25,0,0,0,0,0,0,0,19,2,0,0,18,0,0,0}, (const void *)(gm_sges6pnr4b3t3), {18,0,0,0,0,0,0,0}}};
const gm_kgt4bto0tmt_t gm_kgt4bto0tmt[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb9ccvcdlp6nm), {24,0,0,0,0,0,0,0,156,1,0,0,17,0,0,0}, (const void *)(gm_seuvbccnpe8q7), {8,0,0,0,0,0,0,0}}};
const gm_kh32t1gv3ed_t gm_kh32t1gv3ed[1] __attribute__((aligned(8))) = {{(const void *)(gm_s276s8986o4r3), {22,0,0,0,0,0,0,0,199,3,0,0,23,0,0,0}, (const void *)(gm_s4jmvuc273b30), {11,0,0,0,0,0,0,0}}};
const gm_khp5ombcao0_t gm_khp5ombcao0[1] __attribute__((aligned(8))) = {{(const void *)(gm_sicq0s9qknrke), {24,0,0,0,0,0,0,0,165,0,0,0,54,0,0,0}, (const void *)(gm_sr249jcbafdbm), {7,0,0,0,0,0,0,0}}};
const gm_ki4lich9lsn_t gm_ki4lich9lsn[1] __attribute__((aligned(8))) = {{(const void *)(gm_svksed7nkdegg), {24,0,0,0,0,0,0,0,137,0,0,0,29,0,0,0}, (const void *)(gm_sv732pptj1lih), {9,0,0,0,0,0,0,0}}};
const gm_kiiubtvdrqu_t gm_kiiubtvdrqu[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6unagr666v56), {21,0,0,0,0,0,0,0,62,2,0,0,15,0,0,0}, (const void *)(gm_s4jglh3q4fib8), {11,0,0,0,0,0,0,0}}};
const gm_kj0l2sa0a21_t gm_kj0l2sa0a21[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp0l171g2m7ho), {24,0,0,0,0,0,0,0,13,2,0,0,28,0,0,0}, (const void *)(gm_skiqr6ckq7kq3), {11,0,0,0,0,0,0,0}}};
const gm_kkauija9iev_t gm_kkauija9iev[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,136,0,0,0,15,0,0,0}, (const void *)(gm_s11md0m8iil36), {9,0,0,0,0,0,0,0}}};
const gm_kl08oprie5i_t gm_kl08oprie5i[1] __attribute__((aligned(8))) = {{(const void *)(gm_s786i8duem00q), {26,0,0,0,0,0,0,0,71,1,0,0,29,0,0,0}, (const void *)(gm_sg9102k54psou), {15,0,0,0,0,0,0,0}}};
const gm_km587c7vp87_t gm_km587c7vp87[1] __attribute__((aligned(8))) = {{(const void *)(gm_soa5tg48qb85s), {21,0,0,0,0,0,0,0,25,1,0,0,130,0,0,0}, (const void *)(gm_sj7kfef17i9q2), {8,0,0,0,0,0,0,0}}};
const gm_kmfdnu2ouj4_t gm_kmfdnu2ouj4[1] __attribute__((aligned(8))) = {{(const void *)(gm_sue4ionbe9lgh), {20,0,0,0,0,0,0,0,24,1,0,0,18,0,0,0}, (const void *)(gm_s1r58jmps9mcc), {6,0,0,0,0,0,0,0}}};
const gm_ko4lm8b7o6b_t gm_ko4lm8b7o6b[1] __attribute__((aligned(8))) = {{(const void *)(gm_s234c3ipgrtdk), {22,0,0,0,0,0,0,0,78,0,0,0,12,0,0,0}, (const void *)(gm_s9kh4fss59pii), {10,0,0,0,0,0,0,0}}};
const gm_koehblt2jl7_t gm_koehblt2jl7[1] __attribute__((aligned(8))) = {{(const void *)(gm_s8lmgjh8bsvgp), {25,0,0,0,0,0,0,0,169,1,0,0,49,0,0,0}, (const void *)(gm_sjmk41k41gtlj), {10,0,0,0,0,0,0,0}}};
const gm_kp338cjivec_t gm_kp338cjivec[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6d57grm686e3), {26,0,0,0,0,0,0,0,110,2,0,0,21,0,0,0}, (const void *)(gm_s3l29dojrpo6a), {11,0,0,0,0,0,0,0}}};
const gm_kpcg405k59t_t gm_kpcg405k59t[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6d57grm686e3), {26,0,0,0,0,0,0,0,49,2,0,0,42,0,0,0}, (const void *)(gm_s903nhsp8hiug), {13,0,0,0,0,0,0,0}}};
const gm_kpecu49r5m3_t gm_kpecu49r5m3[1] __attribute__((aligned(8))) = {{(const void *)(gm_soimgd0jo62fr), {27,0,0,0,0,0,0,0,65,1,0,0,93,0,0,0}, (const void *)(gm_srnn7fn5ngpbk), {16,0,0,0,0,0,0,0}}};
const gm_kppba70426l_t gm_kppba70426l[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,230,0,0,0,23,0,0,0}, (const void *)(gm_s38tls6kgrac3), {18,0,0,0,0,0,0,0}}};
const gm_kqhb3pdvd8o_t gm_kqhb3pdvd8o[1] __attribute__((aligned(8))) = {{(const void *)(gm_srorgjlg51brd), {25,0,0,0,0,0,0,0,13,2,0,0,22,0,0,0}, (const void *)(gm_sges6pnr4b3t3), {18,0,0,0,0,0,0,0}}};
const gm_kqrod09tec6_t gm_kqrod09tec6[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,188,1,0,0,23,0,0,0}, (const void *)(gm_sfh7t0gvf9bnt), {4,0,0,0,0,0,0,0}}};
const gm_krikhke02ie_t gm_krikhke02ie[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,72,7,0,0,15,0,0,0}, (const void *)(gm_sispshg9ka3u6), {8,0,0,0,0,0,0,0}}};
const gm_krj2g1q1tns_t gm_krj2g1q1tns[1] __attribute__((aligned(8))) = {{(const void *)(gm_s2u46tincrqmv), {24,0,0,0,0,0,0,0,86,0,0,0,5,0,0,0}, (const void *)(gm_sodg3e7aummvt), {7,0,0,0,0,0,0,0}}};
const gm_ktrpnmts6qh_t gm_ktrpnmts6qh[1] __attribute__((aligned(8))) = {{(const void *)(gm_sq7ohh8h77bn7), {25,0,0,0,0,0,0,0,67,1,0,0,5,0,0,0}, (const void *)(gm_scsl23nf1o7fu), {12,0,0,0,0,0,0,0}}};
const gm_kuok24in62e_t gm_kuok24in62e[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb7e7uf3pvdko), {25,0,0,0,0,0,0,0,70,0,0,0,18,0,0,0}, (const void *)(gm_stucn95m8hs6h), {8,0,0,0,0,0,0,0}}};
const gm_kv17k6a87tq_t gm_kv17k6a87tq[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6hq50r4rk7e6), {25,0,0,0,0,0,0,0,176,0,0,0,29,0,0,0}, (const void *)(gm_s1rpc945q7l9o), {14,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl086m1ajg247c_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl0c7sat2t7j6v_s[] = {NULL};
const gm_spec *const gm_tpl0fpifsdum8e8_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0ouup31b2m3a_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl0pva6pvhuq6i_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl0qtvff8tbmrk_s[] = {NULL};
const gm_spec *const gm_tpl0tr163o4bba1_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl1ab83ujsuesa_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl1c0b1s109fa4_s[] = {NULL, NULL};
const gm_spec *const gm_tpl1dirc8ldrsao_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl1lvejpvpq0qh_s[] = {NULL, NULL};
const gm_spec *const gm_tpl1pfe6dsac6dr_s[] = {NULL};
const gm_spec *const gm_tpl1q6o13b940dg_s[] = {NULL};
const gm_spec *const gm_tpl1uf3f46uq3oj_s[] = {NULL};
const gm_spec *const gm_tpl1vbgcviqausd_s[] = {NULL, NULL};
const gm_spec *const gm_tpl2a8tmpvk11vt_s[] = {&(gm_spec){32, 0, 0, 1, 0, 1, 0u, -1}, NULL};
const gm_spec *const gm_tpl33cj32n4e96e_s[] = {NULL};
const gm_spec *const gm_tpl33jf6q62dk07_s[] = {NULL};
const gm_spec *const gm_tpl3crcnfsq9afg_s[] = {NULL, NULL};
const gm_spec *const gm_tpl3lqpj3d2egtb_s[] = {NULL, NULL};
const gm_spec *const gm_tpl3tcah2c39gjk_s[] = {NULL};
const gm_spec *const gm_tpl48l20a2sm5r0_s[] = {NULL};
const gm_spec *const gm_tpl4clb07vpsm45_s[] = {NULL, NULL};
const gm_spec *const gm_tpl4eg9pptom3ij_s[] = {NULL, NULL};
const gm_spec *const gm_tpl4fsqp48pmnd1_s[] = {NULL};
const gm_spec *const gm_tpl4v50lsgojquh_s[] = {NULL, NULL};
const gm_spec *const gm_tpl65tpfh2uj3bg_s[] = {NULL};
const gm_spec *const gm_tpl6boglt2rkmh4_s[] = {NULL};
const gm_spec *const gm_tpl6hqg4qptvadc_s[] = {NULL};
const gm_spec *const gm_tpl7175jbhg181a_s[] = {NULL};
const gm_spec *const gm_tpl74mr52kbqst5_s[] = {NULL};
const gm_spec *const gm_tpl76mlv2nmth18_s[] = {NULL, NULL};
const gm_spec *const gm_tpl7ilj5n9objtq_s[] = {NULL};
const gm_spec *const gm_tpl7ufg84gs1lc7_s[] = {NULL, NULL};
const gm_spec *const gm_tpl7vtkjsp2pa8b_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl8urde81v7030_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl9900stiqclaj_s[] = {NULL};
const gm_spec *const gm_tpl9bim66fl3b37_s[] = {NULL, NULL};
const gm_spec *const gm_tpl9d1siq0c9pir_s[] = {&(gm_spec){32, 0, 0, 0, 0, 1, 0u, -1}};
const gm_spec *const gm_tpl9e18q8to9md2_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl9fn8oj7nnnsq_s[] = {NULL};
const gm_spec *const gm_tpl9fvss98clvrp_s[] = {NULL};
const gm_spec *const gm_tpl9va1ubk8bean_s[] = {NULL, NULL};
const gm_spec *const gm_tpl9vu8tqcv1d9s_s[] = {NULL, NULL};
const gm_spec *const gm_tpla40c8v3ugupi_s[] = {NULL};
const gm_spec *const gm_tpla67mmq1id2h3_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplae6k9mv0s1dm_s[] = {NULL, NULL};
const gm_spec *const gm_tplancpnb63qiq5_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplaos6tmpdtrie_s[] = {NULL, NULL};
const gm_spec *const gm_tplbm5ip0ejsndh_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplbulo51k20om4_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplc602b53sq3fq_s[] = {NULL};
const gm_spec *const gm_tplc809u7fr7kg6_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplc9e3pb6cfpe5_s[] = {NULL, NULL};
const gm_spec *const gm_tplcef5l6cvp5lt_s[] = {NULL, NULL};
const gm_spec *const gm_tplceqrbdtcd9p5_s[] = {NULL};
const gm_spec *const gm_tplcoet0p57pg4s_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplcouqld11oeil_s[] = {NULL};
const gm_spec *const gm_tplcre592qvlrqu_s[] = {NULL, NULL};
const gm_spec *const gm_tpld2oe6ri57dvm_s[] = {NULL};
const gm_spec *const gm_tplde4760b0jcjn_s[] = {NULL, NULL};
const gm_spec *const gm_tpldrlq7uo0cbrm_s[] = {NULL};
const gm_spec *const gm_tplduhq10oq213m_s[] = {NULL};
const gm_spec *const gm_tple7msnncsq0hr_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplei9v853i04sp_s[] = {NULL, NULL};
const gm_spec *const gm_tplekdseqnnupsj_s[] = {NULL, NULL};
const gm_spec *const gm_tplellk9btkq1f2_s[] = {NULL, NULL};
const gm_spec *const gm_tplemb9urr8jmq6_s[] = {NULL, NULL};
const gm_spec *const gm_tples1m1m9iv6b0_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplevafblg3gmq9_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplf5ru0la4s49h_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplfe6giveqr9e1_s[] = {NULL};
const gm_spec *const gm_tplfft5kohcphn8_s[] = {NULL, NULL};
const gm_spec *const gm_tplfsk62pc25cdb_s[] = {NULL};
const gm_spec *const gm_tplg21ilonldhva_s[] = {NULL, NULL};
const gm_spec *const gm_tplg4k0uitmfhf0_s[] = {NULL, NULL};
const gm_spec *const gm_tplgja2nber62dc_s[] = {NULL};
const gm_spec *const gm_tplgnobkmf75b9i_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplgt6vkfjdh8cd_s[] = {NULL};
const gm_spec *const gm_tplgvbr3vejj74c_s[] = {NULL, NULL};
const gm_spec *const gm_tplhatoh83mi4is_s[] = {NULL};
const gm_spec *const gm_tplhksbien67lqe_s[] = {NULL};
const gm_spec *const gm_tplho1kg74nlm64_s[] = {NULL};
const gm_spec *const gm_tpli1qpa76dm073_s[] = {NULL};
const gm_spec *const gm_tpli9uflldtkfq3_s[] = {NULL, NULL};
const gm_spec *const gm_tplin004j5gtkru_s[] = {NULL};
const gm_spec *const gm_tplk13976gpibvh_s[] = {NULL};
const gm_spec *const gm_tplkk98947i5b3i_s[] = {NULL, NULL};
const gm_spec *const gm_tplkm7hvhnk1mpd_s[] = {NULL};
const gm_spec *const gm_tplktj7cco9lq40_s[] = {NULL, NULL};
const gm_spec *const gm_tpll9g0ell7ocpk_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpllak8uc09ui7v_s[] = {NULL, NULL};
const gm_spec *const gm_tpllmk6lj8ru3s2_s[] = {NULL};
const gm_spec *const gm_tplmaqqdmni75bf_s[] = {NULL, NULL};
const gm_spec *const gm_tplmjmservvuqtp_s[] = {NULL, NULL};
const gm_spec *const gm_tplmkgblgbo7imb_s[] = {NULL};
const gm_spec *const gm_tplmoo8v17lb0ql_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplmtg92v4cesud_s[] = {NULL};
const gm_spec *const gm_tplmurfi7rvdamc_s[] = {NULL};
const gm_spec *const gm_tplnbsaptme3355_s[] = {NULL};
const gm_spec *const gm_tplngsd5kcuu6fv_s[] = {NULL};
const gm_spec *const gm_tplnr9pmjldkl35_s[] = {NULL, NULL};
const gm_spec *const gm_tplo08f1kg3k97n_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tploa995k06npbj_s[] = {NULL, NULL};
const gm_spec *const gm_tplod6iso1fh3co_s[] = {NULL, NULL};
const gm_spec *const gm_tplooqfb0umhrq0_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplopmhgmch9jsj_s[] = {NULL};
const gm_spec *const gm_tploqolhbpuoj57_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplp3l2s17nqpoi_s[] = {NULL};
const gm_spec *const gm_tplp7faum694g3u_s[] = {NULL, NULL};
const gm_spec *const gm_tplpa2ap60lqeo8_s[] = {NULL, NULL};
const gm_spec *const gm_tplpav1vs8t9nu9_s[] = {NULL};
const gm_spec *const gm_tplpcqqtntqphus_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplpog54do9oh2a_s[] = {NULL, NULL};
const gm_spec *const gm_tplqci9e677opav_s[] = {NULL};
const gm_spec *const gm_tplqg96fkttb2pf_s[] = {NULL};
const gm_spec *const gm_tplqijsf4gm2gj7_s[] = {NULL, NULL};
const gm_spec *const gm_tplql7vfevun5ae_s[] = {NULL};
const gm_spec *const gm_tplr1if0cs3oolt_s[] = {NULL};
const gm_spec *const gm_tplrfab517u4o97_s[] = {NULL};
const gm_spec *const gm_tplrq1qj3euarkk_s[] = {NULL};
const gm_spec *const gm_tplrsdjn4cifhr9_s[] = {NULL};
const gm_spec *const gm_tplru5t7oahrjah_s[] = {NULL};
const gm_spec *const gm_tpls6f1h1hgtqgb_s[] = {NULL};
const gm_spec *const gm_tplspitfnqc8il0_s[] = {NULL};
const gm_spec *const gm_tplt1i3tc7bfdhf_s[] = {NULL, NULL};
const gm_spec *const gm_tplt9d80smn1kum_s[] = {NULL};
const gm_spec *const gm_tpltd6qpgnq21q3_s[] = {NULL};
const gm_spec *const gm_tpltfirffnkp263_s[] = {NULL, NULL};
const gm_spec *const gm_tplthkeg7jngn6q_s[] = {NULL};
const gm_spec *const gm_tpltpd3ap2ql1ip_s[] = {NULL, NULL};
const gm_spec *const gm_tplu7gq2cm8aanh_s[] = {NULL};
const gm_spec *const gm_tplu7k4jvnnpqko_s[] = {NULL};
const gm_spec *const gm_tpluf8termqcruk_s[] = {NULL};
const gm_spec *const gm_tplup0bf5d2eopf_s[] = {NULL};
const gm_spec *const gm_tpluuts50bm11md_s[] = {NULL};
const gm_spec *const gm_tplv9sqjp27m76e_s[] = {NULL, NULL};
const gm_spec *const gm_tplvbotf15ps5s5_s[] = {NULL};
const gm_tmpl gm_tpl00cra9g0k45s = {2u, gm_tpl00cra9g0k45s_p, gm_tpl00cra9g0k45s_i, gm_tpl00cra9g0k45s_s};
const gm_tmpl gm_tpl02lckpq8ae01 = {2u, gm_tpl02lckpq8ae01_p, gm_tpl02lckpq8ae01_i, gm_tpl02lckpq8ae01_s};
const gm_tmpl gm_tpl0aluqdlmv333 = {2u, gm_tpl0aluqdlmv333_p, gm_tpl0aluqdlmv333_i, gm_tpl0aluqdlmv333_s};
const gm_tmpl gm_tpl0emlhhlpmv0s = {2u, gm_tpl0emlhhlpmv0s_p, gm_tpl0emlhhlpmv0s_i, gm_tpl0emlhhlpmv0s_s};
const gm_tmpl gm_tpl0eumfheo3vtt = {1u, gm_tpl0eumfheo3vtt_p, gm_tpl0eumfheo3vtt_i, gm_tpl0eumfheo3vtt_s};
const gm_tmpl gm_tpl0i84pimg5s48 = {9u, gm_tpl0i84pimg5s48_p, gm_tpl0i84pimg5s48_i, gm_tpl0i84pimg5s48_s};
const gm_tmpl gm_tpl0p9msdiklpek = {3u, gm_tpl0p9msdiklpek_p, gm_tpl0p9msdiklpek_i, gm_tpl0p9msdiklpek_s};
const gm_tmpl gm_tpl0v0dinrpdv6d = {1u, gm_tpl0v0dinrpdv6d_p, gm_tpl0v0dinrpdv6d_i, gm_tpl0v0dinrpdv6d_s};
const gm_tmpl gm_tpl1bh0s5ll1m9j = {1u, gm_tpl1bh0s5ll1m9j_p, gm_tpl1bh0s5ll1m9j_i, gm_tpl1bh0s5ll1m9j_s};
const gm_tmpl gm_tpl1irt5kietk82 = {5u, gm_tpl1irt5kietk82_p, gm_tpl1irt5kietk82_i, gm_tpl1irt5kietk82_s};
const gm_tmpl gm_tpl23tf2r4e24qa = {5u, gm_tpl23tf2r4e24qa_p, gm_tpl23tf2r4e24qa_i, gm_tpl23tf2r4e24qa_s};
const gm_tmpl gm_tpl2jsq89buriv9 = {1u, gm_tpl2jsq89buriv9_p, gm_tpl2jsq89buriv9_i, gm_tpl2jsq89buriv9_s};
const gm_tmpl gm_tpl313mu5t4735i = {1u, gm_tpl313mu5t4735i_p, gm_tpl313mu5t4735i_i, gm_tpl313mu5t4735i_s};
const gm_tmpl gm_tpl37tn8qet01om = {3u, gm_tpl37tn8qet01om_p, gm_tpl37tn8qet01om_i, gm_tpl37tn8qet01om_s};
const gm_tmpl gm_tpl40m4ah8dc3ae = {1u, gm_tpl40m4ah8dc3ae_p, gm_tpl40m4ah8dc3ae_i, gm_tpl40m4ah8dc3ae_s};
const gm_tmpl gm_tpl43224j8old0s = {1u, gm_tpl43224j8old0s_p, gm_tpl43224j8old0s_i, gm_tpl43224j8old0s_s};
const gm_tmpl gm_tpl4agldel7o6b2 = {8u, gm_tpl4agldel7o6b2_p, gm_tpl4agldel7o6b2_i, gm_tpl4agldel7o6b2_s};
const gm_tmpl gm_tpl4cbbis3gd1k3 = {2u, gm_tpl4cbbis3gd1k3_p, gm_tpl4cbbis3gd1k3_i, gm_tpl4cbbis3gd1k3_s};
const gm_tmpl gm_tpl4clb07vpsm45 = {2u, gm_tpl4clb07vpsm45_p, gm_tpl4clb07vpsm45_i, gm_tpl4clb07vpsm45_s};
const gm_tmpl gm_tpl4l75up1u8gpg = {5u, gm_tpl4l75up1u8gpg_p, gm_tpl4l75up1u8gpg_i, gm_tpl4l75up1u8gpg_s};
const gm_tmpl gm_tpl4u6a7su34sch = {1u, gm_tpl4u6a7su34sch_p, gm_tpl4u6a7su34sch_i, gm_tpl4u6a7su34sch_s};
const gm_tmpl gm_tpl4v50lsgojquh = {2u, gm_tpl4v50lsgojquh_p, gm_tpl4v50lsgojquh_i, gm_tpl4v50lsgojquh_s};
const gm_tmpl gm_tpl57885m6mq8et = {1u, gm_tpl57885m6mq8et_p, gm_tpl57885m6mq8et_i, gm_tpl57885m6mq8et_s};
const gm_tmpl gm_tpl57cbaklhraah = {2u, gm_tpl57cbaklhraah_p, gm_tpl57cbaklhraah_i, gm_tpl57cbaklhraah_s};
const gm_tmpl gm_tpl5j4ccpkfjf0e = {1u, gm_tpl5j4ccpkfjf0e_p, gm_tpl5j4ccpkfjf0e_i, gm_tpl5j4ccpkfjf0e_s};
const gm_tmpl gm_tpl5jb9rn2u95g6 = {2u, gm_tpl5jb9rn2u95g6_p, gm_tpl5jb9rn2u95g6_i, gm_tpl5jb9rn2u95g6_s};
const gm_tmpl gm_tpl5o8dcpa0ctot = {2u, gm_tpl5o8dcpa0ctot_p, gm_tpl5o8dcpa0ctot_i, gm_tpl5o8dcpa0ctot_s};
const gm_tmpl gm_tpl5q9oi9aqgs43 = {1u, gm_tpl5q9oi9aqgs43_p, gm_tpl5q9oi9aqgs43_i, gm_tpl5q9oi9aqgs43_s};
const gm_tmpl gm_tpl5qm9nkkj1gjg = {2u, gm_tpl5qm9nkkj1gjg_p, gm_tpl5qm9nkkj1gjg_i, gm_tpl5qm9nkkj1gjg_s};
const gm_tmpl gm_tpl60i3afd6fgrq = {1u, gm_tpl60i3afd6fgrq_p, gm_tpl60i3afd6fgrq_i, gm_tpl60i3afd6fgrq_s};
const gm_tmpl gm_tpl6d7dqphpmhs7 = {3u, gm_tpl6d7dqphpmhs7_p, gm_tpl6d7dqphpmhs7_i, gm_tpl6d7dqphpmhs7_s};
const gm_tmpl gm_tpl6ilgcn878l74 = {2u, gm_tpl6ilgcn878l74_p, gm_tpl6ilgcn878l74_i, gm_tpl6ilgcn878l74_s};
const gm_tmpl gm_tpl6sma3t7grktc = {1u, gm_tpl6sma3t7grktc_p, gm_tpl6sma3t7grktc_i, gm_tpl6sma3t7grktc_s};
const gm_tmpl gm_tpl7ilj5n9objtq = {1u, gm_tpl7ilj5n9objtq_p, gm_tpl7ilj5n9objtq_i, gm_tpl7ilj5n9objtq_s};
const gm_tmpl gm_tpl7sqjangpsngf = {6u, gm_tpl7sqjangpsngf_p, gm_tpl7sqjangpsngf_i, gm_tpl7sqjangpsngf_s};
const gm_tmpl gm_tpl8nqn0hncnfd4 = {2u, gm_tpl8nqn0hncnfd4_p, gm_tpl8nqn0hncnfd4_i, gm_tpl8nqn0hncnfd4_s};
const gm_tmpl gm_tpl8oih2eq1r49d = {2u, gm_tpl8oih2eq1r49d_p, gm_tpl8oih2eq1r49d_i, gm_tpl8oih2eq1r49d_s};
const gm_tmpl gm_tpl9q5j6bisf2fa = {4u, gm_tpl9q5j6bisf2fa_p, gm_tpl9q5j6bisf2fa_i, gm_tpl9q5j6bisf2fa_s};
const gm_tmpl gm_tpl9ufa4j1b7kal = {2u, gm_tpl9ufa4j1b7kal_p, gm_tpl9ufa4j1b7kal_i, gm_tpl9ufa4j1b7kal_s};
const gm_tmpl gm_tpl9va1ubk8bean = {2u, gm_tpl9va1ubk8bean_p, gm_tpl9va1ubk8bean_i, gm_tpl9va1ubk8bean_s};
const gm_tmpl gm_tpla0a5a633lqve = {1u, gm_tpla0a5a633lqve_p, gm_tpla0a5a633lqve_i, gm_tpla0a5a633lqve_s};
const gm_tmpl gm_tpla6sajpp07b9l = {1u, gm_tpla6sajpp07b9l_p, gm_tpla6sajpp07b9l_i, gm_tpla6sajpp07b9l_s};
const gm_tmpl gm_tplastf5j9ge45b = {1u, gm_tplastf5j9ge45b_p, gm_tplastf5j9ge45b_i, gm_tplastf5j9ge45b_s};
const gm_tmpl gm_tplb043ibme104j = {7u, gm_tplb043ibme104j_p, gm_tplb043ibme104j_i, gm_tplb043ibme104j_s};
const gm_tmpl gm_tplb2s3lfi50rhi = {2u, gm_tplb2s3lfi50rhi_p, gm_tplb2s3lfi50rhi_i, gm_tplb2s3lfi50rhi_s};
const gm_tmpl gm_tplbathm90qd36n = {2u, gm_tplbathm90qd36n_p, gm_tplbathm90qd36n_i, gm_tplbathm90qd36n_s};
const gm_tmpl gm_tplbj4npuroda3f = {3u, gm_tplbj4npuroda3f_p, gm_tplbj4npuroda3f_i, gm_tplbj4npuroda3f_s};
const gm_tmpl gm_tplbpcqejou2sao = {3u, gm_tplbpcqejou2sao_p, gm_tplbpcqejou2sao_i, gm_tplbpcqejou2sao_s};
const gm_tmpl gm_tplbr5d1kr4l84u = {1u, gm_tplbr5d1kr4l84u_p, gm_tplbr5d1kr4l84u_i, gm_tplbr5d1kr4l84u_s};
const gm_tmpl gm_tplbtqgdimqhkr1 = {2u, gm_tplbtqgdimqhkr1_p, gm_tplbtqgdimqhkr1_i, gm_tplbtqgdimqhkr1_s};
const gm_tmpl gm_tplcic56vj3l629 = {1u, gm_tplcic56vj3l629_p, gm_tplcic56vj3l629_i, gm_tplcic56vj3l629_s};
const gm_tmpl gm_tplckqdtjm5kt6s = {1u, gm_tplckqdtjm5kt6s_p, gm_tplckqdtjm5kt6s_i, gm_tplckqdtjm5kt6s_s};
const gm_tmpl gm_tplcodktjps2a5r = {2u, gm_tplcodktjps2a5r_p, gm_tplcodktjps2a5r_i, gm_tplcodktjps2a5r_s};
const gm_tmpl gm_tplcq107msa8ktd = {1u, gm_tplcq107msa8ktd_p, gm_tplcq107msa8ktd_i, gm_tplcq107msa8ktd_s};
const gm_tmpl gm_tplcs33nfcb37s3 = {2u, gm_tplcs33nfcb37s3_p, gm_tplcs33nfcb37s3_i, gm_tplcs33nfcb37s3_s};
const gm_tmpl gm_tplcseelhcfsg75 = {2u, gm_tplcseelhcfsg75_p, gm_tplcseelhcfsg75_i, gm_tplcseelhcfsg75_s};
const gm_tmpl gm_tpld0t14m1fld0p = {3u, gm_tpld0t14m1fld0p_p, gm_tpld0t14m1fld0p_i, gm_tpld0t14m1fld0p_s};
const gm_tmpl gm_tpld1hhk0kef14l = {1u, gm_tpld1hhk0kef14l_p, gm_tpld1hhk0kef14l_i, gm_tpld1hhk0kef14l_s};
const gm_tmpl gm_tpld7d7u7to2a7u = {1u, gm_tpld7d7u7to2a7u_p, gm_tpld7d7u7to2a7u_i, gm_tpld7d7u7to2a7u_s};
const gm_tmpl gm_tpldff5gvnhne6f = {3u, gm_tpldff5gvnhne6f_p, gm_tpldff5gvnhne6f_i, gm_tpldff5gvnhne6f_s};
const gm_tmpl gm_tpldhof7u5v5b2c = {1u, gm_tpldhof7u5v5b2c_p, gm_tpldhof7u5v5b2c_i, gm_tpldhof7u5v5b2c_s};
const gm_tmpl gm_tpldiue2fuur0b4 = {2u, gm_tpldiue2fuur0b4_p, gm_tpldiue2fuur0b4_i, gm_tpldiue2fuur0b4_s};
const gm_tmpl gm_tpldqconulnsb88 = {3u, gm_tpldqconulnsb88_p, gm_tpldqconulnsb88_i, gm_tpldqconulnsb88_s};
const gm_tmpl gm_tpldueenbh2sgd4 = {2u, gm_tpldueenbh2sgd4_p, gm_tpldueenbh2sgd4_i, gm_tpldueenbh2sgd4_s};
const gm_tmpl gm_tple7ukme0qchh6 = {1u, gm_tple7ukme0qchh6_p, gm_tple7ukme0qchh6_i, gm_tple7ukme0qchh6_s};
const gm_tmpl gm_tplej21mtlj140h = {2u, gm_tplej21mtlj140h_p, gm_tplej21mtlj140h_i, gm_tplej21mtlj140h_s};
const gm_tmpl gm_tplejlojqust5va = {2u, gm_tplejlojqust5va_p, gm_tplejlojqust5va_i, gm_tplejlojqust5va_s};
const gm_tmpl gm_tplellk9btkq1f2 = {2u, gm_tplellk9btkq1f2_p, gm_tplellk9btkq1f2_i, gm_tplellk9btkq1f2_s};
const gm_tmpl gm_tpleoabj1u2rb54 = {1u, gm_tpleoabj1u2rb54_p, gm_tpleoabj1u2rb54_i, gm_tpleoabj1u2rb54_s};
const gm_tmpl gm_tplf28d52hmmd2n = {1u, gm_tplf28d52hmmd2n_p, gm_tplf28d52hmmd2n_i, gm_tplf28d52hmmd2n_s};
const gm_tmpl gm_tplf48rihumtlpr = {3u, gm_tplf48rihumtlpr_p, gm_tplf48rihumtlpr_i, gm_tplf48rihumtlpr_s};
const gm_tmpl gm_tplf5ru0la4s49h = {4u, gm_tplf5ru0la4s49h_p, gm_tplf5ru0la4s49h_i, gm_tplf5ru0la4s49h_s};
const gm_tmpl gm_tplf8er2klne616 = {1u, gm_tplf8er2klne616_p, gm_tplf8er2klne616_i, gm_tplf8er2klne616_s};
const gm_tmpl gm_tplf9434bnahqi1 = {1u, gm_tplf9434bnahqi1_p, gm_tplf9434bnahqi1_i, gm_tplf9434bnahqi1_s};
const gm_tmpl gm_tplfbtlvu2isf2h = {2u, gm_tplfbtlvu2isf2h_p, gm_tplfbtlvu2isf2h_i, gm_tplfbtlvu2isf2h_s};
const gm_tmpl gm_tplff72i6ku4gld = {2u, gm_tplff72i6ku4gld_p, gm_tplff72i6ku4gld_i, gm_tplff72i6ku4gld_s};
const gm_tmpl gm_tplfj93s0hv9u0k = {5u, gm_tplfj93s0hv9u0k_p, gm_tplfj93s0hv9u0k_i, gm_tplfj93s0hv9u0k_s};
const gm_tmpl gm_tplftchh41b473r = {8u, gm_tplftchh41b473r_p, gm_tplftchh41b473r_i, gm_tplftchh41b473r_s};
const gm_tmpl gm_tplfvv1qe6os0le = {1u, gm_tplfvv1qe6os0le_p, gm_tplfvv1qe6os0le_i, gm_tplfvv1qe6os0le_s};
const gm_tmpl gm_tplg2qlrjk1sunc = {1u, gm_tplg2qlrjk1sunc_p, gm_tplg2qlrjk1sunc_i, gm_tplg2qlrjk1sunc_s};
const gm_tmpl gm_tplg33trjjbevq2 = {1u, gm_tplg33trjjbevq2_p, gm_tplg33trjjbevq2_i, gm_tplg33trjjbevq2_s};
const gm_tmpl gm_tplgavllsav46n0 = {1u, gm_tplgavllsav46n0_p, gm_tplgavllsav46n0_i, gm_tplgavllsav46n0_s};
const gm_tmpl gm_tplhdl77lh496h8 = {1u, gm_tplhdl77lh496h8_p, gm_tplhdl77lh496h8_i, gm_tplhdl77lh496h8_s};
const gm_tmpl gm_tplhtbs9350pjmq = {3u, gm_tplhtbs9350pjmq_p, gm_tplhtbs9350pjmq_i, gm_tplhtbs9350pjmq_s};
const gm_tmpl gm_tpli7f4oqov8ksb = {9u, gm_tpli7f4oqov8ksb_p, gm_tpli7f4oqov8ksb_i, gm_tpli7f4oqov8ksb_s};
const gm_tmpl gm_tpligbj3kvvunpr = {1u, gm_tpligbj3kvvunpr_p, gm_tpligbj3kvvunpr_i, gm_tpligbj3kvvunpr_s};
const gm_tmpl gm_tplj0vaqlfn7orc = {2u, gm_tplj0vaqlfn7orc_p, gm_tplj0vaqlfn7orc_i, gm_tplj0vaqlfn7orc_s};
const gm_tmpl gm_tplj3vfuklvht3e = {2u, gm_tplj3vfuklvht3e_p, gm_tplj3vfuklvht3e_i, gm_tplj3vfuklvht3e_s};
const gm_tmpl gm_tplj59nljfnis09 = {3u, gm_tplj59nljfnis09_p, gm_tplj59nljfnis09_i, gm_tplj59nljfnis09_s};
const gm_tmpl gm_tplj6bgc315nev3 = {1u, gm_tplj6bgc315nev3_p, gm_tplj6bgc315nev3_i, gm_tplj6bgc315nev3_s};
const gm_tmpl gm_tplj7j0vuugbh2u = {2u, gm_tplj7j0vuugbh2u_p, gm_tplj7j0vuugbh2u_i, gm_tplj7j0vuugbh2u_s};
const gm_tmpl gm_tpljolucd3polp5 = {1u, gm_tpljolucd3polp5_p, gm_tpljolucd3polp5_i, gm_tpljolucd3polp5_s};
const gm_tmpl gm_tplk1dctbs79mmk = {3u, gm_tplk1dctbs79mmk_p, gm_tplk1dctbs79mmk_i, gm_tplk1dctbs79mmk_s};
const gm_tmpl gm_tplkh4k0ikfsmp6 = {1u, gm_tplkh4k0ikfsmp6_p, gm_tplkh4k0ikfsmp6_i, gm_tplkh4k0ikfsmp6_s};
const gm_tmpl gm_tplkjc1g73er3ub = {1u, gm_tplkjc1g73er3ub_p, gm_tplkjc1g73er3ub_i, gm_tplkjc1g73er3ub_s};
const gm_tmpl gm_tplknfbq49i74sp = {2u, gm_tplknfbq49i74sp_p, gm_tplknfbq49i74sp_i, gm_tplknfbq49i74sp_s};
const gm_tmpl gm_tplkokmqjs81d4g = {2u, gm_tplkokmqjs81d4g_p, gm_tplkokmqjs81d4g_i, gm_tplkokmqjs81d4g_s};
const gm_tmpl gm_tplkr4062p8a8bi = {3u, gm_tplkr4062p8a8bi_p, gm_tplkr4062p8a8bi_i, gm_tplkr4062p8a8bi_s};
const gm_tmpl gm_tpll487d6t52m4g = {1u, gm_tpll487d6t52m4g_p, gm_tpll487d6t52m4g_i, gm_tpll487d6t52m4g_s};
const gm_tmpl gm_tpll4f2ihchoe9c = {2u, gm_tpll4f2ihchoe9c_p, gm_tpll4f2ihchoe9c_i, gm_tpll4f2ihchoe9c_s};
const gm_tmpl gm_tpll6ilme09pr0p = {1u, gm_tpll6ilme09pr0p_p, gm_tpll6ilme09pr0p_i, gm_tpll6ilme09pr0p_s};
const gm_tmpl gm_tpllikrj1hgkvih = {1u, gm_tpllikrj1hgkvih_p, gm_tpllikrj1hgkvih_i, gm_tpllikrj1hgkvih_s};
const gm_tmpl gm_tpllqboe50ngs7g = {1u, gm_tpllqboe50ngs7g_p, gm_tpllqboe50ngs7g_i, gm_tpllqboe50ngs7g_s};
const gm_tmpl gm_tplls606vhvqojp = {1u, gm_tplls606vhvqojp_p, gm_tplls606vhvqojp_i, gm_tplls606vhvqojp_s};
const gm_tmpl gm_tplm9t4pej720h2 = {3u, gm_tplm9t4pej720h2_p, gm_tplm9t4pej720h2_i, gm_tplm9t4pej720h2_s};
const gm_tmpl gm_tplmnat7396cfm2 = {4u, gm_tplmnat7396cfm2_p, gm_tplmnat7396cfm2_i, gm_tplmnat7396cfm2_s};
const gm_tmpl gm_tplmt4a97qd5cta = {2u, gm_tplmt4a97qd5cta_p, gm_tplmt4a97qd5cta_i, gm_tplmt4a97qd5cta_s};
const gm_tmpl gm_tplnc4en2s3t0da = {3u, gm_tplnc4en2s3t0da_p, gm_tplnc4en2s3t0da_i, gm_tplnc4en2s3t0da_s};
const gm_tmpl gm_tplnnlu3i25296k = {1u, gm_tplnnlu3i25296k_p, gm_tplnnlu3i25296k_i, gm_tplnnlu3i25296k_s};
const gm_tmpl gm_tplnqsd884dfb2a = {2u, gm_tplnqsd884dfb2a_p, gm_tplnqsd884dfb2a_i, gm_tplnqsd884dfb2a_s};
const gm_tmpl gm_tplnrs6u0h2oc92 = {1u, gm_tplnrs6u0h2oc92_p, gm_tplnrs6u0h2oc92_i, gm_tplnrs6u0h2oc92_s};
const gm_tmpl gm_tplnv6l3ecgreid = {2u, gm_tplnv6l3ecgreid_p, gm_tplnv6l3ecgreid_i, gm_tplnv6l3ecgreid_s};
const gm_tmpl gm_tplo38nq02vgfo5 = {1u, gm_tplo38nq02vgfo5_p, gm_tplo38nq02vgfo5_i, gm_tplo38nq02vgfo5_s};
const gm_tmpl gm_tplo481o6n7og1g = {3u, gm_tplo481o6n7og1g_p, gm_tplo481o6n7og1g_i, gm_tplo481o6n7og1g_s};
const gm_tmpl gm_tplp3rnngb19vkd = {1u, gm_tplp3rnngb19vkd_p, gm_tplp3rnngb19vkd_i, gm_tplp3rnngb19vkd_s};
const gm_tmpl gm_tplp5vf6lb9j092 = {2u, gm_tplp5vf6lb9j092_p, gm_tplp5vf6lb9j092_i, gm_tplp5vf6lb9j092_s};
const gm_tmpl gm_tplp7faum694g3u = {2u, gm_tplp7faum694g3u_p, gm_tplp7faum694g3u_i, gm_tplp7faum694g3u_s};
const gm_tmpl gm_tplp7r8om0fn81o = {1u, gm_tplp7r8om0fn81o_p, gm_tplp7r8om0fn81o_i, gm_tplp7r8om0fn81o_s};
const gm_tmpl gm_tplp98fsht4k706 = {1u, gm_tplp98fsht4k706_p, gm_tplp98fsht4k706_i, gm_tplp98fsht4k706_s};
const gm_tmpl gm_tplpe5hifub5ms7 = {3u, gm_tplpe5hifub5ms7_p, gm_tplpe5hifub5ms7_i, gm_tplpe5hifub5ms7_s};
const gm_tmpl gm_tplptgaia3s19c9 = {1u, gm_tplptgaia3s19c9_p, gm_tplptgaia3s19c9_i, gm_tplptgaia3s19c9_s};
const gm_tmpl gm_tplpuv9c7er9lrc = {2u, gm_tplpuv9c7er9lrc_p, gm_tplpuv9c7er9lrc_i, gm_tplpuv9c7er9lrc_s};
const gm_tmpl gm_tplq7vstpm0lgda = {3u, gm_tplq7vstpm0lgda_p, gm_tplq7vstpm0lgda_i, gm_tplq7vstpm0lgda_s};
const gm_tmpl gm_tplqci9e677opav = {1u, gm_tplqci9e677opav_p, gm_tplqci9e677opav_i, gm_tplqci9e677opav_s};
const gm_tmpl gm_tplqt9e8rihgogv = {2u, gm_tplqt9e8rihgogv_p, gm_tplqt9e8rihgogv_i, gm_tplqt9e8rihgogv_s};
const gm_tmpl gm_tplr1l6j6lijfer = {2u, gm_tplr1l6j6lijfer_p, gm_tplr1l6j6lijfer_i, gm_tplr1l6j6lijfer_s};
const gm_tmpl gm_tplr6gpvg4qprtn = {1u, gm_tplr6gpvg4qprtn_p, gm_tplr6gpvg4qprtn_i, gm_tplr6gpvg4qprtn_s};
const gm_tmpl gm_tplrggmhh3aoo5s = {2u, gm_tplrggmhh3aoo5s_p, gm_tplrggmhh3aoo5s_i, gm_tplrggmhh3aoo5s_s};
const gm_tmpl gm_tplrnntb2r7ns40 = {1u, gm_tplrnntb2r7ns40_p, gm_tplrnntb2r7ns40_i, gm_tplrnntb2r7ns40_s};
const gm_tmpl gm_tplrpvalpqjvipe = {2u, gm_tplrpvalpqjvipe_p, gm_tplrpvalpqjvipe_i, gm_tplrpvalpqjvipe_s};
const gm_tmpl gm_tplrveq8m992ml7 = {2u, gm_tplrveq8m992ml7_p, gm_tplrveq8m992ml7_i, gm_tplrveq8m992ml7_s};
const gm_tmpl gm_tplsj9mr6c7bq9f = {2u, gm_tplsj9mr6c7bq9f_p, gm_tplsj9mr6c7bq9f_i, gm_tplsj9mr6c7bq9f_s};
const gm_tmpl gm_tplsnrba0kus10a = {3u, gm_tplsnrba0kus10a_p, gm_tplsnrba0kus10a_i, gm_tplsnrba0kus10a_s};
const gm_tmpl gm_tplspgpn4qu6rd4 = {1u, gm_tplspgpn4qu6rd4_p, gm_tplspgpn4qu6rd4_i, gm_tplspgpn4qu6rd4_s};
const gm_tmpl gm_tplspitfnqc8il0 = {1u, gm_tplspitfnqc8il0_p, gm_tplspitfnqc8il0_i, gm_tplspitfnqc8il0_s};
const gm_tmpl gm_tplsprcf029gsqc = {2u, gm_tplsprcf029gsqc_p, gm_tplsprcf029gsqc_i, gm_tplsprcf029gsqc_s};
const gm_tmpl gm_tplsrmv18emggok = {4u, gm_tplsrmv18emggok_p, gm_tplsrmv18emggok_i, gm_tplsrmv18emggok_s};
const gm_tmpl gm_tplssaa10hmu9hg = {4u, gm_tplssaa10hmu9hg_p, gm_tplssaa10hmu9hg_i, gm_tplssaa10hmu9hg_s};
const gm_tmpl gm_tplt5ks894658kl = {1u, gm_tplt5ks894658kl_p, gm_tplt5ks894658kl_i, gm_tplt5ks894658kl_s};
const gm_tmpl gm_tplthg442mtbm34 = {2u, gm_tplthg442mtbm34_p, gm_tplthg442mtbm34_i, gm_tplthg442mtbm34_s};
const gm_tmpl gm_tpltlq1bga4cgul = {6u, gm_tpltlq1bga4cgul_p, gm_tpltlq1bga4cgul_i, gm_tpltlq1bga4cgul_s};
const gm_tmpl gm_tplu65cpe6nhlbb = {1u, gm_tplu65cpe6nhlbb_p, gm_tplu65cpe6nhlbb_i, gm_tplu65cpe6nhlbb_s};
const gm_tmpl gm_tplu76evoc63de2 = {2u, gm_tplu76evoc63de2_p, gm_tplu76evoc63de2_i, gm_tplu76evoc63de2_s};
const gm_tmpl gm_tplue2kdcikgcof = {4u, gm_tplue2kdcikgcof_p, gm_tplue2kdcikgcof_i, gm_tplue2kdcikgcof_s};
const gm_tmpl gm_tpluguraohl9kn4 = {2u, gm_tpluguraohl9kn4_p, gm_tpluguraohl9kn4_i, gm_tpluguraohl9kn4_s};
const gm_tmpl gm_tplutqqv99j7af9 = {2u, gm_tplutqqv99j7af9_p, gm_tplutqqv99j7af9_i, gm_tplutqqv99j7af9_s};
const gm_tmpl gm_tplv23k7silrvnp = {1u, gm_tplv23k7silrvnp_p, gm_tplv23k7silrvnp_i, gm_tplv23k7silrvnp_s};
const gm_tmpl gm_tplv8ckuk7p1s8m = {2u, gm_tplv8ckuk7p1s8m_p, gm_tplv8ckuk7p1s8m_i, gm_tplv8ckuk7p1s8m_s};
const gm_tmpl gm_tplvuahs93lrft8 = {2u, gm_tplvuahs93lrft8_p, gm_tplvuahs93lrft8_i, gm_tplvuahs93lrft8_s};
const gm_tmpl_piece gm_tpl06vq09a1bq44_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_se08n5d1gngu7, 4}, {gm_smc854k364mj6, 20}, {gm_ssr6vk8erbj18, 12}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl0f11vet24cfp_p[] = {{gm_sj9krj49k3580, 9}, {gm_sko4cgkdijve3, 56}};
const gm_tmpl_piece gm_tpl0qtvff8tbmrk_p[] = {{gm_stmsadvf54k73, 2}, {gm_sig2nnitvlrl8, 139}};
const gm_tmpl_piece gm_tpl0rhldcdavmcg_p[] = {{gm_sr3et5tffndla, 27}, {gm_sqdfr4k3vea5p, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl0s5pedus6lo1_p[] = {{gm_sinascreuruqm, 30}, {gm_s0m0qaokk51g0, 3}, {gm_sqjlosotosjfp, 17}};
const gm_tmpl_piece gm_tpl0tljhf3n7k2p_p[] = {{gm_smovt8m5cpa13, 6}, {gm_sg5gdnrith2i6, 2}, {gm_s1nvbb638rr96, 7}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl14b6qietv6bm_p[] = {{gm_s4oil3epcv041, 2}, {gm_sdpo2hjlq8e9b, 30}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl1na3pd9egd42_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sh43ha2gokssk, 17}, {gm_so9iri5sgtvgk, 7}, {gm_sl3q52ep6aa53, 1}, {gm_skf7p5rvjvl7f, 26}};
const gm_tmpl_piece gm_tpl1uf3f46uq3oj_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s41h7dv6tes4i, 56}};
const gm_tmpl_piece gm_tpl2a7pmi7aq67m_p[] = {{gm_ss9d6rvgfqq53, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl2dia2gbnfh9l_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl2fb8qlpeqlet_p[] = {{gm_sskv7tavvjk2l, 22}, {gm_spni6j7splqto, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl2gebin91ghlu_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_spp0mb1aidgi1, 12}, {gm_smddipuf83u9j, 2}};
const gm_tmpl_piece gm_tpl352s0p85j412_p[] = {{gm_s4qg9pu9r16jq, 6}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl37q9cimrglbm_p[] = {{gm_sq7k03hesnac1, 29}, {gm_sf0p9o7g7fr6l, 6}, {gm_sg398rgmck67b, 3}};
const gm_tmpl_piece gm_tpl3gep2a57gf23_p[] = {{gm_s3gqldvcud6t6, 16}, {gm_stbtfovn5dhm4, 4}, {gm_sscekt5vbls0f, 17}, {gm_sgukm1evmrjal, 3}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl3mqfas2fo4ue_p[] = {{gm_stmsadvf54k73, 2}, {gm_s675qdc57vqo0, 48}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl40m4ah8dc3ae_p[] = {{gm_snh0sl2cdagdn, 12}, {gm_s0johk446liuj, 27}};
const gm_tmpl_piece gm_tpl4agldel7o6b2_p[] = {{gm_sj39blr73eth2, 20}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sqtdrs7a8a9fj, 4}, {gm_sjdmecn43mg7g, 4}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl4bj6lgqq92ev_p[] = {{gm_sf42bd5sk6816, 25}, {gm_sg5gdnrith2i6, 2}, {gm_s2ha7brjf2gmp, 6}};
const gm_tmpl_piece gm_tpl4lt7abhi3ej4_p[] = {{gm_sfjc41f66fqb2, 9}, {gm_s05336tfii06a, 17}};
const gm_tmpl_piece gm_tpl4u6a7su34sch_p[] = {{gm_s5u1jd4mc0941, 31}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl51u3ki3ilqou_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_s2u7e0bju5qb8, 27}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl52qe1v3f7tr8_p[] = {{gm_s8nqtbn86t1qf, 15}, {gm_se04n7tgfgnvh, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5b7905cihaqk_p[] = {{gm_svthrqc59hf0v, 20}, {gm_s0ajsem4h8nft, 57}};
const gm_tmpl_piece gm_tpl65tpfh2uj3bg_p[] = {{gm_s4lmdtjb9rnah, 69}, {gm_seo41mk3n3ro5, 12}};
const gm_tmpl_piece gm_tpl6a59mrfvoo09_p[] = {{gm_sfmm1kh41nanh, 14}, {gm_shfckrpors679, 48}};
const gm_tmpl_piece gm_tpl6e64glr8mpiv_p[] = {{gm_som0q53jqvjh3, 4}, {gm_s3p0rbs9hc3lg, 1}, {gm_sao4mumvadoct, 3}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tpl6mra39d4fo2s_p[] = {{gm_siamquc19uikr, 1}, {gm_sifiecpi6vdsm, 10}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl6tu8f1h1mg85_p[] = {{gm_sn2t7jm5mf8pm, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl713oonjl3hb2_p[] = {{gm_sjmhgc2b6rnks, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl72mtfkpkabvi_p[] = {{gm_sbfrljd432t1u, 17}, {gm_sdrh772m6ss0c, 5}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl74dmth5ruhtv_p[] = {{gm_s42pvrkgmckub, 57}, {gm_sdd3tgfm6qqms, 21}};
const gm_tmpl_piece gm_tpl7o4acs2tt6pp_p[] = {{gm_stkm2m8f3okk8, 17}, {gm_s03itq0fotubb, 13}};
const gm_tmpl_piece gm_tpl81nunf5qvo6u_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sg3dnv3iaqhkk, 7}};
const gm_tmpl_piece gm_tpl83abvjjf3qd1_p[] = {{gm_somhu4vltiil1, 3}, {gm_shi7nidbc64qf, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl8s6ujt4ukpnr_p[] = {{gm_sd4acv3sskto5, 25}, {gm_s0l23cihh74d7, 23}};
const gm_tmpl_piece gm_tpl8ssnfo686ogd_p[] = {{gm_siamquc19uikr, 1}, {gm_svsiu4jgdp97c, 11}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl8un0qv11eeom_p[] = {{gm_sh08f8dq9lenu, 40}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl8un84v07fkn8_p[] = {{gm_sve2u8a7eapjo, 17}, {gm_sno069vrt5g9q, 3}, {gm_sj3latd2s2af2, 4}};
const gm_tmpl_piece gm_tpl9jrfnomsrfk1_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s3hg5go4uihat, 51}, {gm_svbftsm94r0bv, 6}};
const gm_tmpl_piece gm_tpl9sifsarv7t06_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_shmpls8n0g8h9, 3}};
const gm_tmpl_piece gm_tpla0dc0a9b9i8b_p[] = {{gm_stqiimqtsnd8d, 8}, {gm_s5m9qimbv7e8k, 2}};
const gm_tmpl_piece gm_tplacb81m1n6g9e_p[] = {{gm_s8becutukvgrh, 16}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplad75mid9f0qe_p[] = {{gm_sgurqv8kb2rs7, 31}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplaggdk85jgg2m_p[] = {{gm_s3t2d4i4t34ct, 73}, {gm_sp7cdd0n91vli, 7}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplancpnb63qiq5_p[] = {{gm_sksh6i7obnq40, 7}, {gm_sv8s0ogr3iflj, 7}, {gm_stqvtvp1hc371, 11}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplastf5j9ge45b_p[] = {{gm_stco696vp9tto, 13}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplc2ir650ohv3d_p[] = {{gm_srvgp776ipjtg, 29}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplc90dj04km0n5_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s6q7rsv30u3ma, 33}, {gm_shv2qb39iqelf, 30}};
const gm_tmpl_piece gm_tplcddb08maq348_p[] = {{gm_s9dh9d8gs6a16, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplcvnbkkkji94u_p[] = {{gm_stmsadvf54k73, 2}, {gm_sddnsndqgnosl, 30}, {gm_s1p5ld7i8mkfu, 9}};
const gm_tmpl_piece gm_tpldfm52le63mtn_p[] = {{gm_semhbv8seph85, 20}, {gm_srv4dcfccuset, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpldi9jj8a80irn_p[] = {{gm_ss4tls6jr9q3m, 9}, {gm_sveg1mb15s1b2, 17}};
const gm_tmpl_piece gm_tpldj14c3jgvlnb_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sbc7a60c47o3n, 18}, {gm_scr60nbumsj2h, 24}, {gm_sl3q52ep6aa53, 1}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpldjbe17jhbkpg_p[] = {{gm_sl3q52ep6aa53, 1}, {gm_sfi2ha42r1nr2, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tple6jpca094i2j_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sao4mumvadoct, 3}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplee1qkrn1cq16_p[] = {{gm_sq2nq633vln39, 17}, {gm_sm45hr1ii6g4s, 27}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplekdseqnnupsj_p[] = {{gm_s81ppjm26jd5s, 147}, {gm_s7jj9572hd242, 5}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplenbiibap8tk7_p[] = {{gm_scl6o9c83k1ou, 22}, {gm_sg5gdnrith2i6, 2}, {gm_s91vt5u8rghg3, 2}};
const gm_tmpl_piece gm_tplep2l66hmuvrc_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s7vsso7k8tg8d, 24}, {gm_sp7cdd0n91vli, 7}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplfkugp8hqqhvu_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_srp5cji88najc, 9}, {gm_s93ft79mfnlvp, 9}, {gm_s1tfd03l0gv6e, 13}};
const gm_tmpl_piece gm_tplfrm74l83ht8l_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sp02qqgucmpt7, 2}, {gm_s9ol82jrvi3ma, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplg21rd4as3ph6_p[] = {{gm_sdu3h28udk8s9, 12}, {gm_s1bpuqd44lur7, 6}, {gm_sg5gdnrith2i6, 2}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tplgeqcgpvi6n7p_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sn3tcnrle7f4r, 3}};
const gm_tmpl_piece gm_tplgv981r1ornoo_p[] = {{gm_scl23lh8vt0j3, 14}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplhi0fd9nctd4b_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sbkdsdb6p9kk7, 3}, {gm_smo8ffg4jq2d6, 44}};
const gm_tmpl_piece gm_tpli9foo8ib8qrk_p[] = {{gm_slgu49nv3o8e7, 11}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplim7pg0q4u4tg_p[] = {{gm_slpd42s8rcbm0, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpliqi7pna59a9o_p[] = {{gm_sevf8q26aov70, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplit8jkrg5bt3p_p[] = {{gm_so9fi6r28770a, 2}, {gm_sba60r64q4l0i, 30}};
const gm_tmpl_piece gm_tplj2qf541fmi6f_p[] = {{gm_sq95m8isfa7vd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpljc7kqi31f4d2_p[] = {{gm_s2j8t1jqamft8, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpljlq7g92vhf83_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_s948vtbtkq957, 31}};
const gm_tmpl_piece gm_tplk1bfcgi2onam_p[] = {{gm_scu9777ipe83b, 27}, {gm_sco2cuc9ab3nm, 19}};
const gm_tmpl_piece gm_tplk4i636uhvi9m_p[] = {{gm_sasea0sobfkrs, 7}, {gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_smooaouqmm8dj, 1}, {gm_sg5e6vqb8nie3, 17}, {gm_sdhelph0q09tv, 4}};
const gm_tmpl_piece gm_tplkhlcq331nni9_p[] = {{gm_snh2jpqenu534, 16}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpll6udkhd3c609_p[] = {{gm_sq94kuvk30n36, 5}, {gm_sbvutvpa8pe3d, 2}};
const gm_tmpl_piece gm_tplld0dt78h0tum_p[] = {{gm_suifusi0pb6s0, 11}, {gm_s542rn9shphg8, 15}};
const gm_tmpl_piece gm_tpllikrj1hgkvih_p[] = {{gm_s27jprdv4pn6e, 9}, {gm_sep8ve6ec8tv7, 23}};
const gm_tmpl_piece gm_tpllp788bsiqs1r_p[] = {{gm_s3jllttnltak3, 25}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplm1fuloaqnfv4_p[] = {{gm_slqq08j0fro21, 30}, {gm_s41bap0m04tt9, 11}, {gm_svgk3n4sk1uat, 8}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplm2m182mt5ljj_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s10qn2lc8ck56, 77}};
const gm_tmpl_piece gm_tplm6eva47f6qld_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s0ekdv2e29auo, 57}};
const gm_tmpl_piece gm_tplmm8hld32929h_p[] = {{gm_so4acijgbtr2b, 33}, {gm_sso4tmqr8gin2, 19}, {gm_sj1gcl0qo4i9p, 6}};
const gm_tmpl_piece gm_tplmo1fik79j6ea_p[] = {{gm_s03c24qg7i06q, 12}, {gm_sti61120eur38, 58}};
const gm_tmpl_piece gm_tplmr9p697ovoo7_p[] = {{gm_s15c9j2vv1d2a, 38}, {gm_so70siafe1e7a, 12}, {gm_s0b795193rvs2, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpln4t06vgusdj4_p[] = {{gm_s5ekjpc01hg0v, 5}, {gm_sj5ha5gvjvdal, 26}, {gm_sggk1pnih9f2m, 22}, {gm_smjno80261835, 13}};
const gm_tmpl_piece gm_tpln92q8vfbc4aq_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sech7am46drki, 15}};
const gm_tmpl_piece gm_tplnkb386hrc6va_p[] = {{gm_soh8b8t1v3pmj, 55}, {gm_sneh1858d1bko, 19}, {gm_s5aj93skvhpnl, 16}, {gm_ssnsddtjt3gpa, 34}};
const gm_tmpl_piece gm_tplo38nq02vgfo5_p[] = {{gm_snbrjpgiqf592, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplo5614u5649ka_p[] = {{gm_siamquc19uikr, 1}, {gm_sao4mumvadoct, 3}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplodl7i2apj0bs_p[] = {{gm_s1f440st4mnkp, 1}, {gm_sm5be4659ulci, 1}};
const gm_tmpl_piece gm_tplolsc5tfmth66_p[] = {{gm_so9fi6r28770a, 2}, {gm_svhavo13qha5k, 3}, {gm_spgfhj218uj9k, 7}, {gm_s1utcdes4r8ku, 6}, {gm_s1mc2427h3p1h, 8}};
const gm_tmpl_piece gm_tplpcqqtntqphus_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_svkdb6kaja59r, 6}, {gm_so514oj5nbhcu, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplpehi2hdi7j7m_p[] = {{gm_siamquc19uikr, 1}, {gm_sodq6lf7v3uc2, 10}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplph8v0nbmofpg_p[] = {{gm_smovt8m5cpa13, 6}, {gm_sosa5l0k6d34c, 14}, {gm_s0m0qaokk51g0, 3}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplpjjba8pqbhe2_p[] = {{gm_sf8bp31mrq32l, 18}, {gm_snukl6jqep6jf, 3}, {gm_snukl6jqep6jf, 3}, {gm_snukl6jqep6jf, 3}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplpvh6srii84sj_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s0ibfi39mcc7n, 8}};
const gm_tmpl_piece gm_tplq3ra7ik9ej59_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_sibmp9mck7osv, 12}};
const gm_tmpl_piece gm_tplq7f1db7of7bn_p[] = {{gm_s37fd9b6cijks, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplqfgvjo31nom3_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_st3ja0nqi37bv, 1}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplqh3e2aojp71u_p[] = {{gm_s7ifc1fku673p, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplqrbhvccemc9k_p[] = {{gm_ski66jdm8e243, 8}, {gm_se7oqjo2sonp9, 8}};
const gm_tmpl_piece gm_tplqt9e8rihgogv_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s1asl1e1tvb0k, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplrfab517u4o97_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sqlorrkumh3an, 22}};
const gm_tmpl_piece gm_tplrfnb607u5hvd_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s2urait735ofq, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplrmkc8hrdtbfh_p[] = {{gm_s9npjns7bnqaj, 18}, {gm_sf1f5se9222sg, 34}};
const gm_tmpl_piece gm_tplrsdjn4cifhr9_p[] = {{gm_s6pe06l7iops0, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplsb0p88vlp4a0_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_slle0r1j7r7r5, 21}, {gm_stdn30j733cgu, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplseoa473k1gbu_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s8r46csif2nbi, 3}};
const gm_tmpl_piece gm_tplsprcf029gsqc_p[] = {{gm_sd4ofobg476gr, 12}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplt2f11tnnmi9m_p[] = {{gm_sohov54q15uqf, 23}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpltpd3ap2ql1ip_p[] = {{gm_sovtt6julbcd8, 11}, {gm_seor1k5gntiuc, 51}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplu0h8mqm004jg_p[] = {{gm_srkvn420e4huu, 25}, {gm_sb3o36rmuvj28, 55}};
const gm_tmpl_piece gm_tplue5m5sk8b446_p[] = {{gm_spv8m2lsihcg7, 15}, {gm_sao4mumvadoct, 3}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpluuvn3e79ch3o_p[] = {{gm_sprjap6m25asa, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplv2usruqglqv9_p[] = {{gm_sat505mlqphna, 25}, {gm_sqdfr4k3vea5p, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplvc9hnrt45n6d_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_shrlc4g1vtjsu, 46}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplver5rcnpckae_p[] = {{gm_sgpbh21omcikf, 40}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplvk1pmcp9tr4p_p[] = {{gm_s23n3pek53qm1, 23}, {gm_s3q858hngo0ho, 38}};
const gm_tmpl_piece gm_tplvqpq1chrhvno_p[] = {{gm_svl0gta90bsdr, 48}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplvr86go2496c7_p[] = {{gm_s2umangg4hn1g, 14}, {gm_s65mpkcbhj822, 96}};
const gm_type gm_ty0lfe1s2pin = {.size = 8, .align = 4, .kind = GM_K_TUPLE, .named = true, .nfields = 2, .fields = gm_ty0lfe1s2pin_f};
const gm_type gm_ty0lfe1s2pin;
const gm_variant gm_tyasplg81cl8_v[] = {{"Sqrt", 0, NULL}, {"Trunc", 1, NULL}, {"Round", 2, NULL}, {"Floor", 3, NULL}, {"Ceil", 4, NULL}, {"Sat", 5, NULL}};
const uint32_t gm_tpl005eoei82778_i[] = {0u};
const uint32_t gm_tpl0emlhhlpmv0s_i[] = {0u, 1u};
const uint32_t gm_tpl0ke3r8fiia4r_i[] = {0u};
const uint32_t gm_tpl0l1eib2605up_i[] = {0u};
const uint32_t gm_tpl0qtvff8tbmrk_i[] = {0u};
const uint32_t gm_tpl1063t2ivhtlr_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl16petnrgdcd0_i[] = {0u};
const uint32_t gm_tpl17v0tkf1pke1_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl1a3usdkusvtq_i[] = {0u, 1u};
const uint32_t gm_tpl1c419vqpem2n_i[] = {0u, 1u};
const uint32_t gm_tpl1dirc8ldrsao_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl1m8i6hjdkujp_i[] = {0u, 1u};
const uint32_t gm_tpl1oodsdaf08oj_i[] = {0u, 1u};
const uint32_t gm_tpl21lvst2ss96k_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl233lm3m83499_i[] = {0u};
const uint32_t gm_tpl2qal2i0dmdum_i[] = {0u};
const uint32_t gm_tpl31lgghh3mal3_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl33em4maossan_i[] = {0u};
const uint32_t gm_tpl386j11hdkrib_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl3m6tjsa4flq8_i[] = {0u};
const uint32_t gm_tpl3ssq6hkk3qrj_i[] = {0u};
const uint32_t gm_tpl3vfd4n54b4lf_i[] = {0u};
const uint32_t gm_tpl4476c5bksft1_i[] = {0u, 1u};
const uint32_t gm_tpl44lhnt293q4f_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpl461nvut9qmgp_i[] = {0u};
const uint32_t gm_tpl4id1qqro5ieq_i[] = {0u};
const uint32_t gm_tpl4qnmv5o1ceod_i[] = {0u};
const uint32_t gm_tpl4t11fkqh738f_i[] = {0u, 1u};
const uint32_t gm_tpl4v50lsgojquh_i[] = {0u, 1u};
const uint32_t gm_tpl59s4m8f706c9_i[] = {0u, 1u};
const uint32_t gm_tpl5i8vi7ph4hfi_i[] = {0u, 1u};
const uint32_t gm_tpl5q4rr3nd9637_i[] = {0u};
const uint32_t gm_tpl5uqj3jbiq5f0_i[] = {0u};
const uint32_t gm_tpl6vbod7vja73l_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl713oonjl3hb2_i[] = {0u};
const uint32_t gm_tpl73dfrd33duqe_i[] = {0u};
const uint32_t gm_tpl75h0vbo3vani_i[] = {0u};
const uint32_t gm_tpl7dh44jmr11le_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpl7e5tr64a0u6e_i[] = {0u};
const uint32_t gm_tpl84h7350ko1q9_i[] = {0u};
const uint32_t gm_tpl8eifhruu514e_i[] = {0u};
const uint32_t gm_tpl953juq2iaklp_i[] = {0u, 1u};
const uint32_t gm_tpl9gmvk2gm4l5h_i[] = {0u};
const uint32_t gm_tpl9l9rgf8juo7o_i[] = {0u, 1u};
const uint32_t gm_tpl9uslg4i3oo2s_i[] = {0u};
const uint32_t gm_tpl9v7lb7n4a602_i[] = {0u, 1u};
const uint32_t gm_tpla93ou7df923g_i[] = {0u, 1u, 2u};
const uint32_t gm_tplae28pp9b49u1_i[] = {0u};
const uint32_t gm_tplaemahh05v026_i[] = {0u};
const uint32_t gm_tplaggdk85jgg2m_i[] = {0u, 1u};
const uint32_t gm_tplbm5ip0ejsndh_i[] = {0u, 1u, 2u};
const uint32_t gm_tplbmf4neusqbo5_i[] = {0u, 1u, 2u};
const uint32_t gm_tplbppmjhpd8ol0_i[] = {0u};
const uint32_t gm_tplcilp3mvhfo4n_i[] = {0u};
const uint32_t gm_tplcn6kjl2krl42_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplcne9d7171tqp_i[] = {0u, 1u};
const uint32_t gm_tplcpa735d0vjnu_i[] = {0u};
const uint32_t gm_tpld47p9te8ar36_i[] = {0u};
const uint32_t gm_tpldiue2fuur0b4_i[] = {0u, 1u};
const uint32_t gm_tpldlrsentitfg3_i[] = {0u, 1u};
const uint32_t gm_tpldpt1hqga90r2_i[] = {0u, 1u};
const uint32_t gm_tpldqconulnsb88_i[] = {0u, 1u, 2u};
const uint32_t gm_tpldrcjvgmk3ig3_i[] = {0u};
const uint32_t gm_tpldtaonf5laaam_i[] = {0u};
const uint32_t gm_tplduhq10oq213m_i[] = {0u};
const uint32_t gm_tpldunbbu9dpisn_i[] = {0u};
const uint32_t gm_tplduutdqd8m5r5_i[] = {0u};
const uint32_t gm_tple377dkn6pj7u_i[] = {0u};
const uint32_t gm_tple75bobdc6q0g_i[] = {0u, 1u};
const uint32_t gm_tplekqf1nlvckrn_i[] = {0u};
const uint32_t gm_tplf28d52hmmd2n_i[] = {0u};
const uint32_t gm_tplfpi7koctqa7b_i[] = {0u};
const uint32_t gm_tplgi2upbkvrmlf_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tplgqohfqetaph7_i[] = {0u};
const uint32_t gm_tplgv9va17kt7ll_i[] = {0u};
const uint32_t gm_tplh2sse9mocm92_i[] = {0u, 1u};
const uint32_t gm_tplh44tsrebev3j_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplht122d0ji4km_i[] = {0u, 1u};
const uint32_t gm_tpli4rfoi75onhj_i[] = {0u, 1u};
const uint32_t gm_tpli9foo8ib8qrk_i[] = {0u, 1u, 2u};
const uint32_t gm_tpliig5tr0gjn5a_i[] = {0u, 1u};
const uint32_t gm_tpliqop9b6n8puu_i[] = {0u};
const uint32_t gm_tplj0t0s73b2v4j_i[] = {0u};
const uint32_t gm_tplj16n1o03849r_i[] = {0u, 1u, 2u};
const uint32_t gm_tplj57b11lvidge_i[] = {0u, 1u};
const uint32_t gm_tplj6ss1j7sgouf_i[] = {0u};
const uint32_t gm_tplk5aa8gu60p68_i[] = {0u, 1u, 2u};
const uint32_t gm_tplkfag0fic60vv_i[] = {0u};
const uint32_t gm_tplkhlcq331nni9_i[] = {0u, 1u};
const uint32_t gm_tplkhnuvgfhr9v5_i[] = {0u, 1u};
const uint32_t gm_tplkokmqjs81d4g_i[] = {0u, 1u};
const uint32_t gm_tpll6ilme09pr0p_i[] = {0u};
const uint32_t gm_tpllikrj1hgkvih_i[] = {0u};
const uint32_t gm_tpllo1j5d36u8hp_i[] = {0u, 1u, 2u};
const uint32_t gm_tpllsaus03ne167_i[] = {0u};
const uint32_t gm_tplm3dvc32djhr7_i[] = {0u};
const uint32_t gm_tplmqflu0tp0eas_i[] = {0u};
const uint32_t gm_tplmr9p697ovoo7_i[] = {0u, 1u, 2u};
const uint32_t gm_tplmurfi7rvdamc_i[] = {0u};
const uint32_t gm_tplmvdorhbvm2qt_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpln1d9amhhlm2o_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u};
const uint32_t gm_tpln3j86kdpqd7a_i[] = {0u};
const uint32_t gm_tpln4hlddpv31vi_i[] = {0u, 1u, 2u};
const uint32_t gm_tplnj647l00ku7g_i[] = {0u, 1u, 2u};
const uint32_t gm_tplnodn319tb55r_i[] = {0u};
const uint32_t gm_tplnrs6u0h2oc92_i[] = {0u};
const uint32_t gm_tplnrt3ito76b2v_i[] = {0u};
const uint32_t gm_tplo481o6n7og1g_i[] = {0u, 1u, 2u};
const uint32_t gm_tploik9nhlf98dm_i[] = {0u, 1u, 2u};
const uint32_t gm_tplolnkad3lslng_i[] = {0u};
const uint32_t gm_tplp81h2rbu9gd2_i[] = {0u};
const uint32_t gm_tplpcqqtntqphus_i[] = {0u, 1u, 2u};
const uint32_t gm_tplpr87249imr2e_i[] = {0u};
const uint32_t gm_tplq7f1db7of7bn_i[] = {0u};
const uint32_t gm_tplqc6j3ejcoft6_i[] = {0u, 1u};
const uint32_t gm_tplr35nagqnpmad_i[] = {0u};
const uint32_t gm_tplrtgv8em132rl_i[] = {0u, 1u};
const uint32_t gm_tplrvl1hqu8hbkh_i[] = {0u, 1u};
const uint32_t gm_tpls6cg1uub8gfo_i[] = {0u};
const uint32_t gm_tpls6dj3unub5ff_i[] = {0u, 1u};
const uint32_t gm_tplsl1s2bnhtmnn_i[] = {0u, 1u};
const uint32_t gm_tplsns868vihk0u_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplt2babpet96ij_i[] = {0u};
const uint32_t gm_tpltj7umjd53udq_i[] = {0u};
const uint32_t gm_tpltktipp7m43tk_i[] = {0u, 1u, 2u};
const uint32_t gm_tpltm9r5n97je13_i[] = {0u};
const uint32_t gm_tpltur94fmrrcmk_i[] = {0u, 1u};
const uint32_t gm_tplu272587ugnvi_i[] = {0u, 1u};
const uint32_t gm_tplu9669cm9mqja_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
const uint32_t gm_tplugrpoiqe5r59_i[] = {0u};
const uint32_t gm_tplujib2v17rmil_i[] = {0u, 1u, 2u};
const uint32_t gm_tplum1i7fq87rvg_i[] = {0u, 1u, 2u};
const uint32_t gm_tplumuahjb5m8m8_i[] = {0u, 1u};
const uint32_t gm_tpluuts50bm11md_i[] = {0u};
const uint32_t gm_tpluvp47iqcj4uv_i[] = {0u};
const uint32_t gm_tplv2usruqglqv9_i[] = {0u, 1u};
const uint32_t gm_tplv8tr74mkc11s_i[] = {0u};
const uint32_t gm_tplvdft4iatcp17_i[] = {0u};
const uint32_t gm_tplvuahs93lrft8_i[] = {0u, 1u};
const uint32_t gm_tplvvtt1jk959m0_i[] = {0u};
const uint8_t gm_c099vnnrl4k[25] __attribute__((aligned(1))) = {96,110,111,116,32,110,111,116,32,120,96,44,32,119,104,105,99,104,32,105,115,32,96,120,96};
const uint8_t gm_c09u74kvf9h[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,97,98,108,101};
const uint8_t gm_c0a12hgb92j[36] __attribute__((aligned(1))) = {109,97,120,32,109,97,120,105,109,117,109,32,108,97,114,103,101,115,116,32,103,114,101,97,116,101,115,116,32,104,105,103,104,101,115,116};
const uint8_t gm_c0f5fp79l63[14] __attribute__((aligned(1))) = {103,109,95,110,116,95,118,97,108,117,101,95,102,110};
const uint8_t gm_c0n5n0ghkru[13] __attribute__((aligned(1))) = {103,109,95,119,97,115,105,95,101,110,116,114,121};
const uint8_t gm_c0oup9g43ut[18] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,105,110,116,114,111,115,112,101,99,116};
const uint8_t gm_c13tbvpfvpd[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,98,97,116,99,104};
const uint8_t gm_c19ui46kit7[10] __attribute__((aligned(1))) = {103,109,95,99,108,95,108,111,97,100};
const uint8_t gm_c1eoad251h1[10] __attribute__((aligned(1))) = {103,109,95,114,101,112,97,114,115,101};
const uint8_t gm_c1unedu7mai[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,98,97,116,99,104,95,102,114,101,101};
const uint8_t gm_c29etqincf4[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,98,101,103,105,110};
const uint8_t gm_c2k1f2jhbqh[10] __attribute__((aligned(1))) = {103,109,95,116,104,114,101,97,100,115};
const uint8_t gm_c2qasjcr5qo[6] __attribute__((aligned(1))) = {45,45,115,101,101,100};
const uint8_t gm_c2t090pipq3[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,104,101,97,112,95,102,114,101,101};
const uint8_t gm_c31001stuup[13] __attribute__((aligned(1))) = {45,45,100,105,97,103,45,102,111,114,109,97,116};
const uint8_t gm_c40fejj7lfq[17] __attribute__((aligned(1))) = {60,116,101,109,112,111,114,97,114,121,32,97,114,114,97,121,62};
const uint8_t gm_c43425hq04q[13] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,115,101,110,100};
const uint8_t gm_c49vbslcnv7[4] __attribute__((aligned(1))) = {78,85,76,76};
const uint8_t gm_c4eiqep2n0u[9] __attribute__((aligned(1))) = {45,45,112,97,99,107,97,103,101};
const uint8_t gm_c4jhf5b930d[17] __attribute__((aligned(1))) = {103,109,95,119,97,115,105,95,114,101,119,105,110,100,105,110,103};
const uint8_t gm_c51evv17gqp[13] __attribute__((aligned(1))) = {103,109,95,99,104,95,114,101,113,117,101,115,116};
const uint8_t gm_c54msktltch[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,114,111,111,109};
const uint8_t gm_c5dhf54lj9h[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c5j5af0nq8n[13] __attribute__((aligned(1))) = {102,111,114,101,105,103,110,32,98,108,111,99,107};
const uint8_t gm_c5kurbprf62[22] __attribute__((aligned(1))) = {101,110,117,109,32,117,110,105,111,110,32,118,97,114,105,97,110,116,32,116,97,103};
const uint8_t gm_c5led8t7730[39] __attribute__((aligned(1))) = {100,105,118,105,115,105,111,110,32,98,121,32,122,101,114,111,32,105,110,32,99,111,110,115,116,97,110,116,32,101,120,112,114,101,115,115,105,111,110};
const uint8_t gm_c5lrgm5j673[5] __attribute__((aligned(1))) = {100,101,102,101,114};
const uint8_t gm_c5plf4d35dk[13] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,115,104,105,102,116};
const uint8_t gm_c6j4khopbdp[82] __attribute__((aligned(1))) = {96,105,102,32,118,63,32,61,32,120,32,123,32,118,32,125,32,101,108,115,101,32,123,32,100,32,125,96,32,97,110,100,32,116,104,101,32,108,105,107,101,44,32,119,104,105,99,104,32,97,114,101,32,96,120,32,111,114,32,100,96,32,97,110,100,32,96,120,32,97,110,100,32,118,32,61,62,32,226,128,166,96};
const uint8_t gm_c6m08ftea2t[6] __attribute__((aligned(1))) = {103,109,95,98,117,102};
const uint8_t gm_c6s0f6lbp98[6] __attribute__((aligned(1))) = {105,105,105,105,105,58};
const uint8_t gm_c6s67f069bl[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,101,110,100,95,112,97,114,116};
const uint8_t gm_c78abmca03o[13] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,115,108,105,99,101};
const uint8_t gm_c79658jb5vb[3] __attribute__((aligned(1))) = {117,114,108};
const uint8_t gm_c79qa1s1lpv[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c7dp33o2jfc[6] __attribute__((aligned(1))) = {105,105,105,105,58,105};
const uint8_t gm_c7jikq4ggbu[8] __attribute__((aligned(1))) = {105,105,105,105,105,105,58,105};
const uint8_t gm_c7ltnjoj7h0[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,105,115,95,99};
const uint8_t gm_c7uv1c2frp6[7] __attribute__((aligned(1))) = {103,109,95,97,116,97,103};
const uint8_t gm_c8ig4llkt6o[13] __attribute__((aligned(1))) = {103,109,95,99,109,100,95,117,110,115,97,102,101};
const uint8_t gm_c92s8l3kjvj[16] __attribute__((aligned(1))) = {103,109,95,110,116,95,102,108,105,103,104,116,95,115,101,116};
const uint8_t gm_c98lb46hl68[14] __attribute__((aligned(1))) = {103,109,95,97,108,108,111,99,95,99,104,101,99,107};
const uint8_t gm_c9c6qa3epb5[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,102,54,52,95,105,110,116};
const uint8_t gm_c9cmqrb5nuj[10] __attribute__((aligned(1))) = {45,45,99,111,118,101,114,97,103,101};
const uint8_t gm_camiggm5l2j[9] __attribute__((aligned(1))) = {103,109,95,99,104,101,99,107,115};
const uint8_t gm_cavsou3kqt1[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,116,97,99,107,95,112,117,115,104};
const uint8_t gm_cbir49ice2h[18] __attribute__((aligned(1))) = {45,68,32,45,45,100,101,110,121,45,119,97,114,110,105,110,103,115};
const uint8_t gm_cbk7fb0v4v2[9] __attribute__((aligned(1))) = {103,109,95,110,116,95,115,101,116};
const uint8_t gm_cbs3m8uig2i[11] __attribute__((aligned(1))) = {103,109,95,99,108,95,116,97,98,108,101};
const uint8_t gm_cc6fpo8p7e9[2] __attribute__((aligned(1))) = {117,56};
const uint8_t gm_ccvnkvpsr0h[21] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,118,105,101,119,95,115,116,111,114,101,95,115,98};
const uint8_t gm_cd3asp9tet0[13] __attribute__((aligned(1))) = {103,109,95,114,117,110,95,101,120,112,111,114,116};
const uint8_t gm_cdtkluc7a3s[14] __attribute__((aligned(1))) = {103,109,95,110,116,95,116,97,98,108,101,95,102,110};
const uint8_t gm_cea6pgnr9af[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,120,115,112,108,105,116};
const uint8_t gm_ceo50ect6mt[5] __attribute__((aligned(1))) = {105,105,105,58,105};
const uint8_t gm_cfgpouj1tf2[7] __attribute__((aligned(1))) = {103,109,95,122,111,110,101};
const uint8_t gm_cg10piafls0[6] __attribute__((aligned(1))) = {105,105,105,105,105,58};
const uint8_t gm_cg5k7kifjv5_6[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_cg8fuu8b6b5[3] __attribute__((aligned(1))) = {100,58,108};
const uint8_t gm_cgn29r9e0i5[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,98,101,103,105,110};
const uint8_t gm_cgoj4ekd4vv[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,112,116,114,95,117,110,116,97,103};
const uint8_t gm_cgqsormmsi7[12] __attribute__((aligned(1))) = {103,109,95,110,116,95,99,108,97,117,115,101};
const uint8_t gm_ch6j88vtkil[2] __attribute__((aligned(1))) = {109,115};
const uint8_t gm_ci0eqhs9uu4[5] __attribute__((aligned(1))) = {105,105,105,58,108};
const uint8_t gm_cibj93j92q4[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,102,114,97,109,101};
const uint8_t gm_cibude7cge7[14] __attribute__((aligned(1))) = {103,109,95,110,116,95,118,97,108,117,101,95,102,110};
const uint8_t gm_cj0misocctt[13] __attribute__((aligned(1))) = {103,109,95,104,101,97,112,95,97,108,108,111,99};
const uint8_t gm_cjfbjq1704v[15] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,102,105,110,105,115,104};
const uint8_t gm_cjlmdi2jlvk[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_cjo53irmdpb[71] __attribute__((aligned(1))) = {114,117,110,32,116,104,101,32,60,110,62,116,104,32,115,101,108,101,99,116,101,100,32,116,101,115,116,32,105,110,32,116,104,101,32,105,110,116,101,114,112,114,101,116,101,114,32,97,110,100,32,101,120,105,116,32,119,105,116,104,32,105,116,115,32,115,116,97,116,117,115};
const uint8_t gm_cjut1evranu[9] __attribute__((aligned(1))) = {103,109,95,110,116,95,109,105,120};
const uint8_t gm_cjvp6fhb4up[11] __attribute__((aligned(1))) = {103,109,95,119,97,115,105,95,97,114,103};
const uint8_t gm_ckfl9pu50jq[13] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,109,105,110,101};
const uint8_t gm_cl30u28dqtc[17] __attribute__((aligned(1))) = {103,109,95,102,109,116,95,104,101,120,95,101,115,99,97,112,101};
const uint8_t gm_cm0cjka0fpf[11] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,105,110,105,116};
const uint8_t gm_cm3o5mqhcim[3] __attribute__((aligned(1))) = {116,104,101};
const uint8_t gm_cmcrncrr89v[12] __attribute__((aligned(1))) = {112,114,101,102,101,114,45,97,114,114,111,119};
const uint8_t gm_cmmq284mvbk[7] __attribute__((aligned(1))) = {103,109,95,99,115,116,114};
const uint8_t gm_cmq9in3i5gq[3] __attribute__((aligned(1))) = {102,51,50};
const uint8_t gm_cno26of5a7u[8] __attribute__((aligned(1))) = {97,32,110,117,109,98,101,114};
const uint8_t gm_cofcoj2h5tm[3] __attribute__((aligned(1))) = {104,111,119};
const uint8_t gm_cofnjhgl7i4[23] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,116,111,109,105,99,95,108,111,97,100,95,112,116,114};
const uint8_t gm_cohiu0r57ve[14] __attribute__((aligned(1))) = {103,109,95,119,105,110,95,99,109,100,108,105,110,101};
const uint8_t gm_coj5ig90obd[5] __attribute__((aligned(1))) = {119,104,105,108,101};
const uint8_t gm_cov4nkdc3a1[7] __attribute__((aligned(1))) = {103,109,95,97,114,103,115};
const uint8_t gm_cp10508qfq2[9] __attribute__((aligned(1))) = {105,109,97,103,105,110,97,114,121};
const uint8_t gm_cpeh52lo85r[12] __attribute__((aligned(1))) = {103,109,95,112,97,116,104,95,99,97,108,108};
const uint8_t gm_cpk106ndf0n[5] __attribute__((aligned(1))) = {46,116,101,120,116};
const uint8_t gm_cps1bptmplv[146] __attribute__((aligned(1))) = {114,117,110,32,116,104,111,115,101,32,111,102,32,116,104,101,32,100,101,112,101,110,100,101,110,99,121,32,60,110,97,109,101,62,32,111,102,32,116,104,101,32,105,110,112,117,116,39,115,10,112,97,99,107,97,103,101,32,40,111,114,32,111,102,32,111,110,101,32,111,102,32,105,116,115,32,100,101,112,101,110,100,101,110,99,105,101,115,41,32,105,110,115,116,101,97,100,44,32,119,105,116,104,32,116,104,101,10,100,101,112,101,110,100,101,110,99,121,32,118,101,114,115,105,111,110,115,32,116,104,105,115,32,112,97,99,107,97,103,101,32,108,111,99,107,115};
const uint8_t gm_cq4ob0s8643[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,99,104,101,99,107,95,114};
const uint8_t gm_cqmdcpksict[12] __attribute__((aligned(1))) = {103,109,95,99,108,95,109,97,108,108,111,99};
const uint8_t gm_cqmh9ctmru3[8] __attribute__((aligned(1))) = {83,104,117,116,100,111,119,110};
const uint8_t gm_crd2ge22119[6] __attribute__((aligned(1))) = {105,105,105,105,58,105};
const uint8_t gm_crqc5o85pbm[14] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,98,101,103,105,110};
const uint8_t gm_csa6iplph6u[7] __attribute__((aligned(1))) = {95,95,99,111,110,115,116};
const uint8_t gm_csoii12j71c[5] __attribute__((aligned(1))) = {99,111,110,115,116};
const uint8_t gm_csrkakoja9p[11] __attribute__((aligned(1))) = {115,105,122,101,32,115,105,122,101,111,102};
const uint8_t gm_ct1odh8b6pq[12] __attribute__((aligned(1))) = {103,109,95,104,101,97,112,95,102,114,101,101};
const uint8_t gm_ct7d9bu26ct[11] __attribute__((aligned(1))) = {103,109,95,98,117,102,95,102,114,101,101};
const uint8_t gm_ctabu3cd9nt[6] __attribute__((aligned(1))) = {105,105,105,105,58,105};
const uint8_t gm_ctaqhd83op0[12] __attribute__((aligned(1))) = {103,109,95,101,114,114,95,101,114,114,110,111};
const uint8_t gm_ctd8je0lupn[60] __attribute__((aligned(1))) = {114,117,110,32,111,110,108,121,32,116,104,101,32,116,101,115,116,115,32,119,104,111,115,101,32,110,97,109,101,32,111,114,32,109,111,100,117,108,101,32,112,97,116,104,10,99,111,110,116,97,105,110,115,32,60,116,101,120,116,62};
const uint8_t gm_cts0mdk4d1m[2] __attribute__((aligned(1))) = {116,111};
const uint8_t gm_cutlkg8309m[9] __attribute__((aligned(1))) = {103,109,95,115,116,114,99,109,112};
const uint8_t gm_cuuf7a203o7[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_cvs3lg2tirg[9] __attribute__((aligned(1))) = {105,115,95,115,111,114,116,101,100};
const uint8_t gm_cvutccafhbd[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,105,110,116,95,102,54,52};
const uint8_t gm_s0711tosuonfc[111] = "regular string literals may not contain line terminators; start each line of a text of several lines with `\\\\`";
const uint8_t gm_s08qu1nakvept[22] = "compiler/eval/hash.gm";
const uint8_t gm_s098k4lu72kkr[6] = "], x[";
const uint8_t gm_s09rebkngh86a[34] = "slicing this type at compile time";
const uint8_t gm_s0a1978iad5c9[5] = "List";
const uint8_t gm_s0aqhubr4upni[7] = "fnsink";
const uint8_t gm_s0bc9s1qderg8[70] = "only an array variable (a place) can be sliced, not a temporary array";
const uint8_t gm_s0eipmcrsllno[8] = "{} \"{}\"";
const uint8_t gm_s0f4hcujnvqta[95] = "`{}` cannot be matched with a struct pattern outside its {}: its field `{}` is private (\302\2473.3)";
const uint8_t gm_s0i5jt569non3[41] = "if ({}(gm_sview_at({}, {}), {})) {} = 1;";
const uint8_t gm_s0l23cihh74d7[24] = "` must be true or false";
const uint8_t gm_s0m3gh47554ab[6] = "gm_x_";
const uint8_t gm_s0mm4r75od12l[7] = "unwrap";
const uint8_t gm_s0qfhsu29ohf6[14] = "` needs `git`";
const uint8_t gm_s0s45q9kur545[15] = "), &ev, &evn);";
const uint8_t gm_s0tt0537if3ve[29] = "`.{}` cannot convert to `{}`";
const uint8_t gm_s10iv34fu7qe7[3] = "cx";
const uint8_t gm_s110h94f6afmb[10] = "HeapRemap";
const uint8_t gm_s117vpht2ap2c[34] = "expected `{}`, found {} literal{}";
const uint8_t gm_s13vssup4nqsr[12] = "read_string";
const uint8_t gm_s147lrab6u68i[29] = "value of {} exceeds u64::MAX";
const uint8_t gm_s15tjb1oda5hu[6] = "(\342\200\246)";
const uint8_t gm_s1b0nuksrh572[29] = "`dependencies` holds strings";
const uint8_t gm_s1ecdmpgj8faq[24] = "GM_LD({}, {} + {} * {})";
const uint8_t gm_s1fshvu7vb9i4[16] = "float 0x{:016x}";
const uint8_t gm_s1hspsqta2g4h[9] = "<strong>";
const uint8_t gm_s1i00i6e3g77j[3] = "\"\"";
const uint8_t gm_s1k6vrpuaktdj[13] = "elide_checks";
const uint8_t gm_s1l7s35k2bj17[8] = "gm_ctz(";
const uint8_t gm_s1lhcbtcsfti8[10] = "MaskFirst";
const uint8_t gm_s1mc2427h3p1h[9] = ") - 1)))";
const uint8_t gm_s1mpnj2pft90s[13] = "((gm_sview){";
const uint8_t gm_s1o0cl13ab3oc[18] = "the matched value";
const uint8_t gm_s1r4msb7spg8n[4] = "map";
const uint8_t gm_s20mq4dk47bdd[4] = "m{}";
const uint8_t gm_s234c3ipgrtdk[23] = "compiler/native/cfg.gm";
const uint8_t gm_s24et6r4rgifd[16] = "declare_foreign";
const uint8_t gm_s24mra5tninbk[15] = "GM_NOINLINE {}";
const uint8_t gm_s26gmgbksn2pm[61] = "`{}` is not a symbol name: use letters, digits and `_ $ . @`";
const uint8_t gm_s274psem80gbe[10] = "openClose";
const uint8_t gm_s27tupsc0esm0[17] = "cannot compare `";
const uint8_t gm_s2a79sijj7npo[89] = "; an array can start filled: `[N]T(..v)`, or `[N]\077T(..null)` until each element is known";
const uint8_t gm_s2a85dvpmjp4u[14] = "{:.3} \302\265s/run";
const uint8_t gm_s2ajd99amm26t[22] = "(const gm_tmpl *)({})";
const uint8_t gm_s2b0c82djj6s1[48] = "`.{}` matches an enum variant, but this is `{}`";
const uint8_t gm_s2bumqed39p41[17] = "fn {} escapes {}";
const uint8_t gm_s2esennel4fsa[38] = "expected a value, found the type `{}`";
const uint8_t gm_s2gasbe9l6j77[33] = "    return !{}[{}] || {}(a, b);\012";
const uint8_t gm_s2j5j1obh5p7l[6] = "loop ";
const uint8_t gm_s2ki7bbh8vr1r[36] = "    gm_safe_init_statics(NULL, 0);\012";
const uint8_t gm_s2kubr08sqj72[15] = "this assertion";
const uint8_t gm_s2m4r2316r14d[11] = "expected `";
const uint8_t gm_s2n2cdbc6724t[10] = "0x{:x}:{}";
const uint8_t gm_s2ne1bsose7md[36] = "ULL, NULL, 0, 0))(env, cx, NULL, a)";
const uint8_t gm_s2njr10ukn00m[75] = "a contract's field path goes through structs, but `{}` is not one (\302\24715.7)";
const uint8_t gm_s2o9ogopuec6c[108] = "this performs `{}` inside a `with` that handles `{}`, which the effect-set parameter might include (\302\24716.6)";
const uint8_t gm_s2oqp92hnbubt[11] = "{} = a{}; ";
const uint8_t gm_s2u39v9cvqcq0[7] = "Narrow";
const uint8_t gm_s2vj6kgk19dag[32] = "(uint8_t)__builtin_isfinite({})";
const uint8_t gm_s3347hvco05di[6] = ") == ";
const uint8_t gm_s33hvuvcdjs1b[11] = "<argument>";
const uint8_t gm_s38t0si42sbdd[49] = ", (uintptr_t)(n));\012    if (GM_PTR_TAGGED(code)) ";
const uint8_t gm_s3bkmscn5fi56[3] = "*\077";
const uint8_t gm_s3duthvmnjluh[148] = "main :: fn() needs Out {{\012    print(\"hello from {}\\n\")\012}}\012\012double :: fn(n: i32) -> i32 => n * 2\012\012test \"double\" {{\012    expect_eq(double(21), 42)\012}}\012";
const uint8_t gm_s3ea3k3og84ri[9] = "needs {}";
const uint8_t gm_s3horpa2mrqbe[18] = " y)` or `(try x) ";
const uint8_t gm_s3jllttnltak3[26] = "cannot read the archive: ";
const uint8_t gm_s3js9g3l46oiv[40] = "a constant without a compile-time value";
const uint8_t gm_s3ku3d0vbon9r[12] = "keyword {}\012";
const uint8_t gm_s3lqm9addfamn[56] = "if ({} == {}) gm_trap(\"integer overflow in `abs`\", {});";
const uint8_t gm_s3m12mc3q4gpj[71] = "the archive of dependency `{}` ({}) has the SHA-256 {}, but {} says {}";
const uint8_t gm_s3nhq46nogqdt[12] = "working_dir";
const uint8_t gm_s3p8gug7bvl1p[3] = "\\\\";
const uint8_t gm_s3tqkqetpkgjr[84] = "` cannot be spread: its elements are named by its variants, not positions (\302\2475.6.1)";
const uint8_t gm_s3vboaodpmi9a[4] = "-O0";
const uint8_t gm_s42atdm90l4do[14] = "an expression";
const uint8_t gm_s47vkvk3kjf2j[21] = "-Wl,--fatal-warnings";
const uint8_t gm_s48n17gh1k2md[3] = "-u";
const uint8_t gm_s4bcn9pd0h83n[48] = "internal error: formatted output does not lex: ";
const uint8_t gm_s4bf0cndbl9lv[3] = ")]";
const uint8_t gm_s4cess8gum6i7[6] = "float";
const uint8_t gm_s4gt1buiaiaiq[3] = "In";
const uint8_t gm_s4hebgv4lrlsa[74] = "the elements of a `#soa` array are written positionally, or filled: `..s`";
const uint8_t gm_s4i1t9tcolakn[48] = "`{}` is not a C-compatible result type (\302\24719.1)";
const uint8_t gm_s4l3p0f0c6mmc[44] = " has no gamma.toml in its package directory";
const uint8_t gm_s4lj2bemc87jp[3] = "-L";
const uint8_t gm_s4n8c66u7mg94[19] = "{}((void *)&{}{});";
const uint8_t gm_s4o541hcfllua[9] = "{}|{}|{}";
const uint8_t gm_s4onckds802vc[101] = "the parameters of a type function are compile-time without `const`, as a generic type's are (\302\24716.4)";
const uint8_t gm_s4pv32nkh7r2r[11] = "; memcpy(&";
const uint8_t gm_s4qdnvncmlkvc[11] = "core/slice";
const uint8_t gm_s4rugtmn8jarn[57] = "`, which the effect-set parameter might include (\302\24716.6)";
const uint8_t gm_s4uu8ali3icr8[40] = "`add` needs exactly one dependency name";
const uint8_t gm_s57kk096d0ite[45] = "the variable `{}` is assigned but never read";
const uint8_t gm_s57qe8p5hq2v9[13] = "<em><strong>";
const uint8_t gm_s5dln0neuav6j[11] = "archive {}";
const uint8_t gm_s5epronuu4280[7] = ") & ~(";
const uint8_t gm_s5i5916q14n4u[11] = "write_coff";
const uint8_t gm_s5lqhiu2bn6of[8] = "gamma: ";
const uint8_t gm_s5m8hf43qu2i7[27] = "` gives the package name `";
const uint8_t gm_s5m8rkq92eohf[82] = "a vector's lanes are `i8`\342\200\223`i64`, `u8`\342\200\223`u64`, `f32`, `f64` or `bool`, not `{}`";
const uint8_t gm_s5pra70i8o734[14] = "((uint8_t *)&";
const uint8_t gm_s5s1m7053mh3n[8] = "global ";
const uint8_t gm_s5sdmhb4570qm[20] = "` takes no receiver";
const uint8_t gm_s5u5a7gd2hl9p[6] = " < 0)";
const uint8_t gm_s5udr3eget84q[6] = "Clamp";
const uint8_t gm_s5url3si4frr2[69] = "package `{}`: `checksum` must be `sha256:` and 64 hexadecimal digits";
const uint8_t gm_s65dghs61r7cp[13] = " bytes and `";
const uint8_t gm_s66ph0gfa95db[14] = "the builtin `";
const uint8_t gm_s688e8m4pgcda[6] = "block";
const uint8_t gm_s698f88psjcgf[12] = "gm_nt_wrote";
const uint8_t gm_s6aprmc3mqp0t[2] = "C";
const uint8_t gm_s6g1vvoofsgo5[21] = "invalid tag value S(";
const uint8_t gm_s6hq50r4rk7e6[26] = "compiler/interp/frames.gm";
const uint8_t gm_s6irgfsq8fqgh[6] = ", F.l";
const uint8_t gm_s6kvnpuo6o71f[26] = "static const gm_type {};\012";
const uint8_t gm_s6l05ht8j7sia[50] = "    uint8_t e = {}[{}] != 0; h = gm_mix64(h, e);\012";
const uint8_t gm_s6lr92ekld44s[13] = "the literal ";
const uint8_t gm_s6m1a6s4q8cuh[50] = "`; the conventions are `.C`, `.SysV` and `.Win64`";
const uint8_t gm_s6nsj8sc6uhgg[17] = "`debug-info` in ";
const uint8_t gm_s6rmjmkjior9j[13] = "` is a label";
const uint8_t gm_s6u6c6o8c4lg0[5] = "&lt;";
const uint8_t gm_s72l6okdj2d3g[95] = "\\n\")\012}\012\012double :: fn(n: i32) -> i32 => n * 2\012\012test \"double\" {\012    expect_eq(double(21), 42)\012}\012";
const uint8_t gm_s78m4481dj77r[9] = "sys_read";
const uint8_t gm_s78naq2blbmbt[32] = "union __attribute__((packed)) {";
const uint8_t gm_s7a0708p0cdgv[38] = " != 0) gm_trap_misaligned((uintptr_t)";
const uint8_t gm_s7a42e93eb2m6[15] = "perform_native";
const uint8_t gm_s7ask116vkbm5[20] = "select_instructions";
const uint8_t gm_s7eippa38tft8[7] = "<code>";
const uint8_t gm_s7fpdr39r789h[15] = "((gm_closure){";
const uint8_t gm_s7h9qsm54pb7m[6] = "with ";
const uint8_t gm_s7jvhfqq2rri8[30] = "typedef {} {}{} {{ {} }} {};\012";
const uint8_t gm_s7k7e85fbm8fr[56] = "index {} is out of bounds: `{}` has {} elements (\302\2477.9)";
const uint8_t gm_s7qbqthgde8lk[29] = "`{}` is a label, not a value";
const uint8_t gm_s7ttvgqmjpk0c[43] = "(const void *)((const uint8_t *)({}) + {})";
const uint8_t gm_s7uuha79fcmn5[18] = "Nothing to remove";
const uint8_t gm_s7vsso7k8tg8d[25] = " have different types: `";
const uint8_t gm_s81l00c48rg4v[26] = " places needs a tuple of ";
const uint8_t gm_s82k80d9jrgm6[4] = "%{}";
const uint8_t gm_s84hftqv0533g[5] = " << ";
const uint8_t gm_s85jtgs7au5b5[9] = "HexUpper";
const uint8_t gm_s866ofni9sb8u[7] = "double";
const uint8_t gm_s88u2nt2tl9hi[11] = "enum gm_dv";
const uint8_t gm_s8druhlk4o596[6] = " n {}";
const uint8_t gm_s8hhhdlan8pqr[8] = "->cx = ";
const uint8_t gm_s8kdr7os4gj7h[7] = "is_err";
const uint8_t gm_s8lkvs6vt88ur[20] = "{} vp{}[] = {{{}}};";
const uint8_t gm_s8n08u0jdt15m[14] = "(gm_sview_at(";
const uint8_t gm_s8n2bs6jikgsm[4] = "// ";
const uint8_t gm_s8n858pjjep3e[10] = "and {} {}";
const uint8_t gm_s8pjrp7ublsfs[171] = "a loop variable or a pattern binding is a copy, whose storage is gone or reused after its scope (\302\24715.1); point into the original (`&items[i]`), or keep the value instead";
const uint8_t gm_s8rm42n03sfss[4] = "\"\"\"";
const uint8_t gm_s8sgunk80orlb[26] = "compiler/interp/consts.gm";
const uint8_t gm_s8toi1vce6sq1[5] = "/// ";
const uint8_t gm_s8vjpeo1vp60m[16] = "unknown --vcs `";
const uint8_t gm_s90aivk1p6or5[16] = "(*({} *)gm_out)";
const uint8_t gm_s92nfbpklold8[41] = "` is a url dependency; run `gamma fetch`";
const uint8_t gm_s95cbsclgo7gk[36] = "the literal {} does not fit in `{}`";
const uint8_t gm_s95gukpblkpua[33] = "`not` takes a `bool`, not `{}`{}";
const uint8_t gm_s95mebpka6h6s[31] = " = gm_safe_local_begin(&gm_fc_";
const uint8_t gm_s97nfli622uqg[5] = "`: \012";
const uint8_t gm_s98novtk49ooh[28] = "static assertion failed: {}";
const uint8_t gm_s9aub50aknp8k[11] = "ctl clause";
const uint8_t gm_s9cb6j5ok7bdk[3] = "\\r";
const uint8_t gm_s9e3360r5ee0o[7] = "inline";
const uint8_t gm_s9fseescjm8u4[25] = "`), which is not allowed";
const uint8_t gm_s9h5rbrpdfo3a[14] = "gm_safe_view_";
const uint8_t gm_s9hf7095lm0g2[46] = "    return {}[{}] \077 {}({}, {}) : {}({}, {});\012";
const uint8_t gm_s9indmpqvpug4[58] = "` is a compile-time value parameter, but a type was given";
const uint8_t gm_s9jqgpofojve4[35] = "`@stack_size({})` has no bound: {}";
const uint8_t gm_s9kudvjpckcsm[10] = "({} % {})";
const uint8_t gm_s9lnrb1hhb4ab[37] = "an underscore must be between digits";
const uint8_t gm_s9maignb4f4tn[16] = "unexpected byte";
const uint8_t gm_s9o2c36nosv54[41] = "float to integer conversion out of range";
const uint8_t gm_s9oo6ammv0sch[17] = "reached through ";
const uint8_t gm_s9rm2mbmo3nku[7] = "a type";
const uint8_t gm_sa29cuhpvu442[54] = "cannot use {}: No such file or directory (os error 2)";
const uint8_t gm_sa3c069mg7627[239] = "a compile-time parameter cannot have the type `{}`{}: it must be an integer, float, `bool` or simple enum type, an array, tuple or struct of those, a plain `#bits` struct, `string`, or a function pointer `^fn(\342\200\246)` or `\077^fn(\342\200\246)` (\302\24716.5)";
const uint8_t gm_sa7c621p9d7mr[13] = ".cache/gamma";
const uint8_t gm_sa7chm2nt7fsk[27] = "make the binding immutable";
const uint8_t gm_sa8gjfvck9d40[30] = ", .kind = GM_LIT, .clauses = ";
const uint8_t gm_sa8mtcad5rfmf[26] = "after the constraint name";
const uint8_t gm_sa8neoommnpov[24] = "static const uint8_t vs";
const uint8_t gm_sa9pve8r9407o[35] = "passing `{}` by value to or from C";
const uint8_t gm_sacb3se3fesb8[29] = " ends with the call (\302\24715.6)";
const uint8_t gm_saeed1dnph0jk[52] = "a string pattern needs a `string`, but this is `{}`";
const uint8_t gm_sajhc6og5bv8v[59] = "invalid unicode escape: expected 1 to 6 hexadecimal digits";
const uint8_t gm_sajso5sujsruj[47] = "; the lanes of a mask are complemented by `~m`";
const uint8_t gm_san68r6np95il[6] = "<std>";
const uint8_t gm_sanjdmvf4jkel[75] = "for (size_t {} = 0; {} < {}; {}++) r[{}] = x[{}] < {} \077 a[x[{}] & {}] : 0;";
const uint8_t gm_sapo478crafsp[47] = "a character literal of type `{}` must be ASCII";
const uint8_t gm_saveva62qedei[8] = " + i * ";
const uint8_t gm_sb11lrfd85gub[14] = "` applies to ";
const uint8_t gm_sb22ajpcscr7v[41] = "#if defined(__clang__) || __GNUC__ >= 12";
const uint8_t gm_sb6smklmjl60o[7] = "detail";
const uint8_t gm_sb745qqv6kdrg[11] = "serverInfo";
const uint8_t gm_sb895t6tk3m9h[6] = ") || ";
const uint8_t gm_sb9bgabg66tgj[42] = " left the program failing to compile, so ";
const uint8_t gm_sba0bp6ej30io[30] = "internal error: fiber aborted";
const uint8_t gm_sba5bd40hlon5[12] = "&gm_vw{}_{}";
const uint8_t gm_sba60r64q4l0i[31] = ")(-9223372036854775807LL - 1))";
const uint8_t gm_sbanjlvk3n14i[4] = "sat";
const uint8_t gm_sbb1ri5er9djq[4] = "get";
const uint8_t gm_sbdno1ojbbrbs[45] = "`{}` is not a git dependency of this package";
const uint8_t gm_sbgbo6kv938k3[19] = "relatedInformation";
const uint8_t gm_sbk9dggcntbu6[100] = "    gm_with_end(&{}, !(gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == {}), {});";
const uint8_t gm_sc0mj6111f7cc[10] = "pat-or : ";
const uint8_t gm_sc4hsc9atc69r[33] = "a package entry needs a string `";
const uint8_t gm_sc6q0k23tchab[27] = "        {{&{}, {}, &{}}},\012";
const uint8_t gm_sc758i4r41ge5[128] = "    for (uintptr_t i = 0; i < na && i < nb; i++) {{ if (!{}(pa + i * {}, pb + i * {})) return {}(pa + i * {}, pb + i * {}); }}\012";
const uint8_t gm_sc7ertn8kmtl3[4] = "2.0";
const uint8_t gm_scbch1b3qo8hr[9] = "shutdown";
const uint8_t gm_scc54gv4a7k04[6] = "errno";
const uint8_t gm_scduvjunh0oei[9] = "len = {}";
const uint8_t gm_scgahod5hue9b[56] = "`expect_eq` takes the actual value and the expected one";
const uint8_t gm_scggk20ev553e[28] = "the compile-time argument `";
const uint8_t gm_schmrvl8mk83l[9] = "watchers";
const uint8_t gm_schvua5hkahp9[16] = "activeParameter";
const uint8_t gm_scj618tc62815[15] = "invalid number";
const uint8_t gm_scmgj2ccom9v4[40] = "every branch of this `if` does the same";
const uint8_t gm_scq06n33arhgv[5] = "`\", ";
const uint8_t gm_scs28q27cdacb[10] = ", {} = {}";
const uint8_t gm_scstf5n5q8s7v[13] = "index_of_ptr";
const uint8_t gm_sd3a1d85elk1a[19] = "gm_safe_sys_begin(";
const uint8_t gm_sd7cce7oc21kr[36] = "#pragma push_macro(\"{}\")\012#undef {}\012";
const uint8_t gm_sdaknqn35hokt[9] = "download";
const uint8_t gm_sdam23bqvafqn[18] = "kind = GM_K_SLICE";
const uint8_t gm_sdbvtaeiovn59[102] = "if (({}) == 0 || (({}) & (({}) - 1)) != 0) gm_trap(\"allocation alignment is not a power of two\", {});";
const uint8_t gm_sdc36oketvdk3[4] = "op ";
const uint8_t gm_sdf1o8jga4hc6[38] = "the operation `{}` can only be called";
const uint8_t gm_sdg7s5c89ve6u[64] = "` names a type; a local may not have the name of a type (\302\2474.6)";
const uint8_t gm_sdgdb59na1854[23] = "the foreign variable `";
const uint8_t gm_sdhddtlu453l5[13] = "((__int128)(";
const uint8_t gm_sdhedd0fbtpu0[48] = "`@asm` with pointer-bearing output in Safe mode";
const uint8_t gm_sdhelph0q09tv[5] = "));\012";
const uint8_t gm_sdi3k3oc2kq9i[15] = "` is recursive";
const uint8_t gm_sdnh9bi444ml9[14] = "list_liveness";
const uint8_t gm_sdqgviehbfoad[6] = ".rt.c";
const uint8_t gm_sdsrgeer0a855[41] = "remove the `or` branch, which cannot run";
const uint8_t gm_sdvp5f4riom9f[3] = "&a";
const uint8_t gm_se006k0nbfdeg[8] = "riscv64";
const uint8_t gm_se0plntg0il3g[14] = "->env = env; ";
const uint8_t gm_se1vpqq70qbgs[10] = "emit_with";
const uint8_t gm_se3md9tm534o5[33] = "module {}\012  dir {}\012  package {}\012";
const uint8_t gm_se78cvrt2o6gk[149] = "if ({} == {} && {} != 0) {} = {} + (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ \077 (size_t)__builtin_ctzll({}) : (size_t)__builtin_clzll({}) - {}) / 8;";
const uint8_t gm_se7kda46rm021[107] = "`needs not` is only for foreign functions (\302\24719.2); a Gamma function without `needs` already needs nothing";
const uint8_t gm_se8v3b7tfvt0e[23] = "this loop's value is `";
const uint8_t gm_seednm51oq6em[102] = "gm_sptr np{} = {}; uintptr_t nn{} = {}; if (nn{} != 0) (void)gm_safe_check_r(np{}, nn{}, NULL, 0, 0);";
const uint8_t gm_seefsbidjvdu0[37] = "    return memcmp({}, {}, {}) == 0;\012";
const uint8_t gm_seina22am0ekq[9] = "; if (cn";
const uint8_t gm_sej6t944fna3a[61] = "the {} has no parameter named `{}` (supplied by this spread)";
const uint8_t gm_selatfetsf85i[10] = "range_len";
const uint8_t gm_sem2htac3j4np[66] = "` instantiates itself with ever-larger type arguments (more than ";
const uint8_t gm_sepmad5fu1s0n[8] = "--allow";
const uint8_t gm_ser747td9jt8d[41] = "variant `{}` needs a payload: `.{}(\342\200\246)`";
const uint8_t gm_seu5ju7gt1ma5[18] = "a power of floats";
const uint8_t gm_sevq170q9077q[42] = "((gm_sptr){{(uintptr_t){}.ptr, *{}.cap}})";
const uint8_t gm_sf3kc6ftec6at[166] = "gm_node {} = {{.eff = {}, .kind = GM_LIT, .clauses = {}, .env = (void *)&F.h, .hctx = {}, .with_frame = &F.h, .with_label = {}, .result = {}, .fw = {}, .next = {}}};";
const uint8_t gm_sf6pbim706kre[4] = "zig";
const uint8_t gm_sfa3rhi9o7p3f[21] = "-fomit-frame-pointer";
const uint8_t gm_sfali8nl85hc9[25] = "this `#bits` field value";
const uint8_t gm_sfbr39r30psvt[4] = "v{}";
const uint8_t gm_sfc0aek8lt25a[5] = "gm_f";
const uint8_t gm_sfd0mn3sol25u[4] = "Abs";
const uint8_t gm_sfdj0c5vltira[31] = "`{}` has no element named `{}`";
const uint8_t gm_sfelk2428ha3h[19] = "| [`{}`]({}.md) | ";
const uint8_t gm_sfeo7g7huf2q1[17] = "a pointer offset";
const uint8_t gm_sfftb05vrc1qn[81] = "    uint64_t n = GM_LD(uintptr_t, v + {}); const uint8_t *d = GM_LD(void *, v);\012";
const uint8_t gm_sfhct1r6m1qqo[11] = "gm_ld{}_{}";
const uint8_t gm_sfjsmf1lebgp7[14] = "parse_pattern";
const uint8_t gm_sfk3r5va3vobm[5] = ".env";
const uint8_t gm_sfl0j5tlur0e6[55] = "a function literal is not a value to format (\302\24721.6.1)";
const uint8_t gm_sfna4d5mnmoa8[30] = "merge the `else` and the `if`";
const uint8_t gm_sfpeqbitcbq42[6] = "-tvzf";
const uint8_t gm_sfqvfcch1r23o[175] = "a list or map that grows moves its items to a new block, so a pointer or slice into the old ones dangles; take it again after the call, or keep the index instead of a pointer";
const uint8_t gm_sfr85ju00e9hk[138] = "a line that starts with `.name` continues the previous line (\302\2472.8); to begin a new expression with a variant, name its type: `T.Variant`";
const uint8_t gm_sfusuld9q5ekv[44] = "`, so it cannot be a type argument (\302\24716.1)";
const uint8_t gm_sfvn4unsbtbrh[56] = "the dependency `{}` {}, which gamma.toml does not allow";
const uint8_t gm_sg1s2lngtt92k[13] = "; if (ml == ";
const uint8_t gm_sg2r3pcbg3kr2[32] = "    {} r = {}(NULL, cx, NULL);\012";
const uint8_t gm_sg550i4fp569j[55] = "digit separators `_` must be single and between digits";
const uint8_t gm_sg5n0glcljcci[33] = "gm_format_spec(&{}, {}, {}, {});";
const uint8_t gm_sg682q89tn2cf[19] = "({}.ptr == {}.ptr)";
const uint8_t gm_sg7of7eks8a5u[7] = "method";
const uint8_t gm_sg7ronlh5k7js[84] = "; `free` releases a slice from `make`: release a value from `new` with `destroy(p)`";
const uint8_t gm_sgc7crh43q9tj[6] = "` in ";
const uint8_t gm_sgcku4bq4407l[19] = "`; use one of them";
const uint8_t gm_sgcporqt2gqqg[16] = " deep) (\302\24716.7)";
const uint8_t gm_sgfrcimthamdn[10] = "__s390x__";
const uint8_t gm_sgfufhs3psibd[4] = "Exp";
const uint8_t gm_sggk1pnih9f2m[23] = "(const uint64_t *a) {\012";
const uint8_t gm_sgh1o65rai9bu[8] = "bits = ";
const uint8_t gm_sghh3jr7dlapd[66] = "the template has {}, but {} given (in an instantiation used here)";
const uint8_t gm_sgi6la00bpjt2[15] = "`{}` is a copy";
const uint8_t gm_sgj27kshutcn8[29] = "expected an offset as +HH:MM";
const uint8_t gm_sgmn23so20vv9[33] = "<p>{}:</p>\012<dl class=\"members\">\012";
const uint8_t gm_sgq8hfs47hogb[9] = "(a, b);\012";
const uint8_t gm_sgqm14lko9hkq[75] = "`: parameters are immutable; to change it, copy it into a variable: `v := ";
const uint8_t gm_sgrdu6jn9jtpr[35] = " does not go to an enclosing block";
const uint8_t gm_sgu6lo0f3s7dm[115] = "{} s = __builtin_ia32_paddusb128(({}){}, ({}){{112,112,112,112,112,112,112,112,112,112,112,112,112,112,112,112}});";
const uint8_t gm_sgukm1evmrjal[4] = "\", ";
const uint8_t gm_sh00ruc3m501e[42] = "cannot infer the result type of `!e` here";
const uint8_t gm_sh16qm7deqse5[7] = "{} a{}";
const uint8_t gm_sh1bhfq1aiqkg[6] = ".ptr)";
const uint8_t gm_sh4r0fq5alj61[14] = "needless-bool";
const uint8_t gm_sh57gpir0vvh2[24] = "signed integer or float";
const uint8_t gm_sh7nnj9mbol9t[6] = ".cap)";
const uint8_t gm_shbaullahutpe[37] = "a tuple type cannot contain a spread";
const uint8_t gm_shda201svb9eg[119] = "field `{}` of a `#bits` struct must be `bool`, an integer, an enum with an explicit tag type or another `#bits` struct";
const uint8_t gm_shhtc33mlfd4u[31] = "the name of a foreign function";
const uint8_t gm_shhugap3t1rkg[41] = "`#soa` needs a struct with fields, and `";
const uint8_t gm_shl6ef6if4a86[80] = "function returning `{}` can reach the end of its body without returning a value";
const uint8_t gm_shmljg64c376t[7] = "strlen";
const uint8_t gm_shnp9b6k2mab8[5] = "list";
const uint8_t gm_shrc3j552p60m[9] = "SeekFrom";
const uint8_t gm_shrjcq19uf7hi[78] = "`{}` is not a struct, enum or union, so it has no namespace for `{}` (\302\2477.10)";
const uint8_t gm_shrq42dntcbrd[19] = "kind = GM_K_RESULT";
const uint8_t gm_shsdg9ubh16t2[9] = "gm_fw_{}";
const uint8_t gm_shv04g3m44q7n[17] = "the dependency `";
const uint8_t gm_si413smv36ejf[7] = "</{}>\012";
const uint8_t gm_si79ifa4rrmhl[17] = "parse_case_block";
const uint8_t gm_sidpdvffdra02[14] = "out of memory";
const uint8_t gm_sif59l16kubo3[17] = "`{}` requires {}";
const uint8_t gm_sig2adm7e9t55[79] = "the template numbers its values, so this spread must be a tuple of them, not `";
const uint8_t gm_sighahslvsc1i[11] = "` (\302\24712.7)";
const uint8_t gm_sigup1gvr7a13[5] = " && ";
const uint8_t gm_sihdt3ld7f53j[16] = "GIT_INDEX_FILE=";
const uint8_t gm_sihs6d097ocev[5] = "Rand";
const uint8_t gm_sikpqtja8pqpv[3] = "}\012";
const uint8_t gm_siooblm685vmo[16] = "self-comparison";
const uint8_t gm_siotufd8s66oj[21] = "{} passed, {} failed";
const uint8_t gm_siqfg68f4ud6j[16] = " gm_r = F.ret; ";
const uint8_t gm_sj0uei3j5t44n[24] = "), gm_sview_at(vb, i * ";
const uint8_t gm_sj3lr8nodpfh9[61] = "`..` includes the variants of an enum, and `{}` is not one{}";
const uint8_t gm_sj3ug62t7s271[14] = "%{} = addr {}";
const uint8_t gm_sj4cbut2umg1f[35] = "compile-time evaluation failed: {}";
const uint8_t gm_sj7cc74b29dv3[14] = "WASI_SDK_PATH";
const uint8_t gm_sj9t4d2ku5m56[47] = "this handler has no clause for the operation `";
const uint8_t gm_sjac221bnk353[8] = " #bits(";
const uint8_t gm_sjb8gf8n3vsft[42] = "this continuation needs a value of type `";
const uint8_t gm_sjbhqu0o8ebub[6] = "tests";
const uint8_t gm_sjdk7e5fs4top[6] = ") >= ";
const uint8_t gm_sje4rbc88csdu[7] = "X86_64";
const uint8_t gm_sjgrq0dv175qo[30] = "calls to foreign functions (`";
const uint8_t gm_sjil3d717dq6h[63] = "a format spec has either `0` padding or an alignment, not both";
const uint8_t gm_sjjgdcl2trlee[13] = "improve_flow";
const uint8_t gm_sjlktf1otofg9[10] = "new_frame";
const uint8_t gm_sjlmp2c5i8dip[10] = "store_ptr";
const uint8_t gm_sjmhgc2b6rnks[10] = "(void *)&";
const uint8_t gm_sjmk6gldfn3dv[155] = "a `ctl` operation cannot take a second-class function, since its clause can outlive the fiber that performs it; use a function pointer `^fn(\342\200\246)` (\302\24711.6)";
const uint8_t gm_sjn7r8164ej3q[132] = "`{}` is declared in another module: a function is declared in the namespace of a type in the module that declares the type (\302\2477.10)";
const uint8_t gm_sjog510n2ftg8[6] = "gm.{}";
const uint8_t gm_sjpr4fvui63qj[13] = "(uint64_t){}";
const uint8_t gm_sjqp7nokhg4lk[5] = "); }";
const uint8_t gm_sjrcmga748cdu[24] = "compiler/interp/node.gm";
const uint8_t gm_sjtfkltao8c2o[49] = "internal error: a `ctl` clause finished normally";
const uint8_t gm_sjtmb379rteji[25] = "gm_safe_atomic_swap_ptr(";
const uint8_t gm_sjvb17co9jlff[15] = "<li><a href=\"#";
const uint8_t gm_sk01103sqa2lh[36] = "GM_ST({}, (uint8_t *)&{} + {}, {});";
const uint8_t gm_sk0qegfrnee00[4] = "{}u";
const uint8_t gm_sk2nrl11c01gj[20] = "cannot write {}: {}";
const uint8_t gm_skbgm82aqj3q0[6] = "Fence";
const uint8_t gm_skdp6utdhjvjq[27] = "; (void)gm_safe_check_r(fp";
const uint8_t gm_skgi9mukd7uaa[4] = " <b";
const uint8_t gm_skii82egqlkje[123] = "`x\077` matches only a present value (\302\2479.3); add an arm for `null`, or bind the optional as it is with a bare name (`.V(x)`)";
const uint8_t gm_skoknukg0cv3p[41] = "--one-caller-inline-max-function-size=20";
const uint8_t gm_skq2uj9oi1243[41] = "internal error: no driver for this fiber";
const uint8_t gm_skrdl5pdcve8g[43] = "(gm_node *cx, const void *d, uintptr_t n, ";
const uint8_t gm_skv53e6m2c88s[10] = "a literal";
const uint8_t gm_sl1i90dj8g464[103] = "static inline gm_sptr gm_ga{}(void) {{ return (gm_sptr){{(uintptr_t)gm_g{}, GM_SAFE_FOREIGN_CAP}}; }}\012";
const uint8_t gm_sl2duuimsvf7p[4] = "/{}";
const uint8_t gm_sl538146r80j4[27] = "the offset is out of range";
const uint8_t gm_sl5jkfh6104lp[5] = "file";
const uint8_t gm_sl7doakbaoimv[7] = "this `";
const uint8_t gm_sld9l7nonn4o9[17] = " && env != NULL;";
const uint8_t gm_slhsp4invn4vh[7] = " of a ";
const uint8_t gm_slilkr4rsqrjg[32] = "expected `]` after a table name";
const uint8_t gm_slmlefe4cpf5e[15] = "(..x)` (\302\2476.5)";
const uint8_t gm_sloeu62tmfgqn[9] = "case {}:";
const uint8_t gm_slopv2r8r4od2[5] = "<li>";
const uint8_t gm_sltejl1fekbag[6] = ", &ev";
const uint8_t gm_sltjg0sbhbo73[13] = "static bool ";
const uint8_t gm_slu6nnvsgea2t[41] = "extern {}{} {}({}) __asm__(GM_SYM({}));\012";
const uint8_t gm_slu92ianijdhp[7] = "deinit";
const uint8_t gm_sm2svh9erg1jf[8] = "`try x ";
const uint8_t gm_sm56lhobvb6g5[6] = "names";
const uint8_t gm_sm6ac029silrn[10] = "gm_sbv_{}";
const uint8_t gm_sm7179tmr0nhi[27] = "this compile-time argument";
const uint8_t gm_sm7hp6cgh4jle[6] = "write";
const uint8_t gm_sm8ts7ft09f8h[27] = ", GM_SAFE_FOREIGN_CAP}; }\012";
const uint8_t gm_sm8uf6b4m0n7p[8] = "unit-{}";
const uint8_t gm_sma6ellkcmke6[26] = "` are not ordered (\302\2477.5)";
const uint8_t gm_smaqn3dnro8sl[14] = "clang version";
const uint8_t gm_smb26scn4pkm1[49] = "` unwraps an optional or a result, but this is `";
const uint8_t gm_smb8nsuj9ie93[15] = "untyped-float ";
const uint8_t gm_smbgfcmcr0r8n[11] = "` (\302\24717.4)";
const uint8_t gm_smbls870q1nm0[16] = "integer literal";
const uint8_t gm_smfsg9nudphci[118] = "`{}` has a variant with a payload, which a tag alone cannot give; only a simple enum is made from an integer (\302\2475.11)";
const uint8_t gm_smhjrt0kub63u[15] = "gm_stack_limit";
const uint8_t gm_smjvp084v6i1p[3] = ",\012";
const uint8_t gm_smk6fmrgs1hnc[6] = "gm_hl";
const uint8_t gm_smpde4t8bsefo[14] = ", kind: {} }}";
const uint8_t gm_smpmbscbko3gk[4] = "mul";
const uint8_t gm_smqhtg33814q9[23] = "this assertion message";
const uint8_t gm_smror2m9tsk7v[8] = "branch=";
const uint8_t gm_smveofvji3v9j[27] = "((gm_sptr){(uintptr_t)gm_g";
const uint8_t gm_sn275ucdkgsk6[82] = "static {} {};\012static int gm_xt{}(gm_node *cx) {{ (void)cx; {} = {}; return 0; }}\012";
const uint8_t gm_sn35ih51dmdii[45] = "` takes no arguments and is written once: `#";
const uint8_t gm_sn3osb5mv0jn7[28] = "` is used after a call of `";
const uint8_t gm_sn4utba4jl66l[9] = "rev `{}`";
const uint8_t gm_sn5k2cp73cmi0[59] = "gm_fiber *{} = gm_fiber_new(inst->fw, {}, {}, {}, {}, {});";
const uint8_t gm_snbb2gfh3k17u[26] = "message body is too large";
const uint8_t gm_sng74f4gmsb1a[41] = "`{}` is not a parameter of `{}` (\302\24715.7)";
const uint8_t gm_snjq35j2j9d3c[113] = "`{}` and `{}` might be the same effect for some type arguments, so performing either would be ambiguous (\302\24716.6)";
const uint8_t gm_snkicgjk51hem[13] = ".data, gm_bc";
const uint8_t gm_so05t2goj6895[24] = "])(n->env, n->hctx, n, ";
const uint8_t gm_so2kq3p0d6524[32] = ")));\012    gm_safe_frame_cap fc_l";
const uint8_t gm_so43rnba8j5pb[35] = "(({})(({}) & ((({})1 << {}) - 1)))";
const uint8_t gm_so44j4cr69vhs[16] = "missing newName";
const uint8_t gm_so4pbfab3r5oj[39] = "expected `,` or `}` in an inline table";
const uint8_t gm_so5p8rnf116kd[34] = "(gm_sview){(const uint8_t *)&r + ";
const uint8_t gm_so6vnjso26a5e[9] = "    {},\012";
const uint8_t gm_so77flgm8klar[52] = "this `match` is not exhaustive: `{}` is not covered";
const uint8_t gm_so7qmna0fo4so[6] = "#line";
const uint8_t gm_so7svtiv1a8q1[5] = "h = ";
const uint8_t gm_soah6d9unb7uo[32] = "static GM_HUGE_FN __attribute__";
const uint8_t gm_soc54rohqhn3p[24] = "    {} gm_gr = {}({});\012";
const uint8_t gm_socknrofaf9dl[22] = "(const void *)&{}[{}]";
const uint8_t gm_soechff4t3q96[9] = "url = {}";
const uint8_t gm_sog2vuuvk361m[22] = "    return {}(a, b);\012";
const uint8_t gm_sokol7c4qt12p[6] = ", 0, ";
const uint8_t gm_solksblcvl3qp[11] = "make_frame";
const uint8_t gm_soogmlptfncs1[12] = "build_write";
const uint8_t gm_soreld657hea2[25] = "a number, for `+` or `0`";
const uint8_t gm_sos7rilr21per[7] = "rename";
const uint8_t gm_sottk452c14qm[56] = "`#link_name` takes the symbol name: `#link_name(\"sym\")`";
const uint8_t gm_sp13ju5l53585[24] = "replace the `if` with `";
const uint8_t gm_sp21r812mg46a[4] = "///";
const uint8_t gm_sp4l42tpo6btg[11] = "refs/heads";
const uint8_t gm_sp625mljmvm7d[11] = "parse_item";
const uint8_t gm_sp6f2rgoi8toe[7] = "cflags";
const uint8_t gm_sp6kchj0tqlt4[15] = "this alignment";
const uint8_t gm_sp75410cl55v2[13] = "enum gm_dv{}";
const uint8_t gm_sp7ec3ksfdilk[5] = ".git";
const uint8_t gm_sp8jfj95g4f47[7] = " = {}\012";
const uint8_t gm_spajg3q27hr58[15] = ") / (intptr_t)";
const uint8_t gm_spdntfv7vkd2t[17] = "GM_TEMP_BYTES);\012";
const uint8_t gm_spg4d1df6jnji[7] = "type `";
const uint8_t gm_spj9rva8kb5ar[3] = " {";
const uint8_t gm_spjfgtrrvac57[14] = "cannot read `";
const uint8_t gm_spkmab860bh4d[9] = "(_Bool)(";
const uint8_t gm_splv67uudsbdi[23] = "  note: {} ({}:{}:{})\012";
const uint8_t gm_spm4139orpkvm[10] = ") return ";
const uint8_t gm_spp0mb1aidgi1[13] = " :: import \"";
const uint8_t gm_spskd7qirpoe3[25] = "expected a type argument";
const uint8_t gm_spsmb3vs9hclh[14] = "@{}_value({})";
const uint8_t gm_sq1rqv8ou3vsv[14] = "release_facts";
const uint8_t gm_sq3jr80otu7tj[3] = ")~";
const uint8_t gm_sq3oimi1i4re9[27] = "memset(&{}, 0, sizeof {});";
const uint8_t gm_sq46ggh5ab6k1[20] = "gm_safe_ptr_tag({})";
const uint8_t gm_sq5ab39u4btdn[41] = "br @{} does not go to an enclosing block";
const uint8_t gm_sq5p8t05ccn5h[24] = "expected an effect name";
const uint8_t gm_sq74a8ckacjn2[41] = "`{}` is not a C-compatible type (\302\24719.1)";
const uint8_t gm_sq99f4u8gmi6n[28] = "\012Next steps:\012    gamma run ";
const uint8_t gm_sqa6gfa8omk7o[4] = "i32";
const uint8_t gm_sqbuqmutur6lc[16] = "loop_tail_calls";
const uint8_t gm_sqc2or5f1575b[31] = "gm_mix_float(h, (double)GM_LD(";
const uint8_t gm_sqcj2s8m7mpqj[38] = "(uint8_t)(__builtin_signbit({}) != 0)";
const uint8_t gm_sqdjjj1odavib[34] = "`continue` can only target a loop";
const uint8_t gm_sqdlvct4e14ug[65] = "`{}(\342\200\246)` is a conversion, which takes exactly one value (\302\2476.5)";
const uint8_t gm_sqdvt3ooptrnc[5] = "_i, ";
const uint8_t gm_sqen1asili489[52] = "tag value {} of `{}` does not fit the tag type `{}`";
const uint8_t gm_sqfc0qpl56rfm[7] = "length";
const uint8_t gm_sqh06nbksvl8i[17] = "package `{}`: {}";
const uint8_t gm_sqi8p231a61h6[12] = "the variant";
const uint8_t gm_sqjlosotosjfp[18] = ")) return false;\012";
const uint8_t gm_sqmdp2p6trv1l[18] = "nested too deeply";
const uint8_t gm_sqme2g4a016kr[86] = "`.make(n)` leaves the elements uninitialized, which requires a plain-data type, but `";
const uint8_t gm_sqnathr6pbque[38] = "{} (\302\261 {:.1}%, {} samples of {} runs)";
const uint8_t gm_sqnf6qh8bibsu[18] = "` declares it too";
const uint8_t gm_sqqtsglgb4lu3[28] = "cannot ask the C compiler `";
const uint8_t gm_sqs53tta31njn[41] = "{}->fn = {}; {}->cx = inst->fw->body_cx;";
const uint8_t gm_squ1rl0dbtrtr[59] = "the handler of `{}` performed here is not known statically";
const uint8_t gm_squ28hiip8ira[13] = "    gm_sptr ";
const uint8_t gm_sr499ju9p7ks2[23] = "pre-release identifier";
const uint8_t gm_sr899mamktpvo[7] = "uninit";
const uint8_t gm_sra71lq51089p[33] = "(size_t)__builtin_popcountll({})";
const uint8_t gm_sref3vm42341v[63] = "gm_sview {} = gm_safe_mem_view({}, gm_safe_bytes({}, {}), {});";
const uint8_t gm_sreprot2s508e[3] = ":q";
const uint8_t gm_srfcp96u5v1ui[37] = "`@hash` of this type at compile time";
const uint8_t gm_srhrn3fa70ni4[38] = "__atomic_load_n({}, __ATOMIC_RELAXED)";
const uint8_t gm_sri1evmj58dr5[5] = "end ";
const uint8_t gm_sri6fceeqvrql[19] = "\012pub arch :: Arch.";
const uint8_t gm_srj9vrlard0qi[14] = "#soa []const ";
const uint8_t gm_srlpdrobo1i0e[38] = "the function has no parameter named `";
const uint8_t gm_srp6tpaiaeunu[8] = "->env, ";
const uint8_t gm_srplcc0p49iui[9] = "contents";
const uint8_t gm_srq5utruoa2v3[28] = " *)req; gm_node *n = r->n; ";
const uint8_t gm_srr265jubn979[13] = "GM_TRUNC({})";
const uint8_t gm_srru08fvlq5r0[19] = "    return memcmp(";
const uint8_t gm_srru5vqet7hl3[11] = "instrument";
const uint8_t gm_srtm6s969i45s[22] = "`@hash` of this value";
const uint8_t gm_sru7itami12tv[8] = " len {}";
const uint8_t gm_ss2v2ursd8pms[4] = "n{}";
const uint8_t gm_ss42hvrprenkk[26] = "; { gm_node *f = gm_find(";
const uint8_t gm_ss558hlhv1kah[31] = "` is not a valid C symbol name";
const uint8_t gm_ss7o0fh7vmtvb[20] = "` does not take a `";
const uint8_t gm_ss8em0v7lfkr2[43] = "not supported by the native back end yet: ";
const uint8_t gm_sse16dr2qj0im[3] = "pr";
const uint8_t gm_ssfg877iegnma[4] = "- `";
const uint8_t gm_ssga7g3v3nnl7[10] = "benchmark";
const uint8_t gm_ssgi5pf7b3d3h[33] = "{}#define GM_RT_SEPARATE 1\012{}\012{}";
const uint8_t gm_ssj8r83l87dr2[16] = "fs_set_modified";
const uint8_t gm_ssk8mqd1u6nn7[52] = "`in` needs a range, array, slice or tuple, not `{}`";
const uint8_t gm_sslm2oq18gln3[6] = " (\302\261 ";
const uint8_t gm_sso6pgmtg5r11[3] = "(!";
const uint8_t gm_ssoop4uttr1t0[43] = "struct {} *gm_Fp = (struct {} *)fb->frame;";
const uint8_t gm_sspjpttikh668[27] = " != 0) gm_trap_misaligned(";
const uint8_t gm_ssqglqhjvmqos[4] = "];\012";
const uint8_t gm_ssqt22rph287b[4] = "i64";
const uint8_t gm_ssv5povjldd7c[3] = ")\012";
const uint8_t gm_st7se8tk1b317[23] = "gm_sptr {}[] = {{{}}};";
const uint8_t gm_st803nqm7iok0[17] = "to close `cont(`";
const uint8_t gm_st9f93lco88fg[3] = "/.";
const uint8_t gm_st9mtka6mhfd9[29] = " = gm_safe_stack_push(&gm_bf";
const uint8_t gm_sta73b3lmod6c[30] = " m; memset(&m, 0, sizeof m);\012";
const uint8_t gm_stafskn6bv24f[2] = "d";
const uint8_t gm_stevggi5tvq7c[18] = "instantiated here";
const uint8_t gm_sti3dlq1ol3rp[77] = "static bool {}(gm_sptr code, void *env, gm_node *cx, gm_sptr d, uintptr_t n)";
const uint8_t gm_sti3uf1in4h6r[22] = "    {} gm_ga{} = {};\012";
const uint8_t gm_stmg18u2tvso0[18] = "gm_frame_overflow";
const uint8_t gm_sto310q1gi1de[12] = "underscore\012";
const uint8_t gm_sto6ssj6r66e3[30] = "conflicting requirements for ";
const uint8_t gm_sto8li44rv2ou[8] = "a tuple";
const uint8_t gm_stqplj9i5b38b[28] = "control character in string";
const uint8_t gm_stsft9ek0152p[31] = "gm_safe_check_out({}, {}, {});";
const uint8_t gm_stshdb5m6rl63[5] = "] \077 ";
const uint8_t gm_stsr1tpfadro2[15] = "/proc/self/exe";
const uint8_t gm_stu0uvs5p21oc[17] = "cannot read CC: ";
const uint8_t gm_stugmrojdno85[6] = "const";
const uint8_t gm_stvci3fthpt8h[47] = "gm_trap(\"no match arm matched the scrutinee\", ";
const uint8_t gm_su8nnhdqkf7vp[15] = "(uint32_t *)fp";
const uint8_t gm_sua0n2tdbtos7[40] = "excessive number of version comparators";
const uint8_t gm_sub7l8h1sjc33[12] = "` is used (";
const uint8_t gm_suc4qnmfafm5d[4] = "  v";
const uint8_t gm_sucoj11hr978o[14] = "the operation";
const uint8_t gm_sue4ionbe9lgh[21] = "compiler/eval/ops.gm";
const uint8_t gm_suftl0kath3th[21] = "), GM_LD(uintptr_t, ";
const uint8_t gm_sujqb5peare4g[6] = "not (";
const uint8_t gm_suklu1i9clb5l[48] = "invalid memory access: null pointer dereference";
const uint8_t gm_summega2vonc9[6] = "{}{}\012";
const uint8_t gm_suqsoolo29or4[24] = "ratio: zero denominator";
const uint8_t gm_suuq26jjqhul4[7] = "int8_t";
const uint8_t gm_suvdbfrf7ic6c[10] = "` (\302\2477.8)";
const uint8_t gm_suvqp6gfgf12d[127] = "targets a machine without `__int128`, which the C back end needs (clang has it on 32-bit targets too; gcc only on 64-bit ones)";
const uint8_t gm_sv0fp97skuiju[3] = "sv";
const uint8_t gm_sv2qh30031o3v[5] = "tir ";
const uint8_t gm_sv397f5vej3g7[30] = "cannot compare `{}` with `{}`";
const uint8_t gm_sv44r8pinka4e[13] = "needless-pub";
const uint8_t gm_sv8lr20bqpljh[12] = "`{}` clause";
const uint8_t gm_sv9r24hv88dfr[33] = "native: not a relocation of COFF";
const uint8_t gm_svb0o9boa5j7e[29] = "    GM_ST(uint32_t, loc.b + ";
const uint8_t gm_svbftsm94r0bv[7] = "(\342\200\246)`";
const uint8_t gm_svdodmni8et3b[15] = "this condition";
const uint8_t gm_sveguffvp7vd6[15] = ")GM_PTR_UNTAG(";
const uint8_t gm_svfn64lgobnrm[48] = "`: a method call must find exactly one (\302\2477.10)";
const uint8_t gm_svi6c6nnkemmt[13] = "subdir = {}\012";
const uint8_t gm_svibd635thud3[12] = "remove_dead";
const uint8_t gm_svkk03nujpn4k[8] = "gm_pow_";
const uint8_t gm_svl13be5ca8rt[5] = "Wasi";
const uint8_t gm_svpf3kbht0fr3[14] = "GM_COVER({});";
const uint8_t gm_svs91tvrok38m[7] = " = 0; ";
const uint8_t gm_svu77b52s0646[10] = "heap_part";
const uint8_t gm_svutc5hf6cgiv[2] = "e";
const uint8_t gm_svvf5qhjb1oan[11] = "debug-only";
const void *const gm_cgd1khc5sal[4] __attribute__((aligned(8))) = {(const void *)((void *)gm_f_heap_alloc_3fj7sbi), (const void *)((void *)gm_f_heap_resize_493jqcr), (const void *)((void *)gm_f_heap_free_5m809t7), (const void *)((void *)gm_f_heap_remap_c8h22n9)};
void *const gm_hd3t1u951rul_seekqe9[] = {(void *)gm_dt3t1u951rul_seekqe9_0, (void *)gm_dt3t1u951rul_seekqe9_1};
void *const gm_hl5d2pdimfj1_sso7d0d[] = {(void *)gm_f_for_body_d6q592e_sso7d0d};
void *const gm_hl6q8d6alfsa[] = {(void *)gm_f_for_body_fiq7rf4};
void *const gm_hlfhtq9vee81_sso7d0d[] = {(void *)gm_f_for_body_48j23nk_sso7d0d};
void *const gm_hlkh6elnidvb_sso7d0d[] = {(void *)gm_f_for_body_7vg4st5_sso7d0d};
void *const gm_hlkhfo3tqf44[] = {(void *)gm_f_for_body_ur77iss};
void *const gm_hlqsc89159l1[] = {(void *)gm_f_current_entt2ho, (void *)gm_f_exhausted_rvvnnor};
