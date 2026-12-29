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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k10voes590i_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k2ua9ue91iv_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ke1o9nchpfo_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kg2a0b5p4sm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kg2nu7jeg7q_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ki39jj5pj1o_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint32_t f0; uint32_t f1; uint8_t f2; uint8_t pe[3]; } gm_tilqfqdpj446h;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_t9805qtonbsag f0; void * f1; } gm_t12ib7gg43lh0;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_b16_8 f1; } gm_thervm8j23qet;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tilqfqdpj446h) == 12 && _Alignof(gm_tilqfqdpj446h) == 4 && offsetof(gm_tilqfqdpj446h, f0) == 0 && offsetof(gm_tilqfqdpj446h, f1) == 4 && offsetof(gm_tilqfqdpj446h, f2) == 8, "layout of `(dst: u32, f: u32, second: bool)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[12]; unsigned __int128 f1; } gm_tl5jbgvjjt15g;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; } gm_tpfol4ocdvoij;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_trt0mvq732stt;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { uint32_t f0; uint32_t f1; uint64_t f2; gm_t88rcucg1b7uk f3; uint8_t pe[4]; } gm_tuipckodmso90;
_Static_assert(sizeof(gm_t12ib7gg43lh0) == 16 && _Alignof(gm_t12ib7gg43lh0) == 8 && offsetof(gm_t12ib7gg43lh0, f0) == 0 && offsetof(gm_t12ib7gg43lh0, f1) == 8, "layout of `(dst: ?u32, expr: ^Expr)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { void * f0; void * f1; gm_b16_8 f2; gm_trqfvmjtt4sij f3; gm_b16_8 f4; gm_b16_8 f5; gm_trqfvmjtt4sij f6; gm_trqfvmjtt4sij f7; uint32_t f8; uint32_t f9; } gm_t3k59klpjql8o;
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tfbnciphf3261 v1; gm_tl5jbgvjjt15g v2; gm_t88rcucg1b7uk v3; gm_t88rcucg1b7uk v4; } f1; } gm_t7b7esi3n9r90;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_te9hrk0u35rev v0; gm_te9hrk0u35rev v1; uint32_t v2; } f1; } gm_t7pnmbsgd9mnq;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_thervm8j23qet) == 24 && _Alignof(gm_thervm8j23qet) == 8 && offsetof(gm_thervm8j23qet, f0) == 0 && offsetof(gm_thervm8j23qet, f1) == 8, "layout of `(is_err: bool, body: []Inst)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tl5jbgvjjt15g) == 32 && _Alignof(gm_tl5jbgvjjt15g) == 16 && offsetof(gm_tl5jbgvjjt15g, f0) == 0 && offsetof(gm_tl5jbgvjjt15g, f1) == 16, "layout of `(ty: Ty, bits: u128)`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint64_t v0; gm_tuipckodmso90 v1; } f1; } gm_tm7ecnors0fq6;
_Static_assert(sizeof(gm_tpfol4ocdvoij) == 32 && _Alignof(gm_tpfol4ocdvoij) == 8 && offsetof(gm_tpfol4ocdvoij, f0) == 0 && offsetof(gm_tpfol4ocdvoij, f1) == 16 && offsetof(gm_tpfol4ocdvoij, f2) == 28, "layout of `(name: string, span: Span, ty: Ty)`");
typedef struct { gm_t9805qtonbsag f0; gm_t15hmfia7l7vj f1; uint8_t p2[4]; gm_b16_8 f2; } gm_tqkqc96a8t66p;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_trt0mvq732stt) == 32 && _Alignof(gm_trt0mvq732stt) == 8 && offsetof(gm_trt0mvq732stt, f0) == 0 && offsetof(gm_trt0mvq732stt, f1) == 8 && offsetof(gm_trt0mvq732stt, f2) == 24, "layout of `(dst: u32, bytes: string, c: bool)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; uint64_t v2; gm_tpfol4ocdvoij v3; uint32_t v4; } f1; } gm_tu78tssgij60g;
_Static_assert(sizeof(gm_tuipckodmso90) == 24 && _Alignof(gm_tuipckodmso90) == 8 && offsetof(gm_tuipckodmso90, f0) == 0 && offsetof(gm_tuipckodmso90, f1) == 4 && offsetof(gm_tuipckodmso90, f2) == 8 && offsetof(gm_tuipckodmso90, f3) == 16, "layout of `(local: u32, gen: u32, off: u64, ty: Ty)`");
typedef struct { uint32_t f0; gm_ts6oqppjh0ba3 f1; uint8_t p2[10]; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; } gm_t1ctgp8j1v2as;
typedef struct { gm_t7b7esi3n9r90 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_t1s3s9ds8udn4;
_Static_assert(sizeof(gm_t3k59klpjql8o) == 192 && _Alignof(gm_t3k59klpjql8o) == 8 && offsetof(gm_t3k59klpjql8o, f0) == 0 && offsetof(gm_t3k59klpjql8o, f1) == 8 && offsetof(gm_t3k59klpjql8o, f2) == 16 && offsetof(gm_t3k59klpjql8o, f3) == 32 && offsetof(gm_t3k59klpjql8o, f4) == 72 && offsetof(gm_t3k59klpjql8o, f5) == 88 && offsetof(gm_t3k59klpjql8o, f6) == 104 && offsetof(gm_t3k59klpjql8o, f7) == 144 && offsetof(gm_t3k59klpjql8o, f8) == 184 && offsetof(gm_t3k59klpjql8o, f9) == 188, "layout of `Elider`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
typedef struct { gm_t7b7esi3n9r90 f0; uint64_t f1; uint8_t pe[8]; } gm_t592joge1j4uv;
typedef struct { uint32_t f0; gm_tmn7n0n9raou5 f1; uint8_t p2[4]; gm_t7b7esi3n9r90 f2; } gm_t5hdm76ui2uro;
_Static_assert(sizeof(gm_t7b7esi3n9r90) == 48 && _Alignof(gm_t7b7esi3n9r90) == 16 && offsetof(gm_t7b7esi3n9r90, f0) == 0 && offsetof(gm_t7b7esi3n9r90, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_t7pnmbsgd9mnq) == 16 && _Alignof(gm_t7pnmbsgd9mnq) == 4 && offsetof(gm_t7pnmbsgd9mnq, f0) == 0 && offsetof(gm_t7pnmbsgd9mnq, f1) == 4, "layout of `Exit`");
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; uint32_t f2; uint8_t p3[12]; gm_t7b7esi3n9r90 f3; } gm_t8rrrcunvsibs;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t419mo45g7j0a v0; gm_t7b7esi3n9r90 v1; } f1; } gm_t9i04n6j2d1gi;
typedef struct { uint32_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[11]; gm_t7b7esi3n9r90 f2; } gm_tbto4k5jg9fve;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; uint32_t f2; uint8_t pe[12]; } gm_tcpisgbff1dqv;
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t p2[3]; uint32_t f2; uint8_t pe[8]; } gm_tejc6vv5sqno9;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; } gm_tf4lk4crue8vt;
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t pe[15]; } gm_tf8kfhcnval78;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; uint8_t f4; uint8_t p5[7]; uint64_t f5; } gm_tgroihbjsmdvm;
typedef struct { gm_tu78tssgij60g f0; gm_b16_8 f1; } gm_tlg23kb3oj23s;
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_t7b7esi3n9r90 v1; gm_t419mo45g7j0a v2; } f1; } gm_tllthq21h2f0k;
_Static_assert(sizeof(gm_tm7ecnors0fq6) == 32 && _Alignof(gm_tm7ecnors0fq6) == 8 && offsetof(gm_tm7ecnors0fq6, f0) == 0 && offsetof(gm_tm7ecnors0fq6, f1) == 8, "layout of `Sym`");
typedef struct { gm_b16_8 f0; gm_t7b7esi3n9r90 f1; } gm_tmvmieab1acso;
_Static_assert(sizeof(gm_tqkqc96a8t66p) == 40 && _Alignof(gm_tqkqc96a8t66p) == 8 && offsetof(gm_tqkqc96a8t66p, f0) == 0 && offsetof(gm_tqkqc96a8t66p, f1) == 8 && offsetof(gm_tqkqc96a8t66p, f2) == 24, "layout of `(dst: ?u32, op: Builtin, args: []Value)`");
typedef struct { uint32_t f0; uint8_t f1; uint8_t p2[11]; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; } gm_tr6ll1dg9imrl;
typedef struct { gm_t7b7esi3n9r90 f0; gm_t7b7esi3n9r90 f1; } gm_tthvfhsvm2g0s;
_Static_assert(sizeof(gm_tu78tssgij60g) == 40 && _Alignof(gm_tu78tssgij60g) == 8 && offsetof(gm_tu78tssgij60g, f0) == 0 && offsetof(gm_tu78tssgij60g, f1) == 8, "layout of `Base`");
typedef struct { gm_tm7ecnors0fq6 f0; gm_tm7ecnors0fq6 f1; uint8_t f2; uint8_t pe[7]; } gm_tv1gaqputuep6;
typedef struct { gm_t9805qtonbsag f0; uint8_t p1[8]; gm_tllthq21h2f0k f1; gm_b16_8 f2; } gm_t116nudii5c54;
_Static_assert(sizeof(gm_t1ctgp8j1v2as) == 112 && _Alignof(gm_t1ctgp8j1v2as) == 16 && offsetof(gm_t1ctgp8j1v2as, f0) == 0 && offsetof(gm_t1ctgp8j1v2as, f1) == 4 && offsetof(gm_t1ctgp8j1v2as, f2) == 16 && offsetof(gm_t1ctgp8j1v2as, f3) == 64, "layout of `(dst: u32, op: BinOp, a: Value, b: Value)`");
_Static_assert(sizeof(gm_t1s3s9ds8udn4) == 80 && _Alignof(gm_t1s3s9ds8udn4) == 16 && offsetof(gm_t1s3s9ds8udn4, f0) == 0 && offsetof(gm_t1s3s9ds8udn4, f1) == 48 && offsetof(gm_t1s3s9ds8udn4, f2) == 64, "layout of `(cond: Value, then: []Inst, else_: []Inst)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tv1gaqputuep6 f1; } gm_t2q86r30n2ngm;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; uint8_t f2; uint8_t pe[7]; } gm_t3349g713hmcr;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; uint32_t f2; uint8_t pe[4]; } gm_t4j77n1ssj077;
_Static_assert(sizeof(gm_t592joge1j4uv) == 64 && _Alignof(gm_t592joge1j4uv) == 16 && offsetof(gm_t592joge1j4uv, f0) == 0 && offsetof(gm_t592joge1j4uv, f1) == 48, "layout of `(index: Value, size: u64)`");
_Static_assert(sizeof(gm_t5hdm76ui2uro) == 64 && _Alignof(gm_t5hdm76ui2uro) == 16 && offsetof(gm_t5hdm76ui2uro, f0) == 0 && offsetof(gm_t5hdm76ui2uro, f1) == 4 && offsetof(gm_t5hdm76ui2uro, f2) == 16, "layout of `(dst: u32, kind: Coercion, v: Value)`");
typedef struct { gm_tlg23kb3oj23s f0; uint8_t p1[8]; gm_t7b7esi3n9r90 f1; } gm_t6fp3q71vjrmk;
typedef struct { gm_t7b7esi3n9r90 f0; gm_tlg23kb3oj23s f1; uint8_t f2; uint8_t pe[7]; } gm_t6j9ipvj0d6k5;
typedef struct { gm_t7pnmbsgd9mnq f0; gm_tf8kfhcnval78 f1; } gm_t7dcjsiqi95h3;
_Static_assert(sizeof(gm_t8rrrcunvsibs) == 128 && _Alignof(gm_t8rrrcunvsibs) == 16 && offsetof(gm_t8rrrcunvsibs, f0) == 0 && offsetof(gm_t8rrrcunvsibs, f1) == 16 && offsetof(gm_t8rrrcunvsibs, f2) == 64 && offsetof(gm_t8rrrcunvsibs, f3) == 80, "layout of `(dst: u32, whole: Value, index: u32, v: Value)`");
_Static_assert(sizeof(gm_t9i04n6j2d1gi) == 64 && _Alignof(gm_t9i04n6j2d1gi) == 16 && offsetof(gm_t9i04n6j2d1gi, f0) == 0 && offsetof(gm_t9i04n6j2d1gi, f1) == 16, "layout of `Sink`");
_Static_assert(sizeof(gm_tbto4k5jg9fve) == 64 && _Alignof(gm_tbto4k5jg9fve) == 16 && offsetof(gm_tbto4k5jg9fve, f0) == 0 && offsetof(gm_tbto4k5jg9fve, f1) == 4 && offsetof(gm_tbto4k5jg9fve, f2) == 16, "layout of `(dst: u32, op: UnOp, a: Value)`");
_Static_assert(sizeof(gm_tcpisgbff1dqv) == 80 && _Alignof(gm_tcpisgbff1dqv) == 16 && offsetof(gm_tcpisgbff1dqv, f0) == 0 && offsetof(gm_tcpisgbff1dqv, f1) == 16 && offsetof(gm_tcpisgbff1dqv, f2) == 64, "layout of `(dst: u32, v: Value, index: u32)`");
_Static_assert(sizeof(gm_tejc6vv5sqno9) == 64 && _Alignof(gm_tejc6vv5sqno9) == 16 && offsetof(gm_tejc6vv5sqno9, f0) == 0 && offsetof(gm_tejc6vv5sqno9, f1) == 48 && offsetof(gm_tejc6vv5sqno9, f2) == 52, "layout of `(cond: Value, negated: bool, label: u32)`");
_Static_assert(sizeof(gm_tf4lk4crue8vt) == 64 && _Alignof(gm_tf4lk4crue8vt) == 16 && offsetof(gm_tf4lk4crue8vt, f0) == 0 && offsetof(gm_tf4lk4crue8vt, f1) == 16, "layout of `(dst: u32, v: Value)`");
_Static_assert(sizeof(gm_tf8kfhcnval78) == 64 && _Alignof(gm_tf8kfhcnval78) == 16 && offsetof(gm_tf8kfhcnval78, f0) == 0 && offsetof(gm_tf8kfhcnval78, f1) == 48, "layout of `?Value`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tb31k5l794t7p v0; gm_t592joge1j4uv v1; gm_t592joge1j4uv v2; gm_tlcm4lvu3g1a8 v3; } f1; } gm_tfqmtuprvunod;
typedef struct { uint32_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[11]; gm_tf8kfhcnval78 f2; } gm_tg85uffmq8b38;
_Static_assert(sizeof(gm_tgroihbjsmdvm) == 176 && _Alignof(gm_tgroihbjsmdvm) == 16 && offsetof(gm_tgroihbjsmdvm, f0) == 0 && offsetof(gm_tgroihbjsmdvm, f1) == 16 && offsetof(gm_tgroihbjsmdvm, f2) == 64 && offsetof(gm_tgroihbjsmdvm, f3) == 112 && offsetof(gm_tgroihbjsmdvm, f4) == 160 && offsetof(gm_tgroihbjsmdvm, f5) == 168, "layout of `(dst: u32, ptr: Value, lo: Value, hi: Value, inclusive: bool, size: u64)`");
typedef struct { gm_t7b7esi3n9r90 f0; gm_t7b7esi3n9r90 f1; gm_tf8kfhcnval78 f2; uint8_t f3; uint8_t pe[15]; } gm_thvv7nb91atip;
typedef struct { gm_t9i04n6j2d1gi f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_tf8kfhcnval78 f4; } gm_tihh2qes0hpd4;
typedef struct { gm_tv1gaqputuep6 f0; uint8_t f1; uint8_t pe[7]; } gm_tjdjicdhiqk6f;
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tf4lk4crue8vt v1; gm_tmvmieab1acso v2; } f1; } gm_tkgci6o4gktbf;
_Static_assert(sizeof(gm_tlg23kb3oj23s) == 56 && _Alignof(gm_tlg23kb3oj23s) == 8 && offsetof(gm_tlg23kb3oj23s, f0) == 0 && offsetof(gm_tlg23kb3oj23s, f1) == 40, "layout of `Place`");
_Static_assert(sizeof(gm_tllthq21h2f0k) == 64 && _Alignof(gm_tllthq21h2f0k) == 16 && offsetof(gm_tllthq21h2f0k, f0) == 0 && offsetof(gm_tllthq21h2f0k, f1) == 16, "layout of `Callee`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; } gm_tlpcrb3vu6o2d;
_Static_assert(sizeof(gm_tmvmieab1acso) == 64 && _Alignof(gm_tmvmieab1acso) == 16 && offsetof(gm_tmvmieab1acso, f0) == 0 && offsetof(gm_tmvmieab1acso, f1) == 16, "layout of `(decls: []u32, v: Value)`");
_Static_assert(sizeof(gm_tr6ll1dg9imrl) == 112 && _Alignof(gm_tr6ll1dg9imrl) == 16 && offsetof(gm_tr6ll1dg9imrl, f0) == 0 && offsetof(gm_tr6ll1dg9imrl, f1) == 4 && offsetof(gm_tr6ll1dg9imrl, f2) == 16 && offsetof(gm_tr6ll1dg9imrl, f3) == 64, "layout of `(dst: u32, negated: bool, a: Value, b: Value)`");
_Static_assert(sizeof(gm_tthvfhsvm2g0s) == 96 && _Alignof(gm_tthvfhsvm2g0s) == 16 && offsetof(gm_tthvfhsvm2g0s, f0) == 0 && offsetof(gm_tthvfhsvm2g0s, f1) == 48, "layout of `(index: Value, len: Value)`");
_Static_assert(sizeof(gm_tv1gaqputuep6) == 72 && _Alignof(gm_tv1gaqputuep6) == 8 && offsetof(gm_tv1gaqputuep6, f0) == 0 && offsetof(gm_tv1gaqputuep6, f1) == 32 && offsetof(gm_tv1gaqputuep6, f2) == 64, "layout of `Cmp`");
typedef struct { uint32_t f0; uint32_t f1; gm_b16_8 f2; uint8_t p3[8]; gm_tf8kfhcnval78 f3; gm_b16_8 f4; } gm_tvdggnhat0k99;
typedef struct { uint32_t f0; uint32_t f1; uint8_t p2[8]; gm_tf8kfhcnval78 f2; } gm_tvv8lnu6a3ppj;
_Static_assert(sizeof(gm_t116nudii5c54) == 96 && _Alignof(gm_t116nudii5c54) == 16 && offsetof(gm_t116nudii5c54, f0) == 0 && offsetof(gm_t116nudii5c54, f1) == 16 && offsetof(gm_t116nudii5c54, f2) == 80, "layout of `(dst: ?u32, callee: Callee, args: []Value)`");
_Static_assert(sizeof(gm_t2q86r30n2ngm) == 80 && _Alignof(gm_t2q86r30n2ngm) == 8 && offsetof(gm_t2q86r30n2ngm, f0) == 0 && offsetof(gm_t2q86r30n2ngm, f1) == 8, "layout of `TempCmp`");
_Static_assert(sizeof(gm_t3349g713hmcr) == 72 && _Alignof(gm_t3349g713hmcr) == 8 && offsetof(gm_t3349g713hmcr, f0) == 0 && offsetof(gm_t3349g713hmcr, f1) == 8 && offsetof(gm_t3349g713hmcr, f2) == 64, "layout of `(dst: u32, place: Place, result: bool)`");
_Static_assert(sizeof(gm_t4j77n1ssj077) == 72 && _Alignof(gm_t4j77n1ssj077) == 8 && offsetof(gm_t4j77n1ssj077, f0) == 0 && offsetof(gm_t4j77n1ssj077, f1) == 8 && offsetof(gm_t4j77n1ssj077, f2) == 64, "layout of `(dst: u32, place: Place, variant: u32)`");
_Static_assert(sizeof(gm_t6fp3q71vjrmk) == 112 && _Alignof(gm_t6fp3q71vjrmk) == 16 && offsetof(gm_t6fp3q71vjrmk, f0) == 0 && offsetof(gm_t6fp3q71vjrmk, f1) == 64, "layout of `(place: Place, v: Value)`");
_Static_assert(sizeof(gm_t6j9ipvj0d6k5) == 112 && _Alignof(gm_t6j9ipvj0d6k5) == 16 && offsetof(gm_t6j9ipvj0d6k5, f0) == 0 && offsetof(gm_t6j9ipvj0d6k5, f1) == 48 && offsetof(gm_t6j9ipvj0d6k5, f2) == 104, "layout of `(present: Value, place: Place, result: bool)`");
_Static_assert(sizeof(gm_t7dcjsiqi95h3) == 80 && _Alignof(gm_t7dcjsiqi95h3) == 16 && offsetof(gm_t7dcjsiqi95h3, f0) == 0 && offsetof(gm_t7dcjsiqi95h3, f1) == 16, "layout of `(kind: Exit, v: ?Value)`");
_Static_assert(sizeof(gm_tfqmtuprvunod) == 80 && _Alignof(gm_tfqmtuprvunod) == 16 && offsetof(gm_tfqmtuprvunod, f0) == 0 && offsetof(gm_tfqmtuprvunod, f1) == 16, "layout of `Proj`");
_Static_assert(sizeof(gm_tg85uffmq8b38) == 80 && _Alignof(gm_tg85uffmq8b38) == 16 && offsetof(gm_tg85uffmq8b38, f0) == 0 && offsetof(gm_tg85uffmq8b38, f1) == 4 && offsetof(gm_tg85uffmq8b38, f2) == 16, "layout of `(dst: u32, kind: Wrap, v: ?Value)`");
_Static_assert(sizeof(gm_thvv7nb91atip) == 176 && _Alignof(gm_thvv7nb91atip) == 16 && offsetof(gm_thvv7nb91atip, f0) == 0 && offsetof(gm_thvv7nb91atip, f1) == 48 && offsetof(gm_thvv7nb91atip, f2) == 96 && offsetof(gm_thvv7nb91atip, f3) == 160, "layout of `(lo: Value, hi: Value, len: ?Value, inclusive: bool)`");
_Static_assert(sizeof(gm_tihh2qes0hpd4) == 176 && _Alignof(gm_tihh2qes0hpd4) == 16 && offsetof(gm_tihh2qes0hpd4, f0) == 0 && offsetof(gm_tihh2qes0hpd4, f1) == 64 && offsetof(gm_tihh2qes0hpd4, f2) == 80 && offsetof(gm_tihh2qes0hpd4, f3) == 96 && offsetof(gm_tihh2qes0hpd4, f4) == 112, "layout of `(sink: Sink, pieces: []const string, specs: []const FmtSpec, args: []Value, table: ?Value)`");
_Static_assert(sizeof(gm_tjdjicdhiqk6f) == 80 && _Alignof(gm_tjdjicdhiqk6f) == 8 && offsetof(gm_tjdjicdhiqk6f, f0) == 0 && offsetof(gm_tjdjicdhiqk6f, f1) == 72, "layout of `?Cmp`");
_Static_assert(sizeof(gm_tkgci6o4gktbf) == 80 && _Alignof(gm_tkgci6o4gktbf) == 16 && offsetof(gm_tkgci6o4gktbf, f0) == 0 && offsetof(gm_tkgci6o4gktbf, f1) == 16, "layout of `Handler`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tthvfhsvm2g0s v0; gm_thvv7nb91atip v1; gm_t6j9ipvj0d6k5 v2; } f1; } gm_tkj0hg83g38nr;
_Static_assert(sizeof(gm_tlpcrb3vu6o2d) == 64 && _Alignof(gm_tlpcrb3vu6o2d) == 8 && offsetof(gm_tlpcrb3vu6o2d, f0) == 0 && offsetof(gm_tlpcrb3vu6o2d, f1) == 8, "layout of `(dst: u32, place: Place)`");
_Static_assert(sizeof(gm_tvdggnhat0k99) == 112 && _Alignof(gm_tvdggnhat0k99) == 16 && offsetof(gm_tvdggnhat0k99, f0) == 0 && offsetof(gm_tvdggnhat0k99, f1) == 4 && offsetof(gm_tvdggnhat0k99, f2) == 8 && offsetof(gm_tvdggnhat0k99, f3) == 32 && offsetof(gm_tvdggnhat0k99, f4) == 96, "layout of `(label: u32, tir_label: u32, install: []Inst, on: ?Value, body: []Inst)`");
_Static_assert(sizeof(gm_tvv8lnu6a3ppj) == 80 && _Alignof(gm_tvv8lnu6a3ppj) == 16 && offsetof(gm_tvv8lnu6a3ppj, f0) == 0 && offsetof(gm_tvv8lnu6a3ppj, f1) == 4 && offsetof(gm_tvv8lnu6a3ppj, f2) == 16, "layout of `(dst: u32, variant: u32, payload: ?Value)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tf4lk4crue8vt v0; gm_tlpcrb3vu6o2d v1; gm_tlpcrb3vu6o2d v2; gm_t1ctgp8j1v2as v3; gm_tbto4k5jg9fve v4; gm_tr6ll1dg9imrl v5; gm_t5hdm76ui2uro v6; gm_tqkqc96a8t66p v7; gm_t116nudii5c54 v8; gm_tiilmfd16v3fc v9; gm_trt0mvq732stt v10; gm_tf4lk4crue8vt v11; gm_tgroihbjsmdvm v12; gm_tihh2qes0hpd4 v13; gm_tvv8lnu6a3ppj v14; gm_tg85uffmq8b38 v15; gm_tilqfqdpj446h v16; gm_tcc1rq4n1avb2 v17; gm_tcc1rq4n1avb2 v18; gm_ttggq7ng4kp3p v19; gm_tr6ll1dg9imrl v20; gm_tcpisgbff1dqv v21; gm_t8rrrcunvsibs v22; gm_t3349g713hmcr v23; gm_t4j77n1ssj077 v24; gm_t6fp3q71vjrmk v25; gm_tkj0hg83g38nr v26; gm_tiilmfd16v3fc v27; gm_tiilmfd16v3fc v28; gm_t1s3s9ds8udn4 v29; uint32_t v30; gm_tejc6vv5sqno9 v31; gm_tf8kfhcnval78 v32; gm_thervm8j23qet v33; gm_t7b7esi3n9r90 v34; gm_tf8kfhcnval78 v35; gm_b16_8 v36; gm_tvdggnhat0k99 v37; gm_tkgci6o4gktbf v38; gm_t7dcjsiqi95h3 v39; gm_tthvfhsvm2g0s v40; gm_t7b7esi3n9r90 v41; uint32_t v42; gm_t12ib7gg43lh0 v43; } f1; } gm_t9i5p4vfocfbn;
_Static_assert(sizeof(gm_tkj0hg83g38nr) == 192 && _Alignof(gm_tkj0hg83g38nr) == 16 && offsetof(gm_tkj0hg83g38nr, f0) == 0 && offsetof(gm_tkj0hg83g38nr, f1) == 16, "layout of `Check`");
_Static_assert(sizeof(gm_t9i5p4vfocfbn) == 208 && _Alignof(gm_t9i5p4vfocfbn) == 16 && offsetof(gm_t9i5p4vfocfbn, f0) == 0 && offsetof(gm_t9i5p4vfocfbn, f1) == 16, "layout of `Op`");
typedef struct { gm_t9i5p4vfocfbn f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tubqsdh4i3i0g;
_Static_assert(sizeof(gm_tubqsdh4i3i0g) == 224 && _Alignof(gm_tubqsdh4i3i0g) == 16 && offsetof(gm_tubqsdh4i3i0g, f0) == 0 && offsetof(gm_tubqsdh4i3i0g, f1) == 208, "layout of `Inst`");
struct gm_fr_cmp_of_27ao0j3 {
    gm_frame h;
    gm_tjdjicdhiqk6f ret;
};
struct gm_fr_comparison_c2aetd2 {
    gm_frame h;
    gm_tjdjicdhiqk6f ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_5h14t04 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_k1nfkkq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_padgogk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_elide_checks_s9bgk65 {
    gm_frame h;
    gm_t3k59klpjql8o l2; /* e */
    uint32_t ret;
};
struct gm_fr_empty_slice_cq1ve68 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_nue4tn3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_followed_f4uav3s {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_forget_since_3v2e6hi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_havoc_all_psqvvsq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_havoc_fq0gr83 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_holds_qjf219d {
    gm_frame h;
    gm_tv1gaqputuep6 l6; /* f */
    gm_tv1gaqputuep6 l10; /* g */
    uint8_t ret;
};
struct gm_fr_is_unsigned_12b42v0 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_learn_bg3djpd {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* cond */
    gm_tv1gaqputuep6 l4; /* c */
    gm_tv1gaqputuep6 l5; /* fact */
    gm_b0_1 ret;
};
struct gm_fr_leaves_2uhc28a {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_hoac6rk {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_jmqem24 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_load_sym_cf03dbc {
    gm_frame h;
    gm_tfqmtuprvunod l7; /* x */
    gm_tm7ecnors0fq6 ret;
};
struct gm_fr_nested_j61tpae {
    gm_frame h;
    gm_tf8kfhcnval78 l2; /* cond */
    gm_t7b7esi3n9r90 l6; /* c */
    gm_b16_8 ret;
};
struct gm_fr_note_stores_ijl61ps {
    gm_frame h;
    gm_tubqsdh4i3i0g l5; /* i */
    gm_tlg23kb3oj23s l6; /* p */
    uint8_t ret;
};
struct gm_fr_plain_t32bme8 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_proven_vei0gi0 {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* index */
    gm_t7b7esi3n9r90 l2; /* len */
    uint8_t ret;
};
struct gm_fr_push_ihqmmda {
    gm_frame h;
    gm_tv1gaqputuep6 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_rcevpkn {
    gm_frame h;
    gm_t2q86r30n2ngm l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_range_proven_61q0qtr {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* lo */
    gm_t7b7esi3n9r90 l2; /* hi */
    gm_tf8kfhcnval78 l3; /* len */
    gm_t7b7esi3n9r90 l7; /* n */
    uint8_t ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_a8851lm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_p1hp1t2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_same_pen5lq3 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_step_6i5283s {
    gm_frame h;
    gm_tkj0hg83g38nr l2; /* c */
    gm_t7b7esi3n9r90 l3; /* i */
    gm_t7b7esi3n9r90 l4; /* n */
    gm_t7b7esi3n9r90 l5; /* lo */
    gm_t7b7esi3n9r90 l6; /* hi */
    gm_tf8kfhcnval78 l7; /* len */
    gm_t7b7esi3n9r90 l10; /* v */
    gm_tlg23kb3oj23s l12; /* p */
    gm_t7b7esi3n9r90 l15; /* a */
    gm_t7b7esi3n9r90 l16; /* b */
    gm_tv1gaqputuep6 l19; /* c */
    gm_tlg23kb3oj23s l20; /* p */
    gm_t7b7esi3n9r90 l21; /* v */
    gm_t7b7esi3n9r90 l23; /* c */
    gm_t7b7esi3n9r90 l25; /* c */
    gm_tf8kfhcnval78 l39; /* on */
    uint8_t ret;
};
struct gm_fr_stored_9gdkkdh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sym_of_q0v11rf {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* v */
    gm_tm7ecnors0fq6 ret;
};
struct gm_fr_truncate_p9n7n5b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_walk_i8nc7n2 {
    gm_frame h;
    gm_b16_8 ret;
};
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void gm_f_cmp_of_27ao0j3(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_tjdjicdhiqk6f gm_f_cmp_of_27ao0j3_c(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_comparison_c2aetd2(void *gm_out, gm_ts6oqppjh0ba3 a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_tjdjicdhiqk6f gm_f_comparison_c2aetd2_c(gm_ts6oqppjh0ba3 a0, gm_tm7ecnors0fq6 a1, gm_tm7ecnors0fq6 a2);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_5h14t04(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_k1nfkkq(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_padgogk(void * a0);
__attribute__((aligned(4))) uint32_t gm_f_elide_checks_s9bgk65(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint32_t gm_f_elide_checks_s9bgk65_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint32_t gm_f_elide_checks_s9bgk65_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint32_t gm_f_elide_checks_s9bgk65_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_cq1ve68(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_nue4tn3(void);
__attribute__((aligned(4))) uint8_t gm_f_followed_f4uav3s(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_forget_since_3v2e6hi(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_5tbvv4o(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_5tbvv4o_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_5tbvv4o_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_5tbvv4o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_c7cv9n3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_c7cv9n3_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_c7cv9n3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_c7cv9n3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) void gm_f_havoc_all_psqvvsq(void * a0);
__attribute__((aligned(4))) void gm_f_havoc_fq0gr83(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_holds_qjf219d(void * a0, const void * a1, const void * a2, uint8_t a3);
__attribute__((aligned(4))) uint8_t gm_f_holds_qjf219d_c(void * a0, gm_tm7ecnors0fq6 a1, gm_tm7ecnors0fq6 a2, uint8_t a3);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_s66djm7(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unsigned_12b42v0(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_learn_bg3djpd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_learn_bg3djpd_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_learn_bg3djpd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_learn_bg3djpd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) uint8_t gm_f_leaves_2uhc28a(gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hoac6rk(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hoac6rk_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hoac6rk_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hoac6rk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jmqem24(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jmqem24_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jmqem24_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jmqem24_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_load_sym_cf03dbc(void *gm_out, void * a0, void * a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) gm_tm7ecnors0fq6 gm_f_load_sym_cf03dbc_c(void * a0, void * a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_ah1cvnb(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_ah1cvnb_s3ehn79(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_ah1cvnb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_ah1cvnb_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_s3ehn79(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_nested_j61tpae(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, uint8_t a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_nested_j61tpae_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, uint8_t a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_nested_j61tpae_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, uint8_t a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_nested_j61tpae_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, uint8_t a3);
__attribute__((aligned(4))) uint8_t gm_f_note_stores_ijl61ps(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_note_stores_ijl61ps_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_note_stores_ijl61ps_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_note_stores_ijl61ps_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_plain_t32bme8(const void * a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) uint8_t gm_f_plain_t32bme8_c(gm_tm7ecnors0fq6 a0, gm_tm7ecnors0fq6 a1, uint8_t a2);
__attribute__((aligned(4))) uint8_t gm_f_proven_vei0gi0(void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_proven_vei0gi0_c(void * a0, gm_t7b7esi3n9r90 a1, gm_t7b7esi3n9r90 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ihqmmda(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ihqmmda_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ihqmmda_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ihqmmda_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rcevpkn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rcevpkn_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rcevpkn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rcevpkn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_range_proven_61q0qtr(void * a0, const void * a1, const void * a2, const void * a3, uint8_t a4);
__attribute__((aligned(4))) uint8_t gm_f_range_proven_61q0qtr_c(void * a0, gm_t7b7esi3n9r90 a1, gm_t7b7esi3n9r90 a2, gm_tf8kfhcnval78 a3, uint8_t a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a8851lm(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a8851lm_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a8851lm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a8851lm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p1hp1t2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p1hp1t2_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p1hp1t2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p1hp1t2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) uint8_t gm_f_same_pen5lq3(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_same_pen5lq3_c(gm_tm7ecnors0fq6 a0, gm_tm7ecnors0fq6 a1);
__attribute__((aligned(4))) uint8_t gm_f_step_6i5283s(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_step_6i5283s_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_step_6i5283s_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_step_6i5283s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_stored_9gdkkdh(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint8_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_stored_9gdkkdh_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint8_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_stored_9gdkkdh_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint8_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_stored_9gdkkdh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_sym_of_q0v11rf(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) gm_tm7ecnors0fq6 gm_f_sym_of_q0v11rf_c(void * a0, gm_t7b7esi3n9r90 a1);
inline __attribute__((aligned(4))) void gm_f_truncate_p9n7n5b(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_value_type_p69quvj(void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_walk_i8nc7n2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_walk_i8nc7n2_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_walk_i8nc7n2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_walk_i8nc7n2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
extern const gm_k10voes590i_t gm_k10voes590i[1] __attribute__((aligned(8)));
extern const gm_k2ua9ue91iv_t gm_k2ua9ue91iv[1] __attribute__((aligned(8)));
extern const gm_ke1o9nchpfo_t gm_ke1o9nchpfo[1] __attribute__((aligned(8)));
extern const gm_kg2a0b5p4sm_t gm_kg2a0b5p4sm[1] __attribute__((aligned(8)));
extern const gm_kg2nu7jeg7q_t gm_kg2nu7jeg7q[1] __attribute__((aligned(8)));
extern const gm_ki39jj5pj1o_t gm_ki39jj5pj1o[1] __attribute__((aligned(8)));
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcljn8aau5qd4v[];
extern const char gm_srcrgc9bkquf6nr[];
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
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
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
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
inline __attribute__((aligned(4))) void gm_f_deinit_5h14t04(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_5h14t04 F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)80ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_nue4tn3();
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
inline __attribute__((aligned(4))) void gm_f_deinit_k1nfkkq(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_k1nfkkq F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)72ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_cq1ve68();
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
inline __attribute__((aligned(4))) void gm_f_deinit_padgogk(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_padgogk F;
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
    gm_b16_8 t21 = gm_f_empty_slice_d914i5u();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_cq1ve68(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_cq1ve68 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_nue4tn3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_nue4tn3 F;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_unsigned_12b42v0(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_unsigned_12b42v0 F;
    void * gm_l0; /* e */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 75u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_integer_8d4f9ek(t4, GM_CONV(gm_csguankko4lmhd, t5));
    if (t6) {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        void * t9 = (void *)(((uint8_t *)t8) + 8);
        gm_t88rcucg1b7uk t10 = gm_l1;
        uint8_t t11 = gm_f_is_signed_integer_s66djm7(t9, GM_CONV(gm_csguankko4lmhd, t10));
        uint8_t t12 = (uint8_t)!t11;
        gm_l2 = t12;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t13 = gm_l2;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_hoac6rk(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hoac6rk F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_nue4tn3();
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
inline __attribute__((aligned(4))) void gm_f_list_hoac6rk_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hoac6rk F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_nue4tn3();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_hoac6rk_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hoac6rk F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_nue4tn3();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_hoac6rk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hoac6rk F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_nue4tn3();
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
inline __attribute__((aligned(4))) void gm_f_list_jmqem24(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jmqem24 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_cq1ve68();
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
inline __attribute__((aligned(4))) void gm_f_list_jmqem24_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jmqem24 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_cq1ve68();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_jmqem24_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jmqem24 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_cq1ve68();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_jmqem24_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jmqem24 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_cq1ve68();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ihqmmda(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_ihqmmda F;
    void * gm_l0; /* l */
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
        gm_b16_8 t9 = gm_f_empty_slice_cq1ve68();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_a8851lm((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)a1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ihqmmda_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_ihqmmda F;
    void * gm_l0; /* l */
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
        gm_b16_8 t9 = gm_f_empty_slice_cq1ve68();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_a8851lm_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)a1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ihqmmda_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_ihqmmda F;
    void * gm_l0; /* l */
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
        gm_b16_8 t9 = gm_f_empty_slice_cq1ve68();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_a8851lm_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)a1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ihqmmda_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_ihqmmda F;
    void * gm_l0; /* l */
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
        gm_b16_8 t9 = gm_f_empty_slice_cq1ve68();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_a8851lm_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)a1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_2onqfca_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rcevpkn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_rcevpkn F;
    void * gm_l0; /* l */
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
        gm_b16_8 t9 = gm_f_empty_slice_nue4tn3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_p1hp1t2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)a1), 80);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rcevpkn_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_rcevpkn F;
    void * gm_l0; /* l */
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
        gm_b16_8 t9 = gm_f_empty_slice_nue4tn3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_p1hp1t2_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)a1), 80);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rcevpkn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_rcevpkn F;
    void * gm_l0; /* l */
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
        gm_b16_8 t9 = gm_f_empty_slice_nue4tn3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_p1hp1t2_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)a1), 80);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rcevpkn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_rcevpkn F;
    void * gm_l0; /* l */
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
        gm_b16_8 t9 = gm_f_empty_slice_nue4tn3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_p1hp1t2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)a1), 80);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a8851lm(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_a8851lm F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a8851lm_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_a8851lm F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a8851lm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_a8851lm F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a8851lm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_a8851lm F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p1hp1t2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_p1hp1t2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p1hp1t2_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_p1hp1t2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p1hp1t2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_p1hp1t2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p1hp1t2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_p1hp1t2 F;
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
inline __attribute__((aligned(4))) void gm_f_truncate_p9n7n5b(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_p9n7n5b F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
inline __attribute__((aligned(4))) void gm_f_cmp_of_27ao0j3(void *gm_out, void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cmp_of_27ao0j3 F;
    void * gm_l0; /* e */
    uint32_t gm_l1; /* t */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 206u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 32) + 8));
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
                if (o11) gm_trap("integer overflow in `-`", gm_srcljn8aau5qd4v, 139, 9);
                uint64_t t13 = r10;
                gm_l2 = t13;
                void * t14 = gm_l0;
                void * t15 = GM_LD(void *, (((uint8_t *)t14) + 32));
                uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 32) + 8));
                uint64_t t17 = gm_l2;
                if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_srcljn8aau5qd4v, 140, 12);
                uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)t15) + (uintptr_t)t17 * 80));
                uint32_t t19 = gm_l1;
                uint8_t t20 = ((t18 == t19));
                if (t20) {
                    void * t21 = gm_l0;
                    void * t22 = GM_LD(void *, (((uint8_t *)t21) + 32));
                    uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 32) + 8));
                    uint64_t t24 = gm_l2;
                    if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcljn8aau5qd4v, 140, 41);
                    gm_tv1gaqputuep6 t25 = GM_LD(gm_tv1gaqputuep6, ((((uint8_t *)t22) + (uintptr_t)t24 * 80) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tjdjicdhiqk6f *)gm_out) + 73, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tjdjicdhiqk6f *)gm_out) + 74, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tjdjicdhiqk6f *)gm_out) + 76, 0);
                    GM_ST(gm_tv1gaqputuep6, ((uint8_t *)&(*(gm_tjdjicdhiqk6f *)gm_out)), t25);
                    ((uint8_t *)&(*(gm_tjdjicdhiqk6f *)gm_out))[72] = 1;
                    goto gm_fdone;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    memset(&(*(gm_tjdjicdhiqk6f *)gm_out), 0, sizeof (*(gm_tjdjicdhiqk6f *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tjdjicdhiqk6f gm_f_cmp_of_27ao0j3_c(void * a0, uint32_t a1) { gm_tjdjicdhiqk6f gm_r; gm_f_cmp_of_27ao0j3(&gm_r, a0, a1); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_comparison_c2aetd2(void *gm_out, gm_ts6oqppjh0ba3 a0, const void * a1, const void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_comparison_c2aetd2 F;
    gm_ts6oqppjh0ba3 gm_l0; /* op */
    gm_tm7ecnors0fq6 gm_l1; /* a */
    gm_tm7ecnors0fq6 gm_l2; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 698u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tjdjicdhiqk6f gm_l3;
    {
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)10ULL));
            if (!t9) {
                goto gm_lb2;
            }
            {
                gm_tm7ecnors0fq6 t10 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)a1));
                gm_tm7ecnors0fq6 t11 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)a2));
                gm_tv1gaqputuep6 t12;
                GM_ST(uint8_t, (uint8_t *)&t12 + 65, 0);
                GM_ST(uint16_t, (uint8_t *)&t12 + 66, 0);
                GM_ST(uint32_t, (uint8_t *)&t12 + 68, 0);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&t12 + 0), t10);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&t12 + 32), t11);
                GM_ST(uint8_t, ((uint8_t *)&t12 + 64), ((uint8_t)1));
                GM_ST(uint8_t, (uint8_t *)&gm_l3 + 73, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l3 + 74, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l3 + 76, 0);
                GM_ST(gm_tv1gaqputuep6, ((uint8_t *)&gm_l3), t12);
                ((uint8_t *)&gm_l3)[72] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)11ULL));
            if (!t14) {
                goto gm_lb3;
            }
            {
                gm_tm7ecnors0fq6 t15 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)a1));
                gm_tm7ecnors0fq6 t16 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)a2));
                gm_tv1gaqputuep6 t17;
                GM_ST(uint8_t, (uint8_t *)&t17 + 65, 0);
                GM_ST(uint16_t, (uint8_t *)&t17 + 66, 0);
                GM_ST(uint32_t, (uint8_t *)&t17 + 68, 0);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&t17 + 0), t15);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&t17 + 32), t16);
                GM_ST(uint8_t, ((uint8_t *)&t17 + 64), ((uint8_t)0));
                GM_ST(uint8_t, (uint8_t *)&gm_l3 + 73, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l3 + 74, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l3 + 76, 0);
                GM_ST(gm_tv1gaqputuep6, ((uint8_t *)&gm_l3), t17);
                ((uint8_t *)&gm_l3)[72] = 1;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)12ULL));
            if (!t19) {
                goto gm_lb4;
            }
            {
                gm_tm7ecnors0fq6 t20 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)a2));
                gm_tm7ecnors0fq6 t21 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)a1));
                gm_tv1gaqputuep6 t22;
                GM_ST(uint8_t, (uint8_t *)&t22 + 65, 0);
                GM_ST(uint16_t, (uint8_t *)&t22 + 66, 0);
                GM_ST(uint32_t, (uint8_t *)&t22 + 68, 0);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&t22 + 0), t20);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&t22 + 32), t21);
                GM_ST(uint8_t, ((uint8_t *)&t22 + 64), ((uint8_t)1));
                GM_ST(uint8_t, (uint8_t *)&gm_l3 + 73, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l3 + 74, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l3 + 76, 0);
                GM_ST(gm_tv1gaqputuep6, ((uint8_t *)&gm_l3), t22);
                ((uint8_t *)&gm_l3)[72] = 1;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)13ULL));
            if (!t24) {
                goto gm_lb5;
            }
            {
                gm_tm7ecnors0fq6 t25 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)a2));
                gm_tm7ecnors0fq6 t26 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)a1));
                gm_tv1gaqputuep6 t27;
                GM_ST(uint8_t, (uint8_t *)&t27 + 65, 0);
                GM_ST(uint16_t, (uint8_t *)&t27 + 66, 0);
                GM_ST(uint32_t, (uint8_t *)&t27 + 68, 0);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&t27 + 0), t25);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&t27 + 32), t26);
                GM_ST(uint8_t, ((uint8_t *)&t27 + 64), ((uint8_t)0));
                GM_ST(uint8_t, (uint8_t *)&gm_l3 + 73, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l3 + 74, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l3 + 76, 0);
                GM_ST(gm_tv1gaqputuep6, ((uint8_t *)&gm_l3), t27);
                ((uint8_t *)&gm_l3)[72] = 1;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            memset(&gm_l3, 0, sizeof gm_l3);
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 127, 55);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l3), 80);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tjdjicdhiqk6f gm_f_comparison_c2aetd2_c(gm_ts6oqppjh0ba3 a0, gm_tm7ecnors0fq6 a1, gm_tm7ecnors0fq6 a2) { gm_tjdjicdhiqk6f gm_r; gm_f_comparison_c2aetd2(&gm_r, a0, &a1, &a2); return gm_r; }
inline __attribute__((aligned(4))) uint32_t gm_f_elide_checks_s9bgk65(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_elide_checks_s9bgk65 F;
    void * gm_l0; /* s */
    void * gm_l1; /* f */
    GM_STACK_CHECK(&F, 692u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l1;
        void * t4 = gm_l1;
        uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 24) + 8));
        gm_tm7ecnors0fq6 t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
        gm_b16_8 t7 = gm_f_make_fill_ah1cvnb((void *)NULL, cx, NULL, t5, &t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kg2a0b5p4sm)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t8;
        gm_f_list_hoac6rk((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t9 = gm_l1;
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
        gm_b16_8 t11 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t10, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k10voes590i)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t12 = gm_l1;
        uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
        gm_tm7ecnors0fq6 t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0ULL));
        gm_b16_8 t15 = gm_f_make_fill_ah1cvnb((void *)NULL, cx, NULL, t13, &t14, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kg2nu7jeg7q)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t16;
        gm_f_list_jmqem24((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t17;
        gm_f_list_go2qg0b((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t3k59klpjql8o t18;
        GM_ST(void *, ((uint8_t *)&t18 + 0), t2);
        GM_ST(void *, ((uint8_t *)&t18 + 8), t3);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 16), t7);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t18 + 32), t8);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 72), t11);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 88), t15);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t18 + 104), t16);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t18 + 144), t17);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 184), ((uint32_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 188), ((uint32_t)0ULL));
        F.l2 = t18;
    }
    void * t19 = gm_l1;
    void * t20 = (void *)((uint8_t *)&F.l2);
    void * t21 = gm_l1;
    gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t21) + 48));
    gm_b16_8 t23 = gm_f_walk_i8nc7n2((void *)NULL, cx, NULL, t20, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, (((uint8_t *)t19) + 48), t23);
    {
        gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        gm_b0_1 t26 = gm_f_free_c7cv9n3((void *)NULL, cx, NULL, t25, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k2ua9ue91iv)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 72));
        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
        gm_b0_1 t29 = gm_f_free_5tbvv4o((void *)NULL, cx, NULL, t28, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ki39jj5pj1o)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 88));
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
        gm_b0_1 t32 = gm_f_free_c7cv9n3((void *)NULL, cx, NULL, t31, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ke1o9nchpfo)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t33 = (void *)(((uint8_t *)&F.l2) + 32);
    gm_f_deinit_5h14t04(t33);
    void * t34 = (void *)(((uint8_t *)&F.l2) + 104);
    gm_f_deinit_k1nfkkq(t34);
    void * t35 = (void *)(((uint8_t *)&F.l2) + 144);
    gm_f_deinit_padgogk(t35);
    uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 188));
    F.ret = t36;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_elide_checks_s9bgk65_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_elide_checks_s9bgk65 F;
    void * gm_l0; /* s */
    void * gm_l1; /* f */
    GM_STACK_CHECK(&F, 692u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l1;
        void * t4 = gm_l1;
        uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 24) + 8));
        gm_tm7ecnors0fq6 t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
        gm_b16_8 t7 = gm_f_make_fill_ah1cvnb_s3ehn79((void *)NULL, cx, NULL, t5, &t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kg2a0b5p4sm)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t8;
        gm_f_list_hoac6rk_s3ehn79((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t9 = gm_l1;
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
        gm_b16_8 t11 = gm_f_make_fill_bqbf5rp_s3ehn79((void *)NULL, cx, NULL, t10, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k10voes590i)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t12 = gm_l1;
        uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
        gm_tm7ecnors0fq6 t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0ULL));
        gm_b16_8 t15 = gm_f_make_fill_ah1cvnb_s3ehn79((void *)NULL, cx, NULL, t13, &t14, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kg2nu7jeg7q)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t16;
        gm_f_list_jmqem24_s3ehn79((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t17;
        gm_f_list_go2qg0b_s3ehn79((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t3k59klpjql8o t18;
        GM_ST(void *, ((uint8_t *)&t18 + 0), t2);
        GM_ST(void *, ((uint8_t *)&t18 + 8), t3);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 16), t7);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t18 + 32), t8);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 72), t11);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 88), t15);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t18 + 104), t16);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t18 + 144), t17);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 184), ((uint32_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 188), ((uint32_t)0ULL));
        F.l2 = t18;
    }
    void * t19 = gm_l1;
    void * t20 = (void *)((uint8_t *)&F.l2);
    void * t21 = gm_l1;
    gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t21) + 48));
    gm_b16_8 t23 = gm_f_walk_i8nc7n2_s3ehn79((void *)NULL, cx, NULL, t20, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, (((uint8_t *)t19) + 48), t23);
    {
        gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        gm_b0_1 t26 = gm_f_free_c7cv9n3_s3ehn79((void *)NULL, cx, NULL, t25, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k2ua9ue91iv)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 72));
        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
        gm_b0_1 t29 = gm_f_free_5tbvv4o_s3ehn79((void *)NULL, cx, NULL, t28, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ki39jj5pj1o)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 88));
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
        gm_b0_1 t32 = gm_f_free_c7cv9n3_s3ehn79((void *)NULL, cx, NULL, t31, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ke1o9nchpfo)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t33 = (void *)(((uint8_t *)&F.l2) + 32);
    gm_f_deinit_5h14t04(t33);
    void * t34 = (void *)(((uint8_t *)&F.l2) + 104);
    gm_f_deinit_k1nfkkq(t34);
    void * t35 = (void *)(((uint8_t *)&F.l2) + 144);
    gm_f_deinit_padgogk(t35);
    uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 188));
    F.ret = t36;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_elide_checks_s9bgk65_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_elide_checks_s9bgk65 F;
    void * gm_l0; /* s */
    void * gm_l1; /* f */
    GM_STACK_CHECK(&F, 692u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l1;
        void * t4 = gm_l1;
        uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 24) + 8));
        gm_tm7ecnors0fq6 t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
        gm_b16_8 t7 = gm_f_make_fill_ah1cvnb_s8bq5vr((void *)NULL, cx, NULL, t5, &t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kg2a0b5p4sm)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t8;
        gm_f_list_hoac6rk_s8bq5vr((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t9 = gm_l1;
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
        gm_b16_8 t11 = gm_f_make_fill_bqbf5rp_s8bq5vr((void *)NULL, cx, NULL, t10, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k10voes590i)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t12 = gm_l1;
        uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
        gm_tm7ecnors0fq6 t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0ULL));
        gm_b16_8 t15 = gm_f_make_fill_ah1cvnb_s8bq5vr((void *)NULL, cx, NULL, t13, &t14, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kg2nu7jeg7q)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t16;
        gm_f_list_jmqem24_s8bq5vr((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t17;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t3k59klpjql8o t18;
        GM_ST(void *, ((uint8_t *)&t18 + 0), t2);
        GM_ST(void *, ((uint8_t *)&t18 + 8), t3);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 16), t7);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t18 + 32), t8);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 72), t11);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 88), t15);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t18 + 104), t16);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t18 + 144), t17);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 184), ((uint32_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 188), ((uint32_t)0ULL));
        F.l2 = t18;
    }
    void * t19 = gm_l1;
    void * t20 = (void *)((uint8_t *)&F.l2);
    void * t21 = gm_l1;
    gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t21) + 48));
    gm_b16_8 t23 = gm_f_walk_i8nc7n2_s8bq5vr((void *)NULL, cx, NULL, t20, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, (((uint8_t *)t19) + 48), t23);
    {
        gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        gm_b0_1 t26 = gm_f_free_c7cv9n3_s8bq5vr((void *)NULL, cx, NULL, t25, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k2ua9ue91iv)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 72));
        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
        gm_b0_1 t29 = gm_f_free_5tbvv4o_s8bq5vr((void *)NULL, cx, NULL, t28, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ki39jj5pj1o)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 88));
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
        gm_b0_1 t32 = gm_f_free_c7cv9n3_s8bq5vr((void *)NULL, cx, NULL, t31, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ke1o9nchpfo)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t33 = (void *)(((uint8_t *)&F.l2) + 32);
    gm_f_deinit_5h14t04(t33);
    void * t34 = (void *)(((uint8_t *)&F.l2) + 104);
    gm_f_deinit_k1nfkkq(t34);
    void * t35 = (void *)(((uint8_t *)&F.l2) + 144);
    gm_f_deinit_padgogk(t35);
    uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 188));
    F.ret = t36;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_elide_checks_s9bgk65_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_elide_checks_s9bgk65 F;
    void * gm_l0; /* s */
    void * gm_l1; /* f */
    GM_STACK_CHECK(&F, 692u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l1;
        void * t4 = gm_l1;
        uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 24) + 8));
        gm_tm7ecnors0fq6 t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
        gm_b16_8 t7 = gm_f_make_fill_ah1cvnb_sso7d0d((void *)NULL, cx, NULL, t5, &t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kg2a0b5p4sm)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t8;
        gm_f_list_hoac6rk_sso7d0d((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t9 = gm_l1;
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
        gm_b16_8 t11 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t10, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k10voes590i)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t12 = gm_l1;
        uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
        gm_tm7ecnors0fq6 t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0ULL));
        gm_b16_8 t15 = gm_f_make_fill_ah1cvnb_sso7d0d((void *)NULL, cx, NULL, t13, &t14, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kg2nu7jeg7q)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t16;
        gm_f_list_jmqem24_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t17;
        gm_f_list_go2qg0b_sso7d0d((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t3k59klpjql8o t18;
        GM_ST(void *, ((uint8_t *)&t18 + 0), t2);
        GM_ST(void *, ((uint8_t *)&t18 + 8), t3);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 16), t7);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t18 + 32), t8);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 72), t11);
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 88), t15);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t18 + 104), t16);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t18 + 144), t17);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 184), ((uint32_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t18 + 188), ((uint32_t)0ULL));
        F.l2 = t18;
    }
    void * t19 = gm_l1;
    void * t20 = (void *)((uint8_t *)&F.l2);
    void * t21 = gm_l1;
    gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t21) + 48));
    gm_b16_8 t23 = gm_f_walk_i8nc7n2_sso7d0d((void *)NULL, cx, NULL, t20, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, (((uint8_t *)t19) + 48), t23);
    {
        gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        gm_b0_1 t26 = gm_f_free_c7cv9n3_sso7d0d((void *)NULL, cx, NULL, t25, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k2ua9ue91iv)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 72));
        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
        gm_b0_1 t29 = gm_f_free_5tbvv4o_sso7d0d((void *)NULL, cx, NULL, t28, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ki39jj5pj1o)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 88));
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
        gm_b0_1 t32 = gm_f_free_c7cv9n3_sso7d0d((void *)NULL, cx, NULL, t31, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ke1o9nchpfo)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t33 = (void *)(((uint8_t *)&F.l2) + 32);
    gm_f_deinit_5h14t04(t33);
    void * t34 = (void *)(((uint8_t *)&F.l2) + 104);
    gm_f_deinit_k1nfkkq(t34);
    void * t35 = (void *)(((uint8_t *)&F.l2) + 144);
    gm_f_deinit_padgogk(t35);
    uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 188));
    F.ret = t36;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_followed_f4uav3s(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_followed_f4uav3s F;
    void * gm_l0; /* e */
    uint32_t gm_l1; /* l */
    void * gm_l2; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 125u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 8));
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint8_t t7 = (t3 >= t6);
    if (t7) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 8));
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 8));
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
    uint32_t t12 = gm_l1;
    if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srcljn8aau5qd4v, 86, 11);
    void * t13 = (void *)(((uint8_t *)t10) + (uintptr_t)t12 * 32);
    gm_l2 = t13;
    void * t14 = gm_l2;
    uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t14) + 25));
    uint8_t t16 = (uint8_t)!t15;
    if (t16) {
        void * t17 = gm_l2;
        uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t17) + 26));
        uint8_t t19 = (uint8_t)!t18;
        gm_l3 = t19;
    } else {
        gm_l3 = ((uint8_t)0);
    }
    uint8_t t20 = gm_l3;
    F.ret = t20;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_forget_since_3v2e6hi(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_forget_since_3v2e6hi F;
    void * gm_l0; /* e */
    uint64_t gm_l1; /* log */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 149u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t7 = gm_l1;
    gm_l3 = t7;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 144) + 8));
    gm_l2 = t9;
    {
        for (;;) {
            uint64_t t10 = gm_l3;
            uint64_t t11 = gm_l2;
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t13 = gm_l3;
                        gm_l4 = t13;
                        void * t14 = gm_l0;
                        void * t15 = gm_l0;
                        void * t16 = GM_LD(void *, (((uint8_t *)t15) + 144));
                        uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 144) + 8));
                        uint64_t t18 = gm_l4;
                        if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srcljn8aau5qd4v, 228, 39);
                        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
                        gm_f_havoc_fq0gr83(t14, t19);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 228, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l3;
            uint64_t t21 = (uint64_t)((uint64_t)t20 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t21;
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
inline __attribute__((aligned(4))) void gm_f_havoc_all_psqvvsq(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_havoc_all_psqvvsq F;
    void * gm_l0; /* e */
    uint64_t gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 109u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = ((uint64_t)0ULL);
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 72) + 8));
    gm_l1 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l2;
            uint64_t t10 = gm_l1;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l2;
                        gm_l3 = t12;
                        void * t13 = gm_l0;
                        uint64_t t14 = gm_l3;
                        if (!((uint64_t)(t14) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcljn8aau5qd4v, 99, 37);
                        uint32_t t15 = (uint32_t)t14;
                        gm_f_havoc_fq0gr83(t13, t15);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 99, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t16 = gm_l2;
            uint64_t t17 = (uint64_t)((uint64_t)t16 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t17;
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
inline __attribute__((aligned(4))) void gm_f_havoc_fq0gr83(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_havoc_fq0gr83 F;
    void * gm_l0; /* e */
    uint32_t gm_l1; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 165u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 72) + 8));
    uint8_t t6 = (t3 >= t5);
    if (t6) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 72));
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 72) + 8));
    uint32_t t10 = gm_l1;
    if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcljn8aau5qd4v, 93, 5);
    void * t11 = gm_l0;
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)t11) + 184));
    GM_ST(uint32_t, (((uint8_t *)t8) + (uintptr_t)t10 * 4), t12);
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t14) + 184));
    uint32_t r16; bool o17 = __builtin_add_overflow(t15, ((uint32_t)1ULL), &r16);
    if (o17) gm_trap("integer overflow in `+`", gm_srcljn8aau5qd4v, 94, 5);
    uint32_t t18 = r16;
    GM_ST(uint32_t, (((uint8_t *)t13) + 184), t18);
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, (((uint8_t *)t19) + 88));
    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 88) + 8));
    uint32_t t22 = gm_l1;
    if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcljn8aau5qd4v, 95, 5);
    gm_tm7ecnors0fq6 t23;
    GM_ST(uint8_t, (uint8_t *)&t23 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t23 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t23 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t23 + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&t23 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t23 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)0ULL));
    GM_ST(gm_tm7ecnors0fq6, (((uint8_t *)t20) + (uintptr_t)t22 * 32), t23);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_holds_qjf219d(void * a0, const void * a1, const void * a2, uint8_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_holds_qjf219d F;
    void * gm_l0; /* e */
    gm_tm7ecnors0fq6 gm_l1; /* a */
    gm_tm7ecnors0fq6 gm_l2; /* b */
    uint8_t gm_l3; /* strict */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint8_t gm_l7; /* rest */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 368u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l3 = a3;
    uint8_t gm_l11;
    uint8_t gm_l12;
    {
        uint8_t t14 = gm_l3;
        uint8_t t15 = gm_f_plain_t32bme8(&(*(gm_tm7ecnors0fq6 *)((uint8_t *)a1)), &(*(gm_tm7ecnors0fq6 *)((uint8_t *)a2)), t14);
        if (t15) {
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
    }
    void * t16 = gm_l0;
    gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t16) + 104));
    gm_l4 = t17;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l5;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t23 = gm_l5;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t21) + (uintptr_t)t23 * 72), 72);
                        }
                        {
                            uint8_t t24 = gm_f_same_pen5lq3(&(*(gm_tm7ecnors0fq6 *)((uint8_t *)&F.l6)), &(*(gm_tm7ecnors0fq6 *)((uint8_t *)a1)));
                            uint8_t t25 = (uint8_t)!t24;
                            if (t25) {
                                goto gm_lb3;
                            }
                        }
                        uint8_t t26 = gm_l3;
                        if (t26) {
                            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 64));
                            uint8_t t28 = (uint8_t)!t27;
                            gm_l11 = t28;
                        } else {
                            gm_l11 = ((uint8_t)0);
                        }
                        uint8_t t29 = gm_l11;
                        gm_l7 = t29;
                        {
                            uint8_t t30 = gm_l7;
                            uint8_t t31 = gm_f_plain_t32bme8(&(*(gm_tm7ecnors0fq6 *)(((uint8_t *)&F.l6) + 32)), &(*(gm_tm7ecnors0fq6 *)((uint8_t *)a2)), t30);
                            if (t31) {
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
                        }
                        void * t32 = gm_l0;
                        gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 104));
                        gm_l8 = t33;
                        gm_l9 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t34 = gm_l9;
                                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint8_t t36 = (t34 < t35);
                                if (!t36) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t37 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t39 = gm_l9;
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l10), (((uint8_t *)t37) + (uintptr_t)t39 * 72), 72);
                                            {
                                                {
                                                    {
                                                        uint8_t t40 = gm_f_same_pen5lq3(&(*(gm_tm7ecnors0fq6 *)((uint8_t *)&F.l10)), &(*(gm_tm7ecnors0fq6 *)(((uint8_t *)&F.l6) + 32)));
                                                        if (!t40) {
                                                            goto gm_lb12;
                                                        }
                                                    }
                                                    {
                                                        uint8_t t41 = gm_l7;
                                                        gm_tm7ecnors0fq6 t42 = GM_LD(gm_tm7ecnors0fq6, (((uint8_t *)&F.l10) + 32));
                                                        gm_tm7ecnors0fq6 t43 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)a2));
                                                        if (t41) {
                                                            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 64));
                                                            uint8_t t45 = (uint8_t)!t44;
                                                            gm_l12 = t45;
                                                        } else {
                                                            gm_l12 = ((uint8_t)0);
                                                        }
                                                        uint8_t t46 = gm_l12;
                                                        uint8_t t47 = gm_f_plain_t32bme8(&t42, &t43, t46);
                                                        if (!t47) {
                                                            goto gm_lb12;
                                                        }
                                                    }
                                                    F.ret = ((uint8_t)1);
                                                    goto gm_fret;
                                                }
