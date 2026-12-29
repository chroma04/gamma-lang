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
typedef struct { const void *f0; const void *f1; const void *f2; uint8_t f3[8]; } gm_cjlj93gp0or_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_clkdg6jbli4_t;
typedef struct gm_cs6mnftt383dnt { void * f0; void * f1; } gm_cs6mnftt383dnt;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
_Static_assert(sizeof(gm_cs6mnftt383dnt) == 16 && _Alignof(gm_cs6mnftt383dnt) == 8 && offsetof(gm_cs6mnftt383dnt, f0) == 0 && offsetof(gm_cs6mnftt383dnt, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; int64_t f2; uint32_t f3; uint8_t pe[4]; } gm_t5j14m8ru132p;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { gm_t3mf58gv9kf3n f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; } gm_tjt4ka19str13;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
typedef struct { gm_b16_8 a[1]; } gm_tpmdr2hmdhsqr;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; } f1; } gm_ttln0d0hd70en;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_th2lqbo77pvsc f2; uint8_t f3; uint8_t f4; uint8_t f5; uint8_t pe[5]; } gm_t23p152isb72d;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tnpifv20irnph v0; } f1; } gm_t5ghc3lnpmg2h;
_Static_assert(sizeof(gm_t5j14m8ru132p) == 32 && _Alignof(gm_t5j14m8ru132p) == 8 && offsetof(gm_t5j14m8ru132p, f0) == 0 && offsetof(gm_t5j14m8ru132p, f1) == 8 && offsetof(gm_t5j14m8ru132p, f2) == 16 && offsetof(gm_t5j14m8ru132p, f3) == 24, "layout of `FileInfo`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_tibupt4dmcqai v1; } f1; } gm_te2n4j2vtm53d;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tnpifv20irnph v0; gm_tud7oovfvnf43 v1; } f1; } gm_tflfe6l4hnrb7;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tnpifv20irnph v0; gm_b16_8 v1; } f1; } gm_ti9v8ce4a1rnh;
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_t5j14m8ru132p v1; } f1; } gm_tih6h4avv5nrb;
_Static_assert(sizeof(gm_tjt4ka19str13) == 48 && _Alignof(gm_tjt4ka19str13) == 8 && offsetof(gm_tjt4ka19str13, f0) == 0 && offsetof(gm_tjt4ka19str13, f1) == 16 && offsetof(gm_tjt4ka19str13, f2) == 24 && offsetof(gm_tjt4ka19str13, f3) == 32 && offsetof(gm_tjt4ka19str13, f4) == 40, "layout of `Arena`");
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; } gm_tl7hpf5nlilqq;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpmdr2hmdhsqr) == 16 && _Alignof(gm_tpmdr2hmdhsqr) == 8 && offsetof(gm_tpmdr2hmdhsqr, a) == 0, "layout of `[1]string`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tnpifv20irnph v0; gm_t9qkh0rsooc8d v1; } f1; } gm_tr9p0al4uuts6;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_trqfvmjtt4sij v1; } f1; } gm_ttevl7jqjigkp;
_Static_assert(sizeof(gm_ttln0d0hd70en) == 12 && _Alignof(gm_ttln0d0hd70en) == 4 && offsetof(gm_ttln0d0hd70en, f0) == 0 && offsetof(gm_ttln0d0hd70en, f1) == 4, "layout of `IoError!()`");
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
_Static_assert(sizeof(gm_t23p152isb72d) == 56 && _Alignof(gm_t23p152isb72d) == 8 && offsetof(gm_t23p152isb72d, f0) == 0 && offsetof(gm_t23p152isb72d, f1) == 16 && offsetof(gm_t23p152isb72d, f2) == 24 && offsetof(gm_t23p152isb72d, f3) == 48 && offsetof(gm_t23p152isb72d, f4) == 49 && offsetof(gm_t23p152isb72d, f5) == 50, "layout of `Args`");
_Static_assert(sizeof(gm_t5ghc3lnpmg2h) == 24 && _Alignof(gm_t5ghc3lnpmg2h) == 8 && offsetof(gm_t5ghc3lnpmg2h, f0) == 0 && offsetof(gm_t5ghc3lnpmg2h, f1) == 8, "layout of `Failure!()`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tnpifv20irnph v0; gm_t23p152isb72d v1; } f1; } gm_t9mf4erbhfipo;
_Static_assert(sizeof(gm_te2n4j2vtm53d) == 32 && _Alignof(gm_te2n4j2vtm53d) == 8 && offsetof(gm_te2n4j2vtm53d, f0) == 0 && offsetof(gm_te2n4j2vtm53d, f1) == 8, "layout of `IoError!Entry`");
_Static_assert(sizeof(gm_tflfe6l4hnrb7) == 88 && _Alignof(gm_tflfe6l4hnrb7) == 8 && offsetof(gm_tflfe6l4hnrb7, f0) == 0 && offsetof(gm_tflfe6l4hnrb7, f1) == 8, "layout of `Failure!Module`");
_Static_assert(sizeof(gm_ti9v8ce4a1rnh) == 24 && _Alignof(gm_ti9v8ce4a1rnh) == 8 && offsetof(gm_ti9v8ce4a1rnh, f0) == 0 && offsetof(gm_ti9v8ce4a1rnh, f1) == 8, "layout of `FormatError!string`");
_Static_assert(sizeof(gm_tih6h4avv5nrb) == 40 && _Alignof(gm_tih6h4avv5nrb) == 8 && offsetof(gm_tih6h4avv5nrb, f0) == 0 && offsetof(gm_tih6h4avv5nrb, f1) == 8, "layout of `IoError!FileInfo`");
_Static_assert(sizeof(gm_tl7hpf5nlilqq) == 56 && _Alignof(gm_tl7hpf5nlilqq) == 8 && offsetof(gm_tl7hpf5nlilqq, f0) == 0 && offsetof(gm_tl7hpf5nlilqq, f1) == 16, "layout of `Fix`");
_Static_assert(sizeof(gm_tr9p0al4uuts6) == 24 && _Alignof(gm_tr9p0al4uuts6) == 8 && offsetof(gm_tr9p0al4uuts6, f0) == 0 && offsetof(gm_tr9p0al4uuts6, f1) == 8, "layout of `Failure!Format`");
_Static_assert(sizeof(gm_ttevl7jqjigkp) == 48 && _Alignof(gm_ttevl7jqjigkp) == 8 && offsetof(gm_ttevl7jqjigkp, f0) == 0 && offsetof(gm_ttevl7jqjigkp, f1) == 8, "layout of `IoError!List(string)`");
_Static_assert(sizeof(gm_t9mf4erbhfipo) == 64 && _Alignof(gm_t9mf4erbhfipo) == 8 && offsetof(gm_t9mf4erbhfipo, f0) == 0 && offsetof(gm_t9mf4erbhfipo, f1) == 8, "layout of `Failure!Args`");
struct gm_fr_allocator_5m783ja {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_command_g3pch81 {
    gm_frame h;
    gm_tjt4ka19str13 l1; /* a */
    gm_t23p152isb72d l3; /* opts */
    uint8_t ret;
    uint8_t w0;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lnd8ckc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_nhbtm4l_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s9v1s1r {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_vogsd72 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extension_puphqf9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fail_pivoe8l {
    gm_frame h;
    gm_tnpifv20irnph ret;
};
struct gm_fr_fn_4nfao5j {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_m887vol {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_for_body_terksaa {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_2bs6k7l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3bbfhut {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9qajkj8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ahgk48j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c0gif0c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_d801g52 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ef8uogu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_iloh1jc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_j0ggm04 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jdgr48v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_kk1cd25 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_nrsk0e3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_uaq30dv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_gm_files_aveniip {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* files */
    gm_ti9v8ce4a1rnh ret;
};
struct gm_fr_has_extension_n51380n {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_dir_6sd3mnh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_file_tcuv9rv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_join_e7fm1oo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_library_path_ug8r5d5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_list_5msmod6_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_jvj6adl {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_t8cfb6m {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_load_modules_bbfd7i6 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* one */
    gm_trqfvmjtt4sij l5; /* dirs */
    gm_trqfvmjtt4sij l7; /* modules */
    gm_ti9v8ce4a1rnh ret;
};
struct gm_fr_module_dirs_jhoml99 {
    gm_frame h;
    gm_b16_8 l0; /* dir */
    gm_trqfvmjtt4sij l3; /* subs */
    gm_t5ghc3lnpmg2h ret;
    gm_b0_1 w0;
};
struct gm_fr_new_jr5ejs0 {
    gm_frame h;
    gm_tjt4ka19str13 ret;
};
struct gm_fr_output_files_u8nkud3 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* files */
    gm_tud7oovfvnf43 l7; /* m */
    gm_trqfvmjtt4sij l8; /* index */
    gm_b16_8 ret;
};
struct gm_fr_parse_args_o270pn4 {
    gm_frame h;
    gm_t23p152isb72d l2; /* opts */
    gm_t9mf4erbhfipo ret;
};
struct gm_fr_parse_format_o3drctc {
    gm_frame h;
    gm_tr9p0al4uuts6 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_hqq21k6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_klvfmse {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vhbtmrs_2 {
    gm_frame h;
    gm_tud7oovfvnf43 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_6kf69gp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_7vbp7tk_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_998broi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_render_index_9evpnq7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_render_module_pura37a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_root_name_oq0k9a2 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* parts */
    gm_tl7hpf5nlilqq l6; /* split */
    gm_ti9v8ce4a1rnh ret;
};
struct gm_fr_run_with_j62jjet {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* warnings */
    gm_tud7oovfvnf43 l5; /* m */
    gm_t5ghc3lnpmg2h ret;
};
struct gm_fr_skipped_dir_orfng8m {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_sort_skeree7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_stable_sort_by_19vd0ek {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_trim_end_2059dot {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_write_9nb6lp1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_cdouvhd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_file_mc7vutu {
    gm_frame h;
    gm_t5ghc3lnpmg2h ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_allocator_5m783ja(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_brief_modules_3bdbvtr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_brief_modules_3bdbvtr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_command_g3pch81(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_core_root_d5ufjkm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_core_root_d5ufjkm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void gm_f_deinit_sejdpqv(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_50denkn(gm_toe5fmr3vvf4d a0);
__attribute__((aligned(4))) void gm_f_dir_gm_files_0s2opd8(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_dir_gm_files_0s2opd8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lnd8ckc(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_nhbtm4l_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s9v1s1r(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_entries_44o5n9f_s62vc53(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_entries_44o5n9f_sr88c6d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_extension_puphqf9(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_fail_pivoe8l(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_file_name_em7v8lv(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_file_name_em7v8lv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_file_stem_v6vrs6i(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_file_stem_v6vrs6i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_4nfao5j(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_m887vol(void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_terksaa(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_terksaa_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2bs6k7l(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2bs6k7l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3bbfhut(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3bbfhut_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qajkj8(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qajkj8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0gif0c(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0gif0c_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d801g52(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d801g52_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ef8uogu(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ef8uogu_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iloh1jc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j0ggm04(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j0ggm04_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jdgr48v(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jdgr48v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kk1cd25(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kk1cd25_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nrsk0e3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nrsk0e3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uaq30dv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_gm_files_aveniip(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_gm_files_aveniip_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_has_extension_n51380n(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_has_extension_n51380n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_html_index_rfen8qq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_html_index_rfen8qq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_html_module_aegjhhp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_html_module_aegjhhp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_introsort_r6p6ckl(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_dir_6sd3mnh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_tcuv9rv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_e7fm1oo(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_e7fm1oo_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_library_path_ug8r5d5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_library_path_ug8r5d5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_list_5msmod6_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5msmod6_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jvj6adl(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jvj6adl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_t8cfb6m(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_t8cfb6m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_load_module_qmml7un(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_load_module_qmml7un_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_load_modules_bbfd7i6(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_load_modules_bbfd7i6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_make_dir_all_q6phjan(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_markdown_index_lbn6i7f(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_markdown_index_lbn6i7f_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_markdown_module_np7eu1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_markdown_module_np7eu1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_merge_sort_ptva9nf(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_missing_6dl2vil(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_missing_6dl2vil_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_module_dirs_jhoml99(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) void gm_f_module_dirs_jhoml99_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_new_jr5ejs0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_normalize_bch4n2l(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_normalize_bch4n2l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_output_files_u8nkud3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_output_files_u8nkud3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) void gm_f_parent_lk0iero(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parent_lk0iero_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_args_o270pn4(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_args_o270pn4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_format_o3drctc(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_format_o3drctc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hqq21k6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hqq21k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_klvfmse(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_klvfmse_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vhbtmrs_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vhbtmrs_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_quicksort_8s8kkp8(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6kf69gp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6kf69gp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7vbp7tk_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7vbp7tk_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_998broi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_998broi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_render_index_9evpnq7(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_render_index_9evpnq7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_render_module_pura37a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_render_module_pura37a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, const void * a2);
__attribute__((aligned(4))) void gm_f_root_name_oq0k9a2(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_root_name_oq0k9a2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_run_with_j62jjet(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_run_with_j62jjet_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_skipped_dir_orfng8m(gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_sort_skeree7(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_split_cbk4ks8(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_split_cbk4ks8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_stable_sort_by_19vd0ek(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_std_root_rbsgjs4(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_std_root_rbsgjs4_sso7d0d(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_strip_prefix_b4949s8(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_2059dot(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_2s9sjo2(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_working_dir_dj7eq93(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_working_dir_dj7eq93_sso7d0d(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_9nb6lp1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_9nb6lp1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_write_all_o8ucaji(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cdouvhd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cdouvhd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) void gm_f_write_file_mc7vutu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_write_file_mc7vutu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline bool gm_lt0iqiubfm7e(const uint8_t *a, const uint8_t *b);
GM_NOINLINE void gm_pf0nmuupvugn(gm_node *cx, gm_b16_8 a, const char *file, uint32_t line, uint32_t col);
GM_NOINLINE void gm_pfmaojsuds6a(gm_node *cx, gm_b16_8 a, const char *file, uint32_t line, uint32_t col);
extern const uint8_t gm_c5c4j291k0n[1] __attribute__((aligned(1)));
extern const gm_cjlj93gp0or_t gm_cjlj93gp0or[1] __attribute__((aligned(8)));
extern const gm_clkdg6jbli4_t gm_clkdg6jbli4[1] __attribute__((aligned(8)));
extern void *const gm_hd3t1u951rul[];
extern void *const gm_hl6s5gct9vkh[];
extern void *const gm_hl6s5gct9vkh_sso7d0d[];
extern const uint8_t gm_s1djo7fpeeqnt[11];
extern const uint8_t gm_s1r2hqmnh3o3j[16];
extern const uint8_t gm_s3a1oio07ri1p[3];
extern const uint8_t gm_s3m5ql5voef28[6];
extern const uint8_t gm_s3nde7fi3fml1[8];
extern const uint8_t gm_s3tq0it1q02n5[56];
extern const uint8_t gm_s4chbmodjkinv[7];
extern const uint8_t gm_s4ehfliahvei9[6];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s65qt8qo64cje[3];
extern const uint8_t gm_s66tm1dhbrd58[5];
extern const uint8_t gm_s7bpqsd6i8gc3[15];
extern const uint8_t gm_s816ceel7tvfh[18];
extern const uint8_t gm_s85q0hfg1arf2[38];
extern const uint8_t gm_s8sv6qdepk5ba[4];
extern const uint8_t gm_s93qviqoij24b[31];
extern const uint8_t gm_s9646k6ls9lbt[51];
extern const uint8_t gm_s9loa14tklecu[3];
extern const uint8_t gm_sbgl5dgur8udg[7];
extern const uint8_t gm_sbqk0qmd2ampu[37];
extern const uint8_t gm_sc37tjaf38s71[9];
extern const uint8_t gm_sf20puqngp9vm[9];
extern const uint8_t gm_sffd7ppku35fr[10];
extern const uint8_t gm_sgktm44r9e4ua[6];
extern const uint8_t gm_shqn2dgvujf5o[13];
extern const uint8_t gm_si3f75dnj7pb9[26];
extern const uint8_t gm_sisjhd4gebqhp[25];
extern const uint8_t gm_siupt3h9siv5v[10];
extern const uint8_t gm_sjef1iqti8f5h[5];
extern const uint8_t gm_sk04qg20jmac0[4];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl88m8js9368j[39];
extern const uint8_t gm_sm06nsg0msdgd[9];
extern const uint8_t gm_snenkhfev166s[3];
extern const uint8_t gm_snoai0j6d9u36[7];
extern const uint8_t gm_soohe0i8iafj3[20];
extern const uint8_t gm_sovuv2u21g5ui[53];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src5bc4unh0r6k6[];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcip69en21ht7v[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const uint8_t gm_st3p5nb1e6cc8[5];
extern const uint8_t gm_st85s3r88gecq[14];
extern const uint8_t gm_strcbt1c3upss[4];
extern const uint8_t gm_sv61f25m0b9gs[4];
extern const gm_tmpl gm_tpl7ll3166bkl17;
extern const gm_tmpl gm_tple75bobdc6q0g;
extern const gm_tmpl gm_tplhkjcpttbsqt0;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tpll733hu18149l;
extern const gm_tmpl gm_tpll738pfnpjq8c;
extern const gm_tmpl gm_tpllqbinchipsao;
extern const gm_tmpl gm_tploa81ch7hbsd0;
extern const gm_tmpl gm_tplqipe054or34v;
extern const gm_tmpl gm_tpls7s61lfbg9l6;
extern const gm_tmpl gm_tplscq8dbtjfamh;
extern const gm_tmpl gm_tplsogg2sp0m9p9;
extern const gm_tmpl gm_tpltdbm1hrk9ig9;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_allocator_5m783ja(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_allocator_5m783ja F;
    void * gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    void * t4 = (void *)((uint8_t *)gm_cjlj93gp0or);
    gm_t3mf58gv9kf3n t5;
    GM_ST(void *, ((uint8_t *)&t5 + 0), t3);
    GM_ST(void *, ((uint8_t *)&t5 + 8), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
gm_fprop:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lnd8ckc(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lnd8ckc F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_nhbtm4l_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_nhbtm4l_2 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s9v1s1r(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s9v1s1r F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_vogsd72 F;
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
        gm_b0_1 t16 = gm_f_regrow_0jmnnpk((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 16);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_vogsd72 F;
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
        gm_b0_1 t16 = gm_f_regrow_0jmnnpk_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 16);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_extension_puphqf9(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_extension_puphqf9 F;
    gm_t9qkh0rsooc8d gm_l0; /* f */
    GM_STACK_CHECK_SHALLOW(&F, 101u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)0ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7;
            GM_ST(void *, (uint8_t *)&t7, (void *)(gm_s9loa14tklecu));
            GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(2));
            gm_l1 = t7;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)1ULL));
            if (!t9) {
                goto gm_lb3;
            }
            gm_b16_8 t10;
            GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sjef1iqti8f5h));
            GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(4));
            gm_l1 = t10;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 45, 41);
    }
gm_lb1:;
    gm_b16_8 t11 = gm_l1;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_fail_pivoe8l(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fail_pivoe8l F;
    gm_b16_8 gm_l0; /* message */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fn_4nfao5j(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_4nfao5j F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    void * t4 = gm_l1;
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)t4));
    uint8_t t6 = (uint8_t)gm_lt0iqiubfm7e(((uint8_t *)&t3), ((uint8_t *)&t5));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fn_m887vol(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_m887vol F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    void * t4 = gm_l1;
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)t4));
    uint8_t t6 = (uint8_t)gm_lt0iqiubfm7e(((uint8_t *)&t3), ((uint8_t *)&t5));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2bs6k7l(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_2bs6k7l F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl88m8js9368j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpll738pfnpjq8c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2bs6k7l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_2bs6k7l F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl88m8js9368j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpll738pfnpjq8c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3bbfhut(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3bbfhut F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf20puqngp9vm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tploa81ch7hbsd0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3bbfhut_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3bbfhut F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf20puqngp9vm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tploa81ch7hbsd0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qajkj8(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9qajkj8 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_st85s3r88gecq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7ll3166bkl17), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qajkj8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9qajkj8 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_st85s3r88gecq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7ll3166bkl17), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ahgk48j F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3m5ql5voef28));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tple75bobdc6q0g), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ahgk48j F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3m5ql5voef28));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tple75bobdc6q0g), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0gif0c(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_c0gif0c F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0gif0c_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_c0gif0c F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d801g52(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_d801g52 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4ehfliahvei9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsogg2sp0m9p9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d801g52_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_d801g52 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4ehfliahvei9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsogg2sp0m9p9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ef8uogu(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ef8uogu F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbqk0qmd2ampu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(36));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpls7s61lfbg9l6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ef8uogu_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ef8uogu F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbqk0qmd2ampu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(36));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpls7s61lfbg9l6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iloh1jc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_iloh1jc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s7bpqsd6i8gc3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllqbinchipsao), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j0ggm04(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_j0ggm04 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soohe0i8iafj3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqipe054or34v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j0ggm04_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_j0ggm04 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soohe0i8iafj3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqipe054or34v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jdgr48v(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jdgr48v F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s93qviqoij24b));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpll733hu18149l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jdgr48v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jdgr48v F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s93qviqoij24b));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpll733hu18149l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kk1cd25(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kk1cd25 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1djo7fpeeqnt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplscq8dbtjfamh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kk1cd25_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kk1cd25 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1djo7fpeeqnt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplscq8dbtjfamh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nrsk0e3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nrsk0e3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3tq0it1q02n5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(55));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpltdbm1hrk9ig9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nrsk0e3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nrsk0e3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3tq0it1q02n5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(55));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpltdbm1hrk9ig9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uaq30dv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_uaq30dv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sk04qg20jmac0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhkjcpttbsqt0), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_dir_6sd3mnh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_dir_6sd3mnh F;
    gm_b16_8 gm_l0; /* p */
    gm_t5j14m8ru132p gm_l1; /* info */
    GM_STACK_CHECK(&F, 151u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tih6h4avv5nrb gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_node *pn3 = gm_find(cx, 2126215853);
    if (!pn3) gm_trap("no handler installed for effect `Fs`", gm_srcc2qutubarto1, 237, 13);
    gm_tih6h4avv5nrb t4;
    ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn3->clauses[5])((void *)&t4, pn3->env, pn3->hctx, pn3, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t5) {
        memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l2) + 8), 32);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 8));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)((t7 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)1ULL));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_tcuv9rv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_file_tcuv9rv F;
    gm_b16_8 gm_l0; /* p */
    gm_t5j14m8ru132p gm_l1; /* info */
    GM_STACK_CHECK(&F, 151u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tih6h4avv5nrb gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_node *pn3 = gm_find(cx, 2126215853);
    if (!pn3) gm_trap("no handler installed for effect `Fs`", gm_srcc2qutubarto1, 242, 13);
    gm_tih6h4avv5nrb t4;
    ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn3->clauses[5])((void *)&t4, pn3->env, pn3->hctx, pn3, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t5) {
        memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l2) + 8), 32);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 8));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)((t7 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)0ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_e7fm1oo(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_join_e7fm1oo F;
    gm_b16_8 gm_l0; /* parts */
    gm_b16_8 gm_l1; /* sep */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_e7fm1oo_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_join_e7fm1oo F;
    gm_b16_8 gm_l0; /* parts */
    gm_b16_8 gm_l1; /* sep */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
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
inline __attribute__((aligned(4))) void gm_f_list_5msmod6_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5msmod6_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_nhbtm4l_2();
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
inline __attribute__((aligned(4))) void gm_f_list_5msmod6_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5msmod6_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_nhbtm4l_2();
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
inline __attribute__((aligned(4))) void gm_f_list_jvj6adl(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jvj6adl F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s9v1s1r();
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
inline __attribute__((aligned(4))) void gm_f_list_jvj6adl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jvj6adl F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s9v1s1r();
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
inline __attribute__((aligned(4))) void gm_f_list_t8cfb6m(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_t8cfb6m F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lnd8ckc();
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
inline __attribute__((aligned(4))) void gm_f_list_t8cfb6m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_t8cfb6m F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lnd8ckc();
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
inline __attribute__((aligned(4))) void gm_f_new_jr5ejs0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_jr5ejs0 F;
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_node *pn2 = gm_find(cx, 587034433);
    if (!pn2) gm_trap("no handler installed for effect `Alloc`", gm_srcip69en21ht7v, 43, 55);
    gm_t3mf58gv9kf3n t3;
    t3 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn2->clauses[0])(pn2->env, pn2->hctx, pn2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 0), t3);
    GM_ST(void *, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 16), ((void *)0));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 32), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 40), ((uint64_t)0ULL));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hqq21k6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_hqq21k6 F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_lnd8ckc();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_998broi((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hqq21k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_hqq21k6 F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_lnd8ckc();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_998broi_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_klvfmse(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_klvfmse F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_s9v1s1r();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_6kf69gp((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_klvfmse_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_klvfmse F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_s9v1s1r();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_6kf69gp_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vhbtmrs_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_vhbtmrs_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_nhbtm4l_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7vbp7tk_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)&F.l1), 80);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vhbtmrs_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_vhbtmrs_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_nhbtm4l_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7vbp7tk_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)&F.l1), 80);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6kf69gp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_6kf69gp F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6kf69gp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_6kf69gp F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7vbp7tk_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7vbp7tk_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7vbp7tk_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7vbp7tk_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_998broi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_998broi F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_998broi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_998broi F;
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
inline __attribute__((aligned(4))) uint8_t gm_f_skipped_dir_orfng8m(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_skipped_dir_orfng8m F;
    gm_b16_8 gm_l0; /* name */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl3q52ep6aa53));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(1));
    uint8_t t4 = gm_f_starts_with_6vvt01e(t2, t3);
    if (t4) {
        gm_l2 = ((uint8_t)1);
    } else {
        gm_b16_8 t5 = gm_l0;
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_snoai0j6d9u36));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(6));
        uint8_t t7 = (gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
        gm_l2 = t7;
    }
    uint8_t t8 = gm_l2;
    if (t8) {
        gm_l1 = ((uint8_t)1);
    } else {
        gm_b16_8 t9 = gm_l0;
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_shqn2dgvujf5o));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(12));
        uint8_t t11 = (gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
        gm_l1 = t11;
    }
    uint8_t t12 = gm_l1;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_sort_skeree7(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_skeree7 F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK(&F, 73u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = (((uint64_t)16ULL) <= ((uint64_t)64ULL));
    if (t2) {
        gm_b16_8 t3 = gm_l0;
        gm_f_quicksort_8s8kkp8(t3);
    } else {
        gm_b16_8 t4 = gm_l0;
        gm_closure t5 = ((gm_closure){GM_PTR_TAG(gm_f_fn_4nfao5j), NULL, cx});
        gm_f_introsort_r6p6ckl(t4, t5);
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
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_stable_sort_by_19vd0ek(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stable_sort_by_19vd0ek F;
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
    gm_f_merge_sort_ptva9nf(t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_2059dot(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_end_2059dot F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_trim_end_2s9sjo2(t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_9nb6lp1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_9nb6lp1 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sf20puqngp9vm));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tploa81ch7hbsd0), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_9nb6lp1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_9nb6lp1 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sf20puqngp9vm));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tploa81ch7hbsd0), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cdouvhd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_cdouvhd F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sk04qg20jmac0));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplhkjcpttbsqt0), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cdouvhd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_cdouvhd F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sk04qg20jmac0));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplhkjcpttbsqt0), t4);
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
inline bool gm_lt0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t na = GM_LD(uintptr_t, a + 8), nb = GM_LD(uintptr_t, b + 8);
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    uintptr_t m = na < nb ? na : nb;
    int c = m == 0 ? 0 : memcmp(pa, pb, m);
    return c != 0 ? c < 0 : na < nb;
}
inline __attribute__((aligned(4))) uint8_t gm_f_command_g3pch81(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_command_g3pch81 F;
    gm_b16_8 gm_l0; /* args */
    gm_tnpifv20irnph gm_l2; /* e */
    gm_tnpifv20irnph gm_l4; /* e */
    GM_STACK_CHECK(&F, 598u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    gm_t9mf4erbhfipo gm_l8;
    gm_t5ghc3lnpmg2h gm_l9;
    {
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_s4chbmodjkinv));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(6));
        gm_b16_8 t6 = gm_l0;
        uint8_t t7 = 0;
        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t6) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t6))) + i * 16, ((uint8_t *)&t5))) { t7 = 1; break; }
        uint8_t t8 = (uint8_t)(t7);
        if (t8) {
            gm_l6 = ((uint8_t)1);
        } else {
            gm_b16_8 t9;
            GM_ST(void *, (uint8_t *)&t9, (void *)(gm_s3a1oio07ri1p));
            GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(2));
            gm_b16_8 t10 = gm_l0;
            uint8_t t11 = 0;
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t10) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t10))) + i * 16, ((uint8_t *)&t9))) { t11 = 1; break; }
            uint8_t t12 = (uint8_t)(t11);
            gm_l6 = t12;
        }
        uint8_t t13 = gm_l6;
        if (t13) {
            gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)gm_clkdg6jbli4));
            gm_pfmaojsuds6a(cx, t14, gm_src5bc4unh0r6k6, 119, 9);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = ((uint8_t)0ULL);
            goto gm_fret;
        }
        gm_tjt4ka19str13 t15;
        gm_f_new_jr5ejs0((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t15;
        {
            void * t16 = (void *)((uint8_t *)&F.l1);
            gm_t3mf58gv9kf3n t17 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_5m783ja(t16));
            gm_t3mf58gv9kf3n t18 = t17;
            gm_node wn19 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul, .env = (void *)&t18, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            {
                gm_b16_8 t22 = gm_l0;
                gm_f_parse_args_o270pn4_sso7d0d((void *)&gm_l8, (void *)NULL, (&wn19), NULL, t22);
                if (gm_unw.kind) {
                    goto gm_ll21;
                }
            }
            uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
            if (t23) {
                memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l8) + 8), 56);
            } else {
                gm_tnpifv20irnph t24 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l8) + 8));
                gm_l2 = t24;
                gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)gm_clkdg6jbli4));
                gm_t6j6smj7qoctu t27;
                GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t25);
                GM_ST(gm_b16_8, ((uint8_t *)&t27 + 16), t26);
                gm_b16_8 t28 = gm_f_format_iloh1jc_sso7d0d((void *)NULL, (&wn19), NULL, &t27);
                if (gm_unw.kind) {
                    goto gm_ll21;
                }
                gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
                gm_pf0nmuupvugn((&wn19), t29, gm_src5bc4unh0r6k6, 126, 13);
                if (gm_unw.kind) {
                    goto gm_ll21;
                }
                F.ret = ((uint8_t)2ULL);
                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                goto gm_ll21;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            gm_b16_8 t31 = gm_f_library_path_ug8r5d5_sso7d0d((void *)NULL, (&wn19), NULL, t30);
            if (gm_unw.kind) {
                goto gm_ll21;
            }
            GM_ST(gm_b16_8, ((uint8_t *)&F.l3), t31);
            {
                void * t32 = (void *)((uint8_t *)&F.l3);
                gm_f_run_with_j62jjet_sso7d0d((void *)&gm_l9, (void *)NULL, (&wn19), NULL, t32);
                if (gm_unw.kind) {
                    goto gm_ll21;
                }
            }
            uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
            if (t33) {
            } else {
                gm_tnpifv20irnph t34 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l9) + 8));
                gm_l4 = t34;
                gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                gm_b16_8 t36 = gm_f_trim_end_2059dot(t35);
                gm_tnpifv20irnph t37;
                GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t36);
                gm_b16_8 t38 = gm_f_format_uaq30dv_sso7d0d((void *)NULL, (&wn19), NULL, t37);
                if (gm_unw.kind) {
                    goto gm_ll21;
                }
                gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
                gm_pf0nmuupvugn((&wn19), t39, gm_src5bc4unh0r6k6, 131, 13);
                if (gm_unw.kind) {
                    goto gm_ll21;
                }
                F.ret = ((uint8_t)1ULL);
                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                goto gm_ll21;
            }
            F.ret = ((uint8_t)0ULL);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
            goto gm_ll21;
        }
        goto gm_ls40;
