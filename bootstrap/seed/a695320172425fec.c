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
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1ci04hg3pd_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kh32t1gv3ed_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km7q0ie45th_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; void * f1; void * f2; } gm_tbbqefuhv2r8h;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_t88rcucg1b7uk a[3]; } gm_t10fqegjtup5b;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; } gm_t2i8ne5ibd7v4;
typedef struct { gm_tl874t2atnlh3 f0; gm_tl874t2atnlh3 f1; } gm_t2p74ki8sl4an;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(u64, u64, u64, u64)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; gm_b16_8 f2; uint8_t f3; uint8_t f4; uint8_t pe[6]; } gm_t91vm1g0k2rpm;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbbqefuhv2r8h) == 24 && _Alignof(gm_tbbqefuhv2r8h) == 8 && offsetof(gm_tbbqefuhv2r8h, f0) == 0 && offsetof(gm_tbbqefuhv2r8h, f1) == 8 && offsetof(gm_tbbqefuhv2r8h, f2) == 16, "layout of `Arm`");
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t66j1im9ip128 f0; uint8_t f1; uint8_t pe[7]; } gm_td8hfgklo8dil;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; } gm_thsh8t5u55gps;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tf5srh4mp4b3i f1; uint8_t f2; uint8_t pe[7]; } gm_tjpqvfd72o62u;
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_t3mf58gv9kf3n v1; } f1; } gm_tlr9dp305htm7;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ts78ca2amthgu;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t10fqegjtup5b) == 12 && _Alignof(gm_t10fqegjtup5b) == 4 && offsetof(gm_t10fqegjtup5b, a) == 0, "layout of `[3]Ty`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; gm_tkn42u7na3t81 v1; } f1; } gm_t1qr0p6kln6tf;
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t2i8ne5ibd7v4) == 16 && _Alignof(gm_t2i8ne5ibd7v4) == 4 && offsetof(gm_t2i8ne5ibd7v4, f0) == 0 && offsetof(gm_t2i8ne5ibd7v4, f1) == 4, "layout of `(ty: Ty, span: Span)`");
_Static_assert(sizeof(gm_t2p74ki8sl4an) == 24 && _Alignof(gm_t2p74ki8sl4an) == 4 && offsetof(gm_t2p74ki8sl4an, f0) == 0 && offsetof(gm_t2p74ki8sl4an, f1) == 12, "layout of `(Span, Span)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
typedef struct { gm_tjpqvfd72o62u f0; uint8_t f1; uint8_t pe[7]; } gm_t8cc1mtbrhlpt;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_t2i8ne5ibd7v4 f0; uint8_t f1; uint8_t pe[3]; } gm_t8uadrbfpr7kk;
_Static_assert(sizeof(gm_t91vm1g0k2rpm) == 40 && _Alignof(gm_t91vm1g0k2rpm) == 8 && offsetof(gm_t91vm1g0k2rpm, f0) == 0 && offsetof(gm_t91vm1g0k2rpm, f1) == 4 && offsetof(gm_t91vm1g0k2rpm, f2) == 16 && offsetof(gm_t91vm1g0k2rpm, f3) == 32 && offsetof(gm_t91vm1g0k2rpm, f4) == 33, "layout of `NumericObligation`");
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; } gm_t9ldr1q5hn9fq;
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
_Static_assert(sizeof(gm_td8hfgklo8dil) == 40 && _Alignof(gm_td8hfgklo8dil) == 8 && offsetof(gm_td8hfgklo8dil, f0) == 0 && offsetof(gm_td8hfgklo8dil, f1) == 32, "layout of `?ScopeMark`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_tbngattl1fo51 f0; uint8_t f1; uint8_t pe[3]; } gm_thetuhtouve7f;
_Static_assert(sizeof(gm_thsh8t5u55gps) == 20 && _Alignof(gm_thsh8t5u55gps) == 4 && offsetof(gm_thsh8t5u55gps, f0) == 0 && offsetof(gm_thsh8t5u55gps, f1) == 4 && offsetof(gm_thsh8t5u55gps, f2) == 8, "layout of `(from: Ty, to: Ty, span: Span)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tjpqvfd72o62u) == 32 && _Alignof(gm_tjpqvfd72o62u) == 8 && offsetof(gm_tjpqvfd72o62u, f0) == 0 && offsetof(gm_tjpqvfd72o62u, f1) == 8 && offsetof(gm_tjpqvfd72o62u, f2) == 24, "layout of `SoaInfo`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2i8ne5ibd7v4 v0; gm_thsh8t5u55gps v1; gm_t2i8ne5ibd7v4 v2; gm_t91vm1g0k2rpm v3; } f1; } gm_tpm220j5qhjke;
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ts78ca2amthgu) == 40 && _Alignof(gm_ts78ca2amthgu) == 8 && offsetof(gm_ts78ca2amthgu, f0) == 0 && offsetof(gm_ts78ca2amthgu, f1) == 8 && offsetof(gm_ts78ca2amthgu, f2) == 24, "layout of `(ty: Ty, name: string, span: Span)`");
_Static_assert(sizeof(gm_t1qr0p6kln6tf) == 12 && _Alignof(gm_t1qr0p6kln6tf) == 4 && offsetof(gm_t1qr0p6kln6tf, f0) == 0 && offsetof(gm_t1qr0p6kln6tf, f1) == 4, "layout of `LabelValue`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; void * v1; gm_tlcl4u558l6p5 v2; void * v3; void * v4; void * v5; gm_tagc77imt2chm v6; gm_b16_8 v7; } f1; } gm_t672h5ilhuiqu;
_Static_assert(sizeof(gm_t8cc1mtbrhlpt) == 40 && _Alignof(gm_t8cc1mtbrhlpt) == 8 && offsetof(gm_t8cc1mtbrhlpt, f0) == 0 && offsetof(gm_t8cc1mtbrhlpt, f1) == 32, "layout of `?SoaInfo`");
typedef struct { gm_th2lqbo77pvsc f0; uint32_t f1; uint8_t f2; uint8_t p3[3]; gm_t1qr0p6kln6tf f3; uint8_t pe[4]; } gm_t8enl5g7b22jb;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t8uadrbfpr7kk) == 20 && _Alignof(gm_t8uadrbfpr7kk) == 4 && offsetof(gm_t8uadrbfpr7kk, f0) == 0 && offsetof(gm_t8uadrbfpr7kk, f1) == 16, "layout of `?(ty: Ty, at: Span)`");
_Static_assert(sizeof(gm_t9ldr1q5hn9fq) == 4 && _Alignof(gm_t9ldr1q5hn9fq) == 1 && offsetof(gm_t9ldr1q5hn9fq, f0) == 0 && offsetof(gm_t9ldr1q5hn9fq, f1) == 2, "layout of `(BinOp, BinOp)`");
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_thetuhtouve7f) == 12 && _Alignof(gm_thetuhtouve7f) == 4 && offsetof(gm_thetuhtouve7f, f0) == 0 && offsetof(gm_thetuhtouve7f, f1) == 8, "layout of `?(inclusive: bool, elem: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tpm220j5qhjke) == 48 && _Alignof(gm_tpm220j5qhjke) == 8 && offsetof(gm_tpm220j5qhjke, f0) == 0 && offsetof(gm_tpm220j5qhjke, f1) == 8, "layout of `Obligation`");
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_t672h5ilhuiqu) == 40 && _Alignof(gm_t672h5ilhuiqu) == 8 && offsetof(gm_t672h5ilhuiqu, f0) == 0 && offsetof(gm_t672h5ilhuiqu, f1) == 8, "layout of `PatternKind`");
_Static_assert(sizeof(gm_t8enl5g7b22jb) == 48 && _Alignof(gm_t8enl5g7b22jb) == 8 && offsetof(gm_t8enl5g7b22jb, f0) == 0 && offsetof(gm_t8enl5g7b22jb, f1) == 24 && offsetof(gm_t8enl5g7b22jb, f2) == 28 && offsetof(gm_t8enl5g7b22jb, f3) == 32, "layout of `LabelInfo`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t672h5ilhuiqu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tchftectkig9o;
typedef struct { gm_t8enl5g7b22jb f0; uint8_t f1; uint8_t pe[7]; } gm_te5gbhu3us3k4;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
typedef struct { gm_t1s75i08qtptd f0; gm_tchftectkig9o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tadebv0hfcfqk;
_Static_assert(sizeof(gm_tchftectkig9o) == 64 && _Alignof(gm_tchftectkig9o) == 8 && offsetof(gm_tchftectkig9o, f0) == 0 && offsetof(gm_tchftectkig9o, f1) == 8 && offsetof(gm_tchftectkig9o, f2) == 48, "layout of `Pattern`");
_Static_assert(sizeof(gm_te5gbhu3us3k4) == 56 && _Alignof(gm_te5gbhu3us3k4) == 8 && offsetof(gm_te5gbhu3us3k4, f0) == 0 && offsetof(gm_te5gbhu3us3k4, f1) == 48, "layout of `?LabelInfo`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; gm_t5sshbe29di0m v1; uint8_t v2; } f1; } gm_thpk8dcp27dtj;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
typedef struct { gm_tchftectkig9o f0; uint8_t f1; uint8_t pe[7]; } gm_tvsta7bc9agmp;
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_tadebv0hfcfqk) == 120 && _Alignof(gm_tadebv0hfcfqk) == 8 && offsetof(gm_tadebv0hfcfqk, f0) == 0 && offsetof(gm_tadebv0hfcfqk, f1) == 40 && offsetof(gm_tadebv0hfcfqk, f2) == 104, "layout of `PatArg`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_thpk8dcp27dtj v1; uint32_t v2; gm_ts78ca2amthgu v3; gm_t88rcucg1b7uk v4; } f1; } gm_tcjjkn504rre8;
_Static_assert(sizeof(gm_thpk8dcp27dtj) == 104 && _Alignof(gm_thpk8dcp27dtj) == 8 && offsetof(gm_thpk8dcp27dtj, f0) == 0 && offsetof(gm_thpk8dcp27dtj, f1) == 8, "layout of `Untyped`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
_Static_assert(sizeof(gm_tvsta7bc9agmp) == 72 && _Alignof(gm_tvsta7bc9agmp) == 8 && offsetof(gm_tvsta7bc9agmp, f0) == 0 && offsetof(gm_tvsta7bc9agmp, f1) == 64, "layout of `?Pattern`");
_Static_assert(sizeof(gm_tcjjkn504rre8) == 112 && _Alignof(gm_tcjjkn504rre8) == 8 && offsetof(gm_tcjjkn504rre8, f0) == 0 && offsetof(gm_tcjjkn504rre8, f1) == 8, "layout of `LocalBinding`");
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
struct gm_fr_block_of_2gjl2i1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_block_q09sn1p {
    gm_frame h;
    void * ret;
};
struct gm_fr_block_typed_e7svg7n {
    gm_frame h;
    void * ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_coercion_steps_ibqvhta {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_counting_loop_s4u2ugd {
    gm_frame h;
    gm_trqfvmjtt4sij l9; /* cond */
    gm_trqfvmjtt4sij l10; /* more */
    void * ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_bmj0um5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_pal9hnf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_q21h982 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_v2ik7pl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_3v2gjd4_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fv6i5s8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb_2 {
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
struct gm_fr_empty_slice_lmbdkhb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qm5tp1g {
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
struct gm_fr_empty_slice_v3vjiet {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj_2 {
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
struct gm_fr_error_expr_o6qt7e2 {
    gm_frame h;
    void * ret;
};
struct gm_fr_error_ki8i3k6 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_extend_nkql463_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_each_value_5qklbg7 {
    gm_frame h;
    gm_tl874t2atnlh3 l4; /* span */
    gm_trqfvmjtt4sij l19; /* stmts */
    gm_trqfvmjtt4sij l35; /* items */
    gm_trqfvmjtt4sij l42; /* stmts */
    gm_trqfvmjtt4sij l48; /* stmts */
    gm_trqfvmjtt4sij l57; /* stmts */
    void * ret;
};
struct gm_fr_for_loop_b6hjsbq {
    gm_frame h;
    void * ret;
};
struct gm_fr_format_2bpp75h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ftgbk9j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h1n6lc9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_t00o2ec {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vc9g56o {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_from_u128_pgnduj3 {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* z */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_from_u64_6b0rbab {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_from_u64_ud13q5v {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_has_infer_3o82a0b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_in_expr_su8ofmp {
    gm_frame h;
    gm_trqfvmjtt4sij l20; /* vals */
    gm_trqfvmjtt4sij l29; /* members */
    gm_trqfvmjtt4sij l30; /* etys */
    gm_trqfvmjtt4sij l42; /* lets */
    gm_trqfvmjtt4sij l59; /* items */
    gm_trqfvmjtt4sij l60; /* jts */
    gm_trqfvmjtt4sij l66; /* stmts */
    void * ret;
};
struct gm_fr_increment_12n73t5 {
    gm_frame h;
    gm_trcmmd12cefb1 ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_join_members_97aedtg {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* all */
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_58nr42v_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_6l26q4a {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ir0h3tc_2 {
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
struct gm_fr_list_s1kpkpr {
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
struct gm_fr_list_v5d1o9b_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_local_91otra9 {
    gm_frame h;
    void * ret;
};
struct gm_fr_local_v2g2tii {
    gm_frame h;
    void * ret;
};
struct gm_fr_loop_with_pattern_d8vl0mj {
    gm_frame h;
    gm_tchftectkig9o l8; /* pat_ast */
    gm_trqfvmjtt4sij l9; /* args */
    gm_tchftectkig9o l12; /* p */
    gm_trqfvmjtt4sij l14; /* binds */
    gm_trqfvmjtt4sij l20; /* arms */
    gm_trqfvmjtt4sij l22; /* stmts */
    void * ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_note_qualified_member_440fm4s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_pop_570g79n {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_pop_dt2bd2s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* x */
    gm_tqetrgo0q24b5 ret;
};
struct gm_fr_pop_ruvva9t {
    gm_frame h;
    gm_t8enl5g7b22jb l2; /* x */
    gm_te5gbhu3us3k4 ret;
};
struct gm_fr_pop_scope_g5j7o4e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_pop_suovrtr {
    gm_frame h;
    gm_td8hfgklo8dil ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_7koe9lk {
    gm_frame h;
    gm_tpm220j5qhjke l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_bpovr2k_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d6c76ud_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_tu9od693vb52r l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_eb7kbhp_2 {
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
struct gm_fr_push_pf02nv6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_qmsa0in {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_range_loop_44fv3au {
    gm_frame h;
    gm_tl874t2atnlh3 l6; /* span */
    gm_trqfvmjtt4sij l11; /* stmts */
    gm_trqfvmjtt4sij l14; /* stop */
    gm_trqfvmjtt4sij l15; /* more */
    gm_trqfvmjtt4sij l16; /* parts */
    gm_trqfvmjtt4sij l18; /* cond */
    void * ret;
};
struct gm_fr_range_test_tqcppmu {
    gm_frame h;
    gm_t88rcucg1b7uk l5; /* ty */
    gm_tl874t2atnlh3 l8; /* span */
    uint32_t l10; /* tmp */
    gm_trqfvmjtt4sij l14; /* stmts */
    void * ret;
};
struct gm_fr_regrow_4bta8ne_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5719f1b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ehmu1l9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_emnjbt3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h9tbucc_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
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
struct gm_fr_restore_scope_edqq1v8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_show_8uijkbs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_fsnl6fa {
    gm_frame h;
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
struct gm_fr_temp_ilbvj8q {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_truncate_7r782uc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_daelje0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_dsb08pk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_upeumbt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tuple_elem_join_om8llaj {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_tuple_l3i6trt {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_x_3s1slev {
    gm_frame h;
    void * ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9opt703bs7(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_array_th8sdi3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_array_th8sdi3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_block_expected_bv4ukm2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
__attribute__((aligned(4))) void * gm_f_block_expected_bv4ukm2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_block_q09sn1p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
inline __attribute__((aligned(4))) void * gm_f_block_q09sn1p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_counting_loop_s4u2ugd(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint32_t a3, gm_t88rcucg1b7uk a4, void * a5, void * a6);
__attribute__((aligned(4))) void * gm_f_counting_loop_s4u2ugd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint32_t a3, gm_t88rcucg1b7uk a4, void * a5, void * a6);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_3l5mhoj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_3l5mhoj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_binds_rk1ncsj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_binds_rk1ncsj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_pal9hnf(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_q21h982(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
__attribute__((aligned(4))) void gm_f_early_fallback_error_4lq49mb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_early_fallback_error_4lq49mb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fv6i5s8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ilis91k(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qm5tp1g(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r9g5q6n(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_v3vjiet(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
__attribute__((aligned(4))) uint8_t gm_f_eq_allowed_d841u9b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_eq_allowed_d841u9b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463_2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_for_each_value_5qklbg7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_for_each_value_5qklbg7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_for_iterator_cc5qo7n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_for_iterator_cc5qo7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_for_loop_b6hjsbq(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_for_loop_b6hjsbq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_forget_label_breaks_vl4mn72(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2bpp75h(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2bpp75h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ftgbk9j(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ftgbk9j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h1n6lc9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h1n6lc9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t00o2ec(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t00o2ec_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vc9g56o(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vc9g56o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_has_spread_bndtpd6(gm_b16_8 a0);
__attribute__((aligned(4))) void * gm_f_in_expr_su8ofmp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_in_expr_su8ofmp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_in_patterns_mi6p7hb(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_in_patterns_mi6p7hb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_increment_12n73t5(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void gm_f_increment_12n73t5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_irrefutable_lpkmeii(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_irrefutable_lpkmeii_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_is_pattern_operand_p51tban(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_is_pattern_operand_p51tban_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_is_positional_array_6sufsk8(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_join_members_97aedtg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_join_members_97aedtg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_join_type_cck70vp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_join_type_cck70vp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6l26q4a(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6l26q4a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ttksl9g(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ttksl9g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void * gm_f_local_91otra9(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void * gm_f_local_v2g2tii(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_loop_with_pattern_d8vl0mj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_b16_8 a4, void * a5);
__attribute__((aligned(4))) void * gm_f_loop_with_pattern_d8vl0mj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_b16_8 a4, void * a5);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_module_of_n0d5f6n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_module_of_n0d5f6n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_dsbahke_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_label_3207tcb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2, gm_t1qr0p6kln6tf a3);
__attribute__((aligned(4))) uint32_t gm_f_new_label_3207tcb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2, gm_t1qr0p6kln6tf a3);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_embedded_read_65rhfav(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_embedded_read_65rhfav_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_qualified_member_440fm4s(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_qualified_member_440fm4s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_packed_place_5ck3439(void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_pattern_5gn6kid(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4);
__attribute__((aligned(4))) void * gm_f_pattern_5gn6kid_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4);
__attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_place_mutability_0tlm4g8(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_dt2bd2s(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_ruvva9t(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_pop_scope_g5j7o4e(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_suovrtr(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l74t9rq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l74t9rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_qmsa0in(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_qmsa0in_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_mu7j3lg(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_mu7j3lg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_range_loop_44fv3au(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, gm_t88rcucg1b7uk a4, uint8_t a5);
__attribute__((aligned(4))) void * gm_f_range_loop_44fv3au_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, gm_t88rcucg1b7uk a4, uint8_t a5);
__attribute__((aligned(4))) gm_thetuhtouve7f gm_f_range_of_dmmo768(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_thetuhtouve7f gm_f_range_of_dmmo768_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_range_test_tqcppmu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, void * a3, void * a4, gm_t88rcucg1b7uk a5, uint8_t a6, uint8_t a7, gm_tl874t2atnlh3 a8);
__attribute__((aligned(4))) void * gm_f_range_test_tqcppmu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, void * a3, void * a4, gm_t88rcucg1b7uk a5, uint8_t a6, uint8_t a7, gm_tl874t2atnlh3 a8);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ehmu1l9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ehmu1l9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t5pgl2t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t5pgl2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_set_fallback_s66n99d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) void gm_f_set_fallback_s66n99d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_soa_deref_uiefo9t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_soa_deref_uiefo9t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_soa_for_ovoqsoj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, const void * a3);
__attribute__((aligned(4))) void * gm_f_soa_for_ovoqsoj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, const void * a3);
__attribute__((aligned(4))) void gm_f_soa_of_jufdcj2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_soa_of_jufdcj2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_to_c2nvemb(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1);
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_tuple_elem_join_om8llaj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_tuple_elem_join_om8llaj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_tuple_l3i6trt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_tuple_l3i6trt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_type_member_94v4i31(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_type_member_94v4i31_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_of_name_oqtujpn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_of_name_oqtujpn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unify_operands_5sp7j1j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unify_operands_5sp7j1j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_using_slice_792h6nm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_using_slice_792h6nm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void * gm_f_x_3s1slev(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern const gm_k1ci04hg3pd_t gm_k1ci04hg3pd[1] __attribute__((aligned(8)));
extern const gm_kh32t1gv3ed_t gm_kh32t1gv3ed[1] __attribute__((aligned(8)));
extern const gm_km7q0ie45th_t gm_km7q0ie45th[1] __attribute__((aligned(8)));
extern const uint8_t gm_s5958kaiuh54g[84];
extern const uint8_t gm_sa4nk3mrdf2d0[36];
extern const uint8_t gm_sg50kn7lo9hgn[86];
extern const uint8_t gm_sg8s3e7n1hsck[34];
extern const uint8_t gm_shv1k5m05egbe[6];
extern const uint8_t gm_skue5huof65fj[80];
extern const uint8_t gm_sl4ns6hobicht[6];
extern const uint8_t gm_smdscldu1a8hg[42];
extern const uint8_t gm_so4bvja70211d[63];
extern const uint8_t gm_so4k586t2v79t[64];
extern const uint8_t gm_sp1srk1sv0crk[52];
extern const uint8_t gm_sp6ona76fn0di[13];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclfnv05vuf0b8[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ssk8mqd1u6nn7[52];
extern const uint8_t gm_su22guvkav5b5[21];
extern const gm_tmpl gm_tplaggdk85jgg2m;
extern const gm_tmpl gm_tplb2ihdc8dbskd;
extern const gm_tmpl gm_tplkun0h8smcrq9;
extern const gm_tmpl gm_tpllqboe50ngs7g;
extern const gm_tmpl gm_tplvqpq1chrhvno;
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eq9opt703bs7(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqff85ac10o3(a + 0, b + 0)) return false;
    if (!gm_eqff85ac10o3(a + 12, b + 12)) return false;
    return true;
}
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)1) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)2) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)3) return gm_eqehhdtpeti1(a + 1, b + 1);
    return true;
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_block_of_2gjl2i1 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* stmts */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_l1;
    gm_tl874t2atnlh3 t6 = gm_l2;
    void * t7 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t4, t5, ((void *)0), t6);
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
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_block_of_2gjl2i1 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* stmts */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_l1;
    gm_tl874t2atnlh3 t6 = gm_l2;
    void * t7 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t4, t5, ((void *)0), t6);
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
inline __attribute__((aligned(4))) void * gm_f_block_q09sn1p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_block_q09sn1p F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    uint8_t gm_l2; /* value */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_tkn42u7na3t81 t5;
    memset(&t5, 0, sizeof t5);
    void * t6 = gm_f_block_expected_bv4ukm2((void *)NULL, cx, NULL, t2, t3, t4, t5);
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
inline __attribute__((aligned(4))) void * gm_f_block_q09sn1p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_block_q09sn1p F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    uint8_t gm_l2; /* value */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_tkn42u7na3t81 t5;
    memset(&t5, 0, sizeof t5);
    void * t6 = gm_f_block_expected_bv4ukm2_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4, t5);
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
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_block_typed_e7svg7n F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_b16_8 gm_l1; /* stmts */
    void * gm_l2; /* tail */
    gm_tl874t2atnlh3 gm_l3; /* span */
    GM_STACK_CHECK(&F, 228u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_tl874t2atnlh3 t5 = gm_l3;
    gm_tgabaikr08mjg t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 36, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(void *, ((uint8_t *)&t6 + 16), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 24), t5);
    void * t7 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kh32t1gv3ed)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t8 = gm_l3;
    gm_t2utdmquh0c0o t9;
    memset(&t9, 0, sizeof t9);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)47ULL));
    GM_ST(void *, ((uint8_t *)&t9 + 8), t7);
    void * t10 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t9, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_bool_ty_pn2p277 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)4ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_bool_ty_pn2p277 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)4ULL));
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
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_coercion_steps_ibqvhta F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_f_steps_for_768gb3b((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1));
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
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_coercion_steps_ibqvhta F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_f_steps_for_768gb3b_sso7d0d((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1));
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
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_bmj0um5 F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_f_deinit_v2ik7pl(t3);
    void * t4 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t4), ((uint8_t)0));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_deinit_pal9hnf(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_pal9hnf F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)8ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_fv6i5s8();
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
inline __attribute__((aligned(4))) void gm_f_deinit_q21h982(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_q21h982 F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)4ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)4ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_rcd2jln();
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
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_v2ik7pl F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)8ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_84b0b46();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3v2gjd4_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fv6i5s8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fv6i5s8 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_g3tddrb_2 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lmbdkhb_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qm5tp1g(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qm5tp1g F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_v3vjiet(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_v3vjiet F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vj3ckdj_2 F;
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
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_error_expr_o6qt7e2 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_f_empty_slice_g3tddrb_2();
    gm_tl874t2atnlh3 t6 = gm_l1;
    gm_t2utdmquh0c0o t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)36ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t5);
    void * t8 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t4, &t7, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_error_expr_o6qt7e2 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_error_ki8i3k6_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_f_empty_slice_g3tddrb_2();
    gm_tl874t2atnlh3 t6 = gm_l1;
    gm_t2utdmquh0c0o t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)36ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t5);
    void * t8 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t4, &t7, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463_2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_nkql463_2 F;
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
        gm_b0_1 t16 = gm_f_regrow_h08har5_2((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 32);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_nkql463_2 F;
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
        gm_b0_1 t16 = gm_f_regrow_h08har5_2_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 32);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2bpp75h(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_2bpp75h F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so4bvja70211d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(62));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplkun0h8smcrq9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2bpp75h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_2bpp75h F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so4bvja70211d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(62));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplkun0h8smcrq9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ftgbk9j(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ftgbk9j F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5958kaiuh54g));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(83));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplb2ihdc8dbskd), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ftgbk9j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ftgbk9j F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5958kaiuh54g));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(83));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplb2ihdc8dbskd), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h1n6lc9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h1n6lc9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp1srk1sv0crk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllqboe50ngs7g), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h1n6lc9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h1n6lc9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp1srk1sv0crk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllqboe50ngs7g), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t00o2ec(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_t00o2ec F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg50kn7lo9hgn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(85));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplaggdk85jgg2m), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t00o2ec_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_t00o2ec F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg50kn7lo9hgn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(85));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplaggdk85jgg2m), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vc9g56o(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vc9g56o F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssk8mqd1u6nn7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvqpq1chrhvno), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vc9g56o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vc9g56o F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssk8mqd1u6nn7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvqpq1chrhvno), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_sso7d0d((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3_sso7d0d((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u64_6b0rbab((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u64_6b0rbab_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_infer_3o82a0b F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 45u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 40));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 40) + 8));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 320, 57);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)2ULL));
    uint8_t t8 = (!(t7 == ((uint8_t)0ULL)));
    F.ret = t8;
    goto gm_fret;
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
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_58nr42v_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3v2gjd4_2();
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
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_58nr42v_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3v2gjd4_2();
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
inline __attribute__((aligned(4))) void gm_f_list_6l26q4a(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6l26q4a F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ilis91k();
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
inline __attribute__((aligned(4))) void gm_f_list_6l26q4a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6l26q4a F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ilis91k();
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
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj_2();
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
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj_2();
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
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s1kpkpr F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fv6i5s8();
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
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s1kpkpr F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fv6i5s8();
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
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_v5d1o9b_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lmbdkhb_2();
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
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_v5d1o9b_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lmbdkhb_2();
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb_2();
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb_2();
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
inline __attribute__((aligned(4))) void * gm_f_local_91otra9(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_local_91otra9 F;
    uint32_t gm_l0; /* id */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t88rcucg1b7uk t2 = gm_l1;
    uint32_t t3 = gm_l0;
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_for_each_value_5qklbg7 *)((&F.h)->up))->l4));
    gm_t2utdmquh0c0o t5;
    memset(&t5, 0, sizeof t5);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)15ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t3);
    void * t6 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t5, t4);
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
inline __attribute__((aligned(4))) void * gm_f_local_v2g2tii(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_local_v2g2tii F;
    uint32_t gm_l0; /* id */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t88rcucg1b7uk t2 = gm_l1;
    uint32_t t3 = gm_l0;
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_range_loop_44fv3au *)((&F.h)->up))->l6));
    gm_t2utdmquh0c0o t5;
    memset(&t5, 0, sizeof t5);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)15ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t3);
    void * t6 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t5, t4);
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
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_dt2bd2s(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_dt2bd2s F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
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
        memset(&(*(gm_tqetrgo0q24b5 *)gm_out), 0, sizeof (*(gm_tqetrgo0q24b5 *)gm_out));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
        uint64_t t9 = gm_l1;
        uint64_t x12 = t9;
        uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
        uint64_t t13 = r10;
        if ((uintptr_t)t13 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t13, t8, gm_srcrgc9bkquf6nr, 148, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t13 * 40), 40);
    }
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t15) + 8));
    uint64_t t18 = gm_l1;
    uint64_t x21 = t18;
    uint64_t r19 = (uint64_t)(x21 - ((uint64_t)1ULL)); bool o20 = r19 > x21;
    if (o20) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t22 = r19;
    uint64_t t23 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t24 = (uintptr_t)t22;
    if (t23 > t24 || t24 > (uintptr_t)t17) gm_trap_slice(t23, t24, t17, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t25 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_trqfvmjtt4sij t27 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out)), t27);
        ((uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out))[40] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_ruvva9t(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_ruvva9t F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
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
        memset(&(*(gm_te5gbhu3us3k4 *)gm_out), 0, sizeof (*(gm_te5gbhu3us3k4 *)gm_out));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
        uint64_t t9 = gm_l1;
        uint64_t x12 = t9;
        uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
        uint64_t t13 = r10;
        if ((uintptr_t)t13 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t13, t8, gm_srcrgc9bkquf6nr, 148, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t13 * 48), 48);
    }
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t15) + 8));
    uint64_t t18 = gm_l1;
    uint64_t x21 = t18;
    uint64_t r19 = (uint64_t)(x21 - ((uint64_t)1ULL)); bool o20 = r19 > x21;
    if (o20) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t22 = r19;
    uint64_t t23 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t24 = (uintptr_t)t22;
    if (t23 > t24 || t24 > (uintptr_t)t17) gm_trap_slice(t23, t24, t17, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t25 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_t8enl5g7b22jb t27 = GM_LD(gm_t8enl5g7b22jb, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out) + 52, 0);
        GM_ST(gm_t8enl5g7b22jb, ((uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out)), t27);
        ((uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out))[48] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_pop_scope_g5j7o4e(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_scope_g5j7o4e F;
    void * gm_l0; /* cx */
    gm_t66j1im9ip128 gm_l1; /* m */
    GM_STACK_CHECK_SHALLOW(&F, 201u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_td8hfgklo8dil gm_l2;
    void * t4 = gm_l0;
    void * t5 = (void *)(((uint8_t *)t4) + 400);
    gm_tqetrgo0q24b5 t6;
    gm_f_pop_dt2bd2s((void *)&t6, t5);
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 880);
    gm_t9805qtonbsag t9 = gm_f_pop_570g79n(t8);
    {
        {
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 920);
                gm_f_pop_suovrtr((void *)&gm_l2, t11);
            }
            uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l2))[32] != 0);
            if (!t12) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l1), ((uint8_t *)&gm_l2), 32);
            }
            {
                void * t13 = gm_l0;
                void * t14 = GM_LD(void *, (((uint8_t *)t13) + 384));
                gm_f_restore_scope_edqq1v8(t14, &(*(gm_t66j1im9ip128 *)((uint8_t *)&gm_l1)));
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_suovrtr(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_suovrtr F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_t66j1im9ip128 gm_l2; /* x */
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
        memset(&(*(gm_td8hfgklo8dil *)gm_out), 0, sizeof (*(gm_td8hfgklo8dil *)gm_out));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
        uint64_t t9 = gm_l1;
        uint64_t x12 = t9;
        uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
        uint64_t t13 = r10;
        if ((uintptr_t)t13 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t13, t8, gm_srcrgc9bkquf6nr, 148, 10);
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)t7) + (uintptr_t)t13 * 32), 32);
    }
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t15) + 8));
    uint64_t t18 = gm_l1;
    uint64_t x21 = t18;
    uint64_t r19 = (uint64_t)(x21 - ((uint64_t)1ULL)); bool o20 = r19 > x21;
    if (o20) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t22 = r19;
    uint64_t t23 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t24 = (uintptr_t)t22;
    if (t23 > t24 || t24 > (uintptr_t)t17) gm_trap_slice(t23, t24, t17, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t25 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_t66j1im9ip128 t27 = GM_LD(gm_t66j1im9ip128, ((uint8_t *)&gm_l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out) + 36, 0);
        GM_ST(gm_t66j1im9ip128, ((uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out)), t27);
        ((uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out))[32] = 1;
        goto gm_fdone;
    }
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7koe9lk F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qm5tp1g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_emnjbt3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)&F.l1), 48);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7koe9lk F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qm5tp1g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_emnjbt3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)&F.l1), 48);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bpovr2k_2 F;
    void * gm_l0; /* l */
    gm_tbbqefuhv2r8h gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3v2gjd4_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h9tbucc_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)a1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bpovr2k_2 F;
    void * gm_l0; /* l */
    gm_tbbqefuhv2r8h gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3v2gjd4_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h9tbucc_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)a1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud_2 F;
    void * gm_l0; /* l */
    gm_trcmmd12cefb1 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud_2 F;
    void * gm_l0; /* l */
    gm_trcmmd12cefb1 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 88), ((uint8_t *)&F.l1), 88);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 88), ((uint8_t *)&F.l1), 88);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_eb7kbhp_2 F;
    void * gm_l0; /* l */
    gm_tlr9dp305htm7 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_lmbdkhb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4bta8ne_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)&gm_l1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_eb7kbhp_2 F;
    void * gm_l0; /* l */
    gm_tlr9dp305htm7 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_lmbdkhb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4bta8ne_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)&gm_l1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_pf02nv6 F;
    void * gm_l0; /* l */
    void * gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_fv6i5s8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5719f1b((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    void * t15 = gm_l1;
    GM_ST(void *, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_pf02nv6 F;
    void * gm_l0; /* l */
    void * gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_fv6i5s8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5719f1b_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    void * t15 = gm_l1;
    GM_ST(void *, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_qmsa0in(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_qmsa0in F;
    void * gm_l0; /* l */
    gm_t2p74ki8sl4an gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_v3vjiet();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ehmu1l9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)a1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_qmsa0in_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_qmsa0in F;
    void * gm_l0; /* l */
    gm_t2p74ki8sl4an gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_v3vjiet();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ehmu1l9_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)a1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4bta8ne_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4bta8ne_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5719f1b F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5719f1b F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ehmu1l9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ehmu1l9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ehmu1l9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ehmu1l9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_emnjbt3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_emnjbt3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h9tbucc_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h9tbucc_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_restore_scope_edqq1v8 F;
    void * gm_l0; /* s */
    gm_t66j1im9ip128 gm_l1; /* mark */
    GM_STACK_CHECK_SHALLOW(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 1792);
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)a1));
    gm_f_truncate_7r782uc(t3, t4);
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 1832);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_f_truncate_daelje0(t6, t7);
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 1912);
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)a1) + 16));
    gm_f_truncate_dsb08pk(t9, t10);
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 1872);
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)a1) + 24));
    gm_f_truncate_upeumbt(t12, t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_temp_ilbvj8q F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shv1k5m05egbe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tl874t2atnlh3 t5 = gm_l2;
    uint32_t t6 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1), t5);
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
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_temp_ilbvj8q F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shv1k5m05egbe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tl874t2atnlh3 t5 = gm_l2;
    uint32_t t6 = gm_f_new_local_003h9es_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1), t5);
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
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_7r782uc F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_daelje0 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_dsb08pk F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_upeumbt F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 128)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_tuple_l3i6trt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_tuple_l3i6trt F;
    void * gm_l0; /* t */
    gm_b16_8 gm_l1; /* elems */
    GM_STACK_CHECK(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_empty_slice_5nn7ph0();
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_tlehlk3mrhb8h t7;
    GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t7 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t7 + 48, 0);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)12ULL));
    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t7 + 8), t6);
    gm_t88rcucg1b7uk t8 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_tuple_l3i6trt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_tuple_l3i6trt F;
    void * gm_l0; /* t */
    gm_b16_8 gm_l1; /* elems */
    GM_STACK_CHECK(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_empty_slice_5nn7ph0();
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_tlehlk3mrhb8h t7;
    GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t7 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t7 + 48, 0);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)12ULL));
    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t7 + 8), t6);
    gm_t88rcucg1b7uk t8 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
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
    gm_t88rcucg1b7uk t9 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t8);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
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
inline __attribute__((aligned(4))) void * gm_f_x_3s1slev(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_x_3s1slev F;
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t88rcucg1b7uk t2 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_range_test_tqcppmu *)((&F.h)->up))->l5));
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_range_test_tqcppmu *)((&F.h)->up))->l10));
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_range_test_tqcppmu *)((&F.h)->up))->l8));
    gm_t2utdmquh0c0o t5;
    memset(&t5, 0, sizeof t5);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)15ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t3);
    void * t6 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t5, t4);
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
inline __attribute__((aligned(4))) void * gm_f_counting_loop_s4u2ugd(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint32_t a3, gm_t88rcucg1b7uk a4, void * a5, void * a6) {
    struct gm_fr_counting_loop_s4u2ugd F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    uint32_t gm_l3; /* i */
    gm_t88rcucg1b7uk gm_l4; /* ity */
    void * gm_l5; /* bound */
    void * gm_l6; /* item */
    gm_tl874t2atnlh3 gm_l7; /* span */
    void * gm_l8; /* lt */
    GM_STACK_CHECK(&F, 622u);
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
    void * t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t2) + 104));
    gm_l7 = t3;
    {
        void * t4 = gm_l0;
        void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
        void * t6 = (void *)(((uint8_t *)t5) + 8);
        gm_t88rcucg1b7uk t7 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t8 = gm_l4;
        uint32_t t9 = gm_l3;
        gm_tl874t2atnlh3 t10 = gm_l7;
        gm_ts6oqppjh0ba3 t11;
        GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)10ULL));
        gm_t2utdmquh0c0o t12;
        memset(&t12, 0, sizeof t12);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)15ULL));
        GM_ST(uint32_t, ((uint8_t *)&t12 + 8), t9);
        void * t13 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t8, &t12, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t14 = gm_l5;
        gm_trl9d7m1k5lbd t15;
        GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t15 + 0), t11);
        GM_ST(void *, ((uint8_t *)&t15 + 8), t13);
        GM_ST(void *, ((uint8_t *)&t15 + 16), t14);
        gm_tl874t2atnlh3 t16 = gm_l7;
        gm_t2utdmquh0c0o t17;
        memset(&t17, 0, sizeof t17);
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)31ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t17 + 8), t15);
        void * t18 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t7, &t17, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t18;
    }
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_v5d1o9b_2((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t19;
    }
    {
        void * t20 = (void *)((uint8_t *)&F.l9);
        void * t21 = gm_l8;
        gm_tlr9dp305htm7 t22;
        GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t22 + 8), t21);
        gm_b0_1 t23 = gm_f_push_eb7kbhp_2((void *)NULL, cx, NULL, t20, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t24;
        gm_f_list_ir0h3tc_2((void *)&t24, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t24;
    }
    {
        void * t25 = (void *)((uint8_t *)&F.l10);
        uint32_t t26 = gm_l3;
        gm_t88rcucg1b7uk t27 = gm_l4;
        gm_tl874t2atnlh3 t28 = gm_l7;
        gm_trcmmd12cefb1 t29;
        gm_f_increment_12n73t5((void *)&t29, (void *)NULL, cx, NULL, t26, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t30 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t25, &t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t31 = gm_l0;
    void * t32 = gm_l1;
    gm_t88rcucg1b7uk t33 = gm_l2;
    void * t34 = gm_l6;
    gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
    void * t36 = gm_l0;
    void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
    gm_tl874t2atnlh3 t39 = gm_l7;
    void * t40 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t37, t38, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t41 = gm_f_loop_with_pattern_d8vl0mj((void *)NULL, cx, NULL, t31, t32, t33, t34, t35, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t41;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_counting_loop_s4u2ugd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint32_t a3, gm_t88rcucg1b7uk a4, void * a5, void * a6) {
    struct gm_fr_counting_loop_s4u2ugd F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    uint32_t gm_l3; /* i */
    gm_t88rcucg1b7uk gm_l4; /* ity */
    void * gm_l5; /* bound */
    void * gm_l6; /* item */
    gm_tl874t2atnlh3 gm_l7; /* span */
    void * gm_l8; /* lt */
    GM_STACK_CHECK(&F, 622u);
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
    void * t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t2) + 104));
    gm_l7 = t3;
    {
        void * t4 = gm_l0;
        void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
        void * t6 = (void *)(((uint8_t *)t5) + 8);
        gm_t88rcucg1b7uk t7 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t8 = gm_l4;
        uint32_t t9 = gm_l3;
        gm_tl874t2atnlh3 t10 = gm_l7;
        gm_ts6oqppjh0ba3 t11;
        GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)10ULL));
        gm_t2utdmquh0c0o t12;
        memset(&t12, 0, sizeof t12);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)15ULL));
        GM_ST(uint32_t, ((uint8_t *)&t12 + 8), t9);
        void * t13 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t8, &t12, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t14 = gm_l5;
        gm_trl9d7m1k5lbd t15;
        GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t15 + 0), t11);
        GM_ST(void *, ((uint8_t *)&t15 + 8), t13);
        GM_ST(void *, ((uint8_t *)&t15 + 16), t14);
        gm_tl874t2atnlh3 t16 = gm_l7;
        gm_t2utdmquh0c0o t17;
        memset(&t17, 0, sizeof t17);
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)31ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t17 + 8), t15);
        void * t18 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t7, &t17, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t18;
    }
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_v5d1o9b_2_sso7d0d((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t19;
    }
    {
        void * t20 = (void *)((uint8_t *)&F.l9);
        void * t21 = gm_l8;
        gm_tlr9dp305htm7 t22;
        GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t22 + 8), t21);
        gm_b0_1 t23 = gm_f_push_eb7kbhp_2_sso7d0d((void *)NULL, cx, NULL, t20, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t24;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t24, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t24;
    }
    {
        void * t25 = (void *)((uint8_t *)&F.l10);
        uint32_t t26 = gm_l3;
        gm_t88rcucg1b7uk t27 = gm_l4;
        gm_tl874t2atnlh3 t28 = gm_l7;
        gm_trcmmd12cefb1 t29;
        gm_f_increment_12n73t5_sso7d0d((void *)&t29, (void *)NULL, cx, NULL, t26, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t30 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t25, &t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t31 = gm_l0;
    void * t32 = gm_l1;
    gm_t88rcucg1b7uk t33 = gm_l2;
    void * t34 = gm_l6;
    gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
    void * t36 = gm_l0;
    void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
    gm_tl874t2atnlh3 t39 = gm_l7;
    void * t40 = gm_f_block_of_2gjl2i1_sso7d0d((void *)NULL, cx, NULL, t37, t38, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t41 = gm_f_loop_with_pattern_d8vl0mj_sso7d0d((void *)NULL, cx, NULL, t31, t32, t33, t34, t35, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t41;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_for_each_value_5qklbg7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_for_each_value_5qklbg7 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    void * gm_l2; /* src0 */
    void * gm_l3; /* tys */
    void * gm_l5; /* src */
    gm_tjpqvfd72o62u gm_l6; /* info */
    void * gm_l7; /* s */
    gm_t88rcucg1b7uk gm_l8; /* st */
    void * gm_l9; /* slice */
    gm_t88rcucg1b7uk gm_l10; /* elem */
    gm_t88rcucg1b7uk gm_l11; /* e */
    gm_t88rcucg1b7uk gm_l12; /* e */
    gm_t88rcucg1b7uk gm_l13; /* e */
    gm_tqs5p4n2tq19v gm_l14; /* m */
    uint8_t gm_l15; /* x */
    uint32_t gm_l16; /* t */
    gm_t88rcucg1b7uk gm_l17; /* sty */
    void * gm_l18; /* s */
    uint8_t gm_l20; /* c */
    gm_t88rcucg1b7uk gm_l21; /* pointee */
    gm_t88rcucg1b7uk gm_l22; /* e */
    gm_t88rcucg1b7uk gm_l23; /* e */
    void * gm_l24; /* arr */
    gm_b16_8 gm_l25; /* elems */
    gm_t88rcucg1b7uk gm_l26; /* e0 */
    gm_tkn42u7na3t81 gm_l27; /* joined */
    gm_t88rcucg1b7uk gm_l28; /* j */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* k */
    gm_t88rcucg1b7uk gm_l32; /* a */
    gm_t88rcucg1b7uk gm_l33; /* b */
    uint32_t gm_l34; /* t */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* k */
    void * gm_l39; /* field */
    void * gm_l40; /* arr */
    void * gm_l41; /* lp */
    gm_tbngattl1fo51 gm_l43; /* r */
    uint32_t gm_l44; /* t */
    void * gm_l45; /* lo */
    void * gm_l46; /* hi */
    void * gm_l47; /* lp */
    gm_t88rcucg1b7uk gm_l49; /* sty */
    gm_t88rcucg1b7uk gm_l50; /* usize_t */
    uint32_t gm_l51; /* s */
    uint32_t gm_l52; /* i */
    gm_closure gm_l53; /* local */
    void * gm_l54; /* len */
    void * gm_l55; /* item */
    void * gm_l56; /* lp */
    GM_STACK_CHECK(&F, 4884u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t8cc1mtbrhlpt gm_l58;
    void * gm_l59;
    gm_tlehlk3mrhb8h gm_l60;
    gm_tlehlk3mrhb8h gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    gm_t9qkh0rsooc8d gm_l64;
    void * gm_l65;
    gm_thetuhtouve7f gm_l66;
    {
        void * t45 = gm_l0;
        void * t46 = GM_LD(void *, (((uint8_t *)t45) + 384));
        void * t47 = (void *)(((uint8_t *)t46) + 8);
        gm_l3 = t47;
        void * t48 = gm_l1;
        gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t48) + 104));
        F.l4 = t49;
        void * t50 = gm_l0;
        void * t51 = gm_l2;
        void * t52 = gm_f_soa_deref_uiefo9t((void *)NULL, cx, NULL, t50, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t52;
        {
            {
                {
                    void * t53 = gm_l0;
                    void * t54 = gm_l5;
                    gm_f_soa_of_jufdcj2((void *)&gm_l58, (void *)NULL, cx, NULL, t53, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l58))[32] != 0);
                if (!t55) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l58), 32);
                }
                {
                    void * t56 = gm_l0;
                    void * t57 = gm_l1;
                    void * t58 = gm_l5;
                    void * t59 = gm_f_soa_for_ovoqsoj((void *)NULL, cx, NULL, t56, t57, t58, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l6)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t59;
                    goto gm_fret;
                }
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t60 = gm_l0;
                void * t61 = gm_l5;
                void * t62 = gm_f_using_slice_792h6nm((void *)NULL, cx, NULL, t60, t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l59 = t62;
                uint8_t t63 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l59)) != 0);
                if (!t63) {
                    goto gm_lb4;
                }
                void * t64 = GM_LD(void *, ((uint8_t *)&gm_l59));
                gm_l7 = t64;
                void * t65 = gm_l7;
                gm_l5 = t65;
                goto gm_lb3;
            }
gm_lb4:;
            void * t66 = gm_l0;
            void * t67 = gm_l5;
            gm_th2lqbo77pvsc t68;
            memset(&t68, 0, sizeof t68);
            gm_b0_1 t69 = gm_f_note_embedded_read_65rhfav((void *)NULL, cx, NULL, t66, t67, &t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
gm_lb3:;
        void * t70 = gm_l0;
        void * t71 = (void *)(((uint8_t *)t70) + 440);
        void * t72 = gm_l0;
        void * t73 = GM_LD(void *, (((uint8_t *)t72) + 384));
        void * t74 = gm_l5;
        gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
        gm_t88rcucg1b7uk t76 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t71, t73, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t76;
        void * t77 = gm_l5;
        gm_l9 = t77;
        gm_t88rcucg1b7uk t78 = gm_l8;
        gm_l10 = t78;
        void * t79 = gm_l3;
        gm_t88rcucg1b7uk t80 = gm_l8;
        gm_f_kind_jcnt4hm((void *)&gm_l60, t79, GM_CONV(gm_csguankko4lmhd, t80));
        {
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)10ULL));
                    if (!t82) {
                        goto gm_lb6;
                    }
                    gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 4));
                    gm_l11 = t83;
                    gm_t88rcucg1b7uk t84 = gm_l11;
                    gm_l10 = t84;
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    {
                        {
                            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t86 = (uint8_t)(t85 == ((uint8_t)11ULL));
                            if (!t86) {
                                goto gm_lb9;
                            }
                            gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 8));
                            gm_l12 = t87;
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)20ULL));
                            if (!t89) {
                                goto gm_lb10;
                            }
                            gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 4));
                            gm_l12 = t90;
                            goto gm_lb8;
                        }
gm_lb10:;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_t88rcucg1b7uk t91 = gm_l12;
                    gm_l10 = t91;
                    void * t92 = gm_l0;
                    void * t93 = gm_l5;
                    gm_tqs5p4n2tq19v t94 = gm_f_place_mutability_0tlm4g8(t92, t93);
                    gm_l14 = t94;
                    void * t95 = gm_l0;
                    void * t96 = GM_LD(void *, (((uint8_t *)t95) + 384));
                    void * t97 = gm_l5;
                    uint8_t t98 = gm_f_packed_place_5ck3439(t96, t97);
                    if (t98) {
                        gm_tqs5p4n2tq19v t99;
                        memset(&t99, 0, sizeof t99);
                        gm_l14 = t99;
                    }
                    {
                        {
                            uint8_t t100 = (uint8_t)((((uint8_t *)&gm_l14))[1] != 0);
                            if (!t100) {
                                goto gm_lb12;
                            }
                            uint8_t t101 = GM_LD(uint8_t, ((uint8_t *)&gm_l14));
                            gm_l15 = t101;
                            {
                                void * t102 = gm_l3;
                                uint8_t t103 = gm_l15;
                                uint8_t t104 = (uint8_t)!t103;
                                gm_t88rcucg1b7uk t105 = gm_l12;
                                gm_t88rcucg1b7uk t106 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t102, t104, t105);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t107 = gm_l5;
                                gm_tao63pk3r18v5 t108;
                                GM_ST(uint8_t, (uint8_t *)&t108 + 25, 0);
                                GM_ST(uint16_t, (uint8_t *)&t108 + 26, 0);
                                GM_ST(uint32_t, (uint8_t *)&t108 + 28, 0);
                                GM_ST(void *, ((uint8_t *)&t108 + 0), t107);
                                GM_ST(void *, ((uint8_t *)&t108 + 8), ((void *)0));
                                GM_ST(void *, ((uint8_t *)&t108 + 16), ((void *)0));
                                GM_ST(uint8_t, ((uint8_t *)&t108 + 24), ((uint8_t)0));
                                gm_tl874t2atnlh3 t109 = F.l4;
                                gm_t2utdmquh0c0o t110;
                                GM_ST(uint8_t, (uint8_t *)&t110 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t110 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t110 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t110 + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&t110 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&t110 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)21ULL));
                                GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t110 + 8), t108);
                                void * t111 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t106, &t110, t109);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l9 = t111;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        void * t112 = gm_l0;
                        gm_t88rcucg1b7uk t113 = gm_l8;
                        gm_tl874t2atnlh3 t114 = F.l4;
                        uint32_t t115 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t112, t113, t114);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l16 = t115;
                        void * t116 = gm_l3;
                        gm_t88rcucg1b7uk t117 = gm_l12;
                        gm_t88rcucg1b7uk t118 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t116, ((uint8_t)1), t117);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t118;
                        {
                            gm_t88rcucg1b7uk t119 = gm_l17;
                            gm_t88rcucg1b7uk t120 = gm_l8;
                            uint32_t t121 = gm_l16;
                            gm_tl874t2atnlh3 t122 = F.l4;
                            gm_t2utdmquh0c0o t123;
                            memset(&t123, 0, sizeof t123);
                            GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)15ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t123 + 8), t121);
                            void * t124 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t120, &t123, t122);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tao63pk3r18v5 t125;
                            GM_ST(uint8_t, (uint8_t *)&t125 + 25, 0);
                            GM_ST(uint16_t, (uint8_t *)&t125 + 26, 0);
                            GM_ST(uint32_t, (uint8_t *)&t125 + 28, 0);
                            GM_ST(void *, ((uint8_t *)&t125 + 0), t124);
                            GM_ST(void *, ((uint8_t *)&t125 + 8), ((void *)0));
                            GM_ST(void *, ((uint8_t *)&t125 + 16), ((void *)0));
                            GM_ST(uint8_t, ((uint8_t *)&t125 + 24), ((uint8_t)0));
                            gm_tl874t2atnlh3 t126 = F.l4;
                            gm_t2utdmquh0c0o t127;
                            GM_ST(uint8_t, (uint8_t *)&t127 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t127 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t127 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 40, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 48, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 56, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)21ULL));
                            GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t127 + 8), t125);
                            void * t128 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t119, &t127, t126);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t128;
                        }
                        {
                            gm_trqfvmjtt4sij t129;
                            gm_f_list_ir0h3tc_2((void *)&t129, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l19 = t129;
                        }
                        {
                            void * t130 = (void *)((uint8_t *)&F.l19);
                            uint32_t t131 = gm_l16;
                            void * t132 = gm_l5;
                            gm_ttggq7ng4kp3p t133;
                            GM_ST(uint32_t, (uint8_t *)&t133 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t133 + 0), t131);
                            GM_ST(void *, ((uint8_t *)&t133 + 8), t132);
                            gm_trcmmd12cefb1 t134;
                            GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t134 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t134 + 8), t133);
                            gm_b0_1 t135 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t130, &t134);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        gm_t88rcucg1b7uk t136 = gm_l17;
                        gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                        void * t138 = gm_l18;
                        gm_tl874t2atnlh3 t139 = F.l4;
                        void * t140 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t136, t137, t138, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l9 = t140;
                    }
gm_lb11:;
                    goto gm_lb5;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t142 = (uint8_t)(t141 == ((uint8_t)8ULL));
                    if (!t142) {
                        goto gm_lb13;
                    }
                    uint8_t t143 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 8));
                    gm_l20 = t143;
                    gm_t88rcucg1b7uk t144 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 4));
                    gm_l21 = t144;
                    void * t145 = gm_l3;
                    gm_t88rcucg1b7uk t146 = gm_l21;
                    gm_f_kind_jcnt4hm((void *)&gm_l61, t145, GM_CONV(gm_csguankko4lmhd, t146));
                    {
                        {
                            {
                                {
                                    uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t148 = (uint8_t)(t147 == ((uint8_t)11ULL));
                                    if (!t148) {
                                        goto gm_lb17;
                                    }
                                    gm_t88rcucg1b7uk t149 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l61) + 8) + 8));
                                    gm_l22 = t149;
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t151 = (uint8_t)(t150 == ((uint8_t)20ULL));
                                    if (!t151) {
                                        goto gm_lb18;
                                    }
                                    gm_t88rcucg1b7uk t152 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l61) + 8) + 4));
                                    gm_l22 = t152;
                                    goto gm_lb16;
                                }
gm_lb18:;
                                goto gm_lb15;
                            }
gm_lb16:;
                            gm_t88rcucg1b7uk t153 = gm_l22;
                            gm_l10 = t153;
                            {
                                gm_t88rcucg1b7uk t154 = gm_l21;
                                void * t155 = gm_l5;
                                gm_tl874t2atnlh3 t156 = F.l4;
                                gm_t2utdmquh0c0o t157;
                                memset(&t157, 0, sizeof t157);
                                GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)18ULL));
                                GM_ST(void *, ((uint8_t *)&t157 + 8), t155);
                                void * t158 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t154, &t157, t156);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l24 = t158;
                            }
                            {
                                void * t159 = gm_l3;
                                uint8_t t160 = gm_l20;
                                gm_t88rcucg1b7uk t161 = gm_l22;
                                gm_t88rcucg1b7uk t162 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t159, t160, t161);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t163 = gm_l24;
                                gm_tao63pk3r18v5 t164;
                                GM_ST(uint8_t, (uint8_t *)&t164 + 25, 0);
                                GM_ST(uint16_t, (uint8_t *)&t164 + 26, 0);
                                GM_ST(uint32_t, (uint8_t *)&t164 + 28, 0);
                                GM_ST(void *, ((uint8_t *)&t164 + 0), t163);
                                GM_ST(void *, ((uint8_t *)&t164 + 8), ((void *)0));
                                GM_ST(void *, ((uint8_t *)&t164 + 16), ((void *)0));
                                GM_ST(uint8_t, ((uint8_t *)&t164 + 24), ((uint8_t)0));
                                gm_tl874t2atnlh3 t165 = F.l4;
                                gm_t2utdmquh0c0o t166;
                                GM_ST(uint8_t, (uint8_t *)&t166 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t166 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t166 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t166 + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&t166 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&t166 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t166 + 0), ((uint8_t)21ULL));
                                GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t166 + 8), t164);
                                void * t167 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t162, &t166, t165);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l9 = t167;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            F.ret = ((void *)0);
                            goto gm_fret;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 346, 13);
                    }
gm_lb14:;
                    goto gm_lb5;
                }
gm_lb13:;
                {
                    uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t169 = (uint8_t)(t168 == ((uint8_t)27ULL));
                    if (!t169) {
                        goto gm_lb20;
                    }
                    void * t170 = gm_l0;
                    void * t171 = GM_LD(void *, (((uint8_t *)t170) + 384));
                    gm_tl874t2atnlh3 t172 = F.l4;
                    void * t173 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t171, t172);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t173;
                    goto gm_fret;
                }
gm_lb20:;
                {
                    uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t175 = (uint8_t)(t174 == ((uint8_t)12ULL));
                    if (!t175) {
                        goto gm_lb21;
                    }
                    gm_b16_8 t176 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l60) + 8));
                    gm_l25 = t176;
                    uint64_t t177 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    uint8_t t178 = ((t177 == ((uint64_t)0ULL)));
                    if (t178) {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    void * t179 = GM_LD(void *, ((uint8_t *)&gm_l25));
                    uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t180)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t180, gm_srclfnv05vuf0b8, 360, 19);
                    gm_t88rcucg1b7uk t181 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t179) + (uintptr_t)((uint64_t)0ULL) * 4));
                    gm_l26 = t181;
                    void * t182 = gm_l0;
                    gm_b16_8 t183 = gm_l25;
                    gm_tkn42u7na3t81 t184 = gm_f_tuple_elem_join_om8llaj((void *)NULL, cx, NULL, t182, t183);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l27 = t184;
                    {
                        {
                            uint8_t t185 = (uint8_t)((((uint8_t *)&gm_l27))[4] != 0);
                            if (!t185) {
                                goto gm_lb23;
                            }
                            gm_t88rcucg1b7uk t186 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l27));
                            gm_l28 = t186;
                            gm_t88rcucg1b7uk t187 = gm_l28;
                            gm_l26 = t187;
                            goto gm_lb22;
                        }
gm_lb23:;
                    }
gm_lb22:;
                    gm_l30 = ((uint64_t)1ULL);
                    uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    gm_l29 = t188;
                    {
                        for (;;) {
                            uint64_t t190 = gm_l30;
                            uint64_t t191 = gm_l29;
                            uint8_t t192 = (t190 < t191);
                            if (!t192) {
                                goto gm_lb24;
                            }
                            {
                                {
                                    {
                                        uint64_t t193 = gm_l30;
                                        gm_l31 = t193;
                                        {
                                            {
                                                {
                                                    {
                                                        uint8_t t194 = (uint8_t)((((uint8_t *)&gm_l27))[4] != 0);
                                                        if (t194) {
                                                            goto gm_lb32;
                                                        }
                                                        gm_l62 = ((uint8_t)1);
                                                        goto gm_lb31;
                                                    }
gm_lb32:;
                                                    {
                                                        gm_l62 = ((uint8_t)0);
                                                        goto gm_lb31;
                                                    }
gm_lb33:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 365, 20);
                                                }
gm_lb31:;
                                                uint8_t t195 = gm_l62;
                                                if (!t195) {
                                                    goto gm_lb30;
                                                }
                                                void * t196 = gm_l0;
                                                void * t197 = (void *)(((uint8_t *)t196) + 440);
                                                void * t198 = gm_l3;
                                                gm_t88rcucg1b7uk t199 = gm_l26;
                                                void * t200 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                                uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                uint64_t t202 = gm_l31;
                                                gm_t88rcucg1b7uk t203 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t200) + (uintptr_t)t202 * 4));
                                                gm_t9qkh0rsooc8d t204 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t197, t198, t199, t203);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_l64 = t204;
                                                {
                                                    {
                                                        uint8_t t205 = (uint8_t)!((((uint8_t *)&gm_l64))[0] != 0);
                                                        if (t205) {
                                                            goto gm_lb35;
                                                        }
                                                        gm_l63 = ((uint8_t)1);
                                                        goto gm_lb34;
                                                    }
gm_lb35:;
                                                    {
                                                        gm_l63 = ((uint8_t)0);
                                                        goto gm_lb34;
                                                    }
gm_lb36:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 365, 39);
                                                }
gm_lb34:;
                                                uint8_t t206 = gm_l63;
                                                if (!t206) {
                                                    goto gm_lb30;
                                                }
                                                void * t207 = gm_l0;
                                                void * t208 = (void *)(((uint8_t *)t207) + 440);
                                                void * t209 = gm_l0;
                                                void * t210 = GM_LD(void *, (((uint8_t *)t209) + 384));
                                                gm_t88rcucg1b7uk t211 = gm_l26;
                                                gm_t88rcucg1b7uk t212 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t208, t210, t211);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_l32 = t212;
                                                void * t213 = gm_l0;
                                                void * t214 = (void *)(((uint8_t *)t213) + 440);
                                                void * t215 = gm_l0;
                                                void * t216 = GM_LD(void *, (((uint8_t *)t215) + 384));
                                                void * t217 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                                uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                uint64_t t219 = gm_l31;
                                                gm_t88rcucg1b7uk t220 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t217) + (uintptr_t)t219 * 4));
                                                gm_t88rcucg1b7uk t221 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t214, t216, t220);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_l33 = t221;
                                                void * t222 = gm_l0;
                                                void * t223 = gm_l1;
                                                void * t224 = GM_LD(void *, (((uint8_t *)t223) + 56));
                                                gm_tl874t2atnlh3 t225 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t224) + 80));
                                                void * t226 = gm_l0;
                                                gm_t88rcucg1b7uk t227 = gm_l32;
                                                gm_b16_8 t228 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t226, t227);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                void * t229 = gm_l0;
                                                gm_t88rcucg1b7uk t230 = gm_l33;
                                                gm_b16_8 t231 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t229, t230);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_t6j6smj7qoctu t232;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t232 + 0), t228);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t232 + 16), t231);
                                                gm_b16_8 t233 = gm_f_format_t00o2ec((void *)NULL, cx, NULL, &t232);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_b16_8 t234 = GM_LD(gm_b16_8, ((uint8_t *)&t233));
                                                gm_b0_1 t235 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t222, t225, t234);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                void * t236 = gm_l0;
                                                void * t237 = GM_LD(void *, (((uint8_t *)t236) + 384));
                                                gm_tl874t2atnlh3 t238 = F.l4;
                                                void * t239 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t237, t238);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                F.ret = t239;
                                                goto gm_fret;
                                            }
gm_lb30:;
                                        }
gm_lb29:;
                                        goto gm_lb27;
                                    }
gm_lb28:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 364, 13);
                                }
gm_lb27:;
                            }
gm_lb26:;
                            uint64_t t240 = gm_l30;
                            uint64_t t241 = (uint64_t)((uint64_t)t240 + (uint64_t)((uint64_t)1ULL));
                            gm_l30 = t241;
                        }
                    }
                    goto gm_ls242;
gm_ll189:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb24; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb26; }
                    }
                    goto gm_lad;
gm_ls242:;
gm_lb24:;
                    void * t243 = gm_l0;
                    gm_t88rcucg1b7uk t244 = gm_l8;
                    gm_tl874t2atnlh3 t245 = F.l4;
                    uint32_t t246 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t243, t244, t245);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l34 = t246;
                    {
                        gm_trqfvmjtt4sij t247;
                        gm_f_list_vp1djv1_2((void *)&t247, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l35 = t247;
                    }
                    gm_l37 = ((uint64_t)0ULL);
                    uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    gm_l36 = t248;
                    {
                        for (;;) {
                            uint64_t t250 = gm_l37;
                            uint64_t t251 = gm_l36;
                            uint8_t t252 = (t250 < t251);
                            if (!t252) {
                                goto gm_lb37;
                            }
                            {
                                {
                                    {
                                        uint64_t t253 = gm_l37;
                                        gm_l38 = t253;
                                        {
                                            void * t254 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                            uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                            uint64_t t256 = gm_l38;
                                            gm_t88rcucg1b7uk t257 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t254) + (uintptr_t)t256 * 4));
                                            gm_t88rcucg1b7uk t258 = gm_l8;
                                            uint32_t t259 = gm_l34;
                                            gm_tl874t2atnlh3 t260 = F.l4;
                                            gm_t2utdmquh0c0o t261;
                                            memset(&t261, 0, sizeof t261);
                                            GM_ST(uint8_t, ((uint8_t *)&t261 + 0), ((uint8_t)15ULL));
                                            GM_ST(uint32_t, ((uint8_t *)&t261 + 8), t259);
                                            void * t262 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t258, &t261, t260);
                                            if (gm_unw.kind) {
                                                goto gm_ll249;
                                            }
                                            uint64_t t263 = gm_l38;
                                            if (!((uint64_t)(t263) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srclfnv05vuf0b8, 375, 79);
                                            uint32_t t264 = (uint32_t)t263;
                                            gm_tbl8il92l97ut t265;
                                            GM_ST(uint32_t, (uint8_t *)&t265 + 12, 0);
                                            GM_ST(void *, ((uint8_t *)&t265 + 0), t262);
                                            GM_ST(uint32_t, ((uint8_t *)&t265 + 8), t264);
                                            gm_tl874t2atnlh3 t266 = F.l4;
                                            gm_t2utdmquh0c0o t267;
                                            memset(&t267, 0, sizeof t267);
                                            GM_ST(uint8_t, ((uint8_t *)&t267 + 0), ((uint8_t)19ULL));
                                            GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t267 + 8), t265);
                                            void * t268 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t257, &t267, t266);
                                            if (gm_unw.kind) {
                                                goto gm_ll249;
                                            }
                                            gm_l39 = t268;
                                        }
                                        {
                                            void * t269 = (void *)((uint8_t *)&F.l35);
                                            void * t270 = gm_l0;
                                            void * t271 = gm_l39;
                                            gm_t88rcucg1b7uk t272 = gm_l26;
                                            void * t273 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t270, t271, t272);
                                            if (gm_unw.kind) {
                                                goto gm_ll249;
                                            }
                                            gm_b0_1 t274 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t269, &(*(gm_tu9od693vb52r *)((uint8_t *)t273)));
                                            if (gm_unw.kind) {
                                                goto gm_ll249;
                                            }
                                        }
                                        goto gm_lb40;
                                    }
gm_lb41:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 374, 13);
                                }
gm_lb40:;
                            }
gm_lb39:;
                            uint64_t t275 = gm_l37;
                            uint64_t t276 = (uint64_t)((uint64_t)t275 + (uint64_t)((uint64_t)1ULL));
                            gm_l37 = t276;
                        }
                    }
                    goto gm_ls277;
gm_ll249:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb37; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb39; }
                    }
                    goto gm_lad;
gm_ls277:;
gm_lb37:;
                    {
                        void * t278 = gm_l3;
                        uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                        uint64_t t280 = (uint64_t)t279;
                        gm_t88rcucg1b7uk t281 = gm_l26;
                        gm_t88rcucg1b7uk t282 = gm_f_array_th8sdi3((void *)NULL, cx, NULL, t278, t280, t281);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t283 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                        gm_tl874t2atnlh3 t284 = F.l4;
                        gm_t2utdmquh0c0o t285;
                        memset(&t285, 0, sizeof t285);
                        GM_ST(uint8_t, ((uint8_t *)&t285 + 0), ((uint8_t)37ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t285 + 8), t283);
                        void * t286 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t282, &t285, t284);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l40 = t286;
                    }
                    void * t287 = gm_l0;
                    void * t288 = gm_l1;
                    void * t289 = gm_l40;
                    void * t290 = gm_f_for_each_value_5qklbg7((void *)NULL, cx, NULL, t287, t288, t289);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l65 = t290;
                    uint8_t t291 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l65)) != 0);
                    if (t291) {
                        void * t292 = GM_LD(void *, ((uint8_t *)&gm_l65));
                        gm_l41 = t292;
                    } else {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    {
                        gm_trqfvmjtt4sij t293;
                        gm_f_list_ir0h3tc_2((void *)&t293, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l42 = t293;
                    }
                    {
                        void * t294 = (void *)((uint8_t *)&F.l42);
                        uint32_t t295 = gm_l34;
                        void * t296 = gm_l5;
                        gm_ttggq7ng4kp3p t297;
                        GM_ST(uint32_t, (uint8_t *)&t297 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t297 + 0), t295);
                        GM_ST(void *, ((uint8_t *)&t297 + 8), t296);
                        gm_trcmmd12cefb1 t298;
                        GM_ST(uint8_t, (uint8_t *)&t298 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t298 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t298 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t298 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t298 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t298 + 8), t297);
                        gm_b0_1 t299 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t294, &t298);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t300 = (void *)((uint8_t *)&F.l42);
                        void * t301 = gm_l41;
                        gm_trcmmd12cefb1 t302;
                        GM_ST(uint8_t, (uint8_t *)&t302 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t302 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t302 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t302 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t302 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t302 + 0), ((uint8_t)4ULL));
                        GM_ST(void *, ((uint8_t *)&t302 + 8), t301);
                        gm_b0_1 t303 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t300, &t302);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t304 = gm_l0;
                    void * t305 = GM_LD(void *, (((uint8_t *)t304) + 384));
                    gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&F.l42));
                    gm_tl874t2atnlh3 t307 = F.l4;
                    void * t308 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t305, t306, t307);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t308;
                    goto gm_fret;
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t310 = (uint8_t)(t309 == ((uint8_t)17ULL));
                    if (!t310) {
                        goto gm_lb42;
                    }
                    void * t311 = gm_l0;
                    void * t312 = GM_LD(void *, (((uint8_t *)t311) + 384));
                    gm_t88rcucg1b7uk t313 = gm_l8;
                    gm_thetuhtouve7f t314 = gm_f_range_of_dmmo768((void *)NULL, cx, NULL, t312, t313);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l66 = t314;
                    uint8_t t315 = (uint8_t)((((uint8_t *)&gm_l66))[8] != 0);
                    if (t315) {
                        gm_tbngattl1fo51 t316 = GM_LD(gm_tbngattl1fo51, ((uint8_t *)&gm_l66));
                        gm_l43 = t316;
                    } else {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    void * t317 = gm_l3;
                    gm_t88rcucg1b7uk t318 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                    uint8_t t319 = gm_f_is_integer_8d4f9ek(t317, GM_CONV(gm_csguankko4lmhd, t318));
                    uint8_t t320 = (uint8_t)!t319;
                    if (t320) {
                        void * t321 = gm_l0;
                        void * t322 = gm_l1;
                        void * t323 = GM_LD(void *, (((uint8_t *)t322) + 56));
                        gm_tl874t2atnlh3 t324 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t323) + 80));
                        void * t325 = gm_l0;
                        gm_t88rcucg1b7uk t326 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                        gm_b16_8 t327 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t325, t326);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t328;
                        GM_ST(gm_b16_8, ((uint8_t *)&t328 + 0), t327);
                        gm_b16_8 t329 = gm_f_format_h1n6lc9((void *)NULL, cx, NULL, t328);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&t329));
                        gm_b0_1 t331 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t321, t324, t330);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t332 = gm_l0;
                        void * t333 = GM_LD(void *, (((uint8_t *)t332) + 384));
                        gm_tl874t2atnlh3 t334 = F.l4;
                        void * t335 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t333, t334);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t335;
                        goto gm_fret;
                    }
                    void * t336 = gm_l0;
                    gm_t88rcucg1b7uk t337 = gm_l8;
                    gm_tl874t2atnlh3 t338 = F.l4;
                    uint32_t t339 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t336, t337, t338);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l44 = t339;
                    {
                        gm_t88rcucg1b7uk t340 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                        gm_t88rcucg1b7uk t341 = gm_l8;
                        uint32_t t342 = gm_l44;
                        gm_tl874t2atnlh3 t343 = F.l4;
                        gm_t2utdmquh0c0o t344;
                        memset(&t344, 0, sizeof t344);
                        GM_ST(uint8_t, ((uint8_t *)&t344 + 0), ((uint8_t)15ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t344 + 8), t342);
                        void * t345 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t341, &t344, t343);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tbl8il92l97ut t346;
                        GM_ST(uint32_t, (uint8_t *)&t346 + 12, 0);
                        GM_ST(void *, ((uint8_t *)&t346 + 0), t345);
                        GM_ST(uint32_t, ((uint8_t *)&t346 + 8), ((uint32_t)0ULL));
                        gm_tl874t2atnlh3 t347 = F.l4;
                        gm_t2utdmquh0c0o t348;
                        memset(&t348, 0, sizeof t348);
                        GM_ST(uint8_t, ((uint8_t *)&t348 + 0), ((uint8_t)19ULL));
                        GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t348 + 8), t346);
                        void * t349 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t340, &t348, t347);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l45 = t349;
                    }
                    {
                        gm_t88rcucg1b7uk t350 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                        gm_t88rcucg1b7uk t351 = gm_l8;
                        uint32_t t352 = gm_l44;
                        gm_tl874t2atnlh3 t353 = F.l4;
                        gm_t2utdmquh0c0o t354;
                        memset(&t354, 0, sizeof t354);
                        GM_ST(uint8_t, ((uint8_t *)&t354 + 0), ((uint8_t)15ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t354 + 8), t352);
                        void * t355 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t351, &t354, t353);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tbl8il92l97ut t356;
                        GM_ST(uint32_t, (uint8_t *)&t356 + 12, 0);
                        GM_ST(void *, ((uint8_t *)&t356 + 0), t355);
                        GM_ST(uint32_t, ((uint8_t *)&t356 + 8), ((uint32_t)1ULL));
                        gm_tl874t2atnlh3 t357 = F.l4;
                        gm_t2utdmquh0c0o t358;
                        memset(&t358, 0, sizeof t358);
                        GM_ST(uint8_t, ((uint8_t *)&t358 + 0), ((uint8_t)19ULL));
                        GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t358 + 8), t356);
                        void * t359 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t350, &t358, t357);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l46 = t359;
                    }
                    void * t360 = gm_l0;
                    void * t361 = gm_l1;
                    void * t362 = gm_l45;
                    void * t363 = gm_l46;
                    gm_t88rcucg1b7uk t364 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                    uint8_t t365 = GM_LD(uint8_t, ((uint8_t *)&gm_l43));
                    void * t366 = gm_f_range_loop_44fv3au((void *)NULL, cx, NULL, t360, t361, t362, t363, t364, t365);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l47 = t366;
                    {
                        gm_trqfvmjtt4sij t367;
                        gm_f_list_ir0h3tc_2((void *)&t367, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l48 = t367;
                    }
                    {
                        void * t368 = (void *)((uint8_t *)&F.l48);
                        uint32_t t369 = gm_l44;
                        void * t370 = gm_l5;
                        gm_ttggq7ng4kp3p t371;
                        GM_ST(uint32_t, (uint8_t *)&t371 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t371 + 0), t369);
                        GM_ST(void *, ((uint8_t *)&t371 + 8), t370);
                        gm_trcmmd12cefb1 t372;
                        GM_ST(uint8_t, (uint8_t *)&t372 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t372 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t372 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t372 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t372 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t372 + 8), t371);
                        gm_b0_1 t373 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t368, &t372);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t374 = (void *)((uint8_t *)&F.l48);
                        void * t375 = gm_l47;
                        gm_trcmmd12cefb1 t376;
                        GM_ST(uint8_t, (uint8_t *)&t376 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t376 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t376 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t376 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t376 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t376 + 0), ((uint8_t)4ULL));
                        GM_ST(void *, ((uint8_t *)&t376 + 8), t375);
                        gm_b0_1 t377 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t374, &t376);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t378 = gm_l0;
                    void * t379 = GM_LD(void *, (((uint8_t *)t378) + 384));
                    gm_b16_8 t380 = GM_LD(gm_b16_8, ((uint8_t *)&F.l48));
                    gm_tl874t2atnlh3 t381 = F.l4;
                    void * t382 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t379, t380, t381);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t382;
                    goto gm_fret;
                }
gm_lb42:;
            }
            {
                {
                    F.ret = ((void *)0);
                    goto gm_fret;
                }
gm_lb43:;
                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 325, 5);
            }
        }
gm_lb5:;
    }
    {
        void * t383 = gm_l9;
        gm_t88rcucg1b7uk t384 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t383));
        gm_l49 = t384;
        void * t385 = gm_l3;
        gm_t88rcucg1b7uk t386 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t385);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l50 = t386;
        void * t387 = gm_l0;
        gm_t88rcucg1b7uk t388 = gm_l49;
        gm_tl874t2atnlh3 t389 = F.l4;
        uint32_t t390 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t387, t388, t389);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l51 = t390;
        void * t391 = gm_l0;
        gm_t88rcucg1b7uk t392 = gm_l50;
        gm_tl874t2atnlh3 t393 = F.l4;
        uint32_t t394 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t391, t392, t393);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l52 = t394;
        gm_closure t395 = ((gm_closure){(void *)gm_f_local_91otra9, (void *)&F.h, cx});
        gm_l53 = t395;
        gm_t88rcucg1b7uk t396 = gm_l50;
        gm_closure t397 = gm_l53;
        uint32_t t398 = gm_l51;
        gm_t88rcucg1b7uk t399 = gm_l49;
        gm_closure t400 = t397;
        gm_node *ccx401 = t400.cx;
        gm_node cn402; { gm_node *f = gm_find(cx, 587034433); if (f) { cn402 = *f; cn402.next = ccx401; ccx401 = &cn402; } }
        void * t403 = t400.code;
        void * t404;
        if (GM_PTR_TAGGED(t403)) {
            t404 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t403))(t398, GM_CONV(gm_csguankko4lmhd, t399));
        } else {
            t404 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t403)(t400.env, ccx401, NULL, t398, t399);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t405 = F.l4;
        gm_t2utdmquh0c0o t406;
        memset(&t406, 0, sizeof t406);
        GM_ST(uint8_t, ((uint8_t *)&t406 + 0), ((uint8_t)22ULL));
        GM_ST(void *, ((uint8_t *)&t406 + 8), t404);
        void * t407 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t396, &t406, t405);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l54 = t407;
        gm_t88rcucg1b7uk t408 = gm_l10;
        gm_closure t409 = gm_l53;
        uint32_t t410 = gm_l51;
        gm_t88rcucg1b7uk t411 = gm_l49;
        gm_closure t412 = t409;
        gm_node *ccx413 = t412.cx;
        gm_node cn414; { gm_node *f = gm_find(cx, 587034433); if (f) { cn414 = *f; cn414.next = ccx413; ccx413 = &cn414; } }
        void * t415 = t412.code;
        void * t416;
        if (GM_PTR_TAGGED(t415)) {
            t416 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t415))(t410, GM_CONV(gm_csguankko4lmhd, t411));
        } else {
            t416 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t415)(t412.env, ccx413, NULL, t410, t411);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t417 = gm_l53;
        uint32_t t418 = gm_l52;
        gm_t88rcucg1b7uk t419 = gm_l50;
        gm_closure t420 = t417;
        gm_node *ccx421 = t420.cx;
        gm_node cn422; { gm_node *f = gm_find(cx, 587034433); if (f) { cn422 = *f; cn422.next = ccx421; ccx421 = &cn422; } }
        void * t423 = t420.code;
        void * t424;
        if (GM_PTR_TAGGED(t423)) {
            t424 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t423))(t418, GM_CONV(gm_csguankko4lmhd, t419));
        } else {
            t424 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t423)(t420.env, ccx421, NULL, t418, t419);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlcl4u558l6p5 t425;
        GM_ST(uint8_t, (uint8_t *)&t425 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t425 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t425 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t425 + 0), t416);
        GM_ST(void *, ((uint8_t *)&t425 + 8), t424);
        GM_ST(uint8_t, ((uint8_t *)&t425 + 16), ((uint8_t)0));
        gm_tl874t2atnlh3 t426 = F.l4;
        gm_t2utdmquh0c0o t427;
        memset(&t427, 0, sizeof t427);
        GM_ST(uint8_t, ((uint8_t *)&t427 + 0), ((uint8_t)20ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t427 + 8), t425);
        void * t428 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t408, &t427, t426);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l55 = t428;
        void * t429 = gm_l0;
        void * t430 = gm_l1;
        gm_t88rcucg1b7uk t431 = gm_l10;
        uint32_t t432 = gm_l52;
        gm_t88rcucg1b7uk t433 = gm_l50;
        void * t434 = gm_l54;
        void * t435 = gm_l55;
        void * t436 = gm_f_counting_loop_s4u2ugd((void *)NULL, cx, NULL, t429, t430, t431, t432, t433, t434, t435);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l56 = t436;
        gm_trqfvmjtt4sij t437;
        gm_f_list_ir0h3tc_2((void *)&t437, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l57 = t437;
        void * t438 = (void *)((uint8_t *)&F.l57);
        uint32_t t439 = gm_l51;
        void * t440 = gm_l9;
        gm_ttggq7ng4kp3p t441;
        GM_ST(uint32_t, (uint8_t *)&t441 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t441 + 0), t439);
        GM_ST(void *, ((uint8_t *)&t441 + 8), t440);
        gm_trcmmd12cefb1 t442;
        GM_ST(uint8_t, (uint8_t *)&t442 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t442 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t442 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t442 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t442 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t442 + 8), t441);
        gm_b0_1 t443 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t438, &t442);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t444 = (void *)((uint8_t *)&F.l57);
        uint32_t t445 = gm_l52;
        gm_t88rcucg1b7uk t446 = gm_l50;
        gm_tbil905j7kv47 t447;
        gm_f_zero_s25l990((void *)&t447, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t448 = F.l4;
        gm_t2utdmquh0c0o t449;
        GM_ST(uint8_t, (uint8_t *)&t449 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t449 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t449 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t449 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t449 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t449 + 8), t447);
        void * t450 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t446, &t449, t448);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttggq7ng4kp3p t451;
        GM_ST(uint32_t, (uint8_t *)&t451 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t451 + 0), t445);
        GM_ST(void *, ((uint8_t *)&t451 + 8), t450);
        gm_trcmmd12cefb1 t452;
        GM_ST(uint8_t, (uint8_t *)&t452 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t452 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t452 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t452 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t452 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t452 + 8), t451);
        gm_b0_1 t453 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t444, &t452);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t454 = (void *)((uint8_t *)&F.l57);
        void * t455 = gm_l56;
        gm_trcmmd12cefb1 t456;
        GM_ST(uint8_t, (uint8_t *)&t456 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t456 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t456 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t456 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t456 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t456 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t456 + 8), t455);
        gm_b0_1 t457 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t454, &t456);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t458 = gm_l0;
        void * t459 = GM_LD(void *, (((uint8_t *)t458) + 384));
        gm_b16_8 t460 = GM_LD(gm_b16_8, ((uint8_t *)&F.l57));
        gm_tl874t2atnlh3 t461 = F.l4;
        void * t462 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t459, t460, t461);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t462;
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
__attribute__((aligned(4))) void * gm_f_for_each_value_5qklbg7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_for_each_value_5qklbg7 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    void * gm_l2; /* src0 */
    void * gm_l3; /* tys */
    void * gm_l5; /* src */
    gm_tjpqvfd72o62u gm_l6; /* info */
    void * gm_l7; /* s */
    gm_t88rcucg1b7uk gm_l8; /* st */
    void * gm_l9; /* slice */
    gm_t88rcucg1b7uk gm_l10; /* elem */
    gm_t88rcucg1b7uk gm_l11; /* e */
    gm_t88rcucg1b7uk gm_l12; /* e */
    gm_t88rcucg1b7uk gm_l13; /* e */
    gm_tqs5p4n2tq19v gm_l14; /* m */
    uint8_t gm_l15; /* x */
    uint32_t gm_l16; /* t */
    gm_t88rcucg1b7uk gm_l17; /* sty */
    void * gm_l18; /* s */
    uint8_t gm_l20; /* c */
    gm_t88rcucg1b7uk gm_l21; /* pointee */
    gm_t88rcucg1b7uk gm_l22; /* e */
    gm_t88rcucg1b7uk gm_l23; /* e */
    void * gm_l24; /* arr */
    gm_b16_8 gm_l25; /* elems */
    gm_t88rcucg1b7uk gm_l26; /* e0 */
    gm_tkn42u7na3t81 gm_l27; /* joined */
    gm_t88rcucg1b7uk gm_l28; /* j */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* k */
    gm_t88rcucg1b7uk gm_l32; /* a */
    gm_t88rcucg1b7uk gm_l33; /* b */
    uint32_t gm_l34; /* t */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* k */
    void * gm_l39; /* field */
    void * gm_l40; /* arr */
    void * gm_l41; /* lp */
    gm_tbngattl1fo51 gm_l43; /* r */
    uint32_t gm_l44; /* t */
    void * gm_l45; /* lo */
    void * gm_l46; /* hi */
    void * gm_l47; /* lp */
    gm_t88rcucg1b7uk gm_l49; /* sty */
    gm_t88rcucg1b7uk gm_l50; /* usize_t */
    uint32_t gm_l51; /* s */
    uint32_t gm_l52; /* i */
    gm_closure gm_l53; /* local */
    void * gm_l54; /* len */
    void * gm_l55; /* item */
    void * gm_l56; /* lp */
    GM_STACK_CHECK(&F, 4884u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t8cc1mtbrhlpt gm_l58;
    void * gm_l59;
    gm_tlehlk3mrhb8h gm_l60;
    gm_tlehlk3mrhb8h gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    gm_t9qkh0rsooc8d gm_l64;
    void * gm_l65;
    gm_thetuhtouve7f gm_l66;
    {
        void * t45 = gm_l0;
        void * t46 = GM_LD(void *, (((uint8_t *)t45) + 384));
        void * t47 = (void *)(((uint8_t *)t46) + 8);
        gm_l3 = t47;
        void * t48 = gm_l1;
        gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t48) + 104));
        F.l4 = t49;
        void * t50 = gm_l0;
        void * t51 = gm_l2;
        void * t52 = gm_f_soa_deref_uiefo9t_sso7d0d((void *)NULL, cx, NULL, t50, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t52;
        {
            {
                {
                    void * t53 = gm_l0;
                    void * t54 = gm_l5;
                    gm_f_soa_of_jufdcj2_sso7d0d((void *)&gm_l58, (void *)NULL, cx, NULL, t53, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l58))[32] != 0);
                if (!t55) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l58), 32);
                }
                {
                    void * t56 = gm_l0;
                    void * t57 = gm_l1;
                    void * t58 = gm_l5;
                    void * t59 = gm_f_soa_for_ovoqsoj_sso7d0d((void *)NULL, cx, NULL, t56, t57, t58, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l6)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t59;
                    goto gm_fret;
                }
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t60 = gm_l0;
                void * t61 = gm_l5;
                void * t62 = gm_f_using_slice_792h6nm_sso7d0d((void *)NULL, cx, NULL, t60, t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l59 = t62;
                uint8_t t63 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l59)) != 0);
                if (!t63) {
                    goto gm_lb4;
                }
                void * t64 = GM_LD(void *, ((uint8_t *)&gm_l59));
                gm_l7 = t64;
                void * t65 = gm_l7;
                gm_l5 = t65;
                goto gm_lb3;
            }
gm_lb4:;
            void * t66 = gm_l0;
            void * t67 = gm_l5;
            gm_th2lqbo77pvsc t68;
            memset(&t68, 0, sizeof t68);
            gm_b0_1 t69 = gm_f_note_embedded_read_65rhfav_sso7d0d((void *)NULL, cx, NULL, t66, t67, &t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
gm_lb3:;
        void * t70 = gm_l0;
        void * t71 = (void *)(((uint8_t *)t70) + 440);
        void * t72 = gm_l0;
        void * t73 = GM_LD(void *, (((uint8_t *)t72) + 384));
        void * t74 = gm_l5;
        gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
        gm_t88rcucg1b7uk t76 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t71, t73, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t76;
        void * t77 = gm_l5;
        gm_l9 = t77;
        gm_t88rcucg1b7uk t78 = gm_l8;
        gm_l10 = t78;
        void * t79 = gm_l3;
        gm_t88rcucg1b7uk t80 = gm_l8;
        gm_f_kind_jcnt4hm((void *)&gm_l60, t79, GM_CONV(gm_csguankko4lmhd, t80));
        {
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)10ULL));
                    if (!t82) {
                        goto gm_lb6;
                    }
                    gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 4));
                    gm_l11 = t83;
                    gm_t88rcucg1b7uk t84 = gm_l11;
                    gm_l10 = t84;
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    {
                        {
                            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t86 = (uint8_t)(t85 == ((uint8_t)11ULL));
                            if (!t86) {
                                goto gm_lb9;
                            }
                            gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 8));
                            gm_l12 = t87;
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)20ULL));
                            if (!t89) {
                                goto gm_lb10;
                            }
                            gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 4));
                            gm_l12 = t90;
                            goto gm_lb8;
                        }
gm_lb10:;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_t88rcucg1b7uk t91 = gm_l12;
                    gm_l10 = t91;
                    void * t92 = gm_l0;
                    void * t93 = gm_l5;
                    gm_tqs5p4n2tq19v t94 = gm_f_place_mutability_0tlm4g8(t92, t93);
                    gm_l14 = t94;
                    void * t95 = gm_l0;
                    void * t96 = GM_LD(void *, (((uint8_t *)t95) + 384));
                    void * t97 = gm_l5;
                    uint8_t t98 = gm_f_packed_place_5ck3439(t96, t97);
                    if (t98) {
                        gm_tqs5p4n2tq19v t99;
                        memset(&t99, 0, sizeof t99);
                        gm_l14 = t99;
                    }
                    {
                        {
                            uint8_t t100 = (uint8_t)((((uint8_t *)&gm_l14))[1] != 0);
                            if (!t100) {
                                goto gm_lb12;
                            }
                            uint8_t t101 = GM_LD(uint8_t, ((uint8_t *)&gm_l14));
                            gm_l15 = t101;
                            {
                                void * t102 = gm_l3;
                                uint8_t t103 = gm_l15;
                                uint8_t t104 = (uint8_t)!t103;
                                gm_t88rcucg1b7uk t105 = gm_l12;
                                gm_t88rcucg1b7uk t106 = gm_f_slice_5dt9121_sso7d0d((void *)NULL, cx, NULL, t102, t104, t105);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t107 = gm_l5;
                                gm_tao63pk3r18v5 t108;
                                GM_ST(uint8_t, (uint8_t *)&t108 + 25, 0);
                                GM_ST(uint16_t, (uint8_t *)&t108 + 26, 0);
                                GM_ST(uint32_t, (uint8_t *)&t108 + 28, 0);
                                GM_ST(void *, ((uint8_t *)&t108 + 0), t107);
                                GM_ST(void *, ((uint8_t *)&t108 + 8), ((void *)0));
                                GM_ST(void *, ((uint8_t *)&t108 + 16), ((void *)0));
                                GM_ST(uint8_t, ((uint8_t *)&t108 + 24), ((uint8_t)0));
                                gm_tl874t2atnlh3 t109 = F.l4;
                                gm_t2utdmquh0c0o t110;
                                GM_ST(uint8_t, (uint8_t *)&t110 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t110 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t110 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t110 + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&t110 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&t110 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)21ULL));
                                GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t110 + 8), t108);
                                void * t111 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t106, &t110, t109);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l9 = t111;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        void * t112 = gm_l0;
                        gm_t88rcucg1b7uk t113 = gm_l8;
                        gm_tl874t2atnlh3 t114 = F.l4;
                        uint32_t t115 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t112, t113, t114);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l16 = t115;
                        void * t116 = gm_l3;
                        gm_t88rcucg1b7uk t117 = gm_l12;
                        gm_t88rcucg1b7uk t118 = gm_f_slice_5dt9121_sso7d0d((void *)NULL, cx, NULL, t116, ((uint8_t)1), t117);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t118;
                        {
                            gm_t88rcucg1b7uk t119 = gm_l17;
                            gm_t88rcucg1b7uk t120 = gm_l8;
                            uint32_t t121 = gm_l16;
                            gm_tl874t2atnlh3 t122 = F.l4;
                            gm_t2utdmquh0c0o t123;
                            memset(&t123, 0, sizeof t123);
                            GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)15ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t123 + 8), t121);
                            void * t124 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t120, &t123, t122);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tao63pk3r18v5 t125;
                            GM_ST(uint8_t, (uint8_t *)&t125 + 25, 0);
                            GM_ST(uint16_t, (uint8_t *)&t125 + 26, 0);
                            GM_ST(uint32_t, (uint8_t *)&t125 + 28, 0);
                            GM_ST(void *, ((uint8_t *)&t125 + 0), t124);
                            GM_ST(void *, ((uint8_t *)&t125 + 8), ((void *)0));
                            GM_ST(void *, ((uint8_t *)&t125 + 16), ((void *)0));
                            GM_ST(uint8_t, ((uint8_t *)&t125 + 24), ((uint8_t)0));
                            gm_tl874t2atnlh3 t126 = F.l4;
                            gm_t2utdmquh0c0o t127;
                            GM_ST(uint8_t, (uint8_t *)&t127 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t127 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t127 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 40, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 48, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 56, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)21ULL));
                            GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t127 + 8), t125);
                            void * t128 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t119, &t127, t126);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t128;
                        }
                        {
                            gm_trqfvmjtt4sij t129;
                            gm_f_list_ir0h3tc_2_sso7d0d((void *)&t129, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l19 = t129;
                        }
                        {
                            void * t130 = (void *)((uint8_t *)&F.l19);
                            uint32_t t131 = gm_l16;
                            void * t132 = gm_l5;
                            gm_ttggq7ng4kp3p t133;
                            GM_ST(uint32_t, (uint8_t *)&t133 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t133 + 0), t131);
                            GM_ST(void *, ((uint8_t *)&t133 + 8), t132);
                            gm_trcmmd12cefb1 t134;
                            GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t134 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t134 + 8), t133);
                            gm_b0_1 t135 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t130, &t134);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        gm_t88rcucg1b7uk t136 = gm_l17;
                        gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                        void * t138 = gm_l18;
                        gm_tl874t2atnlh3 t139 = F.l4;
                        void * t140 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t136, t137, t138, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l9 = t140;
                    }
gm_lb11:;
                    goto gm_lb5;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t142 = (uint8_t)(t141 == ((uint8_t)8ULL));
                    if (!t142) {
                        goto gm_lb13;
                    }
                    uint8_t t143 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 8));
                    gm_l20 = t143;
                    gm_t88rcucg1b7uk t144 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 4));
                    gm_l21 = t144;
                    void * t145 = gm_l3;
                    gm_t88rcucg1b7uk t146 = gm_l21;
                    gm_f_kind_jcnt4hm((void *)&gm_l61, t145, GM_CONV(gm_csguankko4lmhd, t146));
                    {
                        {
                            {
                                {
                                    uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t148 = (uint8_t)(t147 == ((uint8_t)11ULL));
                                    if (!t148) {
                                        goto gm_lb17;
                                    }
                                    gm_t88rcucg1b7uk t149 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l61) + 8) + 8));
                                    gm_l22 = t149;
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t151 = (uint8_t)(t150 == ((uint8_t)20ULL));
                                    if (!t151) {
                                        goto gm_lb18;
                                    }
                                    gm_t88rcucg1b7uk t152 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l61) + 8) + 4));
                                    gm_l22 = t152;
                                    goto gm_lb16;
                                }
gm_lb18:;
                                goto gm_lb15;
                            }
gm_lb16:;
                            gm_t88rcucg1b7uk t153 = gm_l22;
                            gm_l10 = t153;
                            {
                                gm_t88rcucg1b7uk t154 = gm_l21;
                                void * t155 = gm_l5;
                                gm_tl874t2atnlh3 t156 = F.l4;
                                gm_t2utdmquh0c0o t157;
                                memset(&t157, 0, sizeof t157);
                                GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)18ULL));
                                GM_ST(void *, ((uint8_t *)&t157 + 8), t155);
                                void * t158 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t154, &t157, t156);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l24 = t158;
                            }
                            {
                                void * t159 = gm_l3;
                                uint8_t t160 = gm_l20;
                                gm_t88rcucg1b7uk t161 = gm_l22;
                                gm_t88rcucg1b7uk t162 = gm_f_slice_5dt9121_sso7d0d((void *)NULL, cx, NULL, t159, t160, t161);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t163 = gm_l24;
                                gm_tao63pk3r18v5 t164;
                                GM_ST(uint8_t, (uint8_t *)&t164 + 25, 0);
                                GM_ST(uint16_t, (uint8_t *)&t164 + 26, 0);
                                GM_ST(uint32_t, (uint8_t *)&t164 + 28, 0);
                                GM_ST(void *, ((uint8_t *)&t164 + 0), t163);
                                GM_ST(void *, ((uint8_t *)&t164 + 8), ((void *)0));
                                GM_ST(void *, ((uint8_t *)&t164 + 16), ((void *)0));
                                GM_ST(uint8_t, ((uint8_t *)&t164 + 24), ((uint8_t)0));
                                gm_tl874t2atnlh3 t165 = F.l4;
                                gm_t2utdmquh0c0o t166;
                                GM_ST(uint8_t, (uint8_t *)&t166 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t166 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t166 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t166 + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&t166 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&t166 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t166 + 0), ((uint8_t)21ULL));
                                GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t166 + 8), t164);
                                void * t167 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t162, &t166, t165);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l9 = t167;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            F.ret = ((void *)0);
                            goto gm_fret;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 346, 13);
                    }
gm_lb14:;
                    goto gm_lb5;
                }
gm_lb13:;
                {
                    uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t169 = (uint8_t)(t168 == ((uint8_t)27ULL));
                    if (!t169) {
                        goto gm_lb20;
                    }
                    void * t170 = gm_l0;
                    void * t171 = GM_LD(void *, (((uint8_t *)t170) + 384));
                    gm_tl874t2atnlh3 t172 = F.l4;
                    void * t173 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t171, t172);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t173;
                    goto gm_fret;
                }
gm_lb20:;
                {
                    uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t175 = (uint8_t)(t174 == ((uint8_t)12ULL));
                    if (!t175) {
                        goto gm_lb21;
                    }
                    gm_b16_8 t176 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l60) + 8));
                    gm_l25 = t176;
                    uint64_t t177 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    uint8_t t178 = ((t177 == ((uint64_t)0ULL)));
                    if (t178) {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    void * t179 = GM_LD(void *, ((uint8_t *)&gm_l25));
                    uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t180)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t180, gm_srclfnv05vuf0b8, 360, 19);
                    gm_t88rcucg1b7uk t181 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t179) + (uintptr_t)((uint64_t)0ULL) * 4));
                    gm_l26 = t181;
                    void * t182 = gm_l0;
                    gm_b16_8 t183 = gm_l25;
                    gm_tkn42u7na3t81 t184 = gm_f_tuple_elem_join_om8llaj_sso7d0d((void *)NULL, cx, NULL, t182, t183);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l27 = t184;
                    {
                        {
                            uint8_t t185 = (uint8_t)((((uint8_t *)&gm_l27))[4] != 0);
                            if (!t185) {
                                goto gm_lb23;
                            }
                            gm_t88rcucg1b7uk t186 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l27));
                            gm_l28 = t186;
                            gm_t88rcucg1b7uk t187 = gm_l28;
                            gm_l26 = t187;
                            goto gm_lb22;
                        }
gm_lb23:;
                    }
gm_lb22:;
                    gm_l30 = ((uint64_t)1ULL);
                    uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    gm_l29 = t188;
                    {
                        for (;;) {
                            uint64_t t190 = gm_l30;
                            uint64_t t191 = gm_l29;
                            uint8_t t192 = (t190 < t191);
                            if (!t192) {
                                goto gm_lb24;
                            }
                            {
                                {
                                    {
                                        uint64_t t193 = gm_l30;
                                        gm_l31 = t193;
                                        {
                                            {
                                                {
                                                    {
                                                        uint8_t t194 = (uint8_t)((((uint8_t *)&gm_l27))[4] != 0);
                                                        if (t194) {
                                                            goto gm_lb32;
                                                        }
                                                        gm_l62 = ((uint8_t)1);
                                                        goto gm_lb31;
                                                    }
gm_lb32:;
                                                    {
                                                        gm_l62 = ((uint8_t)0);
                                                        goto gm_lb31;
                                                    }
gm_lb33:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 365, 20);
                                                }
gm_lb31:;
                                                uint8_t t195 = gm_l62;
                                                if (!t195) {
                                                    goto gm_lb30;
                                                }
                                                void * t196 = gm_l0;
                                                void * t197 = (void *)(((uint8_t *)t196) + 440);
                                                void * t198 = gm_l3;
                                                gm_t88rcucg1b7uk t199 = gm_l26;
                                                void * t200 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                                uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                uint64_t t202 = gm_l31;
                                                gm_t88rcucg1b7uk t203 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t200) + (uintptr_t)t202 * 4));
                                                gm_t9qkh0rsooc8d t204 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t197, t198, t199, t203);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_l64 = t204;
                                                {
                                                    {
                                                        uint8_t t205 = (uint8_t)!((((uint8_t *)&gm_l64))[0] != 0);
                                                        if (t205) {
                                                            goto gm_lb35;
                                                        }
                                                        gm_l63 = ((uint8_t)1);
                                                        goto gm_lb34;
                                                    }
gm_lb35:;
                                                    {
                                                        gm_l63 = ((uint8_t)0);
                                                        goto gm_lb34;
                                                    }
gm_lb36:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 365, 39);
                                                }
gm_lb34:;
                                                uint8_t t206 = gm_l63;
                                                if (!t206) {
                                                    goto gm_lb30;
                                                }
                                                void * t207 = gm_l0;
                                                void * t208 = (void *)(((uint8_t *)t207) + 440);
                                                void * t209 = gm_l0;
                                                void * t210 = GM_LD(void *, (((uint8_t *)t209) + 384));
                                                gm_t88rcucg1b7uk t211 = gm_l26;
                                                gm_t88rcucg1b7uk t212 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t208, t210, t211);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_l32 = t212;
                                                void * t213 = gm_l0;
                                                void * t214 = (void *)(((uint8_t *)t213) + 440);
                                                void * t215 = gm_l0;
                                                void * t216 = GM_LD(void *, (((uint8_t *)t215) + 384));
                                                void * t217 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                                uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                uint64_t t219 = gm_l31;
                                                gm_t88rcucg1b7uk t220 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t217) + (uintptr_t)t219 * 4));
                                                gm_t88rcucg1b7uk t221 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t214, t216, t220);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_l33 = t221;
                                                void * t222 = gm_l0;
                                                void * t223 = gm_l1;
                                                void * t224 = GM_LD(void *, (((uint8_t *)t223) + 56));
                                                gm_tl874t2atnlh3 t225 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t224) + 80));
                                                void * t226 = gm_l0;
                                                gm_t88rcucg1b7uk t227 = gm_l32;
                                                gm_b16_8 t228 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t226, t227);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                void * t229 = gm_l0;
                                                gm_t88rcucg1b7uk t230 = gm_l33;
                                                gm_b16_8 t231 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t229, t230);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_t6j6smj7qoctu t232;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t232 + 0), t228);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t232 + 16), t231);
                                                gm_b16_8 t233 = gm_f_format_t00o2ec_sso7d0d((void *)NULL, cx, NULL, &t232);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_b16_8 t234 = GM_LD(gm_b16_8, ((uint8_t *)&t233));
                                                gm_b0_1 t235 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t222, t225, t234);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                void * t236 = gm_l0;
                                                void * t237 = GM_LD(void *, (((uint8_t *)t236) + 384));
                                                gm_tl874t2atnlh3 t238 = F.l4;
                                                void * t239 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t237, t238);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                F.ret = t239;
                                                goto gm_fret;
                                            }
gm_lb30:;
                                        }
gm_lb29:;
                                        goto gm_lb27;
                                    }
gm_lb28:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 364, 13);
                                }
gm_lb27:;
                            }
gm_lb26:;
                            uint64_t t240 = gm_l30;
                            uint64_t t241 = (uint64_t)((uint64_t)t240 + (uint64_t)((uint64_t)1ULL));
                            gm_l30 = t241;
                        }
                    }
                    goto gm_ls242;
gm_ll189:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb24; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb26; }
                    }
                    goto gm_lad;
gm_ls242:;
gm_lb24:;
                    void * t243 = gm_l0;
                    gm_t88rcucg1b7uk t244 = gm_l8;
                    gm_tl874t2atnlh3 t245 = F.l4;
                    uint32_t t246 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t243, t244, t245);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l34 = t246;
                    {
                        gm_trqfvmjtt4sij t247;
                        gm_f_list_vp1djv1_2_sso7d0d((void *)&t247, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l35 = t247;
                    }
                    gm_l37 = ((uint64_t)0ULL);
                    uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    gm_l36 = t248;
                    {
                        for (;;) {
                            uint64_t t250 = gm_l37;
                            uint64_t t251 = gm_l36;
                            uint8_t t252 = (t250 < t251);
                            if (!t252) {
                                goto gm_lb37;
                            }
                            {
                                {
                                    {
                                        uint64_t t253 = gm_l37;
                                        gm_l38 = t253;
                                        {
                                            void * t254 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                            uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                            uint64_t t256 = gm_l38;
                                            gm_t88rcucg1b7uk t257 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t254) + (uintptr_t)t256 * 4));
                                            gm_t88rcucg1b7uk t258 = gm_l8;
                                            uint32_t t259 = gm_l34;
                                            gm_tl874t2atnlh3 t260 = F.l4;
                                            gm_t2utdmquh0c0o t261;
                                            memset(&t261, 0, sizeof t261);
                                            GM_ST(uint8_t, ((uint8_t *)&t261 + 0), ((uint8_t)15ULL));
                                            GM_ST(uint32_t, ((uint8_t *)&t261 + 8), t259);
                                            void * t262 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t258, &t261, t260);
                                            if (gm_unw.kind) {
                                                goto gm_ll249;
                                            }
                                            uint64_t t263 = gm_l38;
                                            if (!((uint64_t)(t263) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srclfnv05vuf0b8, 375, 79);
                                            uint32_t t264 = (uint32_t)t263;
                                            gm_tbl8il92l97ut t265;
                                            GM_ST(uint32_t, (uint8_t *)&t265 + 12, 0);
                                            GM_ST(void *, ((uint8_t *)&t265 + 0), t262);
                                            GM_ST(uint32_t, ((uint8_t *)&t265 + 8), t264);
                                            gm_tl874t2atnlh3 t266 = F.l4;
                                            gm_t2utdmquh0c0o t267;
                                            memset(&t267, 0, sizeof t267);
                                            GM_ST(uint8_t, ((uint8_t *)&t267 + 0), ((uint8_t)19ULL));
                                            GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t267 + 8), t265);
                                            void * t268 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t257, &t267, t266);
                                            if (gm_unw.kind) {
                                                goto gm_ll249;
                                            }
                                            gm_l39 = t268;
                                        }
                                        {
                                            void * t269 = (void *)((uint8_t *)&F.l35);
                                            void * t270 = gm_l0;
                                            void * t271 = gm_l39;
                                            gm_t88rcucg1b7uk t272 = gm_l26;
                                            void * t273 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t270, t271, t272);
                                            if (gm_unw.kind) {
                                                goto gm_ll249;
                                            }
                                            gm_b0_1 t274 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t269, &(*(gm_tu9od693vb52r *)((uint8_t *)t273)));
                                            if (gm_unw.kind) {
                                                goto gm_ll249;
                                            }
                                        }
                                        goto gm_lb40;
                                    }
gm_lb41:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 374, 13);
                                }
gm_lb40:;
                            }
gm_lb39:;
                            uint64_t t275 = gm_l37;
                            uint64_t t276 = (uint64_t)((uint64_t)t275 + (uint64_t)((uint64_t)1ULL));
                            gm_l37 = t276;
                        }
                    }
                    goto gm_ls277;
gm_ll249:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb37; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb39; }
                    }
                    goto gm_lad;
gm_ls277:;
gm_lb37:;
                    {
                        void * t278 = gm_l3;
                        uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                        uint64_t t280 = (uint64_t)t279;
                        gm_t88rcucg1b7uk t281 = gm_l26;
                        gm_t88rcucg1b7uk t282 = gm_f_array_th8sdi3_sso7d0d((void *)NULL, cx, NULL, t278, t280, t281);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t283 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                        gm_tl874t2atnlh3 t284 = F.l4;
                        gm_t2utdmquh0c0o t285;
                        memset(&t285, 0, sizeof t285);
                        GM_ST(uint8_t, ((uint8_t *)&t285 + 0), ((uint8_t)37ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t285 + 8), t283);
                        void * t286 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t282, &t285, t284);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l40 = t286;
                    }
                    void * t287 = gm_l0;
                    void * t288 = gm_l1;
                    void * t289 = gm_l40;
                    void * t290 = gm_f_for_each_value_5qklbg7_sso7d0d((void *)NULL, cx, NULL, t287, t288, t289);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l65 = t290;
                    uint8_t t291 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l65)) != 0);
                    if (t291) {
                        void * t292 = GM_LD(void *, ((uint8_t *)&gm_l65));
                        gm_l41 = t292;
                    } else {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    {
                        gm_trqfvmjtt4sij t293;
                        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t293, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l42 = t293;
                    }
                    {
                        void * t294 = (void *)((uint8_t *)&F.l42);
                        uint32_t t295 = gm_l34;
                        void * t296 = gm_l5;
                        gm_ttggq7ng4kp3p t297;
                        GM_ST(uint32_t, (uint8_t *)&t297 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t297 + 0), t295);
                        GM_ST(void *, ((uint8_t *)&t297 + 8), t296);
                        gm_trcmmd12cefb1 t298;
                        GM_ST(uint8_t, (uint8_t *)&t298 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t298 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t298 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t298 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t298 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t298 + 8), t297);
                        gm_b0_1 t299 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t294, &t298);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t300 = (void *)((uint8_t *)&F.l42);
                        void * t301 = gm_l41;
                        gm_trcmmd12cefb1 t302;
                        GM_ST(uint8_t, (uint8_t *)&t302 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t302 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t302 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t302 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t302 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t302 + 0), ((uint8_t)4ULL));
                        GM_ST(void *, ((uint8_t *)&t302 + 8), t301);
                        gm_b0_1 t303 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t300, &t302);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t304 = gm_l0;
                    void * t305 = GM_LD(void *, (((uint8_t *)t304) + 384));
                    gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&F.l42));
                    gm_tl874t2atnlh3 t307 = F.l4;
                    void * t308 = gm_f_block_of_2gjl2i1_sso7d0d((void *)NULL, cx, NULL, t305, t306, t307);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t308;
                    goto gm_fret;
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t310 = (uint8_t)(t309 == ((uint8_t)17ULL));
                    if (!t310) {
                        goto gm_lb42;
                    }
                    void * t311 = gm_l0;
                    void * t312 = GM_LD(void *, (((uint8_t *)t311) + 384));
                    gm_t88rcucg1b7uk t313 = gm_l8;
                    gm_thetuhtouve7f t314 = gm_f_range_of_dmmo768_sso7d0d((void *)NULL, cx, NULL, t312, t313);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l66 = t314;
                    uint8_t t315 = (uint8_t)((((uint8_t *)&gm_l66))[8] != 0);
                    if (t315) {
                        gm_tbngattl1fo51 t316 = GM_LD(gm_tbngattl1fo51, ((uint8_t *)&gm_l66));
                        gm_l43 = t316;
                    } else {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    void * t317 = gm_l3;
                    gm_t88rcucg1b7uk t318 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                    uint8_t t319 = gm_f_is_integer_8d4f9ek(t317, GM_CONV(gm_csguankko4lmhd, t318));
                    uint8_t t320 = (uint8_t)!t319;
                    if (t320) {
                        void * t321 = gm_l0;
                        void * t322 = gm_l1;
                        void * t323 = GM_LD(void *, (((uint8_t *)t322) + 56));
                        gm_tl874t2atnlh3 t324 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t323) + 80));
                        void * t325 = gm_l0;
                        gm_t88rcucg1b7uk t326 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                        gm_b16_8 t327 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t325, t326);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t328;
                        GM_ST(gm_b16_8, ((uint8_t *)&t328 + 0), t327);
                        gm_b16_8 t329 = gm_f_format_h1n6lc9_sso7d0d((void *)NULL, cx, NULL, t328);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&t329));
                        gm_b0_1 t331 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t321, t324, t330);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t332 = gm_l0;
                        void * t333 = GM_LD(void *, (((uint8_t *)t332) + 384));
                        gm_tl874t2atnlh3 t334 = F.l4;
                        void * t335 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t333, t334);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t335;
                        goto gm_fret;
                    }
                    void * t336 = gm_l0;
                    gm_t88rcucg1b7uk t337 = gm_l8;
                    gm_tl874t2atnlh3 t338 = F.l4;
                    uint32_t t339 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t336, t337, t338);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l44 = t339;
                    {
                        gm_t88rcucg1b7uk t340 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                        gm_t88rcucg1b7uk t341 = gm_l8;
                        uint32_t t342 = gm_l44;
                        gm_tl874t2atnlh3 t343 = F.l4;
                        gm_t2utdmquh0c0o t344;
                        memset(&t344, 0, sizeof t344);
                        GM_ST(uint8_t, ((uint8_t *)&t344 + 0), ((uint8_t)15ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t344 + 8), t342);
                        void * t345 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t341, &t344, t343);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tbl8il92l97ut t346;
                        GM_ST(uint32_t, (uint8_t *)&t346 + 12, 0);
                        GM_ST(void *, ((uint8_t *)&t346 + 0), t345);
                        GM_ST(uint32_t, ((uint8_t *)&t346 + 8), ((uint32_t)0ULL));
                        gm_tl874t2atnlh3 t347 = F.l4;
                        gm_t2utdmquh0c0o t348;
                        memset(&t348, 0, sizeof t348);
                        GM_ST(uint8_t, ((uint8_t *)&t348 + 0), ((uint8_t)19ULL));
                        GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t348 + 8), t346);
                        void * t349 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t340, &t348, t347);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l45 = t349;
                    }
                    {
                        gm_t88rcucg1b7uk t350 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                        gm_t88rcucg1b7uk t351 = gm_l8;
                        uint32_t t352 = gm_l44;
                        gm_tl874t2atnlh3 t353 = F.l4;
                        gm_t2utdmquh0c0o t354;
                        memset(&t354, 0, sizeof t354);
                        GM_ST(uint8_t, ((uint8_t *)&t354 + 0), ((uint8_t)15ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t354 + 8), t352);
                        void * t355 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t351, &t354, t353);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tbl8il92l97ut t356;
                        GM_ST(uint32_t, (uint8_t *)&t356 + 12, 0);
                        GM_ST(void *, ((uint8_t *)&t356 + 0), t355);
                        GM_ST(uint32_t, ((uint8_t *)&t356 + 8), ((uint32_t)1ULL));
                        gm_tl874t2atnlh3 t357 = F.l4;
                        gm_t2utdmquh0c0o t358;
                        memset(&t358, 0, sizeof t358);
                        GM_ST(uint8_t, ((uint8_t *)&t358 + 0), ((uint8_t)19ULL));
                        GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t358 + 8), t356);
                        void * t359 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t350, &t358, t357);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l46 = t359;
                    }
                    void * t360 = gm_l0;
                    void * t361 = gm_l1;
                    void * t362 = gm_l45;
                    void * t363 = gm_l46;
                    gm_t88rcucg1b7uk t364 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                    uint8_t t365 = GM_LD(uint8_t, ((uint8_t *)&gm_l43));
                    void * t366 = gm_f_range_loop_44fv3au_sso7d0d((void *)NULL, cx, NULL, t360, t361, t362, t363, t364, t365);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l47 = t366;
                    {
                        gm_trqfvmjtt4sij t367;
                        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t367, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l48 = t367;
                    }
                    {
                        void * t368 = (void *)((uint8_t *)&F.l48);
                        uint32_t t369 = gm_l44;
                        void * t370 = gm_l5;
                        gm_ttggq7ng4kp3p t371;
                        GM_ST(uint32_t, (uint8_t *)&t371 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t371 + 0), t369);
                        GM_ST(void *, ((uint8_t *)&t371 + 8), t370);
                        gm_trcmmd12cefb1 t372;
                        GM_ST(uint8_t, (uint8_t *)&t372 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t372 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t372 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t372 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t372 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t372 + 8), t371);
                        gm_b0_1 t373 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t368, &t372);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t374 = (void *)((uint8_t *)&F.l48);
                        void * t375 = gm_l47;
                        gm_trcmmd12cefb1 t376;
                        GM_ST(uint8_t, (uint8_t *)&t376 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t376 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t376 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t376 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t376 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t376 + 0), ((uint8_t)4ULL));
                        GM_ST(void *, ((uint8_t *)&t376 + 8), t375);
                        gm_b0_1 t377 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t374, &t376);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t378 = gm_l0;
                    void * t379 = GM_LD(void *, (((uint8_t *)t378) + 384));
                    gm_b16_8 t380 = GM_LD(gm_b16_8, ((uint8_t *)&F.l48));
                    gm_tl874t2atnlh3 t381 = F.l4;
                    void * t382 = gm_f_block_of_2gjl2i1_sso7d0d((void *)NULL, cx, NULL, t379, t380, t381);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t382;
                    goto gm_fret;
                }
gm_lb42:;
            }
            {
                {
                    F.ret = ((void *)0);
                    goto gm_fret;
                }
gm_lb43:;
                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 325, 5);
            }
        }
gm_lb5:;
    }
    {
        void * t383 = gm_l9;
        gm_t88rcucg1b7uk t384 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t383));
        gm_l49 = t384;
        void * t385 = gm_l3;
        gm_t88rcucg1b7uk t386 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t385);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l50 = t386;
        void * t387 = gm_l0;
        gm_t88rcucg1b7uk t388 = gm_l49;
        gm_tl874t2atnlh3 t389 = F.l4;
        uint32_t t390 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t387, t388, t389);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l51 = t390;
        void * t391 = gm_l0;
        gm_t88rcucg1b7uk t392 = gm_l50;
        gm_tl874t2atnlh3 t393 = F.l4;
        uint32_t t394 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t391, t392, t393);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l52 = t394;
        gm_closure t395 = ((gm_closure){(void *)gm_f_local_91otra9, (void *)&F.h, cx});
        gm_l53 = t395;
        gm_t88rcucg1b7uk t396 = gm_l50;
        gm_closure t397 = gm_l53;
        uint32_t t398 = gm_l51;
        gm_t88rcucg1b7uk t399 = gm_l49;
        gm_closure t400 = t397;
        gm_node *ccx401 = t400.cx;
        gm_node cn402; { gm_node *f = gm_find(cx, 587034433); if (f) { cn402 = *f; cn402.next = ccx401; ccx401 = &cn402; } }
        void * t403 = t400.code;
        void * t404;
        if (GM_PTR_TAGGED(t403)) {
            t404 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t403))(t398, GM_CONV(gm_csguankko4lmhd, t399));
        } else {
            t404 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t403)(t400.env, ccx401, NULL, t398, t399);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t405 = F.l4;
        gm_t2utdmquh0c0o t406;
        memset(&t406, 0, sizeof t406);
        GM_ST(uint8_t, ((uint8_t *)&t406 + 0), ((uint8_t)22ULL));
        GM_ST(void *, ((uint8_t *)&t406 + 8), t404);
        void * t407 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t396, &t406, t405);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l54 = t407;
        gm_t88rcucg1b7uk t408 = gm_l10;
        gm_closure t409 = gm_l53;
        uint32_t t410 = gm_l51;
        gm_t88rcucg1b7uk t411 = gm_l49;
        gm_closure t412 = t409;
        gm_node *ccx413 = t412.cx;
        gm_node cn414; { gm_node *f = gm_find(cx, 587034433); if (f) { cn414 = *f; cn414.next = ccx413; ccx413 = &cn414; } }
        void * t415 = t412.code;
        void * t416;
        if (GM_PTR_TAGGED(t415)) {
            t416 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t415))(t410, GM_CONV(gm_csguankko4lmhd, t411));
        } else {
            t416 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t415)(t412.env, ccx413, NULL, t410, t411);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t417 = gm_l53;
        uint32_t t418 = gm_l52;
        gm_t88rcucg1b7uk t419 = gm_l50;
        gm_closure t420 = t417;
        gm_node *ccx421 = t420.cx;
        gm_node cn422; { gm_node *f = gm_find(cx, 587034433); if (f) { cn422 = *f; cn422.next = ccx421; ccx421 = &cn422; } }
        void * t423 = t420.code;
        void * t424;
        if (GM_PTR_TAGGED(t423)) {
            t424 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t423))(t418, GM_CONV(gm_csguankko4lmhd, t419));
        } else {
            t424 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t423)(t420.env, ccx421, NULL, t418, t419);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlcl4u558l6p5 t425;
        GM_ST(uint8_t, (uint8_t *)&t425 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t425 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t425 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t425 + 0), t416);
        GM_ST(void *, ((uint8_t *)&t425 + 8), t424);
        GM_ST(uint8_t, ((uint8_t *)&t425 + 16), ((uint8_t)0));
        gm_tl874t2atnlh3 t426 = F.l4;
        gm_t2utdmquh0c0o t427;
        memset(&t427, 0, sizeof t427);
        GM_ST(uint8_t, ((uint8_t *)&t427 + 0), ((uint8_t)20ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t427 + 8), t425);
        void * t428 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t408, &t427, t426);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l55 = t428;
        void * t429 = gm_l0;
        void * t430 = gm_l1;
        gm_t88rcucg1b7uk t431 = gm_l10;
        uint32_t t432 = gm_l52;
        gm_t88rcucg1b7uk t433 = gm_l50;
        void * t434 = gm_l54;
        void * t435 = gm_l55;
        void * t436 = gm_f_counting_loop_s4u2ugd_sso7d0d((void *)NULL, cx, NULL, t429, t430, t431, t432, t433, t434, t435);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l56 = t436;
        gm_trqfvmjtt4sij t437;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t437, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l57 = t437;
        void * t438 = (void *)((uint8_t *)&F.l57);
        uint32_t t439 = gm_l51;
        void * t440 = gm_l9;
        gm_ttggq7ng4kp3p t441;
        GM_ST(uint32_t, (uint8_t *)&t441 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t441 + 0), t439);
        GM_ST(void *, ((uint8_t *)&t441 + 8), t440);
        gm_trcmmd12cefb1 t442;
        GM_ST(uint8_t, (uint8_t *)&t442 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t442 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t442 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t442 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t442 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t442 + 8), t441);
        gm_b0_1 t443 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t438, &t442);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t444 = (void *)((uint8_t *)&F.l57);
        uint32_t t445 = gm_l52;
        gm_t88rcucg1b7uk t446 = gm_l50;
        gm_tbil905j7kv47 t447;
        gm_f_zero_s25l990_sso7d0d((void *)&t447, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t448 = F.l4;
        gm_t2utdmquh0c0o t449;
        GM_ST(uint8_t, (uint8_t *)&t449 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t449 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t449 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t449 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t449 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t449 + 8), t447);
        void * t450 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t446, &t449, t448);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttggq7ng4kp3p t451;
        GM_ST(uint32_t, (uint8_t *)&t451 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t451 + 0), t445);
        GM_ST(void *, ((uint8_t *)&t451 + 8), t450);
        gm_trcmmd12cefb1 t452;
        GM_ST(uint8_t, (uint8_t *)&t452 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t452 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t452 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t452 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t452 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t452 + 8), t451);
        gm_b0_1 t453 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t444, &t452);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t454 = (void *)((uint8_t *)&F.l57);
        void * t455 = gm_l56;
        gm_trcmmd12cefb1 t456;
        GM_ST(uint8_t, (uint8_t *)&t456 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t456 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t456 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t456 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t456 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t456 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t456 + 8), t455);
        gm_b0_1 t457 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t454, &t456);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t458 = gm_l0;
        void * t459 = GM_LD(void *, (((uint8_t *)t458) + 384));
        gm_b16_8 t460 = GM_LD(gm_b16_8, ((uint8_t *)&F.l57));
        gm_tl874t2atnlh3 t461 = F.l4;
        void * t462 = gm_f_block_of_2gjl2i1_sso7d0d((void *)NULL, cx, NULL, t459, t460, t461);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t462;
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
__attribute__((aligned(4))) void * gm_f_for_loop_b6hjsbq(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_for_loop_b6hjsbq F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    gm_tl874t2atnlh3 gm_l2; /* span */
    uint8_t gm_l3; /* is_range */
    gm_ts6oqppjh0ba3 gm_l4; /* op */
    void * gm_l5; /* src */
    void * gm_l6; /* e */
    gm_ts6oqppjh0ba3 gm_l7; /* op */
    void * gm_l8; /* lhs */
    void * gm_l9; /* rhs */
    void * gm_l10; /* lo */
    void * gm_l11; /* hi */
    gm_t88rcucg1b7uk gm_l12; /* elem */
    gm_t10fqegjtup5b gm_l13; /* <tmp> */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_t88rcucg1b7uk gm_l16; /* t */
    gm_t2i8ne5ibd7v4 gm_l17; /* c */
    GM_STACK_CHECK(&F, 1349u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l18;
    void * gm_l19;
    void * gm_l20;
    gm_t8uadrbfpr7kk gm_l21;
    void * t18 = gm_l1;
    gm_tl874t2atnlh3 t19 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t18) + 104));
    gm_l2 = t19;
    gm_l3 = ((uint8_t)0);
    {
        {
            void * t20 = gm_l1;
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 56));
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)13ULL));
            if (!t23) {
                goto gm_lb2;
            }
            gm_ts6oqppjh0ba3 t24 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t21) + 8) + 8));
            gm_l4 = t24;
            gm_ts6oqppjh0ba3 t25 = gm_l4;
            gm_ts6oqppjh0ba3 t26;
            GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)10ULL));
            gm_ts6oqppjh0ba3 t27;
            GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)11ULL));
            gm_t9ldr1q5hn9fq t28;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t28 + 0), t26);
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t28 + 2), t27);
            uint8_t t29 = 0;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t28) + 0, ((uint8_t *)&t25))) t29 = 1;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t28) + 2, ((uint8_t *)&t25))) t29 = 1;
            uint8_t t30 = (uint8_t)(t29);
            gm_l3 = t30;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    uint8_t t31 = gm_l3;
    uint8_t t32 = (uint8_t)!t31;
    if (t32) {
        void * t33 = gm_l1;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 56));
        {
            {
                uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t34) + 8) + 0));
                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)18ULL));
                if (!t36) {
                    goto gm_lb4;
                }
                gm_l18 = ((uint8_t)1);
                goto gm_lb3;
            }
gm_lb4:;
            {
                gm_l18 = ((uint8_t)0);
                goto gm_lb3;
            }
gm_lb5:;
            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 196, 12);
        }
gm_lb3:;
        uint8_t t37 = gm_l18;
        if (t37) {
            void * t38 = gm_l0;
            void * t39 = gm_l1;
            void * t40 = gm_f_for_iterator_cc5qo7n((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t40;
            goto gm_fret;
        }
        void * t41 = gm_l0;
        void * t42 = gm_l1;
        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 56));
        gm_tkn42u7na3t81 t44;
        memset(&t44, 0, sizeof t44);
        void * t45 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t41, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t45;
        {
            {
                void * t46 = gm_l0;
                void * t47 = gm_l1;
                void * t48 = gm_l5;
                void * t49 = gm_f_for_each_value_5qklbg7((void *)NULL, cx, NULL, t46, t47, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l19 = t49;
                uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l19)) != 0);
                if (!t50) {
                    goto gm_lb7;
                }
                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l19));
                gm_l6 = t51;
                void * t52 = gm_l6;
                F.ret = t52;
                goto gm_fret;
            }
gm_lb7:;
        }
gm_lb6:;
        void * t53 = gm_l0;
        void * t54 = gm_l1;
        void * t55 = GM_LD(void *, (((uint8_t *)t54) + 56));
        gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 80));
        gm_b16_8 t57;
        GM_ST(void *, (uint8_t *)&t57, (void *)(gm_skue5huof65fj));
        GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(79));
        gm_b0_1 t58 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t53, t56, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t59 = gm_l0;
        void * t60 = GM_LD(void *, (((uint8_t *)t59) + 384));
        gm_tl874t2atnlh3 t61 = gm_l2;
        void * t62 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t60, t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t62;
        goto gm_fret;
    }
    {
        {
            void * t63 = gm_l1;
            void * t64 = GM_LD(void *, (((uint8_t *)t63) + 56));
            uint8_t t65 = GM_LD(uint8_t, ((((uint8_t *)t64) + 8) + 0));
            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)13ULL));
            if (!t66) {
                goto gm_lb9;
            }
            gm_ts6oqppjh0ba3 t67 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t64) + 8) + 8));
            gm_l7 = t67;
            void * t68 = GM_LD(void *, (((((uint8_t *)t64) + 8) + 8) + 8));
            gm_l8 = t68;
            void * t69 = GM_LD(void *, (((((uint8_t *)t64) + 8) + 8) + 16));
            gm_l9 = t69;
            void * t70 = gm_l0;
            void * t71 = gm_l8;
            gm_tkn42u7na3t81 t72;
            memset(&t72, 0, sizeof t72);
            void * t73 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t70, t71, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t73;
            void * t74 = gm_l0;
            void * t75 = gm_l9;
            gm_tkn42u7na3t81 t76;
            memset(&t76, 0, sizeof t76);
            void * t77 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t74, t75, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t77;
            void * t78 = gm_l0;
            void * t79 = gm_l10;
            gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t79));
            void * t81 = gm_l11;
            gm_t88rcucg1b7uk t82 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t81));
            void * t83 = gm_l1;
            void * t84 = GM_LD(void *, (((uint8_t *)t83) + 56));
            gm_tl874t2atnlh3 t85 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t84) + 80));
            gm_b16_8 t86;
            GM_ST(void *, (uint8_t *)&t86, (void *)(gm_sp6ona76fn0di));
            GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(12));
            gm_t88rcucg1b7uk t87 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t78, t80, t82, t85, t86);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l12 = t87;
            gm_t88rcucg1b7uk t88 = gm_l12;
            void * t89 = gm_l10;
            gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t89));
            void * t91 = gm_l11;
            gm_t88rcucg1b7uk t92 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t91));
            gm_t10fqegjtup5b t93;
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t93 + 0), t88);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t93 + 4), t90);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t93 + 8), t92);
            gm_l13 = t93;
            void * t94 = (void *)((uint8_t *)&gm_l13);
            uint64_t t95 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t96;
            GM_ST(void *, (uint8_t *)&t96, (void *)(((uint8_t *)t94 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(t95));
            gm_l14 = t96;
            gm_l15 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t97 = gm_l15;
                    uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint8_t t99 = (t97 < t98);
                    if (!t99) {
                        goto gm_lb10;
                    }
                    {
                        void * t100 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t102 = gm_l15;
                        {
                            {
                                gm_t88rcucg1b7uk t103 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t100) + (uintptr_t)t102 * 4));
                                gm_l16 = t103;
                                {
                                    {
                                        {
                                            void * t104 = gm_l0;
                                            void * t105 = (void *)(((uint8_t *)t104) + 440);
                                            void * t106 = gm_l0;
                                            void * t107 = GM_LD(void *, (((uint8_t *)t106) + 384));
                                            void * t108 = (void *)(((uint8_t *)t107) + 8);
                                            gm_t88rcucg1b7uk t109 = gm_l16;
                                            gm_t9qkh0rsooc8d t110;
                                            GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)1ULL));
                                            gm_f_set_fallback_s66n99d((void *)&gm_l21, (void *)NULL, cx, NULL, t105, t108, t109, t110);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint8_t t111 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
                                        if (!t111) {
                                            goto gm_lb16;
                                        }
                                        gm_t2i8ne5ibd7v4 t112 = GM_LD(gm_t2i8ne5ibd7v4, ((uint8_t *)&gm_l21));
                                        gm_l17 = t112;
                                        {
                                            void * t113 = gm_l0;
                                            void * t114 = GM_LD(void *, (((uint8_t *)t113) + 384));
                                            void * t115 = gm_l0;
                                            void * t116 = GM_LD(void *, (((uint8_t *)t115) + 384));
                                            void * t117 = gm_l1;
                                            void * t118 = GM_LD(void *, (((uint8_t *)t117) + 56));
                                            gm_tl874t2atnlh3 t119 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t118) + 80));
                                            gm_t88rcucg1b7uk t120 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
                                            gm_tl874t2atnlh3 t121 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l17) + 4));
                                            gm_t4gut2c9fj1kt t122;
                                            gm_f_early_fallback_error_4lq49mb((void *)&t122, (void *)NULL, cx, NULL, t116, t119, t120, t121);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t123 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t114, &t122);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb10;
                                    }
gm_lb16:;
                                }
gm_lb15:;
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 206, 5);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t124 = gm_l15;
                    uint64_t t125 = (uint64_t)((uint64_t)t124 + (uint64_t)((uint64_t)1ULL));
                    gm_l15 = t125;
                }
            }
gm_lb10:;
            {
                void * t126 = gm_l0;
                void * t127 = (void *)(((uint8_t *)t126) + 536);
                gm_t88rcucg1b7uk t128 = gm_l12;
                void * t129 = gm_l1;
                void * t130 = GM_LD(void *, (((uint8_t *)t129) + 56));
                gm_tl874t2atnlh3 t131 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t130) + 80));
                gm_b16_8 t132;
                GM_ST(void *, (uint8_t *)&t132, (void *)(gm_sl4ns6hobicht));
                GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(5));
                gm_t91vm1g0k2rpm t133;
                GM_ST(uint16_t, (uint8_t *)&t133 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&t133 + 36, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t133 + 0), t128);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t133 + 4), t131);
                GM_ST(gm_b16_8, ((uint8_t *)&t133 + 16), t132);
                GM_ST(uint8_t, ((uint8_t *)&t133 + 32), ((uint8_t)1));
                GM_ST(uint8_t, ((uint8_t *)&t133 + 33), ((uint8_t)0));
                gm_tpm220j5qhjke t134;
                GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)3ULL));
                GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t134 + 8), t133);
                gm_b0_1 t135 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t127, &t134);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t136 = gm_l0;
            void * t137 = gm_l1;
            void * t138 = gm_l10;
            void * t139 = gm_l11;
            gm_t88rcucg1b7uk t140 = gm_l12;
            gm_ts6oqppjh0ba3 t141 = gm_l7;
            uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)&t141) + 0));
            uint8_t t143 = (uint8_t)((t142 == ((uint8_t)11ULL)));
            gm_ts6oqppjh0ba3 t144;
            GM_ST(uint8_t, (uint8_t *)&t144 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)11ULL));
            void * t145 = gm_f_range_loop_44fv3au((void *)NULL, cx, NULL, t136, t137, t138, t139, t140, t143);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l20 = t145;
            goto gm_lb8;
        }
gm_lb9:;
        void * t146 = gm_l0;
        void * t147 = GM_LD(void *, (((uint8_t *)t146) + 384));
        gm_tl874t2atnlh3 t148 = gm_l2;
        void * t149 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t147, t148);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t149;
        goto gm_fret;
        gm_l20 = ((void *)0);
    }
gm_lb8:;
    void * t150 = gm_l20;
    F.ret = t150;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_for_loop_b6hjsbq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_for_loop_b6hjsbq F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    gm_tl874t2atnlh3 gm_l2; /* span */
    uint8_t gm_l3; /* is_range */
    gm_ts6oqppjh0ba3 gm_l4; /* op */
    void * gm_l5; /* src */
    void * gm_l6; /* e */
    gm_ts6oqppjh0ba3 gm_l7; /* op */
    void * gm_l8; /* lhs */
    void * gm_l9; /* rhs */
    void * gm_l10; /* lo */
    void * gm_l11; /* hi */
    gm_t88rcucg1b7uk gm_l12; /* elem */
    gm_t10fqegjtup5b gm_l13; /* <tmp> */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_t88rcucg1b7uk gm_l16; /* t */
    gm_t2i8ne5ibd7v4 gm_l17; /* c */
    GM_STACK_CHECK(&F, 1349u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l18;
    void * gm_l19;
    void * gm_l20;
    gm_t8uadrbfpr7kk gm_l21;
    void * t18 = gm_l1;
    gm_tl874t2atnlh3 t19 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t18) + 104));
    gm_l2 = t19;
    gm_l3 = ((uint8_t)0);
    {
        {
            void * t20 = gm_l1;
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 56));
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)13ULL));
            if (!t23) {
                goto gm_lb2;
            }
            gm_ts6oqppjh0ba3 t24 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t21) + 8) + 8));
            gm_l4 = t24;
            gm_ts6oqppjh0ba3 t25 = gm_l4;
            gm_ts6oqppjh0ba3 t26;
            GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)10ULL));
            gm_ts6oqppjh0ba3 t27;
            GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)11ULL));
            gm_t9ldr1q5hn9fq t28;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t28 + 0), t26);
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t28 + 2), t27);
            uint8_t t29 = 0;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t28) + 0, ((uint8_t *)&t25))) t29 = 1;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t28) + 2, ((uint8_t *)&t25))) t29 = 1;
            uint8_t t30 = (uint8_t)(t29);
            gm_l3 = t30;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    uint8_t t31 = gm_l3;
    uint8_t t32 = (uint8_t)!t31;
    if (t32) {
        void * t33 = gm_l1;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 56));
        {
            {
                uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t34) + 8) + 0));
                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)18ULL));
                if (!t36) {
                    goto gm_lb4;
                }
                gm_l18 = ((uint8_t)1);
                goto gm_lb3;
            }
gm_lb4:;
            {
                gm_l18 = ((uint8_t)0);
                goto gm_lb3;
            }
gm_lb5:;
            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 196, 12);
        }
gm_lb3:;
        uint8_t t37 = gm_l18;
        if (t37) {
            void * t38 = gm_l0;
            void * t39 = gm_l1;
            void * t40 = gm_f_for_iterator_cc5qo7n_sso7d0d((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t40;
            goto gm_fret;
        }
        void * t41 = gm_l0;
        void * t42 = gm_l1;
        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 56));
        gm_tkn42u7na3t81 t44;
        memset(&t44, 0, sizeof t44);
        void * t45 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t41, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t45;
        {
            {
                void * t46 = gm_l0;
                void * t47 = gm_l1;
                void * t48 = gm_l5;
                void * t49 = gm_f_for_each_value_5qklbg7_sso7d0d((void *)NULL, cx, NULL, t46, t47, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l19 = t49;
                uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l19)) != 0);
                if (!t50) {
                    goto gm_lb7;
                }
                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l19));
                gm_l6 = t51;
                void * t52 = gm_l6;
                F.ret = t52;
                goto gm_fret;
            }
gm_lb7:;
        }
gm_lb6:;
        void * t53 = gm_l0;
        void * t54 = gm_l1;
        void * t55 = GM_LD(void *, (((uint8_t *)t54) + 56));
        gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 80));
        gm_b16_8 t57;
        GM_ST(void *, (uint8_t *)&t57, (void *)(gm_skue5huof65fj));
        GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(79));
        gm_b0_1 t58 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t53, t56, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t59 = gm_l0;
        void * t60 = GM_LD(void *, (((uint8_t *)t59) + 384));
        gm_tl874t2atnlh3 t61 = gm_l2;
        void * t62 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t60, t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t62;
        goto gm_fret;
    }
    {
        {
            void * t63 = gm_l1;
            void * t64 = GM_LD(void *, (((uint8_t *)t63) + 56));
            uint8_t t65 = GM_LD(uint8_t, ((((uint8_t *)t64) + 8) + 0));
            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)13ULL));
            if (!t66) {
                goto gm_lb9;
            }
            gm_ts6oqppjh0ba3 t67 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t64) + 8) + 8));
            gm_l7 = t67;
            void * t68 = GM_LD(void *, (((((uint8_t *)t64) + 8) + 8) + 8));
            gm_l8 = t68;
            void * t69 = GM_LD(void *, (((((uint8_t *)t64) + 8) + 8) + 16));
            gm_l9 = t69;
            void * t70 = gm_l0;
            void * t71 = gm_l8;
            gm_tkn42u7na3t81 t72;
            memset(&t72, 0, sizeof t72);
            void * t73 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t70, t71, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t73;
            void * t74 = gm_l0;
            void * t75 = gm_l9;
            gm_tkn42u7na3t81 t76;
            memset(&t76, 0, sizeof t76);
            void * t77 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t74, t75, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t77;
            void * t78 = gm_l0;
            void * t79 = gm_l10;
            gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t79));
            void * t81 = gm_l11;
            gm_t88rcucg1b7uk t82 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t81));
            void * t83 = gm_l1;
            void * t84 = GM_LD(void *, (((uint8_t *)t83) + 56));
            gm_tl874t2atnlh3 t85 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t84) + 80));
            gm_b16_8 t86;
            GM_ST(void *, (uint8_t *)&t86, (void *)(gm_sp6ona76fn0di));
            GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(12));
            gm_t88rcucg1b7uk t87 = gm_f_unify_operands_5sp7j1j_sso7d0d((void *)NULL, cx, NULL, t78, t80, t82, t85, t86);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l12 = t87;
            gm_t88rcucg1b7uk t88 = gm_l12;
            void * t89 = gm_l10;
            gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t89));
            void * t91 = gm_l11;
            gm_t88rcucg1b7uk t92 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t91));
            gm_t10fqegjtup5b t93;
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t93 + 0), t88);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t93 + 4), t90);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t93 + 8), t92);
            gm_l13 = t93;
            void * t94 = (void *)((uint8_t *)&gm_l13);
            uint64_t t95 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t96;
            GM_ST(void *, (uint8_t *)&t96, (void *)(((uint8_t *)t94 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(t95));
            gm_l14 = t96;
            gm_l15 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t97 = gm_l15;
                    uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint8_t t99 = (t97 < t98);
                    if (!t99) {
                        goto gm_lb10;
                    }
                    {
                        void * t100 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t102 = gm_l15;
                        {
                            {
                                gm_t88rcucg1b7uk t103 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t100) + (uintptr_t)t102 * 4));
                                gm_l16 = t103;
                                {
                                    {
                                        {
                                            void * t104 = gm_l0;
                                            void * t105 = (void *)(((uint8_t *)t104) + 440);
                                            void * t106 = gm_l0;
                                            void * t107 = GM_LD(void *, (((uint8_t *)t106) + 384));
                                            void * t108 = (void *)(((uint8_t *)t107) + 8);
                                            gm_t88rcucg1b7uk t109 = gm_l16;
                                            gm_t9qkh0rsooc8d t110;
                                            GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)1ULL));
                                            gm_f_set_fallback_s66n99d_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t105, t108, t109, t110);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint8_t t111 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
                                        if (!t111) {
                                            goto gm_lb16;
                                        }
                                        gm_t2i8ne5ibd7v4 t112 = GM_LD(gm_t2i8ne5ibd7v4, ((uint8_t *)&gm_l21));
                                        gm_l17 = t112;
                                        {
                                            void * t113 = gm_l0;
                                            void * t114 = GM_LD(void *, (((uint8_t *)t113) + 384));
                                            void * t115 = gm_l0;
                                            void * t116 = GM_LD(void *, (((uint8_t *)t115) + 384));
                                            void * t117 = gm_l1;
                                            void * t118 = GM_LD(void *, (((uint8_t *)t117) + 56));
                                            gm_tl874t2atnlh3 t119 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t118) + 80));
                                            gm_t88rcucg1b7uk t120 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
                                            gm_tl874t2atnlh3 t121 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l17) + 4));
                                            gm_t4gut2c9fj1kt t122;
                                            gm_f_early_fallback_error_4lq49mb_sso7d0d((void *)&t122, (void *)NULL, cx, NULL, t116, t119, t120, t121);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t123 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t114, &t122);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb10;
                                    }
gm_lb16:;
                                }
gm_lb15:;
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 206, 5);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t124 = gm_l15;
                    uint64_t t125 = (uint64_t)((uint64_t)t124 + (uint64_t)((uint64_t)1ULL));
                    gm_l15 = t125;
                }
            }
gm_lb10:;
            {
                void * t126 = gm_l0;
                void * t127 = (void *)(((uint8_t *)t126) + 536);
                gm_t88rcucg1b7uk t128 = gm_l12;
                void * t129 = gm_l1;
                void * t130 = GM_LD(void *, (((uint8_t *)t129) + 56));
                gm_tl874t2atnlh3 t131 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t130) + 80));
                gm_b16_8 t132;
                GM_ST(void *, (uint8_t *)&t132, (void *)(gm_sl4ns6hobicht));
                GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(5));
                gm_t91vm1g0k2rpm t133;
                GM_ST(uint16_t, (uint8_t *)&t133 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&t133 + 36, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t133 + 0), t128);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t133 + 4), t131);
                GM_ST(gm_b16_8, ((uint8_t *)&t133 + 16), t132);
                GM_ST(uint8_t, ((uint8_t *)&t133 + 32), ((uint8_t)1));
                GM_ST(uint8_t, ((uint8_t *)&t133 + 33), ((uint8_t)0));
                gm_tpm220j5qhjke t134;
                GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)3ULL));
                GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t134 + 8), t133);
                gm_b0_1 t135 = gm_f_push_7koe9lk_sso7d0d((void *)NULL, cx, NULL, t127, &t134);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t136 = gm_l0;
            void * t137 = gm_l1;
            void * t138 = gm_l10;
            void * t139 = gm_l11;
            gm_t88rcucg1b7uk t140 = gm_l12;
            gm_ts6oqppjh0ba3 t141 = gm_l7;
            uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)&t141) + 0));
            uint8_t t143 = (uint8_t)((t142 == ((uint8_t)11ULL)));
            gm_ts6oqppjh0ba3 t144;
            GM_ST(uint8_t, (uint8_t *)&t144 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)11ULL));
            void * t145 = gm_f_range_loop_44fv3au_sso7d0d((void *)NULL, cx, NULL, t136, t137, t138, t139, t140, t143);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l20 = t145;
            goto gm_lb8;
        }
gm_lb9:;
        void * t146 = gm_l0;
        void * t147 = GM_LD(void *, (((uint8_t *)t146) + 384));
        gm_tl874t2atnlh3 t148 = gm_l2;
        void * t149 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t147, t148);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t149;
        goto gm_fret;
        gm_l20 = ((void *)0);
    }
gm_lb8:;
    void * t150 = gm_l20;
    F.ret = t150;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_in_expr_su8ofmp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint8_t a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_in_expr_su8ofmp F;
    void * gm_l0; /* cx */
    void * gm_l1; /* checked */
    void * gm_l2; /* container */
    uint8_t gm_l3; /* negated */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    void * gm_l6; /* elem */
    gm_ts6oqppjh0ba3 gm_l7; /* op */
    void * gm_l8; /* lhs */
    void * gm_l9; /* rhs */
    void * gm_l10; /* lo */
    void * gm_l11; /* hi */
    gm_t88rcucg1b7uk gm_l12; /* ty */
    gm_b16_8 gm_l13; /* elems */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint8_t gm_l17; /* inline */
    gm_b16_8 gm_l18; /* elems */
    gm_b16_8 gm_l19; /* elems */
    gm_t88rcucg1b7uk gm_l21; /* et */
    uint8_t gm_l22; /* wraps */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* i */
    void * gm_l26; /* v */
    gm_t88rcucg1b7uk gm_l27; /* vt */
    gm_t88rcucg1b7uk gm_l28; /* joined */
    gm_t88rcucg1b7uk gm_l31; /* jr */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    void * gm_l34; /* v */
    void * gm_l35; /* m */
    gm_t88rcucg1b7uk gm_l36; /* mt */
    void * gm_l37; /* c */
    void * gm_l38; /* s */
    gm_t88rcucg1b7uk gm_l39; /* ct */
    gm_tbngattl1fo51 gm_l40; /* r */
    uint32_t gm_l41; /* t */
    void * gm_l43; /* lo */
    void * gm_l44; /* hi */
    gm_t88rcucg1b7uk gm_l45; /* item */
    gm_t88rcucg1b7uk gm_l46; /* e */
    gm_t88rcucg1b7uk gm_l47; /* e */
    gm_t88rcucg1b7uk gm_l48; /* e */
    gm_b16_8 gm_l49; /* es */
    gm_b16_8 gm_l50; /* es */
    gm_tkn42u7na3t81 gm_l51; /* joined */
    uint64_t gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint64_t gm_l54; /* k */
    gm_t88rcucg1b7uk gm_l55; /* a */
    gm_t88rcucg1b7uk gm_l56; /* b */
    gm_t88rcucg1b7uk gm_l57; /* j */
    uint32_t gm_l58; /* t */
    uint64_t gm_l61; /* <tmp> */
    uint64_t gm_l62; /* <tmp> */
    uint64_t gm_l63; /* k */
    void * gm_l64; /* field */
    gm_t88rcucg1b7uk gm_l65; /* jt */
    void * gm_l67; /* agg */
    gm_t88rcucg1b7uk gm_l68; /* rt */
    gm_t88rcucg1b7uk gm_l69; /* ri */
    gm_t88rcucg1b7uk gm_l70; /* et */
    GM_STACK_CHECK(&F, 5720u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l71;
    gm_tvsta7bc9agmp gm_l72;
    void * gm_l73;
    uint8_t gm_l74;
    uint8_t gm_l75;
    gm_tlehlk3mrhb8h gm_l76;
    uint8_t gm_l77;
    uint8_t gm_l78;
    gm_tlehlk3mrhb8h gm_l79;
    uint8_t gm_l80;
    gm_th2lqbo77pvsc gm_l81;
    uint8_t gm_l82;
    gm_th2lqbo77pvsc gm_l83;
    void * gm_l84;
    gm_thetuhtouve7f gm_l85;
    gm_tlehlk3mrhb8h gm_l86;
    gm_tlehlk3mrhb8h gm_l87;
    uint8_t gm_l88;
    uint8_t gm_l89;
    gm_t9qkh0rsooc8d gm_l90;
    uint8_t gm_l91;
    gm_th2lqbo77pvsc gm_l92;
    {
        void * t86 = gm_l0;
        void * t87 = GM_LD(void *, (((uint8_t *)t86) + 384));
        void * t88 = (void *)(((uint8_t *)t87) + 8);
        gm_l5 = t88;
        void * t89 = gm_l1;
        gm_l6 = t89;
        {
            {
                void * t90 = gm_l2;
                uint8_t t91 = GM_LD(uint8_t, ((((uint8_t *)t90) + 8) + 0));
                uint8_t t92 = (uint8_t)(t91 == ((uint8_t)13ULL));
                if (!t92) {
                    goto gm_lb2;
                }
                gm_ts6oqppjh0ba3 t93 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t90) + 8) + 8));
                gm_l7 = t93;
                void * t94 = GM_LD(void *, (((((uint8_t *)t90) + 8) + 8) + 8));
                gm_l8 = t94;
                void * t95 = GM_LD(void *, (((((uint8_t *)t90) + 8) + 8) + 16));
                gm_l9 = t95;
                gm_ts6oqppjh0ba3 t96 = gm_l7;
                gm_ts6oqppjh0ba3 t97;
                GM_ST(uint8_t, (uint8_t *)&t97 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)10ULL));
                gm_ts6oqppjh0ba3 t98;
                GM_ST(uint8_t, (uint8_t *)&t98 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)11ULL));
                gm_t9ldr1q5hn9fq t99;
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t99 + 0), t97);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t99 + 2), t98);
                uint8_t t100 = 0;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t99) + 0, ((uint8_t *)&t96))) t100 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t99) + 2, ((uint8_t *)&t96))) t100 = 1;
                uint8_t t101 = (uint8_t)(t100);
                if (!t101) {
                    goto gm_lb2;
                }
                void * t102 = gm_l0;
                void * t103 = gm_l8;
                void * t104 = gm_l6;
                gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t104));
                gm_tkn42u7na3t81 t106;
                GM_ST(uint8_t, (uint8_t *)&t106 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t106 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t106), t105);
                ((uint8_t *)&t106)[4] = 1;
                void * t107 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t102, t103, t106);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t107;
                void * t108 = gm_l0;
                void * t109 = gm_l9;
                void * t110 = gm_l6;
                gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t110));
                gm_tkn42u7na3t81 t112;
                GM_ST(uint8_t, (uint8_t *)&t112 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t112 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t112), t111);
                ((uint8_t *)&t112)[4] = 1;
                void * t113 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t108, t109, t112);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t113;
                void * t114 = gm_l0;
                void * t115 = gm_l6;
                gm_t88rcucg1b7uk t116 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t115));
                void * t117 = gm_l10;
                gm_t88rcucg1b7uk t118 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t117));
                gm_tl874t2atnlh3 t119 = gm_l4;
                gm_b16_8 t120;
                GM_ST(void *, (uint8_t *)&t120, (void *)(gm_su22guvkav5b5));
                GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(20));
                gm_t88rcucg1b7uk t121 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t114, t116, t118, t119, t120);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l12 = t121;
                void * t122 = gm_l0;
                gm_t88rcucg1b7uk t123 = gm_l12;
                void * t124 = gm_l11;
                gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t124));
                gm_tl874t2atnlh3 t126 = gm_l4;
                gm_b16_8 t127;
                GM_ST(void *, (uint8_t *)&t127, (void *)(gm_su22guvkav5b5));
                GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(20));
                gm_t88rcucg1b7uk t128 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t122, t123, t125, t126, t127);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t129 = gm_l0;
                void * t130 = (void *)(((uint8_t *)t129) + 536);
                gm_t88rcucg1b7uk t131 = gm_l12;
                gm_tl874t2atnlh3 t132 = gm_l4;
                gm_t2i8ne5ibd7v4 t133;
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t133 + 0), t131);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t133 + 4), t132);
                gm_tpm220j5qhjke t134;
                GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t134 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t134 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t134 + 40, 0);
                GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t2i8ne5ibd7v4, ((uint8_t *)&t134 + 8), t133);
                gm_b0_1 t135 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t130, &t134);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t136 = gm_l0;
                void * t137 = gm_l6;
                gm_b16_8 t138 = gm_f_empty_slice_vj3ckdj_2();
                gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&t138));
                void * t140 = gm_l10;
                void * t141 = gm_l11;
                gm_t88rcucg1b7uk t142 = gm_l12;
                gm_ts6oqppjh0ba3 t143 = gm_l7;
                uint8_t t144 = GM_LD(uint8_t, (((uint8_t *)&t143) + 0));
                uint8_t t145 = (uint8_t)((t144 == ((uint8_t)11ULL)));
                uint8_t t146 = gm_l3;
                gm_tl874t2atnlh3 t147 = gm_l4;
                gm_ts6oqppjh0ba3 t148;
                GM_ST(uint8_t, (uint8_t *)&t148 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)11ULL));
                void * t149 = gm_f_range_test_tqcppmu((void *)NULL, cx, NULL, t136, t137, t139, t140, t141, t142, t145, t146, t147);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t149;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                void * t150 = gm_l2;
                uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t150) + 8) + 0));
                uint8_t t152 = (uint8_t)(t151 == ((uint8_t)10ULL));
                if (!t152) {
                    goto gm_lb4;
                }
                gm_b16_8 t153 = GM_LD(gm_b16_8, ((((uint8_t *)t150) + 8) + 8));
                gm_l13 = t153;
                gm_b16_8 t154 = gm_l13;
                gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&t154));
                uint8_t t156 = gm_f_has_spread_bndtpd6(t155);
                uint8_t t157 = (uint8_t)!t156;
                if (!t157) {
                    goto gm_lb4;
                }
                gm_l15 = ((uint64_t)0ULL);
                uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                gm_l14 = t158;
                {
                    for (;;) {
                        uint64_t t159 = gm_l15;
                        uint64_t t160 = gm_l14;
                        uint8_t t161 = (t159 < t160);
                        if (!t161) {
                            goto gm_lb5;
                        }
                        {
                            {
                                {
                                    uint64_t t162 = gm_l15;
                                    gm_l16 = t162;
                                    void * t163 = gm_l0;
                                    void * t164 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t166 = gm_l16;
                                    void * t167 = (void *)((((uint8_t *)t164) + (uintptr_t)t166 * 144) + 40);
                                    void * t168 = gm_l6;
                                    gm_t88rcucg1b7uk t169 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t168));
                                    gm_f_is_pattern_operand_p51tban((void *)&gm_l72, (void *)NULL, cx, NULL, t163, t167, t169);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    {
                                        {
                                            uint8_t t170 = (uint8_t)((((uint8_t *)&gm_l72))[64] != 0);
                                            if (t170) {
                                                goto gm_lb11;
                                            }
                                            gm_l71 = ((uint8_t)0);
                                            goto gm_lb10;
                                        }
gm_lb11:;
                                        {
                                            gm_l71 = ((uint8_t)1);
                                            goto gm_lb10;
                                        }
gm_lb12:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 21, 16);
                                    }
gm_lb10:;
                                    uint8_t t171 = gm_l71;
                                    if (t171) {
                                        void * t172 = gm_l0;
                                        void * t173 = gm_l6;
                                        gm_b16_8 t174 = gm_l13;
                                        gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&t174));
                                        uint8_t t176 = gm_l3;
                                        gm_tl874t2atnlh3 t177 = gm_l4;
                                        void * t178 = gm_f_in_patterns_mi6p7hb((void *)NULL, cx, NULL, t172, t173, t175, t176, t177);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t178;
                                        goto gm_fret;
                                    }
                                    goto gm_lb8;
                                }
gm_lb9:;
                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 20, 9);
                            }
gm_lb8:;
                        }
gm_lb7:;
                        uint64_t t179 = gm_l15;
                        uint64_t t180 = (uint64_t)((uint64_t)t179 + (uint64_t)((uint64_t)1ULL));
                        gm_l15 = t180;
                    }
                }
gm_lb5:;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
        gm_l17 = ((uint8_t)0);
        {
            {
                void * t181 = gm_l2;
                uint8_t t182 = GM_LD(uint8_t, ((((uint8_t *)t181) + 8) + 0));
                uint8_t t183 = (uint8_t)(t182 == ((uint8_t)10ULL));
                if (!t183) {
                    goto gm_lb14;
                }
                gm_b16_8 t184 = GM_LD(gm_b16_8, ((((uint8_t *)t181) + 8) + 8));
                gm_l18 = t184;
                gm_b16_8 t185 = gm_l18;
                gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)&t185));
                uint8_t t187 = gm_f_has_spread_bndtpd6(t186);
                uint8_t t188 = (uint8_t)!t187;
                if (!t188) {
                    goto gm_lb14;
                }
                gm_l17 = ((uint8_t)1);
                goto gm_lb13;
            }
gm_lb14:;
        }
gm_lb13:;
    }
    {
        {
            {
                {
                    {
                        uint8_t t191 = gm_l17;
                        if (!t191) {
                            goto gm_lb16;
                        }
                        void * t192 = gm_l2;
                        uint8_t t193 = GM_LD(uint8_t, ((((uint8_t *)t192) + 8) + 0));
                        uint8_t t194 = (uint8_t)(t193 == ((uint8_t)10ULL));
                        if (!t194) {
                            goto gm_lb16;
                        }
                        gm_b16_8 t195 = GM_LD(gm_b16_8, ((((uint8_t *)t192) + 8) + 8));
                        gm_l19 = t195;
                        {
                            {
                                gm_trqfvmjtt4sij t197;
                                gm_f_list_s1kpkpr((void *)&t197, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll190;
                                }
                                F.l20 = t197;
                                void * t198 = gm_l0;
                                void * t199 = (void *)(((uint8_t *)t198) + 440);
                                void * t200 = gm_l0;
                                void * t201 = GM_LD(void *, (((uint8_t *)t200) + 384));
                                void * t202 = gm_l6;
                                gm_t88rcucg1b7uk t203 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t202));
                                gm_t88rcucg1b7uk t204 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t199, t201, t203);
                                if (gm_unw.kind) {
                                    goto gm_ld196_1;
                                }
                                gm_l21 = t204;
                                void * t205 = gm_l5;
                                gm_t88rcucg1b7uk t206 = gm_l21;
                                gm_f_kind_jcnt4hm((void *)&gm_l76, t205, GM_CONV(gm_csguankko4lmhd, t206));
                                {
                                    {
                                        uint8_t t207 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                                        uint8_t t208 = (uint8_t)(t207 == ((uint8_t)13ULL));
                                        if (!t208) {
                                            goto gm_lb19;
                                        }
                                        gm_l75 = ((uint8_t)1);
                                        goto gm_lb18;
                                    }
gm_lb19:;
                                    {
                                        uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                                        uint8_t t210 = (uint8_t)(t209 == ((uint8_t)14ULL));
                                        if (!t210) {
                                            goto gm_lb20;
                                        }
                                        gm_l75 = ((uint8_t)1);
                                        goto gm_lb18;
                                    }
gm_lb20:;
                                    {
                                        gm_l75 = ((uint8_t)0);
                                        goto gm_lb18;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 34, 18);
                                }
gm_lb18:;
                                uint8_t t211 = gm_l75;
                                if (t211) {
                                    void * t212 = gm_l5;
                                    gm_t88rcucg1b7uk t213 = gm_l21;
                                    uint8_t t214 = gm_f_has_infer_3o82a0b(t212, GM_CONV(gm_csguankko4lmhd, t213));
                                    uint8_t t215 = (uint8_t)!t214;
                                    gm_l74 = t215;
                                } else {
                                    gm_l74 = ((uint8_t)0);
                                }
                                uint8_t t216 = gm_l74;
                                gm_l22 = t216;
                                gm_l24 = ((uint64_t)0ULL);
                                uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                gm_l23 = t217;
                                {
                                    for (;;) {
                                        uint64_t t218 = gm_l24;
                                        uint64_t t219 = gm_l23;
                                        uint8_t t220 = (t218 < t219);
                                        if (!t220) {
                                            goto gm_lb22;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t221 = gm_l24;
                                                    gm_l25 = t221;
                                                    void * t222 = gm_l0;
                                                    void * t223 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                                    uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                                    uint64_t t225 = gm_l25;
                                                    void * t226 = (void *)((((uint8_t *)t223) + (uintptr_t)t225 * 144) + 40);
                                                    gm_t88rcucg1b7uk t227 = gm_l21;
                                                    gm_b0_1 t228 = gm_f_note_qualified_member_440fm4s((void *)NULL, cx, NULL, t222, t226, t227);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    void * t229 = gm_l0;
                                                    void * t230 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                                    uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                                    uint64_t t232 = gm_l25;
                                                    void * t233 = (void *)((((uint8_t *)t230) + (uintptr_t)t232 * 144) + 40);
                                                    void * t234 = gm_l6;
                                                    gm_t88rcucg1b7uk t235 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t234));
                                                    gm_tkn42u7na3t81 t236;
                                                    GM_ST(uint8_t, (uint8_t *)&t236 + 5, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t236 + 6, 0);
                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t236), t235);
                                                    ((uint8_t *)&t236)[4] = 1;
                                                    void * t237 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t229, t233, t236);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    gm_l26 = t237;
                                                    void * t238 = gm_l0;
                                                    void * t239 = (void *)(((uint8_t *)t238) + 440);
                                                    void * t240 = gm_l0;
                                                    void * t241 = GM_LD(void *, (((uint8_t *)t240) + 384));
                                                    void * t242 = gm_l26;
                                                    gm_t88rcucg1b7uk t243 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t242));
                                                    gm_t88rcucg1b7uk t244 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t239, t241, t243);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    gm_l27 = t244;
                                                    {
                                                        {
                                                            uint8_t t245 = gm_l22;
                                                            if (!t245) {
                                                                goto gm_lb28;
                                                            }
                                                            gm_t88rcucg1b7uk t246 = gm_l27;
                                                            gm_t88rcucg1b7uk t247 = gm_l21;
                                                            uint8_t t248 = (!gm_eq9m6mvtmgde(((uint8_t *)&t246), ((uint8_t *)&t247)));
                                                            if (!t248) {
                                                                goto gm_lb28;
                                                            }
                                                            void * t249 = gm_l5;
                                                            gm_t88rcucg1b7uk t250 = gm_l27;
                                                            gm_f_kind_jcnt4hm((void *)&gm_l79, t249, GM_CONV(gm_csguankko4lmhd, t250));
                                                            {
                                                                {
                                                                    uint8_t t251 = GM_LD(uint8_t, (((uint8_t *)&gm_l79) + 0));
                                                                    uint8_t t252 = (uint8_t)(t251 == ((uint8_t)24ULL));
                                                                    if (!t252) {
                                                                        goto gm_lb30;
                                                                    }
                                                                    gm_l78 = ((uint8_t)1);
                                                                    goto gm_lb29;
                                                                }
gm_lb30:;
                                                                {
                                                                    gm_l78 = ((uint8_t)0);
                                                                    goto gm_lb29;
                                                                }
gm_lb31:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 39, 44);
                                                            }
gm_lb29:;
                                                            uint8_t t253 = gm_l78;
                                                            if (t253) {
                                                                gm_l77 = ((uint8_t)1);
                                                            } else {
                                                                void * t254 = gm_l0;
                                                                gm_t88rcucg1b7uk t255 = gm_l27;
                                                                gm_t88rcucg1b7uk t256 = gm_l21;
                                                                gm_f_coercion_steps_ibqvhta((void *)&gm_l81, (void *)NULL, cx, NULL, t254, t255, t256);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ld196_1;
                                                                }
                                                                {
                                                                    {
                                                                        uint8_t t257 = (uint8_t)((((uint8_t *)&gm_l81))[16] != 0);
                                                                        if (t257) {
                                                                            goto gm_lb33;
                                                                        }
                                                                        gm_l80 = ((uint8_t)0);
                                                                        goto gm_lb32;
                                                                    }
gm_lb33:;
                                                                    {
                                                                        gm_l80 = ((uint8_t)1);
                                                                        goto gm_lb32;
                                                                    }
gm_lb34:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 39, 73);
                                                                }
gm_lb32:;
                                                                uint8_t t258 = gm_l80;
                                                                gm_l77 = t258;
                                                            }
                                                            uint8_t t259 = gm_l77;
                                                            if (!t259) {
                                                                goto gm_lb28;
                                                            }
                                                            void * t260 = gm_l0;
                                                            void * t261 = gm_l26;
                                                            gm_t88rcucg1b7uk t262 = gm_l21;
                                                            void * t263 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t260, t261, t262);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld196_1;
                                                            }
                                                            gm_l26 = t263;
                                                            goto gm_lb27;
                                                        }
gm_lb28:;
                                                    }
gm_lb27:;
                                                    void * t264 = (void *)((uint8_t *)&F.l20);
                                                    void * t265 = gm_l26;
                                                    gm_b0_1 t266 = gm_f_push_pf02nv6((void *)NULL, cx, NULL, t264, t265);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    goto gm_lb25;
                                                }
gm_lb26:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 35, 9);
                                            }
gm_lb25:;
                                        }
gm_lb24:;
                                        uint64_t t267 = gm_l24;
                                        uint64_t t268 = (uint64_t)((uint64_t)t267 + (uint64_t)((uint64_t)1ULL));
                                        gm_l24 = t268;
                                    }
                                }
gm_lb22:;
                            }
                            {
                                void * t269 = gm_l0;
                                void * t270 = gm_l6;
                                gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&t271));
                                gm_t88rcucg1b7uk t273 = gm_f_join_members_97aedtg((void *)NULL, cx, NULL, t269, t270, t272);
                                if (gm_unw.kind) {
                                    goto gm_ld196_1;
                                }
                                gm_l28 = t273;
                                gm_t88rcucg1b7uk t274 = gm_l28;
                                void * t275 = gm_l6;
                                gm_t88rcucg1b7uk t276 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t275));
                                uint8_t t277 = (!gm_eq9m6mvtmgde(((uint8_t *)&t274), ((uint8_t *)&t276)));
                                if (t277) {
                                    void * t278 = gm_l0;
                                    void * t279 = gm_l6;
                                    gm_t88rcucg1b7uk t280 = gm_l28;
                                    void * t281 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t278, t279, t280);
                                    if (gm_unw.kind) {
                                        goto gm_ld196_1;
                                    }
                                    gm_l6 = t281;
                                }
                                gm_trqfvmjtt4sij t282;
                                gm_f_list_vp1djv1_2((void *)&t282, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ld196_1;
                                }
                                F.l29 = t282;
                                gm_trqfvmjtt4sij t283;
                                gm_f_list_nof7vfj((void *)&t283, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ld196_1;
                                }
                                F.l30 = t283;
                                void * t284 = gm_l0;
                                void * t285 = (void *)(((uint8_t *)t284) + 440);
                                void * t286 = gm_l0;
                                void * t287 = GM_LD(void *, (((uint8_t *)t286) + 384));
                                gm_t88rcucg1b7uk t288 = gm_l28;
                                gm_t88rcucg1b7uk t289 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t285, t287, t288);
                                if (gm_unw.kind) {
                                    goto gm_ld196_1;
                                }
                                gm_l31 = t289;
                                gm_b16_8 t290 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                gm_l32 = t290;
                                gm_l33 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t291 = gm_l33;
                                        uint64_t t292 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                        uint8_t t293 = (t291 < t292);
                                        if (!t293) {
                                            goto gm_lb35;
                                        }
                                        {
                                            void * t294 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                            uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                            uint64_t t296 = gm_l33;
                                            {
                                                {
                                                    void * t297 = GM_LD(void *, (((uint8_t *)t294) + (uintptr_t)t296 * 8));
                                                    gm_l34 = t297;
                                                    void * t298 = gm_l34;
                                                    gm_l35 = t298;
                                                    void * t299 = gm_l0;
                                                    void * t300 = (void *)(((uint8_t *)t299) + 440);
                                                    void * t301 = gm_l0;
                                                    void * t302 = GM_LD(void *, (((uint8_t *)t301) + 384));
                                                    void * t303 = gm_l35;
                                                    gm_t88rcucg1b7uk t304 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t303));
                                                    gm_t88rcucg1b7uk t305 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t300, t302, t304);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    gm_l36 = t305;
                                                    {
                                                        {
                                                            gm_t88rcucg1b7uk t306 = gm_l36;
                                                            gm_t88rcucg1b7uk t307 = gm_l31;
                                                            uint8_t t308 = (!gm_eq9m6mvtmgde(((uint8_t *)&t306), ((uint8_t *)&t307)));
                                                            if (!t308) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t309 = gm_l5;
                                                            gm_t88rcucg1b7uk t310 = gm_l36;
                                                            uint8_t t311 = gm_f_has_infer_3o82a0b(t309, GM_CONV(gm_csguankko4lmhd, t310));
                                                            uint8_t t312 = (uint8_t)!t311;
                                                            if (!t312) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t313 = gm_l0;
                                                            gm_t88rcucg1b7uk t314 = gm_l36;
                                                            gm_t88rcucg1b7uk t315 = gm_l31;
                                                            gm_f_coercion_steps_ibqvhta((void *)&gm_l83, (void *)NULL, cx, NULL, t313, t314, t315);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld196_1;
                                                            }
                                                            {
                                                                {
                                                                    uint8_t t316 = (uint8_t)((((uint8_t *)&gm_l83))[16] != 0);
                                                                    if (t316) {
                                                                        goto gm_lb43;
                                                                    }
                                                                    gm_l82 = ((uint8_t)0);
                                                                    goto gm_lb42;
                                                                }
gm_lb43:;
                                                                {
                                                                    gm_l82 = ((uint8_t)1);
                                                                    goto gm_lb42;
                                                                }
gm_lb44:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 52, 59);
                                                            }
gm_lb42:;
                                                            uint8_t t317 = gm_l82;
                                                            if (!t317) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t318 = gm_l0;
                                                            void * t319 = gm_l35;
                                                            gm_t88rcucg1b7uk t320 = gm_l31;
                                                            void * t321 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t318, t319, t320);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld196_1;
                                                            }
                                                            gm_l35 = t321;
                                                            goto gm_lb40;
                                                        }
gm_lb41:;
                                                    }
gm_lb40:;
                                                    void * t322 = gm_l0;
                                                    void * t323 = gm_l6;
                                                    gm_t88rcucg1b7uk t324 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t323));
                                                    void * t325 = gm_l35;
                                                    gm_t88rcucg1b7uk t326 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t325));
                                                    void * t327 = gm_l35;
                                                    gm_tl874t2atnlh3 t328 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t327) + 72));
                                                    gm_b16_8 t329;
                                                    GM_ST(void *, (uint8_t *)&t329, (void *)(gm_smdscldu1a8hg));
                                                    GM_ST(uintptr_t, (uint8_t *)&t329 + 8, (uintptr_t)(41));
                                                    gm_t88rcucg1b7uk t330 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t322, t324, t326, t328, t329);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    void * t331 = (void *)((uint8_t *)&F.l29);
                                                    void * t332 = gm_l35;
                                                    gm_b0_1 t333 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t331, &(*(gm_tu9od693vb52r *)((uint8_t *)t332)));
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    void * t334 = (void *)((uint8_t *)&F.l30);
                                                    void * t335 = gm_l35;
                                                    gm_t88rcucg1b7uk t336 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t335));
                                                    gm_b0_1 t337 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t334, t336);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    goto gm_lb38;
                                                }
gm_lb39:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 49, 9);
                                            }
gm_lb38:;
                                        }
gm_lb37:;
                                        uint64_t t338 = gm_l33;
                                        uint64_t t339 = (uint64_t)((uint64_t)t338 + (uint64_t)((uint64_t)1ULL));
                                        gm_l33 = t339;
                                    }
                                }
gm_lb35:;
                            }
                            {
                                void * t340 = gm_l5;
                                gm_b16_8 t341 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
                                gm_b16_8 t342 = GM_LD(gm_b16_8, ((uint8_t *)&t341));
                                gm_t88rcucg1b7uk t343 = gm_f_tuple_l3i6trt((void *)NULL, cx, NULL, t340, t342);
                                if (gm_unw.kind) {
                                    goto gm_ld196_1;
                                }
                                gm_b16_8 t344 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                                void * t345 = gm_l2;
                                gm_tl874t2atnlh3 t346 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t345) + 80));
                                gm_t2utdmquh0c0o t347;
                                memset(&t347, 0, sizeof t347);
                                GM_ST(uint8_t, ((uint8_t *)&t347 + 0), ((uint8_t)36ULL));
                                GM_ST(gm_b16_8, ((uint8_t *)&t347 + 8), t344);
                                void * t348 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t343, &t347, t346);
                                if (gm_unw.kind) {
                                    goto gm_ld196_1;
                                }
                                gm_l73 = t348;
                            }
                        }
                        {
                            void * t350 = (void *)((uint8_t *)&F.l20);
                            gm_f_deinit_pal9hnf(t350);
                        }
                        goto gm_ls351;
gm_ld196_1:;
                        {
                            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                            void * t353 = (void *)((uint8_t *)&F.l20);
                            gm_f_deinit_pal9hnf(t353);
                            gm_unw = gm_saved;
                        }
                        goto gm_ll190;
gm_ls351:;
gm_lb17:;
                    }
                    {
                        void * t354 = gm_l73;
                        gm_l37 = t354;
                        goto gm_lb15;
                    }
                }
                goto gm_ls355;
gm_ll190:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741839) {
                gm_unw.kind = GM_NONE; goto gm_lb16; }
                goto gm_ll189;
gm_ls355:;
gm_lb16:;
            }
            {
                void * t356 = gm_l0;
                void * t357 = gm_l2;
                gm_tkn42u7na3t81 t358;
                memset(&t358, 0, sizeof t358);
                void * t359 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t356, t357, t358);
                if (gm_unw.kind) {
                    goto gm_ll189;
                }
                gm_l37 = t359;
            }
        }
        goto gm_ls360;
gm_ll189:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741838) {
        gm_unw.kind = GM_NONE; goto gm_lb15; }
        goto gm_lad;
gm_ls360:;
gm_lb15:;
    }
    {
        void * t361 = gm_l37;
        gm_l37 = t361;
        {
            {
                void * t362 = gm_l0;
                void * t363 = gm_l37;
                void * t364 = gm_f_using_slice_792h6nm((void *)NULL, cx, NULL, t362, t363);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l84 = t364;
                uint8_t t365 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l84)) != 0);
                if (!t365) {
                    goto gm_lb46;
                }
                void * t366 = GM_LD(void *, ((uint8_t *)&gm_l84));
                gm_l38 = t366;
                void * t367 = gm_l38;
                gm_l37 = t367;
                goto gm_lb45;
            }
gm_lb46:;
            void * t368 = gm_l0;
            void * t369 = gm_l37;
            gm_th2lqbo77pvsc t370;
            memset(&t370, 0, sizeof t370);
            gm_b0_1 t371 = gm_f_note_embedded_read_65rhfav((void *)NULL, cx, NULL, t368, t369, &t370);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
gm_lb45:;
        void * t372 = gm_l0;
        void * t373 = (void *)(((uint8_t *)t372) + 440);
        void * t374 = gm_l0;
        void * t375 = GM_LD(void *, (((uint8_t *)t374) + 384));
        void * t376 = gm_l37;
        gm_t88rcucg1b7uk t377 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t376));
        gm_t88rcucg1b7uk t378 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t373, t375, t377);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l39 = t378;
        {
            {
                void * t379 = gm_l0;
                void * t380 = GM_LD(void *, (((uint8_t *)t379) + 384));
                gm_t88rcucg1b7uk t381 = gm_l39;
                gm_thetuhtouve7f t382 = gm_f_range_of_dmmo768((void *)NULL, cx, NULL, t380, t381);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l85 = t382;
                uint8_t t383 = (uint8_t)((((uint8_t *)&gm_l85))[8] != 0);
                if (!t383) {
                    goto gm_lb48;
                }
                gm_tbngattl1fo51 t384 = GM_LD(gm_tbngattl1fo51, ((uint8_t *)&gm_l85));
                gm_l40 = t384;
                void * t385 = gm_l0;
                void * t386 = gm_l6;
                gm_t88rcucg1b7uk t387 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t386));
                gm_t88rcucg1b7uk t388 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                gm_tl874t2atnlh3 t389 = gm_l4;
                gm_b16_8 t390;
                GM_ST(void *, (uint8_t *)&t390, (void *)(gm_sg8s3e7n1hsck));
                GM_ST(uintptr_t, (uint8_t *)&t390 + 8, (uintptr_t)(33));
                gm_t88rcucg1b7uk t391 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t385, t387, t388, t389, t390);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t392 = gm_l0;
                gm_t88rcucg1b7uk t393 = gm_l39;
                gm_tl874t2atnlh3 t394 = gm_l4;
                uint32_t t395 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t392, t393, t394);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l41 = t395;
                {
                    gm_trqfvmjtt4sij t396;
                    gm_f_list_ir0h3tc_2((void *)&t396, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l42 = t396;
                }
                {
                    void * t397 = (void *)((uint8_t *)&F.l42);
                    uint32_t t398 = gm_l41;
                    void * t399 = gm_l37;
                    gm_ttggq7ng4kp3p t400;
                    GM_ST(uint32_t, (uint8_t *)&t400 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t400 + 0), t398);
                    GM_ST(void *, ((uint8_t *)&t400 + 8), t399);
                    gm_trcmmd12cefb1 t401;
                    GM_ST(uint8_t, (uint8_t *)&t401 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t401 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t401 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t401 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t401 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t401 + 8), t400);
                    gm_b0_1 t402 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t397, &t401);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    gm_t88rcucg1b7uk t403 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                    gm_t88rcucg1b7uk t404 = gm_l39;
                    uint32_t t405 = gm_l41;
                    gm_tl874t2atnlh3 t406 = gm_l4;
                    gm_t2utdmquh0c0o t407;
                    memset(&t407, 0, sizeof t407);
                    GM_ST(uint8_t, ((uint8_t *)&t407 + 0), ((uint8_t)15ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t407 + 8), t405);
                    void * t408 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t404, &t407, t406);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tbl8il92l97ut t409;
                    GM_ST(uint32_t, (uint8_t *)&t409 + 12, 0);
                    GM_ST(void *, ((uint8_t *)&t409 + 0), t408);
                    GM_ST(uint32_t, ((uint8_t *)&t409 + 8), ((uint32_t)0ULL));
                    gm_tl874t2atnlh3 t410 = gm_l4;
                    gm_t2utdmquh0c0o t411;
                    memset(&t411, 0, sizeof t411);
                    GM_ST(uint8_t, ((uint8_t *)&t411 + 0), ((uint8_t)19ULL));
                    GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t411 + 8), t409);
                    void * t412 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t403, &t411, t410);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l43 = t412;
                }
                {
                    gm_t88rcucg1b7uk t413 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                    gm_t88rcucg1b7uk t414 = gm_l39;
                    uint32_t t415 = gm_l41;
                    gm_tl874t2atnlh3 t416 = gm_l4;
                    gm_t2utdmquh0c0o t417;
                    memset(&t417, 0, sizeof t417);
                    GM_ST(uint8_t, ((uint8_t *)&t417 + 0), ((uint8_t)15ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t417 + 8), t415);
                    void * t418 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t414, &t417, t416);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tbl8il92l97ut t419;
                    GM_ST(uint32_t, (uint8_t *)&t419 + 12, 0);
                    GM_ST(void *, ((uint8_t *)&t419 + 0), t418);
                    GM_ST(uint32_t, ((uint8_t *)&t419 + 8), ((uint32_t)1ULL));
                    gm_tl874t2atnlh3 t420 = gm_l4;
                    gm_t2utdmquh0c0o t421;
                    memset(&t421, 0, sizeof t421);
                    GM_ST(uint8_t, ((uint8_t *)&t421 + 0), ((uint8_t)19ULL));
                    GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t421 + 8), t419);
                    void * t422 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t413, &t421, t420);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l44 = t422;
                }
                void * t423 = gm_l0;
                void * t424 = gm_l6;
                gm_b16_8 t425 = GM_LD(gm_b16_8, ((uint8_t *)&F.l42));
                gm_b16_8 t426 = GM_LD(gm_b16_8, ((uint8_t *)&t425));
                void * t427 = gm_l43;
                void * t428 = gm_l44;
                gm_t88rcucg1b7uk t429 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                uint8_t t430 = GM_LD(uint8_t, ((uint8_t *)&gm_l40));
                uint8_t t431 = gm_l3;
                gm_tl874t2atnlh3 t432 = gm_l4;
                void * t433 = gm_f_range_test_tqcppmu((void *)NULL, cx, NULL, t423, t424, t426, t427, t428, t429, t430, t431, t432);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t433;
                goto gm_fret;
            }
gm_lb48:;
        }
gm_lb47:;
    }
    {
        void * t434 = gm_l6;
        gm_t88rcucg1b7uk t435 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t434));
        gm_l45 = t435;
        void * t436 = gm_l5;
        gm_t88rcucg1b7uk t437 = gm_l39;
        gm_f_kind_jcnt4hm((void *)&gm_l86, t436, GM_CONV(gm_csguankko4lmhd, t437));
        {
            {
                uint8_t t438 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t439 = (uint8_t)(t438 == ((uint8_t)11ULL));
                if (!t439) {
                    goto gm_lb50;
                }
                gm_t88rcucg1b7uk t440 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l86) + 8) + 8));
                gm_l46 = t440;
                gm_t88rcucg1b7uk t441 = gm_l46;
                gm_l45 = t441;
                goto gm_lb49;
            }
gm_lb50:;
            {
                uint8_t t442 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t443 = (uint8_t)(t442 == ((uint8_t)20ULL));
                if (!t443) {
                    goto gm_lb51;
                }
                gm_t88rcucg1b7uk t444 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l86) + 8) + 4));
                gm_l47 = t444;
                gm_t88rcucg1b7uk t445 = gm_l47;
                gm_l45 = t445;
                goto gm_lb49;
            }
gm_lb51:;
            {
                uint8_t t446 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t447 = (uint8_t)(t446 == ((uint8_t)10ULL));
                if (!t447) {
                    goto gm_lb52;
                }
                gm_t88rcucg1b7uk t448 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l86) + 8) + 4));
                gm_l48 = t448;
                gm_t88rcucg1b7uk t449 = gm_l48;
                gm_l45 = t449;
                goto gm_lb49;
            }
gm_lb52:;
            {
                uint8_t t450 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t451 = (uint8_t)(t450 == ((uint8_t)12ULL));
                if (!t451) {
                    goto gm_lb53;
                }
                gm_b16_8 t452 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l86) + 8));
                gm_l49 = t452;
                uint64_t t453 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                uint8_t t454 = (t453 > ((uint64_t)0ULL));
                if (t454) {
                    void * t455 = GM_LD(void *, ((uint8_t *)&gm_l49));
                    uint64_t t456 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                    gm_t88rcucg1b7uk t457 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t455) + (uintptr_t)((uint64_t)0ULL) * 4));
                    gm_l45 = t457;
                }
                goto gm_lb49;
            }
gm_lb53:;
            {
                uint8_t t458 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t459 = (uint8_t)(t458 == ((uint8_t)27ULL));
                if (!t459) {
                    goto gm_lb54;
                }
                void * t460 = gm_l0;
                void * t461 = GM_LD(void *, (((uint8_t *)t460) + 384));
                gm_tl874t2atnlh3 t462 = gm_l4;
                void * t463 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t461, t462);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t463;
                goto gm_fret;
            }
gm_lb54:;
            {
                void * t464 = gm_l0;
                void * t465 = gm_l2;
                gm_tl874t2atnlh3 t466 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t465) + 80));
                void * t467 = gm_l0;
                gm_t88rcucg1b7uk t468 = gm_l39;
                gm_b16_8 t469 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t467, t468);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t470;
                GM_ST(gm_b16_8, ((uint8_t *)&t470 + 0), t469);
                gm_b16_8 t471 = gm_f_format_vc9g56o((void *)NULL, cx, NULL, t470);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t472 = GM_LD(gm_b16_8, ((uint8_t *)&t471));
                gm_b0_1 t473 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t464, t466, t472);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t474 = gm_l0;
                void * t475 = GM_LD(void *, (((uint8_t *)t474) + 384));
                gm_tl874t2atnlh3 t476 = gm_l4;
                void * t477 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t475, t476);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t477;
                goto gm_fret;
            }
gm_lb55:;
            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 74, 5);
        }
gm_lb49:;
    }
    {
        {
            {
                void * t478 = gm_l5;
                gm_t88rcucg1b7uk t479 = gm_l39;
                gm_f_kind_jcnt4hm((void *)&gm_l87, t478, GM_CONV(gm_csguankko4lmhd, t479));
                uint8_t t480 = GM_LD(uint8_t, (((uint8_t *)&gm_l87) + 0));
                uint8_t t481 = (uint8_t)(t480 == ((uint8_t)12ULL));
                if (!t481) {
                    goto gm_lb57;
                }
                gm_b16_8 t482 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l87) + 8));
                gm_l50 = t482;
                uint64_t t483 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                uint8_t t484 = (t483 > ((uint64_t)0ULL));
                if (!t484) {
                    goto gm_lb57;
                }
                uint8_t t485 = gm_l17;
                uint8_t t486 = (uint8_t)!t485;
                if (!t486) {
                    goto gm_lb57;
                }
                void * t487 = gm_l0;
                gm_b16_8 t488 = gm_l50;
                gm_tkn42u7na3t81 t489 = gm_f_tuple_elem_join_om8llaj((void *)NULL, cx, NULL, t487, t488);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l51 = t489;
                gm_l53 = ((uint64_t)1ULL);
                uint64_t t490 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                gm_l52 = t490;
                {
                    for (;;) {
                        uint64_t t491 = gm_l53;
                        uint64_t t492 = gm_l52;
                        uint8_t t493 = (t491 < t492);
                        if (!t493) {
                            goto gm_lb58;
                        }
                        {
                            {
                                {
                                    uint64_t t494 = gm_l53;
                                    gm_l54 = t494;
                                    {
                                        {
                                            {
                                                {
                                                    uint8_t t495 = (uint8_t)((((uint8_t *)&gm_l51))[4] != 0);
                                                    if (t495) {
                                                        goto gm_lb66;
                                                    }
                                                    gm_l88 = ((uint8_t)1);
                                                    goto gm_lb65;
                                                }
gm_lb66:;
                                                {
                                                    gm_l88 = ((uint8_t)0);
                                                    goto gm_lb65;
                                                }
gm_lb67:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 91, 16);
                                            }
gm_lb65:;
                                            uint8_t t496 = gm_l88;
                                            if (!t496) {
                                                goto gm_lb64;
                                            }
                                            void * t497 = gm_l0;
                                            void * t498 = (void *)(((uint8_t *)t497) + 440);
                                            void * t499 = gm_l5;
                                            gm_t88rcucg1b7uk t500 = gm_l45;
                                            void * t501 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                            uint64_t t502 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                            uint64_t t503 = gm_l54;
                                            gm_t88rcucg1b7uk t504 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t501) + (uintptr_t)t503 * 4));
                                            gm_t9qkh0rsooc8d t505 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t498, t499, t500, t504);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l90 = t505;
                                            {
                                                {
                                                    uint8_t t506 = (uint8_t)!((((uint8_t *)&gm_l90))[0] != 0);
                                                    if (t506) {
                                                        goto gm_lb69;
                                                    }
                                                    gm_l89 = ((uint8_t)1);
                                                    goto gm_lb68;
                                                }
gm_lb69:;
                                                {
                                                    gm_l89 = ((uint8_t)0);
                                                    goto gm_lb68;
                                                }
gm_lb70:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 91, 35);
                                            }
gm_lb68:;
                                            uint8_t t507 = gm_l89;
                                            if (!t507) {
                                                goto gm_lb64;
                                            }
                                            void * t508 = gm_l0;
                                            void * t509 = (void *)(((uint8_t *)t508) + 440);
                                            void * t510 = gm_l0;
                                            void * t511 = GM_LD(void *, (((uint8_t *)t510) + 384));
                                            gm_t88rcucg1b7uk t512 = gm_l45;
                                            gm_t88rcucg1b7uk t513 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t509, t511, t512);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l55 = t513;
                                            void * t514 = gm_l0;
                                            void * t515 = (void *)(((uint8_t *)t514) + 440);
                                            void * t516 = gm_l0;
                                            void * t517 = GM_LD(void *, (((uint8_t *)t516) + 384));
                                            void * t518 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                            uint64_t t519 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                            uint64_t t520 = gm_l54;
                                            gm_t88rcucg1b7uk t521 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t518) + (uintptr_t)t520 * 4));
                                            gm_t88rcucg1b7uk t522 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t515, t517, t521);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l56 = t522;
                                            void * t523 = gm_l0;
                                            void * t524 = gm_l2;
                                            gm_tl874t2atnlh3 t525 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t524) + 80));
                                            void * t526 = gm_l0;
                                            gm_t88rcucg1b7uk t527 = gm_l55;
                                            gm_b16_8 t528 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t526, t527);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t529 = gm_l0;
                                            gm_t88rcucg1b7uk t530 = gm_l56;
                                            gm_b16_8 t531 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t529, t530);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_t6j6smj7qoctu t532;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t532 + 0), t528);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t532 + 16), t531);
                                            gm_b16_8 t533 = gm_f_format_ftgbk9j((void *)NULL, cx, NULL, &t532);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t534 = GM_LD(gm_b16_8, ((uint8_t *)&t533));
                                            gm_b0_1 t535 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t523, t525, t534);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t536 = gm_l0;
                                            void * t537 = GM_LD(void *, (((uint8_t *)t536) + 384));
                                            gm_tl874t2atnlh3 t538 = gm_l4;
                                            void * t539 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t537, t538);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.ret = t539;
                                            goto gm_fret;
                                        }
gm_lb64:;
                                    }
gm_lb63:;
                                    goto gm_lb61;
                                }
gm_lb62:;
                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 90, 9);
                            }
gm_lb61:;
                        }
gm_lb60:;
                        uint64_t t540 = gm_l53;
                        uint64_t t541 = (uint64_t)((uint64_t)t540 + (uint64_t)((uint64_t)1ULL));
                        gm_l53 = t541;
                    }
                }
gm_lb58:;
                {
                    {
                        uint8_t t542 = (uint8_t)((((uint8_t *)&gm_l51))[4] != 0);
                        if (!t542) {
                            goto gm_lb72;
                        }
                        gm_t88rcucg1b7uk t543 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l51));
                        gm_l57 = t543;
                        gm_t88rcucg1b7uk t544 = gm_l57;
                        gm_l45 = t544;
                        void * t545 = gm_l0;
                        gm_t88rcucg1b7uk t546 = gm_l39;
                        gm_tl874t2atnlh3 t547 = gm_l4;
                        uint32_t t548 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t545, t546, t547);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l58 = t548;
                        {
                            gm_trqfvmjtt4sij t549;
                            gm_f_list_vp1djv1_2((void *)&t549, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l59 = t549;
                        }
                        {
                            gm_trqfvmjtt4sij t550;
                            gm_f_list_nof7vfj((void *)&t550, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l60 = t550;
                        }
                        gm_l62 = ((uint64_t)0ULL);
                        uint64_t t551 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                        gm_l61 = t551;
                        {
                            for (;;) {
                                uint64_t t552 = gm_l62;
                                uint64_t t553 = gm_l61;
                                uint8_t t554 = (t552 < t553);
                                if (!t554) {
                                    goto gm_lb73;
                                }
                                {
                                    {
                                        {
                                            uint64_t t555 = gm_l62;
                                            gm_l63 = t555;
                                            {
                                                void * t556 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                                uint64_t t557 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                uint64_t t558 = gm_l63;
                                                gm_t88rcucg1b7uk t559 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t556) + (uintptr_t)t558 * 4));
                                                gm_t88rcucg1b7uk t560 = gm_l39;
                                                uint32_t t561 = gm_l58;
                                                gm_tl874t2atnlh3 t562 = gm_l4;
                                                gm_t2utdmquh0c0o t563;
                                                memset(&t563, 0, sizeof t563);
                                                GM_ST(uint8_t, ((uint8_t *)&t563 + 0), ((uint8_t)15ULL));
                                                GM_ST(uint32_t, ((uint8_t *)&t563 + 8), t561);
                                                void * t564 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t560, &t563, t562);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint64_t t565 = gm_l63;
                                                if (!((uint64_t)(t565) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srclfnv05vuf0b8, 104, 76);
                                                uint32_t t566 = (uint32_t)t565;
                                                gm_tbl8il92l97ut t567;
                                                GM_ST(uint32_t, (uint8_t *)&t567 + 12, 0);
                                                GM_ST(void *, ((uint8_t *)&t567 + 0), t564);
                                                GM_ST(uint32_t, ((uint8_t *)&t567 + 8), t566);
                                                gm_tl874t2atnlh3 t568 = gm_l4;
                                                gm_t2utdmquh0c0o t569;
                                                memset(&t569, 0, sizeof t569);
                                                GM_ST(uint8_t, ((uint8_t *)&t569 + 0), ((uint8_t)19ULL));
                                                GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t569 + 8), t567);
                                                void * t570 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t559, &t569, t568);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l64 = t570;
                                            }
                                            {
                                                void * t571 = (void *)((uint8_t *)&F.l59);
                                                void * t572 = gm_l0;
                                                void * t573 = gm_l64;
                                                gm_t88rcucg1b7uk t574 = gm_l57;
                                                void * t575 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t572, t573, t574);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b0_1 t576 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t571, &(*(gm_tu9od693vb52r *)((uint8_t *)t575)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            void * t577 = (void *)((uint8_t *)&F.l60);
                                            gm_t88rcucg1b7uk t578 = gm_l57;
                                            gm_b0_1 t579 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t577, t578);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb76;
                                        }
gm_lb77:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 103, 13);
                                    }
gm_lb76:;
                                }
gm_lb75:;
                                uint64_t t580 = gm_l62;
                                uint64_t t581 = (uint64_t)((uint64_t)t580 + (uint64_t)((uint64_t)1ULL));
                                gm_l62 = t581;
                            }
                        }
gm_lb73:;
                        void * t582 = gm_l5;
                        gm_b16_8 t583 = GM_LD(gm_b16_8, ((uint8_t *)&F.l60));
                        gm_b16_8 t584 = GM_LD(gm_b16_8, ((uint8_t *)&t583));
                        gm_t88rcucg1b7uk t585 = gm_f_tuple_l3i6trt((void *)NULL, cx, NULL, t582, t584);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l65 = t585;
                        {
                            gm_trqfvmjtt4sij t586;
                            gm_f_list_ir0h3tc_2((void *)&t586, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l66 = t586;
                        }
                        {
                            void * t587 = (void *)((uint8_t *)&F.l66);
                            uint32_t t588 = gm_l58;
                            void * t589 = gm_l37;
                            gm_ttggq7ng4kp3p t590;
                            GM_ST(uint32_t, (uint8_t *)&t590 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t590 + 0), t588);
                            GM_ST(void *, ((uint8_t *)&t590 + 8), t589);
                            gm_trcmmd12cefb1 t591;
                            GM_ST(uint8_t, (uint8_t *)&t591 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t591 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t591 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t591 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t591 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t591 + 8), t590);
                            gm_b0_1 t592 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t587, &t591);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            gm_t88rcucg1b7uk t593 = gm_l65;
                            gm_b16_8 t594 = GM_LD(gm_b16_8, ((uint8_t *)&F.l59));
                            gm_tl874t2atnlh3 t595 = gm_l4;
                            gm_t2utdmquh0c0o t596;
                            memset(&t596, 0, sizeof t596);
                            GM_ST(uint8_t, ((uint8_t *)&t596 + 0), ((uint8_t)36ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&t596 + 8), t594);
                            void * t597 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t593, &t596, t595);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l67 = t597;
                        }
                        gm_t88rcucg1b7uk t598 = gm_l65;
                        gm_b16_8 t599 = GM_LD(gm_b16_8, ((uint8_t *)&F.l66));
                        void * t600 = gm_l67;
                        gm_tl874t2atnlh3 t601 = gm_l4;
                        void * t602 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t598, t599, t600, t601);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l37 = t602;
                        goto gm_lb71;
                    }
gm_lb72:;
                }
gm_lb71:;
                goto gm_lb56;
            }
gm_lb57:;
        }
gm_lb56:;
    }
    {
        void * t603 = gm_l0;
        void * t604 = (void *)(((uint8_t *)t603) + 440);
        void * t605 = gm_l0;
        void * t606 = GM_LD(void *, (((uint8_t *)t605) + 384));
        void * t607 = gm_l6;
        gm_t88rcucg1b7uk t608 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t607));
        gm_t88rcucg1b7uk t609 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t604, t606, t608);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l68 = t609;
        void * t610 = gm_l0;
        void * t611 = (void *)(((uint8_t *)t610) + 440);
        void * t612 = gm_l0;
        void * t613 = GM_LD(void *, (((uint8_t *)t612) + 384));
        gm_t88rcucg1b7uk t614 = gm_l45;
        gm_t88rcucg1b7uk t615 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t611, t613, t614);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l69 = t615;
        {
            {
                gm_t88rcucg1b7uk t616 = gm_l68;
                gm_t88rcucg1b7uk t617 = gm_l69;
                uint8_t t618 = (!gm_eq9m6mvtmgde(((uint8_t *)&t616), ((uint8_t *)&t617)));
                if (!t618) {
                    goto gm_lb79;
                }
                void * t619 = gm_l5;
                gm_t88rcucg1b7uk t620 = gm_l68;
                uint8_t t621 = gm_f_has_infer_3o82a0b(t619, GM_CONV(gm_csguankko4lmhd, t620));
                uint8_t t622 = (uint8_t)!t621;
                if (!t622) {
                    goto gm_lb79;
                }
                void * t623 = gm_l5;
                gm_t88rcucg1b7uk t624 = gm_l69;
                uint8_t t625 = gm_f_has_infer_3o82a0b(t623, GM_CONV(gm_csguankko4lmhd, t624));
                uint8_t t626 = (uint8_t)!t625;
                if (!t626) {
                    goto gm_lb79;
                }
                void * t627 = gm_l0;
                gm_t88rcucg1b7uk t628 = gm_l68;
                gm_t88rcucg1b7uk t629 = gm_l69;
                gm_f_coercion_steps_ibqvhta((void *)&gm_l92, (void *)NULL, cx, NULL, t627, t628, t629);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    {
                        uint8_t t630 = (uint8_t)((((uint8_t *)&gm_l92))[16] != 0);
                        if (t630) {
                            goto gm_lb81;
                        }
                        gm_l91 = ((uint8_t)0);
                        goto gm_lb80;
                    }
gm_lb81:;
                    {
                        gm_l91 = ((uint8_t)1);
                        goto gm_lb80;
                    }
gm_lb82:;
                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 119, 77);
                }
gm_lb80:;
                uint8_t t631 = gm_l91;
                if (!t631) {
                    goto gm_lb79;
                }
                void * t632 = gm_l0;
                void * t633 = gm_l6;
                gm_t88rcucg1b7uk t634 = gm_l69;
                void * t635 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t632, t633, t634);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t635;
                goto gm_lb78;
            }
gm_lb79:;
        }
gm_lb78:;
        void * t636 = gm_l0;
        void * t637 = gm_l6;
        gm_t88rcucg1b7uk t638 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t637));
        gm_t88rcucg1b7uk t639 = gm_l45;
        gm_tl874t2atnlh3 t640 = gm_l4;
        gm_b16_8 t641;
        GM_ST(void *, (uint8_t *)&t641, (void *)(gm_sa4nk3mrdf2d0));
        GM_ST(uintptr_t, (uint8_t *)&t641 + 8, (uintptr_t)(35));
        gm_t88rcucg1b7uk t642 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t636, t638, t639, t640, t641);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t643 = gm_l0;
        void * t644 = (void *)(((uint8_t *)t643) + 440);
        void * t645 = gm_l0;
        void * t646 = GM_LD(void *, (((uint8_t *)t645) + 384));
        gm_t88rcucg1b7uk t647 = gm_l45;
        gm_t88rcucg1b7uk t648 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t644, t646, t647);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l70 = t648;
    }
    {
        {
            {
                void * t649 = gm_l5;
                gm_t88rcucg1b7uk t650 = gm_l70;
                uint8_t t651 = gm_f_has_infer_3o82a0b(t649, GM_CONV(gm_csguankko4lmhd, t650));
                uint8_t t652 = (uint8_t)!t651;
                if (!t652) {
                    goto gm_lb84;
                }
                void * t653 = gm_l5;
                gm_t88rcucg1b7uk t654 = gm_l70;
                uint8_t t655 = gm_f_is_error_8k27gd1(t653, GM_CONV(gm_csguankko4lmhd, t654));
                uint8_t t656 = (uint8_t)!t655;
                if (!t656) {
                    goto gm_lb84;
                }
                void * t657 = gm_l0;
                gm_t88rcucg1b7uk t658 = gm_l70;
                uint8_t t659 = gm_f_eq_allowed_d841u9b((void *)NULL, cx, NULL, t657, t658);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t660 = (uint8_t)!t659;
                if (!t660) {
                    goto gm_lb84;
                }
                void * t661 = gm_l0;
                gm_tl874t2atnlh3 t662 = gm_l4;
                void * t663 = gm_l0;
                gm_t88rcucg1b7uk t664 = gm_l70;
                gm_b16_8 t665 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t663, t664);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t666;
                GM_ST(gm_b16_8, ((uint8_t *)&t666 + 0), t665);
                gm_b16_8 t667 = gm_f_format_2bpp75h((void *)NULL, cx, NULL, t666);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t668 = GM_LD(gm_b16_8, ((uint8_t *)&t667));
                gm_b0_1 t669 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t661, t662, t668);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb83;
            }
gm_lb84:;
        }
gm_lb83:;
        void * t670 = gm_l5;
        gm_t88rcucg1b7uk t671 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t670);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t672 = gm_l6;
        void * t673 = gm_l37;
        uint8_t t674 = gm_l3;
        gm_tlcl4u558l6p5 t675;
        GM_ST(uint8_t, (uint8_t *)&t675 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t675 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t675 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t675 + 0), t672);
        GM_ST(void *, ((uint8_t *)&t675 + 8), t673);
        GM_ST(uint8_t, ((uint8_t *)&t675 + 16), t674);
        gm_tl874t2atnlh3 t676 = gm_l4;
        gm_t2utdmquh0c0o t677;
        memset(&t677, 0, sizeof t677);
        GM_ST(uint8_t, ((uint8_t *)&t677 + 0), ((uint8_t)46ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t677 + 8), t675);
        void * t678 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t671, &t677, t676);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t678;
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
__attribute__((aligned(4))) void * gm_f_in_expr_su8ofmp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint8_t a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_in_expr_su8ofmp F;
    void * gm_l0; /* cx */
    void * gm_l1; /* checked */
    void * gm_l2; /* container */
    uint8_t gm_l3; /* negated */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    void * gm_l6; /* elem */
    gm_ts6oqppjh0ba3 gm_l7; /* op */
    void * gm_l8; /* lhs */
    void * gm_l9; /* rhs */
    void * gm_l10; /* lo */
    void * gm_l11; /* hi */
    gm_t88rcucg1b7uk gm_l12; /* ty */
    gm_b16_8 gm_l13; /* elems */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint8_t gm_l17; /* inline */
    gm_b16_8 gm_l18; /* elems */
    gm_b16_8 gm_l19; /* elems */
    gm_t88rcucg1b7uk gm_l21; /* et */
    uint8_t gm_l22; /* wraps */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* i */
    void * gm_l26; /* v */
    gm_t88rcucg1b7uk gm_l27; /* vt */
    gm_t88rcucg1b7uk gm_l28; /* joined */
    gm_t88rcucg1b7uk gm_l31; /* jr */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    void * gm_l34; /* v */
    void * gm_l35; /* m */
    gm_t88rcucg1b7uk gm_l36; /* mt */
    void * gm_l37; /* c */
    void * gm_l38; /* s */
    gm_t88rcucg1b7uk gm_l39; /* ct */
    gm_tbngattl1fo51 gm_l40; /* r */
    uint32_t gm_l41; /* t */
    void * gm_l43; /* lo */
    void * gm_l44; /* hi */
    gm_t88rcucg1b7uk gm_l45; /* item */
    gm_t88rcucg1b7uk gm_l46; /* e */
    gm_t88rcucg1b7uk gm_l47; /* e */
    gm_t88rcucg1b7uk gm_l48; /* e */
    gm_b16_8 gm_l49; /* es */
    gm_b16_8 gm_l50; /* es */
    gm_tkn42u7na3t81 gm_l51; /* joined */
    uint64_t gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint64_t gm_l54; /* k */
    gm_t88rcucg1b7uk gm_l55; /* a */
    gm_t88rcucg1b7uk gm_l56; /* b */
    gm_t88rcucg1b7uk gm_l57; /* j */
    uint32_t gm_l58; /* t */
    uint64_t gm_l61; /* <tmp> */
    uint64_t gm_l62; /* <tmp> */
    uint64_t gm_l63; /* k */
    void * gm_l64; /* field */
    gm_t88rcucg1b7uk gm_l65; /* jt */
    void * gm_l67; /* agg */
    gm_t88rcucg1b7uk gm_l68; /* rt */
    gm_t88rcucg1b7uk gm_l69; /* ri */
    gm_t88rcucg1b7uk gm_l70; /* et */
    GM_STACK_CHECK(&F, 5720u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l71;
    gm_tvsta7bc9agmp gm_l72;
    void * gm_l73;
    uint8_t gm_l74;
    uint8_t gm_l75;
    gm_tlehlk3mrhb8h gm_l76;
    uint8_t gm_l77;
    uint8_t gm_l78;
    gm_tlehlk3mrhb8h gm_l79;
    uint8_t gm_l80;
    gm_th2lqbo77pvsc gm_l81;
    uint8_t gm_l82;
    gm_th2lqbo77pvsc gm_l83;
    void * gm_l84;
    gm_thetuhtouve7f gm_l85;
    gm_tlehlk3mrhb8h gm_l86;
    gm_tlehlk3mrhb8h gm_l87;
    uint8_t gm_l88;
    uint8_t gm_l89;
    gm_t9qkh0rsooc8d gm_l90;
    uint8_t gm_l91;
    gm_th2lqbo77pvsc gm_l92;
    {
        void * t86 = gm_l0;
        void * t87 = GM_LD(void *, (((uint8_t *)t86) + 384));
        void * t88 = (void *)(((uint8_t *)t87) + 8);
        gm_l5 = t88;
        void * t89 = gm_l1;
        gm_l6 = t89;
        {
            {
                void * t90 = gm_l2;
                uint8_t t91 = GM_LD(uint8_t, ((((uint8_t *)t90) + 8) + 0));
                uint8_t t92 = (uint8_t)(t91 == ((uint8_t)13ULL));
                if (!t92) {
                    goto gm_lb2;
                }
                gm_ts6oqppjh0ba3 t93 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t90) + 8) + 8));
                gm_l7 = t93;
                void * t94 = GM_LD(void *, (((((uint8_t *)t90) + 8) + 8) + 8));
                gm_l8 = t94;
                void * t95 = GM_LD(void *, (((((uint8_t *)t90) + 8) + 8) + 16));
                gm_l9 = t95;
                gm_ts6oqppjh0ba3 t96 = gm_l7;
                gm_ts6oqppjh0ba3 t97;
                GM_ST(uint8_t, (uint8_t *)&t97 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)10ULL));
                gm_ts6oqppjh0ba3 t98;
                GM_ST(uint8_t, (uint8_t *)&t98 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)11ULL));
                gm_t9ldr1q5hn9fq t99;
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t99 + 0), t97);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t99 + 2), t98);
                uint8_t t100 = 0;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t99) + 0, ((uint8_t *)&t96))) t100 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t99) + 2, ((uint8_t *)&t96))) t100 = 1;
                uint8_t t101 = (uint8_t)(t100);
                if (!t101) {
                    goto gm_lb2;
                }
                void * t102 = gm_l0;
                void * t103 = gm_l8;
                void * t104 = gm_l6;
                gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t104));
                gm_tkn42u7na3t81 t106;
                GM_ST(uint8_t, (uint8_t *)&t106 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t106 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t106), t105);
                ((uint8_t *)&t106)[4] = 1;
                void * t107 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t102, t103, t106);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t107;
                void * t108 = gm_l0;
                void * t109 = gm_l9;
                void * t110 = gm_l6;
                gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t110));
                gm_tkn42u7na3t81 t112;
                GM_ST(uint8_t, (uint8_t *)&t112 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t112 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t112), t111);
                ((uint8_t *)&t112)[4] = 1;
                void * t113 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t108, t109, t112);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t113;
                void * t114 = gm_l0;
                void * t115 = gm_l6;
                gm_t88rcucg1b7uk t116 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t115));
                void * t117 = gm_l10;
                gm_t88rcucg1b7uk t118 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t117));
                gm_tl874t2atnlh3 t119 = gm_l4;
                gm_b16_8 t120;
                GM_ST(void *, (uint8_t *)&t120, (void *)(gm_su22guvkav5b5));
                GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(20));
                gm_t88rcucg1b7uk t121 = gm_f_unify_operands_5sp7j1j_sso7d0d((void *)NULL, cx, NULL, t114, t116, t118, t119, t120);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l12 = t121;
                void * t122 = gm_l0;
                gm_t88rcucg1b7uk t123 = gm_l12;
                void * t124 = gm_l11;
                gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t124));
                gm_tl874t2atnlh3 t126 = gm_l4;
                gm_b16_8 t127;
                GM_ST(void *, (uint8_t *)&t127, (void *)(gm_su22guvkav5b5));
                GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(20));
                gm_t88rcucg1b7uk t128 = gm_f_unify_operands_5sp7j1j_sso7d0d((void *)NULL, cx, NULL, t122, t123, t125, t126, t127);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t129 = gm_l0;
                void * t130 = (void *)(((uint8_t *)t129) + 536);
                gm_t88rcucg1b7uk t131 = gm_l12;
                gm_tl874t2atnlh3 t132 = gm_l4;
                gm_t2i8ne5ibd7v4 t133;
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t133 + 0), t131);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t133 + 4), t132);
                gm_tpm220j5qhjke t134;
                GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t134 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t134 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t134 + 40, 0);
                GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t2i8ne5ibd7v4, ((uint8_t *)&t134 + 8), t133);
                gm_b0_1 t135 = gm_f_push_7koe9lk_sso7d0d((void *)NULL, cx, NULL, t130, &t134);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t136 = gm_l0;
                void * t137 = gm_l6;
                gm_b16_8 t138 = gm_f_empty_slice_vj3ckdj_2();
                gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&t138));
                void * t140 = gm_l10;
                void * t141 = gm_l11;
                gm_t88rcucg1b7uk t142 = gm_l12;
                gm_ts6oqppjh0ba3 t143 = gm_l7;
                uint8_t t144 = GM_LD(uint8_t, (((uint8_t *)&t143) + 0));
                uint8_t t145 = (uint8_t)((t144 == ((uint8_t)11ULL)));
                uint8_t t146 = gm_l3;
                gm_tl874t2atnlh3 t147 = gm_l4;
                gm_ts6oqppjh0ba3 t148;
                GM_ST(uint8_t, (uint8_t *)&t148 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)11ULL));
                void * t149 = gm_f_range_test_tqcppmu_sso7d0d((void *)NULL, cx, NULL, t136, t137, t139, t140, t141, t142, t145, t146, t147);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t149;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                void * t150 = gm_l2;
                uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t150) + 8) + 0));
                uint8_t t152 = (uint8_t)(t151 == ((uint8_t)10ULL));
                if (!t152) {
                    goto gm_lb4;
                }
                gm_b16_8 t153 = GM_LD(gm_b16_8, ((((uint8_t *)t150) + 8) + 8));
                gm_l13 = t153;
                gm_b16_8 t154 = gm_l13;
                gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&t154));
                uint8_t t156 = gm_f_has_spread_bndtpd6(t155);
                uint8_t t157 = (uint8_t)!t156;
                if (!t157) {
                    goto gm_lb4;
                }
                gm_l15 = ((uint64_t)0ULL);
                uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                gm_l14 = t158;
                {
                    for (;;) {
                        uint64_t t159 = gm_l15;
                        uint64_t t160 = gm_l14;
                        uint8_t t161 = (t159 < t160);
                        if (!t161) {
                            goto gm_lb5;
                        }
                        {
                            {
                                {
                                    uint64_t t162 = gm_l15;
                                    gm_l16 = t162;
                                    void * t163 = gm_l0;
                                    void * t164 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t166 = gm_l16;
                                    void * t167 = (void *)((((uint8_t *)t164) + (uintptr_t)t166 * 144) + 40);
                                    void * t168 = gm_l6;
                                    gm_t88rcucg1b7uk t169 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t168));
                                    gm_f_is_pattern_operand_p51tban_sso7d0d((void *)&gm_l72, (void *)NULL, cx, NULL, t163, t167, t169);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    {
                                        {
                                            uint8_t t170 = (uint8_t)((((uint8_t *)&gm_l72))[64] != 0);
                                            if (t170) {
                                                goto gm_lb11;
                                            }
                                            gm_l71 = ((uint8_t)0);
                                            goto gm_lb10;
                                        }
gm_lb11:;
                                        {
                                            gm_l71 = ((uint8_t)1);
                                            goto gm_lb10;
                                        }
gm_lb12:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 21, 16);
                                    }
gm_lb10:;
                                    uint8_t t171 = gm_l71;
                                    if (t171) {
                                        void * t172 = gm_l0;
                                        void * t173 = gm_l6;
                                        gm_b16_8 t174 = gm_l13;
                                        gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&t174));
                                        uint8_t t176 = gm_l3;
                                        gm_tl874t2atnlh3 t177 = gm_l4;
                                        void * t178 = gm_f_in_patterns_mi6p7hb_sso7d0d((void *)NULL, cx, NULL, t172, t173, t175, t176, t177);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t178;
                                        goto gm_fret;
                                    }
                                    goto gm_lb8;
                                }
gm_lb9:;
                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 20, 9);
                            }
gm_lb8:;
                        }
gm_lb7:;
                        uint64_t t179 = gm_l15;
                        uint64_t t180 = (uint64_t)((uint64_t)t179 + (uint64_t)((uint64_t)1ULL));
                        gm_l15 = t180;
                    }
                }
gm_lb5:;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
        gm_l17 = ((uint8_t)0);
        {
            {
                void * t181 = gm_l2;
                uint8_t t182 = GM_LD(uint8_t, ((((uint8_t *)t181) + 8) + 0));
                uint8_t t183 = (uint8_t)(t182 == ((uint8_t)10ULL));
                if (!t183) {
                    goto gm_lb14;
                }
                gm_b16_8 t184 = GM_LD(gm_b16_8, ((((uint8_t *)t181) + 8) + 8));
                gm_l18 = t184;
                gm_b16_8 t185 = gm_l18;
                gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)&t185));
                uint8_t t187 = gm_f_has_spread_bndtpd6(t186);
                uint8_t t188 = (uint8_t)!t187;
                if (!t188) {
                    goto gm_lb14;
                }
                gm_l17 = ((uint8_t)1);
                goto gm_lb13;
            }
gm_lb14:;
        }
gm_lb13:;
    }
    {
        {
            {
                {
                    {
                        uint8_t t191 = gm_l17;
                        if (!t191) {
                            goto gm_lb16;
                        }
                        void * t192 = gm_l2;
                        uint8_t t193 = GM_LD(uint8_t, ((((uint8_t *)t192) + 8) + 0));
                        uint8_t t194 = (uint8_t)(t193 == ((uint8_t)10ULL));
                        if (!t194) {
                            goto gm_lb16;
                        }
                        gm_b16_8 t195 = GM_LD(gm_b16_8, ((((uint8_t *)t192) + 8) + 8));
                        gm_l19 = t195;
                        {
                            {
                                gm_trqfvmjtt4sij t197;
                                gm_f_list_s1kpkpr_sso7d0d((void *)&t197, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll190;
                                }
                                F.l20 = t197;
                                void * t198 = gm_l0;
                                void * t199 = (void *)(((uint8_t *)t198) + 440);
                                void * t200 = gm_l0;
                                void * t201 = GM_LD(void *, (((uint8_t *)t200) + 384));
                                void * t202 = gm_l6;
                                gm_t88rcucg1b7uk t203 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t202));
                                gm_t88rcucg1b7uk t204 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t199, t201, t203);
                                if (gm_unw.kind) {
                                    goto gm_ld196_1;
                                }
                                gm_l21 = t204;
                                void * t205 = gm_l5;
                                gm_t88rcucg1b7uk t206 = gm_l21;
                                gm_f_kind_jcnt4hm((void *)&gm_l76, t205, GM_CONV(gm_csguankko4lmhd, t206));
                                {
                                    {
                                        uint8_t t207 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                                        uint8_t t208 = (uint8_t)(t207 == ((uint8_t)13ULL));
                                        if (!t208) {
                                            goto gm_lb19;
                                        }
                                        gm_l75 = ((uint8_t)1);
                                        goto gm_lb18;
                                    }
gm_lb19:;
                                    {
                                        uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                                        uint8_t t210 = (uint8_t)(t209 == ((uint8_t)14ULL));
                                        if (!t210) {
                                            goto gm_lb20;
                                        }
                                        gm_l75 = ((uint8_t)1);
                                        goto gm_lb18;
                                    }
gm_lb20:;
                                    {
                                        gm_l75 = ((uint8_t)0);
                                        goto gm_lb18;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 34, 18);
                                }
gm_lb18:;
                                uint8_t t211 = gm_l75;
                                if (t211) {
                                    void * t212 = gm_l5;
                                    gm_t88rcucg1b7uk t213 = gm_l21;
                                    uint8_t t214 = gm_f_has_infer_3o82a0b(t212, GM_CONV(gm_csguankko4lmhd, t213));
                                    uint8_t t215 = (uint8_t)!t214;
                                    gm_l74 = t215;
                                } else {
                                    gm_l74 = ((uint8_t)0);
                                }
                                uint8_t t216 = gm_l74;
                                gm_l22 = t216;
                                gm_l24 = ((uint64_t)0ULL);
                                uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                gm_l23 = t217;
                                {
                                    for (;;) {
                                        uint64_t t218 = gm_l24;
                                        uint64_t t219 = gm_l23;
                                        uint8_t t220 = (t218 < t219);
                                        if (!t220) {
                                            goto gm_lb22;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t221 = gm_l24;
                                                    gm_l25 = t221;
                                                    void * t222 = gm_l0;
                                                    void * t223 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                                    uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                                    uint64_t t225 = gm_l25;
                                                    void * t226 = (void *)((((uint8_t *)t223) + (uintptr_t)t225 * 144) + 40);
                                                    gm_t88rcucg1b7uk t227 = gm_l21;
                                                    gm_b0_1 t228 = gm_f_note_qualified_member_440fm4s_sso7d0d((void *)NULL, cx, NULL, t222, t226, t227);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    void * t229 = gm_l0;
                                                    void * t230 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                                    uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                                    uint64_t t232 = gm_l25;
                                                    void * t233 = (void *)((((uint8_t *)t230) + (uintptr_t)t232 * 144) + 40);
                                                    void * t234 = gm_l6;
                                                    gm_t88rcucg1b7uk t235 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t234));
                                                    gm_tkn42u7na3t81 t236;
                                                    GM_ST(uint8_t, (uint8_t *)&t236 + 5, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t236 + 6, 0);
                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t236), t235);
                                                    ((uint8_t *)&t236)[4] = 1;
                                                    void * t237 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t229, t233, t236);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    gm_l26 = t237;
                                                    void * t238 = gm_l0;
                                                    void * t239 = (void *)(((uint8_t *)t238) + 440);
                                                    void * t240 = gm_l0;
                                                    void * t241 = GM_LD(void *, (((uint8_t *)t240) + 384));
                                                    void * t242 = gm_l26;
                                                    gm_t88rcucg1b7uk t243 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t242));
                                                    gm_t88rcucg1b7uk t244 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t239, t241, t243);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    gm_l27 = t244;
                                                    {
                                                        {
                                                            uint8_t t245 = gm_l22;
                                                            if (!t245) {
                                                                goto gm_lb28;
                                                            }
                                                            gm_t88rcucg1b7uk t246 = gm_l27;
                                                            gm_t88rcucg1b7uk t247 = gm_l21;
                                                            uint8_t t248 = (!gm_eq9m6mvtmgde(((uint8_t *)&t246), ((uint8_t *)&t247)));
                                                            if (!t248) {
                                                                goto gm_lb28;
                                                            }
                                                            void * t249 = gm_l5;
                                                            gm_t88rcucg1b7uk t250 = gm_l27;
                                                            gm_f_kind_jcnt4hm((void *)&gm_l79, t249, GM_CONV(gm_csguankko4lmhd, t250));
                                                            {
                                                                {
                                                                    uint8_t t251 = GM_LD(uint8_t, (((uint8_t *)&gm_l79) + 0));
                                                                    uint8_t t252 = (uint8_t)(t251 == ((uint8_t)24ULL));
                                                                    if (!t252) {
                                                                        goto gm_lb30;
                                                                    }
                                                                    gm_l78 = ((uint8_t)1);
                                                                    goto gm_lb29;
                                                                }
gm_lb30:;
                                                                {
                                                                    gm_l78 = ((uint8_t)0);
                                                                    goto gm_lb29;
                                                                }
gm_lb31:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 39, 44);
                                                            }
gm_lb29:;
                                                            uint8_t t253 = gm_l78;
                                                            if (t253) {
                                                                gm_l77 = ((uint8_t)1);
                                                            } else {
                                                                void * t254 = gm_l0;
                                                                gm_t88rcucg1b7uk t255 = gm_l27;
                                                                gm_t88rcucg1b7uk t256 = gm_l21;
                                                                gm_f_coercion_steps_ibqvhta_sso7d0d((void *)&gm_l81, (void *)NULL, cx, NULL, t254, t255, t256);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ld196_1;
                                                                }
                                                                {
                                                                    {
                                                                        uint8_t t257 = (uint8_t)((((uint8_t *)&gm_l81))[16] != 0);
                                                                        if (t257) {
                                                                            goto gm_lb33;
                                                                        }
                                                                        gm_l80 = ((uint8_t)0);
                                                                        goto gm_lb32;
                                                                    }
gm_lb33:;
                                                                    {
                                                                        gm_l80 = ((uint8_t)1);
                                                                        goto gm_lb32;
                                                                    }
gm_lb34:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 39, 73);
                                                                }
gm_lb32:;
                                                                uint8_t t258 = gm_l80;
                                                                gm_l77 = t258;
                                                            }
                                                            uint8_t t259 = gm_l77;
                                                            if (!t259) {
                                                                goto gm_lb28;
                                                            }
                                                            void * t260 = gm_l0;
                                                            void * t261 = gm_l26;
                                                            gm_t88rcucg1b7uk t262 = gm_l21;
                                                            void * t263 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t260, t261, t262);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld196_1;
                                                            }
                                                            gm_l26 = t263;
                                                            goto gm_lb27;
                                                        }
gm_lb28:;
                                                    }
gm_lb27:;
                                                    void * t264 = (void *)((uint8_t *)&F.l20);
                                                    void * t265 = gm_l26;
                                                    gm_b0_1 t266 = gm_f_push_pf02nv6_sso7d0d((void *)NULL, cx, NULL, t264, t265);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    goto gm_lb25;
                                                }
gm_lb26:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 35, 9);
                                            }
gm_lb25:;
                                        }
gm_lb24:;
                                        uint64_t t267 = gm_l24;
                                        uint64_t t268 = (uint64_t)((uint64_t)t267 + (uint64_t)((uint64_t)1ULL));
                                        gm_l24 = t268;
                                    }
                                }
gm_lb22:;
                            }
                            {
                                void * t269 = gm_l0;
                                void * t270 = gm_l6;
                                gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&t271));
                                gm_t88rcucg1b7uk t273 = gm_f_join_members_97aedtg_sso7d0d((void *)NULL, cx, NULL, t269, t270, t272);
                                if (gm_unw.kind) {
                                    goto gm_ld196_1;
                                }
                                gm_l28 = t273;
                                gm_t88rcucg1b7uk t274 = gm_l28;
                                void * t275 = gm_l6;
                                gm_t88rcucg1b7uk t276 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t275));
                                uint8_t t277 = (!gm_eq9m6mvtmgde(((uint8_t *)&t274), ((uint8_t *)&t276)));
                                if (t277) {
                                    void * t278 = gm_l0;
                                    void * t279 = gm_l6;
                                    gm_t88rcucg1b7uk t280 = gm_l28;
                                    void * t281 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t278, t279, t280);
                                    if (gm_unw.kind) {
                                        goto gm_ld196_1;
                                    }
                                    gm_l6 = t281;
                                }
                                gm_trqfvmjtt4sij t282;
                                gm_f_list_vp1djv1_2_sso7d0d((void *)&t282, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ld196_1;
                                }
                                F.l29 = t282;
                                gm_trqfvmjtt4sij t283;
                                gm_f_list_nof7vfj_sso7d0d((void *)&t283, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ld196_1;
                                }
                                F.l30 = t283;
                                void * t284 = gm_l0;
                                void * t285 = (void *)(((uint8_t *)t284) + 440);
                                void * t286 = gm_l0;
                                void * t287 = GM_LD(void *, (((uint8_t *)t286) + 384));
                                gm_t88rcucg1b7uk t288 = gm_l28;
                                gm_t88rcucg1b7uk t289 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t285, t287, t288);
                                if (gm_unw.kind) {
                                    goto gm_ld196_1;
                                }
                                gm_l31 = t289;
                                gm_b16_8 t290 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                gm_l32 = t290;
                                gm_l33 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t291 = gm_l33;
                                        uint64_t t292 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                        uint8_t t293 = (t291 < t292);
                                        if (!t293) {
                                            goto gm_lb35;
                                        }
                                        {
                                            void * t294 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                            uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                            uint64_t t296 = gm_l33;
                                            {
                                                {
                                                    void * t297 = GM_LD(void *, (((uint8_t *)t294) + (uintptr_t)t296 * 8));
                                                    gm_l34 = t297;
                                                    void * t298 = gm_l34;
                                                    gm_l35 = t298;
                                                    void * t299 = gm_l0;
                                                    void * t300 = (void *)(((uint8_t *)t299) + 440);
                                                    void * t301 = gm_l0;
                                                    void * t302 = GM_LD(void *, (((uint8_t *)t301) + 384));
                                                    void * t303 = gm_l35;
                                                    gm_t88rcucg1b7uk t304 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t303));
                                                    gm_t88rcucg1b7uk t305 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t300, t302, t304);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    gm_l36 = t305;
                                                    {
                                                        {
                                                            gm_t88rcucg1b7uk t306 = gm_l36;
                                                            gm_t88rcucg1b7uk t307 = gm_l31;
                                                            uint8_t t308 = (!gm_eq9m6mvtmgde(((uint8_t *)&t306), ((uint8_t *)&t307)));
                                                            if (!t308) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t309 = gm_l5;
                                                            gm_t88rcucg1b7uk t310 = gm_l36;
                                                            uint8_t t311 = gm_f_has_infer_3o82a0b(t309, GM_CONV(gm_csguankko4lmhd, t310));
                                                            uint8_t t312 = (uint8_t)!t311;
                                                            if (!t312) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t313 = gm_l0;
                                                            gm_t88rcucg1b7uk t314 = gm_l36;
                                                            gm_t88rcucg1b7uk t315 = gm_l31;
                                                            gm_f_coercion_steps_ibqvhta_sso7d0d((void *)&gm_l83, (void *)NULL, cx, NULL, t313, t314, t315);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld196_1;
                                                            }
                                                            {
                                                                {
                                                                    uint8_t t316 = (uint8_t)((((uint8_t *)&gm_l83))[16] != 0);
                                                                    if (t316) {
                                                                        goto gm_lb43;
                                                                    }
                                                                    gm_l82 = ((uint8_t)0);
                                                                    goto gm_lb42;
                                                                }
gm_lb43:;
                                                                {
                                                                    gm_l82 = ((uint8_t)1);
                                                                    goto gm_lb42;
                                                                }
gm_lb44:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 52, 59);
                                                            }
gm_lb42:;
                                                            uint8_t t317 = gm_l82;
                                                            if (!t317) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t318 = gm_l0;
                                                            void * t319 = gm_l35;
                                                            gm_t88rcucg1b7uk t320 = gm_l31;
                                                            void * t321 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t318, t319, t320);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld196_1;
                                                            }
                                                            gm_l35 = t321;
                                                            goto gm_lb40;
                                                        }
gm_lb41:;
                                                    }
gm_lb40:;
                                                    void * t322 = gm_l0;
                                                    void * t323 = gm_l6;
                                                    gm_t88rcucg1b7uk t324 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t323));
                                                    void * t325 = gm_l35;
                                                    gm_t88rcucg1b7uk t326 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t325));
                                                    void * t327 = gm_l35;
                                                    gm_tl874t2atnlh3 t328 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t327) + 72));
                                                    gm_b16_8 t329;
                                                    GM_ST(void *, (uint8_t *)&t329, (void *)(gm_smdscldu1a8hg));
                                                    GM_ST(uintptr_t, (uint8_t *)&t329 + 8, (uintptr_t)(41));
                                                    gm_t88rcucg1b7uk t330 = gm_f_unify_operands_5sp7j1j_sso7d0d((void *)NULL, cx, NULL, t322, t324, t326, t328, t329);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    void * t331 = (void *)((uint8_t *)&F.l29);
                                                    void * t332 = gm_l35;
                                                    gm_b0_1 t333 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t331, &(*(gm_tu9od693vb52r *)((uint8_t *)t332)));
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    void * t334 = (void *)((uint8_t *)&F.l30);
                                                    void * t335 = gm_l35;
                                                    gm_t88rcucg1b7uk t336 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t335));
                                                    gm_b0_1 t337 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t334, t336);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld196_1;
                                                    }
                                                    goto gm_lb38;
                                                }
gm_lb39:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 49, 9);
                                            }
gm_lb38:;
                                        }
gm_lb37:;
                                        uint64_t t338 = gm_l33;
                                        uint64_t t339 = (uint64_t)((uint64_t)t338 + (uint64_t)((uint64_t)1ULL));
                                        gm_l33 = t339;
                                    }
                                }
gm_lb35:;
                            }
                            {
                                void * t340 = gm_l5;
                                gm_b16_8 t341 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
                                gm_b16_8 t342 = GM_LD(gm_b16_8, ((uint8_t *)&t341));
                                gm_t88rcucg1b7uk t343 = gm_f_tuple_l3i6trt_sso7d0d((void *)NULL, cx, NULL, t340, t342);
                                if (gm_unw.kind) {
                                    goto gm_ld196_1;
                                }
                                gm_b16_8 t344 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                                void * t345 = gm_l2;
                                gm_tl874t2atnlh3 t346 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t345) + 80));
                                gm_t2utdmquh0c0o t347;
                                memset(&t347, 0, sizeof t347);
                                GM_ST(uint8_t, ((uint8_t *)&t347 + 0), ((uint8_t)36ULL));
                                GM_ST(gm_b16_8, ((uint8_t *)&t347 + 8), t344);
                                void * t348 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t343, &t347, t346);
                                if (gm_unw.kind) {
                                    goto gm_ld196_1;
                                }
                                gm_l73 = t348;
                            }
                        }
                        {
                            void * t350 = (void *)((uint8_t *)&F.l20);
                            gm_f_deinit_pal9hnf(t350);
                        }
                        goto gm_ls351;
gm_ld196_1:;
                        {
                            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                            void * t353 = (void *)((uint8_t *)&F.l20);
                            gm_f_deinit_pal9hnf(t353);
                            gm_unw = gm_saved;
                        }
                        goto gm_ll190;
gm_ls351:;
gm_lb17:;
                    }
                    {
                        void * t354 = gm_l73;
                        gm_l37 = t354;
                        goto gm_lb15;
                    }
                }
                goto gm_ls355;
gm_ll190:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741839) {
                gm_unw.kind = GM_NONE; goto gm_lb16; }
                goto gm_ll189;
gm_ls355:;
gm_lb16:;
            }
            {
                void * t356 = gm_l0;
                void * t357 = gm_l2;
                gm_tkn42u7na3t81 t358;
                memset(&t358, 0, sizeof t358);
                void * t359 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t356, t357, t358);
                if (gm_unw.kind) {
                    goto gm_ll189;
                }
                gm_l37 = t359;
            }
        }
        goto gm_ls360;
gm_ll189:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741838) {
        gm_unw.kind = GM_NONE; goto gm_lb15; }
        goto gm_lad;
gm_ls360:;
gm_lb15:;
    }
    {
        void * t361 = gm_l37;
        gm_l37 = t361;
        {
            {
                void * t362 = gm_l0;
                void * t363 = gm_l37;
                void * t364 = gm_f_using_slice_792h6nm_sso7d0d((void *)NULL, cx, NULL, t362, t363);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l84 = t364;
                uint8_t t365 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l84)) != 0);
                if (!t365) {
                    goto gm_lb46;
                }
                void * t366 = GM_LD(void *, ((uint8_t *)&gm_l84));
                gm_l38 = t366;
                void * t367 = gm_l38;
                gm_l37 = t367;
                goto gm_lb45;
            }
gm_lb46:;
            void * t368 = gm_l0;
            void * t369 = gm_l37;
            gm_th2lqbo77pvsc t370;
            memset(&t370, 0, sizeof t370);
            gm_b0_1 t371 = gm_f_note_embedded_read_65rhfav_sso7d0d((void *)NULL, cx, NULL, t368, t369, &t370);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
gm_lb45:;
        void * t372 = gm_l0;
        void * t373 = (void *)(((uint8_t *)t372) + 440);
        void * t374 = gm_l0;
        void * t375 = GM_LD(void *, (((uint8_t *)t374) + 384));
        void * t376 = gm_l37;
        gm_t88rcucg1b7uk t377 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t376));
        gm_t88rcucg1b7uk t378 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t373, t375, t377);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l39 = t378;
        {
            {
                void * t379 = gm_l0;
                void * t380 = GM_LD(void *, (((uint8_t *)t379) + 384));
                gm_t88rcucg1b7uk t381 = gm_l39;
                gm_thetuhtouve7f t382 = gm_f_range_of_dmmo768_sso7d0d((void *)NULL, cx, NULL, t380, t381);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l85 = t382;
                uint8_t t383 = (uint8_t)((((uint8_t *)&gm_l85))[8] != 0);
                if (!t383) {
                    goto gm_lb48;
                }
                gm_tbngattl1fo51 t384 = GM_LD(gm_tbngattl1fo51, ((uint8_t *)&gm_l85));
                gm_l40 = t384;
                void * t385 = gm_l0;
                void * t386 = gm_l6;
                gm_t88rcucg1b7uk t387 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t386));
                gm_t88rcucg1b7uk t388 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                gm_tl874t2atnlh3 t389 = gm_l4;
                gm_b16_8 t390;
                GM_ST(void *, (uint8_t *)&t390, (void *)(gm_sg8s3e7n1hsck));
                GM_ST(uintptr_t, (uint8_t *)&t390 + 8, (uintptr_t)(33));
                gm_t88rcucg1b7uk t391 = gm_f_unify_operands_5sp7j1j_sso7d0d((void *)NULL, cx, NULL, t385, t387, t388, t389, t390);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t392 = gm_l0;
                gm_t88rcucg1b7uk t393 = gm_l39;
                gm_tl874t2atnlh3 t394 = gm_l4;
                uint32_t t395 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t392, t393, t394);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l41 = t395;
                {
                    gm_trqfvmjtt4sij t396;
                    gm_f_list_ir0h3tc_2_sso7d0d((void *)&t396, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l42 = t396;
                }
                {
                    void * t397 = (void *)((uint8_t *)&F.l42);
                    uint32_t t398 = gm_l41;
                    void * t399 = gm_l37;
                    gm_ttggq7ng4kp3p t400;
                    GM_ST(uint32_t, (uint8_t *)&t400 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t400 + 0), t398);
                    GM_ST(void *, ((uint8_t *)&t400 + 8), t399);
                    gm_trcmmd12cefb1 t401;
                    GM_ST(uint8_t, (uint8_t *)&t401 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t401 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t401 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t401 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t401 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t401 + 8), t400);
                    gm_b0_1 t402 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t397, &t401);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    gm_t88rcucg1b7uk t403 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                    gm_t88rcucg1b7uk t404 = gm_l39;
                    uint32_t t405 = gm_l41;
                    gm_tl874t2atnlh3 t406 = gm_l4;
                    gm_t2utdmquh0c0o t407;
                    memset(&t407, 0, sizeof t407);
                    GM_ST(uint8_t, ((uint8_t *)&t407 + 0), ((uint8_t)15ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t407 + 8), t405);
                    void * t408 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t404, &t407, t406);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tbl8il92l97ut t409;
                    GM_ST(uint32_t, (uint8_t *)&t409 + 12, 0);
                    GM_ST(void *, ((uint8_t *)&t409 + 0), t408);
                    GM_ST(uint32_t, ((uint8_t *)&t409 + 8), ((uint32_t)0ULL));
                    gm_tl874t2atnlh3 t410 = gm_l4;
                    gm_t2utdmquh0c0o t411;
                    memset(&t411, 0, sizeof t411);
                    GM_ST(uint8_t, ((uint8_t *)&t411 + 0), ((uint8_t)19ULL));
                    GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t411 + 8), t409);
                    void * t412 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t403, &t411, t410);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l43 = t412;
                }
                {
                    gm_t88rcucg1b7uk t413 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                    gm_t88rcucg1b7uk t414 = gm_l39;
                    uint32_t t415 = gm_l41;
                    gm_tl874t2atnlh3 t416 = gm_l4;
                    gm_t2utdmquh0c0o t417;
                    memset(&t417, 0, sizeof t417);
                    GM_ST(uint8_t, ((uint8_t *)&t417 + 0), ((uint8_t)15ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t417 + 8), t415);
                    void * t418 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t414, &t417, t416);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tbl8il92l97ut t419;
                    GM_ST(uint32_t, (uint8_t *)&t419 + 12, 0);
                    GM_ST(void *, ((uint8_t *)&t419 + 0), t418);
                    GM_ST(uint32_t, ((uint8_t *)&t419 + 8), ((uint32_t)1ULL));
                    gm_tl874t2atnlh3 t420 = gm_l4;
                    gm_t2utdmquh0c0o t421;
                    memset(&t421, 0, sizeof t421);
                    GM_ST(uint8_t, ((uint8_t *)&t421 + 0), ((uint8_t)19ULL));
                    GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t421 + 8), t419);
                    void * t422 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t413, &t421, t420);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l44 = t422;
                }
                void * t423 = gm_l0;
                void * t424 = gm_l6;
                gm_b16_8 t425 = GM_LD(gm_b16_8, ((uint8_t *)&F.l42));
                gm_b16_8 t426 = GM_LD(gm_b16_8, ((uint8_t *)&t425));
                void * t427 = gm_l43;
                void * t428 = gm_l44;
                gm_t88rcucg1b7uk t429 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                uint8_t t430 = GM_LD(uint8_t, ((uint8_t *)&gm_l40));
                uint8_t t431 = gm_l3;
                gm_tl874t2atnlh3 t432 = gm_l4;
                void * t433 = gm_f_range_test_tqcppmu_sso7d0d((void *)NULL, cx, NULL, t423, t424, t426, t427, t428, t429, t430, t431, t432);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t433;
                goto gm_fret;
            }
gm_lb48:;
        }
gm_lb47:;
    }
    {
        void * t434 = gm_l6;
        gm_t88rcucg1b7uk t435 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t434));
        gm_l45 = t435;
        void * t436 = gm_l5;
        gm_t88rcucg1b7uk t437 = gm_l39;
        gm_f_kind_jcnt4hm((void *)&gm_l86, t436, GM_CONV(gm_csguankko4lmhd, t437));
        {
            {
                uint8_t t438 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t439 = (uint8_t)(t438 == ((uint8_t)11ULL));
                if (!t439) {
                    goto gm_lb50;
                }
                gm_t88rcucg1b7uk t440 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l86) + 8) + 8));
                gm_l46 = t440;
                gm_t88rcucg1b7uk t441 = gm_l46;
                gm_l45 = t441;
                goto gm_lb49;
            }
gm_lb50:;
            {
                uint8_t t442 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t443 = (uint8_t)(t442 == ((uint8_t)20ULL));
                if (!t443) {
                    goto gm_lb51;
                }
                gm_t88rcucg1b7uk t444 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l86) + 8) + 4));
                gm_l47 = t444;
                gm_t88rcucg1b7uk t445 = gm_l47;
                gm_l45 = t445;
                goto gm_lb49;
            }
gm_lb51:;
            {
                uint8_t t446 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t447 = (uint8_t)(t446 == ((uint8_t)10ULL));
                if (!t447) {
                    goto gm_lb52;
                }
                gm_t88rcucg1b7uk t448 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l86) + 8) + 4));
                gm_l48 = t448;
                gm_t88rcucg1b7uk t449 = gm_l48;
                gm_l45 = t449;
                goto gm_lb49;
            }
gm_lb52:;
            {
                uint8_t t450 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t451 = (uint8_t)(t450 == ((uint8_t)12ULL));
                if (!t451) {
                    goto gm_lb53;
                }
                gm_b16_8 t452 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l86) + 8));
                gm_l49 = t452;
                uint64_t t453 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                uint8_t t454 = (t453 > ((uint64_t)0ULL));
                if (t454) {
                    void * t455 = GM_LD(void *, ((uint8_t *)&gm_l49));
                    uint64_t t456 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                    gm_t88rcucg1b7uk t457 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t455) + (uintptr_t)((uint64_t)0ULL) * 4));
                    gm_l45 = t457;
                }
                goto gm_lb49;
            }
gm_lb53:;
            {
                uint8_t t458 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t459 = (uint8_t)(t458 == ((uint8_t)27ULL));
                if (!t459) {
                    goto gm_lb54;
                }
                void * t460 = gm_l0;
                void * t461 = GM_LD(void *, (((uint8_t *)t460) + 384));
                gm_tl874t2atnlh3 t462 = gm_l4;
                void * t463 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t461, t462);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t463;
                goto gm_fret;
            }
gm_lb54:;
            {
                void * t464 = gm_l0;
                void * t465 = gm_l2;
                gm_tl874t2atnlh3 t466 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t465) + 80));
                void * t467 = gm_l0;
                gm_t88rcucg1b7uk t468 = gm_l39;
                gm_b16_8 t469 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t467, t468);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t470;
                GM_ST(gm_b16_8, ((uint8_t *)&t470 + 0), t469);
                gm_b16_8 t471 = gm_f_format_vc9g56o_sso7d0d((void *)NULL, cx, NULL, t470);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t472 = GM_LD(gm_b16_8, ((uint8_t *)&t471));
                gm_b0_1 t473 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t464, t466, t472);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t474 = gm_l0;
                void * t475 = GM_LD(void *, (((uint8_t *)t474) + 384));
                gm_tl874t2atnlh3 t476 = gm_l4;
                void * t477 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t475, t476);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t477;
                goto gm_fret;
            }
gm_lb55:;
            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 74, 5);
        }
gm_lb49:;
    }
    {
        {
            {
                void * t478 = gm_l5;
                gm_t88rcucg1b7uk t479 = gm_l39;
                gm_f_kind_jcnt4hm((void *)&gm_l87, t478, GM_CONV(gm_csguankko4lmhd, t479));
                uint8_t t480 = GM_LD(uint8_t, (((uint8_t *)&gm_l87) + 0));
                uint8_t t481 = (uint8_t)(t480 == ((uint8_t)12ULL));
                if (!t481) {
                    goto gm_lb57;
                }
                gm_b16_8 t482 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l87) + 8));
                gm_l50 = t482;
                uint64_t t483 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                uint8_t t484 = (t483 > ((uint64_t)0ULL));
                if (!t484) {
                    goto gm_lb57;
                }
                uint8_t t485 = gm_l17;
                uint8_t t486 = (uint8_t)!t485;
                if (!t486) {
                    goto gm_lb57;
                }
                void * t487 = gm_l0;
                gm_b16_8 t488 = gm_l50;
                gm_tkn42u7na3t81 t489 = gm_f_tuple_elem_join_om8llaj_sso7d0d((void *)NULL, cx, NULL, t487, t488);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l51 = t489;
                gm_l53 = ((uint64_t)1ULL);
                uint64_t t490 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                gm_l52 = t490;
                {
                    for (;;) {
                        uint64_t t491 = gm_l53;
                        uint64_t t492 = gm_l52;
                        uint8_t t493 = (t491 < t492);
                        if (!t493) {
                            goto gm_lb58;
                        }
                        {
                            {
                                {
                                    uint64_t t494 = gm_l53;
                                    gm_l54 = t494;
                                    {
                                        {
                                            {
                                                {
                                                    uint8_t t495 = (uint8_t)((((uint8_t *)&gm_l51))[4] != 0);
                                                    if (t495) {
                                                        goto gm_lb66;
                                                    }
                                                    gm_l88 = ((uint8_t)1);
                                                    goto gm_lb65;
                                                }
gm_lb66:;
                                                {
                                                    gm_l88 = ((uint8_t)0);
                                                    goto gm_lb65;
                                                }
gm_lb67:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 91, 16);
                                            }
gm_lb65:;
                                            uint8_t t496 = gm_l88;
                                            if (!t496) {
                                                goto gm_lb64;
                                            }
                                            void * t497 = gm_l0;
                                            void * t498 = (void *)(((uint8_t *)t497) + 440);
                                            void * t499 = gm_l5;
                                            gm_t88rcucg1b7uk t500 = gm_l45;
                                            void * t501 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                            uint64_t t502 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                            uint64_t t503 = gm_l54;
                                            gm_t88rcucg1b7uk t504 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t501) + (uintptr_t)t503 * 4));
                                            gm_t9qkh0rsooc8d t505 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t498, t499, t500, t504);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l90 = t505;
                                            {
                                                {
                                                    uint8_t t506 = (uint8_t)!((((uint8_t *)&gm_l90))[0] != 0);
                                                    if (t506) {
                                                        goto gm_lb69;
                                                    }
                                                    gm_l89 = ((uint8_t)1);
                                                    goto gm_lb68;
                                                }
gm_lb69:;
                                                {
                                                    gm_l89 = ((uint8_t)0);
                                                    goto gm_lb68;
                                                }
gm_lb70:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 91, 35);
                                            }
gm_lb68:;
                                            uint8_t t507 = gm_l89;
                                            if (!t507) {
                                                goto gm_lb64;
                                            }
                                            void * t508 = gm_l0;
                                            void * t509 = (void *)(((uint8_t *)t508) + 440);
                                            void * t510 = gm_l0;
                                            void * t511 = GM_LD(void *, (((uint8_t *)t510) + 384));
                                            gm_t88rcucg1b7uk t512 = gm_l45;
                                            gm_t88rcucg1b7uk t513 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t509, t511, t512);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l55 = t513;
                                            void * t514 = gm_l0;
                                            void * t515 = (void *)(((uint8_t *)t514) + 440);
                                            void * t516 = gm_l0;
                                            void * t517 = GM_LD(void *, (((uint8_t *)t516) + 384));
                                            void * t518 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                            uint64_t t519 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                            uint64_t t520 = gm_l54;
                                            gm_t88rcucg1b7uk t521 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t518) + (uintptr_t)t520 * 4));
                                            gm_t88rcucg1b7uk t522 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t515, t517, t521);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l56 = t522;
                                            void * t523 = gm_l0;
                                            void * t524 = gm_l2;
                                            gm_tl874t2atnlh3 t525 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t524) + 80));
                                            void * t526 = gm_l0;
                                            gm_t88rcucg1b7uk t527 = gm_l55;
                                            gm_b16_8 t528 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t526, t527);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t529 = gm_l0;
                                            gm_t88rcucg1b7uk t530 = gm_l56;
                                            gm_b16_8 t531 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t529, t530);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_t6j6smj7qoctu t532;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t532 + 0), t528);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t532 + 16), t531);
                                            gm_b16_8 t533 = gm_f_format_ftgbk9j_sso7d0d((void *)NULL, cx, NULL, &t532);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t534 = GM_LD(gm_b16_8, ((uint8_t *)&t533));
                                            gm_b0_1 t535 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t523, t525, t534);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t536 = gm_l0;
                                            void * t537 = GM_LD(void *, (((uint8_t *)t536) + 384));
                                            gm_tl874t2atnlh3 t538 = gm_l4;
                                            void * t539 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t537, t538);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.ret = t539;
                                            goto gm_fret;
                                        }
gm_lb64:;
                                    }
gm_lb63:;
                                    goto gm_lb61;
                                }
gm_lb62:;
                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 90, 9);
                            }
gm_lb61:;
                        }
gm_lb60:;
                        uint64_t t540 = gm_l53;
                        uint64_t t541 = (uint64_t)((uint64_t)t540 + (uint64_t)((uint64_t)1ULL));
                        gm_l53 = t541;
                    }
                }
gm_lb58:;
                {
                    {
                        uint8_t t542 = (uint8_t)((((uint8_t *)&gm_l51))[4] != 0);
                        if (!t542) {
                            goto gm_lb72;
                        }
                        gm_t88rcucg1b7uk t543 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l51));
                        gm_l57 = t543;
                        gm_t88rcucg1b7uk t544 = gm_l57;
                        gm_l45 = t544;
                        void * t545 = gm_l0;
                        gm_t88rcucg1b7uk t546 = gm_l39;
                        gm_tl874t2atnlh3 t547 = gm_l4;
                        uint32_t t548 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t545, t546, t547);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l58 = t548;
                        {
                            gm_trqfvmjtt4sij t549;
                            gm_f_list_vp1djv1_2_sso7d0d((void *)&t549, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l59 = t549;
                        }
                        {
                            gm_trqfvmjtt4sij t550;
                            gm_f_list_nof7vfj_sso7d0d((void *)&t550, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l60 = t550;
                        }
                        gm_l62 = ((uint64_t)0ULL);
                        uint64_t t551 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                        gm_l61 = t551;
                        {
                            for (;;) {
                                uint64_t t552 = gm_l62;
                                uint64_t t553 = gm_l61;
                                uint8_t t554 = (t552 < t553);
                                if (!t554) {
                                    goto gm_lb73;
                                }
                                {
                                    {
                                        {
                                            uint64_t t555 = gm_l62;
                                            gm_l63 = t555;
                                            {
                                                void * t556 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                                uint64_t t557 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                uint64_t t558 = gm_l63;
                                                gm_t88rcucg1b7uk t559 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t556) + (uintptr_t)t558 * 4));
                                                gm_t88rcucg1b7uk t560 = gm_l39;
                                                uint32_t t561 = gm_l58;
                                                gm_tl874t2atnlh3 t562 = gm_l4;
                                                gm_t2utdmquh0c0o t563;
                                                memset(&t563, 0, sizeof t563);
                                                GM_ST(uint8_t, ((uint8_t *)&t563 + 0), ((uint8_t)15ULL));
                                                GM_ST(uint32_t, ((uint8_t *)&t563 + 8), t561);
                                                void * t564 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t560, &t563, t562);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint64_t t565 = gm_l63;
                                                if (!((uint64_t)(t565) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srclfnv05vuf0b8, 104, 76);
                                                uint32_t t566 = (uint32_t)t565;
                                                gm_tbl8il92l97ut t567;
                                                GM_ST(uint32_t, (uint8_t *)&t567 + 12, 0);
                                                GM_ST(void *, ((uint8_t *)&t567 + 0), t564);
                                                GM_ST(uint32_t, ((uint8_t *)&t567 + 8), t566);
                                                gm_tl874t2atnlh3 t568 = gm_l4;
                                                gm_t2utdmquh0c0o t569;
                                                memset(&t569, 0, sizeof t569);
                                                GM_ST(uint8_t, ((uint8_t *)&t569 + 0), ((uint8_t)19ULL));
                                                GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t569 + 8), t567);
                                                void * t570 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t559, &t569, t568);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l64 = t570;
                                            }
                                            {
                                                void * t571 = (void *)((uint8_t *)&F.l59);
                                                void * t572 = gm_l0;
                                                void * t573 = gm_l64;
                                                gm_t88rcucg1b7uk t574 = gm_l57;
                                                void * t575 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t572, t573, t574);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b0_1 t576 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t571, &(*(gm_tu9od693vb52r *)((uint8_t *)t575)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            void * t577 = (void *)((uint8_t *)&F.l60);
                                            gm_t88rcucg1b7uk t578 = gm_l57;
                                            gm_b0_1 t579 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t577, t578);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb76;
                                        }
gm_lb77:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 103, 13);
                                    }
gm_lb76:;
                                }
gm_lb75:;
                                uint64_t t580 = gm_l62;
                                uint64_t t581 = (uint64_t)((uint64_t)t580 + (uint64_t)((uint64_t)1ULL));
                                gm_l62 = t581;
                            }
                        }
gm_lb73:;
                        void * t582 = gm_l5;
                        gm_b16_8 t583 = GM_LD(gm_b16_8, ((uint8_t *)&F.l60));
                        gm_b16_8 t584 = GM_LD(gm_b16_8, ((uint8_t *)&t583));
                        gm_t88rcucg1b7uk t585 = gm_f_tuple_l3i6trt_sso7d0d((void *)NULL, cx, NULL, t582, t584);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l65 = t585;
                        {
                            gm_trqfvmjtt4sij t586;
                            gm_f_list_ir0h3tc_2_sso7d0d((void *)&t586, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l66 = t586;
                        }
                        {
                            void * t587 = (void *)((uint8_t *)&F.l66);
                            uint32_t t588 = gm_l58;
                            void * t589 = gm_l37;
                            gm_ttggq7ng4kp3p t590;
                            GM_ST(uint32_t, (uint8_t *)&t590 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t590 + 0), t588);
                            GM_ST(void *, ((uint8_t *)&t590 + 8), t589);
                            gm_trcmmd12cefb1 t591;
                            GM_ST(uint8_t, (uint8_t *)&t591 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t591 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t591 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t591 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t591 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t591 + 8), t590);
                            gm_b0_1 t592 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t587, &t591);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            gm_t88rcucg1b7uk t593 = gm_l65;
                            gm_b16_8 t594 = GM_LD(gm_b16_8, ((uint8_t *)&F.l59));
                            gm_tl874t2atnlh3 t595 = gm_l4;
                            gm_t2utdmquh0c0o t596;
                            memset(&t596, 0, sizeof t596);
                            GM_ST(uint8_t, ((uint8_t *)&t596 + 0), ((uint8_t)36ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&t596 + 8), t594);
                            void * t597 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t593, &t596, t595);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l67 = t597;
                        }
                        gm_t88rcucg1b7uk t598 = gm_l65;
                        gm_b16_8 t599 = GM_LD(gm_b16_8, ((uint8_t *)&F.l66));
                        void * t600 = gm_l67;
                        gm_tl874t2atnlh3 t601 = gm_l4;
                        void * t602 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t598, t599, t600, t601);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l37 = t602;
                        goto gm_lb71;
                    }
gm_lb72:;
                }
gm_lb71:;
                goto gm_lb56;
            }
gm_lb57:;
        }
gm_lb56:;
    }
    {
        void * t603 = gm_l0;
        void * t604 = (void *)(((uint8_t *)t603) + 440);
        void * t605 = gm_l0;
        void * t606 = GM_LD(void *, (((uint8_t *)t605) + 384));
        void * t607 = gm_l6;
        gm_t88rcucg1b7uk t608 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t607));
        gm_t88rcucg1b7uk t609 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t604, t606, t608);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l68 = t609;
        void * t610 = gm_l0;
        void * t611 = (void *)(((uint8_t *)t610) + 440);
        void * t612 = gm_l0;
        void * t613 = GM_LD(void *, (((uint8_t *)t612) + 384));
        gm_t88rcucg1b7uk t614 = gm_l45;
        gm_t88rcucg1b7uk t615 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t611, t613, t614);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l69 = t615;
        {
            {
                gm_t88rcucg1b7uk t616 = gm_l68;
                gm_t88rcucg1b7uk t617 = gm_l69;
                uint8_t t618 = (!gm_eq9m6mvtmgde(((uint8_t *)&t616), ((uint8_t *)&t617)));
                if (!t618) {
                    goto gm_lb79;
                }
                void * t619 = gm_l5;
                gm_t88rcucg1b7uk t620 = gm_l68;
                uint8_t t621 = gm_f_has_infer_3o82a0b(t619, GM_CONV(gm_csguankko4lmhd, t620));
                uint8_t t622 = (uint8_t)!t621;
                if (!t622) {
                    goto gm_lb79;
                }
                void * t623 = gm_l5;
                gm_t88rcucg1b7uk t624 = gm_l69;
                uint8_t t625 = gm_f_has_infer_3o82a0b(t623, GM_CONV(gm_csguankko4lmhd, t624));
                uint8_t t626 = (uint8_t)!t625;
                if (!t626) {
                    goto gm_lb79;
                }
                void * t627 = gm_l0;
                gm_t88rcucg1b7uk t628 = gm_l68;
                gm_t88rcucg1b7uk t629 = gm_l69;
                gm_f_coercion_steps_ibqvhta_sso7d0d((void *)&gm_l92, (void *)NULL, cx, NULL, t627, t628, t629);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    {
                        uint8_t t630 = (uint8_t)((((uint8_t *)&gm_l92))[16] != 0);
                        if (t630) {
                            goto gm_lb81;
                        }
                        gm_l91 = ((uint8_t)0);
                        goto gm_lb80;
                    }
gm_lb81:;
                    {
                        gm_l91 = ((uint8_t)1);
                        goto gm_lb80;
                    }
gm_lb82:;
                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 119, 77);
                }
gm_lb80:;
                uint8_t t631 = gm_l91;
                if (!t631) {
                    goto gm_lb79;
                }
                void * t632 = gm_l0;
                void * t633 = gm_l6;
                gm_t88rcucg1b7uk t634 = gm_l69;
                void * t635 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t632, t633, t634);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t635;
                goto gm_lb78;
            }
gm_lb79:;
        }
gm_lb78:;
        void * t636 = gm_l0;
        void * t637 = gm_l6;
        gm_t88rcucg1b7uk t638 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t637));
        gm_t88rcucg1b7uk t639 = gm_l45;
        gm_tl874t2atnlh3 t640 = gm_l4;
        gm_b16_8 t641;
        GM_ST(void *, (uint8_t *)&t641, (void *)(gm_sa4nk3mrdf2d0));
        GM_ST(uintptr_t, (uint8_t *)&t641 + 8, (uintptr_t)(35));
        gm_t88rcucg1b7uk t642 = gm_f_unify_operands_5sp7j1j_sso7d0d((void *)NULL, cx, NULL, t636, t638, t639, t640, t641);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t643 = gm_l0;
        void * t644 = (void *)(((uint8_t *)t643) + 440);
        void * t645 = gm_l0;
        void * t646 = GM_LD(void *, (((uint8_t *)t645) + 384));
        gm_t88rcucg1b7uk t647 = gm_l45;
        gm_t88rcucg1b7uk t648 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t644, t646, t647);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l70 = t648;
    }
    {
        {
            {
                void * t649 = gm_l5;
                gm_t88rcucg1b7uk t650 = gm_l70;
                uint8_t t651 = gm_f_has_infer_3o82a0b(t649, GM_CONV(gm_csguankko4lmhd, t650));
                uint8_t t652 = (uint8_t)!t651;
                if (!t652) {
                    goto gm_lb84;
                }
                void * t653 = gm_l5;
                gm_t88rcucg1b7uk t654 = gm_l70;
                uint8_t t655 = gm_f_is_error_8k27gd1(t653, GM_CONV(gm_csguankko4lmhd, t654));
                uint8_t t656 = (uint8_t)!t655;
                if (!t656) {
                    goto gm_lb84;
                }
                void * t657 = gm_l0;
                gm_t88rcucg1b7uk t658 = gm_l70;
                uint8_t t659 = gm_f_eq_allowed_d841u9b_sso7d0d((void *)NULL, cx, NULL, t657, t658);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t660 = (uint8_t)!t659;
                if (!t660) {
                    goto gm_lb84;
                }
                void * t661 = gm_l0;
                gm_tl874t2atnlh3 t662 = gm_l4;
                void * t663 = gm_l0;
                gm_t88rcucg1b7uk t664 = gm_l70;
                gm_b16_8 t665 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t663, t664);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t666;
                GM_ST(gm_b16_8, ((uint8_t *)&t666 + 0), t665);
                gm_b16_8 t667 = gm_f_format_2bpp75h_sso7d0d((void *)NULL, cx, NULL, t666);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t668 = GM_LD(gm_b16_8, ((uint8_t *)&t667));
                gm_b0_1 t669 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t661, t662, t668);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb83;
            }
gm_lb84:;
        }
gm_lb83:;
        void * t670 = gm_l5;
        gm_t88rcucg1b7uk t671 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t670);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t672 = gm_l6;
        void * t673 = gm_l37;
        uint8_t t674 = gm_l3;
        gm_tlcl4u558l6p5 t675;
        GM_ST(uint8_t, (uint8_t *)&t675 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t675 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t675 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t675 + 0), t672);
        GM_ST(void *, ((uint8_t *)&t675 + 8), t673);
        GM_ST(uint8_t, ((uint8_t *)&t675 + 16), t674);
        gm_tl874t2atnlh3 t676 = gm_l4;
        gm_t2utdmquh0c0o t677;
        memset(&t677, 0, sizeof t677);
        GM_ST(uint8_t, ((uint8_t *)&t677 + 0), ((uint8_t)46ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t677 + 8), t675);
        void * t678 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t671, &t677, t676);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t678;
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
inline __attribute__((aligned(4))) void gm_f_increment_12n73t5(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_increment_12n73t5 F;
    uint32_t gm_l0; /* i */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* cur */
    void * gm_l4; /* next */
    GM_STACK_CHECK(&F, 503u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_t88rcucg1b7uk t2 = gm_l1;
        uint32_t t3 = gm_l0;
        gm_tl874t2atnlh3 t4 = gm_l2;
        gm_t2utdmquh0c0o t5;
        memset(&t5, 0, sizeof t5);
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)15ULL));
        GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t3);
        void * t6 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t5, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t6;
    }
    {
        gm_t88rcucg1b7uk t7 = gm_l1;
        gm_t9qkh0rsooc8d t8;
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)1ULL));
        gm_t88rcucg1b7uk t9 = gm_l1;
        uint32_t t10 = gm_l0;
        gm_tl874t2atnlh3 t11 = gm_l2;
        gm_ts6oqppjh0ba3 t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t12 + 1), t8);
        gm_t2utdmquh0c0o t13;
        memset(&t13, 0, sizeof t13);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)15ULL));
        GM_ST(uint32_t, ((uint8_t *)&t13 + 8), t10);
        void * t14 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t9, &t13, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t15 = gm_l1;
        gm_tbil905j7kv47 t16;
        gm_f_one_08qg1op((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t17 = gm_l2;
        gm_t2utdmquh0c0o t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t18 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t18 + 8), t16);
        void * t19 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t15, &t18, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl9d7m1k5lbd t20;
        GM_ST(uint16_t, (uint8_t *)&t20 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t20 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t20 + 0), t12);
        GM_ST(void *, ((uint8_t *)&t20 + 8), t14);
        GM_ST(void *, ((uint8_t *)&t20 + 16), t19);
        gm_tl874t2atnlh3 t21 = gm_l2;
        gm_t2utdmquh0c0o t22;
        memset(&t22, 0, sizeof t22);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)31ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t22 + 8), t20);
        void * t23 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t7, &t22, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t23;
    }
    {
        void * t24 = gm_l3;
        void * t25 = gm_l4;
        gm_t3mf58gv9kf3n t26;
        GM_ST(void *, ((uint8_t *)&t26 + 0), t24);
        GM_ST(void *, ((uint8_t *)&t26 + 8), t25);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 0), ((uint8_t)2ULL));
        GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 8), t26);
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
inline __attribute__((aligned(4))) void gm_f_increment_12n73t5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_increment_12n73t5 F;
    uint32_t gm_l0; /* i */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* cur */
    void * gm_l4; /* next */
    GM_STACK_CHECK(&F, 503u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_t88rcucg1b7uk t2 = gm_l1;
        uint32_t t3 = gm_l0;
        gm_tl874t2atnlh3 t4 = gm_l2;
        gm_t2utdmquh0c0o t5;
        memset(&t5, 0, sizeof t5);
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)15ULL));
        GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t3);
        void * t6 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t2, &t5, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t6;
    }
    {
        gm_t88rcucg1b7uk t7 = gm_l1;
        gm_t9qkh0rsooc8d t8;
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)1ULL));
        gm_t88rcucg1b7uk t9 = gm_l1;
        uint32_t t10 = gm_l0;
        gm_tl874t2atnlh3 t11 = gm_l2;
        gm_ts6oqppjh0ba3 t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t12 + 1), t8);
        gm_t2utdmquh0c0o t13;
        memset(&t13, 0, sizeof t13);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)15ULL));
        GM_ST(uint32_t, ((uint8_t *)&t13 + 8), t10);
        void * t14 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t9, &t13, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t15 = gm_l1;
        gm_tbil905j7kv47 t16;
        gm_f_one_08qg1op_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t17 = gm_l2;
        gm_t2utdmquh0c0o t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t18 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t18 + 8), t16);
        void * t19 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t15, &t18, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl9d7m1k5lbd t20;
        GM_ST(uint16_t, (uint8_t *)&t20 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t20 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t20 + 0), t12);
        GM_ST(void *, ((uint8_t *)&t20 + 8), t14);
        GM_ST(void *, ((uint8_t *)&t20 + 16), t19);
        gm_tl874t2atnlh3 t21 = gm_l2;
        gm_t2utdmquh0c0o t22;
        memset(&t22, 0, sizeof t22);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)31ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t22 + 8), t20);
        void * t23 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t7, &t22, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t23;
    }
    {
        void * t24 = gm_l3;
        void * t25 = gm_l4;
        gm_t3mf58gv9kf3n t26;
        GM_ST(void *, ((uint8_t *)&t26 + 0), t24);
        GM_ST(void *, ((uint8_t *)&t26 + 8), t25);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 0), ((uint8_t)2ULL));
        GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 8), t26);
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
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_join_members_97aedtg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_join_members_97aedtg F;
    void * gm_l0; /* cx */
    void * gm_l1; /* elem */
    gm_b16_8 gm_l2; /* members */
    void * gm_l3; /* tys */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    void * gm_l7; /* m */
    gm_t88rcucg1b7uk gm_l8; /* t */
    gm_t88rcucg1b7uk gm_l9; /* joined */
    gm_t88rcucg1b7uk gm_l10; /* jr */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_t88rcucg1b7uk gm_l13; /* t */
    gm_t88rcucg1b7uk gm_l14; /* r */
    GM_STACK_CHECK(&F, 751u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t88rcucg1b7uk gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_th2lqbo77pvsc gm_l18;
    {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
        void * t21 = (void *)(((uint8_t *)t20) + 8);
        gm_l3 = t21;
        gm_trqfvmjtt4sij t22;
        gm_f_list_nof7vfj((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t22;
        void * t23 = (void *)((uint8_t *)&F.l4);
        void * t24 = gm_l1;
        gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t24));
        gm_b0_1 t26 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t23, t25);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        gm_b16_8 t27 = gm_l2;
        gm_l5 = t27;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t28 = gm_l6;
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t30 = (t28 < t29);
                if (!t30) {
                    goto gm_lb2;
                }
                {
                    void * t31 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t33 = gm_l6;
                    {
                        {
                            void * t34 = GM_LD(void *, (((uint8_t *)t31) + (uintptr_t)t33 * 8));
                            gm_l7 = t34;
                            void * t35 = gm_l0;
                            void * t36 = (void *)(((uint8_t *)t35) + 440);
                            void * t37 = gm_l0;
                            void * t38 = GM_LD(void *, (((uint8_t *)t37) + 384));
                            void * t39 = gm_l7;
                            gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t39));
                            gm_t88rcucg1b7uk t41 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t36, t38, t40);
                            if (gm_unw.kind) {
                                goto gm_ld18_1;
                            }
                            gm_l8 = t41;
                            void * t42 = gm_l3;
                            gm_t88rcucg1b7uk t43 = gm_l8;
                            uint8_t t44 = gm_f_has_infer_3o82a0b(t42, GM_CONV(gm_csguankko4lmhd, t43));
                            if (t44) {
                                gm_l16 = ((uint8_t)1);
                            } else {
                                void * t45 = gm_l3;
                                gm_t88rcucg1b7uk t46 = gm_l8;
                                uint8_t t47 = gm_f_is_error_8k27gd1(t45, GM_CONV(gm_csguankko4lmhd, t46));
                                gm_l16 = t47;
                            }
                            uint8_t t48 = gm_l16;
                            if (t48) {
                                void * t49 = gm_l1;
                                gm_t88rcucg1b7uk t50 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t49));
                                F.ret = t50;
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                goto gm_ld18_1;
                            }
                            void * t51 = (void *)((uint8_t *)&F.l4);
                            gm_t88rcucg1b7uk t52 = gm_l8;
                            gm_b0_1 t53 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t51, t52);
                            if (gm_unw.kind) {
                                goto gm_ld18_1;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 139, 5);
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t54 = gm_l6;
                uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t55;
            }
        }
gm_lb2:;
        void * t56 = gm_l3;
        void * t57 = gm_l0;
        void * t58 = (void *)(((uint8_t *)t57) + 440);
        void * t59 = gm_l0;
        void * t60 = GM_LD(void *, (((uint8_t *)t59) + 384));
        void * t61 = gm_l1;
        gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t61));
        gm_t88rcucg1b7uk t63 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t58, t60, t62);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        uint8_t t64 = gm_f_has_infer_3o82a0b(t56, GM_CONV(gm_csguankko4lmhd, t63));
        if (t64) {
            void * t65 = gm_l1;
            gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t65));
            F.ret = t66;
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
            goto gm_ld18_1;
        }
        void * t67 = gm_l0;
        gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
        gm_t88rcucg1b7uk t70 = gm_f_join_type_cck70vp((void *)NULL, cx, NULL, t67, t69);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        gm_l9 = t70;
        void * t71 = gm_l0;
        void * t72 = (void *)(((uint8_t *)t71) + 440);
        void * t73 = gm_l0;
        void * t74 = GM_LD(void *, (((uint8_t *)t73) + 384));
        gm_t88rcucg1b7uk t75 = gm_l9;
        gm_t88rcucg1b7uk t76 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t72, t74, t75);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        gm_l10 = t76;
        gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_l11 = t77;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t78 = gm_l12;
                uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t80 = (t78 < t79);
                if (!t80) {
                    goto gm_lb7;
                }
                {
                    void * t81 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t83 = gm_l12;
                    {
                        {
                            gm_t88rcucg1b7uk t84 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t81) + (uintptr_t)t83 * 4));
                            gm_l13 = t84;
                            void * t85 = gm_l0;
                            void * t86 = (void *)(((uint8_t *)t85) + 440);
                            void * t87 = gm_l0;
                            void * t88 = GM_LD(void *, (((uint8_t *)t87) + 384));
                            gm_t88rcucg1b7uk t89 = gm_l13;
                            gm_t88rcucg1b7uk t90 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t86, t88, t89);
                            if (gm_unw.kind) {
                                goto gm_ld18_1;
                            }
                            gm_l14 = t90;
                            {
                                {
                                    gm_t88rcucg1b7uk t91 = gm_l14;
                                    gm_t88rcucg1b7uk t92 = gm_l10;
                                    uint8_t t93 = (!gm_eq9m6mvtmgde(((uint8_t *)&t91), ((uint8_t *)&t92)));
                                    if (!t93) {
                                        goto gm_lb13;
                                    }
                                    void * t94 = gm_l0;
                                    gm_t88rcucg1b7uk t95 = gm_l14;
                                    gm_t88rcucg1b7uk t96 = gm_l10;
                                    gm_f_coercion_steps_ibqvhta((void *)&gm_l18, (void *)NULL, cx, NULL, t94, t95, t96);
                                    if (gm_unw.kind) {
                                        goto gm_ld18_1;
                                    }
                                    {
                                        {
                                            uint8_t t97 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
                                            if (t97) {
                                                goto gm_lb15;
                                            }
                                            gm_l17 = ((uint8_t)1);
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        {
                                            gm_l17 = ((uint8_t)0);
                                            goto gm_lb14;
                                        }
gm_lb16:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 150, 28);
                                    }
gm_lb14:;
                                    uint8_t t98 = gm_l17;
                                    if (!t98) {
                                        goto gm_lb13;
                                    }
                                    void * t99 = gm_l1;
                                    gm_t88rcucg1b7uk t100 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t99));
                                    F.ret = t100;
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                    goto gm_ld18_1;
                                }
gm_lb13:;
                            }
gm_lb12:;
                            goto gm_lb10;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 148, 5);
                    }
gm_lb10:;
                }
gm_lb9:;
                uint64_t t101 = gm_l12;
                uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t102;
            }
        }
gm_lb7:;
        gm_t88rcucg1b7uk t103 = gm_l9;
        gm_l15 = t103;
    }
    {
        void * t105 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_q21h982(t105);
    }
    goto gm_ls106;
gm_ld18_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t108 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_q21h982(t108);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls106:;
gm_lb1:;
    gm_t88rcucg1b7uk t109 = gm_l15;
    F.ret = t109;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_join_members_97aedtg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_join_members_97aedtg F;
    void * gm_l0; /* cx */
    void * gm_l1; /* elem */
    gm_b16_8 gm_l2; /* members */
    void * gm_l3; /* tys */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    void * gm_l7; /* m */
    gm_t88rcucg1b7uk gm_l8; /* t */
    gm_t88rcucg1b7uk gm_l9; /* joined */
    gm_t88rcucg1b7uk gm_l10; /* jr */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_t88rcucg1b7uk gm_l13; /* t */
    gm_t88rcucg1b7uk gm_l14; /* r */
    GM_STACK_CHECK(&F, 751u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t88rcucg1b7uk gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_th2lqbo77pvsc gm_l18;
    {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
        void * t21 = (void *)(((uint8_t *)t20) + 8);
        gm_l3 = t21;
        gm_trqfvmjtt4sij t22;
        gm_f_list_nof7vfj_sso7d0d((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t22;
        void * t23 = (void *)((uint8_t *)&F.l4);
        void * t24 = gm_l1;
        gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t24));
        gm_b0_1 t26 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t23, t25);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        gm_b16_8 t27 = gm_l2;
        gm_l5 = t27;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t28 = gm_l6;
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t30 = (t28 < t29);
                if (!t30) {
                    goto gm_lb2;
                }
                {
                    void * t31 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t33 = gm_l6;
                    {
                        {
                            void * t34 = GM_LD(void *, (((uint8_t *)t31) + (uintptr_t)t33 * 8));
                            gm_l7 = t34;
                            void * t35 = gm_l0;
                            void * t36 = (void *)(((uint8_t *)t35) + 440);
                            void * t37 = gm_l0;
                            void * t38 = GM_LD(void *, (((uint8_t *)t37) + 384));
                            void * t39 = gm_l7;
                            gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t39));
                            gm_t88rcucg1b7uk t41 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t36, t38, t40);
                            if (gm_unw.kind) {
                                goto gm_ld18_1;
                            }
                            gm_l8 = t41;
                            void * t42 = gm_l3;
                            gm_t88rcucg1b7uk t43 = gm_l8;
                            uint8_t t44 = gm_f_has_infer_3o82a0b(t42, GM_CONV(gm_csguankko4lmhd, t43));
                            if (t44) {
                                gm_l16 = ((uint8_t)1);
                            } else {
                                void * t45 = gm_l3;
                                gm_t88rcucg1b7uk t46 = gm_l8;
                                uint8_t t47 = gm_f_is_error_8k27gd1(t45, GM_CONV(gm_csguankko4lmhd, t46));
                                gm_l16 = t47;
                            }
                            uint8_t t48 = gm_l16;
                            if (t48) {
                                void * t49 = gm_l1;
                                gm_t88rcucg1b7uk t50 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t49));
                                F.ret = t50;
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                goto gm_ld18_1;
                            }
                            void * t51 = (void *)((uint8_t *)&F.l4);
                            gm_t88rcucg1b7uk t52 = gm_l8;
                            gm_b0_1 t53 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t51, t52);
                            if (gm_unw.kind) {
                                goto gm_ld18_1;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 139, 5);
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t54 = gm_l6;
                uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t55;
            }
        }
gm_lb2:;
        void * t56 = gm_l3;
        void * t57 = gm_l0;
        void * t58 = (void *)(((uint8_t *)t57) + 440);
        void * t59 = gm_l0;
        void * t60 = GM_LD(void *, (((uint8_t *)t59) + 384));
        void * t61 = gm_l1;
        gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t61));
        gm_t88rcucg1b7uk t63 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t58, t60, t62);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        uint8_t t64 = gm_f_has_infer_3o82a0b(t56, GM_CONV(gm_csguankko4lmhd, t63));
        if (t64) {
            void * t65 = gm_l1;
            gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t65));
            F.ret = t66;
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
            goto gm_ld18_1;
        }
        void * t67 = gm_l0;
        gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
        gm_t88rcucg1b7uk t70 = gm_f_join_type_cck70vp_sso7d0d((void *)NULL, cx, NULL, t67, t69);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        gm_l9 = t70;
        void * t71 = gm_l0;
        void * t72 = (void *)(((uint8_t *)t71) + 440);
        void * t73 = gm_l0;
        void * t74 = GM_LD(void *, (((uint8_t *)t73) + 384));
        gm_t88rcucg1b7uk t75 = gm_l9;
        gm_t88rcucg1b7uk t76 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t72, t74, t75);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        gm_l10 = t76;
        gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_l11 = t77;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t78 = gm_l12;
                uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t80 = (t78 < t79);
                if (!t80) {
                    goto gm_lb7;
                }
                {
                    void * t81 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t83 = gm_l12;
                    {
                        {
                            gm_t88rcucg1b7uk t84 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t81) + (uintptr_t)t83 * 4));
                            gm_l13 = t84;
                            void * t85 = gm_l0;
                            void * t86 = (void *)(((uint8_t *)t85) + 440);
                            void * t87 = gm_l0;
                            void * t88 = GM_LD(void *, (((uint8_t *)t87) + 384));
                            gm_t88rcucg1b7uk t89 = gm_l13;
                            gm_t88rcucg1b7uk t90 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t86, t88, t89);
                            if (gm_unw.kind) {
                                goto gm_ld18_1;
                            }
                            gm_l14 = t90;
                            {
                                {
                                    gm_t88rcucg1b7uk t91 = gm_l14;
                                    gm_t88rcucg1b7uk t92 = gm_l10;
                                    uint8_t t93 = (!gm_eq9m6mvtmgde(((uint8_t *)&t91), ((uint8_t *)&t92)));
                                    if (!t93) {
                                        goto gm_lb13;
                                    }
                                    void * t94 = gm_l0;
                                    gm_t88rcucg1b7uk t95 = gm_l14;
                                    gm_t88rcucg1b7uk t96 = gm_l10;
                                    gm_f_coercion_steps_ibqvhta_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t94, t95, t96);
                                    if (gm_unw.kind) {
                                        goto gm_ld18_1;
                                    }
                                    {
                                        {
                                            uint8_t t97 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
                                            if (t97) {
                                                goto gm_lb15;
                                            }
                                            gm_l17 = ((uint8_t)1);
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        {
                                            gm_l17 = ((uint8_t)0);
                                            goto gm_lb14;
                                        }
gm_lb16:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 150, 28);
                                    }
gm_lb14:;
                                    uint8_t t98 = gm_l17;
                                    if (!t98) {
                                        goto gm_lb13;
                                    }
                                    void * t99 = gm_l1;
                                    gm_t88rcucg1b7uk t100 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t99));
                                    F.ret = t100;
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                    goto gm_ld18_1;
                                }
gm_lb13:;
                            }
gm_lb12:;
                            goto gm_lb10;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 148, 5);
                    }
gm_lb10:;
                }
gm_lb9:;
                uint64_t t101 = gm_l12;
                uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t102;
            }
        }
gm_lb7:;
        gm_t88rcucg1b7uk t103 = gm_l9;
        gm_l15 = t103;
    }
    {
        void * t105 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_q21h982(t105);
    }
    goto gm_ls106;
gm_ld18_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t108 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_q21h982(t108);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls106:;
gm_lb1:;
    gm_t88rcucg1b7uk t109 = gm_l15;
    F.ret = t109;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void * gm_f_local_91otra9(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) void * gm_f_local_v2g2tii(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_loop_with_pattern_d8vl0mj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_b16_8 a4, void * a5) {
    struct gm_fr_loop_with_pattern_d8vl0mj F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    void * gm_l3; /* item */
    gm_b16_8 gm_l4; /* cond */
    void * gm_l5; /* step */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_t08olq97rscn3 gm_l7; /* l */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_tl874t2atnlh3 gm_l13; /* sp */
    void * gm_l15; /* pat */
    gm_th2lqbo77pvsc gm_l16; /* label_name */
    gm_t08olq97rscn3 gm_l17; /* l */
    uint32_t gm_l18; /* id */
    void * gm_l19; /* body */
    void * gm_l21; /* m */
    void * gm_l23; /* lb */
    GM_STACK_CHECK(&F, 2110u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    void * t13 = gm_l1;
    gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t13) + 104));
    gm_l6 = t14;
    void * t15 = gm_l0;
    gm_b0_1 t16 = gm_f_push_scope_mu7j3lg((void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            {
                void * t17 = gm_l1;
                uint8_t t18 = (uint8_t)((((uint8_t *)t17))[32] != 0);
                if (!t18) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&gm_l7), ((uint8_t *)t17), 32);
            }
            {
                void * t19 = gm_l0;
                gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 16));
                gm_tcjjkn504rre8 t22;
                memset(&t22, 0, sizeof t22);
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)2ULL));
                gm_b0_1 t23 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t19, t20, &t22, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t24 = gm_l1;
        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 40));
        uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t24) + 40) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t26, gm_srclfnv05vuf0b8, 280, 16);
        memmove(((uint8_t *)&F.l8), (((uint8_t *)t25) + (uintptr_t)((uint64_t)0ULL) * 64), 64);
    }
    void * t27 = gm_l1;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 40) + 8));
    uint8_t t29 = (!(t28 == ((uint64_t)1ULL)));
    if (t29) {
        {
            gm_trqfvmjtt4sij t30;
            gm_f_list_ttksl9g((void *)&t30, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l9 = t30;
        }
        void * t31 = gm_l1;
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 40));
        gm_l10 = t32;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t33 = gm_l11;
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t35 = (t33 < t34);
                if (!t35) {
                    goto gm_lb3;
                }
                {
                    void * t36 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t38 = gm_l11;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l12), (((uint8_t *)t36) + (uintptr_t)t38 * 64), 64);
                            }
                            {
                                void * t39 = (void *)((uint8_t *)&F.l9);
                                gm_t1s75i08qtptd t40;
                                memset(&t40, 0, sizeof t40);
                                gm_tl874t2atnlh3 t41 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 48));
                                gm_tchftectkig9o t42 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l12));
                                gm_tadebv0hfcfqk t43;
                                GM_ST(uint32_t, (uint8_t *)&t43 + 116, 0);
                                GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t43 + 0), t40);
                                GM_ST(gm_tchftectkig9o, ((uint8_t *)&t43 + 40), t42);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t43 + 104), t41);
                                gm_b0_1 t44 = gm_f_push_l74t9rq((void *)NULL, cx, NULL, t39, &t43);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 283, 9);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t45 = gm_l11;
                uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t46;
            }
        }
gm_lb3:;
        void * t47 = gm_l1;
        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 40));
        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 40) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t49, gm_srclfnv05vuf0b8, 284, 25);
        gm_tl874t2atnlh3 t50 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t48) + (uintptr_t)((uint64_t)0ULL) * 64) + 48));
        void * t51 = gm_l1;
        void * t52 = GM_LD(void *, (((uint8_t *)t51) + 40));
        uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t51) + 40) + 8));
        void * t54 = gm_l1;
        uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t54) + 40) + 8));
        uint64_t x58 = t55;
        uint64_t r56 = (uint64_t)(x58 - ((uint64_t)1ULL)); bool o57 = r56 > x58;
        if (o57) gm_trap("integer overflow in `-`", gm_srclfnv05vuf0b8, 284, 48);
        uint64_t t59 = r56;
        if ((uintptr_t)t59 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t59, t53, gm_srclfnv05vuf0b8, 284, 41);
        gm_tl874t2atnlh3 t60 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t52) + (uintptr_t)t59 * 64) + 48));
        gm_tl874t2atnlh3 t61 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t50), GM_CONV(gm_cseahvg8v7p0vs, t60)));
        gm_l13 = t61;
        {
            void * t62 = gm_l1;
            void * t63 = GM_LD(void *, (((uint8_t *)t62) + 40));
            uint64_t t64 = GM_LD(uint64_t, ((((uint8_t *)t62) + 40) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t64, gm_srclfnv05vuf0b8, 285, 35);
            uint32_t t65 = GM_LD(uint32_t, (((uint8_t *)t63) + (uintptr_t)((uint64_t)0ULL) * 64));
            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
            gm_tl874t2atnlh3 t67 = gm_l13;
            gm_t672h5ilhuiqu t68;
            GM_ST(uint8_t, (uint8_t *)&t68 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t68 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t68 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t68 + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&t68 + 32, 0);
            GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)9ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&t68 + 8), t66);
            gm_tchftectkig9o t69;
            GM_ST(uint32_t, (uint8_t *)&t69 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t69 + 60, 0);
            GM_ST(uint32_t, ((uint8_t *)&t69 + 0), t65);
            GM_ST(gm_t672h5ilhuiqu, ((uint8_t *)&t69 + 8), t68);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t69 + 48), t67);
            F.l8 = t69;
        }
    }
    {
        gm_trqfvmjtt4sij t70;
        gm_f_list_6l26q4a((void *)&t70, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t70;
    }
    void * t71 = gm_l0;
    void * t72 = (void *)((uint8_t *)&F.l8);
    gm_t88rcucg1b7uk t73 = gm_l2;
    void * t74 = (void *)((uint8_t *)&F.l14);
    gm_t9qkh0rsooc8d t75;
    GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)1ULL));
    void * t76 = gm_f_pattern_5gn6kid((void *)NULL, cx, NULL, t71, t72, t73, t75, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t76;
    {
        {
            void * t77 = gm_l0;
            void * t78 = GM_LD(void *, (((uint8_t *)t77) + 384));
            void * t79 = (void *)(((uint8_t *)t78) + 8);
            gm_t88rcucg1b7uk t80 = gm_l2;
            uint8_t t81 = gm_f_is_error_8k27gd1(t79, GM_CONV(gm_csguankko4lmhd, t80));
            uint8_t t82 = (uint8_t)!t81;
            if (!t82) {
                goto gm_lb9;
            }
            void * t83 = gm_l0;
            void * t84 = GM_LD(void *, (((uint8_t *)t83) + 384));
            void * t85 = gm_l15;
            uint8_t t86 = gm_f_irrefutable_lpkmeii((void *)NULL, cx, NULL, t84, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t87 = (uint8_t)!t86;
            if (!t87) {
                goto gm_lb9;
            }
            void * t88 = gm_l0;
            gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l8) + 48));
            gm_b16_8 t90;
            GM_ST(void *, (uint8_t *)&t90, (void *)(gm_so4k586t2v79t));
            GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(63));
            gm_b0_1 t91 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t88, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    void * t92 = gm_l0;
    void * t93 = (void *)((uint8_t *)&F.l14);
    gm_b0_1 t94 = gm_f_declare_binds_rk1ncsj((void *)NULL, cx, NULL, t92, t93);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memset(&gm_l16, 0, sizeof gm_l16);
    }
    {
        {
            {
                void * t95 = gm_l1;
                uint8_t t96 = (uint8_t)((((uint8_t *)t95))[32] != 0);
                if (!t96) {
                    goto gm_lb11;
                }
                memmove(((uint8_t *)&gm_l17), ((uint8_t *)t95), 32);
            }
            {
                gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l16), t97);
                ((uint8_t *)&gm_l16)[16] = 1;
            }
            goto gm_lb10;
        }
gm_lb11:;
    }
gm_lb10:;
    {
        void * t98 = gm_l0;
        void * t99 = gm_l0;
        void * t100 = GM_LD(void *, (((uint8_t *)t99) + 384));
        void * t101 = (void *)(((uint8_t *)t100) + 8);
        gm_th2lqbo77pvsc t102 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l16));
        gm_t88rcucg1b7uk t103 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t101);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t1qr0p6kln6tf t104;
        GM_ST(uint8_t, (uint8_t *)&t104 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t104 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t104 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t104 + 4), t103);
        uint32_t t105 = gm_f_new_label_3207tcb((void *)NULL, cx, NULL, t98, &t102, ((uint8_t)1), t104);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t105;
    }
    void * t106 = gm_l0;
    void * t107 = gm_l1;
    void * t108 = (void *)(((uint8_t *)t107) + 64);
    void * t109 = gm_f_block_q09sn1p((void *)NULL, cx, NULL, t106, t108, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l19 = t109;
    {
        void * t110 = gm_l0;
        void * t111 = (void *)(((uint8_t *)t110) + 104);
        gm_te5gbhu3us3k4 t112;
        gm_f_pop_ruvva9t((void *)&t112, t111);
    }
    void * t113 = gm_l0;
    uint32_t t114 = gm_l18;
    uint8_t t115 = gm_f_forget_label_breaks_vl4mn72(t113, t114);
    void * t116 = gm_l0;
    gm_f_pop_scope_g5j7o4e(t116);
    {
        gm_trqfvmjtt4sij t117;
        gm_f_list_58nr42v_2((void *)&t117, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l20 = t117;
    }
    {
        void * t118 = (void *)((uint8_t *)&F.l20);
        void * t119 = gm_l15;
        void * t120 = gm_l19;
        gm_tbbqefuhv2r8h t121;
        GM_ST(void *, ((uint8_t *)&t121 + 0), t119);
        GM_ST(void *, ((uint8_t *)&t121 + 8), ((void *)0));
        GM_ST(void *, ((uint8_t *)&t121 + 16), t120);
        gm_b0_1 t122 = gm_f_push_bpovr2k_2((void *)NULL, cx, NULL, t118, &t121);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t123 = gm_l0;
        void * t124 = GM_LD(void *, (((uint8_t *)t123) + 384));
        void * t125 = (void *)(((uint8_t *)t124) + 8);
        gm_t88rcucg1b7uk t126 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t125);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t127 = gm_l3;
        gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
        gm_tkaapcii86udk t129;
        GM_ST(void *, ((uint8_t *)&t129 + 0), t127);
        GM_ST(gm_b16_8, ((uint8_t *)&t129 + 8), t128);
        gm_tl874t2atnlh3 t130 = gm_l6;
        gm_t2utdmquh0c0o t131;
        memset(&t131, 0, sizeof t131);
        GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)45ULL));
        GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t131 + 8), t129);
        void * t132 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t126, &t131, t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t132;
    }
    {
        gm_trqfvmjtt4sij t133;
        gm_f_list_ir0h3tc_2((void *)&t133, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l22 = t133;
    }
    {
        void * t134 = (void *)((uint8_t *)&F.l22);
        void * t135 = gm_l21;
        gm_trcmmd12cefb1 t136;
        GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t136 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t136 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t136 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t136 + 8), t135);
        gm_b0_1 t137 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t134, &t136);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t138 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
        gm_tl874t2atnlh3 t139 = gm_l6;
        gm_tgabaikr08mjg t140;
        GM_ST(uint32_t, (uint8_t *)&t140 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 0), t138);
        GM_ST(void *, ((uint8_t *)&t140 + 16), ((void *)0));
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t140 + 24), t139);
        void * t141 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t140, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k1ci04hg3pd)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l23 = t141;
    }
    {
        void * t142 = gm_l0;
        void * t143 = GM_LD(void *, (((uint8_t *)t142) + 384));
        void * t144 = (void *)(((uint8_t *)t143) + 8);
        gm_t88rcucg1b7uk t145 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t144);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t146 = gm_l18;
        gm_b16_8 t147 = gm_l4;
        void * t148 = gm_l23;
        void * t149 = gm_l5;
        gm_t710lsrq1m8gk t150;
        GM_ST(uint32_t, (uint8_t *)&t150 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t150 + 0), t146);
        GM_ST(gm_b16_8, ((uint8_t *)&t150 + 8), t147);
        GM_ST(void *, ((uint8_t *)&t150 + 24), t148);
        GM_ST(void *, ((uint8_t *)&t150 + 32), t149);
        gm_tl874t2atnlh3 t151 = gm_l6;
        gm_t2utdmquh0c0o t152;
        GM_ST(uint8_t, (uint8_t *)&t152 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t152 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t152 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t152 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t152 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t152 + 0), ((uint8_t)49ULL));
        GM_ST(gm_t710lsrq1m8gk, ((uint8_t *)&t152 + 8), t150);
        void * t153 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t145, &t152, t151);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t153;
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
__attribute__((aligned(4))) void * gm_f_loop_with_pattern_d8vl0mj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_b16_8 a4, void * a5) {
    struct gm_fr_loop_with_pattern_d8vl0mj F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    void * gm_l3; /* item */
    gm_b16_8 gm_l4; /* cond */
    void * gm_l5; /* step */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_t08olq97rscn3 gm_l7; /* l */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_tl874t2atnlh3 gm_l13; /* sp */
    void * gm_l15; /* pat */
    gm_th2lqbo77pvsc gm_l16; /* label_name */
    gm_t08olq97rscn3 gm_l17; /* l */
    uint32_t gm_l18; /* id */
    void * gm_l19; /* body */
    void * gm_l21; /* m */
    void * gm_l23; /* lb */
    GM_STACK_CHECK(&F, 2110u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    void * t13 = gm_l1;
    gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t13) + 104));
    gm_l6 = t14;
    void * t15 = gm_l0;
    gm_b0_1 t16 = gm_f_push_scope_mu7j3lg_sso7d0d((void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            {
                void * t17 = gm_l1;
                uint8_t t18 = (uint8_t)((((uint8_t *)t17))[32] != 0);
                if (!t18) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&gm_l7), ((uint8_t *)t17), 32);
            }
            {
                void * t19 = gm_l0;
                gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 16));
                gm_tcjjkn504rre8 t22;
                memset(&t22, 0, sizeof t22);
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)2ULL));
                gm_b0_1 t23 = gm_f_declare_3l5mhoj_sso7d0d((void *)NULL, cx, NULL, t19, t20, &t22, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t24 = gm_l1;
        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 40));
        uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t24) + 40) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t26, gm_srclfnv05vuf0b8, 280, 16);
        memmove(((uint8_t *)&F.l8), (((uint8_t *)t25) + (uintptr_t)((uint64_t)0ULL) * 64), 64);
    }
    void * t27 = gm_l1;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 40) + 8));
    uint8_t t29 = (!(t28 == ((uint64_t)1ULL)));
    if (t29) {
        {
            gm_trqfvmjtt4sij t30;
            gm_f_list_ttksl9g_sso7d0d((void *)&t30, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l9 = t30;
        }
        void * t31 = gm_l1;
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 40));
        gm_l10 = t32;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t33 = gm_l11;
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t35 = (t33 < t34);
                if (!t35) {
                    goto gm_lb3;
                }
                {
                    void * t36 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t38 = gm_l11;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l12), (((uint8_t *)t36) + (uintptr_t)t38 * 64), 64);
                            }
                            {
                                void * t39 = (void *)((uint8_t *)&F.l9);
                                gm_t1s75i08qtptd t40;
                                memset(&t40, 0, sizeof t40);
                                gm_tl874t2atnlh3 t41 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 48));
                                gm_tchftectkig9o t42 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l12));
                                gm_tadebv0hfcfqk t43;
                                GM_ST(uint32_t, (uint8_t *)&t43 + 116, 0);
                                GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t43 + 0), t40);
                                GM_ST(gm_tchftectkig9o, ((uint8_t *)&t43 + 40), t42);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t43 + 104), t41);
                                gm_b0_1 t44 = gm_f_push_l74t9rq_sso7d0d((void *)NULL, cx, NULL, t39, &t43);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 283, 9);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t45 = gm_l11;
                uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t46;
            }
        }
gm_lb3:;
        void * t47 = gm_l1;
        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 40));
        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 40) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t49, gm_srclfnv05vuf0b8, 284, 25);
        gm_tl874t2atnlh3 t50 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t48) + (uintptr_t)((uint64_t)0ULL) * 64) + 48));
        void * t51 = gm_l1;
        void * t52 = GM_LD(void *, (((uint8_t *)t51) + 40));
        uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t51) + 40) + 8));
        void * t54 = gm_l1;
        uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t54) + 40) + 8));
        uint64_t x58 = t55;
        uint64_t r56 = (uint64_t)(x58 - ((uint64_t)1ULL)); bool o57 = r56 > x58;
        if (o57) gm_trap("integer overflow in `-`", gm_srclfnv05vuf0b8, 284, 48);
        uint64_t t59 = r56;
        if ((uintptr_t)t59 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t59, t53, gm_srclfnv05vuf0b8, 284, 41);
        gm_tl874t2atnlh3 t60 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t52) + (uintptr_t)t59 * 64) + 48));
        gm_tl874t2atnlh3 t61 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t50), GM_CONV(gm_cseahvg8v7p0vs, t60)));
        gm_l13 = t61;
        {
            void * t62 = gm_l1;
            void * t63 = GM_LD(void *, (((uint8_t *)t62) + 40));
            uint64_t t64 = GM_LD(uint64_t, ((((uint8_t *)t62) + 40) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t64, gm_srclfnv05vuf0b8, 285, 35);
            uint32_t t65 = GM_LD(uint32_t, (((uint8_t *)t63) + (uintptr_t)((uint64_t)0ULL) * 64));
            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
            gm_tl874t2atnlh3 t67 = gm_l13;
            gm_t672h5ilhuiqu t68;
            GM_ST(uint8_t, (uint8_t *)&t68 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t68 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t68 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t68 + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&t68 + 32, 0);
            GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)9ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&t68 + 8), t66);
            gm_tchftectkig9o t69;
            GM_ST(uint32_t, (uint8_t *)&t69 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t69 + 60, 0);
            GM_ST(uint32_t, ((uint8_t *)&t69 + 0), t65);
            GM_ST(gm_t672h5ilhuiqu, ((uint8_t *)&t69 + 8), t68);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t69 + 48), t67);
            F.l8 = t69;
        }
    }
    {
        gm_trqfvmjtt4sij t70;
        gm_f_list_6l26q4a_sso7d0d((void *)&t70, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t70;
    }
    void * t71 = gm_l0;
    void * t72 = (void *)((uint8_t *)&F.l8);
    gm_t88rcucg1b7uk t73 = gm_l2;
    void * t74 = (void *)((uint8_t *)&F.l14);
    gm_t9qkh0rsooc8d t75;
    GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)1ULL));
    void * t76 = gm_f_pattern_5gn6kid_sso7d0d((void *)NULL, cx, NULL, t71, t72, t73, t75, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t76;
    {
        {
            void * t77 = gm_l0;
            void * t78 = GM_LD(void *, (((uint8_t *)t77) + 384));
            void * t79 = (void *)(((uint8_t *)t78) + 8);
            gm_t88rcucg1b7uk t80 = gm_l2;
            uint8_t t81 = gm_f_is_error_8k27gd1(t79, GM_CONV(gm_csguankko4lmhd, t80));
            uint8_t t82 = (uint8_t)!t81;
            if (!t82) {
                goto gm_lb9;
            }
            void * t83 = gm_l0;
            void * t84 = GM_LD(void *, (((uint8_t *)t83) + 384));
            void * t85 = gm_l15;
            uint8_t t86 = gm_f_irrefutable_lpkmeii_sso7d0d((void *)NULL, cx, NULL, t84, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t87 = (uint8_t)!t86;
            if (!t87) {
                goto gm_lb9;
            }
            void * t88 = gm_l0;
            gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l8) + 48));
            gm_b16_8 t90;
            GM_ST(void *, (uint8_t *)&t90, (void *)(gm_so4k586t2v79t));
            GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(63));
            gm_b0_1 t91 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t88, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    void * t92 = gm_l0;
    void * t93 = (void *)((uint8_t *)&F.l14);
    gm_b0_1 t94 = gm_f_declare_binds_rk1ncsj_sso7d0d((void *)NULL, cx, NULL, t92, t93);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memset(&gm_l16, 0, sizeof gm_l16);
    }
    {
        {
            {
                void * t95 = gm_l1;
                uint8_t t96 = (uint8_t)((((uint8_t *)t95))[32] != 0);
                if (!t96) {
                    goto gm_lb11;
                }
                memmove(((uint8_t *)&gm_l17), ((uint8_t *)t95), 32);
            }
            {
                gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l16), t97);
                ((uint8_t *)&gm_l16)[16] = 1;
            }
            goto gm_lb10;
        }
gm_lb11:;
    }
gm_lb10:;
    {
        void * t98 = gm_l0;
        void * t99 = gm_l0;
        void * t100 = GM_LD(void *, (((uint8_t *)t99) + 384));
        void * t101 = (void *)(((uint8_t *)t100) + 8);
        gm_th2lqbo77pvsc t102 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l16));
        gm_t88rcucg1b7uk t103 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t101);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t1qr0p6kln6tf t104;
        GM_ST(uint8_t, (uint8_t *)&t104 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t104 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t104 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t104 + 4), t103);
        uint32_t t105 = gm_f_new_label_3207tcb_sso7d0d((void *)NULL, cx, NULL, t98, &t102, ((uint8_t)1), t104);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t105;
    }
    void * t106 = gm_l0;
    void * t107 = gm_l1;
    void * t108 = (void *)(((uint8_t *)t107) + 64);
    void * t109 = gm_f_block_q09sn1p_sso7d0d((void *)NULL, cx, NULL, t106, t108, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l19 = t109;
    {
        void * t110 = gm_l0;
        void * t111 = (void *)(((uint8_t *)t110) + 104);
        gm_te5gbhu3us3k4 t112;
        gm_f_pop_ruvva9t((void *)&t112, t111);
    }
    void * t113 = gm_l0;
    uint32_t t114 = gm_l18;
    uint8_t t115 = gm_f_forget_label_breaks_vl4mn72(t113, t114);
    void * t116 = gm_l0;
    gm_f_pop_scope_g5j7o4e(t116);
    {
        gm_trqfvmjtt4sij t117;
        gm_f_list_58nr42v_2_sso7d0d((void *)&t117, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l20 = t117;
    }
    {
        void * t118 = (void *)((uint8_t *)&F.l20);
        void * t119 = gm_l15;
        void * t120 = gm_l19;
        gm_tbbqefuhv2r8h t121;
        GM_ST(void *, ((uint8_t *)&t121 + 0), t119);
        GM_ST(void *, ((uint8_t *)&t121 + 8), ((void *)0));
        GM_ST(void *, ((uint8_t *)&t121 + 16), t120);
        gm_b0_1 t122 = gm_f_push_bpovr2k_2_sso7d0d((void *)NULL, cx, NULL, t118, &t121);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t123 = gm_l0;
        void * t124 = GM_LD(void *, (((uint8_t *)t123) + 384));
        void * t125 = (void *)(((uint8_t *)t124) + 8);
        gm_t88rcucg1b7uk t126 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t125);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t127 = gm_l3;
        gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
        gm_tkaapcii86udk t129;
        GM_ST(void *, ((uint8_t *)&t129 + 0), t127);
        GM_ST(gm_b16_8, ((uint8_t *)&t129 + 8), t128);
        gm_tl874t2atnlh3 t130 = gm_l6;
        gm_t2utdmquh0c0o t131;
        memset(&t131, 0, sizeof t131);
        GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)45ULL));
        GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t131 + 8), t129);
        void * t132 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t126, &t131, t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t132;
    }
    {
        gm_trqfvmjtt4sij t133;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t133, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l22 = t133;
    }
    {
        void * t134 = (void *)((uint8_t *)&F.l22);
        void * t135 = gm_l21;
        gm_trcmmd12cefb1 t136;
        GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t136 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t136 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t136 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t136 + 8), t135);
        gm_b0_1 t137 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t134, &t136);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t138 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
        gm_tl874t2atnlh3 t139 = gm_l6;
        gm_tgabaikr08mjg t140;
        GM_ST(uint32_t, (uint8_t *)&t140 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 0), t138);
        GM_ST(void *, ((uint8_t *)&t140 + 16), ((void *)0));
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t140 + 24), t139);
        void * t141 = gm_f_new_dsbahke_sso7d0d((void *)NULL, cx, NULL, &t140, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k1ci04hg3pd)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l23 = t141;
    }
    {
        void * t142 = gm_l0;
        void * t143 = GM_LD(void *, (((uint8_t *)t142) + 384));
        void * t144 = (void *)(((uint8_t *)t143) + 8);
        gm_t88rcucg1b7uk t145 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t144);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t146 = gm_l18;
        gm_b16_8 t147 = gm_l4;
        void * t148 = gm_l23;
        void * t149 = gm_l5;
        gm_t710lsrq1m8gk t150;
        GM_ST(uint32_t, (uint8_t *)&t150 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t150 + 0), t146);
        GM_ST(gm_b16_8, ((uint8_t *)&t150 + 8), t147);
        GM_ST(void *, ((uint8_t *)&t150 + 24), t148);
        GM_ST(void *, ((uint8_t *)&t150 + 32), t149);
        gm_tl874t2atnlh3 t151 = gm_l6;
        gm_t2utdmquh0c0o t152;
        GM_ST(uint8_t, (uint8_t *)&t152 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t152 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t152 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t152 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t152 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t152 + 0), ((uint8_t)49ULL));
        GM_ST(gm_t710lsrq1m8gk, ((uint8_t *)&t152 + 8), t150);
        void * t153 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t145, &t152, t151);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t153;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_note_qualified_member_440fm4s(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_note_qualified_member_440fm4s F;
    void * gm_l0; /* cx */
    void * gm_l1; /* m */
    gm_t88rcucg1b7uk gm_l2; /* et */
    void * gm_l3; /* base */
    gm_t08olq97rscn3 gm_l4; /* name */
    gm_t88rcucg1b7uk gm_l5; /* t */
    uint32_t gm_l6; /* adt */
    gm_t2p74ki8sl4an gm_l7; /* found */
    GM_STACK_CHECK(&F, 504u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l8;
    gm_tf5srh4mp4b3i gm_l9;
    gm_tkn42u7na3t81 gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    gm_tf5srh4mp4b3i gm_l14;
    {
        {
            void * t12 = gm_l1;
            uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)21ULL));
            if (!t14) {
                goto gm_lb2;
            }
            void * t15 = GM_LD(void *, ((((uint8_t *)t12) + 8) + 8));
            gm_l3 = t15;
            memmove(((uint8_t *)&gm_l4), (((((uint8_t *)t12) + 8) + 8) + 8), 32);
            void * t16 = gm_l0;
            void * t17 = gm_l3;
            gm_tf5srh4mp4b3i t18 = gm_f_module_of_n0d5f6n((void *)NULL, cx, NULL, t16, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t18;
            {
                {
                    uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
                    if (t19) {
                        goto gm_lb4;
                    }
                    gm_l8 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l8 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 423, 8);
            }
gm_lb3:;
            uint8_t t20 = gm_l8;
            if (t20) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t21 = gm_l0;
            void * t22 = gm_l3;
            gm_tkn42u7na3t81 t23 = gm_f_type_of_name_oqtujpn((void *)NULL, cx, NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t23;
            uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
            if (t24) {
                gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l10));
                gm_l5 = t25;
            } else {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                {
                    {
                        void * t26 = gm_l0;
                        void * t27 = GM_LD(void *, (((uint8_t *)t26) + 384));
                        void * t28 = (void *)(((uint8_t *)t27) + 8);
                        gm_t88rcucg1b7uk t29 = gm_l5;
                        gm_f_kind_jcnt4hm((void *)&gm_l11, t28, GM_CONV(gm_csguankko4lmhd, t29));
                    }
                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                    uint8_t t31 = (uint8_t)(t30 == ((uint8_t)17ULL));
                    if (!t31) {
                        goto gm_lb7;
                    }
                    uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&gm_l11) + 8));
                    gm_l6 = t32;
                    gm_t88rcucg1b7uk t33 = gm_l5;
                    gm_t88rcucg1b7uk t34 = gm_l2;
                    uint8_t t35 = (!gm_eq9m6mvtmgde(((uint8_t *)&t33), ((uint8_t *)&t34)));
                    if (t35) {
                        gm_l12 = ((uint8_t)1);
                    } else {
                        void * t36 = gm_l0;
                        uint32_t t37 = gm_l6;
                        gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                        gm_tf5srh4mp4b3i t39 = gm_f_type_member_94v4i31((void *)NULL, cx, NULL, t36, t37, t38);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l14 = t39;
                        {
                            {
                                uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
                                if (t40) {
                                    goto gm_lb9;
                                }
                                gm_l13 = ((uint8_t)0);
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                gm_l13 = ((uint8_t)1);
                                goto gm_lb8;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 426, 23);
                        }
gm_lb8:;
                        uint8_t t41 = gm_l13;
                        gm_l12 = t41;
                    }
                    uint8_t t42 = gm_l12;
                    if (t42) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t43 = gm_l1;
                        gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t43) + 80));
                        void * t45 = gm_l1;
                        uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)t45) + 80));
                        void * t47 = gm_l3;
                        uint32_t t48 = GM_LD(uint32_t, ((((uint8_t *)t47) + 80) + 4));
                        uint32_t t49 = GM_LD(uint32_t, ((((uint8_t *)&gm_l4) + 16) + 4));
                        gm_tl874t2atnlh3 t50;
                        GM_ST(uint32_t, ((uint8_t *)&t50 + 0), t46);
                        GM_ST(uint32_t, ((uint8_t *)&t50 + 4), t48);
                        GM_ST(uint32_t, ((uint8_t *)&t50 + 8), t49);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l7 + 0), t44);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l7 + 12), t50);
                    }
                    {
                        void * t51 = gm_l0;
                        void * t52 = GM_LD(void *, (((uint8_t *)t51) + 384));
                        gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)t52) + 3384));
                        gm_t2p74ki8sl4an t54 = GM_LD(gm_t2p74ki8sl4an, ((uint8_t *)&gm_l7));
                        uint8_t t55 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t53) + 8)); i++) if (gm_eq9opt703bs7(((uint8_t *)GM_LD(void *, ((uint8_t *)&t53))) + i * 24, ((uint8_t *)&t54))) { t55 = 1; break; }
                        uint8_t t56 = (uint8_t)(!t55);
                        if (t56) {
                            void * t57 = gm_l0;
                            void * t58 = GM_LD(void *, (((uint8_t *)t57) + 384));
                            void * t59 = (void *)(((uint8_t *)t58) + 3384);
                            gm_b0_1 t60 = gm_f_push_qmsa0in((void *)NULL, cx, NULL, t59, &(*(gm_t2p74ki8sl4an *)((uint8_t *)&gm_l7)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb6:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_note_qualified_member_440fm4s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_note_qualified_member_440fm4s F;
    void * gm_l0; /* cx */
    void * gm_l1; /* m */
    gm_t88rcucg1b7uk gm_l2; /* et */
    void * gm_l3; /* base */
    gm_t08olq97rscn3 gm_l4; /* name */
    gm_t88rcucg1b7uk gm_l5; /* t */
    uint32_t gm_l6; /* adt */
    gm_t2p74ki8sl4an gm_l7; /* found */
    GM_STACK_CHECK(&F, 504u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l8;
    gm_tf5srh4mp4b3i gm_l9;
    gm_tkn42u7na3t81 gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    gm_tf5srh4mp4b3i gm_l14;
    {
        {
            void * t12 = gm_l1;
            uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)21ULL));
            if (!t14) {
                goto gm_lb2;
            }
            void * t15 = GM_LD(void *, ((((uint8_t *)t12) + 8) + 8));
            gm_l3 = t15;
            memmove(((uint8_t *)&gm_l4), (((((uint8_t *)t12) + 8) + 8) + 8), 32);
            void * t16 = gm_l0;
            void * t17 = gm_l3;
            gm_tf5srh4mp4b3i t18 = gm_f_module_of_n0d5f6n_sso7d0d((void *)NULL, cx, NULL, t16, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t18;
            {
                {
                    uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
                    if (t19) {
                        goto gm_lb4;
                    }
                    gm_l8 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l8 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 423, 8);
            }
gm_lb3:;
            uint8_t t20 = gm_l8;
            if (t20) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t21 = gm_l0;
            void * t22 = gm_l3;
            gm_tkn42u7na3t81 t23 = gm_f_type_of_name_oqtujpn_sso7d0d((void *)NULL, cx, NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t23;
            uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
            if (t24) {
                gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l10));
                gm_l5 = t25;
            } else {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                {
                    {
                        void * t26 = gm_l0;
                        void * t27 = GM_LD(void *, (((uint8_t *)t26) + 384));
                        void * t28 = (void *)(((uint8_t *)t27) + 8);
                        gm_t88rcucg1b7uk t29 = gm_l5;
                        gm_f_kind_jcnt4hm((void *)&gm_l11, t28, GM_CONV(gm_csguankko4lmhd, t29));
                    }
                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                    uint8_t t31 = (uint8_t)(t30 == ((uint8_t)17ULL));
                    if (!t31) {
                        goto gm_lb7;
                    }
                    uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&gm_l11) + 8));
                    gm_l6 = t32;
                    gm_t88rcucg1b7uk t33 = gm_l5;
                    gm_t88rcucg1b7uk t34 = gm_l2;
                    uint8_t t35 = (!gm_eq9m6mvtmgde(((uint8_t *)&t33), ((uint8_t *)&t34)));
                    if (t35) {
                        gm_l12 = ((uint8_t)1);
                    } else {
                        void * t36 = gm_l0;
                        uint32_t t37 = gm_l6;
                        gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                        gm_tf5srh4mp4b3i t39 = gm_f_type_member_94v4i31_sso7d0d((void *)NULL, cx, NULL, t36, t37, t38);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l14 = t39;
                        {
                            {
                                uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
                                if (t40) {
                                    goto gm_lb9;
                                }
                                gm_l13 = ((uint8_t)0);
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                gm_l13 = ((uint8_t)1);
                                goto gm_lb8;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 426, 23);
                        }
gm_lb8:;
                        uint8_t t41 = gm_l13;
                        gm_l12 = t41;
                    }
                    uint8_t t42 = gm_l12;
                    if (t42) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t43 = gm_l1;
                        gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t43) + 80));
                        void * t45 = gm_l1;
                        uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)t45) + 80));
                        void * t47 = gm_l3;
                        uint32_t t48 = GM_LD(uint32_t, ((((uint8_t *)t47) + 80) + 4));
                        uint32_t t49 = GM_LD(uint32_t, ((((uint8_t *)&gm_l4) + 16) + 4));
                        gm_tl874t2atnlh3 t50;
                        GM_ST(uint32_t, ((uint8_t *)&t50 + 0), t46);
                        GM_ST(uint32_t, ((uint8_t *)&t50 + 4), t48);
                        GM_ST(uint32_t, ((uint8_t *)&t50 + 8), t49);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l7 + 0), t44);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l7 + 12), t50);
                    }
                    {
                        void * t51 = gm_l0;
                        void * t52 = GM_LD(void *, (((uint8_t *)t51) + 384));
                        gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)t52) + 3384));
                        gm_t2p74ki8sl4an t54 = GM_LD(gm_t2p74ki8sl4an, ((uint8_t *)&gm_l7));
                        uint8_t t55 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t53) + 8)); i++) if (gm_eq9opt703bs7(((uint8_t *)GM_LD(void *, ((uint8_t *)&t53))) + i * 24, ((uint8_t *)&t54))) { t55 = 1; break; }
                        uint8_t t56 = (uint8_t)(!t55);
                        if (t56) {
                            void * t57 = gm_l0;
                            void * t58 = GM_LD(void *, (((uint8_t *)t57) + 384));
                            void * t59 = (void *)(((uint8_t *)t58) + 3384);
                            gm_b0_1 t60 = gm_f_push_qmsa0in_sso7d0d((void *)NULL, cx, NULL, t59, &(*(gm_t2p74ki8sl4an *)((uint8_t *)&gm_l7)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb6:;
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
__attribute__((aligned(4))) void * gm_f_range_loop_44fv3au(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, gm_t88rcucg1b7uk a4, uint8_t a5) {
    struct gm_fr_range_loop_44fv3au F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    void * gm_l2; /* lo */
    void * gm_l3; /* hi */
    gm_t88rcucg1b7uk gm_l4; /* elem */
    uint8_t gm_l5; /* inclusive */
    gm_t88rcucg1b7uk gm_l7; /* b */
    uint32_t gm_l8; /* hi_t */
    uint32_t gm_l9; /* i */
    gm_closure gm_l10; /* local */
    uint32_t gm_l12; /* going */
    void * gm_l13; /* at_end */
    void * gm_l17; /* step */
    void * gm_l19; /* lp */
    GM_STACK_CHECK(&F, 2365u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    void * t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t2) + 104));
    F.l6 = t3;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_t88rcucg1b7uk t7 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t7;
    void * t8 = gm_l0;
    gm_t88rcucg1b7uk t9 = gm_l4;
    gm_tl874t2atnlh3 t10 = F.l6;
    uint32_t t11 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t8, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t11;
    void * t12 = gm_l0;
    gm_t88rcucg1b7uk t13 = gm_l4;
    gm_tl874t2atnlh3 t14 = F.l6;
    uint32_t t15 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t12, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t15;
    gm_closure t16 = ((gm_closure){(void *)gm_f_local_v2g2tii, (void *)&F.h, cx});
    gm_l10 = t16;
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_ir0h3tc_2((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t17;
    }
    {
        void * t18 = (void *)((uint8_t *)&F.l11);
        uint32_t t19 = gm_l9;
        void * t20 = gm_l2;
        gm_ttggq7ng4kp3p t21;
        GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t19);
        GM_ST(void *, ((uint8_t *)&t21 + 8), t20);
        gm_trcmmd12cefb1 t22;
        GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t22 + 8), t21);
        gm_b0_1 t23 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t18, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t24 = (void *)((uint8_t *)&F.l11);
        uint32_t t25 = gm_l8;
        void * t26 = gm_l3;
        gm_ttggq7ng4kp3p t27;
        GM_ST(uint32_t, (uint8_t *)&t27 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t27 + 0), t25);
        GM_ST(void *, ((uint8_t *)&t27 + 8), t26);
        gm_trcmmd12cefb1 t28;
        GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t28 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t28 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t28 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t28 + 8), t27);
        gm_b0_1 t29 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t24, &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t30 = gm_l5;
    uint8_t t31 = (uint8_t)!t30;
    if (t31) {
        void * t32 = (void *)((uint8_t *)&F.l11);
        void * t33 = gm_l0;
        void * t34 = gm_l1;
        gm_t88rcucg1b7uk t35 = gm_l4;
        uint32_t t36 = gm_l9;
        gm_t88rcucg1b7uk t37 = gm_l4;
        gm_closure t38 = gm_l10;
        uint32_t t39 = gm_l8;
        gm_t88rcucg1b7uk t40 = gm_l4;
        gm_closure t41 = t38;
        gm_node *ccx42 = t41.cx;
        gm_node cn43; { gm_node *f = gm_find(cx, 587034433); if (f) { cn43 = *f; cn43.next = ccx42; ccx42 = &cn43; } }
        void * t44 = t41.code;
        void * t45;
        if (GM_PTR_TAGGED(t44)) {
            t45 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t44))(t39, GM_CONV(gm_csguankko4lmhd, t40));
        } else {
            t45 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t44)(t41.env, ccx42, NULL, t39, t40);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t46 = gm_l10;
        uint32_t t47 = gm_l9;
        gm_t88rcucg1b7uk t48 = gm_l4;
        gm_closure t49 = t46;
        gm_node *ccx50 = t49.cx;
        gm_node cn51; { gm_node *f = gm_find(cx, 587034433); if (f) { cn51 = *f; cn51.next = ccx50; ccx50 = &cn51; } }
        void * t52 = t49.code;
        void * t53;
        if (GM_PTR_TAGGED(t52)) {
            t53 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t52))(t47, GM_CONV(gm_csguankko4lmhd, t48));
        } else {
            t53 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t52)(t49.env, ccx50, NULL, t47, t48);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t54 = gm_f_counting_loop_s4u2ugd((void *)NULL, cx, NULL, t33, t34, t35, t36, t37, t45, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trcmmd12cefb1 t55;
        GM_ST(uint8_t, (uint8_t *)&t55 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t55 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t55 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t55 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t55 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t55 + 8), t54);
        gm_b0_1 t56 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t32, &t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t57 = gm_l0;
        void * t58 = GM_LD(void *, (((uint8_t *)t57) + 384));
        gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_tl874t2atnlh3 t60 = F.l6;
        void * t61 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t58, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t61;
        goto gm_fret;
    }
    void * t62 = gm_l0;
    gm_t88rcucg1b7uk t63 = gm_l7;
    gm_tl874t2atnlh3 t64 = F.l6;
    uint32_t t65 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t62, t63, t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t65;
    {
        void * t66 = (void *)((uint8_t *)&F.l11);
        uint32_t t67 = gm_l12;
        gm_t88rcucg1b7uk t68 = gm_l7;
        gm_closure t69 = gm_l10;
        uint32_t t70 = gm_l9;
        gm_t88rcucg1b7uk t71 = gm_l4;
        gm_ts6oqppjh0ba3 t72;
        GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)11ULL));
        gm_closure t73 = t69;
        gm_node *ccx74 = t73.cx;
        gm_node cn75; { gm_node *f = gm_find(cx, 587034433); if (f) { cn75 = *f; cn75.next = ccx74; ccx74 = &cn75; } }
        void * t76 = t73.code;
        void * t77;
        if (GM_PTR_TAGGED(t76)) {
            t77 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t76))(t70, GM_CONV(gm_csguankko4lmhd, t71));
        } else {
            t77 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t76)(t73.env, ccx74, NULL, t70, t71);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t78 = gm_l10;
        uint32_t t79 = gm_l8;
        gm_t88rcucg1b7uk t80 = gm_l4;
        gm_closure t81 = t78;
        gm_node *ccx82 = t81.cx;
        gm_node cn83; { gm_node *f = gm_find(cx, 587034433); if (f) { cn83 = *f; cn83.next = ccx82; ccx82 = &cn83; } }
        void * t84 = t81.code;
        void * t85;
        if (GM_PTR_TAGGED(t84)) {
            t85 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t84))(t79, GM_CONV(gm_csguankko4lmhd, t80));
        } else {
            t85 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t84)(t81.env, ccx82, NULL, t79, t80);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl9d7m1k5lbd t86;
        GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t86 + 0), t72);
        GM_ST(void *, ((uint8_t *)&t86 + 8), t77);
        GM_ST(void *, ((uint8_t *)&t86 + 16), t85);
        gm_tl874t2atnlh3 t87 = F.l6;
        gm_t2utdmquh0c0o t88;
        memset(&t88, 0, sizeof t88);
        GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)31ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t88 + 8), t86);
        void * t89 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t68, &t88, t87);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttggq7ng4kp3p t90;
        GM_ST(uint32_t, (uint8_t *)&t90 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t90 + 0), t67);
        GM_ST(void *, ((uint8_t *)&t90 + 8), t89);
        gm_trcmmd12cefb1 t91;
        GM_ST(uint8_t, (uint8_t *)&t91 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t91 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t91 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t91 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t91 + 8), t90);
        gm_b0_1 t92 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t66, &t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t88rcucg1b7uk t93 = gm_l7;
        gm_closure t94 = gm_l10;
        uint32_t t95 = gm_l9;
        gm_t88rcucg1b7uk t96 = gm_l4;
        gm_closure t97 = t94;
        gm_node *ccx98 = t97.cx;
        gm_node cn99; { gm_node *f = gm_find(cx, 587034433); if (f) { cn99 = *f; cn99.next = ccx98; ccx98 = &cn99; } }
        void * t100 = t97.code;
        void * t101;
        if (GM_PTR_TAGGED(t100)) {
            t101 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t100))(t95, GM_CONV(gm_csguankko4lmhd, t96));
        } else {
            t101 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t100)(t97.env, ccx98, NULL, t95, t96);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t102 = gm_l10;
        uint32_t t103 = gm_l8;
        gm_t88rcucg1b7uk t104 = gm_l4;
        gm_closure t105 = t102;
        gm_node *ccx106 = t105.cx;
        gm_node cn107; { gm_node *f = gm_find(cx, 587034433); if (f) { cn107 = *f; cn107.next = ccx106; ccx106 = &cn107; } }
        void * t108 = t105.code;
        void * t109;
        if (GM_PTR_TAGGED(t108)) {
            t109 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t108))(t103, GM_CONV(gm_csguankko4lmhd, t104));
        } else {
            t109 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t108)(t105.env, ccx106, NULL, t103, t104);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlcl4u558l6p5 t110;
        GM_ST(uint8_t, (uint8_t *)&t110 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t110 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t110 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t110 + 0), t101);
        GM_ST(void *, ((uint8_t *)&t110 + 8), t109);
        GM_ST(uint8_t, ((uint8_t *)&t110 + 16), ((uint8_t)0));
        gm_tl874t2atnlh3 t111 = F.l6;
        gm_t2utdmquh0c0o t112;
        memset(&t112, 0, sizeof t112);
        GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)44ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t112 + 8), t110);
        void * t113 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t93, &t112, t111);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t113;
    }
    {
        gm_trqfvmjtt4sij t114;
        gm_f_list_ir0h3tc_2((void *)&t114, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t114;
    }
    {
        void * t115 = (void *)((uint8_t *)&F.l14);
        gm_closure t116 = gm_l10;
        uint32_t t117 = gm_l12;
        gm_t88rcucg1b7uk t118 = gm_l7;
        gm_closure t119 = t116;
        gm_node *ccx120 = t119.cx;
        gm_node cn121; { gm_node *f = gm_find(cx, 587034433); if (f) { cn121 = *f; cn121.next = ccx120; ccx120 = &cn121; } }
        void * t122 = t119.code;
        void * t123;
        if (GM_PTR_TAGGED(t122)) {
            t123 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t122))(t117, GM_CONV(gm_csguankko4lmhd, t118));
        } else {
            t123 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t122)(t119.env, ccx120, NULL, t117, t118);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t124 = gm_l7;
        gm_tl874t2atnlh3 t125 = F.l6;
        gm_t2utdmquh0c0o t126;
        memset(&t126, 0, sizeof t126);
        GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)3ULL));
        GM_ST(uint8_t, ((uint8_t *)&t126 + 8), ((uint8_t)0));
        void * t127 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t124, &t126, t125);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t3mf58gv9kf3n t128;
        GM_ST(void *, ((uint8_t *)&t128 + 0), t123);
        GM_ST(void *, ((uint8_t *)&t128 + 8), t127);
        gm_trcmmd12cefb1 t129;
        GM_ST(uint8_t, (uint8_t *)&t129 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t129 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t129 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t129 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t129 + 8), t128);
        gm_b0_1 t130 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t115, &t129);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t131;
        gm_f_list_ir0h3tc_2((void *)&t131, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t131;
    }
    {
        void * t132 = (void *)((uint8_t *)&F.l15);
        uint32_t t133 = gm_l9;
        gm_t88rcucg1b7uk t134 = gm_l4;
        gm_tl874t2atnlh3 t135 = F.l6;
        gm_trcmmd12cefb1 t136;
        gm_f_increment_12n73t5((void *)&t136, (void *)NULL, cx, NULL, t133, t134, t135);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t137 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t132, &t136);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t138;
        gm_f_list_v5d1o9b_2((void *)&t138, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t138;
    }
    {
        void * t139 = (void *)((uint8_t *)&F.l16);
        void * t140 = gm_l13;
        gm_tlr9dp305htm7 t141;
        GM_ST(uint8_t, (uint8_t *)&t141 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t141 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t141 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t141 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t141 + 0), ((uint8_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t141 + 8), t140);
        gm_b0_1 t142 = gm_f_push_eb7kbhp_2((void *)NULL, cx, NULL, t139, &t141);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t143 = gm_l0;
        void * t144 = GM_LD(void *, (((uint8_t *)t143) + 384));
        void * t145 = (void *)(((uint8_t *)t144) + 8);
        gm_t88rcucg1b7uk t146 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t145);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t147 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
        void * t148 = gm_l0;
        void * t149 = GM_LD(void *, (((uint8_t *)t148) + 384));
        gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
        gm_tl874t2atnlh3 t151 = F.l6;
        void * t152 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t149, t150, t151);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t153 = gm_l0;
        void * t154 = GM_LD(void *, (((uint8_t *)t153) + 384));
        gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
        gm_tl874t2atnlh3 t156 = F.l6;
        void * t157 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t154, t155, t156);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl2khmuphncd t158;
        GM_ST(gm_b16_8, ((uint8_t *)&t158 + 0), t147);
        GM_ST(void *, ((uint8_t *)&t158 + 16), t152);
        GM_ST(void *, ((uint8_t *)&t158 + 24), t157);
        gm_tl874t2atnlh3 t159 = F.l6;
        gm_t2utdmquh0c0o t160;
        GM_ST(uint8_t, (uint8_t *)&t160 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t160 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t160 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t160 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t160 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t160 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)48ULL));
        GM_ST(gm_trl2khmuphncd, ((uint8_t *)&t160 + 8), t158);
        void * t161 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t146, &t160, t159);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t161;
    }
    {
        gm_trqfvmjtt4sij t162;
        gm_f_list_v5d1o9b_2((void *)&t162, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l18 = t162;
    }
    {
        void * t163 = (void *)((uint8_t *)&F.l18);
        gm_closure t164 = gm_l10;
        uint32_t t165 = gm_l12;
        gm_t88rcucg1b7uk t166 = gm_l7;
        gm_closure t167 = t164;
        gm_node *ccx168 = t167.cx;
        gm_node cn169; { gm_node *f = gm_find(cx, 587034433); if (f) { cn169 = *f; cn169.next = ccx168; ccx168 = &cn169; } }
        void * t170 = t167.code;
        void * t171;
        if (GM_PTR_TAGGED(t170)) {
            t171 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t170))(t165, GM_CONV(gm_csguankko4lmhd, t166));
        } else {
            t171 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t170)(t167.env, ccx168, NULL, t165, t166);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlr9dp305htm7 t172;
        GM_ST(uint8_t, (uint8_t *)&t172 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t172 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t172 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t172 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t172 + 0), ((uint8_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t172 + 8), t171);
        gm_b0_1 t173 = gm_f_push_eb7kbhp_2((void *)NULL, cx, NULL, t163, &t172);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t174 = gm_l0;
    void * t175 = gm_l1;
    gm_t88rcucg1b7uk t176 = gm_l4;
    gm_closure t177 = gm_l10;
    uint32_t t178 = gm_l9;
    gm_t88rcucg1b7uk t179 = gm_l4;
    gm_closure t180 = t177;
    gm_node *ccx181 = t180.cx;
    gm_node cn182; { gm_node *f = gm_find(cx, 587034433); if (f) { cn182 = *f; cn182.next = ccx181; ccx181 = &cn182; } }
    void * t183 = t180.code;
    void * t184;
    if (GM_PTR_TAGGED(t183)) {
        t184 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t183))(t178, GM_CONV(gm_csguankko4lmhd, t179));
    } else {
        t184 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t183)(t180.env, ccx181, NULL, t178, t179);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
    void * t186 = gm_l17;
    void * t187 = gm_f_loop_with_pattern_d8vl0mj((void *)NULL, cx, NULL, t174, t175, t176, t184, t185, t186);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l19 = t187;
    {
        void * t188 = (void *)((uint8_t *)&F.l11);
        void * t189 = gm_l19;
        gm_trcmmd12cefb1 t190;
        GM_ST(uint8_t, (uint8_t *)&t190 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t190 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t190 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t190 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t190 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t190 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t190 + 8), t189);
        gm_b0_1 t191 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t188, &t190);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t192 = gm_l0;
    void * t193 = GM_LD(void *, (((uint8_t *)t192) + 384));
    gm_b16_8 t194 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
    gm_tl874t2atnlh3 t195 = F.l6;
    void * t196 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t193, t194, t195);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t196;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_range_loop_44fv3au_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, gm_t88rcucg1b7uk a4, uint8_t a5) {
    struct gm_fr_range_loop_44fv3au F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    void * gm_l2; /* lo */
    void * gm_l3; /* hi */
    gm_t88rcucg1b7uk gm_l4; /* elem */
    uint8_t gm_l5; /* inclusive */
    gm_t88rcucg1b7uk gm_l7; /* b */
    uint32_t gm_l8; /* hi_t */
    uint32_t gm_l9; /* i */
    gm_closure gm_l10; /* local */
    uint32_t gm_l12; /* going */
    void * gm_l13; /* at_end */
    void * gm_l17; /* step */
    void * gm_l19; /* lp */
    GM_STACK_CHECK(&F, 2365u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    void * t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t2) + 104));
    F.l6 = t3;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_t88rcucg1b7uk t7 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t7;
    void * t8 = gm_l0;
    gm_t88rcucg1b7uk t9 = gm_l4;
    gm_tl874t2atnlh3 t10 = F.l6;
    uint32_t t11 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t8, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t11;
    void * t12 = gm_l0;
    gm_t88rcucg1b7uk t13 = gm_l4;
    gm_tl874t2atnlh3 t14 = F.l6;
    uint32_t t15 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t12, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t15;
    gm_closure t16 = ((gm_closure){(void *)gm_f_local_v2g2tii, (void *)&F.h, cx});
    gm_l10 = t16;
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t17;
    }
    {
        void * t18 = (void *)((uint8_t *)&F.l11);
        uint32_t t19 = gm_l9;
        void * t20 = gm_l2;
        gm_ttggq7ng4kp3p t21;
        GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t19);
        GM_ST(void *, ((uint8_t *)&t21 + 8), t20);
        gm_trcmmd12cefb1 t22;
        GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t22 + 8), t21);
        gm_b0_1 t23 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t18, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t24 = (void *)((uint8_t *)&F.l11);
        uint32_t t25 = gm_l8;
        void * t26 = gm_l3;
        gm_ttggq7ng4kp3p t27;
        GM_ST(uint32_t, (uint8_t *)&t27 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t27 + 0), t25);
        GM_ST(void *, ((uint8_t *)&t27 + 8), t26);
        gm_trcmmd12cefb1 t28;
        GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t28 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t28 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t28 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t28 + 8), t27);
        gm_b0_1 t29 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t24, &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t30 = gm_l5;
    uint8_t t31 = (uint8_t)!t30;
    if (t31) {
        void * t32 = (void *)((uint8_t *)&F.l11);
        void * t33 = gm_l0;
        void * t34 = gm_l1;
        gm_t88rcucg1b7uk t35 = gm_l4;
        uint32_t t36 = gm_l9;
        gm_t88rcucg1b7uk t37 = gm_l4;
        gm_closure t38 = gm_l10;
        uint32_t t39 = gm_l8;
        gm_t88rcucg1b7uk t40 = gm_l4;
        gm_closure t41 = t38;
        gm_node *ccx42 = t41.cx;
        gm_node cn43; { gm_node *f = gm_find(cx, 587034433); if (f) { cn43 = *f; cn43.next = ccx42; ccx42 = &cn43; } }
        void * t44 = t41.code;
        void * t45;
        if (GM_PTR_TAGGED(t44)) {
            t45 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t44))(t39, GM_CONV(gm_csguankko4lmhd, t40));
        } else {
            t45 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t44)(t41.env, ccx42, NULL, t39, t40);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t46 = gm_l10;
        uint32_t t47 = gm_l9;
        gm_t88rcucg1b7uk t48 = gm_l4;
        gm_closure t49 = t46;
        gm_node *ccx50 = t49.cx;
        gm_node cn51; { gm_node *f = gm_find(cx, 587034433); if (f) { cn51 = *f; cn51.next = ccx50; ccx50 = &cn51; } }
        void * t52 = t49.code;
        void * t53;
        if (GM_PTR_TAGGED(t52)) {
            t53 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t52))(t47, GM_CONV(gm_csguankko4lmhd, t48));
        } else {
            t53 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t52)(t49.env, ccx50, NULL, t47, t48);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t54 = gm_f_counting_loop_s4u2ugd_sso7d0d((void *)NULL, cx, NULL, t33, t34, t35, t36, t37, t45, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trcmmd12cefb1 t55;
        GM_ST(uint8_t, (uint8_t *)&t55 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t55 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t55 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t55 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t55 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t55 + 8), t54);
        gm_b0_1 t56 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t32, &t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t57 = gm_l0;
        void * t58 = GM_LD(void *, (((uint8_t *)t57) + 384));
        gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_tl874t2atnlh3 t60 = F.l6;
        void * t61 = gm_f_block_of_2gjl2i1_sso7d0d((void *)NULL, cx, NULL, t58, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t61;
        goto gm_fret;
    }
    void * t62 = gm_l0;
    gm_t88rcucg1b7uk t63 = gm_l7;
    gm_tl874t2atnlh3 t64 = F.l6;
    uint32_t t65 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t62, t63, t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t65;
    {
        void * t66 = (void *)((uint8_t *)&F.l11);
        uint32_t t67 = gm_l12;
        gm_t88rcucg1b7uk t68 = gm_l7;
        gm_closure t69 = gm_l10;
        uint32_t t70 = gm_l9;
        gm_t88rcucg1b7uk t71 = gm_l4;
        gm_ts6oqppjh0ba3 t72;
        GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)11ULL));
        gm_closure t73 = t69;
        gm_node *ccx74 = t73.cx;
        gm_node cn75; { gm_node *f = gm_find(cx, 587034433); if (f) { cn75 = *f; cn75.next = ccx74; ccx74 = &cn75; } }
        void * t76 = t73.code;
        void * t77;
        if (GM_PTR_TAGGED(t76)) {
            t77 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t76))(t70, GM_CONV(gm_csguankko4lmhd, t71));
        } else {
            t77 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t76)(t73.env, ccx74, NULL, t70, t71);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t78 = gm_l10;
        uint32_t t79 = gm_l8;
        gm_t88rcucg1b7uk t80 = gm_l4;
        gm_closure t81 = t78;
        gm_node *ccx82 = t81.cx;
        gm_node cn83; { gm_node *f = gm_find(cx, 587034433); if (f) { cn83 = *f; cn83.next = ccx82; ccx82 = &cn83; } }
        void * t84 = t81.code;
        void * t85;
        if (GM_PTR_TAGGED(t84)) {
            t85 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t84))(t79, GM_CONV(gm_csguankko4lmhd, t80));
        } else {
            t85 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t84)(t81.env, ccx82, NULL, t79, t80);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl9d7m1k5lbd t86;
        GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t86 + 0), t72);
        GM_ST(void *, ((uint8_t *)&t86 + 8), t77);
        GM_ST(void *, ((uint8_t *)&t86 + 16), t85);
        gm_tl874t2atnlh3 t87 = F.l6;
        gm_t2utdmquh0c0o t88;
        memset(&t88, 0, sizeof t88);
        GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)31ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t88 + 8), t86);
        void * t89 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t68, &t88, t87);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttggq7ng4kp3p t90;
        GM_ST(uint32_t, (uint8_t *)&t90 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t90 + 0), t67);
        GM_ST(void *, ((uint8_t *)&t90 + 8), t89);
        gm_trcmmd12cefb1 t91;
        GM_ST(uint8_t, (uint8_t *)&t91 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t91 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t91 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t91 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t91 + 8), t90);
        gm_b0_1 t92 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t66, &t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t88rcucg1b7uk t93 = gm_l7;
        gm_closure t94 = gm_l10;
        uint32_t t95 = gm_l9;
        gm_t88rcucg1b7uk t96 = gm_l4;
        gm_closure t97 = t94;
        gm_node *ccx98 = t97.cx;
        gm_node cn99; { gm_node *f = gm_find(cx, 587034433); if (f) { cn99 = *f; cn99.next = ccx98; ccx98 = &cn99; } }
        void * t100 = t97.code;
        void * t101;
        if (GM_PTR_TAGGED(t100)) {
            t101 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t100))(t95, GM_CONV(gm_csguankko4lmhd, t96));
        } else {
            t101 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t100)(t97.env, ccx98, NULL, t95, t96);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t102 = gm_l10;
        uint32_t t103 = gm_l8;
        gm_t88rcucg1b7uk t104 = gm_l4;
        gm_closure t105 = t102;
        gm_node *ccx106 = t105.cx;
        gm_node cn107; { gm_node *f = gm_find(cx, 587034433); if (f) { cn107 = *f; cn107.next = ccx106; ccx106 = &cn107; } }
        void * t108 = t105.code;
        void * t109;
        if (GM_PTR_TAGGED(t108)) {
            t109 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t108))(t103, GM_CONV(gm_csguankko4lmhd, t104));
        } else {
            t109 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t108)(t105.env, ccx106, NULL, t103, t104);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlcl4u558l6p5 t110;
        GM_ST(uint8_t, (uint8_t *)&t110 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t110 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t110 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t110 + 0), t101);
        GM_ST(void *, ((uint8_t *)&t110 + 8), t109);
        GM_ST(uint8_t, ((uint8_t *)&t110 + 16), ((uint8_t)0));
        gm_tl874t2atnlh3 t111 = F.l6;
        gm_t2utdmquh0c0o t112;
        memset(&t112, 0, sizeof t112);
        GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)44ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t112 + 8), t110);
        void * t113 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t93, &t112, t111);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t113;
    }
    {
        gm_trqfvmjtt4sij t114;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t114, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t114;
    }
    {
        void * t115 = (void *)((uint8_t *)&F.l14);
        gm_closure t116 = gm_l10;
        uint32_t t117 = gm_l12;
        gm_t88rcucg1b7uk t118 = gm_l7;
        gm_closure t119 = t116;
        gm_node *ccx120 = t119.cx;
        gm_node cn121; { gm_node *f = gm_find(cx, 587034433); if (f) { cn121 = *f; cn121.next = ccx120; ccx120 = &cn121; } }
        void * t122 = t119.code;
        void * t123;
        if (GM_PTR_TAGGED(t122)) {
            t123 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t122))(t117, GM_CONV(gm_csguankko4lmhd, t118));
        } else {
            t123 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t122)(t119.env, ccx120, NULL, t117, t118);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t124 = gm_l7;
        gm_tl874t2atnlh3 t125 = F.l6;
        gm_t2utdmquh0c0o t126;
        memset(&t126, 0, sizeof t126);
        GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)3ULL));
        GM_ST(uint8_t, ((uint8_t *)&t126 + 8), ((uint8_t)0));
        void * t127 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t124, &t126, t125);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t3mf58gv9kf3n t128;
        GM_ST(void *, ((uint8_t *)&t128 + 0), t123);
        GM_ST(void *, ((uint8_t *)&t128 + 8), t127);
        gm_trcmmd12cefb1 t129;
        GM_ST(uint8_t, (uint8_t *)&t129 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t129 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t129 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t129 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t129 + 8), t128);
        gm_b0_1 t130 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t115, &t129);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t131;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t131, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t131;
    }
    {
        void * t132 = (void *)((uint8_t *)&F.l15);
        uint32_t t133 = gm_l9;
        gm_t88rcucg1b7uk t134 = gm_l4;
        gm_tl874t2atnlh3 t135 = F.l6;
        gm_trcmmd12cefb1 t136;
        gm_f_increment_12n73t5_sso7d0d((void *)&t136, (void *)NULL, cx, NULL, t133, t134, t135);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t137 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t132, &t136);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t138;
        gm_f_list_v5d1o9b_2_sso7d0d((void *)&t138, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t138;
    }
    {
        void * t139 = (void *)((uint8_t *)&F.l16);
        void * t140 = gm_l13;
        gm_tlr9dp305htm7 t141;
        GM_ST(uint8_t, (uint8_t *)&t141 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t141 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t141 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t141 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t141 + 0), ((uint8_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t141 + 8), t140);
        gm_b0_1 t142 = gm_f_push_eb7kbhp_2_sso7d0d((void *)NULL, cx, NULL, t139, &t141);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t143 = gm_l0;
        void * t144 = GM_LD(void *, (((uint8_t *)t143) + 384));
        void * t145 = (void *)(((uint8_t *)t144) + 8);
        gm_t88rcucg1b7uk t146 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t145);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t147 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
        void * t148 = gm_l0;
        void * t149 = GM_LD(void *, (((uint8_t *)t148) + 384));
        gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
        gm_tl874t2atnlh3 t151 = F.l6;
        void * t152 = gm_f_block_of_2gjl2i1_sso7d0d((void *)NULL, cx, NULL, t149, t150, t151);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t153 = gm_l0;
        void * t154 = GM_LD(void *, (((uint8_t *)t153) + 384));
        gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
        gm_tl874t2atnlh3 t156 = F.l6;
        void * t157 = gm_f_block_of_2gjl2i1_sso7d0d((void *)NULL, cx, NULL, t154, t155, t156);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl2khmuphncd t158;
        GM_ST(gm_b16_8, ((uint8_t *)&t158 + 0), t147);
        GM_ST(void *, ((uint8_t *)&t158 + 16), t152);
        GM_ST(void *, ((uint8_t *)&t158 + 24), t157);
        gm_tl874t2atnlh3 t159 = F.l6;
        gm_t2utdmquh0c0o t160;
        GM_ST(uint8_t, (uint8_t *)&t160 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t160 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t160 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t160 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t160 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t160 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)48ULL));
        GM_ST(gm_trl2khmuphncd, ((uint8_t *)&t160 + 8), t158);
        void * t161 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t146, &t160, t159);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t161;
    }
    {
        gm_trqfvmjtt4sij t162;
        gm_f_list_v5d1o9b_2_sso7d0d((void *)&t162, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l18 = t162;
    }
    {
        void * t163 = (void *)((uint8_t *)&F.l18);
        gm_closure t164 = gm_l10;
        uint32_t t165 = gm_l12;
        gm_t88rcucg1b7uk t166 = gm_l7;
        gm_closure t167 = t164;
        gm_node *ccx168 = t167.cx;
        gm_node cn169; { gm_node *f = gm_find(cx, 587034433); if (f) { cn169 = *f; cn169.next = ccx168; ccx168 = &cn169; } }
        void * t170 = t167.code;
        void * t171;
        if (GM_PTR_TAGGED(t170)) {
            t171 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t170))(t165, GM_CONV(gm_csguankko4lmhd, t166));
        } else {
            t171 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t170)(t167.env, ccx168, NULL, t165, t166);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlr9dp305htm7 t172;
        GM_ST(uint8_t, (uint8_t *)&t172 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t172 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t172 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t172 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t172 + 0), ((uint8_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t172 + 8), t171);
        gm_b0_1 t173 = gm_f_push_eb7kbhp_2_sso7d0d((void *)NULL, cx, NULL, t163, &t172);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t174 = gm_l0;
    void * t175 = gm_l1;
    gm_t88rcucg1b7uk t176 = gm_l4;
    gm_closure t177 = gm_l10;
    uint32_t t178 = gm_l9;
    gm_t88rcucg1b7uk t179 = gm_l4;
    gm_closure t180 = t177;
    gm_node *ccx181 = t180.cx;
    gm_node cn182; { gm_node *f = gm_find(cx, 587034433); if (f) { cn182 = *f; cn182.next = ccx181; ccx181 = &cn182; } }
    void * t183 = t180.code;
    void * t184;
    if (GM_PTR_TAGGED(t183)) {
        t184 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t183))(t178, GM_CONV(gm_csguankko4lmhd, t179));
    } else {
        t184 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t183)(t180.env, ccx181, NULL, t178, t179);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
    void * t186 = gm_l17;
    void * t187 = gm_f_loop_with_pattern_d8vl0mj_sso7d0d((void *)NULL, cx, NULL, t174, t175, t176, t184, t185, t186);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l19 = t187;
    {
        void * t188 = (void *)((uint8_t *)&F.l11);
        void * t189 = gm_l19;
        gm_trcmmd12cefb1 t190;
        GM_ST(uint8_t, (uint8_t *)&t190 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t190 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t190 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t190 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t190 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t190 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t190 + 8), t189);
        gm_b0_1 t191 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t188, &t190);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t192 = gm_l0;
    void * t193 = GM_LD(void *, (((uint8_t *)t192) + 384));
    gm_b16_8 t194 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
    gm_tl874t2atnlh3 t195 = F.l6;
    void * t196 = gm_f_block_of_2gjl2i1_sso7d0d((void *)NULL, cx, NULL, t193, t194, t195);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t196;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_range_test_tqcppmu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, void * a3, void * a4, gm_t88rcucg1b7uk a5, uint8_t a6, uint8_t a7, gm_tl874t2atnlh3 a8) {
    struct gm_fr_range_test_tqcppmu F;
    void * gm_l0; /* cx */
    void * gm_l1; /* elem */
    gm_b16_8 gm_l2; /* lets */
    void * gm_l3; /* lo */
    void * gm_l4; /* hi */
    uint8_t gm_l6; /* inclusive */
    uint8_t gm_l7; /* negated */
    gm_t88rcucg1b7uk gm_l9; /* b */
    gm_closure gm_l11; /* x */
    gm_ts6oqppjh0ba3 gm_l12; /* upper */
    void * gm_l13; /* test */
    GM_STACK_CHECK(&F, 967u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    F.l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    F.l8 = a8;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t5;
    void * t6 = gm_l0;
    gm_t88rcucg1b7uk t7 = F.l5;
    gm_tl874t2atnlh3 t8 = F.l8;
    uint32_t t9 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l10 = t9;
    gm_closure t10 = ((gm_closure){(void *)gm_f_x_3s1slev, (void *)&F.h, cx});
    gm_l11 = t10;
    uint8_t t11 = gm_l6;
    if (t11) {
        gm_ts6oqppjh0ba3 t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)11ULL));
        gm_l12 = t12;
    } else {
        gm_ts6oqppjh0ba3 t13;
        GM_ST(uint8_t, (uint8_t *)&t13 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)10ULL));
        gm_l12 = t13;
    }
    {
        gm_t88rcucg1b7uk t14 = gm_l9;
        gm_t88rcucg1b7uk t15 = gm_l9;
        void * t16 = gm_l3;
        gm_closure t17 = gm_l11;
        gm_ts6oqppjh0ba3 t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)11ULL));
        gm_closure t19 = t17;
        gm_node *ccx20 = t19.cx;
        gm_node cn21; { gm_node *f = gm_find(cx, 587034433); if (f) { cn21 = *f; cn21.next = ccx20; ccx20 = &cn21; } }
        void * t22 = t19.code;
        void * t23;
        if (GM_PTR_TAGGED(t22)) {
            t23 = ((void * (*)(void))GM_PTR_UNTAG(t22))();
        } else {
            t23 = ((void * (*)(void *, gm_node *, gm_node *))t22)(t19.env, ccx20, NULL);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl9d7m1k5lbd t24;
        GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t24 + 0), t18);
        GM_ST(void *, ((uint8_t *)&t24 + 8), t16);
        GM_ST(void *, ((uint8_t *)&t24 + 16), t23);
        gm_tl874t2atnlh3 t25 = F.l8;
        gm_t2utdmquh0c0o t26;
        memset(&t26, 0, sizeof t26);
        GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)31ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t26 + 8), t24);
        void * t27 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t15, &t26, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t28 = gm_l9;
        gm_ts6oqppjh0ba3 t29 = gm_l12;
        gm_closure t30 = gm_l11;
        gm_closure t31 = t30;
        gm_node *ccx32 = t31.cx;
        gm_node cn33; { gm_node *f = gm_find(cx, 587034433); if (f) { cn33 = *f; cn33.next = ccx32; ccx32 = &cn33; } }
        void * t34 = t31.code;
        void * t35;
        if (GM_PTR_TAGGED(t34)) {
            t35 = ((void * (*)(void))GM_PTR_UNTAG(t34))();
        } else {
            t35 = ((void * (*)(void *, gm_node *, gm_node *))t34)(t31.env, ccx32, NULL);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t36 = gm_l4;
        gm_trl9d7m1k5lbd t37;
        GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t37 + 0), t29);
        GM_ST(void *, ((uint8_t *)&t37 + 8), t35);
        GM_ST(void *, ((uint8_t *)&t37 + 16), t36);
        gm_tl874t2atnlh3 t38 = F.l8;
        gm_t2utdmquh0c0o t39;
        memset(&t39, 0, sizeof t39);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)31ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t39 + 8), t37);
        void * t40 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t28, &t39, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ta612fil812pm t41;
        GM_ST(uint8_t, (uint8_t *)&t41 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t41 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)1));
        GM_ST(void *, ((uint8_t *)&t41 + 8), t27);
        GM_ST(void *, ((uint8_t *)&t41 + 16), t40);
        gm_tl874t2atnlh3 t42 = F.l8;
        gm_t2utdmquh0c0o t43;
        memset(&t43, 0, sizeof t43);
        GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)32ULL));
        GM_ST(gm_ta612fil812pm, ((uint8_t *)&t43 + 8), t41);
        void * t44 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t14, &t43, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t44;
    }
    uint8_t t45 = gm_l7;
    if (t45) {
        gm_t88rcucg1b7uk t46 = gm_l9;
        void * t47 = gm_l13;
        gm_t9qkh0rsooc8d t48;
        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)2ULL));
        gm_t8ghgl2jj0qha t49;
        GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t49 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t49 + 0), t48);
        GM_ST(void *, ((uint8_t *)&t49 + 8), t47);
        gm_tl874t2atnlh3 t50 = F.l8;
        gm_t2utdmquh0c0o t51;
        memset(&t51, 0, sizeof t51);
        GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)30ULL));
        GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t51 + 8), t49);
        void * t52 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t46, &t51, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t52;
    }
    {
        gm_trqfvmjtt4sij t53;
        gm_f_list_ir0h3tc_2((void *)&t53, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t53;
    }
    {
        void * t54 = (void *)((uint8_t *)&F.l14);
        uint32_t t55 = F.l10;
        void * t56 = gm_l1;
        gm_ttggq7ng4kp3p t57;
        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t57 + 0), t55);
        GM_ST(void *, ((uint8_t *)&t57 + 8), t56);
        gm_trcmmd12cefb1 t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t58 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t58 + 8), t57);
        gm_b0_1 t59 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t54, &t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t60 = (void *)((uint8_t *)&F.l14);
    gm_b16_8 t61 = gm_l2;
    gm_b0_1 t62 = gm_f_extend_nkql463_2((void *)NULL, cx, NULL, t60, t61);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t63 = gm_l9;
    gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
    void * t65 = gm_l13;
    gm_tl874t2atnlh3 t66 = F.l8;
    void * t67 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t63, t64, t65, t66);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t67;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_range_test_tqcppmu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, void * a3, void * a4, gm_t88rcucg1b7uk a5, uint8_t a6, uint8_t a7, gm_tl874t2atnlh3 a8) {
    struct gm_fr_range_test_tqcppmu F;
    void * gm_l0; /* cx */
    void * gm_l1; /* elem */
    gm_b16_8 gm_l2; /* lets */
    void * gm_l3; /* lo */
    void * gm_l4; /* hi */
    uint8_t gm_l6; /* inclusive */
    uint8_t gm_l7; /* negated */
    gm_t88rcucg1b7uk gm_l9; /* b */
    gm_closure gm_l11; /* x */
    gm_ts6oqppjh0ba3 gm_l12; /* upper */
    void * gm_l13; /* test */
    GM_STACK_CHECK(&F, 967u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    F.l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    F.l8 = a8;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t5;
    void * t6 = gm_l0;
    gm_t88rcucg1b7uk t7 = F.l5;
    gm_tl874t2atnlh3 t8 = F.l8;
    uint32_t t9 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l10 = t9;
    gm_closure t10 = ((gm_closure){(void *)gm_f_x_3s1slev, (void *)&F.h, cx});
    gm_l11 = t10;
    uint8_t t11 = gm_l6;
    if (t11) {
        gm_ts6oqppjh0ba3 t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)11ULL));
        gm_l12 = t12;
    } else {
        gm_ts6oqppjh0ba3 t13;
        GM_ST(uint8_t, (uint8_t *)&t13 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)10ULL));
        gm_l12 = t13;
    }
    {
        gm_t88rcucg1b7uk t14 = gm_l9;
        gm_t88rcucg1b7uk t15 = gm_l9;
        void * t16 = gm_l3;
        gm_closure t17 = gm_l11;
        gm_ts6oqppjh0ba3 t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)11ULL));
        gm_closure t19 = t17;
        gm_node *ccx20 = t19.cx;
        gm_node cn21; { gm_node *f = gm_find(cx, 587034433); if (f) { cn21 = *f; cn21.next = ccx20; ccx20 = &cn21; } }
        void * t22 = t19.code;
        void * t23;
        if (GM_PTR_TAGGED(t22)) {
            t23 = ((void * (*)(void))GM_PTR_UNTAG(t22))();
        } else {
            t23 = ((void * (*)(void *, gm_node *, gm_node *))t22)(t19.env, ccx20, NULL);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl9d7m1k5lbd t24;
        GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t24 + 0), t18);
        GM_ST(void *, ((uint8_t *)&t24 + 8), t16);
        GM_ST(void *, ((uint8_t *)&t24 + 16), t23);
        gm_tl874t2atnlh3 t25 = F.l8;
        gm_t2utdmquh0c0o t26;
        memset(&t26, 0, sizeof t26);
        GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)31ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t26 + 8), t24);
        void * t27 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t15, &t26, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t28 = gm_l9;
        gm_ts6oqppjh0ba3 t29 = gm_l12;
        gm_closure t30 = gm_l11;
        gm_closure t31 = t30;
        gm_node *ccx32 = t31.cx;
        gm_node cn33; { gm_node *f = gm_find(cx, 587034433); if (f) { cn33 = *f; cn33.next = ccx32; ccx32 = &cn33; } }
        void * t34 = t31.code;
        void * t35;
        if (GM_PTR_TAGGED(t34)) {
            t35 = ((void * (*)(void))GM_PTR_UNTAG(t34))();
        } else {
            t35 = ((void * (*)(void *, gm_node *, gm_node *))t34)(t31.env, ccx32, NULL);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t36 = gm_l4;
        gm_trl9d7m1k5lbd t37;
        GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t37 + 0), t29);
        GM_ST(void *, ((uint8_t *)&t37 + 8), t35);
        GM_ST(void *, ((uint8_t *)&t37 + 16), t36);
        gm_tl874t2atnlh3 t38 = F.l8;
        gm_t2utdmquh0c0o t39;
        memset(&t39, 0, sizeof t39);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)31ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t39 + 8), t37);
        void * t40 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t28, &t39, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ta612fil812pm t41;
        GM_ST(uint8_t, (uint8_t *)&t41 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t41 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)1));
        GM_ST(void *, ((uint8_t *)&t41 + 8), t27);
        GM_ST(void *, ((uint8_t *)&t41 + 16), t40);
        gm_tl874t2atnlh3 t42 = F.l8;
        gm_t2utdmquh0c0o t43;
        memset(&t43, 0, sizeof t43);
        GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)32ULL));
        GM_ST(gm_ta612fil812pm, ((uint8_t *)&t43 + 8), t41);
        void * t44 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t14, &t43, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t44;
    }
    uint8_t t45 = gm_l7;
    if (t45) {
        gm_t88rcucg1b7uk t46 = gm_l9;
        void * t47 = gm_l13;
        gm_t9qkh0rsooc8d t48;
        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)2ULL));
        gm_t8ghgl2jj0qha t49;
        GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t49 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t49 + 0), t48);
        GM_ST(void *, ((uint8_t *)&t49 + 8), t47);
        gm_tl874t2atnlh3 t50 = F.l8;
        gm_t2utdmquh0c0o t51;
        memset(&t51, 0, sizeof t51);
        GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)30ULL));
        GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t51 + 8), t49);
        void * t52 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t46, &t51, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t52;
    }
    {
        gm_trqfvmjtt4sij t53;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t53, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t53;
    }
    {
        void * t54 = (void *)((uint8_t *)&F.l14);
        uint32_t t55 = F.l10;
        void * t56 = gm_l1;
        gm_ttggq7ng4kp3p t57;
        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t57 + 0), t55);
        GM_ST(void *, ((uint8_t *)&t57 + 8), t56);
        gm_trcmmd12cefb1 t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t58 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t58 + 8), t57);
        gm_b0_1 t59 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t54, &t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t60 = (void *)((uint8_t *)&F.l14);
    gm_b16_8 t61 = gm_l2;
    gm_b0_1 t62 = gm_f_extend_nkql463_2_sso7d0d((void *)NULL, cx, NULL, t60, t61);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t63 = gm_l9;
    gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
    void * t65 = gm_l13;
    gm_tl874t2atnlh3 t66 = F.l8;
    void * t67 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t63, t64, t65, t66);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t67;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_tuple_elem_join_om8llaj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_tuple_elem_join_om8llaj F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* elems */
    void * gm_l2; /* tys */
    gm_t88rcucg1b7uk gm_l3; /* first */
    uint8_t gm_l4; /* differ */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t88rcucg1b7uk gm_l7; /* e */
    gm_t88rcucg1b7uk gm_l8; /* r */
    gm_t88rcucg1b7uk gm_l9; /* joined */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t88rcucg1b7uk gm_l12; /* e */
    gm_t88rcucg1b7uk gm_l13; /* r */
    GM_STACK_CHECK(&F, 714u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_th2lqbo77pvsc gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_tlehlk3mrhb8h gm_l19;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_l2 = t22;
    void * t23 = gm_l0;
    void * t24 = (void *)(((uint8_t *)t23) + 440);
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
    void * t27 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t28, gm_srclfnv05vuf0b8, 160, 37);
    gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t27) + (uintptr_t)((uint64_t)0ULL) * 4));
    gm_t88rcucg1b7uk t30 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t24, t26, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t30;
    gm_l4 = ((uint8_t)0);
    gm_b16_8 t31 = gm_l1;
    gm_l5 = t31;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t32 = gm_l6;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb1;
            }
            {
                void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t37 = gm_l6;
                {
                    {
                        gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t35) + (uintptr_t)t37 * 4));
                        gm_l7 = t38;
                        void * t39 = gm_l0;
                        void * t40 = (void *)(((uint8_t *)t39) + 440);
                        void * t41 = gm_l0;
                        void * t42 = GM_LD(void *, (((uint8_t *)t41) + 384));
                        gm_t88rcucg1b7uk t43 = gm_l7;
                        gm_t88rcucg1b7uk t44 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t40, t42, t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t44;
                        void * t45 = gm_l2;
                        gm_t88rcucg1b7uk t46 = gm_l8;
                        uint8_t t47 = gm_f_has_infer_3o82a0b(t45, GM_CONV(gm_csguankko4lmhd, t46));
                        if (t47) {
                            gm_l14 = ((uint8_t)1);
                        } else {
                            void * t48 = gm_l2;
                            gm_t88rcucg1b7uk t49 = gm_l8;
                            uint8_t t50 = gm_f_is_error_8k27gd1(t48, GM_CONV(gm_csguankko4lmhd, t49));
                            gm_l14 = t50;
                        }
                        uint8_t t51 = gm_l14;
                        if (t51) {
                            gm_tkn42u7na3t81 t52;
                            memset(&t52, 0, sizeof t52);
                            F.ret = t52;
                            goto gm_fret;
                        }
                        gm_t88rcucg1b7uk t53 = gm_l8;
                        gm_t88rcucg1b7uk t54 = gm_l3;
                        uint8_t t55 = (!gm_eq9m6mvtmgde(((uint8_t *)&t53), ((uint8_t *)&t54)));
                        if (t55) {
                            gm_l4 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 162, 5);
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
    uint8_t t58 = gm_l4;
    uint8_t t59 = (uint8_t)!t58;
    if (t59) {
        gm_tkn42u7na3t81 t60;
        memset(&t60, 0, sizeof t60);
        F.ret = t60;
        goto gm_fret;
    }
    void * t61 = gm_l0;
    void * t62 = (void *)(((uint8_t *)t61) + 440);
    void * t63 = gm_l0;
    void * t64 = GM_LD(void *, (((uint8_t *)t63) + 384));
    void * t65 = gm_l0;
    gm_b16_8 t66 = gm_l1;
    gm_t88rcucg1b7uk t67 = gm_f_join_type_cck70vp((void *)NULL, cx, NULL, t65, t66);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t68 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t62, t64, t67);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t68;
    gm_b16_8 t69 = gm_l1;
    gm_l10 = t69;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t70 = gm_l11;
            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t72 = (t70 < t71);
            if (!t72) {
                goto gm_lb6;
            }
            {
                void * t73 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t75 = gm_l11;
                {
                    {
                        gm_t88rcucg1b7uk t76 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t73) + (uintptr_t)t75 * 4));
                        gm_l12 = t76;
                        void * t77 = gm_l0;
                        void * t78 = (void *)(((uint8_t *)t77) + 440);
                        void * t79 = gm_l0;
                        void * t80 = GM_LD(void *, (((uint8_t *)t79) + 384));
                        gm_t88rcucg1b7uk t81 = gm_l12;
                        gm_t88rcucg1b7uk t82 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t78, t80, t81);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t82;
                        {
                            {
                                gm_t88rcucg1b7uk t83 = gm_l13;
                                gm_t88rcucg1b7uk t84 = gm_l9;
                                uint8_t t85 = (!gm_eq9m6mvtmgde(((uint8_t *)&t83), ((uint8_t *)&t84)));
                                if (!t85) {
                                    goto gm_lb12;
                                }
                                void * t86 = gm_l0;
                                gm_t88rcucg1b7uk t87 = gm_l13;
                                gm_t88rcucg1b7uk t88 = gm_l9;
                                gm_f_coercion_steps_ibqvhta((void *)&gm_l16, (void *)NULL, cx, NULL, t86, t87, t88);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t89 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                                        if (t89) {
                                            goto gm_lb14;
                                        }
                                        gm_l15 = ((uint8_t)1);
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                    {
                                        gm_l15 = ((uint8_t)0);
                                        goto gm_lb13;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 171, 32);
                                }
gm_lb13:;
                                uint8_t t90 = gm_l15;
                                if (!t90) {
                                    goto gm_lb12;
                                }
                                void * t91 = gm_l2;
                                gm_t88rcucg1b7uk t92 = gm_l13;
                                uint8_t t93 = gm_f_is_positional_array_6sufsk8(t91, GM_CONV(gm_csguankko4lmhd, t92));
                                if (t93) {
                                    void * t94 = gm_l2;
                                    gm_t88rcucg1b7uk t95 = gm_l9;
                                    gm_f_kind_jcnt4hm((void *)&gm_l19, t94, GM_CONV(gm_csguankko4lmhd, t95));
                                    {
                                        {
                                            uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                            uint8_t t97 = (uint8_t)(t96 == ((uint8_t)10ULL));
                                            if (!t97) {
                                                goto gm_lb17;
                                            }
                                            gm_l18 = ((uint8_t)1);
                                            goto gm_lb16;
                                        }
gm_lb17:;
                                        {
                                            gm_l18 = ((uint8_t)0);
                                            goto gm_lb16;
                                        }
gm_lb18:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 171, 109);
                                    }
gm_lb16:;
                                    uint8_t t98 = gm_l18;
                                    gm_l17 = t98;
                                } else {
                                    gm_l17 = ((uint8_t)0);
                                }
                                uint8_t t99 = gm_l17;
                                uint8_t t100 = (uint8_t)!t99;
                                if (!t100) {
                                    goto gm_lb12;
                                }
                                gm_tkn42u7na3t81 t101;
                                memset(&t101, 0, sizeof t101);
                                F.ret = t101;
                                goto gm_fret;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 169, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t102 = gm_l11;
            uint64_t t103 = (uint64_t)((uint64_t)t102 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t103;
        }
    }
gm_lb6:;
    gm_t88rcucg1b7uk t104 = gm_l9;
    gm_tkn42u7na3t81 t105;
    GM_ST(uint8_t, (uint8_t *)&t105 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t105 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t105), t104);
    ((uint8_t *)&t105)[4] = 1;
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
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_tuple_elem_join_om8llaj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_tuple_elem_join_om8llaj F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* elems */
    void * gm_l2; /* tys */
    gm_t88rcucg1b7uk gm_l3; /* first */
    uint8_t gm_l4; /* differ */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t88rcucg1b7uk gm_l7; /* e */
    gm_t88rcucg1b7uk gm_l8; /* r */
    gm_t88rcucg1b7uk gm_l9; /* joined */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t88rcucg1b7uk gm_l12; /* e */
    gm_t88rcucg1b7uk gm_l13; /* r */
    GM_STACK_CHECK(&F, 714u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_th2lqbo77pvsc gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_tlehlk3mrhb8h gm_l19;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_l2 = t22;
    void * t23 = gm_l0;
    void * t24 = (void *)(((uint8_t *)t23) + 440);
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
    void * t27 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t28, gm_srclfnv05vuf0b8, 160, 37);
    gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t27) + (uintptr_t)((uint64_t)0ULL) * 4));
    gm_t88rcucg1b7uk t30 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t24, t26, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t30;
    gm_l4 = ((uint8_t)0);
    gm_b16_8 t31 = gm_l1;
    gm_l5 = t31;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t32 = gm_l6;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb1;
            }
            {
                void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t37 = gm_l6;
                {
                    {
                        gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t35) + (uintptr_t)t37 * 4));
                        gm_l7 = t38;
                        void * t39 = gm_l0;
                        void * t40 = (void *)(((uint8_t *)t39) + 440);
                        void * t41 = gm_l0;
                        void * t42 = GM_LD(void *, (((uint8_t *)t41) + 384));
                        gm_t88rcucg1b7uk t43 = gm_l7;
                        gm_t88rcucg1b7uk t44 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t40, t42, t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t44;
                        void * t45 = gm_l2;
                        gm_t88rcucg1b7uk t46 = gm_l8;
                        uint8_t t47 = gm_f_has_infer_3o82a0b(t45, GM_CONV(gm_csguankko4lmhd, t46));
                        if (t47) {
                            gm_l14 = ((uint8_t)1);
                        } else {
                            void * t48 = gm_l2;
                            gm_t88rcucg1b7uk t49 = gm_l8;
                            uint8_t t50 = gm_f_is_error_8k27gd1(t48, GM_CONV(gm_csguankko4lmhd, t49));
                            gm_l14 = t50;
                        }
                        uint8_t t51 = gm_l14;
                        if (t51) {
                            gm_tkn42u7na3t81 t52;
                            memset(&t52, 0, sizeof t52);
                            F.ret = t52;
                            goto gm_fret;
                        }
                        gm_t88rcucg1b7uk t53 = gm_l8;
                        gm_t88rcucg1b7uk t54 = gm_l3;
                        uint8_t t55 = (!gm_eq9m6mvtmgde(((uint8_t *)&t53), ((uint8_t *)&t54)));
                        if (t55) {
                            gm_l4 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 162, 5);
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
    uint8_t t58 = gm_l4;
    uint8_t t59 = (uint8_t)!t58;
    if (t59) {
        gm_tkn42u7na3t81 t60;
        memset(&t60, 0, sizeof t60);
        F.ret = t60;
        goto gm_fret;
    }
    void * t61 = gm_l0;
    void * t62 = (void *)(((uint8_t *)t61) + 440);
    void * t63 = gm_l0;
    void * t64 = GM_LD(void *, (((uint8_t *)t63) + 384));
    void * t65 = gm_l0;
    gm_b16_8 t66 = gm_l1;
    gm_t88rcucg1b7uk t67 = gm_f_join_type_cck70vp_sso7d0d((void *)NULL, cx, NULL, t65, t66);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t68 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t62, t64, t67);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t68;
    gm_b16_8 t69 = gm_l1;
    gm_l10 = t69;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t70 = gm_l11;
            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t72 = (t70 < t71);
            if (!t72) {
                goto gm_lb6;
            }
            {
                void * t73 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t75 = gm_l11;
                {
                    {
                        gm_t88rcucg1b7uk t76 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t73) + (uintptr_t)t75 * 4));
                        gm_l12 = t76;
                        void * t77 = gm_l0;
                        void * t78 = (void *)(((uint8_t *)t77) + 440);
                        void * t79 = gm_l0;
                        void * t80 = GM_LD(void *, (((uint8_t *)t79) + 384));
                        gm_t88rcucg1b7uk t81 = gm_l12;
                        gm_t88rcucg1b7uk t82 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t78, t80, t81);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t82;
                        {
                            {
                                gm_t88rcucg1b7uk t83 = gm_l13;
                                gm_t88rcucg1b7uk t84 = gm_l9;
                                uint8_t t85 = (!gm_eq9m6mvtmgde(((uint8_t *)&t83), ((uint8_t *)&t84)));
                                if (!t85) {
                                    goto gm_lb12;
                                }
                                void * t86 = gm_l0;
                                gm_t88rcucg1b7uk t87 = gm_l13;
                                gm_t88rcucg1b7uk t88 = gm_l9;
                                gm_f_coercion_steps_ibqvhta_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t86, t87, t88);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t89 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                                        if (t89) {
                                            goto gm_lb14;
                                        }
                                        gm_l15 = ((uint8_t)1);
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                    {
                                        gm_l15 = ((uint8_t)0);
                                        goto gm_lb13;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 171, 32);
                                }
gm_lb13:;
                                uint8_t t90 = gm_l15;
                                if (!t90) {
                                    goto gm_lb12;
                                }
                                void * t91 = gm_l2;
                                gm_t88rcucg1b7uk t92 = gm_l13;
                                uint8_t t93 = gm_f_is_positional_array_6sufsk8(t91, GM_CONV(gm_csguankko4lmhd, t92));
                                if (t93) {
                                    void * t94 = gm_l2;
                                    gm_t88rcucg1b7uk t95 = gm_l9;
                                    gm_f_kind_jcnt4hm((void *)&gm_l19, t94, GM_CONV(gm_csguankko4lmhd, t95));
                                    {
                                        {
                                            uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                            uint8_t t97 = (uint8_t)(t96 == ((uint8_t)10ULL));
                                            if (!t97) {
                                                goto gm_lb17;
                                            }
                                            gm_l18 = ((uint8_t)1);
                                            goto gm_lb16;
                                        }
gm_lb17:;
                                        {
                                            gm_l18 = ((uint8_t)0);
                                            goto gm_lb16;
                                        }
gm_lb18:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 171, 109);
                                    }
gm_lb16:;
                                    uint8_t t98 = gm_l18;
                                    gm_l17 = t98;
                                } else {
                                    gm_l17 = ((uint8_t)0);
                                }
                                uint8_t t99 = gm_l17;
                                uint8_t t100 = (uint8_t)!t99;
                                if (!t100) {
                                    goto gm_lb12;
                                }
                                gm_tkn42u7na3t81 t101;
                                memset(&t101, 0, sizeof t101);
                                F.ret = t101;
                                goto gm_fret;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 169, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t102 = gm_l11;
            uint64_t t103 = (uint64_t)((uint64_t)t102 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t103;
        }
    }
gm_lb6:;
    gm_t88rcucg1b7uk t104 = gm_l9;
    gm_tkn42u7na3t81 t105;
    GM_ST(uint8_t, (uint8_t *)&t105 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t105 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t105), t104);
    ((uint8_t *)&t105)[4] = 1;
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
extern __attribute__((aligned(4))) void * gm_f_x_3s1slev(void *env, gm_node *cx, gm_node *inst);