gm_lb12:;
                                            }
gm_lb11:;
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 170, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t48 = gm_l9;
                                uint64_t t49 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
                                gm_l9 = t49;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 166, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t50 = gm_l5;
            uint64_t t51 = (uint64_t)((uint64_t)t50 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t51;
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
__attribute__((aligned(4))) uint8_t gm_f_holds_qjf219d_c(void * a0, gm_tm7ecnors0fq6 a1, gm_tm7ecnors0fq6 a2, uint8_t a3) { return gm_f_holds_qjf219d(a0, &a1, &a2, a3); }
extern __attribute__((aligned(4))) uint8_t gm_f_is_unsigned_12b42v0(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_learn_bg3djpd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2) {
    struct gm_fr_learn_bg3djpd F;
    void * gm_l0; /* e */
    uint8_t gm_l2; /* truth */
    uint32_t gm_l3; /* t */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_tjdjicdhiqk6f gm_l6;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l3 = t6;
            {
                void * t7 = gm_l0;
                uint32_t t8 = gm_l3;
                gm_f_cmp_of_27ao0j3((void *)&gm_l6, t7, t8);
            }
            uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l6))[72] != 0);
            if (t9) {
                memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l6), 72);
            } else {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            uint8_t t10 = gm_l2;
            if (t10) {
                uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 64));
                gm_tm7ecnors0fq6 t12 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&F.l4));
                gm_tm7ecnors0fq6 t13 = GM_LD(gm_tm7ecnors0fq6, (((uint8_t *)&F.l4) + 32));
                GM_ST(uint8_t, (uint8_t *)&F.l5 + 65, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l5 + 66, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l5 + 68, 0);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 0), t12);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 32), t13);
                GM_ST(uint8_t, ((uint8_t *)&F.l5 + 64), t11);
            } else {
                uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 64));
                uint8_t t15 = (uint8_t)!t14;
                gm_tm7ecnors0fq6 t16 = GM_LD(gm_tm7ecnors0fq6, (((uint8_t *)&F.l4) + 32));
                gm_tm7ecnors0fq6 t17 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&F.l4));
                GM_ST(uint8_t, (uint8_t *)&F.l5 + 65, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l5 + 66, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l5 + 68, 0);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 0), t16);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 32), t17);
                GM_ST(uint8_t, ((uint8_t *)&F.l5 + 64), t15);
            }
            {
                void * t18 = gm_l0;
                void * t19 = (void *)(((uint8_t *)t18) + 104);
                gm_b0_1 t20 = gm_f_push_ihqmmda((void *)NULL, cx, NULL, t19, &(*(gm_tv1gaqputuep6 *)((uint8_t *)&F.l5)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_learn_bg3djpd_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2) {
    struct gm_fr_learn_bg3djpd F;
    void * gm_l0; /* e */
    uint8_t gm_l2; /* truth */
    uint32_t gm_l3; /* t */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_tjdjicdhiqk6f gm_l6;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l3 = t6;
            {
                void * t7 = gm_l0;
                uint32_t t8 = gm_l3;
                gm_f_cmp_of_27ao0j3((void *)&gm_l6, t7, t8);
            }
            uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l6))[72] != 0);
            if (t9) {
                memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l6), 72);
            } else {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            uint8_t t10 = gm_l2;
            if (t10) {
                uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 64));
                gm_tm7ecnors0fq6 t12 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&F.l4));
                gm_tm7ecnors0fq6 t13 = GM_LD(gm_tm7ecnors0fq6, (((uint8_t *)&F.l4) + 32));
                GM_ST(uint8_t, (uint8_t *)&F.l5 + 65, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l5 + 66, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l5 + 68, 0);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 0), t12);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 32), t13);
                GM_ST(uint8_t, ((uint8_t *)&F.l5 + 64), t11);
            } else {
                uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 64));
                uint8_t t15 = (uint8_t)!t14;
                gm_tm7ecnors0fq6 t16 = GM_LD(gm_tm7ecnors0fq6, (((uint8_t *)&F.l4) + 32));
                gm_tm7ecnors0fq6 t17 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&F.l4));
                GM_ST(uint8_t, (uint8_t *)&F.l5 + 65, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l5 + 66, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l5 + 68, 0);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 0), t16);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 32), t17);
                GM_ST(uint8_t, ((uint8_t *)&F.l5 + 64), t15);
            }
            {
                void * t18 = gm_l0;
                void * t19 = (void *)(((uint8_t *)t18) + 104);
                gm_b0_1 t20 = gm_f_push_ihqmmda_s3ehn79((void *)NULL, cx, NULL, t19, &(*(gm_tv1gaqputuep6 *)((uint8_t *)&F.l5)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_learn_bg3djpd_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2) {
    struct gm_fr_learn_bg3djpd F;
    void * gm_l0; /* e */
    uint8_t gm_l2; /* truth */
    uint32_t gm_l3; /* t */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_tjdjicdhiqk6f gm_l6;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l3 = t6;
            {
                void * t7 = gm_l0;
                uint32_t t8 = gm_l3;
                gm_f_cmp_of_27ao0j3((void *)&gm_l6, t7, t8);
            }
            uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l6))[72] != 0);
            if (t9) {
                memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l6), 72);
            } else {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            uint8_t t10 = gm_l2;
            if (t10) {
                uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 64));
                gm_tm7ecnors0fq6 t12 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&F.l4));
                gm_tm7ecnors0fq6 t13 = GM_LD(gm_tm7ecnors0fq6, (((uint8_t *)&F.l4) + 32));
                GM_ST(uint8_t, (uint8_t *)&F.l5 + 65, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l5 + 66, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l5 + 68, 0);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 0), t12);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 32), t13);
                GM_ST(uint8_t, ((uint8_t *)&F.l5 + 64), t11);
            } else {
                uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 64));
                uint8_t t15 = (uint8_t)!t14;
                gm_tm7ecnors0fq6 t16 = GM_LD(gm_tm7ecnors0fq6, (((uint8_t *)&F.l4) + 32));
                gm_tm7ecnors0fq6 t17 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&F.l4));
                GM_ST(uint8_t, (uint8_t *)&F.l5 + 65, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l5 + 66, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l5 + 68, 0);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 0), t16);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 32), t17);
                GM_ST(uint8_t, ((uint8_t *)&F.l5 + 64), t15);
            }
            {
                void * t18 = gm_l0;
                void * t19 = (void *)(((uint8_t *)t18) + 104);
                gm_b0_1 t20 = gm_f_push_ihqmmda_s8bq5vr((void *)NULL, cx, NULL, t19, &(*(gm_tv1gaqputuep6 *)((uint8_t *)&F.l5)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_learn_bg3djpd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2) {
    struct gm_fr_learn_bg3djpd F;
    void * gm_l0; /* e */
    uint8_t gm_l2; /* truth */
    uint32_t gm_l3; /* t */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_tjdjicdhiqk6f gm_l6;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l3 = t6;
            {
                void * t7 = gm_l0;
                uint32_t t8 = gm_l3;
                gm_f_cmp_of_27ao0j3((void *)&gm_l6, t7, t8);
            }
            uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l6))[72] != 0);
            if (t9) {
                memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l6), 72);
            } else {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            uint8_t t10 = gm_l2;
            if (t10) {
                uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 64));
                gm_tm7ecnors0fq6 t12 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&F.l4));
                gm_tm7ecnors0fq6 t13 = GM_LD(gm_tm7ecnors0fq6, (((uint8_t *)&F.l4) + 32));
                GM_ST(uint8_t, (uint8_t *)&F.l5 + 65, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l5 + 66, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l5 + 68, 0);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 0), t12);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 32), t13);
                GM_ST(uint8_t, ((uint8_t *)&F.l5 + 64), t11);
            } else {
                uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 64));
                uint8_t t15 = (uint8_t)!t14;
                gm_tm7ecnors0fq6 t16 = GM_LD(gm_tm7ecnors0fq6, (((uint8_t *)&F.l4) + 32));
                gm_tm7ecnors0fq6 t17 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&F.l4));
                GM_ST(uint8_t, (uint8_t *)&F.l5 + 65, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l5 + 66, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l5 + 68, 0);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 0), t16);
                GM_ST(gm_tm7ecnors0fq6, ((uint8_t *)&F.l5 + 32), t17);
                GM_ST(uint8_t, ((uint8_t *)&F.l5 + 64), t15);
            }
            {
                void * t18 = gm_l0;
                void * t19 = (void *)(((uint8_t *)t18) + 104);
                gm_b0_1 t20 = gm_f_push_ihqmmda_sso7d0d((void *)NULL, cx, NULL, t19, &(*(gm_tv1gaqputuep6 *)((uint8_t *)&F.l5)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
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
inline __attribute__((aligned(4))) uint8_t gm_f_leaves_2uhc28a(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_leaves_2uhc28a F;
    gm_b16_8 gm_l0; /* insts */
    GM_STACK_CHECK_SHALLOW(&F, 75u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t14 = ((t13 == ((uint64_t)0ULL)));
    if (t14) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t15 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t x20 = t17;
    uint64_t r18 = (uint64_t)(x20 - ((uint64_t)1ULL)); bool o19 = r18 > x20;
    if (o19) gm_trap("integer overflow in `-`", gm_srcljn8aau5qd4v, 265, 17);
    uint64_t t21 = r18;
    if ((uintptr_t)t21 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t21, t16, gm_srcljn8aau5qd4v, 265, 11);
    {
        {
            {
                {
                    uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t15) + (uintptr_t)t21 * 224) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)32ULL));
                    if (!t23) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t15) + (uintptr_t)t21 * 224) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)30ULL));
                    if (!t25) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t15) + (uintptr_t)t21 * 224) + 0));
                    uint8_t t27 = (uint8_t)(t26 == ((uint8_t)39ULL));
                    if (!t27) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t15) + (uintptr_t)t21 * 224) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)34ULL));
                    if (!t29) {
                        goto gm_lb7;
                    }
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t15) + (uintptr_t)t21 * 224) + 0));
                    uint8_t t31 = (uint8_t)(t30 == ((uint8_t)35ULL));
                    if (!t31) {
                        goto gm_lb8;
                    }
                    goto gm_lb3;
                }