gm_ll21:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
        gm_unw.kind = GM_NONE; goto we20; }
        goto gm_ld4_1;
gm_ls40:;
gm_lb2:;
        F.w0 = gm_l7;
we20:;
        gm_l7 = F.w0;
        uint8_t t41 = gm_l7;
        gm_l5 = t41;
    }
    {
        void * t43 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_sejdpqv(t43);
    }
    goto gm_ls44;
gm_ld4_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t46 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_sejdpqv(t46);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls44:;
gm_lb1:;
    uint8_t t47 = gm_l5;
    F.ret = t47;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_extension_puphqf9(gm_t9qkh0rsooc8d a0);
extern __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_fail_pivoe8l(gm_b16_8 a0);
extern __attribute__((aligned(4))) uint8_t gm_f_fn_m887vol(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_terksaa(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_for_body_terksaa F;
    gm_te2n4j2vtm53d gm_l0; /* <item> */
    gm_te2n4j2vtm53d gm_l1; /* r */
    gm_toe5fmr3vvf4d gm_l2; /* err */
    gm_tibupt4dmcqai gm_l3; /* e */
    GM_STACK_CHECK(&F, 371u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    memcpy(&gm_l0, a0, sizeof gm_l0);
    {
        {
            memmove(((uint8_t *)&gm_l1), ((uint8_t *)&gm_l0), 32);
            uint8_t t4 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
            if (t4) {
                memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l1) + 8), 24);
            } else {
                gm_toe5fmr3vvf4d t5 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l1) + 8));
                gm_l2 = t5;
                {
                    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_module_dirs_jhoml99 *)((&F.h)->up))->l0));
                    gm_toe5fmr3vvf4d t7 = gm_l2;
                    gm_b16_8 t8 = gm_f_describe_50denkn(t7);
                    gm_t6j6smj7qoctu t9;
                    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t6);
                    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
                    gm_b16_8 t10 = gm_f_format_9qajkj8((void *)NULL, cx, NULL, &t9);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
                    gm_tnpifv20irnph t12 = gm_f_fail_pivoe8l(t11);
                    gm_t5ghc3lnpmg2h t13;
                    GM_ST(uint8_t, (uint8_t *)&t13 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t13 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t13 + 4, 0);
                    ((uint8_t *)&t13)[0] = 1;
                    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t13 + 8), t12);
                    uint8_t t14 = ((((uint8_t *)&t13))[0] != 0);
                    ((struct gm_fr_module_dirs_jhoml99 *)((&F.h)->up))->ret = t13;
                    gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t14;
                    goto gm_lad;
                }
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_module_dirs_jhoml99 *)((&F.h)->up))->l0));
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            gm_b16_8 t17 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t18 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t18) {
                void * t19 = (void *)((uint8_t *)&((struct gm_fr_module_dirs_jhoml99 *)((&F.h)->up))->l3);
                gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                gm_tnpifv20irnph t21;
                GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
                gm_b16_8 t22 = gm_f_format_c0gif0c((void *)NULL, cx, NULL, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
                gm_b0_1 t24 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t19, t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 310, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_terksaa_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_for_body_terksaa F;
    gm_te2n4j2vtm53d gm_l0; /* <item> */
    gm_te2n4j2vtm53d gm_l1; /* r */
    gm_toe5fmr3vvf4d gm_l2; /* err */
    gm_tibupt4dmcqai gm_l3; /* e */
    GM_STACK_CHECK(&F, 371u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    memcpy(&gm_l0, a0, sizeof gm_l0);
    {
        {
            memmove(((uint8_t *)&gm_l1), ((uint8_t *)&gm_l0), 32);
            uint8_t t4 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
            if (t4) {
                memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l1) + 8), 24);
            } else {
                gm_toe5fmr3vvf4d t5 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l1) + 8));
                gm_l2 = t5;
                {
                    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_module_dirs_jhoml99 *)((&F.h)->up))->l0));
                    gm_toe5fmr3vvf4d t7 = gm_l2;
                    gm_b16_8 t8 = gm_f_describe_50denkn(t7);
                    gm_t6j6smj7qoctu t9;
                    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t6);
                    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
                    gm_b16_8 t10 = gm_f_format_9qajkj8_sso7d0d((void *)NULL, cx, NULL, &t9);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
                    gm_tnpifv20irnph t12 = gm_f_fail_pivoe8l(t11);
                    gm_t5ghc3lnpmg2h t13;
                    GM_ST(uint8_t, (uint8_t *)&t13 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t13 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t13 + 4, 0);
                    ((uint8_t *)&t13)[0] = 1;
                    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t13 + 8), t12);
                    uint8_t t14 = ((((uint8_t *)&t13))[0] != 0);
                    ((struct gm_fr_module_dirs_jhoml99 *)((&F.h)->up))->ret = t13;
                    gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t14;
                    goto gm_lad;
                }
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_module_dirs_jhoml99 *)((&F.h)->up))->l0));
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            gm_b16_8 t17 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t18 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t18) {
                void * t19 = (void *)((uint8_t *)&((struct gm_fr_module_dirs_jhoml99 *)((&F.h)->up))->l3);
                gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                gm_tnpifv20irnph t21;
                GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
                gm_b16_8 t22 = gm_f_format_c0gif0c_sso7d0d((void *)NULL, cx, NULL, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
                gm_b0_1 t24 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t19, t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 310, 5);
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
inline __attribute__((aligned(4))) void gm_f_gm_files_aveniip(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_gm_files_aveniip F;
    gm_b16_8 gm_l0; /* dir */
    gm_toe5fmr3vvf4d gm_l1; /* err */
    GM_STACK_CHECK(&F, 249u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_ttevl7jqjigkp gm_l3;
    {
        gm_b16_8 t2 = gm_l0;
        gm_f_dir_gm_files_0s2opd8((void *)&gm_l3, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t3) {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 8), 40);
    } else {
        gm_toe5fmr3vvf4d t4 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l3) + 8));
        gm_l1 = t4;
        {
            gm_b16_8 t5 = gm_l0;
            gm_toe5fmr3vvf4d t6 = gm_l1;
            gm_b16_8 t7 = gm_f_describe_50denkn(t6);
            gm_t6j6smj7qoctu t8;
            GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t5);
            GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t7);
            gm_b16_8 t9 = gm_f_format_9qajkj8((void *)NULL, cx, NULL, &t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
            gm_tnpifv20irnph t11 = gm_f_fail_pivoe8l(t10);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t11);
            goto gm_fdone;
        }
    }
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_f_sort_skeree7(t12);
    {
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t13);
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
inline __attribute__((aligned(4))) void gm_f_gm_files_aveniip_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_gm_files_aveniip F;
    gm_b16_8 gm_l0; /* dir */
    gm_toe5fmr3vvf4d gm_l1; /* err */
    GM_STACK_CHECK(&F, 249u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_ttevl7jqjigkp gm_l3;
    {
        gm_b16_8 t2 = gm_l0;
        gm_f_dir_gm_files_0s2opd8_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t3) {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 8), 40);
    } else {
        gm_toe5fmr3vvf4d t4 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l3) + 8));
        gm_l1 = t4;
        {
            gm_b16_8 t5 = gm_l0;
            gm_toe5fmr3vvf4d t6 = gm_l1;
            gm_b16_8 t7 = gm_f_describe_50denkn(t6);
            gm_t6j6smj7qoctu t8;
            GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t5);
            GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t7);
            gm_b16_8 t9 = gm_f_format_9qajkj8_sso7d0d((void *)NULL, cx, NULL, &t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
            gm_tnpifv20irnph t11 = gm_f_fail_pivoe8l(t10);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t11);
            goto gm_fdone;
        }
    }
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_f_sort_skeree7(t12);
    {
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t13);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_extension_n51380n(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_has_extension_n51380n F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l1; /* ext */
    gm_b16_8 gm_l2; /* name */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 296u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l4;
    gm_b16_8 t5 = gm_l0;
    gm_f_file_name_em7v8lv((void *)&gm_l4, (void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
    if (t6) {
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        gm_l2 = t7;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t8 = gm_l2;
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(gm_snenkhfev166s));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(2));
    uint8_t t10 = (gm_eq0iqiubfm7e(((uint8_t *)&t8), ((uint8_t *)&t9)));
    if (t10) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_l3 = t11;
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint8_t t13 = (t12 > ((uint64_t)1ULL));
            if (!t13) {
                goto gm_lb1;
            }
            {
                uint64_t t14 = gm_l3;
                uint64_t x17 = t14;
                uint64_t r15 = (uint64_t)(x17 - ((uint64_t)1ULL)); bool o16 = r15 > x17;
                if (o16) gm_trap("integer overflow in `-`", gm_src5bc4unh0r6k6, 211, 9);
                uint64_t t18 = r15;
                gm_l3 = t18;
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t21 = gm_l3;
                if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_src5bc4unh0r6k6, 212, 12);
                uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t19) + (uintptr_t)t21 * 1));
                uint8_t t23 = ((t22 == ((uint8_t)46ULL)));
                if (t23) {
                    void * t24 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t26 = gm_l3;
                    uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
                    if (o28) gm_trap("integer overflow in `+`", gm_src5bc4unh0r6k6, 212, 41);
                    uint64_t t29 = r27;
                    uint64_t t30 = (uintptr_t)t29;
                    uint64_t t31 = (uintptr_t)t25;
                    if (t30 > t31 || t31 > (uintptr_t)t25) gm_trap_slice(t30, t31, t25, gm_src5bc4unh0r6k6, 212, 36);
                    uint64_t t32 = ((uintptr_t)t25) - (uintptr_t)t29;
                    gm_b16_8 t33;
                    GM_ST(void *, (uint8_t *)&t33, (void *)(((uint8_t *)t24 + (uintptr_t)t29 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(t32));
                    gm_b16_8 t34 = gm_l1;
                    uint8_t t35 = (gm_eq0iqiubfm7e(((uint8_t *)&t33), ((uint8_t *)&t34)));
                    F.ret = t35;
                    goto gm_fret;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_extension_n51380n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_has_extension_n51380n F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l1; /* ext */
    gm_b16_8 gm_l2; /* name */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 296u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l4;
    gm_b16_8 t5 = gm_l0;
    gm_f_file_name_em7v8lv_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
    if (t6) {
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        gm_l2 = t7;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t8 = gm_l2;
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(gm_snenkhfev166s));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(2));
    uint8_t t10 = (gm_eq0iqiubfm7e(((uint8_t *)&t8), ((uint8_t *)&t9)));
    if (t10) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_l3 = t11;
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint8_t t13 = (t12 > ((uint64_t)1ULL));
            if (!t13) {
                goto gm_lb1;
            }
            {
                uint64_t t14 = gm_l3;
                uint64_t x17 = t14;
                uint64_t r15 = (uint64_t)(x17 - ((uint64_t)1ULL)); bool o16 = r15 > x17;
                if (o16) gm_trap("integer overflow in `-`", gm_src5bc4unh0r6k6, 211, 9);
                uint64_t t18 = r15;
                gm_l3 = t18;
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t21 = gm_l3;
                if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_src5bc4unh0r6k6, 212, 12);
                uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t19) + (uintptr_t)t21 * 1));
                uint8_t t23 = ((t22 == ((uint8_t)46ULL)));
                if (t23) {
                    void * t24 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t26 = gm_l3;
                    uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
                    if (o28) gm_trap("integer overflow in `+`", gm_src5bc4unh0r6k6, 212, 41);
                    uint64_t t29 = r27;
                    uint64_t t30 = (uintptr_t)t29;
                    uint64_t t31 = (uintptr_t)t25;
                    if (t30 > t31 || t31 > (uintptr_t)t25) gm_trap_slice(t30, t31, t25, gm_src5bc4unh0r6k6, 212, 36);
                    uint64_t t32 = ((uintptr_t)t25) - (uintptr_t)t29;
                    gm_b16_8 t33;
                    GM_ST(void *, (uint8_t *)&t33, (void *)(((uint8_t *)t24 + (uintptr_t)t29 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(t32));
                    gm_b16_8 t34 = gm_l1;
                    uint8_t t35 = (gm_eq0iqiubfm7e(((uint8_t *)&t33), ((uint8_t *)&t34)));
                    F.ret = t35;
                    goto gm_fret;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_library_path_ug8r5d5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_library_path_ug8r5d5 F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l1; /* std */
    gm_b16_8 gm_l2; /* rest */
    GM_STACK_CHECK(&F, 462u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l3;
    gm_tih6h4avv5nrb gm_l4;
    gm_th2lqbo77pvsc gm_l5;
    gm_b16_8 t7 = gm_l0;
    gm_node *pn8 = gm_find(cx, 2126215853);
    if (!pn8) gm_trap("no handler installed for effect `Fs`", gm_src5bc4unh0r6k6, 223, 8);
    gm_tih6h4avv5nrb t9;
    ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn8->clauses[5])((void *)&t9, pn8->env, pn8->hctx, pn8, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t9;
    {
        {
            uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
            if (t10) {
                goto gm_lb2;
            }
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 223, 8);
    }
gm_lb1:;
    uint8_t t11 = gm_l3;
    if (t11) {
        gm_b16_8 t12 = gm_l0;
        F.ret = t12;
        goto gm_fret;
    }
    gm_b16_8 t13 = gm_f_std_root_rbsgjs4((void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t13;
    gm_b16_8 t14 = gm_l0;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_s8sv6qdepk5ba));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(3));
    uint8_t t16 = (gm_eq0iqiubfm7e(((uint8_t *)&t14), ((uint8_t *)&t15)));
    if (t16) {
        gm_b16_8 t17 = gm_l1;
        F.ret = t17;
        goto gm_fret;
    }
    {
        {
            gm_b16_8 t18 = gm_l0;
            gm_b16_8 t19;
            GM_ST(void *, (uint8_t *)&t19, (void *)(gm_s66tm1dhbrd58));
            GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(4));
            gm_f_strip_prefix_b4949s8((void *)&gm_l5, t18, t19);
            uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
            if (!t20) {
                goto gm_lb5;
            }
            gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
            gm_l2 = t21;
            gm_b16_8 t22 = gm_l1;
            gm_b16_8 t23 = gm_l2;
            gm_b16_8 t24 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t24;
            goto gm_fret;
        }
gm_lb5:;
    }
gm_lb4:;
    gm_b16_8 t25 = gm_l0;
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(gm_st3p5nb1e6cc8));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(4));
    uint8_t t27 = (gm_eq0iqiubfm7e(((uint8_t *)&t25), ((uint8_t *)&t26)));
    if (t27) {
        gm_b16_8 t28 = gm_l1;
        gm_b16_8 t29 = gm_f_core_root_d5ufjkm((void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t29;
        goto gm_fret;
    }
    gm_b16_8 t30 = gm_l0;
    F.ret = t30;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_library_path_ug8r5d5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_library_path_ug8r5d5 F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l1; /* std */
    gm_b16_8 gm_l2; /* rest */
    GM_STACK_CHECK(&F, 462u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l3;
    gm_tih6h4avv5nrb gm_l4;
    gm_th2lqbo77pvsc gm_l5;
    gm_b16_8 t7 = gm_l0;
    gm_node *pn8 = gm_find(cx, 2126215853);
    if (!pn8) gm_trap("no handler installed for effect `Fs`", gm_src5bc4unh0r6k6, 223, 8);
    gm_tih6h4avv5nrb t9;
    ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn8->clauses[5])((void *)&t9, pn8->env, pn8->hctx, pn8, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t9;
    {
        {
            uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
            if (t10) {
                goto gm_lb2;
            }
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 223, 8);
    }
gm_lb1:;
    uint8_t t11 = gm_l3;
    if (t11) {
        gm_b16_8 t12 = gm_l0;
        F.ret = t12;
        goto gm_fret;
    }
    gm_b16_8 t13 = gm_f_std_root_rbsgjs4_sso7d0d((void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t13;
    gm_b16_8 t14 = gm_l0;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_s8sv6qdepk5ba));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(3));
    uint8_t t16 = (gm_eq0iqiubfm7e(((uint8_t *)&t14), ((uint8_t *)&t15)));
    if (t16) {
        gm_b16_8 t17 = gm_l1;
        F.ret = t17;
        goto gm_fret;
    }
    {
        {
            gm_b16_8 t18 = gm_l0;
            gm_b16_8 t19;
            GM_ST(void *, (uint8_t *)&t19, (void *)(gm_s66tm1dhbrd58));
            GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(4));
            gm_f_strip_prefix_b4949s8((void *)&gm_l5, t18, t19);
            uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
            if (!t20) {
                goto gm_lb5;
            }
            gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
            gm_l2 = t21;
            gm_b16_8 t22 = gm_l1;
            gm_b16_8 t23 = gm_l2;
            gm_b16_8 t24 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t24;
            goto gm_fret;
        }
gm_lb5:;
    }
gm_lb4:;
    gm_b16_8 t25 = gm_l0;
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(gm_st3p5nb1e6cc8));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(4));
    uint8_t t27 = (gm_eq0iqiubfm7e(((uint8_t *)&t25), ((uint8_t *)&t26)));
    if (t27) {
        gm_b16_8 t28 = gm_l1;
        gm_b16_8 t29 = gm_f_core_root_d5ufjkm_sso7d0d((void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t29;
        goto gm_fret;
    }
    gm_b16_8 t30 = gm_l0;
    F.ret = t30;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_load_modules_bbfd7i6(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1) {
    struct gm_fr_load_modules_bbfd7i6 F;
    gm_b16_8 gm_l0; /* path */
    uint8_t gm_l1; /* all */
    gm_b16_8 gm_l2; /* root */
    gm_tpmdr2hmdhsqr gm_l3; /* files */
    gm_b16_8 gm_l6; /* hint */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_t6j6smj7qoctu gm_l10; /* d */
    gm_b16_8 gm_l11; /* name */
    gm_b16_8 gm_l12; /* out_path */
    GM_STACK_CHECK(&F, 1706u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l13;
    gm_tih6h4avv5nrb gm_l14;
    gm_ti9v8ce4a1rnh gm_l15;
    gm_tflfe6l4hnrb7 gm_l16;
    gm_t5ghc3lnpmg2h gm_l17;
    gm_ti9v8ce4a1rnh gm_l18;
    gm_b16_8 gm_l19;
    gm_ti9v8ce4a1rnh gm_l20;
    gm_tflfe6l4hnrb7 gm_l21;
    {
        gm_b16_8 t12 = gm_l0;
        gm_node *pn13 = gm_find(cx, 2126215853);
        if (!pn13) gm_trap("no handler installed for effect `Fs`", gm_src5bc4unh0r6k6, 264, 8);
        gm_tih6h4avv5nrb t14;
        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn13->clauses[5])((void *)&t14, pn13->env, pn13->hctx, pn13, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = t14;
    }
    {
        {
            uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
            if (t15) {
                goto gm_lb2;
            }
            gm_l13 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l13 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 264, 8);
    }
gm_lb1:;
    uint8_t t16 = gm_l13;
    if (t16) {
        gm_b16_8 t17 = gm_l0;
        gm_tnpifv20irnph t18;
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 0), t17);
        gm_b16_8 t19 = gm_f_format_ef8uogu((void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
        gm_tnpifv20irnph t21 = gm_f_fail_pivoe8l(t20);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t21);
        goto gm_fdone;
    }
    {
        gm_b16_8 t22 = gm_l0;
        gm_f_root_name_oq0k9a2((void *)&gm_l15, (void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (t23) {
    } else {
        gm_tnpifv20irnph t24 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l15) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t24);
        goto gm_fdone;
    }
    gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
    gm_l2 = t25;
    gm_b16_8 t26 = gm_l0;
    uint8_t t27 = gm_f_is_file_tcuv9rv((void *)NULL, cx, NULL, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t27) {
        gm_b16_8 t28 = gm_l0;
        gm_tpmdr2hmdhsqr t29;
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t28);
        gm_l3 = t29;
        {
            gm_trqfvmjtt4sij t30;
            gm_f_list_5msmod6_2((void *)&t30, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l4 = t30;
        }
        {
            void * t31 = (void *)((uint8_t *)&F.l4);
            void * t32 = (void *)((uint8_t *)&gm_l3);
            uint64_t t33 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t34;
            GM_ST(void *, (uint8_t *)&t34, (void *)(((uint8_t *)t32 + (uintptr_t)((uint64_t)0ULL) * 16)));
            GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(t33));
            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
            gm_b16_8 t36 = gm_l2;
            gm_b16_8 t37 = gm_l2;
            gm_f_load_module_qmml7un((void *)&gm_l16, (void *)NULL, cx, NULL, t35, t36, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
            if (t38) {
            } else {
                gm_tnpifv20irnph t39 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l16) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t39);
                goto gm_fdone;
            }
            gm_b0_1 t40 = gm_f_push_vhbtmrs_2((void *)NULL, cx, NULL, t31, &(*(gm_tud7oovfvnf43 *)(((uint8_t *)&gm_l16) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t41);
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t42;
        gm_f_list_jvj6adl((void *)&t42, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t42;
    }
    uint8_t t43 = gm_l1;
    if (t43) {
        gm_b16_8 t44 = gm_l0;
        gm_b16_8 t45;
        GM_ST(void *, (uint8_t *)&t45, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(0));
        void * t46 = (void *)((uint8_t *)&F.l5);
        gm_f_module_dirs_jhoml99((void *)&gm_l17, (void *)NULL, cx, NULL, t44, t45, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t47 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
        if (t47) {
        } else {
            gm_tnpifv20irnph t48 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l17) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t48);
            goto gm_fdone;
        }
    } else {
        gm_b16_8 t49 = gm_l0;
        gm_f_gm_files_aveniip((void *)&gm_l18, (void *)NULL, cx, NULL, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
        if (t50) {
        } else {
            gm_tnpifv20irnph t51 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l18) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t51);
            goto gm_fdone;
        }
        gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
        gm_l19 = t52;
        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
        uint8_t t54 = (t53 > ((uint64_t)0ULL));
        if (t54) {
            void * t55 = (void *)((uint8_t *)&F.l5);
            gm_b16_8 t56 = gm_l0;
            gm_b16_8 t57;
            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(0));
            gm_t6j6smj7qoctu t58;
            GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t56);
            GM_ST(gm_b16_8, ((uint8_t *)&t58 + 16), t57);
            gm_b0_1 t59 = gm_f_push_klvfmse((void *)NULL, cx, NULL, t55, &t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
    uint8_t t61 = ((t60 == ((uint64_t)0ULL)));
    if (t61) {
        uint8_t t62 = gm_l1;
        if (t62) {
            gm_b16_8 t63;
            GM_ST(void *, (uint8_t *)&t63, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(0));
            gm_l6 = t63;
        } else {
            gm_b16_8 t64;
            GM_ST(void *, (uint8_t *)&t64, (void *)(gm_s9646k6ls9lbt));
            GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(50));
            gm_l6 = t64;
        }
        {
            gm_b16_8 t65 = gm_l0;
            gm_b16_8 t66 = gm_l6;
            gm_t6j6smj7qoctu t67;
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t65);
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 16), t66);
            gm_b16_8 t68 = gm_f_format_jdgr48v((void *)NULL, cx, NULL, &t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
            gm_tnpifv20irnph t70 = gm_f_fail_pivoe8l(t69);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t70);
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t71;
        gm_f_list_5msmod6_2((void *)&t71, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t71;
    }
    gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    gm_l8 = t72;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t73 = gm_l9;
            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t75 = (t73 < t74);
            if (!t75) {
                goto gm_lb4;
            }
            {
                void * t76 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t78 = gm_l9;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l10), (((uint8_t *)t76) + (uintptr_t)t78 * 32), 32);
                        }
                        gm_b16_8 t79 = gm_l2;
                        gm_l11 = t79;
                        gm_b16_8 t80 = gm_l2;
                        gm_l12 = t80;
                        {
                            {
                                uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)&gm_l10) + 16) + 8));
                                uint8_t t82 = (t81 > ((uint64_t)0ULL));
                                if (!t82) {
                                    goto gm_lb10;
                                }
                                uint8_t t83 = gm_l1;
                                if (!t83) {
                                    goto gm_lb10;
                                }
                                gm_b16_8 t84 = gm_l2;
                                gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 16));
                                gm_t6j6smj7qoctu t86;
                                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 0), t84);
                                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 16), t85);
                                gm_b16_8 t87 = gm_f_format_d801g52((void *)NULL, cx, NULL, &t86);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&t87));
                                gm_l11 = t88;
                                gm_b16_8 t89 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 16));
                                gm_l12 = t89;
                                goto gm_lb9;
                            }