gm_lb8:;
                {
                    uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t15) + (uintptr_t)t21 * 224) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)43ULL));
                    if (!t33) {
                        goto gm_lb9;
                    }
                    goto gm_lb3;
                }
gm_lb9:;
                {
                    uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t15) + (uintptr_t)t21 * 224) + 0));
                    uint8_t t35 = (uint8_t)(t34 == ((uint8_t)44ULL));
                    if (!t35) {
                        goto gm_lb10;
                    }
                    goto gm_lb3;
                }
gm_lb10:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l1 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l1 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 265, 5);
    }
gm_lb1:;
    uint8_t t36 = gm_l1;
    F.ret = t36;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_load_sym_cf03dbc(void *gm_out, void * a0, void * a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_load_sym_cf03dbc F;
    void * gm_l0; /* e */
    void * gm_l1; /* p */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    uint32_t gm_l3; /* l */
    uint64_t gm_l4; /* off */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l8; /* o */
    uint64_t gm_l9; /* c */
    uint32_t gm_l10; /* l2 */
    uint32_t gm_l11; /* g2 */
    uint64_t gm_l12; /* o2 */
    GM_STACK_CHECK_SHALLOW(&F, 542u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    gm_tm7ecnors0fq6 gm_l13;
    gm_tm7ecnors0fq6 gm_l14;
    gm_tm7ecnors0fq6 gm_l15;
    {
        {
            void * t15 = gm_l1;
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t15) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)0ULL));
            if (!t17) {
                goto gm_lb2;
            }
            uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)t15) + 8));
            gm_l3 = t18;
            void * t19 = gm_l0;
            uint32_t t20 = gm_l3;
            uint8_t t21 = gm_f_followed_f4uav3s(t19, t20);
            uint8_t t22 = (uint8_t)!t21;
            if (t22) {
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 0), ((uint8_t)0ULL));
                goto gm_fdone;
            }
            gm_l4 = ((uint64_t)0ULL);
            void * t23 = gm_l1;
            gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)t23) + 40));
            gm_l5 = t24;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t25 = gm_l6;
                    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t27 = (t25 < t26);
                    if (!t27) {
                        goto gm_lb3;
                    }
                    {
                        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t30 = gm_l6;
                        {
                            {
                                memmove(((uint8_t *)&F.l7), (((uint8_t *)t28) + (uintptr_t)t30 * 80), 80);
                                {
                                    {
                                        uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                        uint8_t t32 = (uint8_t)(t31 == ((uint8_t)0ULL));
                                        if (!t32) {
                                            goto gm_lb9;
                                        }
                                        uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)&F.l7) + 16) + 8));
                                        gm_l8 = t33;
                                        uint64_t t34 = gm_l4;
                                        uint64_t t35 = gm_l8;
                                        uint64_t r36; bool o37 = __builtin_add_overflow(t34, t35, &r36);
                                        if (o37) gm_trap("integer overflow in `+`", gm_srcljn8aau5qd4v, 115, 9);
                                        uint64_t t38 = r36;
                                        gm_l4 = t38;
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 16, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 24, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 0), ((uint8_t)0ULL));
                                    goto gm_fdone;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 113, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t39 = gm_l6;
                    uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t40;
                }
            }
gm_lb3:;
            void * t41 = gm_l0;
            void * t42 = GM_LD(void *, (((uint8_t *)t41) + 88));
            uint64_t t43 = GM_LD(uint64_t, ((((uint8_t *)t41) + 88) + 8));
            uint32_t t44 = gm_l3;
            if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_srcljn8aau5qd4v, 117, 11);
            {
                {
                    uint8_t t45 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t44 * 32) + 0));
                    uint8_t t46 = (uint8_t)(t45 == ((uint8_t)1ULL));
                    if (!t46) {
                        goto gm_lb11;
                    }
                    uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t42) + (uintptr_t)t44 * 32) + 8));
                    gm_l9 = t47;
                    void * t48 = gm_l1;
                    uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t48) + 40) + 8));
                    uint8_t t50 = ((t49 == ((uint64_t)0ULL)));
                    if (t50) {
                        uint64_t t51 = gm_l9;
                        GM_ST(uint8_t, (uint8_t *)&gm_l15 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l15 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l15 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l15 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l15 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l15 + 0), ((uint8_t)1ULL));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l15 + 8), t51);
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&gm_l15 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l15 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l15 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l15 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l15 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l15 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l15 + 0), ((uint8_t)0ULL));
                    }
                    memmove(((uint8_t *)&gm_l14), ((uint8_t *)&gm_l15), 32);
                    goto gm_lb10;
                }
gm_lb11:;
                {
                    uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t44 * 32) + 0));
                    uint8_t t53 = (uint8_t)(t52 == ((uint8_t)2ULL));
                    if (!t53) {
                        goto gm_lb12;
                    }
                    uint32_t t54 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t44 * 32) + 8));
                    gm_l10 = t54;
                    uint32_t t55 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t44 * 32) + 8) + 4));
                    gm_l11 = t55;
                    uint64_t t56 = GM_LD(uint64_t, (((((uint8_t *)t42) + (uintptr_t)t44 * 32) + 8) + 8));
                    gm_l12 = t56;
                    {
                        uint32_t t57 = gm_l10;
                        uint32_t t58 = gm_l11;
                        uint64_t t59 = gm_l12;
                        uint64_t t60 = gm_l4;
                        uint64_t r61; bool o62 = __builtin_add_overflow(t59, t60, &r61);
                        if (o62) gm_trap("integer overflow in `+`", gm_srcljn8aau5qd4v, 119, 47);
                        uint64_t t63 = r61;
                        gm_t88rcucg1b7uk t64 = gm_l2;
                        gm_tuipckodmso90 t65;
                        GM_ST(uint32_t, (uint8_t *)&t65 + 20, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t57);
                        GM_ST(uint32_t, ((uint8_t *)&t65 + 4), t58);
                        GM_ST(uint64_t, ((uint8_t *)&t65 + 8), t63);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t65 + 16), t64);
                        GM_ST(uint8_t, (uint8_t *)&gm_l14 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l14 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l14 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l14 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tuipckodmso90, ((uint8_t *)&gm_l14 + 8), t65);
                    }
                    goto gm_lb10;
                }
gm_lb12:;
                {
                    uint8_t t66 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t44 * 32) + 0));
                    uint8_t t67 = (uint8_t)(t66 == ((uint8_t)0ULL));
                    if (!t67) {
                        goto gm_lb13;
                    }
                    {
                        uint32_t t68 = gm_l3;
                        void * t69 = gm_l0;
                        void * t70 = GM_LD(void *, (((uint8_t *)t69) + 72));
                        uint64_t t71 = GM_LD(uint64_t, ((((uint8_t *)t69) + 72) + 8));
                        uint32_t t72 = gm_l3;
                        if ((uintptr_t)t72 >= (uintptr_t)(t71)) gm_trap_index((uintptr_t)t72, t71, gm_srcljn8aau5qd4v, 120, 27);
                        uint32_t t73 = GM_LD(uint32_t, (((uint8_t *)t70) + (uintptr_t)t72 * 4));
                        uint64_t t74 = gm_l4;
                        gm_t88rcucg1b7uk t75 = gm_l2;
                        gm_tuipckodmso90 t76;
                        GM_ST(uint32_t, (uint8_t *)&t76 + 20, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t76 + 0), t68);
                        GM_ST(uint32_t, ((uint8_t *)&t76 + 4), t73);
                        GM_ST(uint64_t, ((uint8_t *)&t76 + 8), t74);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t76 + 16), t75);
                        GM_ST(uint8_t, (uint8_t *)&gm_l14 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l14 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l14 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l14 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tuipckodmso90, ((uint8_t *)&gm_l14 + 8), t76);
                    }
                    goto gm_lb10;
                }
gm_lb13:;
                gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 117, 5);
            }
gm_lb10:;
            memmove(((uint8_t *)&gm_l13), ((uint8_t *)&gm_l14), 32);
            goto gm_lb1;
        }
gm_lb2:;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tm7ecnors0fq6 *)gm_out) + 0), ((uint8_t)0ULL));
        goto gm_fdone;
        gm_l13 = GM_ZERO(gm_tm7ecnors0fq6);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l13), 32);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tm7ecnors0fq6 gm_f_load_sym_cf03dbc_c(void * a0, void * a1, gm_csguankko4lmhd a2) { gm_tm7ecnors0fq6 gm_r; gm_f_load_sym_cf03dbc(&gm_r, a0, a1, a2); return gm_r; }
inline __attribute__((aligned(4))) gm_b16_8 gm_f_nested_j61tpae(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, uint8_t a3) {
    struct gm_fr_nested_j61tpae F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* insts */
    uint8_t gm_l3; /* truth */
    uint64_t gm_l4; /* mark */
    uint64_t gm_l5; /* log */
    gm_b16_8 gm_l7; /* out */
    GM_STACK_CHECK(&F, 227u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 104) + 8));
    gm_l4 = t5;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 144) + 8));
    gm_l5 = t7;
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&F.l2))[48] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l6), ((uint8_t *)&F.l2), 48);
            }
            {
                void * t9 = gm_l0;
                uint8_t t10 = gm_l3;
                gm_b0_1 t11 = gm_f_learn_bg3djpd((void *)NULL, cx, NULL, t9, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l6)), t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t12 = gm_l0;
    gm_b16_8 t13 = gm_l1;
    gm_b16_8 t14 = gm_f_walk_i8nc7n2((void *)NULL, cx, NULL, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t14;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 104);
    uint64_t t17 = gm_l4;
    gm_f_truncate_p9n7n5b(t16, t17);
    void * t18 = gm_l0;
    uint64_t t19 = gm_l5;
    gm_f_forget_since_3v2e6hi(t18, t19);
    gm_b16_8 t20 = gm_l7;
    F.ret = t20;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_nested_j61tpae_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, uint8_t a3) {
    struct gm_fr_nested_j61tpae F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* insts */
    uint8_t gm_l3; /* truth */
    uint64_t gm_l4; /* mark */
    uint64_t gm_l5; /* log */
    gm_b16_8 gm_l7; /* out */
    GM_STACK_CHECK(&F, 227u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 104) + 8));
    gm_l4 = t5;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 144) + 8));
    gm_l5 = t7;
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&F.l2))[48] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l6), ((uint8_t *)&F.l2), 48);
            }
            {
                void * t9 = gm_l0;
                uint8_t t10 = gm_l3;
                gm_b0_1 t11 = gm_f_learn_bg3djpd_s3ehn79((void *)NULL, cx, NULL, t9, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l6)), t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t12 = gm_l0;
    gm_b16_8 t13 = gm_l1;
    gm_b16_8 t14 = gm_f_walk_i8nc7n2_s3ehn79((void *)NULL, cx, NULL, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t14;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 104);
    uint64_t t17 = gm_l4;
    gm_f_truncate_p9n7n5b(t16, t17);
    void * t18 = gm_l0;
    uint64_t t19 = gm_l5;
    gm_f_forget_since_3v2e6hi(t18, t19);
    gm_b16_8 t20 = gm_l7;
    F.ret = t20;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_nested_j61tpae_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, uint8_t a3) {
    struct gm_fr_nested_j61tpae F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* insts */
    uint8_t gm_l3; /* truth */
    uint64_t gm_l4; /* mark */
    uint64_t gm_l5; /* log */
    gm_b16_8 gm_l7; /* out */
    GM_STACK_CHECK(&F, 227u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 104) + 8));
    gm_l4 = t5;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 144) + 8));
    gm_l5 = t7;
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&F.l2))[48] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l6), ((uint8_t *)&F.l2), 48);
            }
            {
                void * t9 = gm_l0;
                uint8_t t10 = gm_l3;
                gm_b0_1 t11 = gm_f_learn_bg3djpd_s8bq5vr((void *)NULL, cx, NULL, t9, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l6)), t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t12 = gm_l0;
    gm_b16_8 t13 = gm_l1;
    gm_b16_8 t14 = gm_f_walk_i8nc7n2_s8bq5vr((void *)NULL, cx, NULL, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t14;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 104);
    uint64_t t17 = gm_l4;
    gm_f_truncate_p9n7n5b(t16, t17);
    void * t18 = gm_l0;
    uint64_t t19 = gm_l5;
    gm_f_forget_since_3v2e6hi(t18, t19);
    gm_b16_8 t20 = gm_l7;
    F.ret = t20;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_nested_j61tpae_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, uint8_t a3) {
    struct gm_fr_nested_j61tpae F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* insts */
    uint8_t gm_l3; /* truth */
    uint64_t gm_l4; /* mark */
    uint64_t gm_l5; /* log */
    gm_b16_8 gm_l7; /* out */
    GM_STACK_CHECK(&F, 227u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 104) + 8));
    gm_l4 = t5;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 144) + 8));
    gm_l5 = t7;
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&F.l2))[48] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l6), ((uint8_t *)&F.l2), 48);
            }
            {
                void * t9 = gm_l0;
                uint8_t t10 = gm_l3;
                gm_b0_1 t11 = gm_f_learn_bg3djpd_sso7d0d((void *)NULL, cx, NULL, t9, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l6)), t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t12 = gm_l0;
    gm_b16_8 t13 = gm_l1;
    gm_b16_8 t14 = gm_f_walk_i8nc7n2_sso7d0d((void *)NULL, cx, NULL, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t14;
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 104);
    uint64_t t17 = gm_l4;
    gm_f_truncate_p9n7n5b(t16, t17);
    void * t18 = gm_l0;
    uint64_t t19 = gm_l5;
    gm_f_forget_since_3v2e6hi(t18, t19);
    gm_b16_8 t20 = gm_l7;
    F.ret = t20;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_note_stores_ijl61ps(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_note_stores_ijl61ps F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* insts */
    uint8_t gm_l2; /* any */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l7; /* l */
    gm_b16_8 gm_l8; /* body */
    gm_b16_8 gm_l9; /* body */
    gm_b16_8 gm_l10; /* body */
    gm_b16_8 gm_l11; /* body */
    gm_b16_8 gm_l12; /* a */
    gm_b16_8 gm_l13; /* b */
    gm_b16_8 gm_l14; /* a */
    gm_b16_8 gm_l15; /* b */
    GM_STACK_CHECK(&F, 656u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint8_t)0);
    gm_b16_8 t21 = gm_l1;
    gm_l3 = t21;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t22 = gm_l4;
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t24 = (t22 < t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                void * t25 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t27 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t25) + (uintptr_t)t27 * 224), 224);
                        {
                            {
                                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t29 = (uint8_t)(t28 == ((uint8_t)25ULL));
                                if (!t29) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l6), (((uint8_t *)&F.l5) + 16), 56);
                                {
                                    {
                                        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                        uint8_t t31 = (uint8_t)(t30 == ((uint8_t)0ULL));
                                        if (!t31) {
                                            goto gm_lb9;
                                        }
                                        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 8));
                                        gm_l7 = t32;
                                        void * t33 = gm_l0;
                                        uint32_t t34 = gm_l7;
                                        gm_tm7ecnors0fq6 t35;
                                        GM_ST(uint8_t, (uint8_t *)&t35 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t35 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t35 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t35 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t35 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t35 + 24, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)0ULL));
                                        gm_b0_1 t36 = gm_f_stored_9gdkkdh((void *)NULL, cx, NULL, t33, t34, &t35, ((uint8_t)0));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)45ULL));
                                if (!t38) {
                                    goto gm_lb10;
                                }
                                gm_l2 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                {
                                    {
                                        uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t40 = (uint8_t)(t39 == ((uint8_t)27ULL));
                                        if (!t40) {
                                            goto gm_lb13;
                                        }
                                        gm_b16_8 t41 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                        gm_l8 = t41;
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    {
                                        uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t43 = (uint8_t)(t42 == ((uint8_t)28ULL));
                                        if (!t43) {
                                            goto gm_lb14;
                                        }
                                        gm_b16_8 t44 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                        gm_l8 = t44;
                                        goto gm_lb12;
                                    }
gm_lb14:;
                                    {
                                        uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t46 = (uint8_t)(t45 == ((uint8_t)33ULL));
                                        if (!t46) {
                                            goto gm_lb15;
                                        }
                                        gm_b16_8 t47 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                        gm_l8 = t47;
                                        goto gm_lb12;
                                    }
gm_lb15:;
                                    {
                                        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t49 = (uint8_t)(t48 == ((uint8_t)36ULL));
                                        if (!t49) {
                                            goto gm_lb16;
                                        }
                                        gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 16));
                                        gm_l8 = t50;
                                        goto gm_lb12;
                                    }
gm_lb16:;
                                    goto gm_lb11;
                                }
gm_lb12:;
                                void * t51 = gm_l0;
                                gm_b16_8 t52 = gm_l8;
                                gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
                                uint8_t t54 = gm_f_note_stores_ijl61ps((void *)NULL, cx, NULL, t51, t53);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t54) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t56 = (uint8_t)(t55 == ((uint8_t)29ULL));
                                if (!t56) {
                                    goto gm_lb17;
                                }
                                gm_b16_8 t57 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 48));
                                gm_l12 = t57;
                                gm_b16_8 t58 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 64));
                                gm_l13 = t58;
                                void * t59 = gm_l0;
                                gm_b16_8 t60 = gm_l12;
                                gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                                uint8_t t62 = gm_f_note_stores_ijl61ps((void *)NULL, cx, NULL, t59, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t62) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                void * t63 = gm_l0;
                                gm_b16_8 t64 = gm_l13;
                                gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
                                uint8_t t66 = gm_f_note_stores_ijl61ps((void *)NULL, cx, NULL, t63, t65);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t66) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                goto gm_lb6;
                            }
gm_lb17:;
                            {
                                uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t68 = (uint8_t)(t67 == ((uint8_t)37ULL));
                                if (!t68) {
                                    goto gm_lb18;
                                }
                                gm_b16_8 t69 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                gm_l14 = t69;
                                gm_b16_8 t70 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 96));
                                gm_l15 = t70;
                                void * t71 = gm_l0;
                                gm_b16_8 t72 = gm_l14;
                                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                                uint8_t t74 = gm_f_note_stores_ijl61ps((void *)NULL, cx, NULL, t71, t73);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t74) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                void * t75 = gm_l0;
                                gm_b16_8 t76 = gm_l15;
                                gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
                                uint8_t t78 = gm_f_note_stores_ijl61ps((void *)NULL, cx, NULL, t75, t77);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t78) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                goto gm_lb6;
                            }
gm_lb18:;
                            {
                                goto gm_lb6;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 244, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 243, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t79 = gm_l4;
            uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t80;
        }
    }
gm_lb1:;
    uint8_t t81 = gm_l2;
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
__attribute__((aligned(4))) uint8_t gm_f_note_stores_ijl61ps_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_note_stores_ijl61ps F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* insts */
    uint8_t gm_l2; /* any */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l7; /* l */
    gm_b16_8 gm_l8; /* body */
    gm_b16_8 gm_l9; /* body */
    gm_b16_8 gm_l10; /* body */
    gm_b16_8 gm_l11; /* body */
    gm_b16_8 gm_l12; /* a */
    gm_b16_8 gm_l13; /* b */
    gm_b16_8 gm_l14; /* a */
    gm_b16_8 gm_l15; /* b */
    GM_STACK_CHECK(&F, 656u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint8_t)0);
    gm_b16_8 t21 = gm_l1;
    gm_l3 = t21;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t22 = gm_l4;
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t24 = (t22 < t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                void * t25 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t27 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t25) + (uintptr_t)t27 * 224), 224);
                        {
                            {
                                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t29 = (uint8_t)(t28 == ((uint8_t)25ULL));
                                if (!t29) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l6), (((uint8_t *)&F.l5) + 16), 56);
                                {
                                    {
                                        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                        uint8_t t31 = (uint8_t)(t30 == ((uint8_t)0ULL));
                                        if (!t31) {
                                            goto gm_lb9;
                                        }
                                        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 8));
                                        gm_l7 = t32;
                                        void * t33 = gm_l0;
                                        uint32_t t34 = gm_l7;
                                        gm_tm7ecnors0fq6 t35;
                                        GM_ST(uint8_t, (uint8_t *)&t35 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t35 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t35 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t35 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t35 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t35 + 24, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)0ULL));
                                        gm_b0_1 t36 = gm_f_stored_9gdkkdh_s3ehn79((void *)NULL, cx, NULL, t33, t34, &t35, ((uint8_t)0));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)45ULL));
                                if (!t38) {
                                    goto gm_lb10;
                                }
                                gm_l2 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                {
                                    {
                                        uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t40 = (uint8_t)(t39 == ((uint8_t)27ULL));
                                        if (!t40) {
                                            goto gm_lb13;
                                        }
                                        gm_b16_8 t41 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                        gm_l8 = t41;
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    {
                                        uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t43 = (uint8_t)(t42 == ((uint8_t)28ULL));
                                        if (!t43) {
                                            goto gm_lb14;
                                        }
                                        gm_b16_8 t44 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                        gm_l8 = t44;
                                        goto gm_lb12;
                                    }
gm_lb14:;
                                    {
                                        uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t46 = (uint8_t)(t45 == ((uint8_t)33ULL));
                                        if (!t46) {
                                            goto gm_lb15;
                                        }
                                        gm_b16_8 t47 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                        gm_l8 = t47;
                                        goto gm_lb12;
                                    }
gm_lb15:;
                                    {
                                        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t49 = (uint8_t)(t48 == ((uint8_t)36ULL));
                                        if (!t49) {
                                            goto gm_lb16;
                                        }
                                        gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 16));
                                        gm_l8 = t50;
                                        goto gm_lb12;
                                    }
gm_lb16:;
                                    goto gm_lb11;
                                }
gm_lb12:;
                                void * t51 = gm_l0;
                                gm_b16_8 t52 = gm_l8;
                                gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
                                uint8_t t54 = gm_f_note_stores_ijl61ps_s3ehn79((void *)NULL, cx, NULL, t51, t53);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t54) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t56 = (uint8_t)(t55 == ((uint8_t)29ULL));
                                if (!t56) {
                                    goto gm_lb17;
                                }
                                gm_b16_8 t57 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 48));
                                gm_l12 = t57;
                                gm_b16_8 t58 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 64));
                                gm_l13 = t58;
                                void * t59 = gm_l0;
                                gm_b16_8 t60 = gm_l12;
                                gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                                uint8_t t62 = gm_f_note_stores_ijl61ps_s3ehn79((void *)NULL, cx, NULL, t59, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t62) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                void * t63 = gm_l0;
                                gm_b16_8 t64 = gm_l13;
                                gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
                                uint8_t t66 = gm_f_note_stores_ijl61ps_s3ehn79((void *)NULL, cx, NULL, t63, t65);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t66) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                goto gm_lb6;
                            }
gm_lb17:;
                            {
                                uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t68 = (uint8_t)(t67 == ((uint8_t)37ULL));
                                if (!t68) {
                                    goto gm_lb18;
                                }
                                gm_b16_8 t69 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                gm_l14 = t69;
                                gm_b16_8 t70 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 96));
                                gm_l15 = t70;
                                void * t71 = gm_l0;
                                gm_b16_8 t72 = gm_l14;
                                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                                uint8_t t74 = gm_f_note_stores_ijl61ps_s3ehn79((void *)NULL, cx, NULL, t71, t73);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t74) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                void * t75 = gm_l0;
                                gm_b16_8 t76 = gm_l15;
                                gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
                                uint8_t t78 = gm_f_note_stores_ijl61ps_s3ehn79((void *)NULL, cx, NULL, t75, t77);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t78) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                goto gm_lb6;
                            }
gm_lb18:;
                            {
                                goto gm_lb6;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 244, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 243, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t79 = gm_l4;
            uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t80;
        }
    }
gm_lb1:;
    uint8_t t81 = gm_l2;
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
__attribute__((aligned(4))) uint8_t gm_f_note_stores_ijl61ps_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_note_stores_ijl61ps F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* insts */
    uint8_t gm_l2; /* any */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l7; /* l */
    gm_b16_8 gm_l8; /* body */
    gm_b16_8 gm_l9; /* body */
    gm_b16_8 gm_l10; /* body */
    gm_b16_8 gm_l11; /* body */
    gm_b16_8 gm_l12; /* a */
    gm_b16_8 gm_l13; /* b */
    gm_b16_8 gm_l14; /* a */
    gm_b16_8 gm_l15; /* b */
    GM_STACK_CHECK(&F, 656u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint8_t)0);
    gm_b16_8 t21 = gm_l1;
    gm_l3 = t21;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t22 = gm_l4;
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t24 = (t22 < t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                void * t25 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t27 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t25) + (uintptr_t)t27 * 224), 224);
                        {
                            {
                                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t29 = (uint8_t)(t28 == ((uint8_t)25ULL));
                                if (!t29) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l6), (((uint8_t *)&F.l5) + 16), 56);
                                {
                                    {
                                        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                        uint8_t t31 = (uint8_t)(t30 == ((uint8_t)0ULL));
                                        if (!t31) {
                                            goto gm_lb9;
                                        }
                                        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 8));
                                        gm_l7 = t32;
                                        void * t33 = gm_l0;
                                        uint32_t t34 = gm_l7;
                                        gm_tm7ecnors0fq6 t35;
                                        GM_ST(uint8_t, (uint8_t *)&t35 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t35 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t35 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t35 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t35 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t35 + 24, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)0ULL));
                                        gm_b0_1 t36 = gm_f_stored_9gdkkdh_s8bq5vr((void *)NULL, cx, NULL, t33, t34, &t35, ((uint8_t)0));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)45ULL));
                                if (!t38) {
                                    goto gm_lb10;
                                }
                                gm_l2 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                {
                                    {
                                        uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t40 = (uint8_t)(t39 == ((uint8_t)27ULL));
                                        if (!t40) {
                                            goto gm_lb13;
                                        }
                                        gm_b16_8 t41 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                        gm_l8 = t41;
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    {
                                        uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t43 = (uint8_t)(t42 == ((uint8_t)28ULL));
                                        if (!t43) {
                                            goto gm_lb14;
                                        }
                                        gm_b16_8 t44 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                        gm_l8 = t44;
                                        goto gm_lb12;
                                    }
gm_lb14:;
                                    {
                                        uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t46 = (uint8_t)(t45 == ((uint8_t)33ULL));
                                        if (!t46) {
                                            goto gm_lb15;
                                        }
                                        gm_b16_8 t47 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                        gm_l8 = t47;
                                        goto gm_lb12;
                                    }
gm_lb15:;
                                    {
                                        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t49 = (uint8_t)(t48 == ((uint8_t)36ULL));
                                        if (!t49) {
                                            goto gm_lb16;
                                        }
                                        gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 16));
                                        gm_l8 = t50;
                                        goto gm_lb12;
                                    }
gm_lb16:;
                                    goto gm_lb11;
                                }
gm_lb12:;
                                void * t51 = gm_l0;
                                gm_b16_8 t52 = gm_l8;
                                gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
                                uint8_t t54 = gm_f_note_stores_ijl61ps_s8bq5vr((void *)NULL, cx, NULL, t51, t53);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t54) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t56 = (uint8_t)(t55 == ((uint8_t)29ULL));
                                if (!t56) {
                                    goto gm_lb17;
                                }
                                gm_b16_8 t57 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 48));
                                gm_l12 = t57;
                                gm_b16_8 t58 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 64));
                                gm_l13 = t58;
                                void * t59 = gm_l0;
                                gm_b16_8 t60 = gm_l12;
                                gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                                uint8_t t62 = gm_f_note_stores_ijl61ps_s8bq5vr((void *)NULL, cx, NULL, t59, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t62) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                void * t63 = gm_l0;
                                gm_b16_8 t64 = gm_l13;
                                gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
                                uint8_t t66 = gm_f_note_stores_ijl61ps_s8bq5vr((void *)NULL, cx, NULL, t63, t65);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t66) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                goto gm_lb6;
                            }
gm_lb17:;
                            {
                                uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t68 = (uint8_t)(t67 == ((uint8_t)37ULL));
                                if (!t68) {
                                    goto gm_lb18;
                                }
                                gm_b16_8 t69 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                gm_l14 = t69;
                                gm_b16_8 t70 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 96));
                                gm_l15 = t70;
                                void * t71 = gm_l0;
                                gm_b16_8 t72 = gm_l14;
                                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                                uint8_t t74 = gm_f_note_stores_ijl61ps_s8bq5vr((void *)NULL, cx, NULL, t71, t73);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t74) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                void * t75 = gm_l0;
                                gm_b16_8 t76 = gm_l15;
                                gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
                                uint8_t t78 = gm_f_note_stores_ijl61ps_s8bq5vr((void *)NULL, cx, NULL, t75, t77);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t78) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                goto gm_lb6;
                            }
gm_lb18:;
                            {
                                goto gm_lb6;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 244, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 243, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t79 = gm_l4;
            uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t80;
        }
    }
gm_lb1:;
    uint8_t t81 = gm_l2;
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
__attribute__((aligned(4))) uint8_t gm_f_note_stores_ijl61ps_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_note_stores_ijl61ps F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* insts */
    uint8_t gm_l2; /* any */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l7; /* l */
    gm_b16_8 gm_l8; /* body */
    gm_b16_8 gm_l9; /* body */
    gm_b16_8 gm_l10; /* body */
    gm_b16_8 gm_l11; /* body */
    gm_b16_8 gm_l12; /* a */
    gm_b16_8 gm_l13; /* b */
    gm_b16_8 gm_l14; /* a */
    gm_b16_8 gm_l15; /* b */
    GM_STACK_CHECK(&F, 656u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint8_t)0);
    gm_b16_8 t21 = gm_l1;
    gm_l3 = t21;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t22 = gm_l4;
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t24 = (t22 < t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                void * t25 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t27 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t25) + (uintptr_t)t27 * 224), 224);
                        {
                            {
                                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t29 = (uint8_t)(t28 == ((uint8_t)25ULL));
                                if (!t29) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l6), (((uint8_t *)&F.l5) + 16), 56);
                                {
                                    {
                                        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                        uint8_t t31 = (uint8_t)(t30 == ((uint8_t)0ULL));
                                        if (!t31) {
                                            goto gm_lb9;
                                        }
                                        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 8));
                                        gm_l7 = t32;
                                        void * t33 = gm_l0;
                                        uint32_t t34 = gm_l7;
                                        gm_tm7ecnors0fq6 t35;
                                        GM_ST(uint8_t, (uint8_t *)&t35 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t35 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t35 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t35 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t35 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t35 + 24, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)0ULL));
                                        gm_b0_1 t36 = gm_f_stored_9gdkkdh_sso7d0d((void *)NULL, cx, NULL, t33, t34, &t35, ((uint8_t)0));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)45ULL));
                                if (!t38) {
                                    goto gm_lb10;
                                }
                                gm_l2 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                {
                                    {
                                        uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t40 = (uint8_t)(t39 == ((uint8_t)27ULL));
                                        if (!t40) {
                                            goto gm_lb13;
                                        }
                                        gm_b16_8 t41 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                        gm_l8 = t41;
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    {
                                        uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t43 = (uint8_t)(t42 == ((uint8_t)28ULL));
                                        if (!t43) {
                                            goto gm_lb14;
                                        }
                                        gm_b16_8 t44 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                        gm_l8 = t44;
                                        goto gm_lb12;
                                    }
gm_lb14:;
                                    {
                                        uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t46 = (uint8_t)(t45 == ((uint8_t)33ULL));
                                        if (!t46) {
                                            goto gm_lb15;
                                        }
                                        gm_b16_8 t47 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                        gm_l8 = t47;
                                        goto gm_lb12;
                                    }
gm_lb15:;
                                    {
                                        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                        uint8_t t49 = (uint8_t)(t48 == ((uint8_t)36ULL));
                                        if (!t49) {
                                            goto gm_lb16;
                                        }
                                        gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 16));
                                        gm_l8 = t50;
                                        goto gm_lb12;
                                    }
gm_lb16:;
                                    goto gm_lb11;
                                }
gm_lb12:;
                                void * t51 = gm_l0;
                                gm_b16_8 t52 = gm_l8;
                                gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
                                uint8_t t54 = gm_f_note_stores_ijl61ps_sso7d0d((void *)NULL, cx, NULL, t51, t53);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t54) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t56 = (uint8_t)(t55 == ((uint8_t)29ULL));
                                if (!t56) {
                                    goto gm_lb17;
                                }
                                gm_b16_8 t57 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 48));
                                gm_l12 = t57;
                                gm_b16_8 t58 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 64));
                                gm_l13 = t58;
                                void * t59 = gm_l0;
                                gm_b16_8 t60 = gm_l12;
                                gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                                uint8_t t62 = gm_f_note_stores_ijl61ps_sso7d0d((void *)NULL, cx, NULL, t59, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t62) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                void * t63 = gm_l0;
                                gm_b16_8 t64 = gm_l13;
                                gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
                                uint8_t t66 = gm_f_note_stores_ijl61ps_sso7d0d((void *)NULL, cx, NULL, t63, t65);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t66) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                goto gm_lb6;
                            }
gm_lb17:;
                            {
                                uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t68 = (uint8_t)(t67 == ((uint8_t)37ULL));
                                if (!t68) {
                                    goto gm_lb18;
                                }
                                gm_b16_8 t69 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 8));
                                gm_l14 = t69;
                                gm_b16_8 t70 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l5) + 16) + 96));
                                gm_l15 = t70;
                                void * t71 = gm_l0;
                                gm_b16_8 t72 = gm_l14;
                                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                                uint8_t t74 = gm_f_note_stores_ijl61ps_sso7d0d((void *)NULL, cx, NULL, t71, t73);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t74) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                void * t75 = gm_l0;
                                gm_b16_8 t76 = gm_l15;
                                gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
                                uint8_t t78 = gm_f_note_stores_ijl61ps_sso7d0d((void *)NULL, cx, NULL, t75, t77);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (t78) {
                                    gm_l2 = ((uint8_t)1);
                                }
                                goto gm_lb6;
                            }
gm_lb18:;
                            {
                                goto gm_lb6;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 244, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 243, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t79 = gm_l4;
            uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t80;
        }
    }
gm_lb1:;
    uint8_t t81 = gm_l2;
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
inline __attribute__((aligned(4))) uint8_t gm_f_plain_t32bme8(const void * a0, const void * a1, uint8_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_plain_t32bme8 F;
    gm_tm7ecnors0fq6 gm_l0; /* a */
    gm_tm7ecnors0fq6 gm_l1; /* b */
    uint8_t gm_l2; /* strict */
    uint64_t gm_l3; /* x */
    uint64_t gm_l4; /* y */
    GM_STACK_CHECK_SHALLOW(&F, 224u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l2 = a2;
    uint8_t gm_l5;
    uint8_t gm_l6;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)1ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)a0) + 8));
            gm_l3 = t8;
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)1ULL));
            if (!t10) {
                goto gm_lb2;
            }
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
            gm_l4 = t11;
            uint8_t t12 = gm_l2;
            if (t12) {
                uint64_t t13 = gm_l3;
                uint64_t t14 = gm_l4;
                uint8_t t15 = (t13 < t14);
                gm_l5 = t15;
            } else {
                uint64_t t16 = gm_l3;
                uint64_t t17 = gm_l4;
                uint8_t t18 = (t16 <= t17);
                gm_l5 = t18;
            }
            uint8_t t19 = gm_l5;
            F.ret = t19;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t20 = gm_l2;
            uint8_t t21 = (uint8_t)!t20;
            if (!t21) {
                goto gm_lb4;
            }
            {
                gm_tm7ecnors0fq6 t22 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)a0));
                uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&t22) + 0));
                uint8_t t24 = (uint8_t)(t23 == ((uint8_t)1ULL));
                if (t24) {
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&t22) + 8));
                    t24 = (uint8_t)(t25 == ((uint64_t)0ULL));
                }
                uint8_t t26 = (uint8_t)(t24);
                if (!t26) {
                    goto gm_lb4;
                }
            }
            {
                gm_tm7ecnors0fq6 t27 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)a1));
                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&t27) + 0));
                uint8_t t29 = (uint8_t)(!(t28 == ((uint8_t)0ULL)));
                if (!t29) {
                    goto gm_lb4;
                }
            }
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    uint8_t t30 = gm_l2;
    uint8_t t31 = (uint8_t)!t30;
    if (t31) {
        uint8_t t32 = gm_f_same_pen5lq3(&(*(gm_tm7ecnors0fq6 *)((uint8_t *)a0)), &(*(gm_tm7ecnors0fq6 *)((uint8_t *)a1)));
        gm_l6 = t32;
    } else {
        gm_l6 = ((uint8_t)0);
    }
    uint8_t t33 = gm_l6;
    F.ret = t33;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_plain_t32bme8_c(gm_tm7ecnors0fq6 a0, gm_tm7ecnors0fq6 a1, uint8_t a2) { return gm_f_plain_t32bme8(&a0, &a1, a2); }