gm_lb10:;
                        }
gm_lb9:;
                        {
                            void * t90 = (void *)((uint8_t *)&F.l7);
                            gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                            gm_f_gm_files_aveniip((void *)&gm_l20, (void *)NULL, cx, NULL, t91);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t92 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                            if (t92) {
                            } else {
                                gm_tnpifv20irnph t93 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l20) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
                                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t93);
                                goto gm_fdone;
                            }
                            gm_b16_8 t94 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l20) + 8));
                            gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&t94));
                            gm_b16_8 t96 = gm_l11;
                            gm_b16_8 t97 = gm_l12;
                            gm_f_load_module_qmml7un((void *)&gm_l21, (void *)NULL, cx, NULL, t95, t96, t97);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t98 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                            if (t98) {
                            } else {
                                gm_tnpifv20irnph t99 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l21) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
                                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t99);
                                goto gm_fdone;
                            }
                            gm_b0_1 t100 = gm_f_push_vhbtmrs_2((void *)NULL, cx, NULL, t90, &(*(gm_tud7oovfvnf43 *)(((uint8_t *)&gm_l21) + 8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 285, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t101 = gm_l9;
            uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t102;
        }
    }
gm_lb4:;
    gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
    gm_closure t104 = ((gm_closure){GM_PTR_TAG(gm_f_fn_m887vol), NULL, cx});
    gm_f_stable_sort_by_19vd0ek(t103, t104);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t105);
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
__attribute__((aligned(4))) void gm_f_load_modules_bbfd7i6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1) {
    struct gm_fr_load_modules_bbfd7i6 F;
    gm_b16_8 gm_l0; /* path */
    uint8_t gm_l1; /* all */
    gm_b16_8 gm_l2; /* root */
    gm_tpmdr2hmdhsqr gm_l3; /* files */
    gm_b16_8 gm_l6; /* hint */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_t6j6smj7qoctu gm_l10; /* d */
    gm_b16_8 gm_l11; /* name */
    gm_b16_8 gm_l12; /* out_path */
    GM_STACK_CHECK(&F, 1706u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l13;
    gm_tih6h4avv5nrb gm_l14;
    gm_ti9v8ce4a1rnh gm_l15;
    gm_tflfe6l4hnrb7 gm_l16;
    gm_t5ghc3lnpmg2h gm_l17;
    gm_ti9v8ce4a1rnh gm_l18;
    gm_b16_8 gm_l19;
    gm_ti9v8ce4a1rnh gm_l20;
    gm_tflfe6l4hnrb7 gm_l21;
    {
        gm_b16_8 t12 = gm_l0;
        gm_node *pn13 = gm_find(cx, 2126215853);
        if (!pn13) gm_trap("no handler installed for effect `Fs`", gm_src5bc4unh0r6k6, 264, 8);
        gm_tih6h4avv5nrb t14;
        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn13->clauses[5])((void *)&t14, pn13->env, pn13->hctx, pn13, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = t14;
    }
    {
        {
            uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
            if (t15) {
                goto gm_lb2;
            }
            gm_l13 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l13 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 264, 8);
    }
gm_lb1:;
    uint8_t t16 = gm_l13;
    if (t16) {
        gm_b16_8 t17 = gm_l0;
        gm_tnpifv20irnph t18;
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 0), t17);
        gm_b16_8 t19 = gm_f_format_ef8uogu_sso7d0d((void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
        gm_tnpifv20irnph t21 = gm_f_fail_pivoe8l(t20);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t21);
        goto gm_fdone;
    }
    {
        gm_b16_8 t22 = gm_l0;
        gm_f_root_name_oq0k9a2_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (t23) {
    } else {
        gm_tnpifv20irnph t24 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l15) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t24);
        goto gm_fdone;
    }
    gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
    gm_l2 = t25;
    gm_b16_8 t26 = gm_l0;
    uint8_t t27 = gm_f_is_file_tcuv9rv((void *)NULL, cx, NULL, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t27) {
        gm_b16_8 t28 = gm_l0;
        gm_tpmdr2hmdhsqr t29;
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t28);
        gm_l3 = t29;
        {
            gm_trqfvmjtt4sij t30;
            gm_f_list_5msmod6_2_sso7d0d((void *)&t30, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l4 = t30;
        }
        {
            void * t31 = (void *)((uint8_t *)&F.l4);
            void * t32 = (void *)((uint8_t *)&gm_l3);
            uint64_t t33 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t34;
            GM_ST(void *, (uint8_t *)&t34, (void *)(((uint8_t *)t32 + (uintptr_t)((uint64_t)0ULL) * 16)));
            GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(t33));
            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
            gm_b16_8 t36 = gm_l2;
            gm_b16_8 t37 = gm_l2;
            gm_f_load_module_qmml7un_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t35, t36, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
            if (t38) {
            } else {
                gm_tnpifv20irnph t39 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l16) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t39);
                goto gm_fdone;
            }
            gm_b0_1 t40 = gm_f_push_vhbtmrs_2_sso7d0d((void *)NULL, cx, NULL, t31, &(*(gm_tud7oovfvnf43 *)(((uint8_t *)&gm_l16) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t41);
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t42;
        gm_f_list_jvj6adl_sso7d0d((void *)&t42, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t42;
    }
    uint8_t t43 = gm_l1;
    if (t43) {
        gm_b16_8 t44 = gm_l0;
        gm_b16_8 t45;
        GM_ST(void *, (uint8_t *)&t45, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(0));
        void * t46 = (void *)((uint8_t *)&F.l5);
        gm_f_module_dirs_jhoml99_sso7d0d((void *)&gm_l17, (void *)NULL, cx, NULL, t44, t45, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t47 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
        if (t47) {
        } else {
            gm_tnpifv20irnph t48 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l17) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t48);
            goto gm_fdone;
        }
    } else {
        gm_b16_8 t49 = gm_l0;
        gm_f_gm_files_aveniip_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
        if (t50) {
        } else {
            gm_tnpifv20irnph t51 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l18) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t51);
            goto gm_fdone;
        }
        gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
        gm_l19 = t52;
        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
        uint8_t t54 = (t53 > ((uint64_t)0ULL));
        if (t54) {
            void * t55 = (void *)((uint8_t *)&F.l5);
            gm_b16_8 t56 = gm_l0;
            gm_b16_8 t57;
            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(0));
            gm_t6j6smj7qoctu t58;
            GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t56);
            GM_ST(gm_b16_8, ((uint8_t *)&t58 + 16), t57);
            gm_b0_1 t59 = gm_f_push_klvfmse_sso7d0d((void *)NULL, cx, NULL, t55, &t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
    uint8_t t61 = ((t60 == ((uint64_t)0ULL)));
    if (t61) {
        uint8_t t62 = gm_l1;
        if (t62) {
            gm_b16_8 t63;
            GM_ST(void *, (uint8_t *)&t63, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(0));
            gm_l6 = t63;
        } else {
            gm_b16_8 t64;
            GM_ST(void *, (uint8_t *)&t64, (void *)(gm_s9646k6ls9lbt));
            GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(50));
            gm_l6 = t64;
        }
        {
            gm_b16_8 t65 = gm_l0;
            gm_b16_8 t66 = gm_l6;
            gm_t6j6smj7qoctu t67;
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t65);
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 16), t66);
            gm_b16_8 t68 = gm_f_format_jdgr48v_sso7d0d((void *)NULL, cx, NULL, &t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
            gm_tnpifv20irnph t70 = gm_f_fail_pivoe8l(t69);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t70);
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t71;
        gm_f_list_5msmod6_2_sso7d0d((void *)&t71, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t71;
    }
    gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    gm_l8 = t72;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t73 = gm_l9;
            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t75 = (t73 < t74);
            if (!t75) {
                goto gm_lb4;
            }
            {
                void * t76 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t78 = gm_l9;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l10), (((uint8_t *)t76) + (uintptr_t)t78 * 32), 32);
                        }
                        gm_b16_8 t79 = gm_l2;
                        gm_l11 = t79;
                        gm_b16_8 t80 = gm_l2;
                        gm_l12 = t80;
                        {
                            {
                                uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)&gm_l10) + 16) + 8));
                                uint8_t t82 = (t81 > ((uint64_t)0ULL));
                                if (!t82) {
                                    goto gm_lb10;
                                }
                                uint8_t t83 = gm_l1;
                                if (!t83) {
                                    goto gm_lb10;
                                }
                                gm_b16_8 t84 = gm_l2;
                                gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 16));
                                gm_t6j6smj7qoctu t86;
                                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 0), t84);
                                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 16), t85);
                                gm_b16_8 t87 = gm_f_format_d801g52_sso7d0d((void *)NULL, cx, NULL, &t86);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&t87));
                                gm_l11 = t88;
                                gm_b16_8 t89 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 16));
                                gm_l12 = t89;
                                goto gm_lb9;
                            }
gm_lb10:;
                        }
gm_lb9:;
                        {
                            void * t90 = (void *)((uint8_t *)&F.l7);
                            gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                            gm_f_gm_files_aveniip_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t91);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t92 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                            if (t92) {
                            } else {
                                gm_tnpifv20irnph t93 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l20) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
                                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t93);
                                goto gm_fdone;
                            }
                            gm_b16_8 t94 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l20) + 8));
                            gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&t94));
                            gm_b16_8 t96 = gm_l11;
                            gm_b16_8 t97 = gm_l12;
                            gm_f_load_module_qmml7un_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t95, t96, t97);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t98 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                            if (t98) {
                            } else {
                                gm_tnpifv20irnph t99 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l21) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
                                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t99);
                                goto gm_fdone;
                            }
                            gm_b0_1 t100 = gm_f_push_vhbtmrs_2_sso7d0d((void *)NULL, cx, NULL, t90, &(*(gm_tud7oovfvnf43 *)(((uint8_t *)&gm_l21) + 8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 285, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t101 = gm_l9;
            uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t102;
        }
    }
gm_lb4:;
    gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
    gm_closure t104 = ((gm_closure){GM_PTR_TAG(gm_f_fn_m887vol), NULL, cx});
    gm_f_stable_sort_by_19vd0ek(t103, t104);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t105);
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
inline __attribute__((aligned(4))) void gm_f_module_dirs_jhoml99(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_module_dirs_jhoml99 F;
    gm_b16_8 gm_l1; /* rel */
    void * gm_l2; /* out */
    gm_b16_8 gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* s */
    gm_b16_8 gm_l8; /* sub_rel */
    GM_STACK_CHECK(&F, 694u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_ti9v8ce4a1rnh gm_l9;
    gm_b16_8 gm_l10;
    gm_t5ghc3lnpmg2h gm_l11;
    {
        gm_b16_8 t8 = F.l0;
        gm_f_gm_files_aveniip((void *)&gm_l9, (void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t9) {
    } else {
        gm_tnpifv20irnph t10 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l9) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t10);
        goto gm_fdone;
    }
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
    gm_l10 = t11;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
    uint8_t t13 = (t12 > ((uint64_t)0ULL));
    if (t13) {
        void * t14 = gm_l2;
        gm_b16_8 t15 = F.l0;
        gm_b16_8 t16 = gm_l1;
        gm_t6j6smj7qoctu t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
        gm_b0_1 t18 = gm_f_push_klvfmse((void *)NULL, cx, NULL, t14, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_epvducg((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t19;
    }
    gm_b16_8 t20 = F.l0;
    gm_l4 = t20;
    {
        gm_node wn21 = {.eff = 2076700068, .kind = GM_LIT, .clauses = gm_hl6s5gct9vkh, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t24 = gm_l4;
        gm_b0_1 t25 = gm_f_entries_44o5n9f_sr88c6d((void *)NULL, (&wn21), NULL, t24);
        if (gm_unw.kind) {
            goto gm_ll23;
        }
    }
    goto gm_ls26;
gm_ll23:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we22; }
    goto gm_lad;
gm_ls26:;
gm_lb1:;
we22:;
    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_f_sort_skeree7(t27);
    gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_l5 = t28;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l6;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb2;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t35 = gm_l6;
                {
                    {
                        gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t33) + (uintptr_t)t35 * 16));
                        gm_l7 = t36;
                        gm_b16_8 t37 = gm_l7;
                        uint8_t t38 = gm_f_skipped_dir_orfng8m(t37);
                        if (t38) {
                            goto gm_lb4;
                        }
                        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint8_t t40 = ((t39 == ((uint64_t)0ULL)));
                        if (t40) {
                            gm_b16_8 t41 = gm_l7;
                            gm_l8 = t41;
                        } else {
                            gm_b16_8 t42 = gm_l1;
                            gm_b16_8 t43 = gm_l7;
                            gm_t6j6smj7qoctu t44;
                            GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t42);
                            GM_ST(gm_b16_8, ((uint8_t *)&t44 + 16), t43);
                            gm_b16_8 t45 = gm_f_format_d801g52((void *)NULL, cx, NULL, &t44);
                            if (gm_unw.kind) {
                                goto gm_ll29;
                            }
                            gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
                            gm_l8 = t46;
                        }
                        gm_b16_8 t47 = F.l0;
                        gm_b16_8 t48 = gm_l7;
                        gm_b16_8 t49 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t47, t48);
                        if (gm_unw.kind) {
                            goto gm_ll29;
                        }
                        gm_b16_8 t50 = gm_l8;
                        void * t51 = gm_l2;
                        gm_f_module_dirs_jhoml99((void *)&gm_l11, (void *)NULL, cx, NULL, t49, t50, t51);
                        if (gm_unw.kind) {
                            goto gm_ll29;
                        }
                        uint8_t t52 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
                        if (t52) {
                        } else {
                            gm_tnpifv20irnph t53 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l11) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
                            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t53);
                            goto gm_fdone;
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 315, 5);
                }
gm_lb5:;
            }
gm_lb4:;
            uint64_t t54 = gm_l6;
            uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t55;
        }
    }
    goto gm_ls56;
gm_ll29:;
    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb2; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb4; }
    }
    goto gm_lad;
gm_ls56:;
gm_lb2:;
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_module_dirs_jhoml99_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_module_dirs_jhoml99 F;
    gm_b16_8 gm_l1; /* rel */
    void * gm_l2; /* out */
    gm_b16_8 gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* s */
    gm_b16_8 gm_l8; /* sub_rel */
    GM_STACK_CHECK(&F, 694u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_ti9v8ce4a1rnh gm_l9;
    gm_b16_8 gm_l10;
    gm_t5ghc3lnpmg2h gm_l11;
    {
        gm_b16_8 t8 = F.l0;
        gm_f_gm_files_aveniip_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t9) {
    } else {
        gm_tnpifv20irnph t10 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l9) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t10);
        goto gm_fdone;
    }
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
    gm_l10 = t11;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
    uint8_t t13 = (t12 > ((uint64_t)0ULL));
    if (t13) {
        void * t14 = gm_l2;
        gm_b16_8 t15 = F.l0;
        gm_b16_8 t16 = gm_l1;
        gm_t6j6smj7qoctu t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
        gm_b0_1 t18 = gm_f_push_klvfmse_sso7d0d((void *)NULL, cx, NULL, t14, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_epvducg_sso7d0d((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t19;
    }
    gm_b16_8 t20 = F.l0;
    gm_l4 = t20;
    {
        gm_node wn21 = {.eff = 2076700068, .kind = GM_LIT, .clauses = gm_hl6s5gct9vkh_sso7d0d, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t24 = gm_l4;
        gm_b0_1 t25 = gm_f_entries_44o5n9f_s62vc53((void *)NULL, (&wn21), NULL, t24);
        if (gm_unw.kind) {
            goto gm_ll23;
        }
    }
    goto gm_ls26;
gm_ll23:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we22; }
    goto gm_lad;
gm_ls26:;
gm_lb1:;
we22:;
    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_f_sort_skeree7(t27);
    gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_l5 = t28;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l6;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb2;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t35 = gm_l6;
                {
                    {
                        gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t33) + (uintptr_t)t35 * 16));
                        gm_l7 = t36;
                        gm_b16_8 t37 = gm_l7;
                        uint8_t t38 = gm_f_skipped_dir_orfng8m(t37);
                        if (t38) {
                            goto gm_lb4;
                        }
                        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint8_t t40 = ((t39 == ((uint64_t)0ULL)));
                        if (t40) {
                            gm_b16_8 t41 = gm_l7;
                            gm_l8 = t41;
                        } else {
                            gm_b16_8 t42 = gm_l1;
                            gm_b16_8 t43 = gm_l7;
                            gm_t6j6smj7qoctu t44;
                            GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t42);
                            GM_ST(gm_b16_8, ((uint8_t *)&t44 + 16), t43);
                            gm_b16_8 t45 = gm_f_format_d801g52_sso7d0d((void *)NULL, cx, NULL, &t44);
                            if (gm_unw.kind) {
                                goto gm_ll29;
                            }
                            gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
                            gm_l8 = t46;
                        }
                        gm_b16_8 t47 = F.l0;
                        gm_b16_8 t48 = gm_l7;
                        gm_b16_8 t49 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t47, t48);
                        if (gm_unw.kind) {
                            goto gm_ll29;
                        }
                        gm_b16_8 t50 = gm_l8;
                        void * t51 = gm_l2;
                        gm_f_module_dirs_jhoml99_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t49, t50, t51);
                        if (gm_unw.kind) {
                            goto gm_ll29;
                        }
                        uint8_t t52 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
                        if (t52) {
                        } else {
                            gm_tnpifv20irnph t53 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l11) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
                            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t53);
                            goto gm_fdone;
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 315, 5);
                }
gm_lb5:;
            }
gm_lb4:;
            uint64_t t54 = gm_l6;
            uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t55;
        }
    }
    goto gm_ls56;
gm_ll29:;
    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb2; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb4; }
    }
    goto gm_lad;
gm_ls56:;
gm_lb2:;
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) gm_b16_8 gm_f_output_files_u8nkud3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_output_files_u8nkud3 F;
    gm_b16_8 gm_l0; /* title */
    gm_b16_8 gm_l1; /* modules */
    gm_t9qkh0rsooc8d gm_l2; /* format */
    gm_b16_8 gm_l3; /* ext */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint8_t gm_l11; /* c */
    GM_STACK_CHECK(&F, 826u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9qkh0rsooc8d t12 = gm_l2;
    gm_b16_8 t13 = gm_f_extension_puphqf9(t12);
    gm_l3 = t13;
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_t8cfb6m((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t14;
    }
    gm_b16_8 t15 = gm_l1;
    gm_l5 = t15;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l6;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t21 = gm_l6;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t19) + (uintptr_t)t21 * 80), 80);
                        }
                        {
                            gm_trqfvmjtt4sij t22;
                            gm_f_list_uvfu1k1((void *)&t22, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l8 = t22;
                        }
                        gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 16));
                        gm_l9 = t23;
                        gm_l10 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t24 = gm_l10;
                                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint8_t t26 = (t24 < t25);
                                if (!t26) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t27 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                    uint64_t t29 = gm_l10;
                                    {
                                        {
                                            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t27) + (uintptr_t)t29 * 1));
                                            gm_l11 = t30;
                                            uint8_t t31 = gm_l11;
                                            uint8_t t32 = ((t31 == ((uint8_t)47ULL)));
                                            if (t32) {
                                                void * t33 = (void *)((uint8_t *)&F.l8);
                                                gm_b16_8 t34;
                                                GM_ST(void *, (uint8_t *)&t34, (void *)(gm_strcbt1c3upss));
                                                GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(3));
                                                gm_b0_1 t35 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t33, t34);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 183, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t36 = gm_l10;
                                uint64_t t37 = (uint64_t)((uint64_t)t36 + (uint64_t)((uint64_t)1ULL));
                                gm_l10 = t37;
                            }
                        }