inline __attribute__((aligned(4))) uint8_t gm_f_proven_vei0gi0(void * a0, const void * a1, const void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_proven_vei0gi0 F;
    void * gm_l0; /* e */
    gm_tm7ecnors0fq6 gm_l3; /* i */
    gm_tm7ecnors0fq6 gm_l4; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 359u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
        gm_t88rcucg1b7uk t5 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t4, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)a1))));
        uint8_t t6 = gm_f_is_unsigned_12b42v0(t2, GM_CONV(gm_csguankko4lmhd, t5));
        uint8_t t7 = (uint8_t)!t6;
        if (t7) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
    }
    {
        void * t8 = gm_l0;
        gm_t7b7esi3n9r90 t9 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)a1));
        gm_f_sym_of_q0v11rf((void *)&gm_l3, t8, &t9);
    }
    {
        void * t10 = gm_l0;
        gm_t7b7esi3n9r90 t11 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)a2));
        gm_f_sym_of_q0v11rf((void *)&gm_l4, t10, &t11);
    }
    {
        gm_tm7ecnors0fq6 t12 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l3));
        uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&t12) + 0));
        uint8_t t14 = (uint8_t)((t13 == ((uint8_t)0ULL)));
        gm_tm7ecnors0fq6 t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t15 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t15 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t15 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)0ULL));
        if (t14) {
            gm_l5 = ((uint8_t)1);
        } else {
            gm_tm7ecnors0fq6 t16 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l4));
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&t16) + 0));
            uint8_t t18 = (uint8_t)((t17 == ((uint8_t)0ULL)));
            gm_tm7ecnors0fq6 t19;
            GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t19 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t19 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t19 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t19 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t19 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)0ULL));
            gm_l5 = t18;
        }
    }
    uint8_t t20 = gm_l5;
    if (t20) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t21 = gm_l0;
        uint8_t t22 = gm_f_holds_qjf219d(t21, &(*(gm_tm7ecnors0fq6 *)((uint8_t *)&gm_l3)), &(*(gm_tm7ecnors0fq6 *)((uint8_t *)&gm_l4)), ((uint8_t)1));
        F.ret = t22;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_proven_vei0gi0_c(void * a0, gm_t7b7esi3n9r90 a1, gm_t7b7esi3n9r90 a2) { return gm_f_proven_vei0gi0(a0, &a1, &a2); }
inline __attribute__((aligned(4))) uint8_t gm_f_range_proven_61q0qtr(void * a0, const void * a1, const void * a2, const void * a3, uint8_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_range_proven_61q0qtr F;
    void * gm_l0; /* e */
    uint8_t gm_l4; /* inclusive */
    gm_tm7ecnors0fq6 gm_l5; /* a */
    gm_tm7ecnors0fq6 gm_l6; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 478u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l4 = a4;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
        gm_t88rcucg1b7uk t5 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t4, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)a1))));
        uint8_t t6 = gm_f_is_unsigned_12b42v0(t2, GM_CONV(gm_csguankko4lmhd, t5));
        uint8_t t7 = (uint8_t)!t6;
        if (t7) {
            gm_l8 = ((uint8_t)1);
        } else {
            void * t8 = gm_l0;
            void * t9 = gm_l0;
            void * t10 = GM_LD(void *, (((uint8_t *)t9) + 8));
            gm_t88rcucg1b7uk t11 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t10, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)a2))));
            uint8_t t12 = gm_f_is_unsigned_12b42v0(t8, GM_CONV(gm_csguankko4lmhd, t11));
            uint8_t t13 = (uint8_t)!t12;
            gm_l8 = t13;
        }
    }
    uint8_t t14 = gm_l8;
    if (t14) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t15 = gm_l0;
        gm_t7b7esi3n9r90 t16 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)a1));
        gm_f_sym_of_q0v11rf((void *)&gm_l5, t15, &t16);
    }
    {
        void * t17 = gm_l0;
        gm_t7b7esi3n9r90 t18 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)a2));
        gm_f_sym_of_q0v11rf((void *)&gm_l6, t17, &t18);
    }
    {
        gm_tm7ecnors0fq6 t19 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l5));
        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
        uint8_t t21 = (uint8_t)((t20 == ((uint8_t)0ULL)));
        gm_tm7ecnors0fq6 t22;
        GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)0ULL));
        if (t21) {
            gm_l10 = ((uint8_t)1);
        } else {
            gm_tm7ecnors0fq6 t23 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l6));
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&t23) + 0));
            uint8_t t25 = (uint8_t)((t24 == ((uint8_t)0ULL)));
            gm_tm7ecnors0fq6 t26;
            GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t26 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t26 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t26 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t26 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0ULL));
            gm_l10 = t25;
        }
    }
    uint8_t t27 = gm_l10;
    if (t27) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t28 = gm_l0;
        uint8_t t29 = gm_f_holds_qjf219d(t28, &(*(gm_tm7ecnors0fq6 *)((uint8_t *)&gm_l5)), &(*(gm_tm7ecnors0fq6 *)((uint8_t *)&gm_l6)), ((uint8_t)0));
        uint8_t t30 = (uint8_t)!t29;
        gm_l9 = t30;
    }
    uint8_t t31 = gm_l9;
    if (t31) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint8_t t32 = (uint8_t)((((uint8_t *)a3))[48] != 0);
    if (t32) {
        memmove(((uint8_t *)&F.l7), ((uint8_t *)a3), 48);
    } else {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    {
        void * t33 = gm_l0;
        void * t34 = gm_l0;
        gm_tm7ecnors0fq6 t35 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l6));
        gm_tm7ecnors0fq6 t36;
        gm_f_sym_of_q0v11rf((void *)&t36, t34, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l7)));
        uint8_t t37 = gm_l4;
        uint8_t t38 = gm_f_holds_qjf219d(t33, &t35, &t36, t37);
        F.ret = t38;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_range_proven_61q0qtr_c(void * a0, gm_t7b7esi3n9r90 a1, gm_t7b7esi3n9r90 a2, gm_tf8kfhcnval78 a3, uint8_t a4) { return gm_f_range_proven_61q0qtr(a0, &a1, &a2, &a3, a4); }
inline __attribute__((aligned(4))) uint8_t gm_f_same_pen5lq3(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_same_pen5lq3 F;
    gm_tm7ecnors0fq6 gm_l0; /* a */
    gm_tm7ecnors0fq6 gm_l1; /* b */
    uint64_t gm_l2; /* x */
    uint64_t gm_l3; /* y */
    uint32_t gm_l4; /* l */
    uint32_t gm_l5; /* g */
    uint64_t gm_l6; /* o */
    gm_t88rcucg1b7uk gm_l7; /* t */
    uint32_t gm_l8; /* l2 */
    uint32_t gm_l9; /* g2 */
    uint64_t gm_l10; /* o2 */
    gm_t88rcucg1b7uk gm_l11; /* t2 */
    GM_STACK_CHECK_SHALLOW(&F, 261u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            gm_l12 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)1ULL));
            if (!t13) {
                goto gm_lb3;
            }
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)a0) + 8));
            gm_l2 = t14;
            {
                {
                    uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t16 = (uint8_t)(t15 == ((uint8_t)1ULL));
                    if (!t16) {
                        goto gm_lb5;
                    }
                    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
                    gm_l3 = t17;
                    uint64_t t18 = gm_l2;
                    uint64_t t19 = gm_l3;
                    uint8_t t20 = ((t18 == t19));
                    gm_l13 = t20;
                    goto gm_lb4;
                }
gm_lb5:;
                gm_l13 = ((uint8_t)0);
            }
gm_lb4:;
            uint8_t t21 = gm_l13;
            gm_l12 = t21;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)2ULL));
            if (!t23) {
                goto gm_lb6;
            }
            uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)a0) + 8));
            gm_l4 = t24;
            uint32_t t25 = GM_LD(uint32_t, ((((uint8_t *)a0) + 8) + 4));
            gm_l5 = t25;
            uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
            gm_l6 = t26;
            gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)a0) + 8) + 16));
            gm_l7 = t27;
            {
                {
                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)2ULL));
                    if (!t29) {
                        goto gm_lb8;
                    }
                    uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
                    gm_l8 = t30;
                    uint32_t t31 = GM_LD(uint32_t, ((((uint8_t *)a1) + 8) + 4));
                    gm_l9 = t31;
                    uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
                    gm_l10 = t32;
                    gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)a1) + 8) + 16));
                    gm_l11 = t33;
                    uint32_t t34 = gm_l4;
                    uint32_t t35 = gm_l8;
                    uint8_t t36 = ((t34 == t35));
                    if (t36) {
                        uint32_t t37 = gm_l5;
                        uint32_t t38 = gm_l9;
                        uint8_t t39 = ((t37 == t38));
                        gm_l17 = t39;
                    } else {
                        gm_l17 = ((uint8_t)0);
                    }
                    uint8_t t40 = gm_l17;
                    if (t40) {
                        uint64_t t41 = gm_l6;
                        uint64_t t42 = gm_l10;
                        uint8_t t43 = ((t41 == t42));
                        gm_l16 = t43;
                    } else {
                        gm_l16 = ((uint8_t)0);
                    }
                    uint8_t t44 = gm_l16;
                    if (t44) {
                        gm_t88rcucg1b7uk t45 = gm_l7;
                        gm_t88rcucg1b7uk t46 = gm_l11;
                        uint8_t t47 = (gm_eq9m6mvtmgde(((uint8_t *)&t45), ((uint8_t *)&t46)));
                        gm_l15 = t47;
                    } else {
                        gm_l15 = ((uint8_t)0);
                    }
                    uint8_t t48 = gm_l15;
                    gm_l14 = t48;
                    goto gm_lb7;
                }
gm_lb8:;
                gm_l14 = ((uint8_t)0);
            }
gm_lb7:;
            uint8_t t49 = gm_l14;
            gm_l12 = t49;
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 77, 34);
    }
gm_lb1:;
    uint8_t t50 = gm_l12;
    F.ret = t50;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_same_pen5lq3_c(gm_tm7ecnors0fq6 a0, gm_tm7ecnors0fq6 a1) { return gm_f_same_pen5lq3(&a0, &a1); }
__attribute__((aligned(4))) uint8_t gm_f_step_6i5283s(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_step_6i5283s F;
    void * gm_l0; /* e */
    void * gm_l1; /* inst */
    uint8_t gm_l8; /* inclusive */
    uint32_t gm_l9; /* d */
    uint32_t gm_l11; /* d */
    uint32_t gm_l13; /* d */
    gm_ts6oqppjh0ba3 gm_l14; /* op */
    gm_tm7ecnors0fq6 gm_l17; /* x */
    gm_tm7ecnors0fq6 gm_l18; /* y */
    uint32_t gm_l22; /* l */
    uint8_t gm_l24; /* negated */
    gm_b16_8 gm_l26; /* then */
    gm_b16_8 gm_l27; /* else_ */
    gm_b16_8 gm_l28; /* a */
    gm_b16_8 gm_l29; /* b */
    uint32_t gm_l30; /* l */
    gm_b16_8 gm_l31; /* body */
    uint32_t gm_l32; /* l */
    gm_b16_8 gm_l33; /* body */
    uint64_t gm_l34; /* log */
    gm_b16_8 gm_l35; /* body */
    uint32_t gm_l36; /* l */
    uint32_t gm_l37; /* tl */
    gm_b16_8 gm_l38; /* install */
    gm_b16_8 gm_l40; /* body */
    uint64_t gm_l41; /* log */
    gm_b16_8 gm_l42; /* a */
    gm_b16_8 gm_l43; /* b */
    gm_b16_8 gm_l44; /* body */
    GM_STACK_CHECK(&F, 3987u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tjdjicdhiqk6f gm_l45;
    {
        void * t31 = gm_l1;
        {
            {
                {
                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)26ULL));
                    if (!t33) {
                        goto gm_lb2;
                    }
                    memmove(((uint8_t *)&F.l2), (((uint8_t *)t31) + 16), 192);
                    {
                        {
                            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                            if (!t35) {
                                goto gm_lb4;
                            }
                            {
                                memmove(((uint8_t *)&F.l3), (((uint8_t *)&F.l2) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l4), ((((uint8_t *)&F.l2) + 16) + 48), 48);
                            }
                            {
                                void * t36 = gm_l0;
                                uint8_t t37 = gm_f_proven_vei0gi0(t36, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)), &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l4)));
                                if (!t37) {
                                    goto gm_lb4;
                                }
                            }
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    {
                        {
                            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                            if (!t39) {
                                goto gm_lb6;
                            }
                            {
                                memmove(((uint8_t *)&F.l5), (((uint8_t *)&F.l2) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l6), ((((uint8_t *)&F.l2) + 16) + 48), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l7), ((((uint8_t *)&F.l2) + 16) + 96), 64);
                            }
                            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)&F.l2) + 16) + 160));
                            gm_l8 = t40;
                            {
                                void * t41 = gm_l0;
                                uint8_t t42 = gm_l8;
                                uint8_t t43 = gm_f_range_proven_61q0qtr(t41, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l5)), &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l6)), &(*(gm_tf8kfhcnval78 *)((uint8_t *)&F.l7)), t42);
                                if (!t43) {
                                    goto gm_lb6;
                                }
                            }
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
gm_lb6:;
                    }
gm_lb5:;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)0ULL));
                    if (!t45) {
                        goto gm_lb7;
                    }
                    uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l9 = t46;
                    {
                        memmove(((uint8_t *)&F.l10), ((((uint8_t *)t31) + 16) + 16), 48);
                    }
                    {
                        void * t47 = gm_l0;
                        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 16));
                        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 16) + 8));
                        uint32_t t50 = gm_l9;
                        if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srcljn8aau5qd4v, 278, 26);
                        void * t51 = gm_l0;
                        gm_tm7ecnors0fq6 t52;
                        gm_f_sym_of_q0v11rf((void *)&t52, t51, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)));
                        GM_ST(gm_tm7ecnors0fq6, (((uint8_t *)t48) + (uintptr_t)t50 * 32), t52);
                    }
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t54 = (uint8_t)(t53 == ((uint8_t)1ULL));
                    if (!t54) {
                        goto gm_lb8;
                    }
                    uint32_t t55 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l11 = t55;
                    {
                        memmove(((uint8_t *)&F.l12), ((((uint8_t *)t31) + 16) + 8), 56);
                    }
                    {
                        void * t56 = gm_l0;
                        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 16));
                        uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t56) + 16) + 8));
                        uint32_t t59 = gm_l11;
                        if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_srcljn8aau5qd4v, 279, 26);
                        void * t60 = gm_l0;
                        void * t61 = (void *)((uint8_t *)&F.l12);
                        void * t62 = gm_l0;
                        void * t63 = GM_LD(void *, (((uint8_t *)t62) + 8));
                        void * t64 = GM_LD(void *, (((uint8_t *)t63) + 24));
                        uint64_t t65 = GM_LD(uint64_t, ((((uint8_t *)t63) + 24) + 8));
                        uint32_t t66 = gm_l11;
                        if ((uintptr_t)t66 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t66, t65, gm_srcljn8aau5qd4v, 279, 52);
                        gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t64) + (uintptr_t)t66 * 4));
                        gm_tm7ecnors0fq6 t68;
                        gm_f_load_sym_cf03dbc((void *)&t68, t60, t61, GM_CONV(gm_csguankko4lmhd, t67));
                        GM_ST(gm_tm7ecnors0fq6, (((uint8_t *)t57) + (uintptr_t)t59 * 32), t68);
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t70 = (uint8_t)(t69 == ((uint8_t)3ULL));
                    if (!t70) {
                        goto gm_lb9;
                    }
                    uint32_t t71 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l13 = t71;
                    gm_ts6oqppjh0ba3 t72 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t31) + 16) + 4));
                    gm_l14 = t72;
                    {
                        memmove(((uint8_t *)&F.l15), ((((uint8_t *)t31) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l16), ((((uint8_t *)t31) + 16) + 64), 48);
                    }
                    {
                        void * t73 = gm_l0;
                        void * t74 = gm_l0;
                        void * t75 = GM_LD(void *, (((uint8_t *)t74) + 8));
                        gm_t88rcucg1b7uk t76 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t75, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l15))));
                        uint8_t t77 = gm_f_is_unsigned_12b42v0(t73, GM_CONV(gm_csguankko4lmhd, t76));
                        if (t77) {
                            {
                                void * t78 = gm_l0;
                                gm_t7b7esi3n9r90 t79 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l15));
                                gm_f_sym_of_q0v11rf((void *)&gm_l17, t78, &t79);
                            }
                            {
                                void * t80 = gm_l0;
                                gm_t7b7esi3n9r90 t81 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l16));
                                gm_f_sym_of_q0v11rf((void *)&gm_l18, t80, &t81);
                            }
                            {
                                {
                                    {
                                        gm_tm7ecnors0fq6 t82 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l17));
                                        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&t82) + 0));
                                        uint8_t t84 = (uint8_t)(!(t83 == ((uint8_t)0ULL)));
                                        if (!t84) {
                                            goto gm_lb11;
                                        }
                                    }
                                    {
                                        gm_tm7ecnors0fq6 t85 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l18));
                                        uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&t85) + 0));
                                        uint8_t t87 = (uint8_t)(!(t86 == ((uint8_t)0ULL)));
                                        if (!t87) {
                                            goto gm_lb11;
                                        }
                                    }
                                    {
                                        {
                                            {
                                                gm_ts6oqppjh0ba3 t88 = gm_l14;
                                                gm_tm7ecnors0fq6 t89 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l17));
                                                gm_tm7ecnors0fq6 t90 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l18));
                                                gm_f_comparison_c2aetd2((void *)&gm_l45, t88, &t89, &t90);
                                            }
                                            uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l45))[72] != 0);
                                            if (!t91) {
                                                goto gm_lb13;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l19), ((uint8_t *)&gm_l45), 72);
                                            }
                                            {
                                                void * t92 = gm_l0;
                                                void * t93 = (void *)(((uint8_t *)t92) + 32);
                                                uint32_t t94 = gm_l13;
                                                gm_tv1gaqputuep6 t95 = GM_LD(gm_tv1gaqputuep6, ((uint8_t *)&F.l19));
                                                gm_t2q86r30n2ngm t96;
                                                GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                                                GM_ST(uint32_t, ((uint8_t *)&t96 + 0), t94);
                                                GM_ST(gm_tv1gaqputuep6, ((uint8_t *)&t96 + 8), t95);
                                                gm_b0_1 t97 = gm_f_push_rcevpkn((void *)NULL, cx, NULL, t93, &t96);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb12;
                                        }
gm_lb13:;
                                    }
gm_lb12:;
                                    goto gm_lb10;
                                }
gm_lb11:;
                            }
gm_lb10:;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t99 = (uint8_t)(t98 == ((uint8_t)25ULL));
                    if (!t99) {
                        goto gm_lb14;
                    }
                    {
                        memmove(((uint8_t *)&F.l20), (((uint8_t *)t31) + 16), 56);
                    }
                    {
                        memmove(((uint8_t *)&F.l21), ((((uint8_t *)t31) + 16) + 64), 48);
                    }
                    {
                        {
                            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&F.l20) + 0));
                            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)0ULL));
                            if (!t101) {
                                goto gm_lb16;
                            }
                            uint32_t t102 = GM_LD(uint32_t, (((uint8_t *)&F.l20) + 8));
                            gm_l22 = t102;
                            {
                                void * t103 = gm_l0;
                                uint32_t t104 = gm_l22;
                                void * t105 = gm_l0;
                                gm_tm7ecnors0fq6 t106;
                                gm_f_sym_of_q0v11rf((void *)&t106, t105, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l21)));
                                uint64_t t107 = GM_LD(uint64_t, ((((uint8_t *)&F.l20) + 40) + 8));
                                uint8_t t108 = ((t107 == ((uint64_t)0ULL)));
                                gm_b0_1 t109 = gm_f_stored_9gdkkdh((void *)NULL, cx, NULL, t103, t104, &t106, t108);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                    }
gm_lb15:;
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)31ULL));
                    if (!t111) {
                        goto gm_lb17;
                    }
                    {
                        memmove(((uint8_t *)&F.l23), (((uint8_t *)t31) + 16), 48);
                    }
                    uint8_t t112 = GM_LD(uint8_t, ((((uint8_t *)t31) + 16) + 48));
                    gm_l24 = t112;
                    {
                        void * t113 = gm_l0;
                        uint8_t t114 = gm_l24;
                        gm_b0_1 t115 = gm_f_learn_bg3djpd((void *)NULL, cx, NULL, t113, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l23)), t114);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb17:;
                {
                    uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t117 = (uint8_t)(t116 == ((uint8_t)29ULL));
                    if (!t117) {
                        goto gm_lb18;
                    }
                    {
                        memmove(((uint8_t *)&F.l25), (((uint8_t *)t31) + 16), 48);
                    }
                    gm_b16_8 t118 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 48));
                    gm_l26 = t118;
                    gm_b16_8 t119 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 64));
                    gm_l27 = t119;
                    {
                        void * t120 = gm_l0;
                        gm_b16_8 t121 = gm_l26;
                        gm_t7b7esi3n9r90 t122 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l25));
                        gm_tf8kfhcnval78 t123;
                        GM_ST(uint8_t, (uint8_t *)&t123 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t123 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t123 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t123 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t123), t122);
                        ((uint8_t *)&t123)[48] = 1;
                        gm_b16_8 t124 = gm_f_nested_j61tpae((void *)NULL, cx, NULL, t120, t121, &t123, ((uint8_t)1));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l28 = t124;
                    }
                    {
                        void * t125 = gm_l0;
                        gm_b16_8 t126 = gm_l27;
                        gm_t7b7esi3n9r90 t127 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l25));
                        gm_tf8kfhcnval78 t128;
                        GM_ST(uint8_t, (uint8_t *)&t128 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t128 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t128 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t128 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t128), t127);
                        ((uint8_t *)&t128)[48] = 1;
                        gm_b16_8 t129 = gm_f_nested_j61tpae((void *)NULL, cx, NULL, t125, t126, &t128, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l29 = t129;
                    }
                    {
                        void * t130 = gm_l1;
                        gm_b16_8 t131 = gm_l28;
                        gm_b16_8 t132 = gm_l29;
                        gm_t7b7esi3n9r90 t133 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l25));
                        gm_t1s3s9ds8udn4 t134;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t134 + 0), t133);
                        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 48), t131);
                        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 64), t132);
                        gm_t9i5p4vfocfbn t135;
                        memset(&t135, 0, sizeof t135);
                        GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)29ULL));
                        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t135 + 16), t134);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t130), t135);
                    }
                    {
                        {
                            gm_b16_8 t136 = gm_l28;
                            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&t136));
                            uint8_t t138 = gm_f_leaves_2uhc28a(t137);
                            if (!t138) {
                                goto gm_lb20;
                            }
                            gm_b16_8 t139 = gm_l29;
                            gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&t139));
                            uint8_t t141 = gm_f_leaves_2uhc28a(t140);
                            uint8_t t142 = (uint8_t)!t141;
                            if (!t142) {
                                goto gm_lb20;
                            }
                            void * t143 = gm_l0;
                            gm_b0_1 t144 = gm_f_learn_bg3djpd((void *)NULL, cx, NULL, t143, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l25)), ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                    }
gm_lb19:;
                    {
                        {
                            gm_b16_8 t145 = gm_l29;
                            gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&t145));
                            uint8_t t147 = gm_f_leaves_2uhc28a(t146);
                            if (!t147) {
                                goto gm_lb22;
                            }
                            gm_b16_8 t148 = gm_l28;
                            gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&t148));
                            uint8_t t150 = gm_f_leaves_2uhc28a(t149);
                            uint8_t t151 = (uint8_t)!t150;
                            if (!t151) {
                                goto gm_lb22;
                            }
                            void * t152 = gm_l0;
                            gm_b0_1 t153 = gm_f_learn_bg3djpd((void *)NULL, cx, NULL, t152, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l25)), ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb21;
                        }
gm_lb22:;
                    }
gm_lb21:;
                    goto gm_lb1;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t155 = (uint8_t)(t154 == ((uint8_t)27ULL));
                    if (!t155) {
                        goto gm_lb23;
                    }
                    uint32_t t156 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l30 = t156;
                    gm_b16_8 t157 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l31 = t157;
                    {
                        void * t158 = gm_l1;
                        uint32_t t159 = gm_l30;
                        void * t160 = gm_l0;
                        gm_b16_8 t161 = gm_l31;
                        gm_tf8kfhcnval78 t162;
                        memset(&t162, 0, sizeof t162);
                        gm_b16_8 t163 = gm_f_nested_j61tpae((void *)NULL, cx, NULL, t160, t161, &t162, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t164;
                        GM_ST(uint32_t, (uint8_t *)&t164 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t164 + 0), t159);
                        GM_ST(gm_b16_8, ((uint8_t *)&t164 + 8), t163);
                        gm_t9i5p4vfocfbn t165;
                        memset(&t165, 0, sizeof t165);
                        GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)27ULL));
                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t165 + 16), t164);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t158), t165);
                    }
                    goto gm_lb1;
                }
gm_lb23:;
                {
                    uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t167 = (uint8_t)(t166 == ((uint8_t)28ULL));
                    if (!t167) {
                        goto gm_lb24;
                    }
                    uint32_t t168 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l32 = t168;
                    gm_b16_8 t169 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l33 = t169;
                    void * t170 = gm_l0;
                    uint64_t t171 = GM_LD(uint64_t, ((((uint8_t *)t170) + 144) + 8));
                    gm_l34 = t171;
                    void * t172 = gm_l0;
                    gm_b16_8 t173 = gm_l33;
                    gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&t173));
                    uint8_t t175 = gm_f_note_stores_ijl61ps((void *)NULL, cx, NULL, t172, t174);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t175) {
                        void * t176 = gm_l0;
                        gm_f_havoc_all_psqvvsq(t176);
                    }
                    {
                        void * t177 = gm_l1;
                        uint32_t t178 = gm_l32;
                        void * t179 = gm_l0;
                        gm_b16_8 t180 = gm_l33;
                        gm_tf8kfhcnval78 t181;
                        memset(&t181, 0, sizeof t181);
                        gm_b16_8 t182 = gm_f_nested_j61tpae((void *)NULL, cx, NULL, t179, t180, &t181, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t183;
                        GM_ST(uint32_t, (uint8_t *)&t183 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t183 + 0), t178);
                        GM_ST(gm_b16_8, ((uint8_t *)&t183 + 8), t182);
                        gm_t9i5p4vfocfbn t184;
                        memset(&t184, 0, sizeof t184);
                        GM_ST(uint8_t, ((uint8_t *)&t184 + 0), ((uint8_t)28ULL));
                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t184 + 16), t183);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t177), t184);
                    }
                    void * t185 = gm_l0;
                    uint64_t t186 = gm_l34;
                    gm_f_forget_since_3v2e6hi(t185, t186);
                    goto gm_lb1;
                }
gm_lb24:;
                {
                    uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t188 = (uint8_t)(t187 == ((uint8_t)36ULL));
                    if (!t188) {
                        goto gm_lb25;
                    }
                    gm_b16_8 t189 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 16));
                    gm_l35 = t189;
                    {
                        void * t190 = gm_l1;
                        void * t191 = gm_l0;
                        gm_b16_8 t192 = gm_l35;
                        gm_tf8kfhcnval78 t193;
                        memset(&t193, 0, sizeof t193);
                        gm_b16_8 t194 = gm_f_nested_j61tpae((void *)NULL, cx, NULL, t191, t192, &t193, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t9i5p4vfocfbn t195;
                        memset(&t195, 0, sizeof t195);
                        GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)36ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t195 + 16), t194);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t190), t195);
                    }
                    goto gm_lb1;
                }