gm_lb6:;
                        void * t38 = (void *)((uint8_t *)&F.l8);
                        gm_b16_8 t39 = gm_l3;
                        gm_tnpifv20irnph t40;
                        GM_ST(gm_b16_8, ((uint8_t *)&t40 + 0), t39);
                        gm_b0_1 t41 = gm_f_write_9nb6lp1((void *)NULL, cx, NULL, t38, t40);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            void * t42 = (void *)((uint8_t *)&F.l4);
                            gm_b16_8 t43 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 16));
                            gm_b16_8 t44 = gm_l3;
                            gm_t6j6smj7qoctu t45;
                            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t43);
                            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 16), t44);
                            gm_b16_8 t46 = gm_f_format_ahgk48j((void *)NULL, cx, NULL, &t45);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
                            void * t48 = (void *)((uint8_t *)&F.l7);
                            gm_t9qkh0rsooc8d t49 = gm_l2;
                            gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                            gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
                            gm_th2lqbo77pvsc t52;
                            GM_ST(uint8_t, (uint8_t *)&t52 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t52 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t52 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t52), t51);
                            ((uint8_t *)&t52)[16] = 1;
                            gm_b16_8 t53 = gm_f_render_module_pura37a((void *)NULL, cx, NULL, t48, t49, &t52);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6j6smj7qoctu t54;
                            GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t47);
                            GM_ST(gm_b16_8, ((uint8_t *)&t54 + 16), t53);
                            gm_b0_1 t55 = gm_f_push_hqq21k6((void *)NULL, cx, NULL, t42, &t54);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 181, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t56 = gm_l6;
            uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t57;
        }
    }
gm_lb1:;
    {
        void * t58 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t59 = gm_l3;
        gm_tnpifv20irnph t60;
        GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t59);
        gm_b16_8 t61 = gm_f_format_3bbfhut((void *)NULL, cx, NULL, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
        gm_b16_8 t63 = gm_l0;
        gm_b16_8 t64 = gm_l1;
        gm_t9qkh0rsooc8d t65 = gm_l2;
        gm_b16_8 t66 = gm_f_render_index_9evpnq7((void *)NULL, cx, NULL, t63, t64, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t67;
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t62);
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 16), t66);
        gm_b0_1 t68 = gm_f_push_hqq21k6((void *)NULL, cx, NULL, t58, &t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    F.ret = t69;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_output_files_u8nkud3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_output_files_u8nkud3 F;
    gm_b16_8 gm_l0; /* title */
    gm_b16_8 gm_l1; /* modules */
    gm_t9qkh0rsooc8d gm_l2; /* format */
    gm_b16_8 gm_l3; /* ext */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint8_t gm_l11; /* c */
    GM_STACK_CHECK(&F, 826u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9qkh0rsooc8d t12 = gm_l2;
    gm_b16_8 t13 = gm_f_extension_puphqf9(t12);
    gm_l3 = t13;
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_t8cfb6m_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t14;
    }
    gm_b16_8 t15 = gm_l1;
    gm_l5 = t15;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l6;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t21 = gm_l6;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t19) + (uintptr_t)t21 * 80), 80);
                        }
                        {
                            gm_trqfvmjtt4sij t22;
                            gm_f_list_uvfu1k1_sso7d0d((void *)&t22, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l8 = t22;
                        }
                        gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 16));
                        gm_l9 = t23;
                        gm_l10 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t24 = gm_l10;
                                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint8_t t26 = (t24 < t25);
                                if (!t26) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t27 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                    uint64_t t29 = gm_l10;
                                    {
                                        {
                                            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t27) + (uintptr_t)t29 * 1));
                                            gm_l11 = t30;
                                            uint8_t t31 = gm_l11;
                                            uint8_t t32 = ((t31 == ((uint8_t)47ULL)));
                                            if (t32) {
                                                void * t33 = (void *)((uint8_t *)&F.l8);
                                                gm_b16_8 t34;
                                                GM_ST(void *, (uint8_t *)&t34, (void *)(gm_strcbt1c3upss));
                                                GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(3));
                                                gm_b0_1 t35 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t33, t34);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 183, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t36 = gm_l10;
                                uint64_t t37 = (uint64_t)((uint64_t)t36 + (uint64_t)((uint64_t)1ULL));
                                gm_l10 = t37;
                            }
                        }
gm_lb6:;
                        void * t38 = (void *)((uint8_t *)&F.l8);
                        gm_b16_8 t39 = gm_l3;
                        gm_tnpifv20irnph t40;
                        GM_ST(gm_b16_8, ((uint8_t *)&t40 + 0), t39);
                        gm_b0_1 t41 = gm_f_write_9nb6lp1_sso7d0d((void *)NULL, cx, NULL, t38, t40);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            void * t42 = (void *)((uint8_t *)&F.l4);
                            gm_b16_8 t43 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 16));
                            gm_b16_8 t44 = gm_l3;
                            gm_t6j6smj7qoctu t45;
                            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t43);
                            GM_ST(gm_b16_8, ((uint8_t *)&t45 + 16), t44);
                            gm_b16_8 t46 = gm_f_format_ahgk48j_sso7d0d((void *)NULL, cx, NULL, &t45);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
                            void * t48 = (void *)((uint8_t *)&F.l7);
                            gm_t9qkh0rsooc8d t49 = gm_l2;
                            gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                            gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
                            gm_th2lqbo77pvsc t52;
                            GM_ST(uint8_t, (uint8_t *)&t52 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t52 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t52 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t52), t51);
                            ((uint8_t *)&t52)[16] = 1;
                            gm_b16_8 t53 = gm_f_render_module_pura37a_sso7d0d((void *)NULL, cx, NULL, t48, t49, &t52);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6j6smj7qoctu t54;
                            GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t47);
                            GM_ST(gm_b16_8, ((uint8_t *)&t54 + 16), t53);
                            gm_b0_1 t55 = gm_f_push_hqq21k6_sso7d0d((void *)NULL, cx, NULL, t42, &t54);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 181, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t56 = gm_l6;
            uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t57;
        }
    }
gm_lb1:;
    {
        void * t58 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t59 = gm_l3;
        gm_tnpifv20irnph t60;
        GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t59);
        gm_b16_8 t61 = gm_f_format_3bbfhut_sso7d0d((void *)NULL, cx, NULL, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
        gm_b16_8 t63 = gm_l0;
        gm_b16_8 t64 = gm_l1;
        gm_t9qkh0rsooc8d t65 = gm_l2;
        gm_b16_8 t66 = gm_f_render_index_9evpnq7_sso7d0d((void *)NULL, cx, NULL, t63, t64, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t67;
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t62);
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 16), t66);
        gm_b0_1 t68 = gm_f_push_hqq21k6_sso7d0d((void *)NULL, cx, NULL, t58, &t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    F.ret = t69;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_parse_args_o270pn4(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_args_o270pn4 F;
    gm_b16_8 gm_l0; /* args */
    gm_th2lqbo77pvsc gm_l1; /* path */
    uint64_t gm_l3; /* i */
    gm_b16_8 gm_l4; /* a */
    gm_b16_8 gm_l5; /* v */
    gm_b16_8 gm_l6; /* v */
    GM_STACK_CHECK(&F, 1266u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l7;
    gm_th2lqbo77pvsc gm_l8;
    gm_th2lqbo77pvsc gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    gm_th2lqbo77pvsc gm_l11;
    gm_tr9p0al4uuts6 gm_l12;
    gm_th2lqbo77pvsc gm_l13;
    gm_tr9p0al4uuts6 gm_l14;
    uint8_t gm_l15;
    gm_b16_8 gm_l16;
    {
        memset(&gm_l1, 0, sizeof gm_l1);
    }
    {
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(0));
        gm_t9qkh0rsooc8d t20 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_c5c4j291k0n));
        gm_th2lqbo77pvsc t21;
        memset(&t21, 0, sizeof t21);
        GM_ST(uint8_t, (uint8_t *)&F.l2 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&F.l2 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&F.l2 + 20, 0);
        GM_ST(uint8_t, (uint8_t *)&F.l2 + 51, 0);
        GM_ST(uint32_t, (uint8_t *)&F.l2 + 52, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l2 + 0), t19);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2 + 16), t20);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l2 + 24), t21);
        GM_ST(uint8_t, ((uint8_t *)&F.l2 + 48), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&F.l2 + 49), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&F.l2 + 50), ((uint8_t)0));
    }
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t22 = gm_l3;
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t24 = (t22 < t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                void * t25 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t27 = gm_l3;
                gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t25) + (uintptr_t)t27 * 16));
                gm_l4 = t28;
                uint64_t t29 = gm_l3;
                uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
                if (o31) gm_trap("integer overflow in `+`", gm_src5bc4unh0r6k6, 85, 9);
                uint64_t t32 = r30;
                gm_l3 = t32;
                {
                    {
                        gm_b16_8 t33 = gm_l4;
                        gm_b16_8 t34;
                        GM_ST(void *, (uint8_t *)&t34, (void *)(gm_sgktm44r9e4ua));
                        GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(5));
                        uint8_t t35 = (gm_eq0iqiubfm7e(((uint8_t *)&t33), ((uint8_t *)&t34)));
                        if (!t35) {
                            goto gm_lb5;
                        }
                        GM_ST(uint8_t, (((uint8_t *)&F.l2) + 48), ((uint8_t)1));
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        gm_b16_8 t36 = gm_l4;
                        gm_b16_8 t37;
                        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s3nde7fi3fml1));
                        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(7));
                        uint8_t t38 = (gm_eq0iqiubfm7e(((uint8_t *)&t36), ((uint8_t *)&t37)));
                        if (!t38) {
                            goto gm_lb6;
                        }
                        GM_ST(uint8_t, (((uint8_t *)&F.l2) + 49), ((uint8_t)1));
                        goto gm_lb4;
                    }
gm_lb6:;
                    {
                        gm_b16_8 t39 = gm_l4;
                        gm_b16_8 t40;
                        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sffd7ppku35fr));
                        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(9));
                        uint8_t t41 = (gm_eq0iqiubfm7e(((uint8_t *)&t39), ((uint8_t *)&t40)));
                        if (!t41) {
                            goto gm_lb7;
                        }
                        GM_ST(uint8_t, (((uint8_t *)&F.l2) + 50), ((uint8_t)1));
                        goto gm_lb4;
                    }
gm_lb7:;
                    {
                        gm_b16_8 t42 = gm_l4;
                        gm_b16_8 t43;
                        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s65qt8qo64cje));
                        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(2));
                        uint8_t t44 = (gm_eq0iqiubfm7e(((uint8_t *)&t42), ((uint8_t *)&t43)));
                        if (!t44) {
                            goto gm_lb8;
                        }
                        void * t45 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t47 = gm_l3;
                        uint8_t t48 = (t47 < t46);
                        if (t48) {
                            gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)t45) + (uintptr_t)t47 * 16));
                            GM_ST(uint8_t, (uint8_t *)&gm_l8 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l8 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l8 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l8), t49);
                            ((uint8_t *)&gm_l8)[16] = 1;
                        } else {
                            memset(&gm_l8, 0, sizeof gm_l8);
                        }
                        {
                            memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l8), 24);
                        }
                        uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
                        if (t50) {
                            gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
                            gm_l7 = t51;
                        } else {
                            gm_b16_8 t52;
                            GM_ST(void *, (uint8_t *)&t52, (void *)(gm_s816ceel7tvfh));
                            GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(17));
                            gm_tnpifv20irnph t53 = gm_f_fail_pivoe8l(t52);
                            memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
                            ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
                            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t53);
                            goto gm_fdone;
                        }
                        {
                            gm_b16_8 t54 = gm_l7;
                            gm_th2lqbo77pvsc t55;
                            GM_ST(uint8_t, (uint8_t *)&t55 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t55 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t55 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t55), t54);
                            ((uint8_t *)&t55)[16] = 1;
                            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l2) + 24), t55);
                        }
                        uint64_t t56 = gm_l3;
                        uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)1ULL), &r57);
                        if (o58) gm_trap("integer overflow in `+`", gm_src5bc4unh0r6k6, 92, 17);
                        uint64_t t59 = r57;
                        gm_l3 = t59;
                        goto gm_lb4;
                    }
gm_lb8:;
                    {
                        gm_b16_8 t60 = gm_l4;
                        gm_b16_8 t61;
                        GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sc37tjaf38s71));
                        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(8));
                        uint8_t t62 = (gm_eq0iqiubfm7e(((uint8_t *)&t60), ((uint8_t *)&t61)));
                        if (!t62) {
                            goto gm_lb9;
                        }
                        void * t63 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t65 = gm_l3;
                        uint8_t t66 = (t65 < t64);
                        if (t66) {
                            gm_b16_8 t67 = GM_LD(gm_b16_8, (((uint8_t *)t63) + (uintptr_t)t65 * 16));
                            GM_ST(uint8_t, (uint8_t *)&gm_l10 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l10 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l10 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l10), t67);
                            ((uint8_t *)&gm_l10)[16] = 1;
                        } else {
                            memset(&gm_l10, 0, sizeof gm_l10);
                        }
                        {
                            memmove(((uint8_t *)&gm_l11), ((uint8_t *)&gm_l10), 24);
                        }
                        uint8_t t68 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
                        if (t68) {
                            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                            gm_l5 = t69;
                        } else {
                            gm_b16_8 t70;
                            GM_ST(void *, (uint8_t *)&t70, (void *)(gm_sisjhd4gebqhp));
                            GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(24));
                            gm_tnpifv20irnph t71 = gm_f_fail_pivoe8l(t70);
                            memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
                            ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
                            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t71);
                            goto gm_fdone;
                        }
                        uint64_t t72 = gm_l3;
                        uint64_t r73; bool o74 = __builtin_add_overflow(t72, ((uint64_t)1ULL), &r73);
                        if (o74) gm_trap("integer overflow in `+`", gm_src5bc4unh0r6k6, 96, 17);
                        uint64_t t75 = r73;
                        gm_l3 = t75;
                        {
                            gm_b16_8 t76 = gm_l5;
                            gm_f_parse_format_o3drctc((void *)&gm_l12, (void *)NULL, cx, NULL, t76);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t77 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                        if (t77) {
                        } else {
                            gm_tnpifv20irnph t78 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l12) + 8));
                            memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
                            ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
                            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t78);
                            goto gm_fdone;
                        }
                        gm_t9qkh0rsooc8d t79 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l12) + 8));
                        GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 16), t79);
                        goto gm_lb4;
                    }
gm_lb9:;
                    {
                        {
                            {
                                {
                                    gm_b16_8 t80 = gm_l4;
                                    gm_b16_8 t81;
                                    GM_ST(void *, (uint8_t *)&t81, (void *)(gm_siupt3h9siv5v));
                                    GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(9));
                                    gm_f_strip_prefix_b4949s8((void *)&gm_l13, t80, t81);
                                }
                                uint8_t t82 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                                if (!t82) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                gm_l6 = t83;
                                {
                                    gm_b16_8 t84 = gm_l6;
                                    gm_f_parse_format_o3drctc((void *)&gm_l14, (void *)NULL, cx, NULL, t84);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t85 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                                if (t85) {
                                } else {
                                    gm_tnpifv20irnph t86 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l14) + 8));
                                    memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
                                    ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
                                    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t86);
                                    goto gm_fdone;
                                }
                                gm_t9qkh0rsooc8d t87 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l14) + 8));
                                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 16), t87);
                                goto gm_lb11;
                            }
gm_lb12:;
                            gm_b16_8 t88 = gm_l4;
                            gm_b16_8 t89;
                            GM_ST(void *, (uint8_t *)&t89, (void *)(gm_skolmnfc0ccbd));
                            GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(1));
                            uint8_t t90 = gm_f_starts_with_6vvt01e(t88, t89);
                            if (t90) {
                                gm_b16_8 t91 = gm_l4;
                                gm_tnpifv20irnph t92;
                                GM_ST(gm_b16_8, ((uint8_t *)&t92 + 0), t91);
                                gm_b16_8 t93 = gm_f_format_j0ggm04((void *)NULL, cx, NULL, t92);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
                                gm_tnpifv20irnph t95 = gm_f_fail_pivoe8l(t94);
                                memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
                                ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
                                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t95);
                                goto gm_fdone;
                            } else {
                                {
                                    {
                                        uint8_t t96 = (uint8_t)((((uint8_t *)&gm_l1))[16] != 0);
                                        if (t96) {
                                            goto gm_lb14;
                                        }
                                        gm_l15 = ((uint8_t)0);
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                    {
                                        gm_l15 = ((uint8_t)1);
                                        goto gm_lb13;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 105, 24);
                                }
gm_lb13:;
                                uint8_t t97 = gm_l15;
                                if (t97) {
                                    gm_b16_8 t98;
                                    GM_ST(void *, (uint8_t *)&t98, (void *)(gm_si3f75dnj7pb9));
                                    GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(25));
                                    gm_tnpifv20irnph t99 = gm_f_fail_pivoe8l(t98);
                                    memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
                                    ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
                                    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t99);
                                    goto gm_fdone;
                                }
                                gm_b16_8 t100 = gm_l4;
                                GM_ST(uint8_t, (uint8_t *)&gm_l1 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l1 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l1 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l1), t100);
                                ((uint8_t *)&gm_l1)[16] = 1;
                            }
                        }
gm_lb11:;
                        goto gm_lb4;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 86, 9);
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l1))[16] != 0);
    if (t101) {
        gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
        gm_l16 = t102;
    } else {
        gm_b16_8 t103;
        GM_ST(void *, (uint8_t *)&t103, (void *)(gm_s1r2hqmnh3o3j));
        GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(15));
        gm_tnpifv20irnph t104 = gm_f_fail_pivoe8l(t103);
        memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
        ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t104);
        goto gm_fdone;
    }
    gm_b16_8 t105 = gm_l16;
    GM_ST(gm_b16_8, ((uint8_t *)&F.l2), t105);
    {
        {
            uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 49));
            if (!t106) {
                goto gm_lb17;
            }
            gm_t9qkh0rsooc8d t107 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 16));
            uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&t107) + 0));
            uint8_t t109 = (uint8_t)((t108 == ((uint8_t)1ULL)));
            if (!t109) {
                goto gm_lb17;
            }
            gm_b16_8 t110;
            GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sovuv2u21g5ui));
            GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(52));
            gm_t9qkh0rsooc8d t111;
            GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)1ULL));
            gm_tnpifv20irnph t112 = gm_f_fail_pivoe8l(t110);
            memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
            ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t112);
            goto gm_fdone;
        }
gm_lb17:;
    }
gm_lb16:;
    {
        gm_t23p152isb72d t113 = GM_LD(gm_t23p152isb72d, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 0;
        GM_ST(gm_t23p152isb72d, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t113);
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
__attribute__((aligned(4))) void gm_f_parse_args_o270pn4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_args_o270pn4 F;
    gm_b16_8 gm_l0; /* args */
    gm_th2lqbo77pvsc gm_l1; /* path */
    uint64_t gm_l3; /* i */
    gm_b16_8 gm_l4; /* a */
    gm_b16_8 gm_l5; /* v */
    gm_b16_8 gm_l6; /* v */
    GM_STACK_CHECK(&F, 1266u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l7;
    gm_th2lqbo77pvsc gm_l8;
    gm_th2lqbo77pvsc gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    gm_th2lqbo77pvsc gm_l11;
    gm_tr9p0al4uuts6 gm_l12;
    gm_th2lqbo77pvsc gm_l13;
    gm_tr9p0al4uuts6 gm_l14;
    uint8_t gm_l15;
    gm_b16_8 gm_l16;
    {
        memset(&gm_l1, 0, sizeof gm_l1);
    }
    {
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(0));
        gm_t9qkh0rsooc8d t20 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_c5c4j291k0n));
        gm_th2lqbo77pvsc t21;
        memset(&t21, 0, sizeof t21);
        GM_ST(uint8_t, (uint8_t *)&F.l2 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&F.l2 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&F.l2 + 20, 0);
        GM_ST(uint8_t, (uint8_t *)&F.l2 + 51, 0);
        GM_ST(uint32_t, (uint8_t *)&F.l2 + 52, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l2 + 0), t19);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2 + 16), t20);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l2 + 24), t21);
        GM_ST(uint8_t, ((uint8_t *)&F.l2 + 48), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&F.l2 + 49), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&F.l2 + 50), ((uint8_t)0));
    }
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t22 = gm_l3;
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t24 = (t22 < t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                void * t25 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t27 = gm_l3;
                gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t25) + (uintptr_t)t27 * 16));
                gm_l4 = t28;
                uint64_t t29 = gm_l3;
                uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
                if (o31) gm_trap("integer overflow in `+`", gm_src5bc4unh0r6k6, 85, 9);
                uint64_t t32 = r30;
                gm_l3 = t32;
                {
                    {
                        gm_b16_8 t33 = gm_l4;
                        gm_b16_8 t34;
                        GM_ST(void *, (uint8_t *)&t34, (void *)(gm_sgktm44r9e4ua));
                        GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(5));
                        uint8_t t35 = (gm_eq0iqiubfm7e(((uint8_t *)&t33), ((uint8_t *)&t34)));
                        if (!t35) {
                            goto gm_lb5;
                        }
                        GM_ST(uint8_t, (((uint8_t *)&F.l2) + 48), ((uint8_t)1));
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        gm_b16_8 t36 = gm_l4;
                        gm_b16_8 t37;
                        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s3nde7fi3fml1));
                        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(7));
                        uint8_t t38 = (gm_eq0iqiubfm7e(((uint8_t *)&t36), ((uint8_t *)&t37)));
                        if (!t38) {
                            goto gm_lb6;
                        }
                        GM_ST(uint8_t, (((uint8_t *)&F.l2) + 49), ((uint8_t)1));
                        goto gm_lb4;
                    }
gm_lb6:;
                    {
                        gm_b16_8 t39 = gm_l4;
                        gm_b16_8 t40;
                        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sffd7ppku35fr));
                        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(9));
                        uint8_t t41 = (gm_eq0iqiubfm7e(((uint8_t *)&t39), ((uint8_t *)&t40)));
                        if (!t41) {
                            goto gm_lb7;
                        }
                        GM_ST(uint8_t, (((uint8_t *)&F.l2) + 50), ((uint8_t)1));
                        goto gm_lb4;
                    }
gm_lb7:;
                    {
                        gm_b16_8 t42 = gm_l4;
                        gm_b16_8 t43;
                        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s65qt8qo64cje));
                        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(2));
                        uint8_t t44 = (gm_eq0iqiubfm7e(((uint8_t *)&t42), ((uint8_t *)&t43)));
                        if (!t44) {
                            goto gm_lb8;
                        }
                        void * t45 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t47 = gm_l3;
                        uint8_t t48 = (t47 < t46);
                        if (t48) {
                            gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)t45) + (uintptr_t)t47 * 16));
                            GM_ST(uint8_t, (uint8_t *)&gm_l8 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l8 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l8 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l8), t49);
                            ((uint8_t *)&gm_l8)[16] = 1;
                        } else {
                            memset(&gm_l8, 0, sizeof gm_l8);
                        }
                        {
                            memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l8), 24);
                        }
                        uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
                        if (t50) {
                            gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
                            gm_l7 = t51;
                        } else {
                            gm_b16_8 t52;
                            GM_ST(void *, (uint8_t *)&t52, (void *)(gm_s816ceel7tvfh));
                            GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(17));
                            gm_tnpifv20irnph t53 = gm_f_fail_pivoe8l(t52);
                            memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
                            ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
                            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t53);
                            goto gm_fdone;
                        }
                        {
                            gm_b16_8 t54 = gm_l7;
                            gm_th2lqbo77pvsc t55;
                            GM_ST(uint8_t, (uint8_t *)&t55 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t55 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t55 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t55), t54);
                            ((uint8_t *)&t55)[16] = 1;
                            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l2) + 24), t55);
                        }
                        uint64_t t56 = gm_l3;
                        uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)1ULL), &r57);
                        if (o58) gm_trap("integer overflow in `+`", gm_src5bc4unh0r6k6, 92, 17);
                        uint64_t t59 = r57;
                        gm_l3 = t59;
                        goto gm_lb4;
                    }
gm_lb8:;
                    {
                        gm_b16_8 t60 = gm_l4;
                        gm_b16_8 t61;
                        GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sc37tjaf38s71));
                        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(8));
                        uint8_t t62 = (gm_eq0iqiubfm7e(((uint8_t *)&t60), ((uint8_t *)&t61)));
                        if (!t62) {
                            goto gm_lb9;
                        }
                        void * t63 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t65 = gm_l3;
                        uint8_t t66 = (t65 < t64);
                        if (t66) {
                            gm_b16_8 t67 = GM_LD(gm_b16_8, (((uint8_t *)t63) + (uintptr_t)t65 * 16));
                            GM_ST(uint8_t, (uint8_t *)&gm_l10 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l10 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l10 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l10), t67);
                            ((uint8_t *)&gm_l10)[16] = 1;
                        } else {
                            memset(&gm_l10, 0, sizeof gm_l10);
                        }
                        {
                            memmove(((uint8_t *)&gm_l11), ((uint8_t *)&gm_l10), 24);
                        }
                        uint8_t t68 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
                        if (t68) {
                            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                            gm_l5 = t69;
                        } else {
                            gm_b16_8 t70;
                            GM_ST(void *, (uint8_t *)&t70, (void *)(gm_sisjhd4gebqhp));
                            GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(24));
                            gm_tnpifv20irnph t71 = gm_f_fail_pivoe8l(t70);
                            memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
                            ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
                            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t71);
                            goto gm_fdone;
                        }
                        uint64_t t72 = gm_l3;
                        uint64_t r73; bool o74 = __builtin_add_overflow(t72, ((uint64_t)1ULL), &r73);
                        if (o74) gm_trap("integer overflow in `+`", gm_src5bc4unh0r6k6, 96, 17);
                        uint64_t t75 = r73;
                        gm_l3 = t75;
                        {
                            gm_b16_8 t76 = gm_l5;
                            gm_f_parse_format_o3drctc_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t76);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t77 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                        if (t77) {
                        } else {
                            gm_tnpifv20irnph t78 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l12) + 8));
                            memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
                            ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
                            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t78);
                            goto gm_fdone;
                        }
                        gm_t9qkh0rsooc8d t79 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l12) + 8));
                        GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 16), t79);
                        goto gm_lb4;
                    }
gm_lb9:;
                    {
                        {
                            {
                                {
                                    gm_b16_8 t80 = gm_l4;
                                    gm_b16_8 t81;
                                    GM_ST(void *, (uint8_t *)&t81, (void *)(gm_siupt3h9siv5v));
                                    GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(9));
                                    gm_f_strip_prefix_b4949s8((void *)&gm_l13, t80, t81);
                                }
                                uint8_t t82 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                                if (!t82) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                gm_l6 = t83;
                                {
                                    gm_b16_8 t84 = gm_l6;
                                    gm_f_parse_format_o3drctc_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t84);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t85 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                                if (t85) {
                                } else {
                                    gm_tnpifv20irnph t86 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l14) + 8));
                                    memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
                                    ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
                                    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t86);
                                    goto gm_fdone;
                                }
                                gm_t9qkh0rsooc8d t87 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l14) + 8));
                                GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 16), t87);
                                goto gm_lb11;
                            }
gm_lb12:;
                            gm_b16_8 t88 = gm_l4;
                            gm_b16_8 t89;
                            GM_ST(void *, (uint8_t *)&t89, (void *)(gm_skolmnfc0ccbd));
                            GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(1));
                            uint8_t t90 = gm_f_starts_with_6vvt01e(t88, t89);
                            if (t90) {
                                gm_b16_8 t91 = gm_l4;
                                gm_tnpifv20irnph t92;
                                GM_ST(gm_b16_8, ((uint8_t *)&t92 + 0), t91);
                                gm_b16_8 t93 = gm_f_format_j0ggm04_sso7d0d((void *)NULL, cx, NULL, t92);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
                                gm_tnpifv20irnph t95 = gm_f_fail_pivoe8l(t94);
                                memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
                                ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
                                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t95);
                                goto gm_fdone;
                            } else {
                                {
                                    {
                                        uint8_t t96 = (uint8_t)((((uint8_t *)&gm_l1))[16] != 0);
                                        if (t96) {
                                            goto gm_lb14;
                                        }
                                        gm_l15 = ((uint8_t)0);
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                    {
                                        gm_l15 = ((uint8_t)1);
                                        goto gm_lb13;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 105, 24);
                                }
gm_lb13:;
                                uint8_t t97 = gm_l15;
                                if (t97) {
                                    gm_b16_8 t98;
                                    GM_ST(void *, (uint8_t *)&t98, (void *)(gm_si3f75dnj7pb9));
                                    GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(25));
                                    gm_tnpifv20irnph t99 = gm_f_fail_pivoe8l(t98);
                                    memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
                                    ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
                                    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t99);
                                    goto gm_fdone;
                                }
                                gm_b16_8 t100 = gm_l4;
                                GM_ST(uint8_t, (uint8_t *)&gm_l1 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l1 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l1 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l1), t100);
                                ((uint8_t *)&gm_l1)[16] = 1;
                            }
                        }
gm_lb11:;
                        goto gm_lb4;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 86, 9);
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l1))[16] != 0);
    if (t101) {
        gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
        gm_l16 = t102;
    } else {
        gm_b16_8 t103;
        GM_ST(void *, (uint8_t *)&t103, (void *)(gm_s1r2hqmnh3o3j));
        GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(15));
        gm_tnpifv20irnph t104 = gm_f_fail_pivoe8l(t103);
        memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
        ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t104);
        goto gm_fdone;
    }
    gm_b16_8 t105 = gm_l16;
    GM_ST(gm_b16_8, ((uint8_t *)&F.l2), t105);
    {
        {
            uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 49));
            if (!t106) {
                goto gm_lb17;
            }
            gm_t9qkh0rsooc8d t107 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 16));
            uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&t107) + 0));
            uint8_t t109 = (uint8_t)((t108 == ((uint8_t)1ULL)));
            if (!t109) {
                goto gm_lb17;
            }
            gm_b16_8 t110;
            GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sovuv2u21g5ui));
            GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(52));
            gm_t9qkh0rsooc8d t111;
            GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)1ULL));
            gm_tnpifv20irnph t112 = gm_f_fail_pivoe8l(t110);
            memset(&(*(gm_t9mf4erbhfipo *)gm_out), 0, sizeof (*(gm_t9mf4erbhfipo *)gm_out));
            ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t112);
            goto gm_fdone;
        }
gm_lb17:;
    }
gm_lb16:;
    {
        gm_t23p152isb72d t113 = GM_LD(gm_t23p152isb72d, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out))[0] = 0;
        GM_ST(gm_t23p152isb72d, ((uint8_t *)&(*(gm_t9mf4erbhfipo *)gm_out) + 8), t113);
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
inline __attribute__((aligned(4))) void gm_f_parse_format_o3drctc(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_format_o3drctc F;
    gm_b16_8 gm_l0; /* v */
    GM_STACK_CHECK(&F, 221u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tr9p0al4uuts6 gm_l1;
    {
        {
            {
                {
                    gm_b16_8 t9 = gm_l0;
                    gm_b16_8 t10;
                    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sm06nsg0msdgd));
                    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(8));
                    uint8_t t11 = (gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
                    if (!t11) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_b16_8 t12 = gm_l0;
                    gm_b16_8 t13;
                    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s9loa14tklecu));
                    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(2));
                    uint8_t t14 = (gm_eq0iqiubfm7e(((uint8_t *)&t12), ((uint8_t *)&t13)));
                    if (!t14) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_t9qkh0rsooc8d t15;
            GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)0ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l1 + 16, 0);
            ((uint8_t *)&gm_l1)[0] = 0;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l1 + 8), t15);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_b16_8 t16 = gm_l0;
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sjef1iqti8f5h));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(4));
            uint8_t t18 = (gm_eq0iqiubfm7e(((uint8_t *)&t16), ((uint8_t *)&t17)));
            if (!t18) {
                goto gm_lb6;
            }
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)1ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l1 + 16, 0);
            ((uint8_t *)&gm_l1)[0] = 0;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l1 + 8), t19);
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_b16_8 t20 = gm_l0;
            gm_tnpifv20irnph t21;
            GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
            gm_b16_8 t22 = gm_f_format_2bs6k7l((void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_tnpifv20irnph t24 = gm_f_fail_pivoe8l(t23);
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 4, 0);
            ((uint8_t *)&gm_l1)[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&gm_l1 + 8), t24);
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 73, 64);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l1), 24);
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
inline __attribute__((aligned(4))) void gm_f_parse_format_o3drctc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_format_o3drctc F;
    gm_b16_8 gm_l0; /* v */
    GM_STACK_CHECK(&F, 221u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tr9p0al4uuts6 gm_l1;
    {
        {
            {
                {
                    gm_b16_8 t9 = gm_l0;
                    gm_b16_8 t10;
                    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sm06nsg0msdgd));
                    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(8));
                    uint8_t t11 = (gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
                    if (!t11) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_b16_8 t12 = gm_l0;
                    gm_b16_8 t13;
                    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s9loa14tklecu));
                    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(2));
                    uint8_t t14 = (gm_eq0iqiubfm7e(((uint8_t *)&t12), ((uint8_t *)&t13)));
                    if (!t14) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_t9qkh0rsooc8d t15;
            GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)0ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l1 + 16, 0);
            ((uint8_t *)&gm_l1)[0] = 0;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l1 + 8), t15);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_b16_8 t16 = gm_l0;
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sjef1iqti8f5h));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(4));
            uint8_t t18 = (gm_eq0iqiubfm7e(((uint8_t *)&t16), ((uint8_t *)&t17)));
            if (!t18) {
                goto gm_lb6;
            }
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)1ULL));
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l1 + 16, 0);
            ((uint8_t *)&gm_l1)[0] = 0;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l1 + 8), t19);
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_b16_8 t20 = gm_l0;
            gm_tnpifv20irnph t21;
            GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
            gm_b16_8 t22 = gm_f_format_2bs6k7l_sso7d0d((void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_tnpifv20irnph t24 = gm_f_fail_pivoe8l(t23);
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 4, 0);
            ((uint8_t *)&gm_l1)[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&gm_l1 + 8), t24);
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 73, 64);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l1), 24);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_render_index_9evpnq7(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_render_index_9evpnq7 F;
    gm_b16_8 gm_l0; /* title */
    gm_b16_8 gm_l1; /* modules */
    gm_t9qkh0rsooc8d gm_l2; /* format */
    GM_STACK_CHECK(&F, 197u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l3;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)0ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7 = gm_l0;
            gm_b16_8 t8 = gm_l1;
            gm_b16_8 t9 = gm_f_markdown_index_lbn6i7f((void *)NULL, cx, NULL, t7, t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)1ULL));
            if (!t11) {
                goto gm_lb3;
            }
            gm_b16_8 t12 = gm_l0;
            gm_b16_8 t13 = gm_l1;
            gm_b16_8 t14 = gm_f_html_index_rfen8qq((void *)NULL, cx, NULL, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t14;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 57, 101);
    }
gm_lb1:;
    gm_b16_8 t15 = gm_l3;
    F.ret = t15;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_render_index_9evpnq7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_render_index_9evpnq7 F;
    gm_b16_8 gm_l0; /* title */
    gm_b16_8 gm_l1; /* modules */
    gm_t9qkh0rsooc8d gm_l2; /* format */
    GM_STACK_CHECK(&F, 197u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l3;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)0ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7 = gm_l0;
            gm_b16_8 t8 = gm_l1;
            gm_b16_8 t9 = gm_f_markdown_index_lbn6i7f_sso7d0d((void *)NULL, cx, NULL, t7, t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)1ULL));
            if (!t11) {
                goto gm_lb3;
            }
            gm_b16_8 t12 = gm_l0;
            gm_b16_8 t13 = gm_l1;
            gm_b16_8 t14 = gm_f_html_index_rfen8qq_sso7d0d((void *)NULL, cx, NULL, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t14;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 57, 101);
    }
gm_lb1:;
    gm_b16_8 t15 = gm_l3;
    F.ret = t15;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_render_module_pura37a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, const void * a2) {
    struct gm_fr_render_module_pura37a F;
    void * gm_l0; /* m */
    gm_t9qkh0rsooc8d gm_l1; /* format */
    gm_th2lqbo77pvsc gm_l2; /* index */
    GM_STACK_CHECK(&F, 149u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_b16_8 gm_l3;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)0ULL));
            if (!t6) {
                goto gm_lb2;
            }
            void * t7 = gm_l0;
            gm_b16_8 t8 = gm_f_markdown_module_np7eu1e((void *)NULL, cx, NULL, t7, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l2)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)1ULL));
            if (!t10) {
                goto gm_lb3;
            }
            void * t11 = gm_l0;
            gm_b16_8 t12 = gm_f_html_module_aegjhhp((void *)NULL, cx, NULL, t11, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l2)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t12;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 51, 96);
    }
gm_lb1:;
    gm_b16_8 t13 = gm_l3;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_render_module_pura37a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, const void * a2) {
    struct gm_fr_render_module_pura37a F;
    void * gm_l0; /* m */
    gm_t9qkh0rsooc8d gm_l1; /* format */
    gm_th2lqbo77pvsc gm_l2; /* index */
    GM_STACK_CHECK(&F, 149u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_b16_8 gm_l3;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)0ULL));
            if (!t6) {
                goto gm_lb2;
            }
            void * t7 = gm_l0;
            gm_b16_8 t8 = gm_f_markdown_module_np7eu1e_sso7d0d((void *)NULL, cx, NULL, t7, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l2)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)1ULL));
            if (!t10) {
                goto gm_lb3;
            }
            void * t11 = gm_l0;
            gm_b16_8 t12 = gm_f_html_module_aegjhhp_sso7d0d((void *)NULL, cx, NULL, t11, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l2)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t12;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 51, 96);
    }