gm_lb25:;
                {
                    uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t197 = (uint8_t)(t196 == ((uint8_t)37ULL));
                    if (!t197) {
                        goto gm_lb26;
                    }
                    uint32_t t198 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l36 = t198;
                    uint32_t t199 = GM_LD(uint32_t, ((((uint8_t *)t31) + 16) + 4));
                    gm_l37 = t199;
                    gm_b16_8 t200 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l38 = t200;
                    {
                        memmove(((uint8_t *)&F.l39), ((((uint8_t *)t31) + 16) + 32), 64);
                    }
                    gm_b16_8 t201 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 96));
                    gm_l40 = t201;
                    void * t202 = gm_l0;
                    uint64_t t203 = GM_LD(uint64_t, ((((uint8_t *)t202) + 144) + 8));
                    gm_l41 = t203;
                    {
                        void * t204 = gm_l0;
                        gm_b16_8 t205 = gm_l38;
                        gm_tf8kfhcnval78 t206;
                        memset(&t206, 0, sizeof t206);
                        gm_b16_8 t207 = gm_f_nested_j61tpae((void *)NULL, cx, NULL, t204, t205, &t206, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l42 = t207;
                    }
                    {
                        void * t208 = gm_l0;
                        gm_b16_8 t209 = gm_l40;
                        gm_tf8kfhcnval78 t210;
                        memset(&t210, 0, sizeof t210);
                        gm_b16_8 t211 = gm_f_nested_j61tpae((void *)NULL, cx, NULL, t208, t209, &t210, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l43 = t211;
                    }
                    {
                        void * t212 = gm_l1;
                        uint32_t t213 = gm_l36;
                        uint32_t t214 = gm_l37;
                        gm_b16_8 t215 = gm_l42;
                        gm_b16_8 t216 = gm_l43;
                        gm_tf8kfhcnval78 t217 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l39));
                        gm_tvdggnhat0k99 t218;
                        GM_ST(uint64_t, (uint8_t *)&t218 + 24, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t218 + 0), t213);
                        GM_ST(uint32_t, ((uint8_t *)&t218 + 4), t214);
                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 8), t215);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t218 + 32), t217);
                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 96), t216);
                        gm_t9i5p4vfocfbn t219;
                        memset(&t219, 0, sizeof t219);
                        GM_ST(uint8_t, ((uint8_t *)&t219 + 0), ((uint8_t)37ULL));
                        GM_ST(gm_tvdggnhat0k99, ((uint8_t *)&t219 + 16), t218);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t212), t219);
                    }
                    void * t220 = gm_l0;
                    uint64_t t221 = gm_l41;
                    gm_f_forget_since_3v2e6hi(t220, t221);
                    goto gm_lb1;
                }
gm_lb26:;
            }
            {
                {
                    uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t223 = (uint8_t)(t222 == ((uint8_t)33ULL));
                    if (!t223) {
                        goto gm_lb27;
                    }
                    gm_b16_8 t224 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l44 = t224;
                    void * t225 = gm_l0;
                    gm_b16_8 t226 = gm_l44;
                    gm_b16_8 t227 = GM_LD(gm_b16_8, ((uint8_t *)&t226));
                    uint8_t t228 = gm_f_note_stores_ijl61ps((void *)NULL, cx, NULL, t225, t227);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t228) {
                        void * t229 = gm_l0;
                        gm_f_havoc_all_psqvvsq(t229);
                    }
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t231 = (uint8_t)(t230 == ((uint8_t)45ULL));
                    if (!t231) {
                        goto gm_lb28;
                    }
                    void * t232 = gm_l0;
                    gm_f_havoc_all_psqvvsq(t232);
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    goto gm_lb1;
                }
gm_lb29:;
                gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 273, 5);
            }
        }
gm_lb1:;
    }
    {
        F.ret = ((uint8_t)1);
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
__attribute__((aligned(4))) uint8_t gm_f_step_6i5283s_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_step_6i5283s F;
    void * gm_l0; /* e */
    void * gm_l1; /* inst */
    uint8_t gm_l8; /* inclusive */
    uint32_t gm_l9; /* d */
    uint32_t gm_l11; /* d */
    uint32_t gm_l13; /* d */
    gm_ts6oqppjh0ba3 gm_l14; /* op */
    gm_tm7ecnors0fq6 gm_l17; /* x */
    gm_tm7ecnors0fq6 gm_l18; /* y */
    uint32_t gm_l22; /* l */
    uint8_t gm_l24; /* negated */
    gm_b16_8 gm_l26; /* then */
    gm_b16_8 gm_l27; /* else_ */
    gm_b16_8 gm_l28; /* a */
    gm_b16_8 gm_l29; /* b */
    uint32_t gm_l30; /* l */
    gm_b16_8 gm_l31; /* body */
    uint32_t gm_l32; /* l */
    gm_b16_8 gm_l33; /* body */
    uint64_t gm_l34; /* log */
    gm_b16_8 gm_l35; /* body */
    uint32_t gm_l36; /* l */
    uint32_t gm_l37; /* tl */
    gm_b16_8 gm_l38; /* install */
    gm_b16_8 gm_l40; /* body */
    uint64_t gm_l41; /* log */
    gm_b16_8 gm_l42; /* a */
    gm_b16_8 gm_l43; /* b */
    gm_b16_8 gm_l44; /* body */
    GM_STACK_CHECK(&F, 3987u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tjdjicdhiqk6f gm_l45;
    {
        void * t31 = gm_l1;
        {
            {
                {
                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)26ULL));
                    if (!t33) {
                        goto gm_lb2;
                    }
                    memmove(((uint8_t *)&F.l2), (((uint8_t *)t31) + 16), 192);
                    {
                        {
                            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                            if (!t35) {
                                goto gm_lb4;
                            }
                            {
                                memmove(((uint8_t *)&F.l3), (((uint8_t *)&F.l2) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l4), ((((uint8_t *)&F.l2) + 16) + 48), 48);
                            }
                            {
                                void * t36 = gm_l0;
                                uint8_t t37 = gm_f_proven_vei0gi0(t36, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)), &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l4)));
                                if (!t37) {
                                    goto gm_lb4;
                                }
                            }
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    {
                        {
                            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                            if (!t39) {
                                goto gm_lb6;
                            }
                            {
                                memmove(((uint8_t *)&F.l5), (((uint8_t *)&F.l2) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l6), ((((uint8_t *)&F.l2) + 16) + 48), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l7), ((((uint8_t *)&F.l2) + 16) + 96), 64);
                            }
                            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)&F.l2) + 16) + 160));
                            gm_l8 = t40;
                            {
                                void * t41 = gm_l0;
                                uint8_t t42 = gm_l8;
                                uint8_t t43 = gm_f_range_proven_61q0qtr(t41, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l5)), &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l6)), &(*(gm_tf8kfhcnval78 *)((uint8_t *)&F.l7)), t42);
                                if (!t43) {
                                    goto gm_lb6;
                                }
                            }
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
gm_lb6:;
                    }
gm_lb5:;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)0ULL));
                    if (!t45) {
                        goto gm_lb7;
                    }
                    uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l9 = t46;
                    {
                        memmove(((uint8_t *)&F.l10), ((((uint8_t *)t31) + 16) + 16), 48);
                    }
                    {
                        void * t47 = gm_l0;
                        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 16));
                        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 16) + 8));
                        uint32_t t50 = gm_l9;
                        if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srcljn8aau5qd4v, 278, 26);
                        void * t51 = gm_l0;
                        gm_tm7ecnors0fq6 t52;
                        gm_f_sym_of_q0v11rf((void *)&t52, t51, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)));
                        GM_ST(gm_tm7ecnors0fq6, (((uint8_t *)t48) + (uintptr_t)t50 * 32), t52);
                    }
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t54 = (uint8_t)(t53 == ((uint8_t)1ULL));
                    if (!t54) {
                        goto gm_lb8;
                    }
                    uint32_t t55 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l11 = t55;
                    {
                        memmove(((uint8_t *)&F.l12), ((((uint8_t *)t31) + 16) + 8), 56);
                    }
                    {
                        void * t56 = gm_l0;
                        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 16));
                        uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t56) + 16) + 8));
                        uint32_t t59 = gm_l11;
                        if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_srcljn8aau5qd4v, 279, 26);
                        void * t60 = gm_l0;
                        void * t61 = (void *)((uint8_t *)&F.l12);
                        void * t62 = gm_l0;
                        void * t63 = GM_LD(void *, (((uint8_t *)t62) + 8));
                        void * t64 = GM_LD(void *, (((uint8_t *)t63) + 24));
                        uint64_t t65 = GM_LD(uint64_t, ((((uint8_t *)t63) + 24) + 8));
                        uint32_t t66 = gm_l11;
                        if ((uintptr_t)t66 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t66, t65, gm_srcljn8aau5qd4v, 279, 52);
                        gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t64) + (uintptr_t)t66 * 4));
                        gm_tm7ecnors0fq6 t68;
                        gm_f_load_sym_cf03dbc((void *)&t68, t60, t61, GM_CONV(gm_csguankko4lmhd, t67));
                        GM_ST(gm_tm7ecnors0fq6, (((uint8_t *)t57) + (uintptr_t)t59 * 32), t68);
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t70 = (uint8_t)(t69 == ((uint8_t)3ULL));
                    if (!t70) {
                        goto gm_lb9;
                    }
                    uint32_t t71 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l13 = t71;
                    gm_ts6oqppjh0ba3 t72 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t31) + 16) + 4));
                    gm_l14 = t72;
                    {
                        memmove(((uint8_t *)&F.l15), ((((uint8_t *)t31) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l16), ((((uint8_t *)t31) + 16) + 64), 48);
                    }
                    {
                        void * t73 = gm_l0;
                        void * t74 = gm_l0;
                        void * t75 = GM_LD(void *, (((uint8_t *)t74) + 8));
                        gm_t88rcucg1b7uk t76 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t75, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l15))));
                        uint8_t t77 = gm_f_is_unsigned_12b42v0(t73, GM_CONV(gm_csguankko4lmhd, t76));
                        if (t77) {
                            {
                                void * t78 = gm_l0;
                                gm_t7b7esi3n9r90 t79 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l15));
                                gm_f_sym_of_q0v11rf((void *)&gm_l17, t78, &t79);
                            }
                            {
                                void * t80 = gm_l0;
                                gm_t7b7esi3n9r90 t81 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l16));
                                gm_f_sym_of_q0v11rf((void *)&gm_l18, t80, &t81);
                            }
                            {
                                {
                                    {
                                        gm_tm7ecnors0fq6 t82 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l17));
                                        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&t82) + 0));
                                        uint8_t t84 = (uint8_t)(!(t83 == ((uint8_t)0ULL)));
                                        if (!t84) {
                                            goto gm_lb11;
                                        }
                                    }
                                    {
                                        gm_tm7ecnors0fq6 t85 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l18));
                                        uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&t85) + 0));
                                        uint8_t t87 = (uint8_t)(!(t86 == ((uint8_t)0ULL)));
                                        if (!t87) {
                                            goto gm_lb11;
                                        }
                                    }
                                    {
                                        {
                                            {
                                                gm_ts6oqppjh0ba3 t88 = gm_l14;
                                                gm_tm7ecnors0fq6 t89 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l17));
                                                gm_tm7ecnors0fq6 t90 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l18));
                                                gm_f_comparison_c2aetd2((void *)&gm_l45, t88, &t89, &t90);
                                            }
                                            uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l45))[72] != 0);
                                            if (!t91) {
                                                goto gm_lb13;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l19), ((uint8_t *)&gm_l45), 72);
                                            }
                                            {
                                                void * t92 = gm_l0;
                                                void * t93 = (void *)(((uint8_t *)t92) + 32);
                                                uint32_t t94 = gm_l13;
                                                gm_tv1gaqputuep6 t95 = GM_LD(gm_tv1gaqputuep6, ((uint8_t *)&F.l19));
                                                gm_t2q86r30n2ngm t96;
                                                GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                                                GM_ST(uint32_t, ((uint8_t *)&t96 + 0), t94);
                                                GM_ST(gm_tv1gaqputuep6, ((uint8_t *)&t96 + 8), t95);
                                                gm_b0_1 t97 = gm_f_push_rcevpkn_s3ehn79((void *)NULL, cx, NULL, t93, &t96);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb12;
                                        }
gm_lb13:;
                                    }
gm_lb12:;
                                    goto gm_lb10;
                                }
gm_lb11:;
                            }
gm_lb10:;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t99 = (uint8_t)(t98 == ((uint8_t)25ULL));
                    if (!t99) {
                        goto gm_lb14;
                    }
                    {
                        memmove(((uint8_t *)&F.l20), (((uint8_t *)t31) + 16), 56);
                    }
                    {
                        memmove(((uint8_t *)&F.l21), ((((uint8_t *)t31) + 16) + 64), 48);
                    }
                    {
                        {
                            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&F.l20) + 0));
                            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)0ULL));
                            if (!t101) {
                                goto gm_lb16;
                            }
                            uint32_t t102 = GM_LD(uint32_t, (((uint8_t *)&F.l20) + 8));
                            gm_l22 = t102;
                            {
                                void * t103 = gm_l0;
                                uint32_t t104 = gm_l22;
                                void * t105 = gm_l0;
                                gm_tm7ecnors0fq6 t106;
                                gm_f_sym_of_q0v11rf((void *)&t106, t105, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l21)));
                                uint64_t t107 = GM_LD(uint64_t, ((((uint8_t *)&F.l20) + 40) + 8));
                                uint8_t t108 = ((t107 == ((uint64_t)0ULL)));
                                gm_b0_1 t109 = gm_f_stored_9gdkkdh_s3ehn79((void *)NULL, cx, NULL, t103, t104, &t106, t108);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                    }
gm_lb15:;
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)31ULL));
                    if (!t111) {
                        goto gm_lb17;
                    }
                    {
                        memmove(((uint8_t *)&F.l23), (((uint8_t *)t31) + 16), 48);
                    }
                    uint8_t t112 = GM_LD(uint8_t, ((((uint8_t *)t31) + 16) + 48));
                    gm_l24 = t112;
                    {
                        void * t113 = gm_l0;
                        uint8_t t114 = gm_l24;
                        gm_b0_1 t115 = gm_f_learn_bg3djpd_s3ehn79((void *)NULL, cx, NULL, t113, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l23)), t114);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb17:;
                {
                    uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t117 = (uint8_t)(t116 == ((uint8_t)29ULL));
                    if (!t117) {
                        goto gm_lb18;
                    }
                    {
                        memmove(((uint8_t *)&F.l25), (((uint8_t *)t31) + 16), 48);
                    }
                    gm_b16_8 t118 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 48));
                    gm_l26 = t118;
                    gm_b16_8 t119 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 64));
                    gm_l27 = t119;
                    {
                        void * t120 = gm_l0;
                        gm_b16_8 t121 = gm_l26;
                        gm_t7b7esi3n9r90 t122 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l25));
                        gm_tf8kfhcnval78 t123;
                        GM_ST(uint8_t, (uint8_t *)&t123 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t123 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t123 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t123 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t123), t122);
                        ((uint8_t *)&t123)[48] = 1;
                        gm_b16_8 t124 = gm_f_nested_j61tpae_s3ehn79((void *)NULL, cx, NULL, t120, t121, &t123, ((uint8_t)1));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l28 = t124;
                    }
                    {
                        void * t125 = gm_l0;
                        gm_b16_8 t126 = gm_l27;
                        gm_t7b7esi3n9r90 t127 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l25));
                        gm_tf8kfhcnval78 t128;
                        GM_ST(uint8_t, (uint8_t *)&t128 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t128 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t128 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t128 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t128), t127);
                        ((uint8_t *)&t128)[48] = 1;
                        gm_b16_8 t129 = gm_f_nested_j61tpae_s3ehn79((void *)NULL, cx, NULL, t125, t126, &t128, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l29 = t129;
                    }
                    {
                        void * t130 = gm_l1;
                        gm_b16_8 t131 = gm_l28;
                        gm_b16_8 t132 = gm_l29;
                        gm_t7b7esi3n9r90 t133 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l25));
                        gm_t1s3s9ds8udn4 t134;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t134 + 0), t133);
                        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 48), t131);
                        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 64), t132);
                        gm_t9i5p4vfocfbn t135;
                        memset(&t135, 0, sizeof t135);
                        GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)29ULL));
                        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t135 + 16), t134);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t130), t135);
                    }
                    {
                        {
                            gm_b16_8 t136 = gm_l28;
                            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&t136));
                            uint8_t t138 = gm_f_leaves_2uhc28a(t137);
                            if (!t138) {
                                goto gm_lb20;
                            }
                            gm_b16_8 t139 = gm_l29;
                            gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&t139));
                            uint8_t t141 = gm_f_leaves_2uhc28a(t140);
                            uint8_t t142 = (uint8_t)!t141;
                            if (!t142) {
                                goto gm_lb20;
                            }
                            void * t143 = gm_l0;
                            gm_b0_1 t144 = gm_f_learn_bg3djpd_s3ehn79((void *)NULL, cx, NULL, t143, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l25)), ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                    }
gm_lb19:;
                    {
                        {
                            gm_b16_8 t145 = gm_l29;
                            gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&t145));
                            uint8_t t147 = gm_f_leaves_2uhc28a(t146);
                            if (!t147) {
                                goto gm_lb22;
                            }
                            gm_b16_8 t148 = gm_l28;
                            gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&t148));
                            uint8_t t150 = gm_f_leaves_2uhc28a(t149);
                            uint8_t t151 = (uint8_t)!t150;
                            if (!t151) {
                                goto gm_lb22;
                            }
                            void * t152 = gm_l0;
                            gm_b0_1 t153 = gm_f_learn_bg3djpd_s3ehn79((void *)NULL, cx, NULL, t152, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l25)), ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb21;
                        }
gm_lb22:;
                    }
gm_lb21:;
                    goto gm_lb1;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t155 = (uint8_t)(t154 == ((uint8_t)27ULL));
                    if (!t155) {
                        goto gm_lb23;
                    }
                    uint32_t t156 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l30 = t156;
                    gm_b16_8 t157 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l31 = t157;
                    {
                        void * t158 = gm_l1;
                        uint32_t t159 = gm_l30;
                        void * t160 = gm_l0;
                        gm_b16_8 t161 = gm_l31;
                        gm_tf8kfhcnval78 t162;
                        memset(&t162, 0, sizeof t162);
                        gm_b16_8 t163 = gm_f_nested_j61tpae_s3ehn79((void *)NULL, cx, NULL, t160, t161, &t162, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t164;
                        GM_ST(uint32_t, (uint8_t *)&t164 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t164 + 0), t159);
                        GM_ST(gm_b16_8, ((uint8_t *)&t164 + 8), t163);
                        gm_t9i5p4vfocfbn t165;
                        memset(&t165, 0, sizeof t165);
                        GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)27ULL));
                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t165 + 16), t164);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t158), t165);
                    }
                    goto gm_lb1;
                }
gm_lb23:;
                {
                    uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t167 = (uint8_t)(t166 == ((uint8_t)28ULL));
                    if (!t167) {
                        goto gm_lb24;
                    }
                    uint32_t t168 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l32 = t168;
                    gm_b16_8 t169 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l33 = t169;
                    void * t170 = gm_l0;
                    uint64_t t171 = GM_LD(uint64_t, ((((uint8_t *)t170) + 144) + 8));
                    gm_l34 = t171;
                    void * t172 = gm_l0;
                    gm_b16_8 t173 = gm_l33;
                    gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&t173));
                    uint8_t t175 = gm_f_note_stores_ijl61ps_s3ehn79((void *)NULL, cx, NULL, t172, t174);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t175) {
                        void * t176 = gm_l0;
                        gm_f_havoc_all_psqvvsq(t176);
                    }
                    {
                        void * t177 = gm_l1;
                        uint32_t t178 = gm_l32;
                        void * t179 = gm_l0;
                        gm_b16_8 t180 = gm_l33;
                        gm_tf8kfhcnval78 t181;
                        memset(&t181, 0, sizeof t181);
                        gm_b16_8 t182 = gm_f_nested_j61tpae_s3ehn79((void *)NULL, cx, NULL, t179, t180, &t181, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t183;
                        GM_ST(uint32_t, (uint8_t *)&t183 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t183 + 0), t178);
                        GM_ST(gm_b16_8, ((uint8_t *)&t183 + 8), t182);
                        gm_t9i5p4vfocfbn t184;
                        memset(&t184, 0, sizeof t184);
                        GM_ST(uint8_t, ((uint8_t *)&t184 + 0), ((uint8_t)28ULL));
                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t184 + 16), t183);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t177), t184);
                    }
                    void * t185 = gm_l0;
                    uint64_t t186 = gm_l34;
                    gm_f_forget_since_3v2e6hi(t185, t186);
                    goto gm_lb1;
                }
gm_lb24:;
                {
                    uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t188 = (uint8_t)(t187 == ((uint8_t)36ULL));
                    if (!t188) {
                        goto gm_lb25;
                    }
                    gm_b16_8 t189 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 16));
                    gm_l35 = t189;
                    {
                        void * t190 = gm_l1;
                        void * t191 = gm_l0;
                        gm_b16_8 t192 = gm_l35;
                        gm_tf8kfhcnval78 t193;
                        memset(&t193, 0, sizeof t193);
                        gm_b16_8 t194 = gm_f_nested_j61tpae_s3ehn79((void *)NULL, cx, NULL, t191, t192, &t193, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t9i5p4vfocfbn t195;
                        memset(&t195, 0, sizeof t195);
                        GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)36ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t195 + 16), t194);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t190), t195);
                    }
                    goto gm_lb1;
                }
gm_lb25:;
                {
                    uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t197 = (uint8_t)(t196 == ((uint8_t)37ULL));
                    if (!t197) {
                        goto gm_lb26;
                    }
                    uint32_t t198 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l36 = t198;
                    uint32_t t199 = GM_LD(uint32_t, ((((uint8_t *)t31) + 16) + 4));
                    gm_l37 = t199;
                    gm_b16_8 t200 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l38 = t200;
                    {
                        memmove(((uint8_t *)&F.l39), ((((uint8_t *)t31) + 16) + 32), 64);
                    }
                    gm_b16_8 t201 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 96));
                    gm_l40 = t201;
                    void * t202 = gm_l0;
                    uint64_t t203 = GM_LD(uint64_t, ((((uint8_t *)t202) + 144) + 8));
                    gm_l41 = t203;
                    {
                        void * t204 = gm_l0;
                        gm_b16_8 t205 = gm_l38;
                        gm_tf8kfhcnval78 t206;
                        memset(&t206, 0, sizeof t206);
                        gm_b16_8 t207 = gm_f_nested_j61tpae_s3ehn79((void *)NULL, cx, NULL, t204, t205, &t206, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l42 = t207;
                    }
                    {
                        void * t208 = gm_l0;
                        gm_b16_8 t209 = gm_l40;
                        gm_tf8kfhcnval78 t210;
                        memset(&t210, 0, sizeof t210);
                        gm_b16_8 t211 = gm_f_nested_j61tpae_s3ehn79((void *)NULL, cx, NULL, t208, t209, &t210, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l43 = t211;
                    }
                    {
                        void * t212 = gm_l1;
                        uint32_t t213 = gm_l36;
                        uint32_t t214 = gm_l37;
                        gm_b16_8 t215 = gm_l42;
                        gm_b16_8 t216 = gm_l43;
                        gm_tf8kfhcnval78 t217 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l39));
                        gm_tvdggnhat0k99 t218;
                        GM_ST(uint64_t, (uint8_t *)&t218 + 24, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t218 + 0), t213);
                        GM_ST(uint32_t, ((uint8_t *)&t218 + 4), t214);
                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 8), t215);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t218 + 32), t217);
                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 96), t216);
                        gm_t9i5p4vfocfbn t219;
                        memset(&t219, 0, sizeof t219);
                        GM_ST(uint8_t, ((uint8_t *)&t219 + 0), ((uint8_t)37ULL));
                        GM_ST(gm_tvdggnhat0k99, ((uint8_t *)&t219 + 16), t218);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t212), t219);
                    }
                    void * t220 = gm_l0;
                    uint64_t t221 = gm_l41;
                    gm_f_forget_since_3v2e6hi(t220, t221);
                    goto gm_lb1;
                }
gm_lb26:;
            }
            {
                {
                    uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t223 = (uint8_t)(t222 == ((uint8_t)33ULL));
                    if (!t223) {
                        goto gm_lb27;
                    }
                    gm_b16_8 t224 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l44 = t224;
                    void * t225 = gm_l0;
                    gm_b16_8 t226 = gm_l44;
                    gm_b16_8 t227 = GM_LD(gm_b16_8, ((uint8_t *)&t226));
                    uint8_t t228 = gm_f_note_stores_ijl61ps_s3ehn79((void *)NULL, cx, NULL, t225, t227);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t228) {
                        void * t229 = gm_l0;
                        gm_f_havoc_all_psqvvsq(t229);
                    }
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t231 = (uint8_t)(t230 == ((uint8_t)45ULL));
                    if (!t231) {
                        goto gm_lb28;
                    }
                    void * t232 = gm_l0;
                    gm_f_havoc_all_psqvvsq(t232);
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    goto gm_lb1;
                }
gm_lb29:;
                gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 273, 5);
            }
        }
gm_lb1:;
    }
    {
        F.ret = ((uint8_t)1);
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
__attribute__((aligned(4))) uint8_t gm_f_step_6i5283s_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_step_6i5283s F;
    void * gm_l0; /* e */
    void * gm_l1; /* inst */
    uint8_t gm_l8; /* inclusive */
    uint32_t gm_l9; /* d */
    uint32_t gm_l11; /* d */
    uint32_t gm_l13; /* d */
    gm_ts6oqppjh0ba3 gm_l14; /* op */
    gm_tm7ecnors0fq6 gm_l17; /* x */
    gm_tm7ecnors0fq6 gm_l18; /* y */
    uint32_t gm_l22; /* l */
    uint8_t gm_l24; /* negated */
    gm_b16_8 gm_l26; /* then */
    gm_b16_8 gm_l27; /* else_ */
    gm_b16_8 gm_l28; /* a */
    gm_b16_8 gm_l29; /* b */
    uint32_t gm_l30; /* l */
    gm_b16_8 gm_l31; /* body */
    uint32_t gm_l32; /* l */
    gm_b16_8 gm_l33; /* body */
    uint64_t gm_l34; /* log */
    gm_b16_8 gm_l35; /* body */
    uint32_t gm_l36; /* l */
    uint32_t gm_l37; /* tl */
    gm_b16_8 gm_l38; /* install */
    gm_b16_8 gm_l40; /* body */
    uint64_t gm_l41; /* log */
    gm_b16_8 gm_l42; /* a */
    gm_b16_8 gm_l43; /* b */
    gm_b16_8 gm_l44; /* body */
    GM_STACK_CHECK(&F, 3987u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tjdjicdhiqk6f gm_l45;
    {
        void * t31 = gm_l1;
        {
            {
                {
                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)26ULL));
                    if (!t33) {
                        goto gm_lb2;
                    }
                    memmove(((uint8_t *)&F.l2), (((uint8_t *)t31) + 16), 192);
                    {
                        {
                            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                            if (!t35) {
                                goto gm_lb4;
                            }
                            {
                                memmove(((uint8_t *)&F.l3), (((uint8_t *)&F.l2) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l4), ((((uint8_t *)&F.l2) + 16) + 48), 48);
                            }
                            {
                                void * t36 = gm_l0;
                                uint8_t t37 = gm_f_proven_vei0gi0(t36, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)), &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l4)));
                                if (!t37) {
                                    goto gm_lb4;
                                }
                            }
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    {
                        {
                            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                            if (!t39) {
                                goto gm_lb6;
                            }
                            {
                                memmove(((uint8_t *)&F.l5), (((uint8_t *)&F.l2) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l6), ((((uint8_t *)&F.l2) + 16) + 48), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l7), ((((uint8_t *)&F.l2) + 16) + 96), 64);
                            }
                            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)&F.l2) + 16) + 160));
                            gm_l8 = t40;
                            {
                                void * t41 = gm_l0;
                                uint8_t t42 = gm_l8;
                                uint8_t t43 = gm_f_range_proven_61q0qtr(t41, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l5)), &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l6)), &(*(gm_tf8kfhcnval78 *)((uint8_t *)&F.l7)), t42);
                                if (!t43) {
                                    goto gm_lb6;
                                }
                            }
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
gm_lb6:;
                    }