gm_lb1:;
    gm_b16_8 t13 = gm_l3;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_root_name_oq0k9a2(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_root_name_oq0k9a2 F;
    gm_b16_8 gm_l0; /* path */
    gm_toe5fmr3vvf4d gm_l1; /* e */
    gm_b16_8 gm_l2; /* canon */
    gm_th2lqbo77pvsc gm_l3; /* dir */
    gm_b16_8 gm_l5; /* d */
    gm_b16_8 gm_l7; /* p */
    uint64_t gm_l8; /* i */
    gm_th2lqbo77pvsc gm_l9; /* name */
    GM_STACK_CHECK(&F, 1041u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5j14m8ru132p gm_l10;
    gm_tih6h4avv5nrb gm_l11;
    gm_b16_8 gm_l12;
    {
        gm_b16_8 t9 = gm_l0;
        gm_node *pn10 = gm_find(cx, 2126215853);
        if (!pn10) gm_trap("no handler installed for effect `Fs`", gm_src5bc4unh0r6k6, 232, 9);
        gm_tih6h4avv5nrb t11;
        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn10->clauses[5])((void *)&t11, pn10->env, pn10->hctx, pn10, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t11;
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t12) {
        memmove(((uint8_t *)&gm_l10), (((uint8_t *)&gm_l11) + 8), 32);
    } else {
        gm_toe5fmr3vvf4d t13 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l11) + 8));
        gm_l1 = t13;
        {
            gm_b16_8 t14 = gm_l0;
            gm_toe5fmr3vvf4d t15 = gm_l1;
            gm_b16_8 t16 = gm_f_describe_50denkn(t15);
            gm_t6j6smj7qoctu t17;
            GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t14);
            GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
            gm_b16_8 t18 = gm_f_format_9qajkj8((void *)NULL, cx, NULL, &t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
            gm_tnpifv20irnph t20 = gm_f_fail_pivoe8l(t19);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t20);
            goto gm_fdone;
        }
    }
    {
    }
    gm_b16_8 t21 = gm_f_working_dir_dj7eq93((void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t22 = gm_l0;
    gm_b16_8 t23 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t24 = gm_f_normalize_bch4n2l((void *)NULL, cx, NULL, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t24;
    gm_b16_8 t25 = gm_l2;
    uint8_t t26 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t26) {
        gm_b16_8 t27 = gm_l2;
        GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l3), t27);
        ((uint8_t *)&gm_l3)[16] = 1;
    } else {
        gm_b16_8 t28 = gm_l2;
        gm_f_parent_lk0iero((void *)&gm_l3, (void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t29;
        gm_f_list_epvducg((void *)&t29, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t29;
    }
    {
        {
            uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (!t30) {
                goto gm_lb2;
            }
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            gm_l5 = t31;
            gm_b16_8 t32 = gm_l5;
            gm_f_split_cbk4ks8((void *)&F.l6, (void *)NULL, cx, NULL, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
            uint8_t t34 = (t33 > ((uint64_t)0ULL));
            if (t34) {
                void * t35 = (void *)((uint8_t *)&F.l4);
                gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                gm_b0_1 t37 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t35, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t38 = (void *)((uint8_t *)&F.l4);
            gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 16));
            gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
            gm_b0_1 t41 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t38, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_l7 = t42;
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
    gm_l8 = t43;
    {
        for (;;) {
            uint64_t t44 = gm_l8;
            uint8_t t45 = (t44 > ((uint64_t)1ULL));
            if (!t45) {
                goto gm_lb3;
            }
            {
                uint64_t t46 = gm_l8;
                uint64_t x49 = t46;
                uint64_t r47 = (uint64_t)(x49 - ((uint64_t)1ULL)); bool o48 = r47 > x49;
                if (o48) gm_trap("integer overflow in `-`", gm_src5bc4unh0r6k6, 246, 9);
                uint64_t t50 = r47;
                gm_l8 = t50;
                {
                    {
                        void * t51 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t53 = gm_l8;
                        uint64_t x56 = t53;
                        uint64_t r54 = (uint64_t)(x56 - ((uint64_t)1ULL)); bool o55 = r54 > x56;
                        if (o55) gm_trap("integer overflow in `-`", gm_src5bc4unh0r6k6, 247, 14);
                        uint64_t t57 = r54;
                        if ((uintptr_t)t57 >= (uintptr_t)(t52)) gm_trap_index((uintptr_t)t57, t52, gm_src5bc4unh0r6k6, 247, 12);
                        gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)t51) + (uintptr_t)t57 * 16));
                        gm_b16_8 t59;
                        GM_ST(void *, (uint8_t *)&t59, (void *)(gm_sv61f25m0b9gs));
                        GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(3));
                        uint8_t t60 = (gm_eq0iqiubfm7e(((uint8_t *)&t58), ((uint8_t *)&t59)));
                        if (!t60) {
                            goto gm_lb7;
                        }
                        void * t61 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t63 = gm_l8;
                        if ((uintptr_t)t63 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t63, t62, gm_src5bc4unh0r6k6, 247, 34);
                        gm_b16_8 t64 = GM_LD(gm_b16_8, (((uint8_t *)t61) + (uintptr_t)t63 * 16));
                        gm_b16_8 t65;
                        GM_ST(void *, (uint8_t *)&t65, (void *)(gm_s8sv6qdepk5ba));
                        GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(3));
                        uint8_t t66 = (gm_eq0iqiubfm7e(((uint8_t *)&t64), ((uint8_t *)&t65)));
                        if (!t66) {
                            goto gm_lb7;
                        }
                        void * t67 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t69 = gm_l8;
                        uint64_t t70 = (uintptr_t)t69;
                        uint64_t t71 = (uintptr_t)t68;
                        if (t70 > t71 || t71 > (uintptr_t)t68) gm_trap_slice(t70, t71, t68, gm_src5bc4unh0r6k6, 249, 25);
                        uint64_t t72 = ((uintptr_t)t68) - (uintptr_t)t69;
                        gm_b16_8 t73;
                        GM_ST(void *, (uint8_t *)&t73, (void *)(((uint8_t *)t67 + (uintptr_t)t69 * 16)));
                        GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(t72));
                        gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&t73));
                        gm_b16_8 t75;
                        GM_ST(void *, (uint8_t *)&t75, (void *)(gm_st3ja0nqi37bv));
                        GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(1));
                        gm_b16_8 t76 = gm_f_join_e7fm1oo((void *)NULL, cx, NULL, t74, t75);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t76);
                        goto gm_fdone;
                    }
gm_lb7:;
                }
gm_lb6:;
            }
gm_lb5:;
        }
    }
gm_lb3:;
    gm_b16_8 t77 = gm_l2;
    uint8_t t78 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t77);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t78) {
        gm_b16_8 t79 = gm_l2;
        gm_f_file_name_em7v8lv((void *)&gm_l9, (void *)NULL, cx, NULL, t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        gm_b16_8 t80 = gm_l2;
        gm_f_file_stem_v6vrs6i((void *)&gm_l9, (void *)NULL, cx, NULL, t80);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t81 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
    if (t81) {
        gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
        gm_l12 = t82;
    } else {
        gm_b16_8 t83;
        GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sbgl5dgur8udg));
        GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(6));
        gm_l12 = t83;
    }
    {
        gm_b16_8 t84 = gm_l12;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t84);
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
__attribute__((aligned(4))) void gm_f_root_name_oq0k9a2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_root_name_oq0k9a2 F;
    gm_b16_8 gm_l0; /* path */
    gm_toe5fmr3vvf4d gm_l1; /* e */
    gm_b16_8 gm_l2; /* canon */
    gm_th2lqbo77pvsc gm_l3; /* dir */
    gm_b16_8 gm_l5; /* d */
    gm_b16_8 gm_l7; /* p */
    uint64_t gm_l8; /* i */
    gm_th2lqbo77pvsc gm_l9; /* name */
    GM_STACK_CHECK(&F, 1041u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5j14m8ru132p gm_l10;
    gm_tih6h4avv5nrb gm_l11;
    gm_b16_8 gm_l12;
    {
        gm_b16_8 t9 = gm_l0;
        gm_node *pn10 = gm_find(cx, 2126215853);
        if (!pn10) gm_trap("no handler installed for effect `Fs`", gm_src5bc4unh0r6k6, 232, 9);
        gm_tih6h4avv5nrb t11;
        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn10->clauses[5])((void *)&t11, pn10->env, pn10->hctx, pn10, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t11;
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t12) {
        memmove(((uint8_t *)&gm_l10), (((uint8_t *)&gm_l11) + 8), 32);
    } else {
        gm_toe5fmr3vvf4d t13 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l11) + 8));
        gm_l1 = t13;
        {
            gm_b16_8 t14 = gm_l0;
            gm_toe5fmr3vvf4d t15 = gm_l1;
            gm_b16_8 t16 = gm_f_describe_50denkn(t15);
            gm_t6j6smj7qoctu t17;
            GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t14);
            GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
            gm_b16_8 t18 = gm_f_format_9qajkj8_sso7d0d((void *)NULL, cx, NULL, &t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
            gm_tnpifv20irnph t20 = gm_f_fail_pivoe8l(t19);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t20);
            goto gm_fdone;
        }
    }
    {
    }
    gm_b16_8 t21 = gm_f_working_dir_dj7eq93_sso7d0d((void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t22 = gm_l0;
    gm_b16_8 t23 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t24 = gm_f_normalize_bch4n2l_sso7d0d((void *)NULL, cx, NULL, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t24;
    gm_b16_8 t25 = gm_l2;
    uint8_t t26 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t26) {
        gm_b16_8 t27 = gm_l2;
        GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l3), t27);
        ((uint8_t *)&gm_l3)[16] = 1;
    } else {
        gm_b16_8 t28 = gm_l2;
        gm_f_parent_lk0iero_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t29;
        gm_f_list_epvducg_sso7d0d((void *)&t29, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t29;
    }
    {
        {
            uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (!t30) {
                goto gm_lb2;
            }
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            gm_l5 = t31;
            gm_b16_8 t32 = gm_l5;
            gm_f_split_cbk4ks8_sso7d0d((void *)&F.l6, (void *)NULL, cx, NULL, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
            uint8_t t34 = (t33 > ((uint64_t)0ULL));
            if (t34) {
                void * t35 = (void *)((uint8_t *)&F.l4);
                gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                gm_b0_1 t37 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t35, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t38 = (void *)((uint8_t *)&F.l4);
            gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 16));
            gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
            gm_b0_1 t41 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t38, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_l7 = t42;
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
    gm_l8 = t43;
    {
        for (;;) {
            uint64_t t44 = gm_l8;
            uint8_t t45 = (t44 > ((uint64_t)1ULL));
            if (!t45) {
                goto gm_lb3;
            }
            {
                uint64_t t46 = gm_l8;
                uint64_t x49 = t46;
                uint64_t r47 = (uint64_t)(x49 - ((uint64_t)1ULL)); bool o48 = r47 > x49;
                if (o48) gm_trap("integer overflow in `-`", gm_src5bc4unh0r6k6, 246, 9);
                uint64_t t50 = r47;
                gm_l8 = t50;
                {
                    {
                        void * t51 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t53 = gm_l8;
                        uint64_t x56 = t53;
                        uint64_t r54 = (uint64_t)(x56 - ((uint64_t)1ULL)); bool o55 = r54 > x56;
                        if (o55) gm_trap("integer overflow in `-`", gm_src5bc4unh0r6k6, 247, 14);
                        uint64_t t57 = r54;
                        if ((uintptr_t)t57 >= (uintptr_t)(t52)) gm_trap_index((uintptr_t)t57, t52, gm_src5bc4unh0r6k6, 247, 12);
                        gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)t51) + (uintptr_t)t57 * 16));
                        gm_b16_8 t59;
                        GM_ST(void *, (uint8_t *)&t59, (void *)(gm_sv61f25m0b9gs));
                        GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(3));
                        uint8_t t60 = (gm_eq0iqiubfm7e(((uint8_t *)&t58), ((uint8_t *)&t59)));
                        if (!t60) {
                            goto gm_lb7;
                        }
                        void * t61 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t63 = gm_l8;
                        if ((uintptr_t)t63 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t63, t62, gm_src5bc4unh0r6k6, 247, 34);
                        gm_b16_8 t64 = GM_LD(gm_b16_8, (((uint8_t *)t61) + (uintptr_t)t63 * 16));
                        gm_b16_8 t65;
                        GM_ST(void *, (uint8_t *)&t65, (void *)(gm_s8sv6qdepk5ba));
                        GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(3));
                        uint8_t t66 = (gm_eq0iqiubfm7e(((uint8_t *)&t64), ((uint8_t *)&t65)));
                        if (!t66) {
                            goto gm_lb7;
                        }
                        void * t67 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t69 = gm_l8;
                        uint64_t t70 = (uintptr_t)t69;
                        uint64_t t71 = (uintptr_t)t68;
                        if (t70 > t71 || t71 > (uintptr_t)t68) gm_trap_slice(t70, t71, t68, gm_src5bc4unh0r6k6, 249, 25);
                        uint64_t t72 = ((uintptr_t)t68) - (uintptr_t)t69;
                        gm_b16_8 t73;
                        GM_ST(void *, (uint8_t *)&t73, (void *)(((uint8_t *)t67 + (uintptr_t)t69 * 16)));
                        GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(t72));
                        gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&t73));
                        gm_b16_8 t75;
                        GM_ST(void *, (uint8_t *)&t75, (void *)(gm_st3ja0nqi37bv));
                        GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(1));
                        gm_b16_8 t76 = gm_f_join_e7fm1oo_sso7d0d((void *)NULL, cx, NULL, t74, t75);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t76);
                        goto gm_fdone;
                    }
gm_lb7:;
                }
gm_lb6:;
            }
gm_lb5:;
        }
    }
gm_lb3:;
    gm_b16_8 t77 = gm_l2;
    uint8_t t78 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t77);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t78) {
        gm_b16_8 t79 = gm_l2;
        gm_f_file_name_em7v8lv_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        gm_b16_8 t80 = gm_l2;
        gm_f_file_stem_v6vrs6i_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t80);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t81 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
    if (t81) {
        gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
        gm_l12 = t82;
    } else {
        gm_b16_8 t83;
        GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sbgl5dgur8udg));
        GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(6));
        gm_l12 = t83;
    }
    {
        gm_b16_8 t84 = gm_l12;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_ti9v8ce4a1rnh *)gm_out) + 8), t84);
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
__attribute__((aligned(4))) void gm_f_run_with_j62jjet(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_run_with_j62jjet F;
    void * gm_l0; /* args */
    gm_b16_8 gm_l1; /* modules */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l8; /* w */
    gm_b16_8 gm_l9; /* text */
    gm_b16_8 gm_l10; /* out */
    gm_b16_8 gm_l11; /* ext */
    gm_b16_8 gm_l12; /* out */
    gm_b16_8 gm_l13; /* title */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_t6j6smj7qoctu gm_l16; /* f */
    GM_STACK_CHECK(&F, 1510u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_ti9v8ce4a1rnh gm_l17;
    gm_ti9v8ce4a1rnh gm_l18;
    gm_t5ghc3lnpmg2h gm_l19;
    {
        void * t23 = gm_l0;
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)t23));
        void * t25 = gm_l0;
        uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)t25) + 48));
        gm_f_load_modules_bbfd7i6((void *)&gm_l17, (void *)NULL, cx, NULL, t24, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
    if (t27) {
    } else {
        gm_tnpifv20irnph t28 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l17) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t28);
        goto gm_fdone;
    }
    gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l17) + 8));
    gm_l1 = t29;
    void * t30 = gm_l0;
    uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)t30) + 50));
    if (t31) {
        gm_trqfvmjtt4sij t32;
        gm_f_list_uvfu1k1((void *)&t32, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t32;
        gm_b16_8 t33 = gm_l1;
        gm_l3 = t33;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t34 = gm_l4;
                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t36 = (t34 < t35);
                if (!t36) {
                    goto gm_lb1;
                }
                {
                    void * t37 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t39 = gm_l4;
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t37) + (uintptr_t)t39 * 80), 80);
                            void * t40 = (void *)((uint8_t *)&F.l5);
                            gm_b16_8 t41 = gm_f_missing_6dl2vil((void *)NULL, cx, NULL, t40);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l6 = t41;
                            gm_l7 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t42 = gm_l7;
                                    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                    uint8_t t44 = (t42 < t43);
                                    if (!t44) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t45 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t47 = gm_l7;
                                        {
                                            {
                                                gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)t45) + (uintptr_t)t47 * 16));
                                                gm_l8 = t48;
                                                void * t49 = (void *)((uint8_t *)&F.l2);
                                                gm_b16_8 t50 = gm_l8;
                                                gm_tnpifv20irnph t51;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t50);
                                                gm_b0_1 t52 = gm_f_write_cdouvhd((void *)NULL, cx, NULL, t49, t51);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 143, 13);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t53 = gm_l7;
                                    uint64_t t54 = (uint64_t)((uint64_t)t53 + (uint64_t)((uint64_t)1ULL));
                                    gm_l7 = t54;
                                }
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 142, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t55 = gm_l4;
                uint64_t t56 = (uint64_t)((uint64_t)t55 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t56;
            }
        }
gm_lb1:;
        gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
        gm_pf0nmuupvugn(cx, t58, gm_src5bc4unh0r6k6, 145, 9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t59 = gm_l0;
    uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)t59) + 49));
    if (t60) {
        gm_b16_8 t61 = gm_l1;
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
        gm_b16_8 t63 = gm_f_brief_modules_3bdbvtr((void *)NULL, cx, NULL, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t63;
        {
            {
                void * t64 = gm_l0;
                uint8_t t65 = (uint8_t)(((((uint8_t *)t64) + 24))[16] != 0);
                if (!t65) {
                    goto gm_lb12;
                }
                gm_b16_8 t66 = GM_LD(gm_b16_8, (((uint8_t *)t64) + 24));
                gm_l10 = t66;
                gm_b16_8 t67 = gm_l10;
                uint8_t t68 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t67);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (t68) {
                    gm_b16_8 t69 = gm_l10;
                    gm_tnpifv20irnph t70;
                    GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t69);
                    gm_b16_8 t71 = gm_f_format_nrsk0e3((void *)NULL, cx, NULL, t70);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
                    gm_tnpifv20irnph t73 = gm_f_fail_pivoe8l(t72);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
                    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t73);
                    goto gm_fdone;
                }
                gm_b16_8 t74 = gm_l10;
                gm_b16_8 t75 = gm_l9;
                gm_f_write_file_mc7vutu((void *)&(*(gm_t5ghc3lnpmg2h *)gm_out), (void *)NULL, cx, NULL, t74, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
gm_lb12:;
        }
gm_lb11:;
        gm_b16_8 t76 = gm_l9;
        gm_pfmaojsuds6a(cx, t76, gm_src5bc4unh0r6k6, 153, 9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t77 = gm_l0;
    gm_t9qkh0rsooc8d t78 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t77) + 16));
    gm_b16_8 t79 = gm_f_extension_puphqf9(t78);
    gm_l11 = t79;
    {
        {
            void * t80 = gm_l0;
            uint8_t t81 = (uint8_t)(((((uint8_t *)t80) + 24))[16] != 0);
            if (!t81) {
                goto gm_lb14;
            }
            gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)t80) + 24));
            gm_l12 = t82;
            {
                {
                    void * t83 = gm_l0;
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)t83) + 48));
                    uint8_t t85 = (uint8_t)!t84;
                    if (!t85) {
                        goto gm_lb16;
                    }
                    gm_b16_8 t86 = gm_l12;
                    gm_b16_8 t87 = gm_l11;
                    uint8_t t88 = gm_f_has_extension_n51380n((void *)NULL, cx, NULL, t86, t87);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (!t88) {
                        goto gm_lb16;
                    }
                    gm_b16_8 t89 = gm_l12;
                    uint8_t t90 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t91 = (uint8_t)!t90;
                    if (!t91) {
                        goto gm_lb16;
                    }
                    {
                        gm_b16_8 t92 = gm_l12;
                        void * t93 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t94, gm_src5bc4unh0r6k6, 159, 51);
                        void * t95 = (void *)(((uint8_t *)t93) + (uintptr_t)((uint64_t)0ULL) * 80);
                        void * t96 = gm_l0;
                        gm_t9qkh0rsooc8d t97 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t96) + 16));
                        gm_th2lqbo77pvsc t98;
                        memset(&t98, 0, sizeof t98);
                        gm_b16_8 t99 = gm_f_render_module_pura37a((void *)NULL, cx, NULL, t95, t97, &t98);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_write_file_mc7vutu((void *)&(*(gm_t5ghc3lnpmg2h *)gm_out), (void *)NULL, cx, NULL, t92, t99);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb16:;
            }