gm_lb5:;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)0ULL));
                    if (!t45) {
                        goto gm_lb7;
                    }
                    uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l9 = t46;
                    {
                        memmove(((uint8_t *)&F.l10), ((((uint8_t *)t31) + 16) + 16), 48);
                    }
                    {
                        void * t47 = gm_l0;
                        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 16));
                        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 16) + 8));
                        uint32_t t50 = gm_l9;
                        if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srcljn8aau5qd4v, 278, 26);
                        void * t51 = gm_l0;
                        gm_tm7ecnors0fq6 t52;
                        gm_f_sym_of_q0v11rf((void *)&t52, t51, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)));
                        GM_ST(gm_tm7ecnors0fq6, (((uint8_t *)t48) + (uintptr_t)t50 * 32), t52);
                    }
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t54 = (uint8_t)(t53 == ((uint8_t)1ULL));
                    if (!t54) {
                        goto gm_lb8;
                    }
                    uint32_t t55 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l11 = t55;
                    {
                        memmove(((uint8_t *)&F.l12), ((((uint8_t *)t31) + 16) + 8), 56);
                    }
                    {
                        void * t56 = gm_l0;
                        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 16));
                        uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t56) + 16) + 8));
                        uint32_t t59 = gm_l11;
                        if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_srcljn8aau5qd4v, 279, 26);
                        void * t60 = gm_l0;
                        void * t61 = (void *)((uint8_t *)&F.l12);
                        void * t62 = gm_l0;
                        void * t63 = GM_LD(void *, (((uint8_t *)t62) + 8));
                        void * t64 = GM_LD(void *, (((uint8_t *)t63) + 24));
                        uint64_t t65 = GM_LD(uint64_t, ((((uint8_t *)t63) + 24) + 8));
                        uint32_t t66 = gm_l11;
                        if ((uintptr_t)t66 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t66, t65, gm_srcljn8aau5qd4v, 279, 52);
                        gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t64) + (uintptr_t)t66 * 4));
                        gm_tm7ecnors0fq6 t68;
                        gm_f_load_sym_cf03dbc((void *)&t68, t60, t61, GM_CONV(gm_csguankko4lmhd, t67));
                        GM_ST(gm_tm7ecnors0fq6, (((uint8_t *)t57) + (uintptr_t)t59 * 32), t68);
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t70 = (uint8_t)(t69 == ((uint8_t)3ULL));
                    if (!t70) {
                        goto gm_lb9;
                    }
                    uint32_t t71 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l13 = t71;
                    gm_ts6oqppjh0ba3 t72 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t31) + 16) + 4));
                    gm_l14 = t72;
                    {
                        memmove(((uint8_t *)&F.l15), ((((uint8_t *)t31) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l16), ((((uint8_t *)t31) + 16) + 64), 48);
                    }
                    {
                        void * t73 = gm_l0;
                        void * t74 = gm_l0;
                        void * t75 = GM_LD(void *, (((uint8_t *)t74) + 8));
                        gm_t88rcucg1b7uk t76 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t75, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l15))));
                        uint8_t t77 = gm_f_is_unsigned_12b42v0(t73, GM_CONV(gm_csguankko4lmhd, t76));
                        if (t77) {
                            {
                                void * t78 = gm_l0;
                                gm_t7b7esi3n9r90 t79 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l15));
                                gm_f_sym_of_q0v11rf((void *)&gm_l17, t78, &t79);
                            }
                            {
                                void * t80 = gm_l0;
                                gm_t7b7esi3n9r90 t81 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l16));
                                gm_f_sym_of_q0v11rf((void *)&gm_l18, t80, &t81);
                            }
                            {
                                {
                                    {
                                        gm_tm7ecnors0fq6 t82 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l17));
                                        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&t82) + 0));
                                        uint8_t t84 = (uint8_t)(!(t83 == ((uint8_t)0ULL)));
                                        if (!t84) {
                                            goto gm_lb11;
                                        }
                                    }
                                    {
                                        gm_tm7ecnors0fq6 t85 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l18));
                                        uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&t85) + 0));
                                        uint8_t t87 = (uint8_t)(!(t86 == ((uint8_t)0ULL)));
                                        if (!t87) {
                                            goto gm_lb11;
                                        }
                                    }
                                    {
                                        {
                                            {
                                                gm_ts6oqppjh0ba3 t88 = gm_l14;
                                                gm_tm7ecnors0fq6 t89 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l17));
                                                gm_tm7ecnors0fq6 t90 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l18));
                                                gm_f_comparison_c2aetd2((void *)&gm_l45, t88, &t89, &t90);
                                            }
                                            uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l45))[72] != 0);
                                            if (!t91) {
                                                goto gm_lb13;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l19), ((uint8_t *)&gm_l45), 72);
                                            }
                                            {
                                                void * t92 = gm_l0;
                                                void * t93 = (void *)(((uint8_t *)t92) + 32);
                                                uint32_t t94 = gm_l13;
                                                gm_tv1gaqputuep6 t95 = GM_LD(gm_tv1gaqputuep6, ((uint8_t *)&F.l19));
                                                gm_t2q86r30n2ngm t96;
                                                GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                                                GM_ST(uint32_t, ((uint8_t *)&t96 + 0), t94);
                                                GM_ST(gm_tv1gaqputuep6, ((uint8_t *)&t96 + 8), t95);
                                                gm_b0_1 t97 = gm_f_push_rcevpkn_s8bq5vr((void *)NULL, cx, NULL, t93, &t96);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb12;
                                        }
gm_lb13:;
                                    }
gm_lb12:;
                                    goto gm_lb10;
                                }
gm_lb11:;
                            }
gm_lb10:;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t99 = (uint8_t)(t98 == ((uint8_t)25ULL));
                    if (!t99) {
                        goto gm_lb14;
                    }
                    {
                        memmove(((uint8_t *)&F.l20), (((uint8_t *)t31) + 16), 56);
                    }
                    {
                        memmove(((uint8_t *)&F.l21), ((((uint8_t *)t31) + 16) + 64), 48);
                    }
                    {
                        {
                            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&F.l20) + 0));
                            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)0ULL));
                            if (!t101) {
                                goto gm_lb16;
                            }
                            uint32_t t102 = GM_LD(uint32_t, (((uint8_t *)&F.l20) + 8));
                            gm_l22 = t102;
                            {
                                void * t103 = gm_l0;
                                uint32_t t104 = gm_l22;
                                void * t105 = gm_l0;
                                gm_tm7ecnors0fq6 t106;
                                gm_f_sym_of_q0v11rf((void *)&t106, t105, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l21)));
                                uint64_t t107 = GM_LD(uint64_t, ((((uint8_t *)&F.l20) + 40) + 8));
                                uint8_t t108 = ((t107 == ((uint64_t)0ULL)));
                                gm_b0_1 t109 = gm_f_stored_9gdkkdh_s8bq5vr((void *)NULL, cx, NULL, t103, t104, &t106, t108);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                    }
gm_lb15:;
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)31ULL));
                    if (!t111) {
                        goto gm_lb17;
                    }
                    {
                        memmove(((uint8_t *)&F.l23), (((uint8_t *)t31) + 16), 48);
                    }
                    uint8_t t112 = GM_LD(uint8_t, ((((uint8_t *)t31) + 16) + 48));
                    gm_l24 = t112;
                    {
                        void * t113 = gm_l0;
                        uint8_t t114 = gm_l24;
                        gm_b0_1 t115 = gm_f_learn_bg3djpd_s8bq5vr((void *)NULL, cx, NULL, t113, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l23)), t114);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb17:;
                {
                    uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t117 = (uint8_t)(t116 == ((uint8_t)29ULL));
                    if (!t117) {
                        goto gm_lb18;
                    }
                    {
                        memmove(((uint8_t *)&F.l25), (((uint8_t *)t31) + 16), 48);
                    }
                    gm_b16_8 t118 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 48));
                    gm_l26 = t118;
                    gm_b16_8 t119 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 64));
                    gm_l27 = t119;
                    {
                        void * t120 = gm_l0;
                        gm_b16_8 t121 = gm_l26;
                        gm_t7b7esi3n9r90 t122 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l25));
                        gm_tf8kfhcnval78 t123;
                        GM_ST(uint8_t, (uint8_t *)&t123 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t123 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t123 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t123 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t123), t122);
                        ((uint8_t *)&t123)[48] = 1;
                        gm_b16_8 t124 = gm_f_nested_j61tpae_s8bq5vr((void *)NULL, cx, NULL, t120, t121, &t123, ((uint8_t)1));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l28 = t124;
                    }
                    {
                        void * t125 = gm_l0;
                        gm_b16_8 t126 = gm_l27;
                        gm_t7b7esi3n9r90 t127 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l25));
                        gm_tf8kfhcnval78 t128;
                        GM_ST(uint8_t, (uint8_t *)&t128 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t128 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t128 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t128 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t128), t127);
                        ((uint8_t *)&t128)[48] = 1;
                        gm_b16_8 t129 = gm_f_nested_j61tpae_s8bq5vr((void *)NULL, cx, NULL, t125, t126, &t128, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l29 = t129;
                    }
                    {
                        void * t130 = gm_l1;
                        gm_b16_8 t131 = gm_l28;
                        gm_b16_8 t132 = gm_l29;
                        gm_t7b7esi3n9r90 t133 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l25));
                        gm_t1s3s9ds8udn4 t134;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t134 + 0), t133);
                        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 48), t131);
                        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 64), t132);
                        gm_t9i5p4vfocfbn t135;
                        memset(&t135, 0, sizeof t135);
                        GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)29ULL));
                        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t135 + 16), t134);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t130), t135);
                    }
                    {
                        {
                            gm_b16_8 t136 = gm_l28;
                            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&t136));
                            uint8_t t138 = gm_f_leaves_2uhc28a(t137);
                            if (!t138) {
                                goto gm_lb20;
                            }
                            gm_b16_8 t139 = gm_l29;
                            gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&t139));
                            uint8_t t141 = gm_f_leaves_2uhc28a(t140);
                            uint8_t t142 = (uint8_t)!t141;
                            if (!t142) {
                                goto gm_lb20;
                            }
                            void * t143 = gm_l0;
                            gm_b0_1 t144 = gm_f_learn_bg3djpd_s8bq5vr((void *)NULL, cx, NULL, t143, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l25)), ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                    }
gm_lb19:;
                    {
                        {
                            gm_b16_8 t145 = gm_l29;
                            gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&t145));
                            uint8_t t147 = gm_f_leaves_2uhc28a(t146);
                            if (!t147) {
                                goto gm_lb22;
                            }
                            gm_b16_8 t148 = gm_l28;
                            gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&t148));
                            uint8_t t150 = gm_f_leaves_2uhc28a(t149);
                            uint8_t t151 = (uint8_t)!t150;
                            if (!t151) {
                                goto gm_lb22;
                            }
                            void * t152 = gm_l0;
                            gm_b0_1 t153 = gm_f_learn_bg3djpd_s8bq5vr((void *)NULL, cx, NULL, t152, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l25)), ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb21;
                        }
gm_lb22:;
                    }
gm_lb21:;
                    goto gm_lb1;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t155 = (uint8_t)(t154 == ((uint8_t)27ULL));
                    if (!t155) {
                        goto gm_lb23;
                    }
                    uint32_t t156 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l30 = t156;
                    gm_b16_8 t157 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l31 = t157;
                    {
                        void * t158 = gm_l1;
                        uint32_t t159 = gm_l30;
                        void * t160 = gm_l0;
                        gm_b16_8 t161 = gm_l31;
                        gm_tf8kfhcnval78 t162;
                        memset(&t162, 0, sizeof t162);
                        gm_b16_8 t163 = gm_f_nested_j61tpae_s8bq5vr((void *)NULL, cx, NULL, t160, t161, &t162, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t164;
                        GM_ST(uint32_t, (uint8_t *)&t164 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t164 + 0), t159);
                        GM_ST(gm_b16_8, ((uint8_t *)&t164 + 8), t163);
                        gm_t9i5p4vfocfbn t165;
                        memset(&t165, 0, sizeof t165);
                        GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)27ULL));
                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t165 + 16), t164);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t158), t165);
                    }
                    goto gm_lb1;
                }
gm_lb23:;
                {
                    uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t167 = (uint8_t)(t166 == ((uint8_t)28ULL));
                    if (!t167) {
                        goto gm_lb24;
                    }
                    uint32_t t168 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l32 = t168;
                    gm_b16_8 t169 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l33 = t169;
                    void * t170 = gm_l0;
                    uint64_t t171 = GM_LD(uint64_t, ((((uint8_t *)t170) + 144) + 8));
                    gm_l34 = t171;
                    void * t172 = gm_l0;
                    gm_b16_8 t173 = gm_l33;
                    gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&t173));
                    uint8_t t175 = gm_f_note_stores_ijl61ps_s8bq5vr((void *)NULL, cx, NULL, t172, t174);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t175) {
                        void * t176 = gm_l0;
                        gm_f_havoc_all_psqvvsq(t176);
                    }
                    {
                        void * t177 = gm_l1;
                        uint32_t t178 = gm_l32;
                        void * t179 = gm_l0;
                        gm_b16_8 t180 = gm_l33;
                        gm_tf8kfhcnval78 t181;
                        memset(&t181, 0, sizeof t181);
                        gm_b16_8 t182 = gm_f_nested_j61tpae_s8bq5vr((void *)NULL, cx, NULL, t179, t180, &t181, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t183;
                        GM_ST(uint32_t, (uint8_t *)&t183 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t183 + 0), t178);
                        GM_ST(gm_b16_8, ((uint8_t *)&t183 + 8), t182);
                        gm_t9i5p4vfocfbn t184;
                        memset(&t184, 0, sizeof t184);
                        GM_ST(uint8_t, ((uint8_t *)&t184 + 0), ((uint8_t)28ULL));
                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t184 + 16), t183);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t177), t184);
                    }
                    void * t185 = gm_l0;
                    uint64_t t186 = gm_l34;
                    gm_f_forget_since_3v2e6hi(t185, t186);
                    goto gm_lb1;
                }
gm_lb24:;
                {
                    uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t188 = (uint8_t)(t187 == ((uint8_t)36ULL));
                    if (!t188) {
                        goto gm_lb25;
                    }
                    gm_b16_8 t189 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 16));
                    gm_l35 = t189;
                    {
                        void * t190 = gm_l1;
                        void * t191 = gm_l0;
                        gm_b16_8 t192 = gm_l35;
                        gm_tf8kfhcnval78 t193;
                        memset(&t193, 0, sizeof t193);
                        gm_b16_8 t194 = gm_f_nested_j61tpae_s8bq5vr((void *)NULL, cx, NULL, t191, t192, &t193, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t9i5p4vfocfbn t195;
                        memset(&t195, 0, sizeof t195);
                        GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)36ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t195 + 16), t194);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t190), t195);
                    }
                    goto gm_lb1;
                }
gm_lb25:;
                {
                    uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t197 = (uint8_t)(t196 == ((uint8_t)37ULL));
                    if (!t197) {
                        goto gm_lb26;
                    }
                    uint32_t t198 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l36 = t198;
                    uint32_t t199 = GM_LD(uint32_t, ((((uint8_t *)t31) + 16) + 4));
                    gm_l37 = t199;
                    gm_b16_8 t200 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l38 = t200;
                    {
                        memmove(((uint8_t *)&F.l39), ((((uint8_t *)t31) + 16) + 32), 64);
                    }
                    gm_b16_8 t201 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 96));
                    gm_l40 = t201;
                    void * t202 = gm_l0;
                    uint64_t t203 = GM_LD(uint64_t, ((((uint8_t *)t202) + 144) + 8));
                    gm_l41 = t203;
                    {
                        void * t204 = gm_l0;
                        gm_b16_8 t205 = gm_l38;
                        gm_tf8kfhcnval78 t206;
                        memset(&t206, 0, sizeof t206);
                        gm_b16_8 t207 = gm_f_nested_j61tpae_s8bq5vr((void *)NULL, cx, NULL, t204, t205, &t206, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l42 = t207;
                    }
                    {
                        void * t208 = gm_l0;
                        gm_b16_8 t209 = gm_l40;
                        gm_tf8kfhcnval78 t210;
                        memset(&t210, 0, sizeof t210);
                        gm_b16_8 t211 = gm_f_nested_j61tpae_s8bq5vr((void *)NULL, cx, NULL, t208, t209, &t210, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l43 = t211;
                    }
                    {
                        void * t212 = gm_l1;
                        uint32_t t213 = gm_l36;
                        uint32_t t214 = gm_l37;
                        gm_b16_8 t215 = gm_l42;
                        gm_b16_8 t216 = gm_l43;
                        gm_tf8kfhcnval78 t217 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l39));
                        gm_tvdggnhat0k99 t218;
                        GM_ST(uint64_t, (uint8_t *)&t218 + 24, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t218 + 0), t213);
                        GM_ST(uint32_t, ((uint8_t *)&t218 + 4), t214);
                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 8), t215);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t218 + 32), t217);
                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 96), t216);
                        gm_t9i5p4vfocfbn t219;
                        memset(&t219, 0, sizeof t219);
                        GM_ST(uint8_t, ((uint8_t *)&t219 + 0), ((uint8_t)37ULL));
                        GM_ST(gm_tvdggnhat0k99, ((uint8_t *)&t219 + 16), t218);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t212), t219);
                    }
                    void * t220 = gm_l0;
                    uint64_t t221 = gm_l41;
                    gm_f_forget_since_3v2e6hi(t220, t221);
                    goto gm_lb1;
                }
gm_lb26:;
            }
            {
                {
                    uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t223 = (uint8_t)(t222 == ((uint8_t)33ULL));
                    if (!t223) {
                        goto gm_lb27;
                    }
                    gm_b16_8 t224 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l44 = t224;
                    void * t225 = gm_l0;
                    gm_b16_8 t226 = gm_l44;
                    gm_b16_8 t227 = GM_LD(gm_b16_8, ((uint8_t *)&t226));
                    uint8_t t228 = gm_f_note_stores_ijl61ps_s8bq5vr((void *)NULL, cx, NULL, t225, t227);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t228) {
                        void * t229 = gm_l0;
                        gm_f_havoc_all_psqvvsq(t229);
                    }
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t231 = (uint8_t)(t230 == ((uint8_t)45ULL));
                    if (!t231) {
                        goto gm_lb28;
                    }
                    void * t232 = gm_l0;
                    gm_f_havoc_all_psqvvsq(t232);
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    goto gm_lb1;
                }
gm_lb29:;
                gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 273, 5);
            }
        }
gm_lb1:;
    }
    {
        F.ret = ((uint8_t)1);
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
__attribute__((aligned(4))) uint8_t gm_f_step_6i5283s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_step_6i5283s F;
    void * gm_l0; /* e */
    void * gm_l1; /* inst */
    uint8_t gm_l8; /* inclusive */
    uint32_t gm_l9; /* d */
    uint32_t gm_l11; /* d */
    uint32_t gm_l13; /* d */
    gm_ts6oqppjh0ba3 gm_l14; /* op */
    gm_tm7ecnors0fq6 gm_l17; /* x */
    gm_tm7ecnors0fq6 gm_l18; /* y */
    uint32_t gm_l22; /* l */
    uint8_t gm_l24; /* negated */
    gm_b16_8 gm_l26; /* then */
    gm_b16_8 gm_l27; /* else_ */
    gm_b16_8 gm_l28; /* a */
    gm_b16_8 gm_l29; /* b */
    uint32_t gm_l30; /* l */
    gm_b16_8 gm_l31; /* body */
    uint32_t gm_l32; /* l */
    gm_b16_8 gm_l33; /* body */
    uint64_t gm_l34; /* log */
    gm_b16_8 gm_l35; /* body */
    uint32_t gm_l36; /* l */
    uint32_t gm_l37; /* tl */
    gm_b16_8 gm_l38; /* install */
    gm_b16_8 gm_l40; /* body */
    uint64_t gm_l41; /* log */
    gm_b16_8 gm_l42; /* a */
    gm_b16_8 gm_l43; /* b */
    gm_b16_8 gm_l44; /* body */
    GM_STACK_CHECK(&F, 3987u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tjdjicdhiqk6f gm_l45;
    {
        void * t31 = gm_l1;
        {
            {
                {
                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)26ULL));
                    if (!t33) {
                        goto gm_lb2;
                    }
                    memmove(((uint8_t *)&F.l2), (((uint8_t *)t31) + 16), 192);
                    {
                        {
                            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                            if (!t35) {
                                goto gm_lb4;
                            }
                            {
                                memmove(((uint8_t *)&F.l3), (((uint8_t *)&F.l2) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l4), ((((uint8_t *)&F.l2) + 16) + 48), 48);
                            }
                            {
                                void * t36 = gm_l0;
                                uint8_t t37 = gm_f_proven_vei0gi0(t36, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)), &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l4)));
                                if (!t37) {
                                    goto gm_lb4;
                                }
                            }
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    {
                        {
                            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                            if (!t39) {
                                goto gm_lb6;
                            }
                            {
                                memmove(((uint8_t *)&F.l5), (((uint8_t *)&F.l2) + 16), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l6), ((((uint8_t *)&F.l2) + 16) + 48), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l7), ((((uint8_t *)&F.l2) + 16) + 96), 64);
                            }
                            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)&F.l2) + 16) + 160));
                            gm_l8 = t40;
                            {
                                void * t41 = gm_l0;
                                uint8_t t42 = gm_l8;
                                uint8_t t43 = gm_f_range_proven_61q0qtr(t41, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l5)), &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l6)), &(*(gm_tf8kfhcnval78 *)((uint8_t *)&F.l7)), t42);
                                if (!t43) {
                                    goto gm_lb6;
                                }
                            }
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
gm_lb6:;
                    }
gm_lb5:;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)0ULL));
                    if (!t45) {
                        goto gm_lb7;
                    }
                    uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l9 = t46;
                    {
                        memmove(((uint8_t *)&F.l10), ((((uint8_t *)t31) + 16) + 16), 48);
                    }
                    {
                        void * t47 = gm_l0;
                        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 16));
                        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 16) + 8));
                        uint32_t t50 = gm_l9;
                        if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srcljn8aau5qd4v, 278, 26);
                        void * t51 = gm_l0;
                        gm_tm7ecnors0fq6 t52;
                        gm_f_sym_of_q0v11rf((void *)&t52, t51, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)));
                        GM_ST(gm_tm7ecnors0fq6, (((uint8_t *)t48) + (uintptr_t)t50 * 32), t52);
                    }
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t54 = (uint8_t)(t53 == ((uint8_t)1ULL));
                    if (!t54) {
                        goto gm_lb8;
                    }
                    uint32_t t55 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l11 = t55;
                    {
                        memmove(((uint8_t *)&F.l12), ((((uint8_t *)t31) + 16) + 8), 56);
                    }
                    {
                        void * t56 = gm_l0;
                        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 16));
                        uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t56) + 16) + 8));
                        uint32_t t59 = gm_l11;
                        if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_srcljn8aau5qd4v, 279, 26);
                        void * t60 = gm_l0;
                        void * t61 = (void *)((uint8_t *)&F.l12);
                        void * t62 = gm_l0;
                        void * t63 = GM_LD(void *, (((uint8_t *)t62) + 8));
                        void * t64 = GM_LD(void *, (((uint8_t *)t63) + 24));
                        uint64_t t65 = GM_LD(uint64_t, ((((uint8_t *)t63) + 24) + 8));
                        uint32_t t66 = gm_l11;
                        if ((uintptr_t)t66 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t66, t65, gm_srcljn8aau5qd4v, 279, 52);
                        gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t64) + (uintptr_t)t66 * 4));
                        gm_tm7ecnors0fq6 t68;
                        gm_f_load_sym_cf03dbc((void *)&t68, t60, t61, GM_CONV(gm_csguankko4lmhd, t67));
                        GM_ST(gm_tm7ecnors0fq6, (((uint8_t *)t57) + (uintptr_t)t59 * 32), t68);
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t70 = (uint8_t)(t69 == ((uint8_t)3ULL));
                    if (!t70) {
                        goto gm_lb9;
                    }
                    uint32_t t71 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l13 = t71;
                    gm_ts6oqppjh0ba3 t72 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t31) + 16) + 4));
                    gm_l14 = t72;
                    {
                        memmove(((uint8_t *)&F.l15), ((((uint8_t *)t31) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l16), ((((uint8_t *)t31) + 16) + 64), 48);
                    }
                    {
                        void * t73 = gm_l0;
                        void * t74 = gm_l0;
                        void * t75 = GM_LD(void *, (((uint8_t *)t74) + 8));
                        gm_t88rcucg1b7uk t76 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t75, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l15))));
                        uint8_t t77 = gm_f_is_unsigned_12b42v0(t73, GM_CONV(gm_csguankko4lmhd, t76));
                        if (t77) {
                            {
                                void * t78 = gm_l0;
                                gm_t7b7esi3n9r90 t79 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l15));
                                gm_f_sym_of_q0v11rf((void *)&gm_l17, t78, &t79);
                            }
                            {
                                void * t80 = gm_l0;
                                gm_t7b7esi3n9r90 t81 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l16));
                                gm_f_sym_of_q0v11rf((void *)&gm_l18, t80, &t81);
                            }
                            {
                                {
                                    {
                                        gm_tm7ecnors0fq6 t82 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l17));
                                        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&t82) + 0));
                                        uint8_t t84 = (uint8_t)(!(t83 == ((uint8_t)0ULL)));
                                        if (!t84) {
                                            goto gm_lb11;
                                        }
                                    }
                                    {
                                        gm_tm7ecnors0fq6 t85 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l18));
                                        uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&t85) + 0));
                                        uint8_t t87 = (uint8_t)(!(t86 == ((uint8_t)0ULL)));
                                        if (!t87) {
                                            goto gm_lb11;
                                        }
                                    }
                                    {
                                        {
                                            {
                                                gm_ts6oqppjh0ba3 t88 = gm_l14;
                                                gm_tm7ecnors0fq6 t89 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l17));
                                                gm_tm7ecnors0fq6 t90 = GM_LD(gm_tm7ecnors0fq6, ((uint8_t *)&gm_l18));
                                                gm_f_comparison_c2aetd2((void *)&gm_l45, t88, &t89, &t90);
                                            }
                                            uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l45))[72] != 0);
                                            if (!t91) {
                                                goto gm_lb13;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l19), ((uint8_t *)&gm_l45), 72);
                                            }
                                            {
                                                void * t92 = gm_l0;
                                                void * t93 = (void *)(((uint8_t *)t92) + 32);
                                                uint32_t t94 = gm_l13;
                                                gm_tv1gaqputuep6 t95 = GM_LD(gm_tv1gaqputuep6, ((uint8_t *)&F.l19));
                                                gm_t2q86r30n2ngm t96;
                                                GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                                                GM_ST(uint32_t, ((uint8_t *)&t96 + 0), t94);
                                                GM_ST(gm_tv1gaqputuep6, ((uint8_t *)&t96 + 8), t95);
                                                gm_b0_1 t97 = gm_f_push_rcevpkn_sso7d0d((void *)NULL, cx, NULL, t93, &t96);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb12;
                                        }
gm_lb13:;
                                    }
gm_lb12:;
                                    goto gm_lb10;
                                }
gm_lb11:;
                            }
gm_lb10:;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t99 = (uint8_t)(t98 == ((uint8_t)25ULL));
                    if (!t99) {
                        goto gm_lb14;
                    }
                    {
                        memmove(((uint8_t *)&F.l20), (((uint8_t *)t31) + 16), 56);
                    }
                    {
                        memmove(((uint8_t *)&F.l21), ((((uint8_t *)t31) + 16) + 64), 48);
                    }
                    {
                        {
                            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&F.l20) + 0));
                            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)0ULL));
                            if (!t101) {
                                goto gm_lb16;
                            }
                            uint32_t t102 = GM_LD(uint32_t, (((uint8_t *)&F.l20) + 8));
                            gm_l22 = t102;
                            {
                                void * t103 = gm_l0;
                                uint32_t t104 = gm_l22;
                                void * t105 = gm_l0;
                                gm_tm7ecnors0fq6 t106;
                                gm_f_sym_of_q0v11rf((void *)&t106, t105, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l21)));
                                uint64_t t107 = GM_LD(uint64_t, ((((uint8_t *)&F.l20) + 40) + 8));
                                uint8_t t108 = ((t107 == ((uint64_t)0ULL)));
                                gm_b0_1 t109 = gm_f_stored_9gdkkdh_sso7d0d((void *)NULL, cx, NULL, t103, t104, &t106, t108);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                    }