gm_lb15:;
            {
                void * t100 = gm_l0;
                gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)t100));
                gm_f_root_name_oq0k9a2((void *)&gm_l18, (void *)NULL, cx, NULL, t101);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t102 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
            if (t102) {
            } else {
                gm_tnpifv20irnph t103 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l18) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t103);
                goto gm_fdone;
            }
            gm_b16_8 t104 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
            gm_tnpifv20irnph t105;
            GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t104);
            gm_b16_8 t106 = gm_f_format_kk1cd25((void *)NULL, cx, NULL, t105);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t106;
            gm_b16_8 t107 = gm_l13;
            gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
            gm_b16_8 t109 = gm_l1;
            gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
            void * t111 = gm_l0;
            gm_t9qkh0rsooc8d t112 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t111) + 16));
            gm_b16_8 t113 = gm_f_output_files_u8nkud3((void *)NULL, cx, NULL, t108, t110, t112);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l14 = t113;
            gm_l15 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t114 = gm_l15;
                    uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint8_t t116 = (t114 < t115);
                    if (!t116) {
                        goto gm_lb17;
                    }
                    {
                        void * t117 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t119 = gm_l15;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&gm_l16), (((uint8_t *)t117) + (uintptr_t)t119 * 32), 32);
                                }
                                {
                                    gm_b16_8 t120 = gm_l12;
                                    gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                    gm_b16_8 t122 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t120, t121);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t123 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 16));
                                    gm_f_write_file_mc7vutu((void *)&gm_l19, (void *)NULL, cx, NULL, t122, t123);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t124 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                                if (t124) {
                                } else {
                                    gm_tnpifv20irnph t125 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l19) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
                                    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t125);
                                    goto gm_fdone;
                                }
                                goto gm_lb20;
                            }
gm_lb21:;
                            gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 162, 9);
                        }
gm_lb20:;
                    }
gm_lb19:;
                    uint64_t t126 = gm_l15;
                    uint64_t t127 = (uint64_t)((uint64_t)t126 + (uint64_t)((uint64_t)1ULL));
                    gm_l15 = t127;
                }
            }
gm_lb17:;
            {
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 16, 0);
                ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 0;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
        }
gm_lb14:;
    }
gm_lb13:;
    void * t128 = gm_l0;
    uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)t128) + 48));
    if (t129) {
        gm_b16_8 t130;
        GM_ST(void *, (uint8_t *)&t130, (void *)(gm_s85q0hfg1arf2));
        GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(37));
        gm_tnpifv20irnph t131 = gm_f_fail_pivoe8l(t130);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t131);
        goto gm_fdone;
    }
    {
        void * t132 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t133)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t133, gm_src5bc4unh0r6k6, 168, 30);
        void * t134 = (void *)(((uint8_t *)t132) + (uintptr_t)((uint64_t)0ULL) * 80);
        void * t135 = gm_l0;
        gm_t9qkh0rsooc8d t136 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t135) + 16));
        gm_th2lqbo77pvsc t137;
        memset(&t137, 0, sizeof t137);
        gm_b16_8 t138 = gm_f_render_module_pura37a((void *)NULL, cx, NULL, t134, t136, &t137);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_pfmaojsuds6a(cx, t138, gm_src5bc4unh0r6k6, 168, 5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_run_with_j62jjet_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_run_with_j62jjet F;
    void * gm_l0; /* args */
    gm_b16_8 gm_l1; /* modules */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l8; /* w */
    gm_b16_8 gm_l9; /* text */
    gm_b16_8 gm_l10; /* out */
    gm_b16_8 gm_l11; /* ext */
    gm_b16_8 gm_l12; /* out */
    gm_b16_8 gm_l13; /* title */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_t6j6smj7qoctu gm_l16; /* f */
    GM_STACK_CHECK(&F, 1510u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_ti9v8ce4a1rnh gm_l17;
    gm_ti9v8ce4a1rnh gm_l18;
    gm_t5ghc3lnpmg2h gm_l19;
    {
        void * t23 = gm_l0;
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)t23));
        void * t25 = gm_l0;
        uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)t25) + 48));
        gm_f_load_modules_bbfd7i6_sso7d0d((void *)&gm_l17, (void *)NULL, cx, NULL, t24, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
    if (t27) {
    } else {
        gm_tnpifv20irnph t28 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l17) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t28);
        goto gm_fdone;
    }
    gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l17) + 8));
    gm_l1 = t29;
    void * t30 = gm_l0;
    uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)t30) + 50));
    if (t31) {
        gm_trqfvmjtt4sij t32;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t32, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t32;
        gm_b16_8 t33 = gm_l1;
        gm_l3 = t33;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t34 = gm_l4;
                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t36 = (t34 < t35);
                if (!t36) {
                    goto gm_lb1;
                }
                {
                    void * t37 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t39 = gm_l4;
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t37) + (uintptr_t)t39 * 80), 80);
                            void * t40 = (void *)((uint8_t *)&F.l5);
                            gm_b16_8 t41 = gm_f_missing_6dl2vil_sso7d0d((void *)NULL, cx, NULL, t40);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l6 = t41;
                            gm_l7 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t42 = gm_l7;
                                    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                    uint8_t t44 = (t42 < t43);
                                    if (!t44) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t45 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t47 = gm_l7;
                                        {
                                            {
                                                gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)t45) + (uintptr_t)t47 * 16));
                                                gm_l8 = t48;
                                                void * t49 = (void *)((uint8_t *)&F.l2);
                                                gm_b16_8 t50 = gm_l8;
                                                gm_tnpifv20irnph t51;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t50);
                                                gm_b0_1 t52 = gm_f_write_cdouvhd_sso7d0d((void *)NULL, cx, NULL, t49, t51);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 143, 13);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t53 = gm_l7;
                                    uint64_t t54 = (uint64_t)((uint64_t)t53 + (uint64_t)((uint64_t)1ULL));
                                    gm_l7 = t54;
                                }
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 142, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t55 = gm_l4;
                uint64_t t56 = (uint64_t)((uint64_t)t55 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t56;
            }
        }
gm_lb1:;
        gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
        gm_pf0nmuupvugn(cx, t58, gm_src5bc4unh0r6k6, 145, 9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t59 = gm_l0;
    uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)t59) + 49));
    if (t60) {
        gm_b16_8 t61 = gm_l1;
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
        gm_b16_8 t63 = gm_f_brief_modules_3bdbvtr_sso7d0d((void *)NULL, cx, NULL, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t63;
        {
            {
                void * t64 = gm_l0;
                uint8_t t65 = (uint8_t)(((((uint8_t *)t64) + 24))[16] != 0);
                if (!t65) {
                    goto gm_lb12;
                }
                gm_b16_8 t66 = GM_LD(gm_b16_8, (((uint8_t *)t64) + 24));
                gm_l10 = t66;
                gm_b16_8 t67 = gm_l10;
                uint8_t t68 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t67);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (t68) {
                    gm_b16_8 t69 = gm_l10;
                    gm_tnpifv20irnph t70;
                    GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t69);
                    gm_b16_8 t71 = gm_f_format_nrsk0e3_sso7d0d((void *)NULL, cx, NULL, t70);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
                    gm_tnpifv20irnph t73 = gm_f_fail_pivoe8l(t72);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
                    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t73);
                    goto gm_fdone;
                }
                gm_b16_8 t74 = gm_l10;
                gm_b16_8 t75 = gm_l9;
                gm_f_write_file_mc7vutu_sso7d0d((void *)&(*(gm_t5ghc3lnpmg2h *)gm_out), (void *)NULL, cx, NULL, t74, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
gm_lb12:;
        }
gm_lb11:;
        gm_b16_8 t76 = gm_l9;
        gm_pfmaojsuds6a(cx, t76, gm_src5bc4unh0r6k6, 153, 9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t77 = gm_l0;
    gm_t9qkh0rsooc8d t78 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t77) + 16));
    gm_b16_8 t79 = gm_f_extension_puphqf9(t78);
    gm_l11 = t79;
    {
        {
            void * t80 = gm_l0;
            uint8_t t81 = (uint8_t)(((((uint8_t *)t80) + 24))[16] != 0);
            if (!t81) {
                goto gm_lb14;
            }
            gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)t80) + 24));
            gm_l12 = t82;
            {
                {
                    void * t83 = gm_l0;
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)t83) + 48));
                    uint8_t t85 = (uint8_t)!t84;
                    if (!t85) {
                        goto gm_lb16;
                    }
                    gm_b16_8 t86 = gm_l12;
                    gm_b16_8 t87 = gm_l11;
                    uint8_t t88 = gm_f_has_extension_n51380n_sso7d0d((void *)NULL, cx, NULL, t86, t87);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (!t88) {
                        goto gm_lb16;
                    }
                    gm_b16_8 t89 = gm_l12;
                    uint8_t t90 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t91 = (uint8_t)!t90;
                    if (!t91) {
                        goto gm_lb16;
                    }
                    {
                        gm_b16_8 t92 = gm_l12;
                        void * t93 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t94, gm_src5bc4unh0r6k6, 159, 51);
                        void * t95 = (void *)(((uint8_t *)t93) + (uintptr_t)((uint64_t)0ULL) * 80);
                        void * t96 = gm_l0;
                        gm_t9qkh0rsooc8d t97 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t96) + 16));
                        gm_th2lqbo77pvsc t98;
                        memset(&t98, 0, sizeof t98);
                        gm_b16_8 t99 = gm_f_render_module_pura37a_sso7d0d((void *)NULL, cx, NULL, t95, t97, &t98);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_write_file_mc7vutu_sso7d0d((void *)&(*(gm_t5ghc3lnpmg2h *)gm_out), (void *)NULL, cx, NULL, t92, t99);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb16:;
            }
gm_lb15:;
            {
                void * t100 = gm_l0;
                gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)t100));
                gm_f_root_name_oq0k9a2_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t101);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t102 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
            if (t102) {
            } else {
                gm_tnpifv20irnph t103 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l18) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t103);
                goto gm_fdone;
            }
            gm_b16_8 t104 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
            gm_tnpifv20irnph t105;
            GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t104);
            gm_b16_8 t106 = gm_f_format_kk1cd25_sso7d0d((void *)NULL, cx, NULL, t105);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t106;
            gm_b16_8 t107 = gm_l13;
            gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
            gm_b16_8 t109 = gm_l1;
            gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
            void * t111 = gm_l0;
            gm_t9qkh0rsooc8d t112 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t111) + 16));
            gm_b16_8 t113 = gm_f_output_files_u8nkud3_sso7d0d((void *)NULL, cx, NULL, t108, t110, t112);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l14 = t113;
            gm_l15 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t114 = gm_l15;
                    uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint8_t t116 = (t114 < t115);
                    if (!t116) {
                        goto gm_lb17;
                    }
                    {
                        void * t117 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t119 = gm_l15;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&gm_l16), (((uint8_t *)t117) + (uintptr_t)t119 * 32), 32);
                                }
                                {
                                    gm_b16_8 t120 = gm_l12;
                                    gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                    gm_b16_8 t122 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t120, t121);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t123 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 16));
                                    gm_f_write_file_mc7vutu_sso7d0d((void *)&gm_l19, (void *)NULL, cx, NULL, t122, t123);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t124 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                                if (t124) {
                                } else {
                                    gm_tnpifv20irnph t125 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l19) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
                                    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t125);
                                    goto gm_fdone;
                                }
                                goto gm_lb20;
                            }
gm_lb21:;
                            gm_trap("no match arm matched the scrutinee", gm_src5bc4unh0r6k6, 162, 9);
                        }
gm_lb20:;
                    }
gm_lb19:;
                    uint64_t t126 = gm_l15;
                    uint64_t t127 = (uint64_t)((uint64_t)t126 + (uint64_t)((uint64_t)1ULL));
                    gm_l15 = t127;
                }
            }
gm_lb17:;
            {
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 16, 0);
                ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 0;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
        }
gm_lb14:;
    }
gm_lb13:;
    void * t128 = gm_l0;
    uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)t128) + 48));
    if (t129) {
        gm_b16_8 t130;
        GM_ST(void *, (uint8_t *)&t130, (void *)(gm_s85q0hfg1arf2));
        GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(37));
        gm_tnpifv20irnph t131 = gm_f_fail_pivoe8l(t130);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t131);
        goto gm_fdone;
    }
    {
        void * t132 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t133)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t133, gm_src5bc4unh0r6k6, 168, 30);
        void * t134 = (void *)(((uint8_t *)t132) + (uintptr_t)((uint64_t)0ULL) * 80);
        void * t135 = gm_l0;
        gm_t9qkh0rsooc8d t136 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t135) + 16));
        gm_th2lqbo77pvsc t137;
        memset(&t137, 0, sizeof t137);
        gm_b16_8 t138 = gm_f_render_module_pura37a_sso7d0d((void *)NULL, cx, NULL, t134, t136, &t137);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_pfmaojsuds6a(cx, t138, gm_src5bc4unh0r6k6, 168, 5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_write_file_mc7vutu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_write_file_mc7vutu F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l1; /* text */
    gm_b16_8 gm_l2; /* parent */
    gm_toe5fmr3vvf4d gm_l3; /* e */
    gm_toe5fmr3vvf4d gm_l4; /* e */
    GM_STACK_CHECK(&F, 500u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l5;
    gm_ttln0d0hd70en gm_l6;
    gm_ttln0d0hd70en gm_l7;
    {
        gm_b16_8 t2 = gm_l0;
        gm_f_parent_lk0iero((void *)&gm_l5, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_l2 = t4;
    } else {
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(0));
        gm_l2 = t5;
    }
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t7 = (t6 > ((uint64_t)0ULL));
    if (t7) {
        gm_b16_8 t8 = gm_l2;
        gm_ttln0d0hd70en t9 = gm_f_make_dir_all_q6phjan((void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t9;
        uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t10) {
        } else {
            gm_toe5fmr3vvf4d t11 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l6) + 4));
            gm_l3 = t11;
            {
                gm_b16_8 t12 = gm_l2;
                gm_toe5fmr3vvf4d t13 = gm_l3;
                gm_b16_8 t14 = gm_f_describe_50denkn(t13);
                gm_t6j6smj7qoctu t15;
                GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t12);
                GM_ST(gm_b16_8, ((uint8_t *)&t15 + 16), t14);
                gm_b16_8 t16 = gm_f_format_9qajkj8((void *)NULL, cx, NULL, &t15);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
                gm_tnpifv20irnph t18 = gm_f_fail_pivoe8l(t17);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t18);
                goto gm_fdone;
            }
        }
    }
    gm_b16_8 t19 = gm_l0;
    gm_b16_8 t20 = gm_l1;
    gm_ttln0d0hd70en t21 = gm_f_write_all_o8ucaji((void *)NULL, cx, NULL, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t21;
    uint8_t t22 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t22) {
    } else {
        gm_toe5fmr3vvf4d t23 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l7) + 4));
        gm_l4 = t23;
        {
            gm_b16_8 t24 = gm_l0;
            gm_toe5fmr3vvf4d t25 = gm_l4;
            gm_b16_8 t26 = gm_f_describe_50denkn(t25);
            gm_t6j6smj7qoctu t27;
            GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t24);
            GM_ST(gm_b16_8, ((uint8_t *)&t27 + 16), t26);
            gm_b16_8 t28 = gm_f_format_9qajkj8((void *)NULL, cx, NULL, &t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
            gm_tnpifv20irnph t30 = gm_f_fail_pivoe8l(t29);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t30);
            goto gm_fdone;
        }
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_write_file_mc7vutu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_write_file_mc7vutu F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l1; /* text */
    gm_b16_8 gm_l2; /* parent */
    gm_toe5fmr3vvf4d gm_l3; /* e */
    gm_toe5fmr3vvf4d gm_l4; /* e */
    GM_STACK_CHECK(&F, 500u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l5;
    gm_ttln0d0hd70en gm_l6;
    gm_ttln0d0hd70en gm_l7;
    {
        gm_b16_8 t2 = gm_l0;
        gm_f_parent_lk0iero_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_l2 = t4;
    } else {
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(0));
        gm_l2 = t5;
    }
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t7 = (t6 > ((uint64_t)0ULL));
    if (t7) {
        gm_b16_8 t8 = gm_l2;
        gm_ttln0d0hd70en t9 = gm_f_make_dir_all_q6phjan((void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t9;
        uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t10) {
        } else {
            gm_toe5fmr3vvf4d t11 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l6) + 4));
            gm_l3 = t11;
            {
                gm_b16_8 t12 = gm_l2;
                gm_toe5fmr3vvf4d t13 = gm_l3;
                gm_b16_8 t14 = gm_f_describe_50denkn(t13);
                gm_t6j6smj7qoctu t15;
                GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t12);
                GM_ST(gm_b16_8, ((uint8_t *)&t15 + 16), t14);
                gm_b16_8 t16 = gm_f_format_9qajkj8_sso7d0d((void *)NULL, cx, NULL, &t15);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
                gm_tnpifv20irnph t18 = gm_f_fail_pivoe8l(t17);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t18);
                goto gm_fdone;
            }
        }
    }
    gm_b16_8 t19 = gm_l0;
    gm_b16_8 t20 = gm_l1;
    gm_ttln0d0hd70en t21 = gm_f_write_all_o8ucaji((void *)NULL, cx, NULL, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t21;
    uint8_t t22 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t22) {
    } else {
        gm_toe5fmr3vvf4d t23 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l7) + 4));
        gm_l4 = t23;
        {
            gm_b16_8 t24 = gm_l0;
            gm_toe5fmr3vvf4d t25 = gm_l4;
            gm_b16_8 t26 = gm_f_describe_50denkn(t25);
            gm_t6j6smj7qoctu t27;
            GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t24);
            GM_ST(gm_b16_8, ((uint8_t *)&t27 + 16), t26);
            gm_b16_8 t28 = gm_f_format_9qajkj8_sso7d0d((void *)NULL, cx, NULL, &t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
            gm_tnpifv20irnph t30 = gm_f_fail_pivoe8l(t29);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 1;
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), t30);
            goto gm_fdone;
        }
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5ghc3lnpmg2h *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