gm_lb15:;
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)31ULL));
                    if (!t111) {
                        goto gm_lb17;
                    }
                    {
                        memmove(((uint8_t *)&F.l23), (((uint8_t *)t31) + 16), 48);
                    }
                    uint8_t t112 = GM_LD(uint8_t, ((((uint8_t *)t31) + 16) + 48));
                    gm_l24 = t112;
                    {
                        void * t113 = gm_l0;
                        uint8_t t114 = gm_l24;
                        gm_b0_1 t115 = gm_f_learn_bg3djpd_sso7d0d((void *)NULL, cx, NULL, t113, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l23)), t114);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb17:;
                {
                    uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t117 = (uint8_t)(t116 == ((uint8_t)29ULL));
                    if (!t117) {
                        goto gm_lb18;
                    }
                    {
                        memmove(((uint8_t *)&F.l25), (((uint8_t *)t31) + 16), 48);
                    }
                    gm_b16_8 t118 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 48));
                    gm_l26 = t118;
                    gm_b16_8 t119 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 64));
                    gm_l27 = t119;
                    {
                        void * t120 = gm_l0;
                        gm_b16_8 t121 = gm_l26;
                        gm_t7b7esi3n9r90 t122 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l25));
                        gm_tf8kfhcnval78 t123;
                        GM_ST(uint8_t, (uint8_t *)&t123 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t123 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t123 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t123 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t123), t122);
                        ((uint8_t *)&t123)[48] = 1;
                        gm_b16_8 t124 = gm_f_nested_j61tpae_sso7d0d((void *)NULL, cx, NULL, t120, t121, &t123, ((uint8_t)1));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l28 = t124;
                    }
                    {
                        void * t125 = gm_l0;
                        gm_b16_8 t126 = gm_l27;
                        gm_t7b7esi3n9r90 t127 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l25));
                        gm_tf8kfhcnval78 t128;
                        GM_ST(uint8_t, (uint8_t *)&t128 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t128 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t128 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t128 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t128), t127);
                        ((uint8_t *)&t128)[48] = 1;
                        gm_b16_8 t129 = gm_f_nested_j61tpae_sso7d0d((void *)NULL, cx, NULL, t125, t126, &t128, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l29 = t129;
                    }
                    {
                        void * t130 = gm_l1;
                        gm_b16_8 t131 = gm_l28;
                        gm_b16_8 t132 = gm_l29;
                        gm_t7b7esi3n9r90 t133 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l25));
                        gm_t1s3s9ds8udn4 t134;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t134 + 0), t133);
                        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 48), t131);
                        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 64), t132);
                        gm_t9i5p4vfocfbn t135;
                        memset(&t135, 0, sizeof t135);
                        GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)29ULL));
                        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t135 + 16), t134);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t130), t135);
                    }
                    {
                        {
                            gm_b16_8 t136 = gm_l28;
                            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&t136));
                            uint8_t t138 = gm_f_leaves_2uhc28a(t137);
                            if (!t138) {
                                goto gm_lb20;
                            }
                            gm_b16_8 t139 = gm_l29;
                            gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&t139));
                            uint8_t t141 = gm_f_leaves_2uhc28a(t140);
                            uint8_t t142 = (uint8_t)!t141;
                            if (!t142) {
                                goto gm_lb20;
                            }
                            void * t143 = gm_l0;
                            gm_b0_1 t144 = gm_f_learn_bg3djpd_sso7d0d((void *)NULL, cx, NULL, t143, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l25)), ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                    }
gm_lb19:;
                    {
                        {
                            gm_b16_8 t145 = gm_l29;
                            gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&t145));
                            uint8_t t147 = gm_f_leaves_2uhc28a(t146);
                            if (!t147) {
                                goto gm_lb22;
                            }
                            gm_b16_8 t148 = gm_l28;
                            gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&t148));
                            uint8_t t150 = gm_f_leaves_2uhc28a(t149);
                            uint8_t t151 = (uint8_t)!t150;
                            if (!t151) {
                                goto gm_lb22;
                            }
                            void * t152 = gm_l0;
                            gm_b0_1 t153 = gm_f_learn_bg3djpd_sso7d0d((void *)NULL, cx, NULL, t152, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l25)), ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb21;
                        }
gm_lb22:;
                    }
gm_lb21:;
                    goto gm_lb1;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t155 = (uint8_t)(t154 == ((uint8_t)27ULL));
                    if (!t155) {
                        goto gm_lb23;
                    }
                    uint32_t t156 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l30 = t156;
                    gm_b16_8 t157 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l31 = t157;
                    {
                        void * t158 = gm_l1;
                        uint32_t t159 = gm_l30;
                        void * t160 = gm_l0;
                        gm_b16_8 t161 = gm_l31;
                        gm_tf8kfhcnval78 t162;
                        memset(&t162, 0, sizeof t162);
                        gm_b16_8 t163 = gm_f_nested_j61tpae_sso7d0d((void *)NULL, cx, NULL, t160, t161, &t162, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t164;
                        GM_ST(uint32_t, (uint8_t *)&t164 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t164 + 0), t159);
                        GM_ST(gm_b16_8, ((uint8_t *)&t164 + 8), t163);
                        gm_t9i5p4vfocfbn t165;
                        memset(&t165, 0, sizeof t165);
                        GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)27ULL));
                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t165 + 16), t164);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t158), t165);
                    }
                    goto gm_lb1;
                }
gm_lb23:;
                {
                    uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t167 = (uint8_t)(t166 == ((uint8_t)28ULL));
                    if (!t167) {
                        goto gm_lb24;
                    }
                    uint32_t t168 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l32 = t168;
                    gm_b16_8 t169 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l33 = t169;
                    void * t170 = gm_l0;
                    uint64_t t171 = GM_LD(uint64_t, ((((uint8_t *)t170) + 144) + 8));
                    gm_l34 = t171;
                    void * t172 = gm_l0;
                    gm_b16_8 t173 = gm_l33;
                    gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&t173));
                    uint8_t t175 = gm_f_note_stores_ijl61ps_sso7d0d((void *)NULL, cx, NULL, t172, t174);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t175) {
                        void * t176 = gm_l0;
                        gm_f_havoc_all_psqvvsq(t176);
                    }
                    {
                        void * t177 = gm_l1;
                        uint32_t t178 = gm_l32;
                        void * t179 = gm_l0;
                        gm_b16_8 t180 = gm_l33;
                        gm_tf8kfhcnval78 t181;
                        memset(&t181, 0, sizeof t181);
                        gm_b16_8 t182 = gm_f_nested_j61tpae_sso7d0d((void *)NULL, cx, NULL, t179, t180, &t181, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tiilmfd16v3fc t183;
                        GM_ST(uint32_t, (uint8_t *)&t183 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t183 + 0), t178);
                        GM_ST(gm_b16_8, ((uint8_t *)&t183 + 8), t182);
                        gm_t9i5p4vfocfbn t184;
                        memset(&t184, 0, sizeof t184);
                        GM_ST(uint8_t, ((uint8_t *)&t184 + 0), ((uint8_t)28ULL));
                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t184 + 16), t183);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t177), t184);
                    }
                    void * t185 = gm_l0;
                    uint64_t t186 = gm_l34;
                    gm_f_forget_since_3v2e6hi(t185, t186);
                    goto gm_lb1;
                }
gm_lb24:;
                {
                    uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t188 = (uint8_t)(t187 == ((uint8_t)36ULL));
                    if (!t188) {
                        goto gm_lb25;
                    }
                    gm_b16_8 t189 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 16));
                    gm_l35 = t189;
                    {
                        void * t190 = gm_l1;
                        void * t191 = gm_l0;
                        gm_b16_8 t192 = gm_l35;
                        gm_tf8kfhcnval78 t193;
                        memset(&t193, 0, sizeof t193);
                        gm_b16_8 t194 = gm_f_nested_j61tpae_sso7d0d((void *)NULL, cx, NULL, t191, t192, &t193, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t9i5p4vfocfbn t195;
                        memset(&t195, 0, sizeof t195);
                        GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)36ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t195 + 16), t194);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t190), t195);
                    }
                    goto gm_lb1;
                }
gm_lb25:;
                {
                    uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t197 = (uint8_t)(t196 == ((uint8_t)37ULL));
                    if (!t197) {
                        goto gm_lb26;
                    }
                    uint32_t t198 = GM_LD(uint32_t, (((uint8_t *)t31) + 16));
                    gm_l36 = t198;
                    uint32_t t199 = GM_LD(uint32_t, ((((uint8_t *)t31) + 16) + 4));
                    gm_l37 = t199;
                    gm_b16_8 t200 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l38 = t200;
                    {
                        memmove(((uint8_t *)&F.l39), ((((uint8_t *)t31) + 16) + 32), 64);
                    }
                    gm_b16_8 t201 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 96));
                    gm_l40 = t201;
                    void * t202 = gm_l0;
                    uint64_t t203 = GM_LD(uint64_t, ((((uint8_t *)t202) + 144) + 8));
                    gm_l41 = t203;
                    {
                        void * t204 = gm_l0;
                        gm_b16_8 t205 = gm_l38;
                        gm_tf8kfhcnval78 t206;
                        memset(&t206, 0, sizeof t206);
                        gm_b16_8 t207 = gm_f_nested_j61tpae_sso7d0d((void *)NULL, cx, NULL, t204, t205, &t206, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l42 = t207;
                    }
                    {
                        void * t208 = gm_l0;
                        gm_b16_8 t209 = gm_l40;
                        gm_tf8kfhcnval78 t210;
                        memset(&t210, 0, sizeof t210);
                        gm_b16_8 t211 = gm_f_nested_j61tpae_sso7d0d((void *)NULL, cx, NULL, t208, t209, &t210, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l43 = t211;
                    }
                    {
                        void * t212 = gm_l1;
                        uint32_t t213 = gm_l36;
                        uint32_t t214 = gm_l37;
                        gm_b16_8 t215 = gm_l42;
                        gm_b16_8 t216 = gm_l43;
                        gm_tf8kfhcnval78 t217 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l39));
                        gm_tvdggnhat0k99 t218;
                        GM_ST(uint64_t, (uint8_t *)&t218 + 24, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t218 + 0), t213);
                        GM_ST(uint32_t, ((uint8_t *)&t218 + 4), t214);
                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 8), t215);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t218 + 32), t217);
                        GM_ST(gm_b16_8, ((uint8_t *)&t218 + 96), t216);
                        gm_t9i5p4vfocfbn t219;
                        memset(&t219, 0, sizeof t219);
                        GM_ST(uint8_t, ((uint8_t *)&t219 + 0), ((uint8_t)37ULL));
                        GM_ST(gm_tvdggnhat0k99, ((uint8_t *)&t219 + 16), t218);
                        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)t212), t219);
                    }
                    void * t220 = gm_l0;
                    uint64_t t221 = gm_l41;
                    gm_f_forget_since_3v2e6hi(t220, t221);
                    goto gm_lb1;
                }
gm_lb26:;
            }
            {
                {
                    uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t223 = (uint8_t)(t222 == ((uint8_t)33ULL));
                    if (!t223) {
                        goto gm_lb27;
                    }
                    gm_b16_8 t224 = GM_LD(gm_b16_8, ((((uint8_t *)t31) + 16) + 8));
                    gm_l44 = t224;
                    void * t225 = gm_l0;
                    gm_b16_8 t226 = gm_l44;
                    gm_b16_8 t227 = GM_LD(gm_b16_8, ((uint8_t *)&t226));
                    uint8_t t228 = gm_f_note_stores_ijl61ps_sso7d0d((void *)NULL, cx, NULL, t225, t227);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t228) {
                        void * t229 = gm_l0;
                        gm_f_havoc_all_psqvvsq(t229);
                    }
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)t31) + 0));
                    uint8_t t231 = (uint8_t)(t230 == ((uint8_t)45ULL));
                    if (!t231) {
                        goto gm_lb28;
                    }
                    void * t232 = gm_l0;
                    gm_f_havoc_all_psqvvsq(t232);
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    goto gm_lb1;
                }
gm_lb29:;
                gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 273, 5);
            }
        }
gm_lb1:;
    }
    {
        F.ret = ((uint8_t)1);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_stored_9gdkkdh(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint8_t a3) {
    struct gm_fr_stored_9gdkkdh F;
    void * gm_l0; /* e */
    uint32_t gm_l1; /* l */
    gm_tm7ecnors0fq6 gm_l2; /* v */
    uint8_t gm_l3; /* whole */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint8_t t4 = gm_f_followed_f4uav3s(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    uint32_t t7 = gm_l1;
    gm_f_havoc_fq0gr83(t6, t7);
    uint8_t t8 = gm_l3;
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 88));
        uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 88) + 8));
        uint32_t t12 = gm_l1;
        if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srcljn8aau5qd4v, 235, 16);
        memmove((((uint8_t *)t10) + (uintptr_t)t12 * 32), ((uint8_t *)&gm_l2), 32);
    }
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 144);
    uint32_t t15 = gm_l1;
    gm_b0_1 t16 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t14, t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_stored_9gdkkdh_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint8_t a3) {
    struct gm_fr_stored_9gdkkdh F;
    void * gm_l0; /* e */
    uint32_t gm_l1; /* l */
    gm_tm7ecnors0fq6 gm_l2; /* v */
    uint8_t gm_l3; /* whole */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint8_t t4 = gm_f_followed_f4uav3s(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    uint32_t t7 = gm_l1;
    gm_f_havoc_fq0gr83(t6, t7);
    uint8_t t8 = gm_l3;
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 88));
        uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 88) + 8));
        uint32_t t12 = gm_l1;
        if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srcljn8aau5qd4v, 235, 16);
        memmove((((uint8_t *)t10) + (uintptr_t)t12 * 32), ((uint8_t *)&gm_l2), 32);
    }
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 144);
    uint32_t t15 = gm_l1;
    gm_b0_1 t16 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t14, t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_stored_9gdkkdh_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint8_t a3) {
    struct gm_fr_stored_9gdkkdh F;
    void * gm_l0; /* e */
    uint32_t gm_l1; /* l */
    gm_tm7ecnors0fq6 gm_l2; /* v */
    uint8_t gm_l3; /* whole */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint8_t t4 = gm_f_followed_f4uav3s(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    uint32_t t7 = gm_l1;
    gm_f_havoc_fq0gr83(t6, t7);
    uint8_t t8 = gm_l3;
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 88));
        uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 88) + 8));
        uint32_t t12 = gm_l1;
        if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srcljn8aau5qd4v, 235, 16);
        memmove((((uint8_t *)t10) + (uintptr_t)t12 * 32), ((uint8_t *)&gm_l2), 32);
    }
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 144);
    uint32_t t15 = gm_l1;
    gm_b0_1 t16 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t14, t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_stored_9gdkkdh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint8_t a3) {
    struct gm_fr_stored_9gdkkdh F;
    void * gm_l0; /* e */
    uint32_t gm_l1; /* l */
    gm_tm7ecnors0fq6 gm_l2; /* v */
    uint8_t gm_l3; /* whole */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint8_t t4 = gm_f_followed_f4uav3s(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    uint32_t t7 = gm_l1;
    gm_f_havoc_fq0gr83(t6, t7);
    uint8_t t8 = gm_l3;
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 88));
        uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 88) + 8));
        uint32_t t12 = gm_l1;
        if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srcljn8aau5qd4v, 235, 16);
        memmove((((uint8_t *)t10) + (uintptr_t)t12 * 32), ((uint8_t *)&gm_l2), 32);
    }
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 144);
    uint32_t t15 = gm_l1;
    gm_b0_1 t16 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t14, t15);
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
inline __attribute__((aligned(4))) void gm_f_sym_of_q0v11rf(void *gm_out, void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sym_of_q0v11rf F;
    void * gm_l0; /* e */
    uint32_t gm_l2; /* t */
    uint64_t gm_l3; /* bits */
    GM_STACK_CHECK_SHALLOW(&F, 165u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tm7ecnors0fq6 gm_l4;
    gm_tm7ecnors0fq6 gm_l5;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l2 = t8;
            uint32_t t9 = gm_l2;
            uint64_t t10 = (uint64_t)t9;
            void * t11 = gm_l0;
            uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 16) + 8));
            uint8_t t13 = (t10 < t12);
            if (t13) {
                void * t14 = gm_l0;
                void * t15 = GM_LD(void *, (((uint8_t *)t14) + 16));
                uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 16) + 8));
                uint32_t t17 = gm_l2;
                if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_srcljn8aau5qd4v, 103, 43);
                memmove(((uint8_t *)&gm_l5), (((uint8_t *)t15) + (uintptr_t)t17 * 32), 32);
            } else {
                GM_ST(uint8_t, (uint8_t *)&gm_l5 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l5 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l5 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l5 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l5 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l5 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&gm_l5 + 0), ((uint8_t)0ULL));
            }
            memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l5), 32);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)1ULL));
            if (!t19) {
                goto gm_lb3;
            }
            uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)a1) + 16) + 8));
            gm_l3 = t20;
            uint64_t t21 = gm_l3;
            GM_ST(uint8_t, (uint8_t *)&gm_l4 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l4 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l4 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l4 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l4 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l4 + 0), ((uint8_t)1ULL));
            GM_ST(uint64_t, ((uint8_t *)&gm_l4 + 8), t21);
            goto gm_lb1;
        }
gm_lb3:;
        {
            GM_ST(uint8_t, (uint8_t *)&gm_l4 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l4 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l4 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l4 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l4 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l4 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l4 + 0), ((uint8_t)0ULL));
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 102, 46);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l4), 32);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tm7ecnors0fq6 gm_f_sym_of_q0v11rf_c(void * a0, gm_t7b7esi3n9r90 a1) { gm_tm7ecnors0fq6 gm_r; gm_f_sym_of_q0v11rf(&gm_r, a0, &a1); return gm_r; }
inline __attribute__((aligned(4))) gm_b16_8 gm_f_walk_i8nc7n2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_walk_i8nc7n2 F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* mark */
    uint64_t gm_l3; /* n */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 395u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 104) + 8));
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t9;
    {
        for (;;) {
            uint64_t t10 = gm_l5;
            uint64_t t11 = gm_l4;
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t13 = gm_l5;
                        gm_l6 = t13;
                        void * t14 = gm_l0;
                        void * t15 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t17 = gm_l6;
                        void * t18 = (void *)(((uint8_t *)t15) + (uintptr_t)t17 * 224);
                        uint8_t t19 = gm_f_step_6i5283s((void *)NULL, cx, NULL, t14, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        if (t19) {
                            uint64_t t20 = gm_l3;
                            uint64_t t21 = gm_l6;
                            uint8_t t22 = (!(t20 == t21));
                            if (t22) {
                                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t25 = gm_l3;
                                if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srcljn8aau5qd4v, 204, 29);
                                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t28 = gm_l6;
                                memmove((((uint8_t *)t23) + (uintptr_t)t25 * 224), (((uint8_t *)t26) + (uintptr_t)t28 * 224), 224);
                            }
                            uint64_t t29 = gm_l3;
                            uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
                            if (o31) gm_trap("integer overflow in `+`", gm_srcljn8aau5qd4v, 205, 13);
                            uint64_t t32 = r30;
                            gm_l3 = t32;
                        } else {
                            void * t33 = gm_l0;
                            void * t34 = gm_l0;
                            uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)t34) + 188));
                            uint32_t r36; bool o37 = __builtin_add_overflow(t35, ((uint32_t)1ULL), &r36);
                            if (o37) gm_trap("integer overflow in `+`", gm_srcljn8aau5qd4v, 207, 13);
                            uint32_t t38 = r36;
                            GM_ST(uint32_t, (((uint8_t *)t33) + 188), t38);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 202, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l5;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t40;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    void * t42 = (void *)(((uint8_t *)t41) + 104);
    uint64_t t43 = gm_l2;
    gm_f_truncate_p9n7n5b(t42, t43);
    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t46 = gm_l3;
    uint64_t t47 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t48 = (uintptr_t)t46;
    if (t47 > t48 || t48 > (uintptr_t)t45) gm_trap_slice(t47, t48, t45, gm_srcljn8aau5qd4v, 211, 5);
    uint64_t t49 = ((uintptr_t)t46) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t50;
    GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t44 + (uintptr_t)((uint64_t)0ULL) * 224)));
    GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
    F.ret = t50;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_walk_i8nc7n2_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_walk_i8nc7n2 F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* mark */
    uint64_t gm_l3; /* n */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 395u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 104) + 8));
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t9;
    {
        for (;;) {
            uint64_t t10 = gm_l5;
            uint64_t t11 = gm_l4;
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t13 = gm_l5;
                        gm_l6 = t13;
                        void * t14 = gm_l0;
                        void * t15 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t17 = gm_l6;
                        void * t18 = (void *)(((uint8_t *)t15) + (uintptr_t)t17 * 224);
                        uint8_t t19 = gm_f_step_6i5283s_s3ehn79((void *)NULL, cx, NULL, t14, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        if (t19) {
                            uint64_t t20 = gm_l3;
                            uint64_t t21 = gm_l6;
                            uint8_t t22 = (!(t20 == t21));
                            if (t22) {
                                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t25 = gm_l3;
                                if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srcljn8aau5qd4v, 204, 29);
                                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t28 = gm_l6;
                                memmove((((uint8_t *)t23) + (uintptr_t)t25 * 224), (((uint8_t *)t26) + (uintptr_t)t28 * 224), 224);
                            }
                            uint64_t t29 = gm_l3;
                            uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
                            if (o31) gm_trap("integer overflow in `+`", gm_srcljn8aau5qd4v, 205, 13);
                            uint64_t t32 = r30;
                            gm_l3 = t32;
                        } else {
                            void * t33 = gm_l0;
                            void * t34 = gm_l0;
                            uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)t34) + 188));
                            uint32_t r36; bool o37 = __builtin_add_overflow(t35, ((uint32_t)1ULL), &r36);
                            if (o37) gm_trap("integer overflow in `+`", gm_srcljn8aau5qd4v, 207, 13);
                            uint32_t t38 = r36;
                            GM_ST(uint32_t, (((uint8_t *)t33) + 188), t38);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 202, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l5;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t40;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    void * t42 = (void *)(((uint8_t *)t41) + 104);
    uint64_t t43 = gm_l2;
    gm_f_truncate_p9n7n5b(t42, t43);
    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t46 = gm_l3;
    uint64_t t47 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t48 = (uintptr_t)t46;
    if (t47 > t48 || t48 > (uintptr_t)t45) gm_trap_slice(t47, t48, t45, gm_srcljn8aau5qd4v, 211, 5);
    uint64_t t49 = ((uintptr_t)t46) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t50;
    GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t44 + (uintptr_t)((uint64_t)0ULL) * 224)));
    GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
    F.ret = t50;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_walk_i8nc7n2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_walk_i8nc7n2 F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* mark */
    uint64_t gm_l3; /* n */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 395u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 104) + 8));
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t9;
    {
        for (;;) {
            uint64_t t10 = gm_l5;
            uint64_t t11 = gm_l4;
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t13 = gm_l5;
                        gm_l6 = t13;
                        void * t14 = gm_l0;
                        void * t15 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t17 = gm_l6;
                        void * t18 = (void *)(((uint8_t *)t15) + (uintptr_t)t17 * 224);
                        uint8_t t19 = gm_f_step_6i5283s_s8bq5vr((void *)NULL, cx, NULL, t14, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        if (t19) {
                            uint64_t t20 = gm_l3;
                            uint64_t t21 = gm_l6;
                            uint8_t t22 = (!(t20 == t21));
                            if (t22) {
                                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t25 = gm_l3;
                                if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srcljn8aau5qd4v, 204, 29);
                                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t28 = gm_l6;
                                memmove((((uint8_t *)t23) + (uintptr_t)t25 * 224), (((uint8_t *)t26) + (uintptr_t)t28 * 224), 224);
                            }
                            uint64_t t29 = gm_l3;
                            uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
                            if (o31) gm_trap("integer overflow in `+`", gm_srcljn8aau5qd4v, 205, 13);
                            uint64_t t32 = r30;
                            gm_l3 = t32;
                        } else {
                            void * t33 = gm_l0;
                            void * t34 = gm_l0;
                            uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)t34) + 188));
                            uint32_t r36; bool o37 = __builtin_add_overflow(t35, ((uint32_t)1ULL), &r36);
                            if (o37) gm_trap("integer overflow in `+`", gm_srcljn8aau5qd4v, 207, 13);
                            uint32_t t38 = r36;
                            GM_ST(uint32_t, (((uint8_t *)t33) + 188), t38);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 202, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l5;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t40;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    void * t42 = (void *)(((uint8_t *)t41) + 104);
    uint64_t t43 = gm_l2;
    gm_f_truncate_p9n7n5b(t42, t43);
    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t46 = gm_l3;
    uint64_t t47 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t48 = (uintptr_t)t46;
    if (t47 > t48 || t48 > (uintptr_t)t45) gm_trap_slice(t47, t48, t45, gm_srcljn8aau5qd4v, 211, 5);
    uint64_t t49 = ((uintptr_t)t46) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t50;
    GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t44 + (uintptr_t)((uint64_t)0ULL) * 224)));
    GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
    F.ret = t50;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_walk_i8nc7n2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_walk_i8nc7n2 F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* mark */
    uint64_t gm_l3; /* n */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 395u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 104) + 8));
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t9;
    {
        for (;;) {
            uint64_t t10 = gm_l5;
            uint64_t t11 = gm_l4;
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t13 = gm_l5;
                        gm_l6 = t13;
                        void * t14 = gm_l0;
                        void * t15 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t17 = gm_l6;
                        void * t18 = (void *)(((uint8_t *)t15) + (uintptr_t)t17 * 224);
                        uint8_t t19 = gm_f_step_6i5283s_sso7d0d((void *)NULL, cx, NULL, t14, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        if (t19) {
                            uint64_t t20 = gm_l3;
                            uint64_t t21 = gm_l6;
                            uint8_t t22 = (!(t20 == t21));
                            if (t22) {
                                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t25 = gm_l3;
                                if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srcljn8aau5qd4v, 204, 29);
                                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t28 = gm_l6;
                                memmove((((uint8_t *)t23) + (uintptr_t)t25 * 224), (((uint8_t *)t26) + (uintptr_t)t28 * 224), 224);
                            }
                            uint64_t t29 = gm_l3;
                            uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
                            if (o31) gm_trap("integer overflow in `+`", gm_srcljn8aau5qd4v, 205, 13);
                            uint64_t t32 = r30;
                            gm_l3 = t32;
                        } else {
                            void * t33 = gm_l0;
                            void * t34 = gm_l0;
                            uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)t34) + 188));
                            uint32_t r36; bool o37 = __builtin_add_overflow(t35, ((uint32_t)1ULL), &r36);
                            if (o37) gm_trap("integer overflow in `+`", gm_srcljn8aau5qd4v, 207, 13);
                            uint32_t t38 = r36;
                            GM_ST(uint32_t, (((uint8_t *)t33) + 188), t38);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcljn8aau5qd4v, 202, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l5;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t40;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    void * t42 = (void *)(((uint8_t *)t41) + 104);
    uint64_t t43 = gm_l2;
    gm_f_truncate_p9n7n5b(t42, t43);
    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t46 = gm_l3;
    uint64_t t47 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t48 = (uintptr_t)t46;
    if (t47 > t48 || t48 > (uintptr_t)t45) gm_trap_slice(t47, t48, t45, gm_srcljn8aau5qd4v, 211, 5);
    uint64_t t49 = ((uintptr_t)t46) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t50;
    GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t44 + (uintptr_t)((uint64_t)0ULL) * 224)));
    GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
    F.ret = t50;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
