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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kh32t1gv3ed_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km7q0ie45th_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { void * a[2]; } gm_t5fru0lp11n7t;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { unsigned __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_t9p38b040grms;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { void * a[3]; } gm_thmgeksj5pdth;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { void * a[1]; } gm_tn3r4rvlh0rsv;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t5fru0lp11n7t) == 16 && _Alignof(gm_t5fru0lp11n7t) == 8 && offsetof(gm_t5fru0lp11n7t, a) == 0, "layout of `[2]?^Expr`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
typedef struct { uint64_t f0; gm_b16_8 f1; gm_b16_8 f2; } gm_t7neromnu8t62;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9p38b040grms) == 32 && _Alignof(gm_t9p38b040grms) == 16 && offsetof(gm_t9p38b040grms, f0) == 0 && offsetof(gm_t9p38b040grms, f1) == 16, "layout of `?u128`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
_Static_assert(sizeof(gm_thmgeksj5pdth) == 24 && _Alignof(gm_thmgeksj5pdth) == 8 && offsetof(gm_thmgeksj5pdth, a) == 0, "layout of `[3]^u32`");
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tf5srh4mp4b3i f1; uint8_t f2; uint8_t pe[7]; } gm_tjpqvfd72o62u;
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn3r4rvlh0rsv) == 8 && _Alignof(gm_tn3r4rvlh0rsv) == 8 && offsetof(gm_tn3r4rvlh0rsv, a) == 0, "layout of `[1]^Expr`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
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
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t7neromnu8t62) == 40 && _Alignof(gm_t7neromnu8t62) == 8 && offsetof(gm_t7neromnu8t62, f0) == 0 && offsetof(gm_t7neromnu8t62, f1) == 8 && offsetof(gm_t7neromnu8t62, f2) == 24, "layout of `(u64, string, string)`");
typedef struct { gm_tjpqvfd72o62u f0; uint8_t f1; uint8_t pe[7]; } gm_t8cc1mtbrhlpt;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { gm_tlcm4lvu3g1a8 f0; uint8_t f1; uint8_t pe[7]; } gm_tb7u19loo3j87;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { gm_tnnjeerolos0a f0; gm_tnnjeerolos0a f1; } gm_tcf2f71ra2nps;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
_Static_assert(sizeof(gm_tjpqvfd72o62u) == 32 && _Alignof(gm_tjpqvfd72o62u) == 8 && offsetof(gm_tjpqvfd72o62u, f0) == 0 && offsetof(gm_tjpqvfd72o62u, f1) == 8 && offsetof(gm_tjpqvfd72o62u, f2) == 24, "layout of `SoaInfo`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tkacitepg5fk0;
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t8cc1mtbrhlpt) == 40 && _Alignof(gm_t8cc1mtbrhlpt) == 8 && offsetof(gm_t8cc1mtbrhlpt, f0) == 0 && offsetof(gm_t8cc1mtbrhlpt, f1) == 32, "layout of `?SoaInfo`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tb7u19loo3j87) == 24 && _Alignof(gm_tb7u19loo3j87) == 8 && offsetof(gm_tb7u19loo3j87, f0) == 0 && offsetof(gm_tb7u19loo3j87, f1) == 16, "layout of `?(len: u64, elem: Ty)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tcf2f71ra2nps) == 16 && _Alignof(gm_tcf2f71ra2nps) == 4 && offsetof(gm_tcf2f71ra2nps, f0) == 0 && offsetof(gm_tcf2f71ra2nps, f1) == 8, "layout of `(ArrayKind, ArrayKind)`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tkacitepg5fk0) == 72 && _Alignof(gm_tkacitepg5fk0) == 8 && offsetof(gm_tkacitepg5fk0, f0) == 0 && offsetof(gm_tkacitepg5fk0, f1) == 32 && offsetof(gm_tkacitepg5fk0, f2) == 56, "layout of `Attribute`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
typedef struct { gm_t08olq97rscn3 f0; gm_t5si4verbkncp f1; } gm_tjtk8h3nu7tan;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v0; gm_tjtk8h3nu7tan v1; gm_t5si4verbkncp v2; } f1; } gm_t7gks08e82ne4;
_Static_assert(sizeof(gm_tjtk8h3nu7tan) == 128 && _Alignof(gm_tjtk8h3nu7tan) == 8 && offsetof(gm_tjtk8h3nu7tan, f0) == 0 && offsetof(gm_tjtk8h3nu7tan, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_t7gks08e82ne4) == 136 && _Alignof(gm_t7gks08e82ne4) == 8 && offsetof(gm_t7gks08e82ne4, f0) == 0 && offsetof(gm_t7gks08e82ne4, f1) == 8, "layout of `ArgKind`");
typedef struct { gm_t7gks08e82ne4 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tghiimnea794m;
_Static_assert(sizeof(gm_tghiimnea794m) == 152 && _Alignof(gm_tghiimnea794m) == 8 && offsetof(gm_tghiimnea794m, f0) == 0 && offsetof(gm_tghiimnea794m, f1) == 136, "layout of `Arg`");
typedef struct { uint64_t f0; gm_tghiimnea794m f1; } gm_tpenp0d3d50a5;
_Static_assert(sizeof(gm_tpenp0d3d50a5) == 160 && _Alignof(gm_tpenp0d3d50a5) == 8 && offsetof(gm_tpenp0d3d50a5, f0) == 0 && offsetof(gm_tpenp0d3d50a5, f1) == 8, "layout of `(usize, Arg)`");
struct gm_fr_block_typed_e7svg7n {
    gm_frame h;
    void * ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_bmj0um5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_v2ik7pl {
    gm_frame h;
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
struct gm_fr_empty_slice_g3tddrb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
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
struct gm_fr_format_0gvqkke {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_3ctg94v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4nuejdf {
    gm_frame h;
    gm_t7neromnu8t62 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_7cgva50 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7r64gap {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9rhpk5t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_a4u9qv5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_d0lfl1k {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_f8dhsig {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_faaokv1 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_frnomph {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_i57at5e {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ima6g5u {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_jrngvku {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l035o11 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l2fmok5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_m1f4vhf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mpg78oo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mrlevsk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_nnfoc79 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pdashts {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pepv3ej {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_pj28nou {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_q2uenf3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_qu5usm7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_s7ci5ul {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ul5ufam {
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
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_is_bool_ajhjgeg {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_float_3jk89qu {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_math_vector_09mtuao {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_vector_gkq6b88 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_lane_error_72hoonn {
    gm_frame h;
    void * ret;
};
struct gm_fr_lane_needs_a6gcpil {
    gm_frame h;
    void * ret;
};
struct gm_fr_list_ir0h3tc_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mask_ty_cj7ln0g {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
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
struct gm_fr_optional_rh6okj3 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_tu9od693vb52r l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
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
struct gm_fr_shuffle_index_atl9l9i {
    gm_frame h;
    gm_tbil905j7kv47 l9; /* i */
    gm_tbil905j7kv47 l16; /* i */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_slice_5dt9121 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_to_u128_6mpj0l5 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_t9p38b040grms ret;
};
struct gm_fr_to_u64_m01t1da {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_to_u64_r5ea3is {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_u8_ty_afkvj25 {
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
struct gm_fr_vector_binary_bicu7u0 {
    gm_frame h;
    void * ret;
};
struct gm_fr_vector_construction_fhm2mm5 {
    gm_frame h;
    gm_tkacitepg5fk0 l8; /* a */
    void * ret;
};
struct gm_fr_vector_conversion_32a9cuf {
    gm_frame h;
    gm_trqfvmjtt4sij l15; /* stmts */
    gm_trqfvmjtt4sij l17; /* elems */
    void * ret;
};
struct gm_fr_vector_lane_conversion_chta07f {
    gm_frame h;
    void * ret;
};
struct gm_fr_vector_load_ssdvomk {
    gm_frame h;
    void * ret;
};
struct gm_fr_vector_method_hgn4sb1 {
    gm_frame h;
    gm_t5si4verbkncp l16; /* xe */
    void * ret;
};
struct gm_fr_vector_shuffle_5ime7a7 {
    gm_frame h;
    gm_t5si4verbkncp l10; /* e */
    gm_trqfvmjtt4sij l15; /* idx */
    gm_tghiimnea794m l19; /* a */
    gm_t5si4verbkncp l20; /* e */
    gm_trqfvmjtt4sij l25; /* all */
    gm_tu9od693vb52r l29; /* i */
    void * ret;
};
struct gm_fr_vector_unary_2mbe97t {
    gm_frame h;
    void * ret;
};
struct gm_fr_write_decimal_ke367ab {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb2ul45tidi(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) uint8_t gm_f_arity_vmamjfj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint8_t gm_f_arity_vmamjfj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_binop_text_0ljfc0r(gm_ts6oqppjh0ba3 a0);
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_builtin_a7cjd7d(void *env, gm_node *cx, gm_node *inst, gm_t15hmfia7l7vj a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_builtin_a7cjd7d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t15hmfia7l7vj a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_const_value_fr4coi4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_const_value_fr4coi4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_construct_array_qkofm98(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tkn42u7na3t81 a1, gm_tf5srh4mp4b3i a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_construct_array_qkofm98_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tkn42u7na3t81 a1, gm_tf5srh4mp4b3i a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_construction_call_ktqtrpo(void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gvqkke(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gvqkke_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_0q4nncb(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_0q4nncb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3ctg94v(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3ctg94v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4nuejdf(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4nuejdf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_74pd3in(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_74pd3in_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7cgva50(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7cgva50_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7r64gap(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7r64gap_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9rhpk5t(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9rhpk5t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a4u9qv5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a4u9qv5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_bqgl4hq(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_bqgl4hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d0lfl1k(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d0lfl1k_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f8dhsig(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f8dhsig_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_faaokv1(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_faaokv1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fjqj2pj(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fjqj2pj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_frnomph(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_frnomph_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i57at5e(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i57at5e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ima6g5u(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ima6g5u_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jrngvku(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jrngvku_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l035o11(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l035o11_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l2fmok5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l2fmok5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m1f4vhf(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m1f4vhf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mpg78oo(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mpg78oo_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mrlevsk(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mrlevsk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nnfoc79(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nnfoc79_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdashts(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdashts_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pepv3ej(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pepv3ej_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pj28nou(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pj28nou_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q2uenf3(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q2uenf3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qu5usm7(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qu5usm7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s7ci5ul(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s7ci5ul_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ul5ufam(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ul5ufam_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_bool_ajhjgeg(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_3jk89qu(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_math_vector_09mtuao(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_s66djm7(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_vector_gkq6b88(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_lane_error_72hoonn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_lane_error_72hoonn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_lane_needs_a6gcpil(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_lane_needs_a6gcpil_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint8_t gm_f_lane_type_ok_rp8uq1p(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_lossless_a54o69s(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) void gm_f_low128_j3ssqrq(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_mask_ty_cj7ln0g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_mask_ty_cj7ln0g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void * gm_f_math_elem_iuerhch(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3);
__attribute__((aligned(4))) void * gm_f_math_elem_iuerhch_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_math_vector_parts_49c7865(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_optional_rh6okj3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_optional_rh6okj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_require_unsigned_0fhlknt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) uint8_t gm_f_require_unsigned_0fhlknt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_shuffle_index_atl9l9i(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3, uint8_t a4);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_shuffle_index_atl9l9i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3, uint8_t a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_simd_eafgrv9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_simd_eafgrv9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_soa_construct_8nun9tl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_soa_construct_8nun9tl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_soa_info_pq4q43l(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_soa_type_expr_go3p0n7(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_soa_type_expr_go3p0n7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_to_u128_6mpj0l5(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da(const void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is(const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_arg_grgffgp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_arg_grgffgp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_value_arg_i5l23i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_value_arg_i5l23i1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_vector_binary_bicu7u0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_vector_binary_bicu7u0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_vector_construction_fhm2mm5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_vector_construction_fhm2mm5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_vector_conversion_32a9cuf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_vector_conversion_32a9cuf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_vector_lane_conversion_chta07f(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_vector_lane_conversion_chta07f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_vector_load_ssdvomk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_vector_load_ssdvomk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_vector_method_hgn4sb1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_vector_method_hgn4sb1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_vector_parts_crrfopm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_vector_shape_error_3invhhe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_vector_shape_error_3invhhe_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_vector_shuffle_5ime7a7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_vector_shuffle_5ime7a7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_vector_type_8ofo3gl(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_vector_type_8ofo3gl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_vector_unary_2mbe97t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_vector_unary_2mbe97t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_without_call_t1kfc9e(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_without_call_t1kfc9e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
extern const gm_kh32t1gv3ed_t gm_kh32t1gv3ed[1] __attribute__((aligned(8)));
extern const gm_km7q0ie45th_t gm_km7q0ie45th[1] __attribute__((aligned(8)));
extern const uint8_t gm_s091lteo20dar[64];
extern const uint8_t gm_s0b4nsmmmqukr[12];
extern const uint8_t gm_s0nf1rg04f3m5[4];
extern const uint8_t gm_s0ugop4l95o1j[6];
extern const uint8_t gm_s1t08grtrn18m[9];
extern const uint8_t gm_s2jmrvqu8r8aq[58];
extern const uint8_t gm_s2mtoab140jp6[4];
extern const uint8_t gm_s398novfl4jrd[5];
extern const uint8_t gm_s4ceg2s9rcn7a[8];
extern const uint8_t gm_s4lahodm6u7jp[346];
extern const uint8_t gm_s5heu4ih8me3r[26];
extern const uint8_t gm_s6lddausbiitu[9];
extern const uint8_t gm_s73f72842a67m[45];
extern const uint8_t gm_s7f68g16j7a3o[6];
extern const uint8_t gm_s7uepsfl7trr3[70];
extern const uint8_t gm_s8guqcjcce9oc[22];
extern const uint8_t gm_s95g98ft0cnt1[155];
extern const uint8_t gm_s95gukpblkpua[33];
extern const uint8_t gm_s9scq8a60n125[74];
extern const uint8_t gm_sa831sfid0hf3[2];
extern const uint8_t gm_sajso5sujsruj[47];
extern const uint8_t gm_salin070nim24[30];
extern const uint8_t gm_salpeh0v5rqdf[8];
extern const uint8_t gm_satil70qt25hp[52];
extern const uint8_t gm_sbanjlvk3n14i[4];
extern const uint8_t gm_sbl3pbs9195ho[4];
extern const uint8_t gm_sbqoiitqtfv75[11];
extern const uint8_t gm_scqrlin5l437v[9];
extern const uint8_t gm_sd5imeip8klsb[40];
extern const uint8_t gm_sdide75tsakl8[66];
extern const uint8_t gm_sdinre9qvo2vq[28];
extern const uint8_t gm_sejjhtlr11ojd[60];
extern const uint8_t gm_sf1qp7r4ktsd1[11];
extern const uint8_t gm_sfd2b9garkl9u[54];
extern const uint8_t gm_sfmov9pb6t5lt[14];
extern const uint8_t gm_sfrjcsmisriv1[3];
extern const uint8_t gm_sh1to1i0u67lu[9];
extern const uint8_t gm_shb5mqv6etf1t[5];
extern const uint8_t gm_shmgu63rvoce3[36];
extern const uint8_t gm_shne2m0cj5kgi[6];
extern const uint8_t gm_shslm8su4oio5[127];
extern const uint8_t gm_sioam4mlrjuar[52];
extern const uint8_t gm_sitfp4vhvj1ba[72];
extern const uint8_t gm_sj7s3tnnvob4e[9];
extern const uint8_t gm_sjb60mo5hejk2[6];
extern const uint8_t gm_sjvgkv27ovi7g[48];
extern const uint8_t gm_skdalh0o0hret[59];
extern const uint8_t gm_skfff1ladr223[23];
extern const uint8_t gm_skftljk77e6mu[4];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_slbn3chj3p1e1[49];
extern const uint8_t gm_slu3lsfv09uua[25];
extern const uint8_t gm_sm03uudimlmgi[59];
extern const uint8_t gm_sm3o0uerjumpm[4];
extern const uint8_t gm_smfcg1br7cqb0[5];
extern const uint8_t gm_snc5ns3akncuq[6];
extern const uint8_t gm_snhskkd5kfgfa[31];
extern const uint8_t gm_snivf25e5fme8[6];
extern const uint8_t gm_spj0hqsg585et[14];
extern const uint8_t gm_sqes10usq4q5e[4];
extern const uint8_t gm_sqfrv3g5v9m2n[5];
extern const uint8_t gm_sqhh38dkd5qvg[43];
extern const uint8_t gm_sqn4pcenn3reh[63];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src7u9cfdjh7s0n[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srck5orfpjti60c[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srsa6dr3d9ut4[41];
extern const uint8_t gm_st4t0ufodvddp[59];
extern const uint8_t gm_stoidbi3vfa99[30];
extern const uint8_t gm_sut92jpq3kk88[11];
extern const uint8_t gm_sv8pauo1bhltl[9];
extern const uint8_t gm_svd9icup57bmm[27];
extern const uint8_t gm_svgoe41piv341[7];
extern const gm_tmpl gm_tpl0q3rsndpu857;
extern const gm_tmpl gm_tpl1ut7q7afn48u;
extern const gm_tmpl gm_tpl2lqr5lnbpsvm;
extern const gm_tmpl gm_tpl4524ekle00ud;
extern const gm_tmpl gm_tpl4phv0vr9as7f;
extern const gm_tmpl gm_tpl68oh02lfq7s5;
extern const gm_tmpl gm_tpl6boglt2rkmh4;
extern const gm_tmpl gm_tpl91a2oiuc6ot7;
extern const gm_tmpl gm_tplbckmr0j4aknj;
extern const gm_tmpl gm_tplbds86ojmcoik;
extern const gm_tmpl gm_tplbnm8984s77af;
extern const gm_tmpl gm_tplbqqnfekph537;
extern const gm_tmpl gm_tplellk9btkq1f2;
extern const gm_tmpl gm_tplgj9d3igk4i62;
extern const gm_tmpl gm_tplh5ff53j0j0d2;
extern const gm_tmpl gm_tpligtpf80arr7h;
extern const gm_tmpl gm_tplnt454lmhb7iv;
extern const gm_tmpl gm_tplo0mu7g2i23e8;
extern const gm_tmpl gm_tploj4uaptg6qnk;
extern const gm_tmpl gm_tplqnau1elkkogs;
extern const gm_tmpl gm_tplsh3mbm625h0g;
extern const gm_tmpl gm_tplsiiifs0eedvi;
extern const gm_tmpl gm_tplsk9b8o9jgshf;
extern const gm_tmpl gm_tplt1si3io9mdpe;
extern const gm_tmpl gm_tplurkkmrij8g4f;
extern const gm_tmpl gm_tplv8s8fgl2lggu;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b) {
    return (a[0] != 0) == (b[0] != 0);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint16_t, a) == GM_LD(uint16_t, b);
}
inline bool gm_eqb2ul45tidi(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)1) return gm_eq9m6mvtmgde(a + 4, b + 4);
    return true;
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq929lennfd3(a + 0, b + 0)) return false;
    if (!gm_eq9oqmmiu8qc(a + 2, b + 2)) return false;
    return true;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gvqkke(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0gvqkke F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sd5imeip8klsb));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(39));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplt1si3io9mdpe), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gvqkke_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0gvqkke F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sd5imeip8klsb));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(39));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplt1si3io9mdpe), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3ctg94v(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3ctg94v F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skfff1ladr223));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl1ut7q7afn48u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3ctg94v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3ctg94v F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skfff1ladr223));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_fjqj2pj_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl1ut7q7afn48u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4nuejdf(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4nuejdf F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s091lteo20dar));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(63));
    gm_b16_8 t3 = gm_f_format_0q4nncb((void *)NULL, cx, NULL, &(*(gm_t7neromnu8t62 *)((uint8_t *)a0)), ((void *)&gm_tpligtpf80arr7h), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4nuejdf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4nuejdf F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s091lteo20dar));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(63));
    gm_b16_8 t3 = gm_f_format_0q4nncb_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t7neromnu8t62 *)((uint8_t *)a0)), ((void *)&gm_tpligtpf80arr7h), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7cgva50(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7cgva50 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_satil70qt25hp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0q3rsndpu857), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7cgva50_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7cgva50 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_satil70qt25hp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0q3rsndpu857), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7r64gap(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7r64gap F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snhskkd5kfgfa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplh5ff53j0j0d2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7r64gap_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7r64gap F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snhskkd5kfgfa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplh5ff53j0j0d2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9rhpk5t(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9rhpk5t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdinre9qvo2vq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplurkkmrij8g4f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9rhpk5t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9rhpk5t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdinre9qvo2vq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplurkkmrij8g4f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a4u9qv5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_a4u9qv5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4lahodm6u7jp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(345));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbckmr0j4aknj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a4u9qv5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_a4u9qv5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4lahodm6u7jp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(345));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbckmr0j4aknj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d0lfl1k(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_d0lfl1k F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stoidbi3vfa99));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl2lqr5lnbpsvm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d0lfl1k_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_d0lfl1k F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stoidbi3vfa99));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl2lqr5lnbpsvm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f8dhsig(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f8dhsig F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sitfp4vhvj1ba));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(71));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl68oh02lfq7s5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f8dhsig_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f8dhsig F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sitfp4vhvj1ba));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(71));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl68oh02lfq7s5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_faaokv1(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_faaokv1 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdide75tsakl8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl91a2oiuc6ot7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_faaokv1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_faaokv1 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdide75tsakl8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl91a2oiuc6ot7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_frnomph(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_frnomph F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7uepsfl7trr3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(69));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbnm8984s77af), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_frnomph_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_frnomph F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7uepsfl7trr3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(69));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbnm8984s77af), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i57at5e(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_i57at5e F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shslm8su4oio5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(126));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplo0mu7g2i23e8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i57at5e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_i57at5e F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shslm8su4oio5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(126));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplo0mu7g2i23e8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ima6g5u(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ima6g5u F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s73f72842a67m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(44));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplsk9b8o9jgshf), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ima6g5u_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ima6g5u F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s73f72842a67m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(44));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplsk9b8o9jgshf), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jrngvku(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jrngvku F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shmgu63rvoce3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(35));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnt454lmhb7iv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jrngvku_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jrngvku F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shmgu63rvoce3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(35));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnt454lmhb7iv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l035o11(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_l035o11 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2jmrvqu8r8aq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(57));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplv8s8fgl2lggu), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l035o11_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_l035o11 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2jmrvqu8r8aq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(57));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplv8s8fgl2lggu), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l2fmok5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_l2fmok5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqn4pcenn3reh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(62));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6boglt2rkmh4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l2fmok5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_l2fmok5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqn4pcenn3reh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(62));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6boglt2rkmh4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m1f4vhf(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_m1f4vhf F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9scq8a60n125));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(73));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqnau1elkkogs), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m1f4vhf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_m1f4vhf F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9scq8a60n125));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(73));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqnau1elkkogs), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mpg78oo(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mpg78oo F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjvgkv27ovi7g));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(47));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplbqqnfekph537), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mpg78oo_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mpg78oo F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjvgkv27ovi7g));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(47));
    gm_b16_8 t3 = gm_f_format_fjqj2pj_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplbqqnfekph537), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mrlevsk(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mrlevsk F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqhh38dkd5qvg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(42));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4phv0vr9as7f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mrlevsk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mrlevsk F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqhh38dkd5qvg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(42));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4phv0vr9as7f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nnfoc79(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_nnfoc79 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svd9icup57bmm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_74pd3in((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsiiifs0eedvi), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nnfoc79_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_nnfoc79 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svd9icup57bmm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_74pd3in_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsiiifs0eedvi), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdashts(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pdashts F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sejjhtlr11ojd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(59));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgj9d3igk4i62), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdashts_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pdashts F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sejjhtlr11ojd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(59));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgj9d3igk4i62), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pepv3ej(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pepv3ej F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sm03uudimlmgi));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(58));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpl4524ekle00ud), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pepv3ej_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pepv3ej F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sm03uudimlmgi));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(58));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpl4524ekle00ud), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pj28nou(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pj28nou F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svd9icup57bmm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_bqgl4hq((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplsiiifs0eedvi), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pj28nou_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pj28nou F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svd9icup57bmm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_bqgl4hq_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplsiiifs0eedvi), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q2uenf3(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_q2uenf3 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_slbn3chj3p1e1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(48));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplellk9btkq1f2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q2uenf3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_q2uenf3 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_slbn3chj3p1e1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(48));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplellk9btkq1f2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qu5usm7(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_qu5usm7 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s95g98ft0cnt1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(154));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsh3mbm625h0g), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qu5usm7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_qu5usm7 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s95g98ft0cnt1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(154));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsh3mbm625h0g), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s7ci5ul(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_s7ci5ul F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s95gukpblkpua));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tploj4uaptg6qnk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s7ci5ul_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_s7ci5ul F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s95gukpblkpua));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tploj4uaptg6qnk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ul5ufam(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ul5ufam F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_srsa6dr3d9ut4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplbds86ojmcoik), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ul5ufam_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ul5ufam F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_srsa6dr3d9ut4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplbds86ojmcoik), t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_bool_ajhjgeg(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_bool_ajhjgeg F;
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
    uint8_t t6 = (uint8_t)((t5 == ((uint8_t)4ULL)));
    gm_tlehlk3mrhb8h t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)4ULL));
    F.ret = t6;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_3jk89qu(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_float_3jk89qu F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_tlehlk3mrhb8h gm_l3;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l3, t5, GM_CONV(gm_csguankko4lmhd, t6));
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)3ULL));
            if (!t8) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck5orfpjti60c, 10, 56);
    }
gm_lb1:;
    uint8_t t9 = gm_l2;
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_math_vector_09mtuao(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_math_vector_09mtuao F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 53u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_tb7u19loo3j87 gm_l3;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_f_math_vector_parts_49c7865((void *)&gm_l3, t5, GM_CONV(gm_csguankko4lmhd, t6));
    {
        {
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (t7) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck5orfpjti60c, 26, 62);
    }
gm_lb1:;
    uint8_t t8 = gm_l2;
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_vector_gkq6b88(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_vector_gkq6b88 F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 53u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_tb7u19loo3j87 gm_l3;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_f_vector_parts_crrfopm((void *)&gm_l3, t5, GM_CONV(gm_csguankko4lmhd, t6));
    {
        {
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (t7) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck5orfpjti60c, 25, 57);
    }
gm_lb1:;
    uint8_t t8 = gm_l2;
    F.ret = t8;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_mask_ty_cj7ln0g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_mask_ty_cj7ln0g F;
    void * gm_l0; /* tys */
    uint64_t gm_l1; /* len */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    void * t4 = gm_l0;
    gm_t88rcucg1b7uk t5 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t6 = gm_f_simd_eafgrv9((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_mask_ty_cj7ln0g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_mask_ty_cj7ln0g F;
    void * gm_l0; /* tys */
    uint64_t gm_l1; /* len */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    void * t4 = gm_l0;
    gm_t88rcucg1b7uk t5 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t6 = gm_f_simd_eafgrv9_sso7d0d((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_optional_rh6okj3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_optional_rh6okj3 F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* inner */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_tlehlk3mrhb8h t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)13ULL));
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t4 + 8), t3);
    gm_t88rcucg1b7uk t5 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_optional_rh6okj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_optional_rh6okj3 F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* inner */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_tlehlk3mrhb8h t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)13ULL));
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t4 + 8), t3);
    gm_t88rcucg1b7uk t5 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t4);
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
inline __attribute__((aligned(4))) void gm_f_to_u128_6mpj0l5(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u128_6mpj0l5 F;
    GM_STACK_CHECK_SHALLOW(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t2) {
        memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
        goto gm_fdone;
    }
    {
        gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_low128_j3ssqrq((void *)&(*(gm_t9p38b040grms *)gm_out), &t3);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u64_m01t1da F;
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tf5srh4mp4b3i t2 = gm_f_to_u64_r5ea3is(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u64_r5ea3is F;
    unsigned __int128 gm_l1; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 233u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9p38b040grms gm_l2;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_to_u128_6mpj0l5((void *)&gm_l2, &t2);
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t3) {
        unsigned __int128 t4 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l2));
        gm_l1 = t4;
    } else {
        gm_tf5srh4mp4b3i t5;
        memset(&t5, 0, sizeof t5);
        F.ret = t5;
        goto gm_fret;
    }
    unsigned __int128 t6 = gm_l1;
    gm_tf5srh4mp4b3i t7;
    uint64_t t8 = (uint64_t)t6;
    gm_tf5srh4mp4b3i t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t9), t8);
    ((uint8_t *)&t9)[8] = 1;
    gm_tf5srh4mp4b3i t10;
    memset(&t10, 0, sizeof t10);
    t7 = ((unsigned __int128)(t6) <= (((unsigned __int128)0ULL << 64) | 18446744073709551615ULL)) ? t9 : t10;
    F.ret = t7;
    goto gm_fret;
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
inline __attribute__((aligned(4))) void * gm_f_lane_error_72hoonn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_lane_error_72hoonn F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* opn */
    gm_b16_8 gm_l2; /* what */
    gm_t88rcucg1b7uk gm_l3; /* vt */
    gm_tl874t2atnlh3 gm_l4; /* span */
    GM_STACK_CHECK(&F, 268u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l4;
    gm_b16_8 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    void * t6 = gm_l0;
    gm_t88rcucg1b7uk t7 = gm_l3;
    gm_b16_8 t8 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tfeab279c16rr t9;
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 32), t8);
    gm_b16_8 t10 = gm_f_format_ima6g5u((void *)NULL, cx, NULL, &t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
    gm_b0_1 t12 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t2, t3, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 384));
    gm_tl874t2atnlh3 t15 = gm_l4;
    void * t16 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t16;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_lane_error_72hoonn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_lane_error_72hoonn F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* opn */
    gm_b16_8 gm_l2; /* what */
    gm_t88rcucg1b7uk gm_l3; /* vt */
    gm_tl874t2atnlh3 gm_l4; /* span */
    GM_STACK_CHECK(&F, 268u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l4;
    gm_b16_8 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    void * t6 = gm_l0;
    gm_t88rcucg1b7uk t7 = gm_l3;
    gm_b16_8 t8 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tfeab279c16rr t9;
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 32), t8);
    gm_b16_8 t10 = gm_f_format_ima6g5u_sso7d0d((void *)NULL, cx, NULL, &t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
    gm_b0_1 t12 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t2, t3, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 384));
    gm_tl874t2atnlh3 t15 = gm_l4;
    void * t16 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t16;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_lane_needs_a6gcpil(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_lane_needs_a6gcpil F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* n */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    gm_b16_8 gm_l3; /* what */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_t88rcucg1b7uk gm_l5; /* lane */
    GM_STACK_CHECK(&F, 405u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tb7u19loo3j87 gm_l6;
    gm_tlcm4lvu3g1a8 gm_l7;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
        void * t4 = (void *)(((uint8_t *)t3) + 8);
        gm_t88rcucg1b7uk t5 = gm_l2;
        gm_f_vector_parts_crrfopm((void *)&gm_l6, t4, GM_CONV(gm_csguankko4lmhd, t5));
    }
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
    if (!t6) gm_trap("unwrap of null", gm_src7u9cfdjh7s0n, 118, 13);
    gm_tlcm4lvu3g1a8 t7 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l6));
    gm_l7 = t7;
    gm_t88rcucg1b7uk t8 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
    gm_l5 = t8;
    {
        void * t9 = gm_l0;
        gm_tl874t2atnlh3 t10 = gm_l4;
        gm_b16_8 t11 = gm_l1;
        gm_b16_8 t12 = gm_l3;
        void * t13 = gm_l0;
        gm_t88rcucg1b7uk t14 = gm_l2;
        gm_b16_8 t15 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t16 = gm_l0;
        gm_t88rcucg1b7uk t17 = gm_l5;
        gm_b16_8 t18 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t0uuhaljsf410 t19;
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 0), t11);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 16), t12);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 32), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 48), t18);
        gm_b16_8 t20 = gm_f_format_0gvqkke((void *)NULL, cx, NULL, &t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
        gm_b0_1 t22 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t9, t10, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t23 = gm_l0;
    void * t24 = GM_LD(void *, (((uint8_t *)t23) + 384));
    gm_tl874t2atnlh3 t25 = gm_l4;
    void * t26 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t26;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_lane_needs_a6gcpil_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_lane_needs_a6gcpil F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* n */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    gm_b16_8 gm_l3; /* what */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_t88rcucg1b7uk gm_l5; /* lane */
    GM_STACK_CHECK(&F, 405u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tb7u19loo3j87 gm_l6;
    gm_tlcm4lvu3g1a8 gm_l7;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
        void * t4 = (void *)(((uint8_t *)t3) + 8);
        gm_t88rcucg1b7uk t5 = gm_l2;
        gm_f_vector_parts_crrfopm((void *)&gm_l6, t4, GM_CONV(gm_csguankko4lmhd, t5));
    }
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
    if (!t6) gm_trap("unwrap of null", gm_src7u9cfdjh7s0n, 118, 13);
    gm_tlcm4lvu3g1a8 t7 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l6));
    gm_l7 = t7;
    gm_t88rcucg1b7uk t8 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
    gm_l5 = t8;
    {
        void * t9 = gm_l0;
        gm_tl874t2atnlh3 t10 = gm_l4;
        gm_b16_8 t11 = gm_l1;
        gm_b16_8 t12 = gm_l3;
        void * t13 = gm_l0;
        gm_t88rcucg1b7uk t14 = gm_l2;
        gm_b16_8 t15 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t16 = gm_l0;
        gm_t88rcucg1b7uk t17 = gm_l5;
        gm_b16_8 t18 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t0uuhaljsf410 t19;
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 0), t11);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 16), t12);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 32), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 48), t18);
        gm_b16_8 t20 = gm_f_format_0gvqkke_sso7d0d((void *)NULL, cx, NULL, &t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
        gm_b0_1 t22 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t9, t10, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t23 = gm_l0;
    void * t24 = GM_LD(void *, (((uint8_t *)t23) + 384));
    gm_tl874t2atnlh3 t25 = gm_l4;
    void * t26 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t26;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_mask_ty_cj7ln0g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
extern __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_mask_ty_cj7ln0g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_shuffle_index_atl9l9i(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3, uint8_t a4) {
    struct gm_fr_shuffle_index_atl9l9i F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    uint64_t gm_l3; /* len */
    uint8_t gm_l4; /* two */
    void * gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* usize_t */
    gm_tf5srh4mp4b3i gm_l7; /* k */
    uint8_t gm_l8; /* int_ok */
    gm_t88rcucg1b7uk gm_l10; /* t */
    gm_tl874t2atnlh3 gm_l11; /* at */
    void * gm_l12; /* cell */
    unsigned __int128 gm_l13; /* n */
    gm_b16_8 gm_l14; /* which */
    uint64_t gm_l15; /* x */
    GM_STACK_CHECK(&F, 1335u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_t9qkh0rsooc8d gm_l19;
    void * gm_l20;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_l5 = t22;
    void * t23 = gm_l5;
    gm_t88rcucg1b7uk t24 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t24;
    gm_tf5srh4mp4b3i t25;
    memset(&t25, 0, sizeof t25);
    gm_l7 = t25;
    gm_l8 = ((uint8_t)0);
    void * t26 = gm_l1;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
            if (!t28) {
                goto gm_lb2;
            }
            gm_l17 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l17 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 355, 8);
    }
gm_lb1:;
    uint8_t t29 = gm_l17;
    if (t29) {
        void * t30 = gm_l0;
        void * t31 = (void *)(((uint8_t *)t30) + 440);
        void * t32 = gm_l5;
        void * t33 = gm_l1;
        gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t33));
        gm_t88rcucg1b7uk t35 = gm_l6;
        gm_t9qkh0rsooc8d t36 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t31, t32, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l19 = t36;
        {
            {
                uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                if (t37) {
                    goto gm_lb5;
                }
                gm_l18 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l18 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 355, 42);
        }
gm_lb4:;
        uint8_t t38 = gm_l18;
        uint8_t t39 = (uint8_t)!t38;
        gm_l8 = t39;
    }
    uint8_t t40 = gm_l8;
    if (t40) {
        {
            {
                {
                    void * t41 = gm_l1;
                    uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t41) + 8) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)0ULL));
                    if (!t43) {
                        goto gm_lb8;
                    }
                    memmove(((uint8_t *)&F.l9), ((((uint8_t *)t41) + 8) + 8), 48);
                }
                {
                    gm_tf5srh4mp4b3i t44 = gm_f_to_u64_m01t1da(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l9)));
                    gm_l7 = t44;
                }
                goto gm_lb7;
            }
gm_lb8:;
            gm_tf5srh4mp4b3i t45;
            memset(&t45, 0, sizeof t45);
            F.ret = t45;
            goto gm_fret;
        }
gm_lb7:;
    } else {
        void * t46 = gm_l5;
        void * t47 = gm_l1;
        gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t47));
        uint8_t t49 = gm_f_is_error_8k27gd1(t46, GM_CONV(gm_csguankko4lmhd, t48));
        if (t49) {
            gm_tf5srh4mp4b3i t50;
            memset(&t50, 0, sizeof t50);
            F.ret = t50;
            goto gm_fret;
        } else {
            void * t51 = gm_l0;
            void * t52 = (void *)(((uint8_t *)t51) + 440);
            void * t53 = gm_l0;
            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 384));
            void * t55 = gm_l1;
            gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t55));
            gm_t88rcucg1b7uk t57 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t52, t54, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t88rcucg1b7uk t58 = gm_l6;
            uint8_t t59 = (!gm_eq9m6mvtmgde(((uint8_t *)&t57), ((uint8_t *)&t58)));
            if (t59) {
                void * t60 = gm_l0;
                void * t61 = (void *)(((uint8_t *)t60) + 440);
                void * t62 = gm_l0;
                void * t63 = GM_LD(void *, (((uint8_t *)t62) + 384));
                void * t64 = gm_l1;
                gm_t88rcucg1b7uk t65 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t64));
                gm_t88rcucg1b7uk t66 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t61, t63, t65);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t66;
                void * t67 = gm_l0;
                void * t68 = gm_l1;
                gm_tl874t2atnlh3 t69 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t68) + 72));
                void * t70 = gm_l0;
                gm_t88rcucg1b7uk t71 = gm_l10;
                gm_b16_8 t72 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t70, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t73;
                GM_ST(gm_b16_8, ((uint8_t *)&t73 + 0), t72);
                gm_b16_8 t74 = gm_f_format_jrngvku((void *)NULL, cx, NULL, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
                gm_b0_1 t76 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t67, t69, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tf5srh4mp4b3i t77;
                memset(&t77, 0, sizeof t77);
                F.ret = t77;
                goto gm_fret;
            } else {
                {
                    {
                        void * t78 = gm_l1;
                        uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t78) + 8) + 0));
                        uint8_t t80 = (uint8_t)(t79 == ((uint8_t)14ULL));
                        if (!t80) {
                            goto gm_lb10;
                        }
                        gm_tl874t2atnlh3 t81 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t78) + 8) + 8) + 16));
                        gm_l11 = t81;
                        {
                            {
                                void * t82 = gm_l0;
                                void * t83 = GM_LD(void *, (((uint8_t *)t82) + 384));
                                gm_tl874t2atnlh3 t84 = gm_l11;
                                void * t85 = gm_l1;
                                gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t85));
                                void * t87 = gm_f_const_value_fr4coi4((void *)NULL, cx, NULL, t83, t84, t86);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l20 = t87;
                                uint8_t t88 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l20)) != 0);
                                if (!t88) {
                                    goto gm_lb12;
                                }
                                void * t89 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                gm_l12 = t89;
                                {
                                    {
                                        void * t90 = gm_l12;
                                        uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)t90) + 0));
                                        uint8_t t92 = (uint8_t)(t91 == ((uint8_t)0ULL));
                                        if (!t92) {
                                            goto gm_lb14;
                                        }
                                        unsigned __int128 t93 = GM_LD(unsigned __int128, (((uint8_t *)t90) + 16));
                                        gm_l13 = t93;
                                        unsigned __int128 t94 = gm_l13;
                                        gm_tf5srh4mp4b3i t95;
                                        uint64_t t96 = (uint64_t)t94;
                                        gm_tf5srh4mp4b3i t97;
                                        GM_ST(uint8_t, (uint8_t *)&t97 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t97 + 10, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t97 + 12, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t97), t96);
                                        ((uint8_t *)&t97)[8] = 1;
                                        gm_tf5srh4mp4b3i t98;
                                        memset(&t98, 0, sizeof t98);
                                        t95 = ((unsigned __int128)(t94) <= (((unsigned __int128)0ULL << 64) | 18446744073709551615ULL)) ? t97 : t98;
                                        gm_l7 = t95;
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                goto gm_lb11;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                }
gm_lb9:;
            }
        }
    }
    uint8_t t99 = gm_l4;
    if (t99) {
        void * t100 = gm_l0;
        gm_t88rcucg1b7uk t101 = gm_l2;
        gm_b16_8 t102 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t100, t101);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t103 = gm_l3;
        uint64_t x106 = t103;
        uint64_t r104 = (uint64_t)(x106 - ((uint64_t)1ULL)); bool o105 = r104 > x106;
        if (o105) gm_trap("integer overflow in `-`", gm_src7u9cfdjh7s0n, 370, 106);
        uint64_t t107 = r104;
        gm_t3877pk7lv748 t108;
        GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t102);
        GM_ST(uint64_t, ((uint8_t *)&t108 + 16), t107);
        gm_b16_8 t109 = gm_f_format_mpg78oo((void *)NULL, cx, NULL, &t108);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
        gm_l14 = t110;
    } else {
        void * t111 = gm_l0;
        gm_t88rcucg1b7uk t112 = gm_l2;
        gm_b16_8 t113 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t111, t112);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t114 = gm_l3;
        uint64_t x117 = t114;
        uint64_t r115 = (uint64_t)(x117 - ((uint64_t)1ULL)); bool o116 = r115 > x117;
        if (o116) gm_trap("integer overflow in `-`", gm_src7u9cfdjh7s0n, 370, 170);
        uint64_t t118 = r115;
        gm_t3877pk7lv748 t119;
        GM_ST(gm_b16_8, ((uint8_t *)&t119 + 0), t113);
        GM_ST(uint64_t, ((uint8_t *)&t119 + 16), t118);
        gm_b16_8 t120 = gm_f_format_3ctg94v((void *)NULL, cx, NULL, &t119);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&t120));
        gm_l14 = t121;
    }
    {
        {
            uint8_t t122 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
            if (!t122) {
                goto gm_lb16;
            }
            uint64_t t123 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
            gm_l15 = t123;
            uint64_t t124 = gm_l15;
            uint64_t t125 = gm_l3;
            uint8_t t126 = (t124 >= t125);
            if (t126) {
                void * t127 = gm_l0;
                void * t128 = gm_l1;
                gm_tl874t2atnlh3 t129 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t128) + 72));
                uint64_t t130 = gm_l15;
                gm_b16_8 t131 = gm_l14;
                gm_tf1bjg81u0glv t132;
                GM_ST(uint64_t, ((uint8_t *)&t132 + 0), t130);
                GM_ST(gm_b16_8, ((uint8_t *)&t132 + 8), t131);
                gm_b16_8 t133 = gm_f_format_pj28nou((void *)NULL, cx, NULL, &t132);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&t133));
                gm_b0_1 t135 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t127, t129, t134);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tf5srh4mp4b3i t136;
                memset(&t136, 0, sizeof t136);
                F.ret = t136;
                goto gm_fret;
            }
            uint64_t t137 = gm_l15;
            gm_tf5srh4mp4b3i t138;
            GM_ST(uint8_t, (uint8_t *)&t138 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t138 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t138 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t138), t137);
            ((uint8_t *)&t138)[8] = 1;
            F.ret = t138;
            goto gm_fret;
        }
gm_lb16:;
    }
gm_lb15:;
    {
        {
            {
                void * t139 = gm_l1;
                uint8_t t140 = GM_LD(uint8_t, ((((uint8_t *)t139) + 8) + 0));
                uint8_t t141 = (uint8_t)(t140 == ((uint8_t)0ULL));
                if (!t141) {
                    goto gm_lb18;
                }
                memmove(((uint8_t *)&F.l16), ((((uint8_t *)t139) + 8) + 8), 48);
            }
            {
                void * t142 = gm_l0;
                void * t143 = gm_l1;
                gm_tl874t2atnlh3 t144 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t143) + 72));
                gm_b16_8 t145 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l16)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t146 = gm_l14;
                gm_t6j6smj7qoctu t147;
                GM_ST(gm_b16_8, ((uint8_t *)&t147 + 0), t145);
                GM_ST(gm_b16_8, ((uint8_t *)&t147 + 16), t146);
                gm_b16_8 t148 = gm_f_format_nnfoc79((void *)NULL, cx, NULL, &t147);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&t148));
                gm_b0_1 t150 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t142, t144, t149);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_tf5srh4mp4b3i t151;
            memset(&t151, 0, sizeof t151);
            F.ret = t151;
            goto gm_fret;
        }
gm_lb18:;
    }
gm_lb17:;
    void * t152 = gm_l0;
    void * t153 = gm_l1;
    gm_tl874t2atnlh3 t154 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t153) + 72));
    gm_b16_8 t155;
    GM_ST(void *, (uint8_t *)&t155, (void *)(gm_skdalh0o0hret));
    GM_ST(uintptr_t, (uint8_t *)&t155 + 8, (uintptr_t)(58));
    gm_b0_1 t156 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t152, t154, t155);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tf5srh4mp4b3i t157;
    memset(&t157, 0, sizeof t157);
    F.ret = t157;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_shuffle_index_atl9l9i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3, uint8_t a4) {
    struct gm_fr_shuffle_index_atl9l9i F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    uint64_t gm_l3; /* len */
    uint8_t gm_l4; /* two */
    void * gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* usize_t */
    gm_tf5srh4mp4b3i gm_l7; /* k */
    uint8_t gm_l8; /* int_ok */
    gm_t88rcucg1b7uk gm_l10; /* t */
    gm_tl874t2atnlh3 gm_l11; /* at */
    void * gm_l12; /* cell */
    unsigned __int128 gm_l13; /* n */
    gm_b16_8 gm_l14; /* which */
    uint64_t gm_l15; /* x */
    GM_STACK_CHECK(&F, 1335u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_t9qkh0rsooc8d gm_l19;
    void * gm_l20;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_l5 = t22;
    void * t23 = gm_l5;
    gm_t88rcucg1b7uk t24 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t24;
    gm_tf5srh4mp4b3i t25;
    memset(&t25, 0, sizeof t25);
    gm_l7 = t25;
    gm_l8 = ((uint8_t)0);
    void * t26 = gm_l1;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
            if (!t28) {
                goto gm_lb2;
            }
            gm_l17 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l17 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 355, 8);
    }
gm_lb1:;
    uint8_t t29 = gm_l17;
    if (t29) {
        void * t30 = gm_l0;
        void * t31 = (void *)(((uint8_t *)t30) + 440);
        void * t32 = gm_l5;
        void * t33 = gm_l1;
        gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t33));
        gm_t88rcucg1b7uk t35 = gm_l6;
        gm_t9qkh0rsooc8d t36 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t31, t32, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l19 = t36;
        {
            {
                uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                if (t37) {
                    goto gm_lb5;
                }
                gm_l18 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l18 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 355, 42);
        }
gm_lb4:;
        uint8_t t38 = gm_l18;
        uint8_t t39 = (uint8_t)!t38;
        gm_l8 = t39;
    }
    uint8_t t40 = gm_l8;
    if (t40) {
        {
            {
                {
                    void * t41 = gm_l1;
                    uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t41) + 8) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)0ULL));
                    if (!t43) {
                        goto gm_lb8;
                    }
                    memmove(((uint8_t *)&F.l9), ((((uint8_t *)t41) + 8) + 8), 48);
                }
                {
                    gm_tf5srh4mp4b3i t44 = gm_f_to_u64_m01t1da(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l9)));
                    gm_l7 = t44;
                }
                goto gm_lb7;
            }
gm_lb8:;
            gm_tf5srh4mp4b3i t45;
            memset(&t45, 0, sizeof t45);
            F.ret = t45;
            goto gm_fret;
        }
gm_lb7:;
    } else {
        void * t46 = gm_l5;
        void * t47 = gm_l1;
        gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t47));
        uint8_t t49 = gm_f_is_error_8k27gd1(t46, GM_CONV(gm_csguankko4lmhd, t48));
        if (t49) {
            gm_tf5srh4mp4b3i t50;
            memset(&t50, 0, sizeof t50);
            F.ret = t50;
            goto gm_fret;
        } else {
            void * t51 = gm_l0;
            void * t52 = (void *)(((uint8_t *)t51) + 440);
            void * t53 = gm_l0;
            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 384));
            void * t55 = gm_l1;
            gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t55));
            gm_t88rcucg1b7uk t57 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t52, t54, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t88rcucg1b7uk t58 = gm_l6;
            uint8_t t59 = (!gm_eq9m6mvtmgde(((uint8_t *)&t57), ((uint8_t *)&t58)));
            if (t59) {
                void * t60 = gm_l0;
                void * t61 = (void *)(((uint8_t *)t60) + 440);
                void * t62 = gm_l0;
                void * t63 = GM_LD(void *, (((uint8_t *)t62) + 384));
                void * t64 = gm_l1;
                gm_t88rcucg1b7uk t65 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t64));
                gm_t88rcucg1b7uk t66 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t61, t63, t65);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t66;
                void * t67 = gm_l0;
                void * t68 = gm_l1;
                gm_tl874t2atnlh3 t69 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t68) + 72));
                void * t70 = gm_l0;
                gm_t88rcucg1b7uk t71 = gm_l10;
                gm_b16_8 t72 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t70, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t73;
                GM_ST(gm_b16_8, ((uint8_t *)&t73 + 0), t72);
                gm_b16_8 t74 = gm_f_format_jrngvku_sso7d0d((void *)NULL, cx, NULL, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
                gm_b0_1 t76 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t67, t69, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tf5srh4mp4b3i t77;
                memset(&t77, 0, sizeof t77);
                F.ret = t77;
                goto gm_fret;
            } else {
                {
                    {
                        void * t78 = gm_l1;
                        uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t78) + 8) + 0));
                        uint8_t t80 = (uint8_t)(t79 == ((uint8_t)14ULL));
                        if (!t80) {
                            goto gm_lb10;
                        }
                        gm_tl874t2atnlh3 t81 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t78) + 8) + 8) + 16));
                        gm_l11 = t81;
                        {
                            {
                                void * t82 = gm_l0;
                                void * t83 = GM_LD(void *, (((uint8_t *)t82) + 384));
                                gm_tl874t2atnlh3 t84 = gm_l11;
                                void * t85 = gm_l1;
                                gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t85));
                                void * t87 = gm_f_const_value_fr4coi4_sso7d0d((void *)NULL, cx, NULL, t83, t84, t86);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l20 = t87;
                                uint8_t t88 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l20)) != 0);
                                if (!t88) {
                                    goto gm_lb12;
                                }
                                void * t89 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                gm_l12 = t89;
                                {
                                    {
                                        void * t90 = gm_l12;
                                        uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)t90) + 0));
                                        uint8_t t92 = (uint8_t)(t91 == ((uint8_t)0ULL));
                                        if (!t92) {
                                            goto gm_lb14;
                                        }
                                        unsigned __int128 t93 = GM_LD(unsigned __int128, (((uint8_t *)t90) + 16));
                                        gm_l13 = t93;
                                        unsigned __int128 t94 = gm_l13;
                                        gm_tf5srh4mp4b3i t95;
                                        uint64_t t96 = (uint64_t)t94;
                                        gm_tf5srh4mp4b3i t97;
                                        GM_ST(uint8_t, (uint8_t *)&t97 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t97 + 10, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t97 + 12, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t97), t96);
                                        ((uint8_t *)&t97)[8] = 1;
                                        gm_tf5srh4mp4b3i t98;
                                        memset(&t98, 0, sizeof t98);
                                        t95 = ((unsigned __int128)(t94) <= (((unsigned __int128)0ULL << 64) | 18446744073709551615ULL)) ? t97 : t98;
                                        gm_l7 = t95;
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                goto gm_lb11;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                }
gm_lb9:;
            }
        }
    }
    uint8_t t99 = gm_l4;
    if (t99) {
        void * t100 = gm_l0;
        gm_t88rcucg1b7uk t101 = gm_l2;
        gm_b16_8 t102 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t100, t101);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t103 = gm_l3;
        uint64_t x106 = t103;
        uint64_t r104 = (uint64_t)(x106 - ((uint64_t)1ULL)); bool o105 = r104 > x106;
        if (o105) gm_trap("integer overflow in `-`", gm_src7u9cfdjh7s0n, 370, 106);
        uint64_t t107 = r104;
        gm_t3877pk7lv748 t108;
        GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t102);
        GM_ST(uint64_t, ((uint8_t *)&t108 + 16), t107);
        gm_b16_8 t109 = gm_f_format_mpg78oo_sso7d0d((void *)NULL, cx, NULL, &t108);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
        gm_l14 = t110;
    } else {
        void * t111 = gm_l0;
        gm_t88rcucg1b7uk t112 = gm_l2;
        gm_b16_8 t113 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t111, t112);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t114 = gm_l3;
        uint64_t x117 = t114;
        uint64_t r115 = (uint64_t)(x117 - ((uint64_t)1ULL)); bool o116 = r115 > x117;
        if (o116) gm_trap("integer overflow in `-`", gm_src7u9cfdjh7s0n, 370, 170);
        uint64_t t118 = r115;
        gm_t3877pk7lv748 t119;
        GM_ST(gm_b16_8, ((uint8_t *)&t119 + 0), t113);
        GM_ST(uint64_t, ((uint8_t *)&t119 + 16), t118);
        gm_b16_8 t120 = gm_f_format_3ctg94v_sso7d0d((void *)NULL, cx, NULL, &t119);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&t120));
        gm_l14 = t121;
    }
    {
        {
            uint8_t t122 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
            if (!t122) {
                goto gm_lb16;
            }
            uint64_t t123 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
            gm_l15 = t123;
            uint64_t t124 = gm_l15;
            uint64_t t125 = gm_l3;
            uint8_t t126 = (t124 >= t125);
            if (t126) {
                void * t127 = gm_l0;
                void * t128 = gm_l1;
                gm_tl874t2atnlh3 t129 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t128) + 72));
                uint64_t t130 = gm_l15;
                gm_b16_8 t131 = gm_l14;
                gm_tf1bjg81u0glv t132;
                GM_ST(uint64_t, ((uint8_t *)&t132 + 0), t130);
                GM_ST(gm_b16_8, ((uint8_t *)&t132 + 8), t131);
                gm_b16_8 t133 = gm_f_format_pj28nou_sso7d0d((void *)NULL, cx, NULL, &t132);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&t133));
                gm_b0_1 t135 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t127, t129, t134);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tf5srh4mp4b3i t136;
                memset(&t136, 0, sizeof t136);
                F.ret = t136;
                goto gm_fret;
            }
            uint64_t t137 = gm_l15;
            gm_tf5srh4mp4b3i t138;
            GM_ST(uint8_t, (uint8_t *)&t138 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t138 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t138 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t138), t137);
            ((uint8_t *)&t138)[8] = 1;
            F.ret = t138;
            goto gm_fret;
        }
gm_lb16:;
    }
gm_lb15:;
    {
        {
            {
                void * t139 = gm_l1;
                uint8_t t140 = GM_LD(uint8_t, ((((uint8_t *)t139) + 8) + 0));
                uint8_t t141 = (uint8_t)(t140 == ((uint8_t)0ULL));
                if (!t141) {
                    goto gm_lb18;
                }
                memmove(((uint8_t *)&F.l16), ((((uint8_t *)t139) + 8) + 8), 48);
            }
            {
                void * t142 = gm_l0;
                void * t143 = gm_l1;
                gm_tl874t2atnlh3 t144 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t143) + 72));
                gm_b16_8 t145 = gm_f_to_decimal_8bshn5b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l16)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t146 = gm_l14;
                gm_t6j6smj7qoctu t147;
                GM_ST(gm_b16_8, ((uint8_t *)&t147 + 0), t145);
                GM_ST(gm_b16_8, ((uint8_t *)&t147 + 16), t146);
                gm_b16_8 t148 = gm_f_format_nnfoc79_sso7d0d((void *)NULL, cx, NULL, &t147);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&t148));
                gm_b0_1 t150 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t142, t144, t149);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_tf5srh4mp4b3i t151;
            memset(&t151, 0, sizeof t151);
            F.ret = t151;
            goto gm_fret;
        }
gm_lb18:;
    }
gm_lb17:;
    void * t152 = gm_l0;
    void * t153 = gm_l1;
    gm_tl874t2atnlh3 t154 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t153) + 72));
    gm_b16_8 t155;
    GM_ST(void *, (uint8_t *)&t155, (void *)(gm_skdalh0o0hret));
    GM_ST(uintptr_t, (uint8_t *)&t155 + 8, (uintptr_t)(58));
    gm_b0_1 t156 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t152, t154, t155);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tf5srh4mp4b3i t157;
    memset(&t157, 0, sizeof t157);
    F.ret = t157;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_vector_binary_bicu7u0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_vector_binary_bicu7u0 F;
    void * gm_l0; /* cx */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    void * gm_l2; /* lhs */
    void * gm_l3; /* rhs */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* vt */
    gm_tlcm4lvu3g1a8 gm_l7; /* parts */
    gm_t88rcucg1b7uk gm_l8; /* lane */
    gm_b16_8 gm_l9; /* opn */
    void * gm_l10; /* r */
    gm_t88rcucg1b7uk gm_l11; /* t */
    gm_t9qkh0rsooc8d gm_l12; /* f */
    gm_ts6oqppjh0ba3 gm_l13; /* top */
    void * gm_l14; /* r */
    gm_t88rcucg1b7uk gm_l15; /* rt */
    gm_b16_8 gm_l16; /* hint */
    uint8_t gm_l17; /* lane_int */
    uint8_t gm_l18; /* lane_float */
    uint8_t gm_l19; /* numeric */
    gm_b16_8 gm_l20; /* m */
    gm_t9qkh0rsooc8d gm_l21; /* f */
    gm_t9qkh0rsooc8d gm_l22; /* f */
    gm_t9qkh0rsooc8d gm_l23; /* f */
    gm_ts6oqppjh0ba3 gm_l24; /* top */
    gm_ts6oqppjh0ba3 gm_l25; /* top */
    GM_STACK_CHECK(&F, 2891u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tb7u19loo3j87 gm_l26;
    uint8_t gm_l27;
    {
        void * t56 = gm_l0;
        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 384));
        void * t58 = (void *)(((uint8_t *)t57) + 8);
        gm_l5 = t58;
        void * t59 = gm_l0;
        void * t60 = (void *)(((uint8_t *)t59) + 440);
        void * t61 = gm_l0;
        void * t62 = GM_LD(void *, (((uint8_t *)t61) + 384));
        void * t63 = gm_l2;
        gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t63));
        gm_t88rcucg1b7uk t65 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t60, t62, t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t65;
        void * t66 = gm_l5;
        gm_t88rcucg1b7uk t67 = gm_l6;
        gm_f_vector_parts_crrfopm((void *)&gm_l26, t66, GM_CONV(gm_csguankko4lmhd, t67));
        uint8_t t68 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
        if (t68) {
            gm_tlcm4lvu3g1a8 t69 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l26));
            gm_l7 = t69;
        } else {
            void * t70 = gm_l0;
            void * t71 = GM_LD(void *, (((uint8_t *)t70) + 384));
            gm_tl874t2atnlh3 t72 = gm_l4;
            void * t73 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t71, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t73;
            goto gm_fret;
        }
        gm_t88rcucg1b7uk t74 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
        gm_l8 = t74;
        gm_ts6oqppjh0ba3 t75 = gm_l1;
        gm_b16_8 t76 = gm_f_binop_text_0ljfc0r(t75);
        gm_l9 = t76;
        {
            {
                {
                    {
                        uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t78 = (uint8_t)(t77 == ((uint8_t)20ULL));
                        if (!t78) {
                            goto gm_lb4;
                        }
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t80 = (uint8_t)(t79 == ((uint8_t)21ULL));
                        if (!t80) {
                            goto gm_lb5;
                        }
                        goto gm_lb3;
                    }
gm_lb5:;
                    goto gm_lb2;
                }
gm_lb3:;
                void * t81 = gm_l0;
                void * t82 = gm_l3;
                gm_tkn42u7na3t81 t83;
                memset(&t83, 0, sizeof t83);
                void * t84 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t81, t82, t83);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t85 = gm_l0;
                gm_tl874t2atnlh3 t86 = gm_l4;
                gm_b16_8 t87 = gm_l9;
                gm_tnpifv20irnph t88;
                GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t87);
                gm_b16_8 t89 = gm_f_format_frnomph((void *)NULL, cx, NULL, t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
                gm_b0_1 t91 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t85, t86, t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t92 = gm_l0;
                void * t93 = GM_LD(void *, (((uint8_t *)t92) + 384));
                gm_tl874t2atnlh3 t94 = gm_l4;
                void * t95 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t93, t94);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t95;
                goto gm_fret;
            }
gm_lb2:;
            {
                {
                    {
                        uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t97 = (uint8_t)(t96 == ((uint8_t)14ULL));
                        if (!t97) {
                            goto gm_lb8;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    {
                        uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t99 = (uint8_t)(t98 == ((uint8_t)15ULL));
                        if (!t99) {
                            goto gm_lb9;
                        }
                        goto gm_lb7;
                    }
gm_lb9:;
                    {
                        uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t101 = (uint8_t)(t100 == ((uint8_t)10ULL));
                        if (!t101) {
                            goto gm_lb10;
                        }
                        goto gm_lb7;
                    }
gm_lb10:;
                    {
                        uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t103 = (uint8_t)(t102 == ((uint8_t)11ULL));
                        if (!t103) {
                            goto gm_lb11;
                        }
                        goto gm_lb7;
                    }
gm_lb11:;
                    goto gm_lb6;
                }
gm_lb7:;
                void * t104 = gm_l0;
                void * t105 = gm_l3;
                gm_tkn42u7na3t81 t106;
                memset(&t106, 0, sizeof t106);
                void * t107 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t104, t105, t106);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t108 = gm_l0;
                gm_tl874t2atnlh3 t109 = gm_l4;
                gm_b16_8 t110 = gm_l9;
                gm_tnpifv20irnph t111;
                GM_ST(gm_b16_8, ((uint8_t *)&t111 + 0), t110);
                gm_b16_8 t112 = gm_f_format_7r64gap((void *)NULL, cx, NULL, t111);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
                gm_b0_1 t114 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t108, t109, t113);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t115 = gm_l0;
                void * t116 = GM_LD(void *, (((uint8_t *)t115) + 384));
                gm_tl874t2atnlh3 t117 = gm_l4;
                void * t118 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t116, t117);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t118;
                goto gm_fret;
            }
gm_lb6:;
            {
                {
                    {
                        uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t120 = (uint8_t)(t119 == ((uint8_t)3ULL));
                        if (!t120) {
                            goto gm_lb14;
                        }
                        goto gm_lb13;
                    }
gm_lb14:;
                    {
                        uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t122 = (uint8_t)(t121 == ((uint8_t)6ULL));
                        if (!t122) {
                            goto gm_lb15;
                        }
                        goto gm_lb13;
                    }
gm_lb15:;
                    goto gm_lb12;
                }
gm_lb13:;
                void * t123 = gm_l0;
                void * t124 = gm_l3;
                gm_tkn42u7na3t81 t125;
                memset(&t125, 0, sizeof t125);
                void * t126 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t123, t124, t125);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t126;
                void * t127 = gm_l5;
                gm_t88rcucg1b7uk t128 = gm_l8;
                uint8_t t129 = gm_f_is_integer_8d4f9ek(t127, GM_CONV(gm_csguankko4lmhd, t128));
                uint8_t t130 = (uint8_t)!t129;
                if (t130) {
                    void * t131 = gm_l0;
                    gm_tl874t2atnlh3 t132 = gm_l4;
                    gm_b16_8 t133 = gm_l9;
                    void * t134 = gm_l0;
                    gm_t88rcucg1b7uk t135 = gm_l6;
                    gm_b16_8 t136 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t134, t135);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t6j6smj7qoctu t137;
                    GM_ST(gm_b16_8, ((uint8_t *)&t137 + 0), t133);
                    GM_ST(gm_b16_8, ((uint8_t *)&t137 + 16), t136);
                    gm_b16_8 t138 = gm_f_format_q2uenf3((void *)NULL, cx, NULL, &t137);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&t138));
                    gm_b0_1 t140 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t131, t132, t139);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t141 = gm_l0;
                    void * t142 = GM_LD(void *, (((uint8_t *)t141) + 384));
                    gm_tl874t2atnlh3 t143 = gm_l4;
                    void * t144 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t142, t143);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t144;
                    goto gm_fret;
                }
                gm_ts6oqppjh0ba3 t145 = gm_l1;
                gm_t9qkh0rsooc8d t146;
                GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)3ULL));
                uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&t145) + 0));
                uint8_t t148 = (uint8_t)(t147 == ((uint8_t)3ULL));
                if (t148) {
                    gm_t9qkh0rsooc8d t149 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t145) + 1));
                    t148 = (uint8_t)gm_eqehhdtpeti1(((uint8_t *)&t149), ((uint8_t *)&t146));
                }
                uint8_t t150 = (uint8_t)(t148);
                gm_ts6oqppjh0ba3 t151;
                GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)3ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t151 + 1), t146);
                if (t150) {
                    void * t152 = gm_l0;
                    gm_tl874t2atnlh3 t153 = gm_l4;
                    gm_b16_8 t154;
                    GM_ST(void *, (uint8_t *)&t154, (void *)(gm_st4t0ufodvddp));
                    GM_ST(uintptr_t, (uint8_t *)&t154 + 8, (uintptr_t)(58));
                    gm_b0_1 t155 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t152, t153, t154);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t156 = gm_l0;
                    void * t157 = GM_LD(void *, (((uint8_t *)t156) + 384));
                    gm_tl874t2atnlh3 t158 = gm_l4;
                    void * t159 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t157, t158);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t159;
                    goto gm_fret;
                }
                {
                    {
                        void * t160 = gm_l0;
                        void * t161 = (void *)(((uint8_t *)t160) + 440);
                        void * t162 = gm_l5;
                        void * t163 = gm_l10;
                        gm_t88rcucg1b7uk t164 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t163));
                        gm_t9qkh0rsooc8d t165;
                        GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)1ULL));
                        uint8_t t166 = gm_f_require_unsigned_0fhlknt((void *)NULL, cx, NULL, t161, t162, t164, t165);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t167 = (uint8_t)!t166;
                        if (!t167) {
                            goto gm_lb17;
                        }
                        void * t168 = gm_l5;
                        void * t169 = gm_l10;
                        gm_t88rcucg1b7uk t170 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t169));
                        uint8_t t171 = gm_f_is_error_8k27gd1(t168, GM_CONV(gm_csguankko4lmhd, t170));
                        uint8_t t172 = (uint8_t)!t171;
                        if (!t172) {
                            goto gm_lb17;
                        }
                        void * t173 = gm_l0;
                        void * t174 = (void *)(((uint8_t *)t173) + 440);
                        void * t175 = gm_l0;
                        void * t176 = GM_LD(void *, (((uint8_t *)t175) + 384));
                        void * t177 = gm_l10;
                        gm_t88rcucg1b7uk t178 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t177));
                        gm_t88rcucg1b7uk t179 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t174, t176, t178);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l11 = t179;
                        void * t180 = gm_l0;
                        void * t181 = gm_l10;
                        gm_tl874t2atnlh3 t182 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t181) + 72));
                        void * t183 = gm_l0;
                        gm_t88rcucg1b7uk t184 = gm_l11;
                        gm_b16_8 t185 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t183, t184);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t186;
                        GM_ST(gm_b16_8, ((uint8_t *)&t186 + 0), t185);
                        gm_b16_8 t187 = gm_f_format_pdashts((void *)NULL, cx, NULL, t186);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&t187));
                        gm_b0_1 t189 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t180, t182, t188);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb16;
                    }
gm_lb17:;
                }
gm_lb16:;
                {
                    {
                        uint8_t t190 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t191 = (uint8_t)(t190 == ((uint8_t)3ULL));
                        if (!t191) {
                            goto gm_lb19;
                        }
                        gm_t9qkh0rsooc8d t192 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                        gm_l12 = t192;
                        gm_t9qkh0rsooc8d t193 = gm_l12;
                        gm_ts6oqppjh0ba3 t194;
                        GM_ST(uint8_t, ((uint8_t *)&t194 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t194 + 1), t193);
                        gm_l13 = t194;
                        goto gm_lb18;
                    }
gm_lb19:;
                    gm_ts6oqppjh0ba3 t195;
                    GM_ST(uint8_t, (uint8_t *)&t195 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)6ULL));
                    gm_l13 = t195;
                }
gm_lb18:;
                {
                    gm_t88rcucg1b7uk t196 = gm_l6;
                    gm_ts6oqppjh0ba3 t197 = gm_l13;
                    void * t198 = gm_l2;
                    void * t199 = gm_l10;
                    gm_trl9d7m1k5lbd t200;
                    GM_ST(uint16_t, (uint8_t *)&t200 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t200 + 4, 0);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t200 + 0), t197);
                    GM_ST(void *, ((uint8_t *)&t200 + 8), t198);
                    GM_ST(void *, ((uint8_t *)&t200 + 16), t199);
                    gm_tl874t2atnlh3 t201 = gm_l4;
                    gm_t2utdmquh0c0o t202;
                    memset(&t202, 0, sizeof t202);
                    GM_ST(uint8_t, ((uint8_t *)&t202 + 0), ((uint8_t)31ULL));
                    GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t202 + 8), t200);
                    void * t203 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t196, &t202, t201);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t203;
                    goto gm_fret;
                }
            }
gm_lb12:;
            {
                goto gm_lb1;
            }
gm_lb20:;
            gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 34, 5);
        }
gm_lb1:;
    }
    {
        void * t204 = gm_l0;
        void * t205 = gm_l3;
        gm_t88rcucg1b7uk t206 = gm_l6;
        gm_tkn42u7na3t81 t207;
        GM_ST(uint8_t, (uint8_t *)&t207 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t207 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t207), t206);
        ((uint8_t *)&t207)[4] = 1;
        void * t208 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t204, t205, t207);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = t208;
        void * t209 = gm_l0;
        void * t210 = (void *)(((uint8_t *)t209) + 440);
        void * t211 = gm_l0;
        void * t212 = GM_LD(void *, (((uint8_t *)t211) + 384));
        void * t213 = gm_l14;
        gm_t88rcucg1b7uk t214 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t213));
        gm_t88rcucg1b7uk t215 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t210, t212, t214);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t215;
        void * t216 = gm_l5;
        gm_t88rcucg1b7uk t217 = gm_l15;
        uint8_t t218 = gm_f_is_error_8k27gd1(t216, GM_CONV(gm_csguankko4lmhd, t217));
        if (t218) {
            void * t219 = gm_l0;
            void * t220 = GM_LD(void *, (((uint8_t *)t219) + 384));
            gm_tl874t2atnlh3 t221 = gm_l4;
            void * t222 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t220, t221);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t222;
            goto gm_fret;
        }
        gm_t88rcucg1b7uk t223 = gm_l15;
        gm_t88rcucg1b7uk t224 = gm_l6;
        uint8_t t225 = (!gm_eq9m6mvtmgde(((uint8_t *)&t223), ((uint8_t *)&t224)));
        if (t225) {
            void * t226 = gm_l5;
            gm_t88rcucg1b7uk t227 = gm_l15;
            uint8_t t228 = gm_f_is_vector_gkq6b88(t226, GM_CONV(gm_csguankko4lmhd, t227));
            if (t228) {
                gm_b16_8 t229;
                GM_ST(void *, (uint8_t *)&t229, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t229 + 8, (uintptr_t)(0));
                gm_l16 = t229;
            } else {
                gm_b16_8 t230;
                GM_ST(void *, (uint8_t *)&t230, (void *)(gm_sfd2b9garkl9u));
                GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(53));
                gm_l16 = t230;
            }
            void * t231 = gm_l0;
            gm_tl874t2atnlh3 t232 = gm_l4;
            gm_b16_8 t233 = gm_l9;
            void * t234 = gm_l0;
            gm_t88rcucg1b7uk t235 = gm_l6;
            gm_b16_8 t236 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t234, t235);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t237 = gm_l0;
            gm_t88rcucg1b7uk t238 = gm_l15;
            gm_b16_8 t239 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t237, t238);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t240 = gm_l16;
            gm_t0uuhaljsf410 t241;
            GM_ST(gm_b16_8, ((uint8_t *)&t241 + 0), t233);
            GM_ST(gm_b16_8, ((uint8_t *)&t241 + 16), t236);
            GM_ST(gm_b16_8, ((uint8_t *)&t241 + 32), t239);
            GM_ST(gm_b16_8, ((uint8_t *)&t241 + 48), t240);
            gm_b16_8 t242 = gm_f_format_pepv3ej((void *)NULL, cx, NULL, &t241);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t243 = GM_LD(gm_b16_8, ((uint8_t *)&t242));
            gm_b0_1 t244 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t231, t232, t243);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t245 = gm_l0;
            void * t246 = GM_LD(void *, (((uint8_t *)t245) + 384));
            gm_tl874t2atnlh3 t247 = gm_l4;
            void * t248 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t246, t247);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t248;
            goto gm_fret;
        }
        void * t249 = gm_l5;
        gm_t88rcucg1b7uk t250 = gm_l8;
        uint8_t t251 = gm_f_is_integer_8d4f9ek(t249, GM_CONV(gm_csguankko4lmhd, t250));
        gm_l17 = t251;
        void * t252 = gm_l5;
        gm_t88rcucg1b7uk t253 = gm_l8;
        uint8_t t254 = gm_f_is_float_3jk89qu(t252, GM_CONV(gm_csguankko4lmhd, t253));
        gm_l18 = t254;
    }
    {
        uint8_t t255 = gm_l17;
        if (t255) {
            gm_l27 = ((uint8_t)1);
        } else {
            uint8_t t256 = gm_l18;
            gm_l27 = t256;
        }
        uint8_t t257 = gm_l27;
        gm_l19 = t257;
        {
            {
                {
                    {
                        uint8_t t258 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t259 = (uint8_t)(t258 == ((uint8_t)16ULL));
                        if (!t259) {
                            goto gm_lb24;
                        }
                        goto gm_lb23;
                    }
gm_lb24:;
                    {
                        uint8_t t260 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t261 = (uint8_t)(t260 == ((uint8_t)17ULL));
                        if (!t261) {
                            goto gm_lb25;
                        }
                        goto gm_lb23;
                    }
gm_lb25:;
                    {
                        uint8_t t262 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t263 = (uint8_t)(t262 == ((uint8_t)18ULL));
                        if (!t263) {
                            goto gm_lb26;
                        }
                        goto gm_lb23;
                    }
gm_lb26:;
                    {
                        uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t265 = (uint8_t)(t264 == ((uint8_t)19ULL));
                        if (!t265) {
                            goto gm_lb27;
                        }
                        goto gm_lb23;
                    }
gm_lb27:;
                    goto gm_lb22;
                }
gm_lb23:;
                {
                    {
                        uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t267 = (uint8_t)(t266 == ((uint8_t)16ULL));
                        if (!t267) {
                            goto gm_lb29;
                        }
                        gm_b16_8 t268;
                        GM_ST(void *, (uint8_t *)&t268, (void *)(gm_sh1to1i0u67lu));
                        GM_ST(uintptr_t, (uint8_t *)&t268 + 8, (uintptr_t)(8));
                        gm_l20 = t268;
                        goto gm_lb28;
                    }
gm_lb29:;
                    {
                        uint8_t t269 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t270 = (uint8_t)(t269 == ((uint8_t)17ULL));
                        if (!t270) {
                            goto gm_lb30;
                        }
                        gm_b16_8 t271;
                        GM_ST(void *, (uint8_t *)&t271, (void *)(gm_sv8pauo1bhltl));
                        GM_ST(uintptr_t, (uint8_t *)&t271 + 8, (uintptr_t)(8));
                        gm_l20 = t271;
                        goto gm_lb28;
                    }
gm_lb30:;
                    {
                        uint8_t t272 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t273 = (uint8_t)(t272 == ((uint8_t)18ULL));
                        if (!t273) {
                            goto gm_lb31;
                        }
                        gm_b16_8 t274;
                        GM_ST(void *, (uint8_t *)&t274, (void *)(gm_s1t08grtrn18m));
                        GM_ST(uintptr_t, (uint8_t *)&t274 + 8, (uintptr_t)(8));
                        gm_l20 = t274;
                        goto gm_lb28;
                    }
gm_lb31:;
                    {
                        gm_b16_8 t275;
                        GM_ST(void *, (uint8_t *)&t275, (void *)(gm_scqrlin5l437v));
                        GM_ST(uintptr_t, (uint8_t *)&t275 + 8, (uintptr_t)(8));
                        gm_l20 = t275;
                        goto gm_lb28;
                    }
gm_lb32:;
                    gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 77, 25);
                }
gm_lb28:;
                void * t276 = gm_l0;
                gm_tl874t2atnlh3 t277 = gm_l4;
                gm_b16_8 t278 = gm_l20;
                gm_tnpifv20irnph t279;
                GM_ST(gm_b16_8, ((uint8_t *)&t279 + 0), t278);
                gm_b16_8 t280 = gm_f_format_l2fmok5((void *)NULL, cx, NULL, t279);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&t280));
                gm_b0_1 t282 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t276, t277, t281);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t283 = gm_l0;
                void * t284 = GM_LD(void *, (((uint8_t *)t283) + 384));
                gm_tl874t2atnlh3 t285 = gm_l4;
                void * t286 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t284, t285);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t286;
                goto gm_fret;
            }
gm_lb22:;
            {
                {
                    {
                        uint8_t t287 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t288 = (uint8_t)(t287 == ((uint8_t)0ULL));
                        if (!t288) {
                            goto gm_lb35;
                        }
                        gm_t9qkh0rsooc8d t289 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                        gm_l21 = t289;
                        goto gm_lb34;
                    }
gm_lb35:;
                    {
                        uint8_t t290 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t291 = (uint8_t)(t290 == ((uint8_t)1ULL));
                        if (!t291) {
                            goto gm_lb36;
                        }
                        gm_t9qkh0rsooc8d t292 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                        gm_l21 = t292;
                        goto gm_lb34;
                    }
gm_lb36:;
                    {
                        uint8_t t293 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t294 = (uint8_t)(t293 == ((uint8_t)2ULL));
                        if (!t294) {
                            goto gm_lb37;
                        }
                        gm_t9qkh0rsooc8d t295 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                        gm_l21 = t295;
                        goto gm_lb34;
                    }
gm_lb37:;
                    goto gm_lb33;
                }
gm_lb34:;
                uint8_t t296 = gm_l19;
                uint8_t t297 = (uint8_t)!t296;
                if (t297) {
                    void * t298 = gm_l0;
                    gm_b16_8 t299 = gm_l9;
                    gm_b16_8 t300;
                    GM_ST(void *, (uint8_t *)&t300, (void *)(gm_sfmov9pb6t5lt));
                    GM_ST(uintptr_t, (uint8_t *)&t300 + 8, (uintptr_t)(13));
                    gm_t88rcucg1b7uk t301 = gm_l6;
                    gm_tl874t2atnlh3 t302 = gm_l4;
                    void * t303 = gm_f_lane_error_72hoonn((void *)NULL, cx, NULL, t298, t299, t300, t301, t302);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t303;
                    goto gm_fret;
                }
                gm_t9qkh0rsooc8d t304 = gm_l21;
                uint8_t t305 = GM_LD(uint8_t, (((uint8_t *)&t304) + 0));
                uint8_t t306 = (uint8_t)((t305 == ((uint8_t)3ULL)));
                gm_t9qkh0rsooc8d t307;
                GM_ST(uint8_t, ((uint8_t *)&t307 + 0), ((uint8_t)3ULL));
                if (t306) {
                    void * t308 = gm_l0;
                    gm_tl874t2atnlh3 t309 = gm_l4;
                    gm_b16_8 t310 = gm_l9;
                    gm_tnpifv20irnph t311;
                    GM_ST(gm_b16_8, ((uint8_t *)&t311 + 0), t310);
                    gm_b16_8 t312 = gm_f_format_l035o11((void *)NULL, cx, NULL, t311);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)&t312));
                    gm_b0_1 t314 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t308, t309, t313);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t315 = gm_l0;
                    void * t316 = GM_LD(void *, (((uint8_t *)t315) + 384));
                    gm_tl874t2atnlh3 t317 = gm_l4;
                    void * t318 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t316, t317);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t318;
                    goto gm_fret;
                }
                {
                    {
                        gm_t9qkh0rsooc8d t319 = gm_l21;
                        uint8_t t320 = GM_LD(uint8_t, (((uint8_t *)&t319) + 0));
                        uint8_t t321 = (uint8_t)(!(t320 == ((uint8_t)0ULL)));
                        if (!t321) {
                            goto gm_lb39;
                        }
                        uint8_t t322 = gm_l17;
                        uint8_t t323 = (uint8_t)!t322;
                        if (!t323) {
                            goto gm_lb39;
                        }
                        void * t324 = gm_l0;
                        gm_b16_8 t325 = gm_l9;
                        gm_b16_8 t326;
                        GM_ST(void *, (uint8_t *)&t326, (void *)(gm_spj0hqsg585et));
                        GM_ST(uintptr_t, (uint8_t *)&t326 + 8, (uintptr_t)(13));
                        gm_t88rcucg1b7uk t327 = gm_l6;
                        gm_tl874t2atnlh3 t328 = gm_l4;
                        gm_t9qkh0rsooc8d t329;
                        GM_ST(uint8_t, ((uint8_t *)&t329 + 0), ((uint8_t)0ULL));
                        void * t330 = gm_f_lane_error_72hoonn((void *)NULL, cx, NULL, t324, t325, t326, t327, t328);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t330;
                        goto gm_fret;
                    }
gm_lb39:;
                }
gm_lb38:;
                {
                    {
                        uint8_t t331 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t332 = (uint8_t)(t331 == ((uint8_t)0ULL));
                        if (!t332) {
                            goto gm_lb41;
                        }
                        gm_t9qkh0rsooc8d t333 = gm_l21;
                        gm_ts6oqppjh0ba3 t334;
                        GM_ST(uint8_t, ((uint8_t *)&t334 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t334 + 1), t333);
                        gm_l24 = t334;
                        goto gm_lb40;
                    }
gm_lb41:;
                    {
                        uint8_t t335 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t336 = (uint8_t)(t335 == ((uint8_t)1ULL));
                        if (!t336) {
                            goto gm_lb42;
                        }
                        gm_t9qkh0rsooc8d t337 = gm_l21;
                        gm_ts6oqppjh0ba3 t338;
                        GM_ST(uint8_t, ((uint8_t *)&t338 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t338 + 1), t337);
                        gm_l24 = t338;
                        goto gm_lb40;
                    }
gm_lb42:;
                    {
                        gm_t9qkh0rsooc8d t339 = gm_l21;
                        gm_ts6oqppjh0ba3 t340;
                        GM_ST(uint8_t, ((uint8_t *)&t340 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t340 + 1), t339);
                        gm_l24 = t340;
                        goto gm_lb40;
                    }
gm_lb43:;
                    gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 93, 30);
                }
gm_lb40:;
                {
                    gm_t88rcucg1b7uk t341 = gm_l6;
                    gm_ts6oqppjh0ba3 t342 = gm_l24;
                    void * t343 = gm_l2;
                    void * t344 = gm_l14;
                    gm_trl9d7m1k5lbd t345;
                    GM_ST(uint16_t, (uint8_t *)&t345 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t345 + 4, 0);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t345 + 0), t342);
                    GM_ST(void *, ((uint8_t *)&t345 + 8), t343);
                    GM_ST(void *, ((uint8_t *)&t345 + 16), t344);
                    gm_tl874t2atnlh3 t346 = gm_l4;
                    gm_t2utdmquh0c0o t347;
                    memset(&t347, 0, sizeof t347);
                    GM_ST(uint8_t, ((uint8_t *)&t347 + 0), ((uint8_t)31ULL));
                    GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t347 + 8), t345);
                    void * t348 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t341, &t347, t346);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t348;
                    goto gm_fret;
                }
            }
gm_lb33:;
            {
                uint8_t t349 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t350 = (uint8_t)(t349 == ((uint8_t)4ULL));
                if (!t350) {
                    goto gm_lb44;
                }
                uint8_t t351 = gm_l18;
                if (t351) {
                    gm_t88rcucg1b7uk t352 = gm_l6;
                    void * t353 = gm_l2;
                    void * t354 = gm_l14;
                    gm_ts6oqppjh0ba3 t355;
                    GM_ST(uint8_t, (uint8_t *)&t355 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t355 + 0), ((uint8_t)4ULL));
                    gm_trl9d7m1k5lbd t356;
                    GM_ST(uint16_t, (uint8_t *)&t356 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t356 + 4, 0);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t356 + 0), t355);
                    GM_ST(void *, ((uint8_t *)&t356 + 8), t353);
                    GM_ST(void *, ((uint8_t *)&t356 + 16), t354);
                    gm_tl874t2atnlh3 t357 = gm_l4;
                    gm_t2utdmquh0c0o t358;
                    memset(&t358, 0, sizeof t358);
                    GM_ST(uint8_t, ((uint8_t *)&t358 + 0), ((uint8_t)31ULL));
                    GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t358 + 8), t356);
                    void * t359 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t352, &t358, t357);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t359;
                    goto gm_fret;
                }
                goto gm_lb21;
            }
gm_lb44:;
            {
                {
                    {
                        uint8_t t360 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t361 = (uint8_t)(t360 == ((uint8_t)7ULL));
                        if (!t361) {
                            goto gm_lb47;
                        }
                        goto gm_lb46;
                    }
gm_lb47:;
                    {
                        uint8_t t362 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t363 = (uint8_t)(t362 == ((uint8_t)8ULL));
                        if (!t363) {
                            goto gm_lb48;
                        }
                        goto gm_lb46;
                    }
gm_lb48:;
                    {
                        uint8_t t364 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t365 = (uint8_t)(t364 == ((uint8_t)9ULL));
                        if (!t365) {
                            goto gm_lb49;
                        }
                        goto gm_lb46;
                    }
gm_lb49:;
                    goto gm_lb45;
                }
gm_lb46:;
                uint8_t t366 = gm_l18;
                if (t366) {
                    void * t367 = gm_l0;
                    gm_b16_8 t368 = gm_l9;
                    gm_b16_8 t369;
                    GM_ST(void *, (uint8_t *)&t369, (void *)(gm_slu3lsfv09uua));
                    GM_ST(uintptr_t, (uint8_t *)&t369 + 8, (uintptr_t)(24));
                    gm_t88rcucg1b7uk t370 = gm_l6;
                    gm_tl874t2atnlh3 t371 = gm_l4;
                    void * t372 = gm_f_lane_error_72hoonn((void *)NULL, cx, NULL, t367, t368, t369, t370, t371);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t372;
                    goto gm_fret;
                }
                {
                    {
                        uint8_t t373 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t374 = (uint8_t)(t373 == ((uint8_t)7ULL));
                        if (!t374) {
                            goto gm_lb51;
                        }
                        gm_ts6oqppjh0ba3 t375;
                        GM_ST(uint8_t, (uint8_t *)&t375 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t375 + 0), ((uint8_t)7ULL));
                        gm_l25 = t375;
                        goto gm_lb50;
                    }
gm_lb51:;
                    {
                        uint8_t t376 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t377 = (uint8_t)(t376 == ((uint8_t)8ULL));
                        if (!t377) {
                            goto gm_lb52;
                        }
                        gm_ts6oqppjh0ba3 t378;
                        GM_ST(uint8_t, (uint8_t *)&t378 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t378 + 0), ((uint8_t)8ULL));
                        gm_l25 = t378;
                        goto gm_lb50;
                    }
gm_lb52:;
                    {
                        gm_ts6oqppjh0ba3 t379;
                        GM_ST(uint8_t, (uint8_t *)&t379 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t379 + 0), ((uint8_t)9ULL));
                        gm_l25 = t379;
                        goto gm_lb50;
                    }
gm_lb53:;
                    gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 103, 30);
                }
gm_lb50:;
                {
                    gm_t88rcucg1b7uk t380 = gm_l6;
                    gm_ts6oqppjh0ba3 t381 = gm_l25;
                    void * t382 = gm_l2;
                    void * t383 = gm_l14;
                    gm_trl9d7m1k5lbd t384;
                    GM_ST(uint16_t, (uint8_t *)&t384 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t384 + 4, 0);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t384 + 0), t381);
                    GM_ST(void *, ((uint8_t *)&t384 + 8), t382);
                    GM_ST(void *, ((uint8_t *)&t384 + 16), t383);
                    gm_tl874t2atnlh3 t385 = gm_l4;
                    gm_t2utdmquh0c0o t386;
                    memset(&t386, 0, sizeof t386);
                    GM_ST(uint8_t, ((uint8_t *)&t386 + 0), ((uint8_t)31ULL));
                    GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t386 + 8), t384);
                    void * t387 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t380, &t386, t385);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t387;
                    goto gm_fret;
                }
            }
gm_lb45:;
            {
                goto gm_lb21;
            }
gm_lb54:;
            gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 75, 5);
        }
gm_lb21:;
    }
    {
        void * t388 = gm_l0;
        gm_tl874t2atnlh3 t389 = gm_l4;
        gm_b16_8 t390 = gm_l9;
        void * t391 = gm_l0;
        gm_t88rcucg1b7uk t392 = gm_l8;
        gm_b16_8 t393 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t391, t392);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t394;
        GM_ST(gm_b16_8, ((uint8_t *)&t394 + 0), t390);
        GM_ST(gm_b16_8, ((uint8_t *)&t394 + 16), t393);
        gm_b16_8 t395 = gm_f_format_qu5usm7((void *)NULL, cx, NULL, &t394);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t396 = GM_LD(gm_b16_8, ((uint8_t *)&t395));
        gm_b0_1 t397 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t388, t389, t396);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t398 = gm_l0;
        void * t399 = GM_LD(void *, (((uint8_t *)t398) + 384));
        gm_tl874t2atnlh3 t400 = gm_l4;
        void * t401 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t399, t400);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t401;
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
__attribute__((aligned(4))) void * gm_f_vector_binary_bicu7u0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_vector_binary_bicu7u0 F;
    void * gm_l0; /* cx */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    void * gm_l2; /* lhs */
    void * gm_l3; /* rhs */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* vt */
    gm_tlcm4lvu3g1a8 gm_l7; /* parts */
    gm_t88rcucg1b7uk gm_l8; /* lane */
    gm_b16_8 gm_l9; /* opn */
    void * gm_l10; /* r */
    gm_t88rcucg1b7uk gm_l11; /* t */
    gm_t9qkh0rsooc8d gm_l12; /* f */
    gm_ts6oqppjh0ba3 gm_l13; /* top */
    void * gm_l14; /* r */
    gm_t88rcucg1b7uk gm_l15; /* rt */
    gm_b16_8 gm_l16; /* hint */
    uint8_t gm_l17; /* lane_int */
    uint8_t gm_l18; /* lane_float */
    uint8_t gm_l19; /* numeric */
    gm_b16_8 gm_l20; /* m */
    gm_t9qkh0rsooc8d gm_l21; /* f */
    gm_t9qkh0rsooc8d gm_l22; /* f */
    gm_t9qkh0rsooc8d gm_l23; /* f */
    gm_ts6oqppjh0ba3 gm_l24; /* top */
    gm_ts6oqppjh0ba3 gm_l25; /* top */
    GM_STACK_CHECK(&F, 2891u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tb7u19loo3j87 gm_l26;
    uint8_t gm_l27;
    {
        void * t56 = gm_l0;
        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 384));
        void * t58 = (void *)(((uint8_t *)t57) + 8);
        gm_l5 = t58;
        void * t59 = gm_l0;
        void * t60 = (void *)(((uint8_t *)t59) + 440);
        void * t61 = gm_l0;
        void * t62 = GM_LD(void *, (((uint8_t *)t61) + 384));
        void * t63 = gm_l2;
        gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t63));
        gm_t88rcucg1b7uk t65 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t60, t62, t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t65;
        void * t66 = gm_l5;
        gm_t88rcucg1b7uk t67 = gm_l6;
        gm_f_vector_parts_crrfopm((void *)&gm_l26, t66, GM_CONV(gm_csguankko4lmhd, t67));
        uint8_t t68 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
        if (t68) {
            gm_tlcm4lvu3g1a8 t69 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l26));
            gm_l7 = t69;
        } else {
            void * t70 = gm_l0;
            void * t71 = GM_LD(void *, (((uint8_t *)t70) + 384));
            gm_tl874t2atnlh3 t72 = gm_l4;
            void * t73 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t71, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t73;
            goto gm_fret;
        }
        gm_t88rcucg1b7uk t74 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
        gm_l8 = t74;
        gm_ts6oqppjh0ba3 t75 = gm_l1;
        gm_b16_8 t76 = gm_f_binop_text_0ljfc0r(t75);
        gm_l9 = t76;
        {
            {
                {
                    {
                        uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t78 = (uint8_t)(t77 == ((uint8_t)20ULL));
                        if (!t78) {
                            goto gm_lb4;
                        }
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t80 = (uint8_t)(t79 == ((uint8_t)21ULL));
                        if (!t80) {
                            goto gm_lb5;
                        }
                        goto gm_lb3;
                    }
gm_lb5:;
                    goto gm_lb2;
                }
gm_lb3:;
                void * t81 = gm_l0;
                void * t82 = gm_l3;
                gm_tkn42u7na3t81 t83;
                memset(&t83, 0, sizeof t83);
                void * t84 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t81, t82, t83);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t85 = gm_l0;
                gm_tl874t2atnlh3 t86 = gm_l4;
                gm_b16_8 t87 = gm_l9;
                gm_tnpifv20irnph t88;
                GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t87);
                gm_b16_8 t89 = gm_f_format_frnomph_sso7d0d((void *)NULL, cx, NULL, t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
                gm_b0_1 t91 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t85, t86, t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t92 = gm_l0;
                void * t93 = GM_LD(void *, (((uint8_t *)t92) + 384));
                gm_tl874t2atnlh3 t94 = gm_l4;
                void * t95 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t93, t94);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t95;
                goto gm_fret;
            }
gm_lb2:;
            {
                {
                    {
                        uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t97 = (uint8_t)(t96 == ((uint8_t)14ULL));
                        if (!t97) {
                            goto gm_lb8;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    {
                        uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t99 = (uint8_t)(t98 == ((uint8_t)15ULL));
                        if (!t99) {
                            goto gm_lb9;
                        }
                        goto gm_lb7;
                    }
gm_lb9:;
                    {
                        uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t101 = (uint8_t)(t100 == ((uint8_t)10ULL));
                        if (!t101) {
                            goto gm_lb10;
                        }
                        goto gm_lb7;
                    }
gm_lb10:;
                    {
                        uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t103 = (uint8_t)(t102 == ((uint8_t)11ULL));
                        if (!t103) {
                            goto gm_lb11;
                        }
                        goto gm_lb7;
                    }
gm_lb11:;
                    goto gm_lb6;
                }
gm_lb7:;
                void * t104 = gm_l0;
                void * t105 = gm_l3;
                gm_tkn42u7na3t81 t106;
                memset(&t106, 0, sizeof t106);
                void * t107 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t104, t105, t106);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t108 = gm_l0;
                gm_tl874t2atnlh3 t109 = gm_l4;
                gm_b16_8 t110 = gm_l9;
                gm_tnpifv20irnph t111;
                GM_ST(gm_b16_8, ((uint8_t *)&t111 + 0), t110);
                gm_b16_8 t112 = gm_f_format_7r64gap_sso7d0d((void *)NULL, cx, NULL, t111);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
                gm_b0_1 t114 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t108, t109, t113);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t115 = gm_l0;
                void * t116 = GM_LD(void *, (((uint8_t *)t115) + 384));
                gm_tl874t2atnlh3 t117 = gm_l4;
                void * t118 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t116, t117);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t118;
                goto gm_fret;
            }
gm_lb6:;
            {
                {
                    {
                        uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t120 = (uint8_t)(t119 == ((uint8_t)3ULL));
                        if (!t120) {
                            goto gm_lb14;
                        }
                        goto gm_lb13;
                    }
gm_lb14:;
                    {
                        uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t122 = (uint8_t)(t121 == ((uint8_t)6ULL));
                        if (!t122) {
                            goto gm_lb15;
                        }
                        goto gm_lb13;
                    }
gm_lb15:;
                    goto gm_lb12;
                }
gm_lb13:;
                void * t123 = gm_l0;
                void * t124 = gm_l3;
                gm_tkn42u7na3t81 t125;
                memset(&t125, 0, sizeof t125);
                void * t126 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t123, t124, t125);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t126;
                void * t127 = gm_l5;
                gm_t88rcucg1b7uk t128 = gm_l8;
                uint8_t t129 = gm_f_is_integer_8d4f9ek(t127, GM_CONV(gm_csguankko4lmhd, t128));
                uint8_t t130 = (uint8_t)!t129;
                if (t130) {
                    void * t131 = gm_l0;
                    gm_tl874t2atnlh3 t132 = gm_l4;
                    gm_b16_8 t133 = gm_l9;
                    void * t134 = gm_l0;
                    gm_t88rcucg1b7uk t135 = gm_l6;
                    gm_b16_8 t136 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t134, t135);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t6j6smj7qoctu t137;
                    GM_ST(gm_b16_8, ((uint8_t *)&t137 + 0), t133);
                    GM_ST(gm_b16_8, ((uint8_t *)&t137 + 16), t136);
                    gm_b16_8 t138 = gm_f_format_q2uenf3_sso7d0d((void *)NULL, cx, NULL, &t137);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&t138));
                    gm_b0_1 t140 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t131, t132, t139);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t141 = gm_l0;
                    void * t142 = GM_LD(void *, (((uint8_t *)t141) + 384));
                    gm_tl874t2atnlh3 t143 = gm_l4;
                    void * t144 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t142, t143);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t144;
                    goto gm_fret;
                }
                gm_ts6oqppjh0ba3 t145 = gm_l1;
                gm_t9qkh0rsooc8d t146;
                GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)3ULL));
                uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&t145) + 0));
                uint8_t t148 = (uint8_t)(t147 == ((uint8_t)3ULL));
                if (t148) {
                    gm_t9qkh0rsooc8d t149 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t145) + 1));
                    t148 = (uint8_t)gm_eqehhdtpeti1(((uint8_t *)&t149), ((uint8_t *)&t146));
                }
                uint8_t t150 = (uint8_t)(t148);
                gm_ts6oqppjh0ba3 t151;
                GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)3ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t151 + 1), t146);
                if (t150) {
                    void * t152 = gm_l0;
                    gm_tl874t2atnlh3 t153 = gm_l4;
                    gm_b16_8 t154;
                    GM_ST(void *, (uint8_t *)&t154, (void *)(gm_st4t0ufodvddp));
                    GM_ST(uintptr_t, (uint8_t *)&t154 + 8, (uintptr_t)(58));
                    gm_b0_1 t155 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t152, t153, t154);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t156 = gm_l0;
                    void * t157 = GM_LD(void *, (((uint8_t *)t156) + 384));
                    gm_tl874t2atnlh3 t158 = gm_l4;
                    void * t159 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t157, t158);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t159;
                    goto gm_fret;
                }
                {
                    {
                        void * t160 = gm_l0;
                        void * t161 = (void *)(((uint8_t *)t160) + 440);
                        void * t162 = gm_l5;
                        void * t163 = gm_l10;
                        gm_t88rcucg1b7uk t164 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t163));
                        gm_t9qkh0rsooc8d t165;
                        GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)1ULL));
                        uint8_t t166 = gm_f_require_unsigned_0fhlknt_sso7d0d((void *)NULL, cx, NULL, t161, t162, t164, t165);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t167 = (uint8_t)!t166;
                        if (!t167) {
                            goto gm_lb17;
                        }
                        void * t168 = gm_l5;
                        void * t169 = gm_l10;
                        gm_t88rcucg1b7uk t170 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t169));
                        uint8_t t171 = gm_f_is_error_8k27gd1(t168, GM_CONV(gm_csguankko4lmhd, t170));
                        uint8_t t172 = (uint8_t)!t171;
                        if (!t172) {
                            goto gm_lb17;
                        }
                        void * t173 = gm_l0;
                        void * t174 = (void *)(((uint8_t *)t173) + 440);
                        void * t175 = gm_l0;
                        void * t176 = GM_LD(void *, (((uint8_t *)t175) + 384));
                        void * t177 = gm_l10;
                        gm_t88rcucg1b7uk t178 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t177));
                        gm_t88rcucg1b7uk t179 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t174, t176, t178);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l11 = t179;
                        void * t180 = gm_l0;
                        void * t181 = gm_l10;
                        gm_tl874t2atnlh3 t182 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t181) + 72));
                        void * t183 = gm_l0;
                        gm_t88rcucg1b7uk t184 = gm_l11;
                        gm_b16_8 t185 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t183, t184);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t186;
                        GM_ST(gm_b16_8, ((uint8_t *)&t186 + 0), t185);
                        gm_b16_8 t187 = gm_f_format_pdashts_sso7d0d((void *)NULL, cx, NULL, t186);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&t187));
                        gm_b0_1 t189 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t180, t182, t188);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb16;
                    }
gm_lb17:;
                }
gm_lb16:;
                {
                    {
                        uint8_t t190 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t191 = (uint8_t)(t190 == ((uint8_t)3ULL));
                        if (!t191) {
                            goto gm_lb19;
                        }
                        gm_t9qkh0rsooc8d t192 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                        gm_l12 = t192;
                        gm_t9qkh0rsooc8d t193 = gm_l12;
                        gm_ts6oqppjh0ba3 t194;
                        GM_ST(uint8_t, ((uint8_t *)&t194 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t194 + 1), t193);
                        gm_l13 = t194;
                        goto gm_lb18;
                    }
gm_lb19:;
                    gm_ts6oqppjh0ba3 t195;
                    GM_ST(uint8_t, (uint8_t *)&t195 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)6ULL));
                    gm_l13 = t195;
                }
gm_lb18:;
                {
                    gm_t88rcucg1b7uk t196 = gm_l6;
                    gm_ts6oqppjh0ba3 t197 = gm_l13;
                    void * t198 = gm_l2;
                    void * t199 = gm_l10;
                    gm_trl9d7m1k5lbd t200;
                    GM_ST(uint16_t, (uint8_t *)&t200 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t200 + 4, 0);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t200 + 0), t197);
                    GM_ST(void *, ((uint8_t *)&t200 + 8), t198);
                    GM_ST(void *, ((uint8_t *)&t200 + 16), t199);
                    gm_tl874t2atnlh3 t201 = gm_l4;
                    gm_t2utdmquh0c0o t202;
                    memset(&t202, 0, sizeof t202);
                    GM_ST(uint8_t, ((uint8_t *)&t202 + 0), ((uint8_t)31ULL));
                    GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t202 + 8), t200);
                    void * t203 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t196, &t202, t201);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t203;
                    goto gm_fret;
                }
            }
gm_lb12:;
            {
                goto gm_lb1;
            }
gm_lb20:;
            gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 34, 5);
        }
gm_lb1:;
    }
    {
        void * t204 = gm_l0;
        void * t205 = gm_l3;
        gm_t88rcucg1b7uk t206 = gm_l6;
        gm_tkn42u7na3t81 t207;
        GM_ST(uint8_t, (uint8_t *)&t207 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t207 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t207), t206);
        ((uint8_t *)&t207)[4] = 1;
        void * t208 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t204, t205, t207);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = t208;
        void * t209 = gm_l0;
        void * t210 = (void *)(((uint8_t *)t209) + 440);
        void * t211 = gm_l0;
        void * t212 = GM_LD(void *, (((uint8_t *)t211) + 384));
        void * t213 = gm_l14;
        gm_t88rcucg1b7uk t214 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t213));
        gm_t88rcucg1b7uk t215 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t210, t212, t214);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t215;
        void * t216 = gm_l5;
        gm_t88rcucg1b7uk t217 = gm_l15;
        uint8_t t218 = gm_f_is_error_8k27gd1(t216, GM_CONV(gm_csguankko4lmhd, t217));
        if (t218) {
            void * t219 = gm_l0;
            void * t220 = GM_LD(void *, (((uint8_t *)t219) + 384));
            gm_tl874t2atnlh3 t221 = gm_l4;
            void * t222 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t220, t221);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t222;
            goto gm_fret;
        }
        gm_t88rcucg1b7uk t223 = gm_l15;
        gm_t88rcucg1b7uk t224 = gm_l6;
        uint8_t t225 = (!gm_eq9m6mvtmgde(((uint8_t *)&t223), ((uint8_t *)&t224)));
        if (t225) {
            void * t226 = gm_l5;
            gm_t88rcucg1b7uk t227 = gm_l15;
            uint8_t t228 = gm_f_is_vector_gkq6b88(t226, GM_CONV(gm_csguankko4lmhd, t227));
            if (t228) {
                gm_b16_8 t229;
                GM_ST(void *, (uint8_t *)&t229, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t229 + 8, (uintptr_t)(0));
                gm_l16 = t229;
            } else {
                gm_b16_8 t230;
                GM_ST(void *, (uint8_t *)&t230, (void *)(gm_sfd2b9garkl9u));
                GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(53));
                gm_l16 = t230;
            }
            void * t231 = gm_l0;
            gm_tl874t2atnlh3 t232 = gm_l4;
            gm_b16_8 t233 = gm_l9;
            void * t234 = gm_l0;
            gm_t88rcucg1b7uk t235 = gm_l6;
            gm_b16_8 t236 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t234, t235);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t237 = gm_l0;
            gm_t88rcucg1b7uk t238 = gm_l15;
            gm_b16_8 t239 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t237, t238);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t240 = gm_l16;
            gm_t0uuhaljsf410 t241;
            GM_ST(gm_b16_8, ((uint8_t *)&t241 + 0), t233);
            GM_ST(gm_b16_8, ((uint8_t *)&t241 + 16), t236);
            GM_ST(gm_b16_8, ((uint8_t *)&t241 + 32), t239);
            GM_ST(gm_b16_8, ((uint8_t *)&t241 + 48), t240);
            gm_b16_8 t242 = gm_f_format_pepv3ej_sso7d0d((void *)NULL, cx, NULL, &t241);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t243 = GM_LD(gm_b16_8, ((uint8_t *)&t242));
            gm_b0_1 t244 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t231, t232, t243);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t245 = gm_l0;
            void * t246 = GM_LD(void *, (((uint8_t *)t245) + 384));
            gm_tl874t2atnlh3 t247 = gm_l4;
            void * t248 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t246, t247);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t248;
            goto gm_fret;
        }
        void * t249 = gm_l5;
        gm_t88rcucg1b7uk t250 = gm_l8;
        uint8_t t251 = gm_f_is_integer_8d4f9ek(t249, GM_CONV(gm_csguankko4lmhd, t250));
        gm_l17 = t251;
        void * t252 = gm_l5;
        gm_t88rcucg1b7uk t253 = gm_l8;
        uint8_t t254 = gm_f_is_float_3jk89qu(t252, GM_CONV(gm_csguankko4lmhd, t253));
        gm_l18 = t254;
    }
    {
        uint8_t t255 = gm_l17;
        if (t255) {
            gm_l27 = ((uint8_t)1);
        } else {
            uint8_t t256 = gm_l18;
            gm_l27 = t256;
        }
        uint8_t t257 = gm_l27;
        gm_l19 = t257;
        {
            {
                {
                    {
                        uint8_t t258 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t259 = (uint8_t)(t258 == ((uint8_t)16ULL));
                        if (!t259) {
                            goto gm_lb24;
                        }
                        goto gm_lb23;
                    }
gm_lb24:;
                    {
                        uint8_t t260 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t261 = (uint8_t)(t260 == ((uint8_t)17ULL));
                        if (!t261) {
                            goto gm_lb25;
                        }
                        goto gm_lb23;
                    }
gm_lb25:;
                    {
                        uint8_t t262 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t263 = (uint8_t)(t262 == ((uint8_t)18ULL));
                        if (!t263) {
                            goto gm_lb26;
                        }
                        goto gm_lb23;
                    }
gm_lb26:;
                    {
                        uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t265 = (uint8_t)(t264 == ((uint8_t)19ULL));
                        if (!t265) {
                            goto gm_lb27;
                        }
                        goto gm_lb23;
                    }
gm_lb27:;
                    goto gm_lb22;
                }
gm_lb23:;
                {
                    {
                        uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t267 = (uint8_t)(t266 == ((uint8_t)16ULL));
                        if (!t267) {
                            goto gm_lb29;
                        }
                        gm_b16_8 t268;
                        GM_ST(void *, (uint8_t *)&t268, (void *)(gm_sh1to1i0u67lu));
                        GM_ST(uintptr_t, (uint8_t *)&t268 + 8, (uintptr_t)(8));
                        gm_l20 = t268;
                        goto gm_lb28;
                    }
gm_lb29:;
                    {
                        uint8_t t269 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t270 = (uint8_t)(t269 == ((uint8_t)17ULL));
                        if (!t270) {
                            goto gm_lb30;
                        }
                        gm_b16_8 t271;
                        GM_ST(void *, (uint8_t *)&t271, (void *)(gm_sv8pauo1bhltl));
                        GM_ST(uintptr_t, (uint8_t *)&t271 + 8, (uintptr_t)(8));
                        gm_l20 = t271;
                        goto gm_lb28;
                    }
gm_lb30:;
                    {
                        uint8_t t272 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t273 = (uint8_t)(t272 == ((uint8_t)18ULL));
                        if (!t273) {
                            goto gm_lb31;
                        }
                        gm_b16_8 t274;
                        GM_ST(void *, (uint8_t *)&t274, (void *)(gm_s1t08grtrn18m));
                        GM_ST(uintptr_t, (uint8_t *)&t274 + 8, (uintptr_t)(8));
                        gm_l20 = t274;
                        goto gm_lb28;
                    }
gm_lb31:;
                    {
                        gm_b16_8 t275;
                        GM_ST(void *, (uint8_t *)&t275, (void *)(gm_scqrlin5l437v));
                        GM_ST(uintptr_t, (uint8_t *)&t275 + 8, (uintptr_t)(8));
                        gm_l20 = t275;
                        goto gm_lb28;
                    }
gm_lb32:;
                    gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 77, 25);
                }
gm_lb28:;
                void * t276 = gm_l0;
                gm_tl874t2atnlh3 t277 = gm_l4;
                gm_b16_8 t278 = gm_l20;
                gm_tnpifv20irnph t279;
                GM_ST(gm_b16_8, ((uint8_t *)&t279 + 0), t278);
                gm_b16_8 t280 = gm_f_format_l2fmok5_sso7d0d((void *)NULL, cx, NULL, t279);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&t280));
                gm_b0_1 t282 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t276, t277, t281);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t283 = gm_l0;
                void * t284 = GM_LD(void *, (((uint8_t *)t283) + 384));
                gm_tl874t2atnlh3 t285 = gm_l4;
                void * t286 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t284, t285);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t286;
                goto gm_fret;
            }
gm_lb22:;
            {
                {
                    {
                        uint8_t t287 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t288 = (uint8_t)(t287 == ((uint8_t)0ULL));
                        if (!t288) {
                            goto gm_lb35;
                        }
                        gm_t9qkh0rsooc8d t289 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                        gm_l21 = t289;
                        goto gm_lb34;
                    }
gm_lb35:;
                    {
                        uint8_t t290 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t291 = (uint8_t)(t290 == ((uint8_t)1ULL));
                        if (!t291) {
                            goto gm_lb36;
                        }
                        gm_t9qkh0rsooc8d t292 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                        gm_l21 = t292;
                        goto gm_lb34;
                    }
gm_lb36:;
                    {
                        uint8_t t293 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t294 = (uint8_t)(t293 == ((uint8_t)2ULL));
                        if (!t294) {
                            goto gm_lb37;
                        }
                        gm_t9qkh0rsooc8d t295 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                        gm_l21 = t295;
                        goto gm_lb34;
                    }
gm_lb37:;
                    goto gm_lb33;
                }
gm_lb34:;
                uint8_t t296 = gm_l19;
                uint8_t t297 = (uint8_t)!t296;
                if (t297) {
                    void * t298 = gm_l0;
                    gm_b16_8 t299 = gm_l9;
                    gm_b16_8 t300;
                    GM_ST(void *, (uint8_t *)&t300, (void *)(gm_sfmov9pb6t5lt));
                    GM_ST(uintptr_t, (uint8_t *)&t300 + 8, (uintptr_t)(13));
                    gm_t88rcucg1b7uk t301 = gm_l6;
                    gm_tl874t2atnlh3 t302 = gm_l4;
                    void * t303 = gm_f_lane_error_72hoonn_sso7d0d((void *)NULL, cx, NULL, t298, t299, t300, t301, t302);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t303;
                    goto gm_fret;
                }
                gm_t9qkh0rsooc8d t304 = gm_l21;
                uint8_t t305 = GM_LD(uint8_t, (((uint8_t *)&t304) + 0));
                uint8_t t306 = (uint8_t)((t305 == ((uint8_t)3ULL)));
                gm_t9qkh0rsooc8d t307;
                GM_ST(uint8_t, ((uint8_t *)&t307 + 0), ((uint8_t)3ULL));
                if (t306) {
                    void * t308 = gm_l0;
                    gm_tl874t2atnlh3 t309 = gm_l4;
                    gm_b16_8 t310 = gm_l9;
                    gm_tnpifv20irnph t311;
                    GM_ST(gm_b16_8, ((uint8_t *)&t311 + 0), t310);
                    gm_b16_8 t312 = gm_f_format_l035o11_sso7d0d((void *)NULL, cx, NULL, t311);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)&t312));
                    gm_b0_1 t314 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t308, t309, t313);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t315 = gm_l0;
                    void * t316 = GM_LD(void *, (((uint8_t *)t315) + 384));
                    gm_tl874t2atnlh3 t317 = gm_l4;
                    void * t318 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t316, t317);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t318;
                    goto gm_fret;
                }
                {
                    {
                        gm_t9qkh0rsooc8d t319 = gm_l21;
                        uint8_t t320 = GM_LD(uint8_t, (((uint8_t *)&t319) + 0));
                        uint8_t t321 = (uint8_t)(!(t320 == ((uint8_t)0ULL)));
                        if (!t321) {
                            goto gm_lb39;
                        }
                        uint8_t t322 = gm_l17;
                        uint8_t t323 = (uint8_t)!t322;
                        if (!t323) {
                            goto gm_lb39;
                        }
                        void * t324 = gm_l0;
                        gm_b16_8 t325 = gm_l9;
                        gm_b16_8 t326;
                        GM_ST(void *, (uint8_t *)&t326, (void *)(gm_spj0hqsg585et));
                        GM_ST(uintptr_t, (uint8_t *)&t326 + 8, (uintptr_t)(13));
                        gm_t88rcucg1b7uk t327 = gm_l6;
                        gm_tl874t2atnlh3 t328 = gm_l4;
                        gm_t9qkh0rsooc8d t329;
                        GM_ST(uint8_t, ((uint8_t *)&t329 + 0), ((uint8_t)0ULL));
                        void * t330 = gm_f_lane_error_72hoonn_sso7d0d((void *)NULL, cx, NULL, t324, t325, t326, t327, t328);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t330;
                        goto gm_fret;
                    }
gm_lb39:;
                }
gm_lb38:;
                {
                    {
                        uint8_t t331 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t332 = (uint8_t)(t331 == ((uint8_t)0ULL));
                        if (!t332) {
                            goto gm_lb41;
                        }
                        gm_t9qkh0rsooc8d t333 = gm_l21;
                        gm_ts6oqppjh0ba3 t334;
                        GM_ST(uint8_t, ((uint8_t *)&t334 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t334 + 1), t333);
                        gm_l24 = t334;
                        goto gm_lb40;
                    }
gm_lb41:;
                    {
                        uint8_t t335 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t336 = (uint8_t)(t335 == ((uint8_t)1ULL));
                        if (!t336) {
                            goto gm_lb42;
                        }
                        gm_t9qkh0rsooc8d t337 = gm_l21;
                        gm_ts6oqppjh0ba3 t338;
                        GM_ST(uint8_t, ((uint8_t *)&t338 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t338 + 1), t337);
                        gm_l24 = t338;
                        goto gm_lb40;
                    }
gm_lb42:;
                    {
                        gm_t9qkh0rsooc8d t339 = gm_l21;
                        gm_ts6oqppjh0ba3 t340;
                        GM_ST(uint8_t, ((uint8_t *)&t340 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t340 + 1), t339);
                        gm_l24 = t340;
                        goto gm_lb40;
                    }
gm_lb43:;
                    gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 93, 30);
                }
gm_lb40:;
                {
                    gm_t88rcucg1b7uk t341 = gm_l6;
                    gm_ts6oqppjh0ba3 t342 = gm_l24;
                    void * t343 = gm_l2;
                    void * t344 = gm_l14;
                    gm_trl9d7m1k5lbd t345;
                    GM_ST(uint16_t, (uint8_t *)&t345 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t345 + 4, 0);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t345 + 0), t342);
                    GM_ST(void *, ((uint8_t *)&t345 + 8), t343);
                    GM_ST(void *, ((uint8_t *)&t345 + 16), t344);
                    gm_tl874t2atnlh3 t346 = gm_l4;
                    gm_t2utdmquh0c0o t347;
                    memset(&t347, 0, sizeof t347);
                    GM_ST(uint8_t, ((uint8_t *)&t347 + 0), ((uint8_t)31ULL));
                    GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t347 + 8), t345);
                    void * t348 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t341, &t347, t346);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t348;
                    goto gm_fret;
                }
            }
gm_lb33:;
            {
                uint8_t t349 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t350 = (uint8_t)(t349 == ((uint8_t)4ULL));
                if (!t350) {
                    goto gm_lb44;
                }
                uint8_t t351 = gm_l18;
                if (t351) {
                    gm_t88rcucg1b7uk t352 = gm_l6;
                    void * t353 = gm_l2;
                    void * t354 = gm_l14;
                    gm_ts6oqppjh0ba3 t355;
                    GM_ST(uint8_t, (uint8_t *)&t355 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t355 + 0), ((uint8_t)4ULL));
                    gm_trl9d7m1k5lbd t356;
                    GM_ST(uint16_t, (uint8_t *)&t356 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t356 + 4, 0);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t356 + 0), t355);
                    GM_ST(void *, ((uint8_t *)&t356 + 8), t353);
                    GM_ST(void *, ((uint8_t *)&t356 + 16), t354);
                    gm_tl874t2atnlh3 t357 = gm_l4;
                    gm_t2utdmquh0c0o t358;
                    memset(&t358, 0, sizeof t358);
                    GM_ST(uint8_t, ((uint8_t *)&t358 + 0), ((uint8_t)31ULL));
                    GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t358 + 8), t356);
                    void * t359 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t352, &t358, t357);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t359;
                    goto gm_fret;
                }
                goto gm_lb21;
            }
gm_lb44:;
            {
                {
                    {
                        uint8_t t360 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t361 = (uint8_t)(t360 == ((uint8_t)7ULL));
                        if (!t361) {
                            goto gm_lb47;
                        }
                        goto gm_lb46;
                    }
gm_lb47:;
                    {
                        uint8_t t362 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t363 = (uint8_t)(t362 == ((uint8_t)8ULL));
                        if (!t363) {
                            goto gm_lb48;
                        }
                        goto gm_lb46;
                    }
gm_lb48:;
                    {
                        uint8_t t364 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t365 = (uint8_t)(t364 == ((uint8_t)9ULL));
                        if (!t365) {
                            goto gm_lb49;
                        }
                        goto gm_lb46;
                    }
gm_lb49:;
                    goto gm_lb45;
                }
gm_lb46:;
                uint8_t t366 = gm_l18;
                if (t366) {
                    void * t367 = gm_l0;
                    gm_b16_8 t368 = gm_l9;
                    gm_b16_8 t369;
                    GM_ST(void *, (uint8_t *)&t369, (void *)(gm_slu3lsfv09uua));
                    GM_ST(uintptr_t, (uint8_t *)&t369 + 8, (uintptr_t)(24));
                    gm_t88rcucg1b7uk t370 = gm_l6;
                    gm_tl874t2atnlh3 t371 = gm_l4;
                    void * t372 = gm_f_lane_error_72hoonn_sso7d0d((void *)NULL, cx, NULL, t367, t368, t369, t370, t371);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t372;
                    goto gm_fret;
                }
                {
                    {
                        uint8_t t373 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t374 = (uint8_t)(t373 == ((uint8_t)7ULL));
                        if (!t374) {
                            goto gm_lb51;
                        }
                        gm_ts6oqppjh0ba3 t375;
                        GM_ST(uint8_t, (uint8_t *)&t375 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t375 + 0), ((uint8_t)7ULL));
                        gm_l25 = t375;
                        goto gm_lb50;
                    }
gm_lb51:;
                    {
                        uint8_t t376 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t377 = (uint8_t)(t376 == ((uint8_t)8ULL));
                        if (!t377) {
                            goto gm_lb52;
                        }
                        gm_ts6oqppjh0ba3 t378;
                        GM_ST(uint8_t, (uint8_t *)&t378 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t378 + 0), ((uint8_t)8ULL));
                        gm_l25 = t378;
                        goto gm_lb50;
                    }
gm_lb52:;
                    {
                        gm_ts6oqppjh0ba3 t379;
                        GM_ST(uint8_t, (uint8_t *)&t379 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t379 + 0), ((uint8_t)9ULL));
                        gm_l25 = t379;
                        goto gm_lb50;
                    }
gm_lb53:;
                    gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 103, 30);
                }
gm_lb50:;
                {
                    gm_t88rcucg1b7uk t380 = gm_l6;
                    gm_ts6oqppjh0ba3 t381 = gm_l25;
                    void * t382 = gm_l2;
                    void * t383 = gm_l14;
                    gm_trl9d7m1k5lbd t384;
                    GM_ST(uint16_t, (uint8_t *)&t384 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t384 + 4, 0);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t384 + 0), t381);
                    GM_ST(void *, ((uint8_t *)&t384 + 8), t382);
                    GM_ST(void *, ((uint8_t *)&t384 + 16), t383);
                    gm_tl874t2atnlh3 t385 = gm_l4;
                    gm_t2utdmquh0c0o t386;
                    memset(&t386, 0, sizeof t386);
                    GM_ST(uint8_t, ((uint8_t *)&t386 + 0), ((uint8_t)31ULL));
                    GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t386 + 8), t384);
                    void * t387 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t380, &t386, t385);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t387;
                    goto gm_fret;
                }
            }
gm_lb45:;
            {
                goto gm_lb21;
            }
gm_lb54:;
            gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 75, 5);
        }
gm_lb21:;
    }
    {
        void * t388 = gm_l0;
        gm_tl874t2atnlh3 t389 = gm_l4;
        gm_b16_8 t390 = gm_l9;
        void * t391 = gm_l0;
        gm_t88rcucg1b7uk t392 = gm_l8;
        gm_b16_8 t393 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t391, t392);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t394;
        GM_ST(gm_b16_8, ((uint8_t *)&t394 + 0), t390);
        GM_ST(gm_b16_8, ((uint8_t *)&t394 + 16), t393);
        gm_b16_8 t395 = gm_f_format_qu5usm7_sso7d0d((void *)NULL, cx, NULL, &t394);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t396 = GM_LD(gm_b16_8, ((uint8_t *)&t395));
        gm_b0_1 t397 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t388, t389, t396);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t398 = gm_l0;
        void * t399 = GM_LD(void *, (((uint8_t *)t398) + 384));
        gm_tl874t2atnlh3 t400 = gm_l4;
        void * t401 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t399, t400);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t401;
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
__attribute__((aligned(4))) void * gm_f_vector_construction_fhm2mm5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_vector_construction_fhm2mm5 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* attrs */
    void * gm_l2; /* inner */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* call */
    gm_b16_8 gm_l5; /* args */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t88rcucg1b7uk gm_l9; /* st */
    gm_tjpqvfd72o62u gm_l10; /* info */
    gm_t88rcucg1b7uk gm_l11; /* t */
    void * gm_l12; /* tys */
    gm_tlcm4lvu3g1a8 gm_l13; /* p */
    gm_tlcm4lvu3g1a8 gm_l14; /* p */
    GM_STACK_CHECK(&F, 1112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l15;
    void * gm_l16;
    gm_t8cc1mtbrhlpt gm_l17;
    gm_tb7u19loo3j87 gm_l18;
    gm_tb7u19loo3j87 gm_l19;
    void * t13 = gm_l2;
    void * t14 = gm_f_construction_call_ktqtrpo(t13);
    gm_l15 = t14;
    uint8_t t15 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
    if (t15) {
        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l15));
        gm_l4 = t16;
    } else {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, (((uint8_t *)t17) + 384));
        gm_tl874t2atnlh3 t19 = gm_l3;
        void * t20 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t20;
        goto gm_fret;
    }
    {
        {
            void * t21 = gm_l4;
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)18ULL));
            if (!t23) {
                goto gm_lb2;
            }
            gm_b16_8 t24 = GM_LD(gm_b16_8, (((((uint8_t *)t21) + 8) + 8) + 8));
            gm_l5 = t24;
            gm_b16_8 t25 = gm_l1;
            gm_l6 = t25;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t26 = gm_l7;
                    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t28 = (t26 < t27);
                    if (!t28) {
                        goto gm_lb3;
                    }
                    {
                        void * t29 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t31 = gm_l7;
                        {
                            {
                                memmove(((uint8_t *)&F.l8), (((uint8_t *)t29) + (uintptr_t)t31 * 72), 72);
                                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                                gm_b16_8 t33;
                                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_sqes10usq4q5e));
                                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(3));
                                uint8_t t34 = (gm_eq0iqiubfm7e(((uint8_t *)&t32), ((uint8_t *)&t33)));
                                if (t34) {
                                    void * t35 = gm_l0;
                                    void * t36 = GM_LD(void *, (((uint8_t *)t35) + 384));
                                    void * t37 = gm_l0;
                                    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 392));
                                    void * t39 = gm_l2;
                                    void * t40 = gm_f_without_call_t1kfc9e((void *)NULL, cx, NULL, t39);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tl874t2atnlh3 t41 = gm_l3;
                                    gm_t88rcucg1b7uk t42 = gm_f_soa_type_expr_go3p0n7((void *)NULL, cx, NULL, t36, t38, t40, t41);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l9 = t42;
                                    {
                                        void * t43 = gm_l0;
                                        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 384));
                                        gm_t88rcucg1b7uk t45 = gm_l9;
                                        gm_f_soa_info_pq4q43l((void *)&gm_l17, t44, GM_CONV(gm_csguankko4lmhd, t45));
                                    }
                                    uint8_t t46 = (uint8_t)((((uint8_t *)&gm_l17))[32] != 0);
                                    if (t46) {
                                        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l17), 32);
                                    } else {
                                        void * t47 = gm_l0;
                                        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 384));
                                        gm_tl874t2atnlh3 t49 = gm_l3;
                                        void * t50 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t48, t49);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t50;
                                        goto gm_fret;
                                    }
                                    {
                                        void * t51 = gm_l0;
                                        gm_t88rcucg1b7uk t52 = gm_l9;
                                        gm_b16_8 t53 = gm_l5;
                                        gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
                                        gm_tl874t2atnlh3 t55 = gm_l3;
                                        void * t56 = gm_f_soa_construct_8nun9tl((void *)NULL, cx, NULL, t51, t52, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l10)), t54, t55);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t56;
                                        goto gm_fret;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 12, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t57 = gm_l7;
                    uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t58;
                }
            }
gm_lb3:;
            void * t59 = gm_l0;
            void * t60 = GM_LD(void *, (((uint8_t *)t59) + 384));
            void * t61 = gm_l0;
            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t61) + 392));
            gm_b16_8 t63 = gm_l1;
            void * t64 = gm_l2;
            void * t65 = gm_f_without_call_t1kfc9e((void *)NULL, cx, NULL, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tl874t2atnlh3 t66 = gm_l3;
            gm_t88rcucg1b7uk t67 = gm_f_vector_type_8ofo3gl((void *)NULL, cx, NULL, t60, t62, t63, t65, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t67;
            void * t68 = gm_l0;
            void * t69 = GM_LD(void *, (((uint8_t *)t68) + 384));
            void * t70 = (void *)(((uint8_t *)t69) + 8);
            gm_l12 = t70;
            {
                {
                    void * t71 = gm_l12;
                    gm_t88rcucg1b7uk t72 = gm_l11;
                    gm_f_vector_parts_crrfopm((void *)&gm_l18, t71, GM_CONV(gm_csguankko4lmhd, t72));
                    uint8_t t73 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
                    if (!t73) {
                        goto gm_lb9;
                    }
                    gm_tlcm4lvu3g1a8 t74 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l18));
                    gm_l13 = t74;
                    void * t75 = gm_l0;
                    gm_t88rcucg1b7uk t76 = gm_l11;
                    gm_tkn42u7na3t81 t77;
                    GM_ST(uint8_t, (uint8_t *)&t77 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t77 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t77), t76);
                    ((uint8_t *)&t77)[4] = 1;
                    uint64_t t78 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                    gm_tf5srh4mp4b3i t79;
                    GM_ST(uint8_t, (uint8_t *)&t79 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t79 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t79 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t79), t78);
                    ((uint8_t *)&t79)[8] = 1;
                    gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l13) + 8));
                    gm_b16_8 t81 = gm_l5;
                    gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
                    gm_tl874t2atnlh3 t83 = gm_l3;
                    void * t84 = gm_f_construct_array_qkofm98((void *)NULL, cx, NULL, t75, t77, t79, t80, t82, t83);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t84;
                    goto gm_fret;
                }
gm_lb9:;
            }
gm_lb8:;
            {
                {
                    void * t85 = gm_l12;
                    gm_t88rcucg1b7uk t86 = gm_l11;
                    gm_f_math_vector_parts_49c7865((void *)&gm_l19, t85, GM_CONV(gm_csguankko4lmhd, t86));
                    uint8_t t87 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                    if (!t87) {
                        goto gm_lb11;
                    }
                    gm_tlcm4lvu3g1a8 t88 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l19));
                    gm_l14 = t88;
                    void * t89 = gm_l0;
                    gm_t88rcucg1b7uk t90 = gm_l11;
                    gm_tkn42u7na3t81 t91;
                    GM_ST(uint8_t, (uint8_t *)&t91 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t91 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t91), t90);
                    ((uint8_t *)&t91)[4] = 1;
                    uint64_t t92 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                    gm_tf5srh4mp4b3i t93;
                    GM_ST(uint8_t, (uint8_t *)&t93 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t93 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t93 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t93), t92);
                    ((uint8_t *)&t93)[8] = 1;
                    gm_t88rcucg1b7uk t94 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 8));
                    gm_b16_8 t95 = gm_l5;
                    gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
                    gm_tl874t2atnlh3 t97 = gm_l3;
                    void * t98 = gm_f_construct_array_qkofm98((void *)NULL, cx, NULL, t89, t91, t93, t94, t96, t97);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t98;
                    goto gm_fret;
                }
gm_lb11:;
            }
gm_lb10:;
            void * t99 = gm_l0;
            void * t100 = GM_LD(void *, (((uint8_t *)t99) + 384));
            gm_tl874t2atnlh3 t101 = gm_l3;
            void * t102 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t100, t101);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t102;
            goto gm_lb1;
        }
gm_lb2:;
        void * t103 = gm_l0;
        void * t104 = GM_LD(void *, (((uint8_t *)t103) + 384));
        gm_tl874t2atnlh3 t105 = gm_l3;
        void * t106 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t104, t105);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t106;
        goto gm_fret;
        gm_l16 = ((void *)0);
    }
gm_lb1:;
    void * t107 = gm_l16;
    F.ret = t107;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_vector_construction_fhm2mm5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_vector_construction_fhm2mm5 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* attrs */
    void * gm_l2; /* inner */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* call */
    gm_b16_8 gm_l5; /* args */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t88rcucg1b7uk gm_l9; /* st */
    gm_tjpqvfd72o62u gm_l10; /* info */
    gm_t88rcucg1b7uk gm_l11; /* t */
    void * gm_l12; /* tys */
    gm_tlcm4lvu3g1a8 gm_l13; /* p */
    gm_tlcm4lvu3g1a8 gm_l14; /* p */
    GM_STACK_CHECK(&F, 1112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l15;
    void * gm_l16;
    gm_t8cc1mtbrhlpt gm_l17;
    gm_tb7u19loo3j87 gm_l18;
    gm_tb7u19loo3j87 gm_l19;
    void * t13 = gm_l2;
    void * t14 = gm_f_construction_call_ktqtrpo(t13);
    gm_l15 = t14;
    uint8_t t15 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
    if (t15) {
        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l15));
        gm_l4 = t16;
    } else {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, (((uint8_t *)t17) + 384));
        gm_tl874t2atnlh3 t19 = gm_l3;
        void * t20 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t20;
        goto gm_fret;
    }
    {
        {
            void * t21 = gm_l4;
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)18ULL));
            if (!t23) {
                goto gm_lb2;
            }
            gm_b16_8 t24 = GM_LD(gm_b16_8, (((((uint8_t *)t21) + 8) + 8) + 8));
            gm_l5 = t24;
            gm_b16_8 t25 = gm_l1;
            gm_l6 = t25;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t26 = gm_l7;
                    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t28 = (t26 < t27);
                    if (!t28) {
                        goto gm_lb3;
                    }
                    {
                        void * t29 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t31 = gm_l7;
                        {
                            {
                                memmove(((uint8_t *)&F.l8), (((uint8_t *)t29) + (uintptr_t)t31 * 72), 72);
                                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                                gm_b16_8 t33;
                                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_sqes10usq4q5e));
                                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(3));
                                uint8_t t34 = (gm_eq0iqiubfm7e(((uint8_t *)&t32), ((uint8_t *)&t33)));
                                if (t34) {
                                    void * t35 = gm_l0;
                                    void * t36 = GM_LD(void *, (((uint8_t *)t35) + 384));
                                    void * t37 = gm_l0;
                                    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 392));
                                    void * t39 = gm_l2;
                                    void * t40 = gm_f_without_call_t1kfc9e_sso7d0d((void *)NULL, cx, NULL, t39);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tl874t2atnlh3 t41 = gm_l3;
                                    gm_t88rcucg1b7uk t42 = gm_f_soa_type_expr_go3p0n7_sso7d0d((void *)NULL, cx, NULL, t36, t38, t40, t41);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l9 = t42;
                                    {
                                        void * t43 = gm_l0;
                                        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 384));
                                        gm_t88rcucg1b7uk t45 = gm_l9;
                                        gm_f_soa_info_pq4q43l((void *)&gm_l17, t44, GM_CONV(gm_csguankko4lmhd, t45));
                                    }
                                    uint8_t t46 = (uint8_t)((((uint8_t *)&gm_l17))[32] != 0);
                                    if (t46) {
                                        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l17), 32);
                                    } else {
                                        void * t47 = gm_l0;
                                        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 384));
                                        gm_tl874t2atnlh3 t49 = gm_l3;
                                        void * t50 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t48, t49);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t50;
                                        goto gm_fret;
                                    }
                                    {
                                        void * t51 = gm_l0;
                                        gm_t88rcucg1b7uk t52 = gm_l9;
                                        gm_b16_8 t53 = gm_l5;
                                        gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
                                        gm_tl874t2atnlh3 t55 = gm_l3;
                                        void * t56 = gm_f_soa_construct_8nun9tl_sso7d0d((void *)NULL, cx, NULL, t51, t52, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l10)), t54, t55);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t56;
                                        goto gm_fret;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 12, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t57 = gm_l7;
                    uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t58;
                }
            }
gm_lb3:;
            void * t59 = gm_l0;
            void * t60 = GM_LD(void *, (((uint8_t *)t59) + 384));
            void * t61 = gm_l0;
            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t61) + 392));
            gm_b16_8 t63 = gm_l1;
            void * t64 = gm_l2;
            void * t65 = gm_f_without_call_t1kfc9e_sso7d0d((void *)NULL, cx, NULL, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tl874t2atnlh3 t66 = gm_l3;
            gm_t88rcucg1b7uk t67 = gm_f_vector_type_8ofo3gl_sso7d0d((void *)NULL, cx, NULL, t60, t62, t63, t65, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t67;
            void * t68 = gm_l0;
            void * t69 = GM_LD(void *, (((uint8_t *)t68) + 384));
            void * t70 = (void *)(((uint8_t *)t69) + 8);
            gm_l12 = t70;
            {
                {
                    void * t71 = gm_l12;
                    gm_t88rcucg1b7uk t72 = gm_l11;
                    gm_f_vector_parts_crrfopm((void *)&gm_l18, t71, GM_CONV(gm_csguankko4lmhd, t72));
                    uint8_t t73 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
                    if (!t73) {
                        goto gm_lb9;
                    }
                    gm_tlcm4lvu3g1a8 t74 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l18));
                    gm_l13 = t74;
                    void * t75 = gm_l0;
                    gm_t88rcucg1b7uk t76 = gm_l11;
                    gm_tkn42u7na3t81 t77;
                    GM_ST(uint8_t, (uint8_t *)&t77 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t77 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t77), t76);
                    ((uint8_t *)&t77)[4] = 1;
                    uint64_t t78 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                    gm_tf5srh4mp4b3i t79;
                    GM_ST(uint8_t, (uint8_t *)&t79 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t79 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t79 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t79), t78);
                    ((uint8_t *)&t79)[8] = 1;
                    gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l13) + 8));
                    gm_b16_8 t81 = gm_l5;
                    gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
                    gm_tl874t2atnlh3 t83 = gm_l3;
                    void * t84 = gm_f_construct_array_qkofm98_sso7d0d((void *)NULL, cx, NULL, t75, t77, t79, t80, t82, t83);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t84;
                    goto gm_fret;
                }
gm_lb9:;
            }
gm_lb8:;
            {
                {
                    void * t85 = gm_l12;
                    gm_t88rcucg1b7uk t86 = gm_l11;
                    gm_f_math_vector_parts_49c7865((void *)&gm_l19, t85, GM_CONV(gm_csguankko4lmhd, t86));
                    uint8_t t87 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                    if (!t87) {
                        goto gm_lb11;
                    }
                    gm_tlcm4lvu3g1a8 t88 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l19));
                    gm_l14 = t88;
                    void * t89 = gm_l0;
                    gm_t88rcucg1b7uk t90 = gm_l11;
                    gm_tkn42u7na3t81 t91;
                    GM_ST(uint8_t, (uint8_t *)&t91 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t91 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t91), t90);
                    ((uint8_t *)&t91)[4] = 1;
                    uint64_t t92 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                    gm_tf5srh4mp4b3i t93;
                    GM_ST(uint8_t, (uint8_t *)&t93 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t93 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t93 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t93), t92);
                    ((uint8_t *)&t93)[8] = 1;
                    gm_t88rcucg1b7uk t94 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 8));
                    gm_b16_8 t95 = gm_l5;
                    gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
                    gm_tl874t2atnlh3 t97 = gm_l3;
                    void * t98 = gm_f_construct_array_qkofm98_sso7d0d((void *)NULL, cx, NULL, t89, t91, t93, t94, t96, t97);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t98;
                    goto gm_fret;
                }
gm_lb11:;
            }
gm_lb10:;
            void * t99 = gm_l0;
            void * t100 = GM_LD(void *, (((uint8_t *)t99) + 384));
            gm_tl874t2atnlh3 t101 = gm_l3;
            void * t102 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t100, t101);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t102;
            goto gm_lb1;
        }
gm_lb2:;
        void * t103 = gm_l0;
        void * t104 = GM_LD(void *, (((uint8_t *)t103) + 384));
        gm_tl874t2atnlh3 t105 = gm_l3;
        void * t106 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t104, t105);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t106;
        goto gm_fret;
        gm_l16 = ((void *)0);
    }
gm_lb1:;
    void * t107 = gm_l16;
    F.ret = t107;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_vector_conversion_32a9cuf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_vector_conversion_32a9cuf F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* target */
    void * gm_l2; /* x */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* st */
    uint64_t gm_l6; /* n */
    gm_t88rcucg1b7uk gm_l7; /* a */
    gm_tnnjeerolos0a gm_l8; /* ka */
    uint64_t gm_l9; /* m */
    gm_t88rcucg1b7uk gm_l10; /* b */
    gm_tnnjeerolos0a gm_l11; /* kb */
    uint8_t gm_l12; /* both */
    gm_tn3r4rvlh0rsv gm_l13; /* <temporary array> */
    gm_tn3r4rvlh0rsv gm_l14; /* <temporary array> */
    void * gm_l16; /* v */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    gm_tn3r4rvlh0rsv gm_l21; /* <temporary array> */
    gm_b16_8 gm_l22; /* why */
    GM_STACK_CHECK(&F, 2012u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    void * gm_l26;
    gm_tlehlk3mrhb8h gm_l27;
    void * gm_l28;
    gm_tlehlk3mrhb8h gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, (((uint8_t *)t17) + 384));
        void * t19 = (void *)(((uint8_t *)t18) + 8);
        gm_l4 = t19;
        void * t20 = gm_l0;
        void * t21 = (void *)(((uint8_t *)t20) + 440);
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 384));
        void * t24 = gm_l2;
        gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t24));
        gm_t88rcucg1b7uk t26 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t21, t23, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t26;
        void * t27 = gm_l4;
        gm_t88rcucg1b7uk t28 = gm_l1;
        uint8_t t29 = gm_f_is_vector_gkq6b88(t27, GM_CONV(gm_csguankko4lmhd, t28));
        if (t29) {
            gm_l25 = ((uint8_t)1);
        } else {
            void * t30 = gm_l4;
            gm_t88rcucg1b7uk t31 = gm_l5;
            uint8_t t32 = gm_f_is_vector_gkq6b88(t30, GM_CONV(gm_csguankko4lmhd, t31));
            gm_l25 = t32;
        }
        uint8_t t33 = gm_l25;
        if (t33) {
            gm_l24 = ((uint8_t)1);
        } else {
            void * t34 = gm_l4;
            gm_t88rcucg1b7uk t35 = gm_l1;
            uint8_t t36 = gm_f_is_math_vector_09mtuao(t34, GM_CONV(gm_csguankko4lmhd, t35));
            gm_l24 = t36;
        }
        uint8_t t37 = gm_l24;
        if (t37) {
            gm_l23 = ((uint8_t)1);
        } else {
            void * t38 = gm_l4;
            gm_t88rcucg1b7uk t39 = gm_l5;
            uint8_t t40 = gm_f_is_math_vector_09mtuao(t38, GM_CONV(gm_csguankko4lmhd, t39));
            gm_l23 = t40;
        }
        uint8_t t41 = gm_l23;
        uint8_t t42 = (uint8_t)!t41;
        if (t42) {
            F.ret = ((void *)0);
            goto gm_fret;
        }
        {
            {
                void * t43 = gm_l4;
                gm_t88rcucg1b7uk t44 = gm_l5;
                gm_f_kind_jcnt4hm((void *)&gm_l27, t43, GM_CONV(gm_csguankko4lmhd, t44));
                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                uint8_t t46 = (uint8_t)(t45 == ((uint8_t)11ULL));
                if (!t46) {
                    goto gm_lb2;
                }
                uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                gm_l6 = t47;
                gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l27) + 8) + 8));
                gm_l7 = t48;
                gm_tnnjeerolos0a t49 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l27) + 8) + 12));
                gm_l8 = t49;
                {
                    {
                        {
                            void * t50 = gm_l4;
                            gm_t88rcucg1b7uk t51 = gm_l1;
                            gm_f_kind_jcnt4hm((void *)&gm_l29, t50, GM_CONV(gm_csguankko4lmhd, t51));
                        }
                        uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                        uint8_t t53 = (uint8_t)(t52 == ((uint8_t)11ULL));
                        if (!t53) {
                            goto gm_lb4;
                        }
                        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                        gm_l9 = t54;
                        gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l29) + 8) + 8));
                        gm_l10 = t55;
                        gm_tnnjeerolos0a t56 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l29) + 8) + 12));
                        gm_l11 = t56;
                        gm_tnnjeerolos0a t57 = gm_l8;
                        gm_tnnjeerolos0a t58 = gm_l11;
                        uint8_t t59 = (gm_eqb2ul45tidi(((uint8_t *)&t57), ((uint8_t *)&t58)));
                        if (t59) {
                            gm_tnnjeerolos0a t60 = gm_l8;
                            gm_tnnjeerolos0a t61;
                            GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)2ULL));
                            gm_tnnjeerolos0a t62;
                            GM_ST(uint8_t, (uint8_t *)&t62 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t62 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t62 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)3ULL));
                            gm_tcf2f71ra2nps t63;
                            GM_ST(gm_tnnjeerolos0a, ((uint8_t *)&t63 + 0), t61);
                            GM_ST(gm_tnnjeerolos0a, ((uint8_t *)&t63 + 8), t62);
                            uint8_t t64 = 0;
                            if (gm_eqb2ul45tidi(((uint8_t *)&t63) + 0, ((uint8_t *)&t60))) t64 = 1;
                            if (gm_eqb2ul45tidi(((uint8_t *)&t63) + 8, ((uint8_t *)&t60))) t64 = 1;
                            uint8_t t65 = (uint8_t)(t64);
                            gm_l30 = t65;
                        } else {
                            gm_l30 = ((uint8_t)0);
                        }
                        uint8_t t66 = gm_l30;
                        gm_l12 = t66;
                        {
                            {
                                uint64_t t67 = gm_l6;
                                uint64_t t68 = gm_l9;
                                uint8_t t69 = ((t67 == t68));
                                if (!t69) {
                                    goto gm_lb6;
                                }
                                gm_t88rcucg1b7uk t70 = gm_l7;
                                gm_t88rcucg1b7uk t71 = gm_l10;
                                uint8_t t72 = (gm_eq9m6mvtmgde(((uint8_t *)&t70), ((uint8_t *)&t71)));
                                if (!t72) {
                                    goto gm_lb6;
                                }
                                uint8_t t73 = gm_l12;
                                if (t73) {
                                    gm_l32 = ((uint8_t)1);
                                } else {
                                    gm_tnnjeerolos0a t74 = gm_l8;
                                    uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&t74) + 0));
                                    uint8_t t76 = (uint8_t)((t75 == ((uint8_t)0ULL)));
                                    gm_tnnjeerolos0a t77;
                                    GM_ST(uint8_t, (uint8_t *)&t77 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t77 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t77 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)0ULL));
                                    gm_l32 = t76;
                                }
                                uint8_t t78 = gm_l32;
                                if (t78) {
                                    gm_l31 = ((uint8_t)1);
                                } else {
                                    gm_tnnjeerolos0a t79 = gm_l11;
                                    uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&t79) + 0));
                                    uint8_t t81 = (uint8_t)((t80 == ((uint8_t)0ULL)));
                                    gm_tnnjeerolos0a t82;
                                    GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t82 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)0ULL));
                                    gm_l31 = t81;
                                }
                                uint8_t t83 = gm_l31;
                                if (!t83) {
                                    goto gm_lb6;
                                }
                                gm_t88rcucg1b7uk t84 = gm_l1;
                                void * t85 = gm_l2;
                                gm_tn3r4rvlh0rsv t86;
                                GM_ST(void *, ((uint8_t *)&t86 + 0), t85);
                                gm_t15hmfia7l7vj t87;
                                GM_ST(uint8_t, (uint8_t *)&t87 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t87 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t87 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)8ULL));
                                gm_l13 = t86;
                                void * t88 = (void *)((uint8_t *)&gm_l13);
                                uint64_t t89 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t90;
                                GM_ST(void *, (uint8_t *)&t90, (void *)(((uint8_t *)t88 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(t89));
                                gm_tl874t2atnlh3 t91 = gm_l3;
                                void * t92 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t87, t84, t90, t91);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t92;
                                goto gm_fret;
                            }
gm_lb6:;
                        }
gm_lb5:;
                        {
                            {
                                uint8_t t93 = gm_l12;
                                if (!t93) {
                                    goto gm_lb8;
                                }
                                uint64_t t94 = gm_l6;
                                uint64_t t95 = gm_l9;
                                uint8_t t96 = ((t94 == t95));
                                if (!t96) {
                                    goto gm_lb8;
                                }
                                void * t97 = gm_l0;
                                void * t98 = GM_LD(void *, (((uint8_t *)t97) + 384));
                                gm_t88rcucg1b7uk t99 = gm_l7;
                                gm_t88rcucg1b7uk t100 = gm_l10;
                                uint8_t t101 = gm_f_lossless_a54o69s(t98, GM_CONV(gm_csguankko4lmhd, t99), GM_CONV(gm_csguankko4lmhd, t100));
                                if (!t101) {
                                    goto gm_lb8;
                                }
                                gm_tnnjeerolos0a t102 = gm_l8;
                                uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&t102) + 0));
                                uint8_t t104 = (uint8_t)((t103 == ((uint8_t)2ULL)));
                                gm_tnnjeerolos0a t105;
                                GM_ST(uint8_t, (uint8_t *)&t105 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t105 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t105 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)2ULL));
                                if (t104) {
                                    gm_t88rcucg1b7uk t106 = gm_l1;
                                    void * t107 = gm_l2;
                                    gm_tn3r4rvlh0rsv t108;
                                    GM_ST(void *, ((uint8_t *)&t108 + 0), t107);
                                    gm_t15hmfia7l7vj t109;
                                    GM_ST(uint8_t, (uint8_t *)&t109 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t109 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t109 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t109 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)58ULL));
                                    gm_l14 = t108;
                                    void * t110 = (void *)((uint8_t *)&gm_l14);
                                    uint64_t t111 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                    gm_b16_8 t112;
                                    GM_ST(void *, (uint8_t *)&t112, (void *)(((uint8_t *)t110 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                    GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(t111));
                                    gm_tl874t2atnlh3 t113 = gm_l3;
                                    void * t114 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t109, t106, t112, t113);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t114;
                                    goto gm_fret;
                                }
                                {
                                    gm_trqfvmjtt4sij t115;
                                    gm_f_list_ir0h3tc_2((void *)&t115, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l15 = t115;
                                }
                                void * t116 = gm_l0;
                                void * t117 = gm_l2;
                                void * t118 = (void *)((uint8_t *)&F.l15);
                                void * t119 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t116, t117, t118);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l16 = t119;
                                {
                                    gm_trqfvmjtt4sij t120;
                                    gm_f_list_vp1djv1_2((void *)&t120, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l17 = t120;
                                }
                                gm_l19 = ((uint64_t)0ULL);
                                uint64_t t121 = gm_l6;
                                gm_l18 = t121;
                                {
                                    for (;;) {
                                        uint64_t t122 = gm_l19;
                                        uint64_t t123 = gm_l18;
                                        uint8_t t124 = (t122 < t123);
                                        if (!t124) {
                                            goto gm_lb9;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t125 = gm_l19;
                                                    gm_l20 = t125;
                                                    void * t126 = (void *)((uint8_t *)&F.l17);
                                                    gm_t88rcucg1b7uk t127 = gm_l10;
                                                    void * t128 = gm_l0;
                                                    void * t129 = gm_l16;
                                                    gm_t88rcucg1b7uk t130 = gm_l7;
                                                    uint64_t t131 = gm_l20;
                                                    gm_t15hmfia7l7vj t132;
                                                    GM_ST(uint8_t, (uint8_t *)&t132 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t132 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t132 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t132 + 8, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)0ULL));
                                                    void * t133 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t128, t129, t130, t131);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tn3r4rvlh0rsv t134;
                                                    GM_ST(void *, ((uint8_t *)&t134 + 0), t133);
                                                    gm_l21 = t134;
                                                    void * t135 = (void *)((uint8_t *)&gm_l21);
                                                    uint64_t t136 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                    gm_b16_8 t137;
                                                    GM_ST(void *, (uint8_t *)&t137, (void *)(((uint8_t *)t135 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t137 + 8, (uintptr_t)(t136));
                                                    gm_tl874t2atnlh3 t138 = gm_l3;
                                                    void * t139 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t132, t127, t137, t138);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t140 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t126, &(*(gm_tu9od693vb52r *)((uint8_t *)t139)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb12;
                                                }
gm_lb13:;
                                                gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 420, 9);
                                            }
gm_lb12:;
                                        }
gm_lb11:;
                                        uint64_t t141 = gm_l19;
                                        uint64_t t142 = (uint64_t)((uint64_t)t141 + (uint64_t)((uint64_t)1ULL));
                                        gm_l19 = t142;
                                    }
                                }
gm_lb9:;
                                {
                                    gm_t88rcucg1b7uk t143 = gm_l1;
                                    gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                                    gm_t88rcucg1b7uk t145 = gm_l1;
                                    gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                                    gm_tl874t2atnlh3 t147 = gm_l3;
                                    gm_t2utdmquh0c0o t148;
                                    memset(&t148, 0, sizeof t148);
                                    GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)37ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t148 + 8), t146);
                                    void * t149 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t145, &t148, t147);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tl874t2atnlh3 t150 = gm_l3;
                                    void * t151 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t143, t144, t149, t150);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t151;
                                    goto gm_fret;
                                }
                            }
gm_lb8:;
                        }
gm_lb7:;
                        {
                            {
                                uint8_t t152 = gm_l12;
                                if (!t152) {
                                    goto gm_lb15;
                                }
                                uint64_t t153 = gm_l6;
                                uint64_t t154 = gm_l9;
                                uint8_t t155 = ((t153 == t154));
                                if (!t155) {
                                    goto gm_lb15;
                                }
                                void * t156 = gm_l0;
                                gm_t88rcucg1b7uk t157 = gm_l7;
                                gm_b16_8 t158 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t156, t157);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t159 = gm_l0;
                                gm_t88rcucg1b7uk t160 = gm_l10;
                                gm_b16_8 t161 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t159, t160);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t162;
                                GM_ST(gm_b16_8, ((uint8_t *)&t162 + 0), t158);
                                GM_ST(gm_b16_8, ((uint8_t *)&t162 + 16), t161);
                                gm_b16_8 t163 = gm_f_format_mrlevsk((void *)NULL, cx, NULL, &t162);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&t163));
                                gm_l22 = t164;
                                goto gm_lb14;
                            }
gm_lb15:;
                            gm_b16_8 t165;
                            GM_ST(void *, (uint8_t *)&t165, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t165 + 8, (uintptr_t)(0));
                            gm_l22 = t165;
                        }
gm_lb14:;
                        {
                            void * t166 = gm_l0;
                            gm_tl874t2atnlh3 t167 = gm_l3;
                            void * t168 = gm_l0;
                            gm_t88rcucg1b7uk t169 = gm_l5;
                            gm_b16_8 t170 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t168, t169);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t171 = gm_l0;
                            gm_t88rcucg1b7uk t172 = gm_l1;
                            gm_b16_8 t173 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t171, t172);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t174 = gm_l22;
                            gm_tfeab279c16rr t175;
                            GM_ST(gm_b16_8, ((uint8_t *)&t175 + 0), t170);
                            GM_ST(gm_b16_8, ((uint8_t *)&t175 + 16), t173);
                            GM_ST(gm_b16_8, ((uint8_t *)&t175 + 32), t174);
                            gm_b16_8 t176 = gm_f_format_d0lfl1k((void *)NULL, cx, NULL, &t175);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
                            gm_b0_1 t178 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t166, t167, t177);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t179 = gm_l0;
                        void * t180 = GM_LD(void *, (((uint8_t *)t179) + 384));
                        gm_tl874t2atnlh3 t181 = gm_l3;
                        void * t182 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t180, t181);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l28 = t182;
                        goto gm_lb3;
                    }
gm_lb4:;
                    void * t183 = gm_l0;
                    gm_tl874t2atnlh3 t184 = gm_l3;
                    void * t185 = gm_l0;
                    gm_t88rcucg1b7uk t186 = gm_l5;
                    gm_b16_8 t187 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t185, t186);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t188 = gm_l0;
                    gm_t88rcucg1b7uk t189 = gm_l1;
                    gm_b16_8 t190 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t188, t189);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t6j6smj7qoctu t191;
                    GM_ST(gm_b16_8, ((uint8_t *)&t191 + 0), t187);
                    GM_ST(gm_b16_8, ((uint8_t *)&t191 + 16), t190);
                    gm_b16_8 t192 = gm_f_format_9rhpk5t((void *)NULL, cx, NULL, &t191);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t193 = GM_LD(gm_b16_8, ((uint8_t *)&t192));
                    gm_b0_1 t194 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t183, t184, t193);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t195 = gm_l0;
                    void * t196 = GM_LD(void *, (((uint8_t *)t195) + 384));
                    gm_tl874t2atnlh3 t197 = gm_l3;
                    void * t198 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t196, t197);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t198;
                    goto gm_fret;
                    gm_l28 = ((void *)0);
                }
gm_lb3:;
                void * t199 = gm_l28;
                gm_l26 = t199;
                goto gm_lb1;
            }
gm_lb2:;
            void * t200 = gm_l0;
            gm_tl874t2atnlh3 t201 = gm_l3;
            void * t202 = gm_l0;
            gm_t88rcucg1b7uk t203 = gm_l5;
            gm_b16_8 t204 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t202, t203);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t205 = gm_l0;
            gm_t88rcucg1b7uk t206 = gm_l1;
            gm_b16_8 t207 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t205, t206);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t208;
            GM_ST(gm_b16_8, ((uint8_t *)&t208 + 0), t204);
            GM_ST(gm_b16_8, ((uint8_t *)&t208 + 16), t207);
            gm_b16_8 t209 = gm_f_format_9rhpk5t((void *)NULL, cx, NULL, &t208);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t210 = GM_LD(gm_b16_8, ((uint8_t *)&t209));
            gm_b0_1 t211 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t200, t201, t210);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t212 = gm_l0;
            void * t213 = GM_LD(void *, (((uint8_t *)t212) + 384));
            gm_tl874t2atnlh3 t214 = gm_l3;
            void * t215 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t213, t214);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t215;
            goto gm_fret;
            gm_l26 = ((void *)0);
        }
gm_lb1:;
    }
    {
        void * t216 = gm_l26;
        F.ret = t216;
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
__attribute__((aligned(4))) void * gm_f_vector_conversion_32a9cuf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_vector_conversion_32a9cuf F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* target */
    void * gm_l2; /* x */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* st */
    uint64_t gm_l6; /* n */
    gm_t88rcucg1b7uk gm_l7; /* a */
    gm_tnnjeerolos0a gm_l8; /* ka */
    uint64_t gm_l9; /* m */
    gm_t88rcucg1b7uk gm_l10; /* b */
    gm_tnnjeerolos0a gm_l11; /* kb */
    uint8_t gm_l12; /* both */
    gm_tn3r4rvlh0rsv gm_l13; /* <temporary array> */
    gm_tn3r4rvlh0rsv gm_l14; /* <temporary array> */
    void * gm_l16; /* v */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    gm_tn3r4rvlh0rsv gm_l21; /* <temporary array> */
    gm_b16_8 gm_l22; /* why */
    GM_STACK_CHECK(&F, 2012u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    void * gm_l26;
    gm_tlehlk3mrhb8h gm_l27;
    void * gm_l28;
    gm_tlehlk3mrhb8h gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, (((uint8_t *)t17) + 384));
        void * t19 = (void *)(((uint8_t *)t18) + 8);
        gm_l4 = t19;
        void * t20 = gm_l0;
        void * t21 = (void *)(((uint8_t *)t20) + 440);
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 384));
        void * t24 = gm_l2;
        gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t24));
        gm_t88rcucg1b7uk t26 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t21, t23, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t26;
        void * t27 = gm_l4;
        gm_t88rcucg1b7uk t28 = gm_l1;
        uint8_t t29 = gm_f_is_vector_gkq6b88(t27, GM_CONV(gm_csguankko4lmhd, t28));
        if (t29) {
            gm_l25 = ((uint8_t)1);
        } else {
            void * t30 = gm_l4;
            gm_t88rcucg1b7uk t31 = gm_l5;
            uint8_t t32 = gm_f_is_vector_gkq6b88(t30, GM_CONV(gm_csguankko4lmhd, t31));
            gm_l25 = t32;
        }
        uint8_t t33 = gm_l25;
        if (t33) {
            gm_l24 = ((uint8_t)1);
        } else {
            void * t34 = gm_l4;
            gm_t88rcucg1b7uk t35 = gm_l1;
            uint8_t t36 = gm_f_is_math_vector_09mtuao(t34, GM_CONV(gm_csguankko4lmhd, t35));
            gm_l24 = t36;
        }
        uint8_t t37 = gm_l24;
        if (t37) {
            gm_l23 = ((uint8_t)1);
        } else {
            void * t38 = gm_l4;
            gm_t88rcucg1b7uk t39 = gm_l5;
            uint8_t t40 = gm_f_is_math_vector_09mtuao(t38, GM_CONV(gm_csguankko4lmhd, t39));
            gm_l23 = t40;
        }
        uint8_t t41 = gm_l23;
        uint8_t t42 = (uint8_t)!t41;
        if (t42) {
            F.ret = ((void *)0);
            goto gm_fret;
        }
        {
            {
                void * t43 = gm_l4;
                gm_t88rcucg1b7uk t44 = gm_l5;
                gm_f_kind_jcnt4hm((void *)&gm_l27, t43, GM_CONV(gm_csguankko4lmhd, t44));
                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                uint8_t t46 = (uint8_t)(t45 == ((uint8_t)11ULL));
                if (!t46) {
                    goto gm_lb2;
                }
                uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                gm_l6 = t47;
                gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l27) + 8) + 8));
                gm_l7 = t48;
                gm_tnnjeerolos0a t49 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l27) + 8) + 12));
                gm_l8 = t49;
                {
                    {
                        {
                            void * t50 = gm_l4;
                            gm_t88rcucg1b7uk t51 = gm_l1;
                            gm_f_kind_jcnt4hm((void *)&gm_l29, t50, GM_CONV(gm_csguankko4lmhd, t51));
                        }
                        uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                        uint8_t t53 = (uint8_t)(t52 == ((uint8_t)11ULL));
                        if (!t53) {
                            goto gm_lb4;
                        }
                        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                        gm_l9 = t54;
                        gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l29) + 8) + 8));
                        gm_l10 = t55;
                        gm_tnnjeerolos0a t56 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l29) + 8) + 12));
                        gm_l11 = t56;
                        gm_tnnjeerolos0a t57 = gm_l8;
                        gm_tnnjeerolos0a t58 = gm_l11;
                        uint8_t t59 = (gm_eqb2ul45tidi(((uint8_t *)&t57), ((uint8_t *)&t58)));
                        if (t59) {
                            gm_tnnjeerolos0a t60 = gm_l8;
                            gm_tnnjeerolos0a t61;
                            GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)2ULL));
                            gm_tnnjeerolos0a t62;
                            GM_ST(uint8_t, (uint8_t *)&t62 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t62 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t62 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)3ULL));
                            gm_tcf2f71ra2nps t63;
                            GM_ST(gm_tnnjeerolos0a, ((uint8_t *)&t63 + 0), t61);
                            GM_ST(gm_tnnjeerolos0a, ((uint8_t *)&t63 + 8), t62);
                            uint8_t t64 = 0;
                            if (gm_eqb2ul45tidi(((uint8_t *)&t63) + 0, ((uint8_t *)&t60))) t64 = 1;
                            if (gm_eqb2ul45tidi(((uint8_t *)&t63) + 8, ((uint8_t *)&t60))) t64 = 1;
                            uint8_t t65 = (uint8_t)(t64);
                            gm_l30 = t65;
                        } else {
                            gm_l30 = ((uint8_t)0);
                        }
                        uint8_t t66 = gm_l30;
                        gm_l12 = t66;
                        {
                            {
                                uint64_t t67 = gm_l6;
                                uint64_t t68 = gm_l9;
                                uint8_t t69 = ((t67 == t68));
                                if (!t69) {
                                    goto gm_lb6;
                                }
                                gm_t88rcucg1b7uk t70 = gm_l7;
                                gm_t88rcucg1b7uk t71 = gm_l10;
                                uint8_t t72 = (gm_eq9m6mvtmgde(((uint8_t *)&t70), ((uint8_t *)&t71)));
                                if (!t72) {
                                    goto gm_lb6;
                                }
                                uint8_t t73 = gm_l12;
                                if (t73) {
                                    gm_l32 = ((uint8_t)1);
                                } else {
                                    gm_tnnjeerolos0a t74 = gm_l8;
                                    uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&t74) + 0));
                                    uint8_t t76 = (uint8_t)((t75 == ((uint8_t)0ULL)));
                                    gm_tnnjeerolos0a t77;
                                    GM_ST(uint8_t, (uint8_t *)&t77 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t77 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t77 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)0ULL));
                                    gm_l32 = t76;
                                }
                                uint8_t t78 = gm_l32;
                                if (t78) {
                                    gm_l31 = ((uint8_t)1);
                                } else {
                                    gm_tnnjeerolos0a t79 = gm_l11;
                                    uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&t79) + 0));
                                    uint8_t t81 = (uint8_t)((t80 == ((uint8_t)0ULL)));
                                    gm_tnnjeerolos0a t82;
                                    GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t82 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)0ULL));
                                    gm_l31 = t81;
                                }
                                uint8_t t83 = gm_l31;
                                if (!t83) {
                                    goto gm_lb6;
                                }
                                gm_t88rcucg1b7uk t84 = gm_l1;
                                void * t85 = gm_l2;
                                gm_tn3r4rvlh0rsv t86;
                                GM_ST(void *, ((uint8_t *)&t86 + 0), t85);
                                gm_t15hmfia7l7vj t87;
                                GM_ST(uint8_t, (uint8_t *)&t87 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t87 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t87 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)8ULL));
                                gm_l13 = t86;
                                void * t88 = (void *)((uint8_t *)&gm_l13);
                                uint64_t t89 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t90;
                                GM_ST(void *, (uint8_t *)&t90, (void *)(((uint8_t *)t88 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(t89));
                                gm_tl874t2atnlh3 t91 = gm_l3;
                                void * t92 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t87, t84, t90, t91);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t92;
                                goto gm_fret;
                            }
gm_lb6:;
                        }
gm_lb5:;
                        {
                            {
                                uint8_t t93 = gm_l12;
                                if (!t93) {
                                    goto gm_lb8;
                                }
                                uint64_t t94 = gm_l6;
                                uint64_t t95 = gm_l9;
                                uint8_t t96 = ((t94 == t95));
                                if (!t96) {
                                    goto gm_lb8;
                                }
                                void * t97 = gm_l0;
                                void * t98 = GM_LD(void *, (((uint8_t *)t97) + 384));
                                gm_t88rcucg1b7uk t99 = gm_l7;
                                gm_t88rcucg1b7uk t100 = gm_l10;
                                uint8_t t101 = gm_f_lossless_a54o69s(t98, GM_CONV(gm_csguankko4lmhd, t99), GM_CONV(gm_csguankko4lmhd, t100));
                                if (!t101) {
                                    goto gm_lb8;
                                }
                                gm_tnnjeerolos0a t102 = gm_l8;
                                uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&t102) + 0));
                                uint8_t t104 = (uint8_t)((t103 == ((uint8_t)2ULL)));
                                gm_tnnjeerolos0a t105;
                                GM_ST(uint8_t, (uint8_t *)&t105 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t105 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t105 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)2ULL));
                                if (t104) {
                                    gm_t88rcucg1b7uk t106 = gm_l1;
                                    void * t107 = gm_l2;
                                    gm_tn3r4rvlh0rsv t108;
                                    GM_ST(void *, ((uint8_t *)&t108 + 0), t107);
                                    gm_t15hmfia7l7vj t109;
                                    GM_ST(uint8_t, (uint8_t *)&t109 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t109 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t109 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t109 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)58ULL));
                                    gm_l14 = t108;
                                    void * t110 = (void *)((uint8_t *)&gm_l14);
                                    uint64_t t111 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                    gm_b16_8 t112;
                                    GM_ST(void *, (uint8_t *)&t112, (void *)(((uint8_t *)t110 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                    GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(t111));
                                    gm_tl874t2atnlh3 t113 = gm_l3;
                                    void * t114 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t109, t106, t112, t113);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t114;
                                    goto gm_fret;
                                }
                                {
                                    gm_trqfvmjtt4sij t115;
                                    gm_f_list_ir0h3tc_2_sso7d0d((void *)&t115, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l15 = t115;
                                }
                                void * t116 = gm_l0;
                                void * t117 = gm_l2;
                                void * t118 = (void *)((uint8_t *)&F.l15);
                                void * t119 = gm_f_bind_temp_sa5rcbr_sso7d0d((void *)NULL, cx, NULL, t116, t117, t118);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l16 = t119;
                                {
                                    gm_trqfvmjtt4sij t120;
                                    gm_f_list_vp1djv1_2_sso7d0d((void *)&t120, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l17 = t120;
                                }
                                gm_l19 = ((uint64_t)0ULL);
                                uint64_t t121 = gm_l6;
                                gm_l18 = t121;
                                {
                                    for (;;) {
                                        uint64_t t122 = gm_l19;
                                        uint64_t t123 = gm_l18;
                                        uint8_t t124 = (t122 < t123);
                                        if (!t124) {
                                            goto gm_lb9;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t125 = gm_l19;
                                                    gm_l20 = t125;
                                                    void * t126 = (void *)((uint8_t *)&F.l17);
                                                    gm_t88rcucg1b7uk t127 = gm_l10;
                                                    void * t128 = gm_l0;
                                                    void * t129 = gm_l16;
                                                    gm_t88rcucg1b7uk t130 = gm_l7;
                                                    uint64_t t131 = gm_l20;
                                                    gm_t15hmfia7l7vj t132;
                                                    GM_ST(uint8_t, (uint8_t *)&t132 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t132 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t132 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t132 + 8, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)0ULL));
                                                    void * t133 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t128, t129, t130, t131);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tn3r4rvlh0rsv t134;
                                                    GM_ST(void *, ((uint8_t *)&t134 + 0), t133);
                                                    gm_l21 = t134;
                                                    void * t135 = (void *)((uint8_t *)&gm_l21);
                                                    uint64_t t136 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                    gm_b16_8 t137;
                                                    GM_ST(void *, (uint8_t *)&t137, (void *)(((uint8_t *)t135 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t137 + 8, (uintptr_t)(t136));
                                                    gm_tl874t2atnlh3 t138 = gm_l3;
                                                    void * t139 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t132, t127, t137, t138);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t140 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t126, &(*(gm_tu9od693vb52r *)((uint8_t *)t139)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb12;
                                                }
gm_lb13:;
                                                gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 420, 9);
                                            }
gm_lb12:;
                                        }
gm_lb11:;
                                        uint64_t t141 = gm_l19;
                                        uint64_t t142 = (uint64_t)((uint64_t)t141 + (uint64_t)((uint64_t)1ULL));
                                        gm_l19 = t142;
                                    }
                                }
gm_lb9:;
                                {
                                    gm_t88rcucg1b7uk t143 = gm_l1;
                                    gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                                    gm_t88rcucg1b7uk t145 = gm_l1;
                                    gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                                    gm_tl874t2atnlh3 t147 = gm_l3;
                                    gm_t2utdmquh0c0o t148;
                                    memset(&t148, 0, sizeof t148);
                                    GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)37ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t148 + 8), t146);
                                    void * t149 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t145, &t148, t147);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tl874t2atnlh3 t150 = gm_l3;
                                    void * t151 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t143, t144, t149, t150);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t151;
                                    goto gm_fret;
                                }
                            }
gm_lb8:;
                        }
gm_lb7:;
                        {
                            {
                                uint8_t t152 = gm_l12;
                                if (!t152) {
                                    goto gm_lb15;
                                }
                                uint64_t t153 = gm_l6;
                                uint64_t t154 = gm_l9;
                                uint8_t t155 = ((t153 == t154));
                                if (!t155) {
                                    goto gm_lb15;
                                }
                                void * t156 = gm_l0;
                                gm_t88rcucg1b7uk t157 = gm_l7;
                                gm_b16_8 t158 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t156, t157);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t159 = gm_l0;
                                gm_t88rcucg1b7uk t160 = gm_l10;
                                gm_b16_8 t161 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t159, t160);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t162;
                                GM_ST(gm_b16_8, ((uint8_t *)&t162 + 0), t158);
                                GM_ST(gm_b16_8, ((uint8_t *)&t162 + 16), t161);
                                gm_b16_8 t163 = gm_f_format_mrlevsk_sso7d0d((void *)NULL, cx, NULL, &t162);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&t163));
                                gm_l22 = t164;
                                goto gm_lb14;
                            }
gm_lb15:;
                            gm_b16_8 t165;
                            GM_ST(void *, (uint8_t *)&t165, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t165 + 8, (uintptr_t)(0));
                            gm_l22 = t165;
                        }
gm_lb14:;
                        {
                            void * t166 = gm_l0;
                            gm_tl874t2atnlh3 t167 = gm_l3;
                            void * t168 = gm_l0;
                            gm_t88rcucg1b7uk t169 = gm_l5;
                            gm_b16_8 t170 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t168, t169);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t171 = gm_l0;
                            gm_t88rcucg1b7uk t172 = gm_l1;
                            gm_b16_8 t173 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t171, t172);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t174 = gm_l22;
                            gm_tfeab279c16rr t175;
                            GM_ST(gm_b16_8, ((uint8_t *)&t175 + 0), t170);
                            GM_ST(gm_b16_8, ((uint8_t *)&t175 + 16), t173);
                            GM_ST(gm_b16_8, ((uint8_t *)&t175 + 32), t174);
                            gm_b16_8 t176 = gm_f_format_d0lfl1k_sso7d0d((void *)NULL, cx, NULL, &t175);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
                            gm_b0_1 t178 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t166, t167, t177);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t179 = gm_l0;
                        void * t180 = GM_LD(void *, (((uint8_t *)t179) + 384));
                        gm_tl874t2atnlh3 t181 = gm_l3;
                        void * t182 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t180, t181);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l28 = t182;
                        goto gm_lb3;
                    }
gm_lb4:;
                    void * t183 = gm_l0;
                    gm_tl874t2atnlh3 t184 = gm_l3;
                    void * t185 = gm_l0;
                    gm_t88rcucg1b7uk t186 = gm_l5;
                    gm_b16_8 t187 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t185, t186);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t188 = gm_l0;
                    gm_t88rcucg1b7uk t189 = gm_l1;
                    gm_b16_8 t190 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t188, t189);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t6j6smj7qoctu t191;
                    GM_ST(gm_b16_8, ((uint8_t *)&t191 + 0), t187);
                    GM_ST(gm_b16_8, ((uint8_t *)&t191 + 16), t190);
                    gm_b16_8 t192 = gm_f_format_9rhpk5t_sso7d0d((void *)NULL, cx, NULL, &t191);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t193 = GM_LD(gm_b16_8, ((uint8_t *)&t192));
                    gm_b0_1 t194 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t183, t184, t193);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t195 = gm_l0;
                    void * t196 = GM_LD(void *, (((uint8_t *)t195) + 384));
                    gm_tl874t2atnlh3 t197 = gm_l3;
                    void * t198 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t196, t197);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t198;
                    goto gm_fret;
                    gm_l28 = ((void *)0);
                }
gm_lb3:;
                void * t199 = gm_l28;
                gm_l26 = t199;
                goto gm_lb1;
            }
gm_lb2:;
            void * t200 = gm_l0;
            gm_tl874t2atnlh3 t201 = gm_l3;
            void * t202 = gm_l0;
            gm_t88rcucg1b7uk t203 = gm_l5;
            gm_b16_8 t204 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t202, t203);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t205 = gm_l0;
            gm_t88rcucg1b7uk t206 = gm_l1;
            gm_b16_8 t207 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t205, t206);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t208;
            GM_ST(gm_b16_8, ((uint8_t *)&t208 + 0), t204);
            GM_ST(gm_b16_8, ((uint8_t *)&t208 + 16), t207);
            gm_b16_8 t209 = gm_f_format_9rhpk5t_sso7d0d((void *)NULL, cx, NULL, &t208);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t210 = GM_LD(gm_b16_8, ((uint8_t *)&t209));
            gm_b0_1 t211 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t200, t201, t210);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t212 = gm_l0;
            void * t213 = GM_LD(void *, (((uint8_t *)t212) + 384));
            gm_tl874t2atnlh3 t214 = gm_l3;
            void * t215 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t213, t214);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t215;
            goto gm_fret;
            gm_l26 = ((void *)0);
        }
gm_lb1:;
    }
    {
        void * t216 = gm_l26;
        F.ret = t216;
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
__attribute__((aligned(4))) void * gm_f_vector_lane_conversion_chta07f(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_vector_lane_conversion_chta07f F;
    void * gm_l0; /* cx */
    void * gm_l1; /* recv */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    gm_b16_8 gm_l3; /* n */
    gm_b16_8 gm_l4; /* args */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* tys */
    gm_tlcm4lvu3g1a8 gm_l7; /* parts */
    gm_t88rcucg1b7uk gm_l8; /* lane */
    gm_t88rcucg1b7uk gm_l9; /* t */
    uint8_t gm_l10; /* from_float */
    uint8_t gm_l11; /* from_int */
    gm_t9qkh0rsooc8d gm_l12; /* op */
    uint8_t gm_l13; /* src_ok */
    gm_b16_8 gm_l14; /* msg */
    gm_tn3r4rvlh0rsv gm_l15; /* <temporary array> */
    GM_STACK_CHECK(&F, 1335u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tb7u19loo3j87 gm_l16;
    gm_tkn42u7na3t81 gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    gm_th2lqbo77pvsc gm_l22;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
    void * t17 = (void *)(((uint8_t *)t16) + 8);
    gm_l6 = t17;
    void * t18 = gm_l6;
    gm_t88rcucg1b7uk t19 = gm_l2;
    gm_f_vector_parts_crrfopm((void *)&gm_l16, t18, GM_CONV(gm_csguankko4lmhd, t19));
    uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
    if (t20) {
        gm_tlcm4lvu3g1a8 t21 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l16));
        gm_l7 = t21;
    } else {
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 384));
        gm_tl874t2atnlh3 t24 = gm_l5;
        void * t25 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t25;
        goto gm_fret;
    }
    gm_t88rcucg1b7uk t26 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
    gm_l8 = t26;
    void * t27 = gm_l0;
    gm_b16_8 t28 = gm_l4;
    gm_b16_8 t29 = gm_l3;
    gm_tl874t2atnlh3 t30 = gm_l5;
    uint8_t t31 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t27, t28, ((uint64_t)1ULL), t29, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t32 = (uint8_t)!t31;
    if (t32) {
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 384));
        gm_tl874t2atnlh3 t35 = gm_l5;
        void * t36 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t36;
        goto gm_fret;
    }
    void * t37 = gm_l0;
    gm_b16_8 t38 = gm_l4;
    gm_tl874t2atnlh3 t39 = gm_l5;
    gm_tkn42u7na3t81 t40 = gm_f_type_arg_grgffgp((void *)NULL, cx, NULL, t37, t38, ((uint64_t)0ULL), t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l17 = t40;
    uint8_t t41 = (uint8_t)((((uint8_t *)&gm_l17))[4] != 0);
    if (t41) {
        gm_t88rcucg1b7uk t42 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
        gm_l9 = t42;
    } else {
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 384));
        gm_tl874t2atnlh3 t45 = gm_l5;
        void * t46 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t44, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t46;
        goto gm_fret;
    }
    void * t47 = gm_l6;
    gm_t88rcucg1b7uk t48 = gm_l8;
    uint8_t t49 = gm_f_is_float_3jk89qu(t47, GM_CONV(gm_csguankko4lmhd, t48));
    gm_l10 = t49;
    void * t50 = gm_l6;
    gm_t88rcucg1b7uk t51 = gm_l8;
    uint8_t t52 = gm_f_is_integer_8d4f9ek(t50, GM_CONV(gm_csguankko4lmhd, t51));
    gm_l11 = t52;
    {
        {
            {
                {
                    gm_b16_8 t53 = gm_l3;
                    gm_b16_8 t54;
                    GM_ST(void *, (uint8_t *)&t54, (void *)(gm_s7f68g16j7a3o));
                    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(5));
                    uint8_t t55 = (gm_eq0iqiubfm7e(((uint8_t *)&t53), ((uint8_t *)&t54)));
                    if (!t55) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_b16_8 t56 = gm_l3;
                    gm_b16_8 t57;
                    GM_ST(void *, (uint8_t *)&t57, (void *)(gm_smfcg1br7cqb0));
                    GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(4));
                    uint8_t t58 = (gm_eq0iqiubfm7e(((uint8_t *)&t56), ((uint8_t *)&t57)));
                    if (!t58) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_t9qkh0rsooc8d t59;
            GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)1ULL));
            gm_l12 = t59;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_b16_8 t60 = gm_l3;
            gm_b16_8 t61;
            GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sjb60mo5hejk2));
            GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(5));
            uint8_t t62 = (gm_eq0iqiubfm7e(((uint8_t *)&t60), ((uint8_t *)&t61)));
            if (!t62) {
                goto gm_lb6;
            }
            gm_t9qkh0rsooc8d t63;
            GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)2ULL));
            gm_l12 = t63;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_b16_8 t64 = gm_l3;
            gm_b16_8 t65;
            GM_ST(void *, (uint8_t *)&t65, (void *)(gm_shne2m0cj5kgi));
            GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(5));
            uint8_t t66 = (gm_eq0iqiubfm7e(((uint8_t *)&t64), ((uint8_t *)&t65)));
            if (!t66) {
                goto gm_lb7;
            }
            gm_t9qkh0rsooc8d t67;
            GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)3ULL));
            gm_l12 = t67;
            goto gm_lb1;
        }
gm_lb7:;
        {
            gm_b16_8 t68 = gm_l3;
            gm_b16_8 t69;
            GM_ST(void *, (uint8_t *)&t69, (void *)(gm_shb5mqv6etf1t));
            GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(4));
            uint8_t t70 = (gm_eq0iqiubfm7e(((uint8_t *)&t68), ((uint8_t *)&t69)));
            if (!t70) {
                goto gm_lb8;
            }
            gm_t9qkh0rsooc8d t71;
            GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)4ULL));
            gm_l12 = t71;
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_t9qkh0rsooc8d t72;
            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)5ULL));
            gm_l12 = t72;
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 269, 22);
    }
gm_lb1:;
    gm_b16_8 t73 = gm_l3;
    gm_b16_8 t74;
    GM_ST(void *, (uint8_t *)&t74, (void *)(gm_smfcg1br7cqb0));
    GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(4));
    uint8_t t75 = (gm_eq0iqiubfm7e(((uint8_t *)&t73), ((uint8_t *)&t74)));
    if (t75) {
        uint8_t t76 = gm_l11;
        gm_l13 = t76;
    } else {
        gm_t9qkh0rsooc8d t77 = gm_l12;
        uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&t77) + 0));
        uint8_t t79 = (uint8_t)((t78 == ((uint8_t)5ULL)));
        gm_t9qkh0rsooc8d t80;
        GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)5ULL));
        if (t79) {
            uint8_t t81 = gm_l11;
            if (t81) {
                gm_l19 = ((uint8_t)1);
            } else {
                uint8_t t82 = gm_l10;
                gm_l19 = t82;
            }
            uint8_t t83 = gm_l19;
            gm_l18 = t83;
        } else {
            uint8_t t84 = gm_l10;
            gm_l18 = t84;
        }
        uint8_t t85 = gm_l18;
        gm_l13 = t85;
    }
    {
        {
            uint8_t t86 = gm_l11;
            if (!t86) {
                goto gm_lb11;
            }
            gm_b16_8 t87 = gm_l3;
            gm_b16_8 t88;
            GM_ST(void *, (uint8_t *)&t88, (void *)(gm_s7f68g16j7a3o));
            GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(5));
            uint8_t t89 = (gm_eq0iqiubfm7e(((uint8_t *)&t87), ((uint8_t *)&t88)));
            if (!t89) {
                goto gm_lb11;
            }
            void * t90 = gm_l0;
            gm_tl874t2atnlh3 t91 = gm_l5;
            void * t92 = gm_l0;
            gm_t88rcucg1b7uk t93 = gm_l2;
            gm_b16_8 t94 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t92, t93);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t95;
            GM_ST(gm_b16_8, ((uint8_t *)&t95 + 0), t94);
            gm_b16_8 t96 = gm_f_format_i57at5e((void *)NULL, cx, NULL, t95);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&t96));
            gm_b0_1 t98 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t90, t91, t97);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t99 = gm_l0;
            void * t100 = GM_LD(void *, (((uint8_t *)t99) + 384));
            gm_tl874t2atnlh3 t101 = gm_l5;
            void * t102 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t100, t101);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t102;
            goto gm_fret;
        }
gm_lb11:;
    }
gm_lb10:;
    void * t103 = gm_l6;
    gm_t88rcucg1b7uk t104 = gm_l9;
    uint8_t t105 = gm_f_is_integer_8d4f9ek(t103, GM_CONV(gm_csguankko4lmhd, t104));
    uint8_t t106 = (uint8_t)!t105;
    if (t106) {
        gm_l21 = ((uint8_t)1);
    } else {
        void * t107 = gm_l6;
        gm_t88rcucg1b7uk t108 = gm_l9;
        uint8_t t109 = gm_f_lane_type_ok_rp8uq1p(t107, GM_CONV(gm_csguankko4lmhd, t108));
        uint8_t t110 = (uint8_t)!t109;
        gm_l21 = t110;
    }
    uint8_t t111 = gm_l21;
    if (t111) {
        gm_l20 = ((uint8_t)1);
    } else {
        uint8_t t112 = gm_l13;
        uint8_t t113 = (uint8_t)!t112;
        gm_l20 = t113;
    }
    uint8_t t114 = gm_l20;
    if (t114) {
        void * t115 = gm_l0;
        gm_tl874t2atnlh3 t116 = gm_l5;
        gm_b16_8 t117 = gm_l3;
        void * t118 = gm_l0;
        gm_t88rcucg1b7uk t119 = gm_l2;
        gm_b16_8 t120 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t118, t119);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t121 = gm_l0;
        gm_t88rcucg1b7uk t122 = gm_l9;
        gm_b16_8 t123 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t121, t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tfeab279c16rr t124;
        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t117);
        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 16), t120);
        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 32), t123);
        gm_b16_8 t125 = gm_f_format_faaokv1((void *)NULL, cx, NULL, &t124);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
        gm_b0_1 t127 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t115, t116, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t128 = gm_l0;
        void * t129 = GM_LD(void *, (((uint8_t *)t128) + 384));
        gm_tl874t2atnlh3 t130 = gm_l5;
        void * t131 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t129, t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t131;
        goto gm_fret;
    }
    {
        {
            void * t132 = gm_l0;
            void * t133 = GM_LD(void *, (((uint8_t *)t132) + 384));
            uint64_t t134 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
            gm_t88rcucg1b7uk t135 = gm_l9;
            gm_f_vector_shape_error_3invhhe((void *)&gm_l22, (void *)NULL, cx, NULL, t133, t134, t135);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t136 = (uint8_t)((((uint8_t *)&gm_l22))[16] != 0);
            if (!t136) {
                goto gm_lb13;
            }
            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l22));
            gm_l14 = t137;
            void * t138 = gm_l0;
            gm_tl874t2atnlh3 t139 = gm_l5;
            gm_b16_8 t140 = gm_l14;
            gm_b0_1 t141 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t138, t139, t140);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t142 = gm_l0;
            void * t143 = GM_LD(void *, (((uint8_t *)t142) + 384));
            gm_tl874t2atnlh3 t144 = gm_l5;
            void * t145 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t143, t144);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t145;
            goto gm_fret;
        }
gm_lb13:;
    }
gm_lb12:;
    gm_t9qkh0rsooc8d t146 = gm_l12;
    void * t147 = gm_l6;
    uint64_t t148 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
    gm_t88rcucg1b7uk t149 = gm_l9;
    gm_t15hmfia7l7vj t150;
    GM_ST(uint8_t, (uint8_t *)&t150 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t150 + 2, 0);
    GM_ST(uint8_t, (uint8_t *)&t150 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t150 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t150 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t150 + 0), ((uint8_t)59ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 4), t146);
    gm_t88rcucg1b7uk t151 = gm_f_simd_eafgrv9((void *)NULL, cx, NULL, t147, t148, t149);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t152 = gm_l1;
    gm_tn3r4rvlh0rsv t153;
    GM_ST(void *, ((uint8_t *)&t153 + 0), t152);
    gm_l15 = t153;
    void * t154 = (void *)((uint8_t *)&gm_l15);
    uint64_t t155 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t156;
    GM_ST(void *, (uint8_t *)&t156, (void *)(((uint8_t *)t154 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(t155));
    gm_tl874t2atnlh3 t157 = gm_l5;
    void * t158 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t150, t151, t156, t157);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t158;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_vector_lane_conversion_chta07f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_vector_lane_conversion_chta07f F;
    void * gm_l0; /* cx */
    void * gm_l1; /* recv */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    gm_b16_8 gm_l3; /* n */
    gm_b16_8 gm_l4; /* args */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* tys */
    gm_tlcm4lvu3g1a8 gm_l7; /* parts */
    gm_t88rcucg1b7uk gm_l8; /* lane */
    gm_t88rcucg1b7uk gm_l9; /* t */
    uint8_t gm_l10; /* from_float */
    uint8_t gm_l11; /* from_int */
    gm_t9qkh0rsooc8d gm_l12; /* op */
    uint8_t gm_l13; /* src_ok */
    gm_b16_8 gm_l14; /* msg */
    gm_tn3r4rvlh0rsv gm_l15; /* <temporary array> */
    GM_STACK_CHECK(&F, 1335u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tb7u19loo3j87 gm_l16;
    gm_tkn42u7na3t81 gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    gm_th2lqbo77pvsc gm_l22;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
    void * t17 = (void *)(((uint8_t *)t16) + 8);
    gm_l6 = t17;
    void * t18 = gm_l6;
    gm_t88rcucg1b7uk t19 = gm_l2;
    gm_f_vector_parts_crrfopm((void *)&gm_l16, t18, GM_CONV(gm_csguankko4lmhd, t19));
    uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
    if (t20) {
        gm_tlcm4lvu3g1a8 t21 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l16));
        gm_l7 = t21;
    } else {
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 384));
        gm_tl874t2atnlh3 t24 = gm_l5;
        void * t25 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t25;
        goto gm_fret;
    }
    gm_t88rcucg1b7uk t26 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
    gm_l8 = t26;
    void * t27 = gm_l0;
    gm_b16_8 t28 = gm_l4;
    gm_b16_8 t29 = gm_l3;
    gm_tl874t2atnlh3 t30 = gm_l5;
    uint8_t t31 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t27, t28, ((uint64_t)1ULL), t29, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t32 = (uint8_t)!t31;
    if (t32) {
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 384));
        gm_tl874t2atnlh3 t35 = gm_l5;
        void * t36 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t36;
        goto gm_fret;
    }
    void * t37 = gm_l0;
    gm_b16_8 t38 = gm_l4;
    gm_tl874t2atnlh3 t39 = gm_l5;
    gm_tkn42u7na3t81 t40 = gm_f_type_arg_grgffgp_sso7d0d((void *)NULL, cx, NULL, t37, t38, ((uint64_t)0ULL), t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l17 = t40;
    uint8_t t41 = (uint8_t)((((uint8_t *)&gm_l17))[4] != 0);
    if (t41) {
        gm_t88rcucg1b7uk t42 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
        gm_l9 = t42;
    } else {
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 384));
        gm_tl874t2atnlh3 t45 = gm_l5;
        void * t46 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t44, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t46;
        goto gm_fret;
    }
    void * t47 = gm_l6;
    gm_t88rcucg1b7uk t48 = gm_l8;
    uint8_t t49 = gm_f_is_float_3jk89qu(t47, GM_CONV(gm_csguankko4lmhd, t48));
    gm_l10 = t49;
    void * t50 = gm_l6;
    gm_t88rcucg1b7uk t51 = gm_l8;
    uint8_t t52 = gm_f_is_integer_8d4f9ek(t50, GM_CONV(gm_csguankko4lmhd, t51));
    gm_l11 = t52;
    {
        {
            {
                {
                    gm_b16_8 t53 = gm_l3;
                    gm_b16_8 t54;
                    GM_ST(void *, (uint8_t *)&t54, (void *)(gm_s7f68g16j7a3o));
                    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(5));
                    uint8_t t55 = (gm_eq0iqiubfm7e(((uint8_t *)&t53), ((uint8_t *)&t54)));
                    if (!t55) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_b16_8 t56 = gm_l3;
                    gm_b16_8 t57;
                    GM_ST(void *, (uint8_t *)&t57, (void *)(gm_smfcg1br7cqb0));
                    GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(4));
                    uint8_t t58 = (gm_eq0iqiubfm7e(((uint8_t *)&t56), ((uint8_t *)&t57)));
                    if (!t58) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_t9qkh0rsooc8d t59;
            GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)1ULL));
            gm_l12 = t59;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_b16_8 t60 = gm_l3;
            gm_b16_8 t61;
            GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sjb60mo5hejk2));
            GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(5));
            uint8_t t62 = (gm_eq0iqiubfm7e(((uint8_t *)&t60), ((uint8_t *)&t61)));
            if (!t62) {
                goto gm_lb6;
            }
            gm_t9qkh0rsooc8d t63;
            GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)2ULL));
            gm_l12 = t63;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_b16_8 t64 = gm_l3;
            gm_b16_8 t65;
            GM_ST(void *, (uint8_t *)&t65, (void *)(gm_shne2m0cj5kgi));
            GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(5));
            uint8_t t66 = (gm_eq0iqiubfm7e(((uint8_t *)&t64), ((uint8_t *)&t65)));
            if (!t66) {
                goto gm_lb7;
            }
            gm_t9qkh0rsooc8d t67;
            GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)3ULL));
            gm_l12 = t67;
            goto gm_lb1;
        }
gm_lb7:;
        {
            gm_b16_8 t68 = gm_l3;
            gm_b16_8 t69;
            GM_ST(void *, (uint8_t *)&t69, (void *)(gm_shb5mqv6etf1t));
            GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(4));
            uint8_t t70 = (gm_eq0iqiubfm7e(((uint8_t *)&t68), ((uint8_t *)&t69)));
            if (!t70) {
                goto gm_lb8;
            }
            gm_t9qkh0rsooc8d t71;
            GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)4ULL));
            gm_l12 = t71;
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_t9qkh0rsooc8d t72;
            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)5ULL));
            gm_l12 = t72;
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 269, 22);
    }
gm_lb1:;
    gm_b16_8 t73 = gm_l3;
    gm_b16_8 t74;
    GM_ST(void *, (uint8_t *)&t74, (void *)(gm_smfcg1br7cqb0));
    GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(4));
    uint8_t t75 = (gm_eq0iqiubfm7e(((uint8_t *)&t73), ((uint8_t *)&t74)));
    if (t75) {
        uint8_t t76 = gm_l11;
        gm_l13 = t76;
    } else {
        gm_t9qkh0rsooc8d t77 = gm_l12;
        uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&t77) + 0));
        uint8_t t79 = (uint8_t)((t78 == ((uint8_t)5ULL)));
        gm_t9qkh0rsooc8d t80;
        GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)5ULL));
        if (t79) {
            uint8_t t81 = gm_l11;
            if (t81) {
                gm_l19 = ((uint8_t)1);
            } else {
                uint8_t t82 = gm_l10;
                gm_l19 = t82;
            }
            uint8_t t83 = gm_l19;
            gm_l18 = t83;
        } else {
            uint8_t t84 = gm_l10;
            gm_l18 = t84;
        }
        uint8_t t85 = gm_l18;
        gm_l13 = t85;
    }
    {
        {
            uint8_t t86 = gm_l11;
            if (!t86) {
                goto gm_lb11;
            }
            gm_b16_8 t87 = gm_l3;
            gm_b16_8 t88;
            GM_ST(void *, (uint8_t *)&t88, (void *)(gm_s7f68g16j7a3o));
            GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(5));
            uint8_t t89 = (gm_eq0iqiubfm7e(((uint8_t *)&t87), ((uint8_t *)&t88)));
            if (!t89) {
                goto gm_lb11;
            }
            void * t90 = gm_l0;
            gm_tl874t2atnlh3 t91 = gm_l5;
            void * t92 = gm_l0;
            gm_t88rcucg1b7uk t93 = gm_l2;
            gm_b16_8 t94 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t92, t93);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t95;
            GM_ST(gm_b16_8, ((uint8_t *)&t95 + 0), t94);
            gm_b16_8 t96 = gm_f_format_i57at5e_sso7d0d((void *)NULL, cx, NULL, t95);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&t96));
            gm_b0_1 t98 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t90, t91, t97);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t99 = gm_l0;
            void * t100 = GM_LD(void *, (((uint8_t *)t99) + 384));
            gm_tl874t2atnlh3 t101 = gm_l5;
            void * t102 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t100, t101);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t102;
            goto gm_fret;
        }
gm_lb11:;
    }
gm_lb10:;
    void * t103 = gm_l6;
    gm_t88rcucg1b7uk t104 = gm_l9;
    uint8_t t105 = gm_f_is_integer_8d4f9ek(t103, GM_CONV(gm_csguankko4lmhd, t104));
    uint8_t t106 = (uint8_t)!t105;
    if (t106) {
        gm_l21 = ((uint8_t)1);
    } else {
        void * t107 = gm_l6;
        gm_t88rcucg1b7uk t108 = gm_l9;
        uint8_t t109 = gm_f_lane_type_ok_rp8uq1p(t107, GM_CONV(gm_csguankko4lmhd, t108));
        uint8_t t110 = (uint8_t)!t109;
        gm_l21 = t110;
    }
    uint8_t t111 = gm_l21;
    if (t111) {
        gm_l20 = ((uint8_t)1);
    } else {
        uint8_t t112 = gm_l13;
        uint8_t t113 = (uint8_t)!t112;
        gm_l20 = t113;
    }
    uint8_t t114 = gm_l20;
    if (t114) {
        void * t115 = gm_l0;
        gm_tl874t2atnlh3 t116 = gm_l5;
        gm_b16_8 t117 = gm_l3;
        void * t118 = gm_l0;
        gm_t88rcucg1b7uk t119 = gm_l2;
        gm_b16_8 t120 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t118, t119);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t121 = gm_l0;
        gm_t88rcucg1b7uk t122 = gm_l9;
        gm_b16_8 t123 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t121, t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tfeab279c16rr t124;
        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t117);
        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 16), t120);
        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 32), t123);
        gm_b16_8 t125 = gm_f_format_faaokv1_sso7d0d((void *)NULL, cx, NULL, &t124);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
        gm_b0_1 t127 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t115, t116, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t128 = gm_l0;
        void * t129 = GM_LD(void *, (((uint8_t *)t128) + 384));
        gm_tl874t2atnlh3 t130 = gm_l5;
        void * t131 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t129, t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t131;
        goto gm_fret;
    }
    {
        {
            void * t132 = gm_l0;
            void * t133 = GM_LD(void *, (((uint8_t *)t132) + 384));
            uint64_t t134 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
            gm_t88rcucg1b7uk t135 = gm_l9;
            gm_f_vector_shape_error_3invhhe_sso7d0d((void *)&gm_l22, (void *)NULL, cx, NULL, t133, t134, t135);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t136 = (uint8_t)((((uint8_t *)&gm_l22))[16] != 0);
            if (!t136) {
                goto gm_lb13;
            }
            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l22));
            gm_l14 = t137;
            void * t138 = gm_l0;
            gm_tl874t2atnlh3 t139 = gm_l5;
            gm_b16_8 t140 = gm_l14;
            gm_b0_1 t141 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t138, t139, t140);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t142 = gm_l0;
            void * t143 = GM_LD(void *, (((uint8_t *)t142) + 384));
            gm_tl874t2atnlh3 t144 = gm_l5;
            void * t145 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t143, t144);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t145;
            goto gm_fret;
        }
gm_lb13:;
    }
gm_lb12:;
    gm_t9qkh0rsooc8d t146 = gm_l12;
    void * t147 = gm_l6;
    uint64_t t148 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
    gm_t88rcucg1b7uk t149 = gm_l9;
    gm_t15hmfia7l7vj t150;
    GM_ST(uint8_t, (uint8_t *)&t150 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t150 + 2, 0);
    GM_ST(uint8_t, (uint8_t *)&t150 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t150 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t150 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t150 + 0), ((uint8_t)59ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 4), t146);
    gm_t88rcucg1b7uk t151 = gm_f_simd_eafgrv9_sso7d0d((void *)NULL, cx, NULL, t147, t148, t149);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t152 = gm_l1;
    gm_tn3r4rvlh0rsv t153;
    GM_ST(void *, ((uint8_t *)&t153 + 0), t152);
    gm_l15 = t153;
    void * t154 = (void *)((uint8_t *)&gm_l15);
    uint64_t t155 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t156;
    GM_ST(void *, (uint8_t *)&t156, (void *)(((uint8_t *)t154 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(t155));
    gm_tl874t2atnlh3 t157 = gm_l5;
    void * t158 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t150, t151, t156, t157);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t158;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_vector_load_ssdvomk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_vector_load_ssdvomk F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* vt */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_tlcm4lvu3g1a8 gm_l5; /* parts */
    void * gm_l6; /* s */
    gm_tn3r4rvlh0rsv gm_l7; /* <temporary array> */
    GM_STACK_CHECK(&F, 443u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tb7u19loo3j87 gm_l8;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_l4 = t4;
    void * t5 = gm_l4;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_f_vector_parts_crrfopm((void *)&gm_l8, t5, GM_CONV(gm_csguankko4lmhd, t6));
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
    if (t7) {
        gm_tlcm4lvu3g1a8 t8 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l8));
        gm_l5 = t8;
    } else {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 384));
        gm_tl874t2atnlh3 t11 = gm_l3;
        void * t12 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t12;
        goto gm_fret;
    }
    void * t13 = gm_l0;
    gm_b16_8 t14 = gm_l2;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sqfrv3g5v9m2n));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(4));
    gm_tl874t2atnlh3 t16 = gm_l3;
    uint8_t t17 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t13, t14, ((uint64_t)1ULL), t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t18 = (uint8_t)!t17;
    if (t18) {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
        gm_tl874t2atnlh3 t21 = gm_l3;
        void * t22 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t20, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t22;
        goto gm_fret;
    }
    void * t23 = gm_l0;
    gm_b16_8 t24 = gm_l2;
    void * t25 = gm_l4;
    gm_t88rcucg1b7uk t26 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    gm_t88rcucg1b7uk t27 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t25, ((uint8_t)1), t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t28 = gm_l3;
    void * t29 = gm_f_value_arg_i5l23i1((void *)NULL, cx, NULL, t23, t24, ((uint64_t)0ULL), t27, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t29;
    gm_t88rcucg1b7uk t30 = gm_l1;
    void * t31 = gm_l6;
    gm_tn3r4rvlh0rsv t32;
    GM_ST(void *, ((uint8_t *)&t32 + 0), t31);
    gm_t15hmfia7l7vj t33;
    GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t33 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t33 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)62ULL));
    gm_l7 = t32;
    void * t34 = (void *)((uint8_t *)&gm_l7);
    uint64_t t35 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t36;
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t34 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
    gm_tl874t2atnlh3 t37 = gm_l3;
    void * t38 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t33, t30, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t38;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_vector_load_ssdvomk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_vector_load_ssdvomk F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* vt */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_tlcm4lvu3g1a8 gm_l5; /* parts */
    void * gm_l6; /* s */
    gm_tn3r4rvlh0rsv gm_l7; /* <temporary array> */
    GM_STACK_CHECK(&F, 443u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tb7u19loo3j87 gm_l8;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_l4 = t4;
    void * t5 = gm_l4;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_f_vector_parts_crrfopm((void *)&gm_l8, t5, GM_CONV(gm_csguankko4lmhd, t6));
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
    if (t7) {
        gm_tlcm4lvu3g1a8 t8 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l8));
        gm_l5 = t8;
    } else {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 384));
        gm_tl874t2atnlh3 t11 = gm_l3;
        void * t12 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t12;
        goto gm_fret;
    }
    void * t13 = gm_l0;
    gm_b16_8 t14 = gm_l2;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sqfrv3g5v9m2n));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(4));
    gm_tl874t2atnlh3 t16 = gm_l3;
    uint8_t t17 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t13, t14, ((uint64_t)1ULL), t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t18 = (uint8_t)!t17;
    if (t18) {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
        gm_tl874t2atnlh3 t21 = gm_l3;
        void * t22 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t20, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t22;
        goto gm_fret;
    }
    void * t23 = gm_l0;
    gm_b16_8 t24 = gm_l2;
    void * t25 = gm_l4;
    gm_t88rcucg1b7uk t26 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
    gm_t88rcucg1b7uk t27 = gm_f_slice_5dt9121_sso7d0d((void *)NULL, cx, NULL, t25, ((uint8_t)1), t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t28 = gm_l3;
    void * t29 = gm_f_value_arg_i5l23i1_sso7d0d((void *)NULL, cx, NULL, t23, t24, ((uint64_t)0ULL), t27, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t29;
    gm_t88rcucg1b7uk t30 = gm_l1;
    void * t31 = gm_l6;
    gm_tn3r4rvlh0rsv t32;
    GM_ST(void *, ((uint8_t *)&t32 + 0), t31);
    gm_t15hmfia7l7vj t33;
    GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t33 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t33 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)62ULL));
    gm_l7 = t32;
    void * t34 = (void *)((uint8_t *)&gm_l7);
    uint64_t t35 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t36;
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t34 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
    gm_tl874t2atnlh3 t37 = gm_l3;
    void * t38 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t33, t30, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t38;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_vector_method_hgn4sb1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_vector_method_hgn4sb1 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* recv */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    gm_b16_8 gm_l3; /* n */
    gm_b16_8 gm_l4; /* args */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* tys */
    gm_tlcm4lvu3g1a8 gm_l7; /* parts */
    uint64_t gm_l8; /* len */
    gm_t88rcucg1b7uk gm_l9; /* lane */
    uint8_t gm_l10; /* numeric */
    gm_tn3r4rvlh0rsv gm_l11; /* one */
    gm_t15hmfia7l7vj gm_l12; /* op */
    void * gm_l13; /* y */
    gm_t15hmfia7l7vj gm_l14; /* op */
    gm_t5fru0lp11n7t gm_l15; /* <temporary array> */
    void * gm_l17; /* x */
    gm_t88rcucg1b7uk gm_l18; /* xt */
    uint8_t gm_l19; /* same_lanes */
    gm_tlcm4lvu3g1a8 gm_l20; /* xp */
    void * gm_l21; /* y */
    gm_thmgeksj5pdth gm_l22; /* <temporary array> */
    void * gm_l23; /* y */
    gm_t5fru0lp11n7t gm_l24; /* <temporary array> */
    gm_t88rcucg1b7uk gm_l25; /* f */
    gm_b16_8 gm_l26; /* msg */
    void * gm_l27; /* idx */
    gm_t5fru0lp11n7t gm_l28; /* <temporary array> */
    void * gm_l29; /* dst */
    gm_t5fru0lp11n7t gm_l30; /* <temporary array> */
    GM_STACK_CHECK(&F, 6609u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tb7u19loo3j87 gm_l31;
    uint8_t gm_l32;
    gm_tb7u19loo3j87 gm_l33;
    gm_t15hmfia7l7vj gm_l34;
    uint8_t gm_l35;
    gm_tkn42u7na3t81 gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    gm_th2lqbo77pvsc gm_l39;
    uint8_t gm_l40;
    {
        void * t61 = gm_l0;
        void * t62 = GM_LD(void *, (((uint8_t *)t61) + 384));
        void * t63 = (void *)(((uint8_t *)t62) + 8);
        gm_l6 = t63;
        void * t64 = gm_l6;
        gm_t88rcucg1b7uk t65 = gm_l2;
        gm_f_vector_parts_crrfopm((void *)&gm_l31, t64, GM_CONV(gm_csguankko4lmhd, t65));
        uint8_t t66 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
        if (t66) {
            gm_tlcm4lvu3g1a8 t67 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l31));
            gm_l7 = t67;
        } else {
            void * t68 = gm_l0;
            void * t69 = GM_LD(void *, (((uint8_t *)t68) + 384));
            gm_tl874t2atnlh3 t70 = gm_l5;
            void * t71 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t69, t70);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t71;
            goto gm_fret;
        }
        uint64_t t72 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
        gm_l8 = t72;
        gm_t88rcucg1b7uk t73 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
        gm_l9 = t73;
        void * t74 = gm_l6;
        gm_t88rcucg1b7uk t75 = gm_l9;
        uint8_t t76 = gm_f_is_integer_8d4f9ek(t74, GM_CONV(gm_csguankko4lmhd, t75));
        if (t76) {
            gm_l32 = ((uint8_t)1);
        } else {
            void * t77 = gm_l6;
            gm_t88rcucg1b7uk t78 = gm_l9;
            uint8_t t79 = gm_f_is_float_3jk89qu(t77, GM_CONV(gm_csguankko4lmhd, t78));
            gm_l32 = t79;
        }
        uint8_t t80 = gm_l32;
        gm_l10 = t80;
        void * t81 = gm_l1;
        gm_tn3r4rvlh0rsv t82;
        GM_ST(void *, ((uint8_t *)&t82 + 0), t81);
        gm_l11 = t82;
        {
            {
                {
                    {
                        {
                            gm_b16_8 t83 = gm_l3;
                            gm_b16_8 t84;
                            GM_ST(void *, (uint8_t *)&t84, (void *)(gm_sut92jpq3kk88));
                            GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(10));
                            uint8_t t85 = (gm_eq0iqiubfm7e(((uint8_t *)&t83), ((uint8_t *)&t84)));
                            if (!t85) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            gm_b16_8 t86 = gm_l3;
                            gm_b16_8 t87;
                            GM_ST(void *, (uint8_t *)&t87, (void *)(gm_sbqoiitqtfv75));
                            GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(10));
                            uint8_t t88 = (gm_eq0iqiubfm7e(((uint8_t *)&t86), ((uint8_t *)&t87)));
                            if (!t88) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            gm_b16_8 t89 = gm_l3;
                            gm_b16_8 t90;
                            GM_ST(void *, (uint8_t *)&t90, (void *)(gm_sf1qp7r4ktsd1));
                            GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(10));
                            uint8_t t91 = (gm_eq0iqiubfm7e(((uint8_t *)&t89), ((uint8_t *)&t90)));
                            if (!t91) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t92 = gm_l0;
                    gm_b16_8 t93 = gm_l4;
                    gm_b16_8 t94 = gm_l3;
                    gm_tl874t2atnlh3 t95 = gm_l5;
                    uint8_t t96 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t92, t93, ((uint64_t)0ULL), t94, t95);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t97 = (uint8_t)!t96;
                    if (t97) {
                        void * t98 = gm_l0;
                        void * t99 = GM_LD(void *, (((uint8_t *)t98) + 384));
                        gm_tl874t2atnlh3 t100 = gm_l5;
                        void * t101 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t99, t100);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t101;
                        goto gm_fret;
                    }
                    uint8_t t102 = gm_l10;
                    uint8_t t103 = (uint8_t)!t102;
                    if (t103) {
                        void * t104 = gm_l0;
                        gm_b16_8 t105 = gm_l3;
                        gm_t88rcucg1b7uk t106 = gm_l2;
                        gm_b16_8 t107;
                        GM_ST(void *, (uint8_t *)&t107, (void *)(gm_sfmov9pb6t5lt));
                        GM_ST(uintptr_t, (uint8_t *)&t107 + 8, (uintptr_t)(13));
                        gm_tl874t2atnlh3 t108 = gm_l5;
                        void * t109 = gm_f_lane_needs_a6gcpil((void *)NULL, cx, NULL, t104, t105, t106, t107, t108);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t109;
                        goto gm_fret;
                    }
                    {
                        {
                            gm_b16_8 t110 = gm_l3;
                            gm_b16_8 t111;
                            GM_ST(void *, (uint8_t *)&t111, (void *)(gm_sut92jpq3kk88));
                            GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(10));
                            uint8_t t112 = (gm_eq0iqiubfm7e(((uint8_t *)&t110), ((uint8_t *)&t111)));
                            if (!t112) {
                                goto gm_lb8;
                            }
                            gm_t15hmfia7l7vj t113;
                            GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t113 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t113 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)47ULL));
                            gm_l12 = t113;
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            gm_b16_8 t114 = gm_l3;
                            gm_b16_8 t115;
                            GM_ST(void *, (uint8_t *)&t115, (void *)(gm_sbqoiitqtfv75));
                            GM_ST(uintptr_t, (uint8_t *)&t115 + 8, (uintptr_t)(10));
                            uint8_t t116 = (gm_eq0iqiubfm7e(((uint8_t *)&t114), ((uint8_t *)&t115)));
                            if (!t116) {
                                goto gm_lb9;
                            }
                            gm_t15hmfia7l7vj t117;
                            GM_ST(uint8_t, (uint8_t *)&t117 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t117 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t117 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t117 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)48ULL));
                            gm_l12 = t117;
                            goto gm_lb7;
                        }
gm_lb9:;
                        {
                            gm_t15hmfia7l7vj t118;
                            GM_ST(uint8_t, (uint8_t *)&t118 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t118 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t118 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t118 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)49ULL));
                            gm_l12 = t118;
                            goto gm_lb7;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 161, 31);
                    }
gm_lb7:;
                    gm_t15hmfia7l7vj t119 = gm_l12;
                    gm_t88rcucg1b7uk t120 = gm_l9;
                    void * t121 = (void *)((uint8_t *)&gm_l11);
                    uint64_t t122 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t123;
                    GM_ST(void *, (uint8_t *)&t123, (void *)(((uint8_t *)t121 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(t122));
                    gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
                    gm_tl874t2atnlh3 t125 = gm_l5;
                    void * t126 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t119, t120, t124, t125);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t126;
                    goto gm_fret;
                }
gm_lb2:;
            }
            {
                {
                    {
                        {
                            gm_b16_8 t127 = gm_l3;
                            gm_b16_8 t128;
                            GM_ST(void *, (uint8_t *)&t128, (void *)(gm_sj7s3tnnvob4e));
                            GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(8));
                            uint8_t t129 = (gm_eq0iqiubfm7e(((uint8_t *)&t127), ((uint8_t *)&t128)));
                            if (!t129) {
                                goto gm_lb13;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            gm_b16_8 t130 = gm_l3;
                            gm_b16_8 t131;
                            GM_ST(void *, (uint8_t *)&t131, (void *)(gm_s6lddausbiitu));
                            GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(8));
                            uint8_t t132 = (gm_eq0iqiubfm7e(((uint8_t *)&t130), ((uint8_t *)&t131)));
                            if (!t132) {
                                goto gm_lb14;
                            }
                            goto gm_lb12;
                        }
gm_lb14:;
                        {
                            gm_b16_8 t133 = gm_l3;
                            gm_b16_8 t134;
                            GM_ST(void *, (uint8_t *)&t134, (void *)(gm_sh1to1i0u67lu));
                            GM_ST(uintptr_t, (uint8_t *)&t134 + 8, (uintptr_t)(8));
                            uint8_t t135 = (gm_eq0iqiubfm7e(((uint8_t *)&t133), ((uint8_t *)&t134)));
                            if (!t135) {
                                goto gm_lb15;
                            }
                            goto gm_lb12;
                        }
gm_lb15:;
                        {
                            gm_b16_8 t136 = gm_l3;
                            gm_b16_8 t137;
                            GM_ST(void *, (uint8_t *)&t137, (void *)(gm_sv8pauo1bhltl));
                            GM_ST(uintptr_t, (uint8_t *)&t137 + 8, (uintptr_t)(8));
                            uint8_t t138 = (gm_eq0iqiubfm7e(((uint8_t *)&t136), ((uint8_t *)&t137)));
                            if (!t138) {
                                goto gm_lb16;
                            }
                            goto gm_lb12;
                        }
gm_lb16:;
                        {
                            gm_b16_8 t139 = gm_l3;
                            gm_b16_8 t140;
                            GM_ST(void *, (uint8_t *)&t140, (void *)(gm_s1t08grtrn18m));
                            GM_ST(uintptr_t, (uint8_t *)&t140 + 8, (uintptr_t)(8));
                            uint8_t t141 = (gm_eq0iqiubfm7e(((uint8_t *)&t139), ((uint8_t *)&t140)));
                            if (!t141) {
                                goto gm_lb17;
                            }
                            goto gm_lb12;
                        }
gm_lb17:;
                        {
                            gm_b16_8 t142 = gm_l3;
                            gm_b16_8 t143;
                            GM_ST(void *, (uint8_t *)&t143, (void *)(gm_scqrlin5l437v));
                            GM_ST(uintptr_t, (uint8_t *)&t143 + 8, (uintptr_t)(8));
                            uint8_t t144 = (gm_eq0iqiubfm7e(((uint8_t *)&t142), ((uint8_t *)&t143)));
                            if (!t144) {
                                goto gm_lb18;
                            }
                            goto gm_lb12;
                        }
gm_lb18:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    void * t145 = gm_l0;
                    gm_b16_8 t146 = gm_l4;
                    gm_b16_8 t147 = gm_l3;
                    gm_tl874t2atnlh3 t148 = gm_l5;
                    uint8_t t149 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t145, t146, ((uint64_t)1ULL), t147, t148);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t150 = (uint8_t)!t149;
                    if (t150) {
                        void * t151 = gm_l0;
                        void * t152 = GM_LD(void *, (((uint8_t *)t151) + 384));
                        gm_tl874t2atnlh3 t153 = gm_l5;
                        void * t154 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t152, t153);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t154;
                        goto gm_fret;
                    }
                    {
                        {
                            gm_b16_8 t155 = gm_l3;
                            gm_b16_8 t156;
                            GM_ST(void *, (uint8_t *)&t156, (void *)(gm_sj7s3tnnvob4e));
                            GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(8));
                            gm_b16_8 t157;
                            GM_ST(void *, (uint8_t *)&t157, (void *)(gm_s6lddausbiitu));
                            GM_ST(uintptr_t, (uint8_t *)&t157 + 8, (uintptr_t)(8));
                            gm_t6j6smj7qoctu t158;
                            GM_ST(gm_b16_8, ((uint8_t *)&t158 + 0), t156);
                            GM_ST(gm_b16_8, ((uint8_t *)&t158 + 16), t157);
                            uint8_t t159 = 0;
                            if (gm_eq0iqiubfm7e(((uint8_t *)&t158) + 0, ((uint8_t *)&t155))) t159 = 1;
                            if (gm_eq0iqiubfm7e(((uint8_t *)&t158) + 16, ((uint8_t *)&t155))) t159 = 1;
                            uint8_t t160 = (uint8_t)(!t159);
                            if (!t160) {
                                goto gm_lb20;
                            }
                            uint8_t t161 = gm_l10;
                            uint8_t t162 = (uint8_t)!t161;
                            if (!t162) {
                                goto gm_lb20;
                            }
                            void * t163 = gm_l0;
                            gm_b16_8 t164 = gm_l3;
                            gm_t88rcucg1b7uk t165 = gm_l2;
                            gm_b16_8 t166;
                            GM_ST(void *, (uint8_t *)&t166, (void *)(gm_sfmov9pb6t5lt));
                            GM_ST(uintptr_t, (uint8_t *)&t166 + 8, (uintptr_t)(13));
                            gm_tl874t2atnlh3 t167 = gm_l5;
                            void * t168 = gm_f_lane_needs_a6gcpil((void *)NULL, cx, NULL, t163, t164, t165, t166, t167);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t168;
                            goto gm_fret;
                        }
gm_lb20:;
                    }
gm_lb19:;
                    void * t169 = gm_l0;
                    gm_b16_8 t170 = gm_l4;
                    gm_t88rcucg1b7uk t171 = gm_l2;
                    gm_tl874t2atnlh3 t172 = gm_l5;
                    void * t173 = gm_f_value_arg_i5l23i1((void *)NULL, cx, NULL, t169, t170, ((uint64_t)0ULL), t171, t172);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l13 = t173;
                    {
                        {
                            gm_b16_8 t174 = gm_l3;
                            gm_b16_8 t175;
                            GM_ST(void *, (uint8_t *)&t175, (void *)(gm_sj7s3tnnvob4e));
                            GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(8));
                            uint8_t t176 = (gm_eq0iqiubfm7e(((uint8_t *)&t174), ((uint8_t *)&t175)));
                            if (!t176) {
                                goto gm_lb22;
                            }
                            gm_t15hmfia7l7vj t177;
                            GM_ST(uint8_t, (uint8_t *)&t177 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t177 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t177 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t177 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)41ULL));
                            gm_l14 = t177;
                            goto gm_lb21;
                        }
gm_lb22:;
                        {
                            gm_b16_8 t178 = gm_l3;
                            gm_b16_8 t179;
                            GM_ST(void *, (uint8_t *)&t179, (void *)(gm_s6lddausbiitu));
                            GM_ST(uintptr_t, (uint8_t *)&t179 + 8, (uintptr_t)(8));
                            uint8_t t180 = (gm_eq0iqiubfm7e(((uint8_t *)&t178), ((uint8_t *)&t179)));
                            if (!t180) {
                                goto gm_lb23;
                            }
                            gm_t15hmfia7l7vj t181;
                            GM_ST(uint8_t, (uint8_t *)&t181 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t181 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t181 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t181 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t181 + 0), ((uint8_t)42ULL));
                            gm_l14 = t181;
                            goto gm_lb21;
                        }
gm_lb23:;
                        {
                            gm_b16_8 t182 = gm_l3;
                            gm_b16_8 t183;
                            GM_ST(void *, (uint8_t *)&t183, (void *)(gm_sh1to1i0u67lu));
                            GM_ST(uintptr_t, (uint8_t *)&t183 + 8, (uintptr_t)(8));
                            uint8_t t184 = (gm_eq0iqiubfm7e(((uint8_t *)&t182), ((uint8_t *)&t183)));
                            if (!t184) {
                                goto gm_lb24;
                            }
                            gm_t15hmfia7l7vj t185;
                            GM_ST(uint8_t, (uint8_t *)&t185 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t185 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t185 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t185 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t185 + 0), ((uint8_t)43ULL));
                            gm_l14 = t185;
                            goto gm_lb21;
                        }
gm_lb24:;
                        {
                            gm_b16_8 t186 = gm_l3;
                            gm_b16_8 t187;
                            GM_ST(void *, (uint8_t *)&t187, (void *)(gm_sv8pauo1bhltl));
                            GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(8));
                            uint8_t t188 = (gm_eq0iqiubfm7e(((uint8_t *)&t186), ((uint8_t *)&t187)));
                            if (!t188) {
                                goto gm_lb25;
                            }
                            gm_t15hmfia7l7vj t189;
                            GM_ST(uint8_t, (uint8_t *)&t189 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t189 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t189 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t189 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t189 + 0), ((uint8_t)44ULL));
                            gm_l14 = t189;
                            goto gm_lb21;
                        }
gm_lb25:;
                        {
                            gm_b16_8 t190 = gm_l3;
                            gm_b16_8 t191;
                            GM_ST(void *, (uint8_t *)&t191, (void *)(gm_s1t08grtrn18m));
                            GM_ST(uintptr_t, (uint8_t *)&t191 + 8, (uintptr_t)(8));
                            uint8_t t192 = (gm_eq0iqiubfm7e(((uint8_t *)&t190), ((uint8_t *)&t191)));
                            if (!t192) {
                                goto gm_lb26;
                            }
                            gm_t15hmfia7l7vj t193;
                            GM_ST(uint8_t, (uint8_t *)&t193 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t193 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t193 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t193 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t193 + 0), ((uint8_t)45ULL));
                            gm_l14 = t193;
                            goto gm_lb21;
                        }
gm_lb26:;
                        {
                            gm_t15hmfia7l7vj t194;
                            GM_ST(uint8_t, (uint8_t *)&t194 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t194 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t194 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t194 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t194 + 0), ((uint8_t)46ULL));
                            gm_l14 = t194;
                            goto gm_lb21;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 172, 31);
                    }
gm_lb21:;
                    gm_t15hmfia7l7vj t195 = gm_l14;
                    void * t196 = gm_l6;
                    uint64_t t197 = gm_l8;
                    gm_t88rcucg1b7uk t198 = gm_f_mask_ty_cj7ln0g((void *)NULL, cx, NULL, t196, t197);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t199 = gm_l1;
                    void * t200 = gm_l13;
                    gm_t5fru0lp11n7t t201;
                    GM_ST(void *, ((uint8_t *)&t201 + 0), t199);
                    GM_ST(void *, ((uint8_t *)&t201 + 8), t200);
                    gm_l15 = t201;
                    void * t202 = (void *)((uint8_t *)&gm_l15);
                    uint64_t t203 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t204;
                    GM_ST(void *, (uint8_t *)&t204, (void *)(((uint8_t *)t202 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t204 + 8, (uintptr_t)(t203));
                    gm_tl874t2atnlh3 t205 = gm_l5;
                    void * t206 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t195, t198, t204, t205);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t206;
                    goto gm_fret;
                }
gm_lb11:;
            }
            {
                {
                    gm_b16_8 t207 = gm_l3;
                    gm_b16_8 t208;
                    GM_ST(void *, (uint8_t *)&t208, (void *)(gm_snivf25e5fme8));
                    GM_ST(uintptr_t, (uint8_t *)&t208 + 8, (uintptr_t)(5));
                    uint8_t t209 = (gm_eq0iqiubfm7e(((uint8_t *)&t207), ((uint8_t *)&t208)));
                    if (!t209) {
                        goto gm_lb28;
                    }
                    void * t210 = gm_l0;
                    gm_b16_8 t211 = gm_l4;
                    gm_b16_8 t212 = gm_l3;
                    gm_tl874t2atnlh3 t213 = gm_l5;
                    uint8_t t214 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t210, t211, ((uint64_t)0ULL), t212, t213);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t215 = (uint8_t)!t214;
                    if (t215) {
                        void * t216 = gm_l0;
                        void * t217 = GM_LD(void *, (((uint8_t *)t216) + 384));
                        gm_tl874t2atnlh3 t218 = gm_l5;
                        void * t219 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t217, t218);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t219;
                        goto gm_fret;
                    }
                    void * t220 = gm_l6;
                    gm_t88rcucg1b7uk t221 = gm_l9;
                    uint8_t t222 = gm_f_is_bool_ajhjgeg(t220, GM_CONV(gm_csguankko4lmhd, t221));
                    uint8_t t223 = (uint8_t)!t222;
                    if (t223) {
                        void * t224 = gm_l0;
                        gm_b16_8 t225 = gm_l3;
                        gm_t88rcucg1b7uk t226 = gm_l2;
                        gm_b16_8 t227;
                        GM_ST(void *, (uint8_t *)&t227, (void *)(gm_s8guqcjcce9oc));
                        GM_ST(uintptr_t, (uint8_t *)&t227 + 8, (uintptr_t)(21));
                        gm_tl874t2atnlh3 t228 = gm_l5;
                        void * t229 = gm_f_lane_needs_a6gcpil((void *)NULL, cx, NULL, t224, t225, t226, t227, t228);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t229;
                        goto gm_fret;
                    }
                    void * t230 = gm_l6;
                    void * t231 = gm_l6;
                    gm_t15hmfia7l7vj t232;
                    GM_ST(uint8_t, (uint8_t *)&t232 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t232 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t232 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t232 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t232 + 0), ((uint8_t)53ULL));
                    gm_t88rcucg1b7uk t233 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t231);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t88rcucg1b7uk t234 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t230, t233);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t235 = (void *)((uint8_t *)&gm_l11);
                    uint64_t t236 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t237;
                    GM_ST(void *, (uint8_t *)&t237, (void *)(((uint8_t *)t235 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(t236));
                    gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&t237));
                    gm_tl874t2atnlh3 t239 = gm_l5;
                    void * t240 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t232, t234, t238, t239);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t240;
                    goto gm_fret;
                }
gm_lb28:;
                {
                    {
                        {
                            gm_b16_8 t241 = gm_l3;
                            gm_b16_8 t242;
                            GM_ST(void *, (uint8_t *)&t242, (void *)(gm_s0nf1rg04f3m5));
                            GM_ST(uintptr_t, (uint8_t *)&t242 + 8, (uintptr_t)(3));
                            uint8_t t243 = (gm_eq0iqiubfm7e(((uint8_t *)&t241), ((uint8_t *)&t242)));
                            if (!t243) {
                                goto gm_lb31;
                            }
                            goto gm_lb30;
                        }
gm_lb31:;
                        {
                            gm_b16_8 t244 = gm_l3;
                            gm_b16_8 t245;
                            GM_ST(void *, (uint8_t *)&t245, (void *)(gm_skftljk77e6mu));
                            GM_ST(uintptr_t, (uint8_t *)&t245 + 8, (uintptr_t)(3));
                            uint8_t t246 = (gm_eq0iqiubfm7e(((uint8_t *)&t244), ((uint8_t *)&t245)));
                            if (!t246) {
                                goto gm_lb32;
                            }
                            goto gm_lb30;
                        }
gm_lb32:;
                        {
                            gm_b16_8 t247 = gm_l3;
                            gm_b16_8 t248;
                            GM_ST(void *, (uint8_t *)&t248, (void *)(gm_snc5ns3akncuq));
                            GM_ST(uintptr_t, (uint8_t *)&t248 + 8, (uintptr_t)(5));
                            uint8_t t249 = (gm_eq0iqiubfm7e(((uint8_t *)&t247), ((uint8_t *)&t248)));
                            if (!t249) {
                                goto gm_lb33;
                            }
                            goto gm_lb30;
                        }
gm_lb33:;
                        goto gm_lb29;
                    }
gm_lb30:;
                    void * t250 = gm_l0;
                    gm_b16_8 t251 = gm_l4;
                    gm_b16_8 t252 = gm_l3;
                    gm_tl874t2atnlh3 t253 = gm_l5;
                    uint8_t t254 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t250, t251, ((uint64_t)0ULL), t252, t253);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t255 = (uint8_t)!t254;
                    if (t255) {
                        void * t256 = gm_l0;
                        void * t257 = GM_LD(void *, (((uint8_t *)t256) + 384));
                        gm_tl874t2atnlh3 t258 = gm_l5;
                        void * t259 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t257, t258);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t259;
                        goto gm_fret;
                    }
                    void * t260 = gm_l6;
                    gm_t88rcucg1b7uk t261 = gm_l9;
                    uint8_t t262 = gm_f_is_bool_ajhjgeg(t260, GM_CONV(gm_csguankko4lmhd, t261));
                    uint8_t t263 = (uint8_t)!t262;
                    if (t263) {
                        void * t264 = gm_l0;
                        gm_b16_8 t265 = gm_l3;
                        gm_t88rcucg1b7uk t266 = gm_l2;
                        gm_b16_8 t267;
                        GM_ST(void *, (uint8_t *)&t267, (void *)(gm_s8guqcjcce9oc));
                        GM_ST(uintptr_t, (uint8_t *)&t267 + 8, (uintptr_t)(21));
                        gm_tl874t2atnlh3 t268 = gm_l5;
                        void * t269 = gm_f_lane_needs_a6gcpil((void *)NULL, cx, NULL, t264, t265, t266, t267, t268);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t269;
                        goto gm_fret;
                    }
                    gm_b16_8 t270 = gm_l3;
                    gm_b16_8 t271;
                    GM_ST(void *, (uint8_t *)&t271, (void *)(gm_s0nf1rg04f3m5));
                    GM_ST(uintptr_t, (uint8_t *)&t271 + 8, (uintptr_t)(3));
                    uint8_t t272 = (gm_eq0iqiubfm7e(((uint8_t *)&t270), ((uint8_t *)&t271)));
                    if (t272) {
                        void * t273 = gm_l6;
                        gm_t15hmfia7l7vj t274;
                        GM_ST(uint8_t, (uint8_t *)&t274 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t274 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t274 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t274 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t274 + 0), ((uint8_t)50ULL));
                        gm_t88rcucg1b7uk t275 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t273);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t276 = (void *)((uint8_t *)&gm_l11);
                        uint64_t t277 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t278;
                        GM_ST(void *, (uint8_t *)&t278, (void *)(((uint8_t *)t276 + (uintptr_t)((uint64_t)0ULL) * 8)));
                        GM_ST(uintptr_t, (uint8_t *)&t278 + 8, (uintptr_t)(t277));
                        gm_b16_8 t279 = GM_LD(gm_b16_8, ((uint8_t *)&t278));
                        gm_tl874t2atnlh3 t280 = gm_l5;
                        void * t281 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t274, t275, t279, t280);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t281;
                        goto gm_fret;
                    }
                    gm_b16_8 t282 = gm_l3;
                    gm_b16_8 t283;
                    GM_ST(void *, (uint8_t *)&t283, (void *)(gm_skftljk77e6mu));
                    GM_ST(uintptr_t, (uint8_t *)&t283 + 8, (uintptr_t)(3));
                    uint8_t t284 = (gm_eq0iqiubfm7e(((uint8_t *)&t282), ((uint8_t *)&t283)));
                    if (t284) {
                        void * t285 = gm_l6;
                        gm_t15hmfia7l7vj t286;
                        GM_ST(uint8_t, (uint8_t *)&t286 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t286 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t286 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t286 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t286 + 0), ((uint8_t)51ULL));
                        gm_t88rcucg1b7uk t287 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t285);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t288 = (void *)((uint8_t *)&gm_l11);
                        uint64_t t289 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t290;
                        GM_ST(void *, (uint8_t *)&t290, (void *)(((uint8_t *)t288 + (uintptr_t)((uint64_t)0ULL) * 8)));
                        GM_ST(uintptr_t, (uint8_t *)&t290 + 8, (uintptr_t)(t289));
                        gm_b16_8 t291 = GM_LD(gm_b16_8, ((uint8_t *)&t290));
                        gm_tl874t2atnlh3 t292 = gm_l5;
                        void * t293 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t286, t287, t291, t292);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t293;
                        goto gm_fret;
                    }
                    void * t294 = gm_l6;
                    gm_t15hmfia7l7vj t295;
                    GM_ST(uint8_t, (uint8_t *)&t295 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t295 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t295 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t295 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t295 + 0), ((uint8_t)52ULL));
                    gm_t88rcucg1b7uk t296 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t294);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t297 = (void *)((uint8_t *)&gm_l11);
                    uint64_t t298 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t299;
                    GM_ST(void *, (uint8_t *)&t299, (void *)(((uint8_t *)t297 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t299 + 8, (uintptr_t)(t298));
                    gm_b16_8 t300 = GM_LD(gm_b16_8, ((uint8_t *)&t299));
                    gm_tl874t2atnlh3 t301 = gm_l5;
                    void * t302 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t295, t296, t300, t301);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t302;
                    goto gm_fret;
                }
gm_lb29:;
            }
            {
                {
                    gm_b16_8 t303 = gm_l3;
                    gm_b16_8 t304;
                    GM_ST(void *, (uint8_t *)&t304, (void *)(gm_svgoe41piv341));
                    GM_ST(uintptr_t, (uint8_t *)&t304 + 8, (uintptr_t)(6));
                    uint8_t t305 = (gm_eq0iqiubfm7e(((uint8_t *)&t303), ((uint8_t *)&t304)));
                    if (!t305) {
                        goto gm_lb34;
                    }
                    void * t306 = gm_l0;
                    gm_b16_8 t307 = gm_l4;
                    gm_b16_8 t308 = gm_l3;
                    gm_tl874t2atnlh3 t309 = gm_l5;
                    uint8_t t310 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t306, t307, ((uint64_t)2ULL), t308, t309);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t311 = (uint8_t)!t310;
                    if (t311) {
                        void * t312 = gm_l0;
                        void * t313 = GM_LD(void *, (((uint8_t *)t312) + 384));
                        gm_tl874t2atnlh3 t314 = gm_l5;
                        void * t315 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t313, t314);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t315;
                        goto gm_fret;
                    }
                    void * t316 = gm_l6;
                    gm_t88rcucg1b7uk t317 = gm_l9;
                    uint8_t t318 = gm_f_is_bool_ajhjgeg(t316, GM_CONV(gm_csguankko4lmhd, t317));
                    uint8_t t319 = (uint8_t)!t318;
                    if (t319) {
                        void * t320 = gm_l0;
                        gm_b16_8 t321 = gm_l3;
                        gm_t88rcucg1b7uk t322 = gm_l2;
                        gm_b16_8 t323;
                        GM_ST(void *, (uint8_t *)&t323, (void *)(gm_s8guqcjcce9oc));
                        GM_ST(uintptr_t, (uint8_t *)&t323 + 8, (uintptr_t)(21));
                        gm_tl874t2atnlh3 t324 = gm_l5;
                        void * t325 = gm_f_lane_needs_a6gcpil((void *)NULL, cx, NULL, t320, t321, t322, t323, t324);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t325;
                        goto gm_fret;
                    }
                    {
                        {
                            {
                                void * t326 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t327)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t327, gm_src7u9cfdjh7s0n, 198, 31);
                                uint8_t t328 = GM_LD(uint8_t, ((((uint8_t *)t326) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                                uint8_t t329 = (uint8_t)(t328 == ((uint8_t)0ULL));
                                if (!t329) {
                                    goto gm_lb36;
                                }
                                memmove(((uint8_t *)&F.l16), ((((uint8_t *)t326) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                            }
                            void * t330 = gm_l0;
                            void * t331 = (void *)((uint8_t *)&F.l16);
                            gm_tkn42u7na3t81 t332;
                            memset(&t332, 0, sizeof t332);
                            void * t333 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t330, t331, t332);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l17 = t333;
                            void * t334 = gm_l0;
                            void * t335 = (void *)(((uint8_t *)t334) + 440);
                            void * t336 = gm_l0;
                            void * t337 = GM_LD(void *, (((uint8_t *)t336) + 384));
                            void * t338 = gm_l17;
                            gm_t88rcucg1b7uk t339 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t338));
                            gm_t88rcucg1b7uk t340 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t335, t337, t339);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t340;
                            void * t341 = gm_l6;
                            gm_t88rcucg1b7uk t342 = gm_l18;
                            uint8_t t343 = gm_f_is_error_8k27gd1(t341, GM_CONV(gm_csguankko4lmhd, t342));
                            if (t343) {
                                void * t344 = gm_l0;
                                void * t345 = GM_LD(void *, (((uint8_t *)t344) + 384));
                                gm_tl874t2atnlh3 t346 = gm_l5;
                                void * t347 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t345, t346);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t347;
                                goto gm_fret;
                            }
                            gm_l19 = ((uint8_t)0);
                            {
                                {
                                    void * t348 = gm_l6;
                                    gm_t88rcucg1b7uk t349 = gm_l18;
                                    gm_f_vector_parts_crrfopm((void *)&gm_l33, t348, GM_CONV(gm_csguankko4lmhd, t349));
                                    uint8_t t350 = (uint8_t)((((uint8_t *)&gm_l33))[16] != 0);
                                    if (!t350) {
                                        goto gm_lb38;
                                    }
                                    gm_tlcm4lvu3g1a8 t351 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l33));
                                    gm_l20 = t351;
                                    uint64_t t352 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
                                    uint64_t t353 = gm_l8;
                                    uint8_t t354 = ((t352 == t353));
                                    gm_l19 = t354;
                                    goto gm_lb37;
                                }
gm_lb38:;
                            }
gm_lb37:;
                            uint8_t t355 = gm_l19;
                            uint8_t t356 = (uint8_t)!t355;
                            if (t356) {
                                void * t357 = gm_l0;
                                void * t358 = gm_l17;
                                gm_tl874t2atnlh3 t359 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t358) + 72));
                                uint64_t t360 = gm_l8;
                                void * t361 = gm_l0;
                                gm_t88rcucg1b7uk t362 = gm_l2;
                                gm_b16_8 t363 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t361, t362);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t364 = gm_l0;
                                gm_t88rcucg1b7uk t365 = gm_l18;
                                gm_b16_8 t366 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t364, t365);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t7neromnu8t62 t367;
                                GM_ST(uint64_t, ((uint8_t *)&t367 + 0), t360);
                                GM_ST(gm_b16_8, ((uint8_t *)&t367 + 8), t363);
                                GM_ST(gm_b16_8, ((uint8_t *)&t367 + 24), t366);
                                gm_b16_8 t368 = gm_f_format_4nuejdf((void *)NULL, cx, NULL, &t367);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t369 = GM_LD(gm_b16_8, ((uint8_t *)&t368));
                                gm_b0_1 t370 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t357, t359, t369);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t371 = gm_l0;
                                void * t372 = GM_LD(void *, (((uint8_t *)t371) + 384));
                                gm_tl874t2atnlh3 t373 = gm_l5;
                                void * t374 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t372, t373);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t374;
                                goto gm_fret;
                            }
                            void * t375 = gm_l0;
                            gm_b16_8 t376 = gm_l4;
                            gm_t88rcucg1b7uk t377 = gm_l18;
                            gm_tl874t2atnlh3 t378 = gm_l5;
                            void * t379 = gm_f_value_arg_i5l23i1((void *)NULL, cx, NULL, t375, t376, ((uint64_t)1ULL), t377, t378);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l21 = t379;
                            {
                                gm_t88rcucg1b7uk t380 = gm_l18;
                                void * t381 = gm_l1;
                                void * t382 = gm_l17;
                                void * t383 = gm_l21;
                                gm_thmgeksj5pdth t384;
                                GM_ST(void *, ((uint8_t *)&t384 + 0), t381);
                                GM_ST(void *, ((uint8_t *)&t384 + 8), t382);
                                GM_ST(void *, ((uint8_t *)&t384 + 16), t383);
                                gm_t15hmfia7l7vj t385;
                                GM_ST(uint8_t, (uint8_t *)&t385 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t385 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t385 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t385 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t385 + 0), ((uint8_t)54ULL));
                                gm_l22 = t384;
                                void * t386 = (void *)((uint8_t *)&gm_l22);
                                uint64_t t387 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t388;
                                GM_ST(void *, (uint8_t *)&t388, (void *)(((uint8_t *)t386 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                GM_ST(uintptr_t, (uint8_t *)&t388 + 8, (uintptr_t)(t387));
                                gm_tl874t2atnlh3 t389 = gm_l5;
                                void * t390 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t385, t380, t388, t389);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t390;
                                goto gm_fret;
                            }
                        }
gm_lb36:;
                        void * t391 = gm_l0;
                        void * t392 = GM_LD(void *, (((uint8_t *)t391) + 384));
                        gm_tl874t2atnlh3 t393 = gm_l5;
                        void * t394 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t392, t393);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t394;
                        goto gm_fret;
                    }
gm_lb35:;
                }
gm_lb34:;
            }
            {
                {
                    {
                        {
                            gm_b16_8 t395 = gm_l3;
                            gm_b16_8 t396;
                            GM_ST(void *, (uint8_t *)&t396, (void *)(gm_sm3o0uerjumpm));
                            GM_ST(uintptr_t, (uint8_t *)&t396 + 8, (uintptr_t)(3));
                            uint8_t t397 = (gm_eq0iqiubfm7e(((uint8_t *)&t395), ((uint8_t *)&t396)));
                            if (!t397) {
                                goto gm_lb41;
                            }
                            goto gm_lb40;
                        }
gm_lb41:;
                        {
                            gm_b16_8 t398 = gm_l3;
                            gm_b16_8 t399;
                            GM_ST(void *, (uint8_t *)&t399, (void *)(gm_s2mtoab140jp6));
                            GM_ST(uintptr_t, (uint8_t *)&t399 + 8, (uintptr_t)(3));
                            uint8_t t400 = (gm_eq0iqiubfm7e(((uint8_t *)&t398), ((uint8_t *)&t399)));
                            if (!t400) {
                                goto gm_lb42;
                            }
                            goto gm_lb40;
                        }
gm_lb42:;
                        goto gm_lb39;
                    }
gm_lb40:;
                    void * t401 = gm_l0;
                    gm_b16_8 t402 = gm_l4;
                    gm_b16_8 t403 = gm_l3;
                    gm_tl874t2atnlh3 t404 = gm_l5;
                    uint8_t t405 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t401, t402, ((uint64_t)1ULL), t403, t404);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t406 = (uint8_t)!t405;
                    if (t406) {
                        void * t407 = gm_l0;
                        void * t408 = GM_LD(void *, (((uint8_t *)t407) + 384));
                        gm_tl874t2atnlh3 t409 = gm_l5;
                        void * t410 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t408, t409);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t410;
                        goto gm_fret;
                    }
                    uint8_t t411 = gm_l10;
                    uint8_t t412 = (uint8_t)!t411;
                    if (t412) {
                        void * t413 = gm_l0;
                        gm_b16_8 t414 = gm_l3;
                        gm_t88rcucg1b7uk t415 = gm_l2;
                        gm_b16_8 t416;
                        GM_ST(void *, (uint8_t *)&t416, (void *)(gm_sfmov9pb6t5lt));
                        GM_ST(uintptr_t, (uint8_t *)&t416 + 8, (uintptr_t)(13));
                        gm_tl874t2atnlh3 t417 = gm_l5;
                        void * t418 = gm_f_lane_needs_a6gcpil((void *)NULL, cx, NULL, t413, t414, t415, t416, t417);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t418;
                        goto gm_fret;
                    }
                    void * t419 = gm_l0;
                    gm_b16_8 t420 = gm_l4;
                    gm_t88rcucg1b7uk t421 = gm_l2;
                    gm_tl874t2atnlh3 t422 = gm_l5;
                    void * t423 = gm_f_value_arg_i5l23i1((void *)NULL, cx, NULL, t419, t420, ((uint64_t)0ULL), t421, t422);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l23 = t423;
                    gm_b16_8 t424 = gm_l3;
                    gm_b16_8 t425;
                    GM_ST(void *, (uint8_t *)&t425, (void *)(gm_sm3o0uerjumpm));
                    GM_ST(uintptr_t, (uint8_t *)&t425 + 8, (uintptr_t)(3));
                    uint8_t t426 = (gm_eq0iqiubfm7e(((uint8_t *)&t424), ((uint8_t *)&t425)));
                    if (t426) {
                        gm_t15hmfia7l7vj t427;
                        GM_ST(uint8_t, (uint8_t *)&t427 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t427 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t427 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t427 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t427 + 0), ((uint8_t)55ULL));
                        gm_l34 = t427;
                    } else {
                        gm_t15hmfia7l7vj t428;
                        GM_ST(uint8_t, (uint8_t *)&t428 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t428 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t428 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t428 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t428 + 0), ((uint8_t)56ULL));
                        gm_l34 = t428;
                    }
                    gm_t15hmfia7l7vj t429 = gm_l34;
                    gm_t88rcucg1b7uk t430 = gm_l2;
                    void * t431 = gm_l1;
                    void * t432 = gm_l23;
                    gm_t5fru0lp11n7t t433;
                    GM_ST(void *, ((uint8_t *)&t433 + 0), t431);
                    GM_ST(void *, ((uint8_t *)&t433 + 8), t432);
                    gm_l24 = t433;
                    void * t434 = (void *)((uint8_t *)&gm_l24);
                    uint64_t t435 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t436;
                    GM_ST(void *, (uint8_t *)&t436, (void *)(((uint8_t *)t434 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t436 + 8, (uintptr_t)(t435));
                    gm_tl874t2atnlh3 t437 = gm_l5;
                    void * t438 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t429, t430, t436, t437);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t438;
                    goto gm_fret;
                }
gm_lb39:;
                {
                    gm_b16_8 t439 = gm_l3;
                    gm_b16_8 t440;
                    GM_ST(void *, (uint8_t *)&t440, (void *)(gm_sbl3pbs9195ho));
                    GM_ST(uintptr_t, (uint8_t *)&t440 + 8, (uintptr_t)(3));
                    uint8_t t441 = (gm_eq0iqiubfm7e(((uint8_t *)&t439), ((uint8_t *)&t440)));
                    if (!t441) {
                        goto gm_lb43;
                    }
                    void * t442 = gm_l0;
                    gm_b16_8 t443 = gm_l4;
                    gm_b16_8 t444 = gm_l3;
                    gm_tl874t2atnlh3 t445 = gm_l5;
                    uint8_t t446 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t442, t443, ((uint64_t)0ULL), t444, t445);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t447 = (uint8_t)!t446;
                    if (t447) {
                        void * t448 = gm_l0;
                        void * t449 = GM_LD(void *, (((uint8_t *)t448) + 384));
                        gm_tl874t2atnlh3 t450 = gm_l5;
                        void * t451 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t449, t450);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t451;
                        goto gm_fret;
                    }
                    void * t452 = gm_l6;
                    gm_t88rcucg1b7uk t453 = gm_l9;
                    uint8_t t454 = gm_f_is_signed_integer_s66djm7(t452, GM_CONV(gm_csguankko4lmhd, t453));
                    if (t454) {
                        gm_l35 = ((uint8_t)1);
                    } else {
                        void * t455 = gm_l6;
                        gm_t88rcucg1b7uk t456 = gm_l9;
                        uint8_t t457 = gm_f_is_float_3jk89qu(t455, GM_CONV(gm_csguankko4lmhd, t456));
                        gm_l35 = t457;
                    }
                    uint8_t t458 = gm_l35;
                    uint8_t t459 = (uint8_t)!t458;
                    if (t459) {
                        void * t460 = gm_l0;
                        gm_b16_8 t461 = gm_l3;
                        gm_t88rcucg1b7uk t462 = gm_l2;
                        gm_b16_8 t463;
                        GM_ST(void *, (uint8_t *)&t463, (void *)(gm_salin070nim24));
                        GM_ST(uintptr_t, (uint8_t *)&t463 + 8, (uintptr_t)(29));
                        gm_tl874t2atnlh3 t464 = gm_l5;
                        void * t465 = gm_f_lane_needs_a6gcpil((void *)NULL, cx, NULL, t460, t461, t462, t463, t464);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t465;
                        goto gm_fret;
                    }
                    gm_t88rcucg1b7uk t466 = gm_l2;
                    void * t467 = (void *)((uint8_t *)&gm_l11);
                    uint64_t t468 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t469;
                    GM_ST(void *, (uint8_t *)&t469, (void *)(((uint8_t *)t467 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t469 + 8, (uintptr_t)(t468));
                    gm_b16_8 t470 = GM_LD(gm_b16_8, ((uint8_t *)&t469));
                    gm_tl874t2atnlh3 t471 = gm_l5;
                    gm_t15hmfia7l7vj t472;
                    GM_ST(uint8_t, (uint8_t *)&t472 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t472 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t472 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t472 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t472 + 0), ((uint8_t)57ULL));
                    void * t473 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t472, t466, t470, t471);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t473;
                    goto gm_fret;
                }
gm_lb43:;
            }
            {
                {
                    gm_b16_8 t474 = gm_l3;
                    gm_b16_8 t475;
                    GM_ST(void *, (uint8_t *)&t475, (void *)(gm_sfrjcsmisriv1));
                    GM_ST(uintptr_t, (uint8_t *)&t475 + 8, (uintptr_t)(2));
                    uint8_t t476 = (gm_eq0iqiubfm7e(((uint8_t *)&t474), ((uint8_t *)&t475)));
                    if (!t476) {
                        goto gm_lb44;
                    }
                    void * t477 = gm_l0;
                    gm_b16_8 t478 = gm_l4;
                    gm_b16_8 t479 = gm_l3;
                    gm_tl874t2atnlh3 t480 = gm_l5;
                    uint8_t t481 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t477, t478, ((uint64_t)1ULL), t479, t480);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t482 = (uint8_t)!t481;
                    if (t482) {
                        void * t483 = gm_l0;
                        void * t484 = GM_LD(void *, (((uint8_t *)t483) + 384));
                        gm_tl874t2atnlh3 t485 = gm_l5;
                        void * t486 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t484, t485);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t486;
                        goto gm_fret;
                    }
                    void * t487 = gm_l0;
                    gm_b16_8 t488 = gm_l4;
                    gm_tl874t2atnlh3 t489 = gm_l5;
                    gm_tkn42u7na3t81 t490 = gm_f_type_arg_grgffgp((void *)NULL, cx, NULL, t487, t488, ((uint64_t)0ULL), t489);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l36 = t490;
                    uint8_t t491 = (uint8_t)((((uint8_t *)&gm_l36))[4] != 0);
                    if (t491) {
                        gm_t88rcucg1b7uk t492 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l36));
                        gm_l25 = t492;
                    } else {
                        void * t493 = gm_l0;
                        void * t494 = GM_LD(void *, (((uint8_t *)t493) + 384));
                        gm_tl874t2atnlh3 t495 = gm_l5;
                        void * t496 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t494, t495);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t496;
                        goto gm_fret;
                    }
                    void * t497 = gm_l6;
                    gm_t88rcucg1b7uk t498 = gm_l25;
                    uint8_t t499 = gm_f_is_float_3jk89qu(t497, GM_CONV(gm_csguankko4lmhd, t498));
                    uint8_t t500 = (uint8_t)!t499;
                    if (t500) {
                        gm_l38 = ((uint8_t)1);
                    } else {
                        void * t501 = gm_l6;
                        gm_t88rcucg1b7uk t502 = gm_l25;
                        uint8_t t503 = gm_f_lane_type_ok_rp8uq1p(t501, GM_CONV(gm_csguankko4lmhd, t502));
                        uint8_t t504 = (uint8_t)!t503;
                        gm_l38 = t504;
                    }
                    uint8_t t505 = gm_l38;
                    if (t505) {
                        gm_l37 = ((uint8_t)1);
                    } else {
                        uint8_t t506 = gm_l10;
                        uint8_t t507 = (uint8_t)!t506;
                        gm_l37 = t507;
                    }
                    uint8_t t508 = gm_l37;
                    if (t508) {
                        void * t509 = gm_l0;
                        gm_tl874t2atnlh3 t510 = gm_l5;
                        void * t511 = gm_l0;
                        gm_t88rcucg1b7uk t512 = gm_l9;
                        gm_b16_8 t513 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t511, t512);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t514 = gm_l0;
                        gm_t88rcucg1b7uk t515 = gm_l25;
                        gm_b16_8 t516 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t514, t515);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t517;
                        GM_ST(gm_b16_8, ((uint8_t *)&t517 + 0), t513);
                        GM_ST(gm_b16_8, ((uint8_t *)&t517 + 16), t516);
                        gm_b16_8 t518 = gm_f_format_m1f4vhf((void *)NULL, cx, NULL, &t517);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t519 = GM_LD(gm_b16_8, ((uint8_t *)&t518));
                        gm_b0_1 t520 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t509, t510, t519);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t521 = gm_l0;
                        void * t522 = GM_LD(void *, (((uint8_t *)t521) + 384));
                        gm_tl874t2atnlh3 t523 = gm_l5;
                        void * t524 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t522, t523);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t524;
                        goto gm_fret;
                    }
                    {
                        {
                            void * t525 = gm_l0;
                            void * t526 = GM_LD(void *, (((uint8_t *)t525) + 384));
                            uint64_t t527 = gm_l8;
                            gm_t88rcucg1b7uk t528 = gm_l25;
                            gm_f_vector_shape_error_3invhhe((void *)&gm_l39, (void *)NULL, cx, NULL, t526, t527, t528);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t529 = (uint8_t)((((uint8_t *)&gm_l39))[16] != 0);
                            if (!t529) {
                                goto gm_lb46;
                            }
                            gm_b16_8 t530 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l39));
                            gm_l26 = t530;
                            void * t531 = gm_l0;
                            gm_tl874t2atnlh3 t532 = gm_l5;
                            gm_b16_8 t533 = gm_l26;
                            gm_b0_1 t534 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t531, t532, t533);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t535 = gm_l0;
                            void * t536 = GM_LD(void *, (((uint8_t *)t535) + 384));
                            gm_tl874t2atnlh3 t537 = gm_l5;
                            void * t538 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t536, t537);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t538;
                            goto gm_fret;
                        }
gm_lb46:;
                    }
gm_lb45:;
                    void * t539 = gm_l6;
                    uint64_t t540 = gm_l8;
                    gm_t88rcucg1b7uk t541 = gm_l25;
                    gm_t15hmfia7l7vj t542;
                    GM_ST(uint8_t, (uint8_t *)&t542 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t542 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t542 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t542 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t542 + 0), ((uint8_t)58ULL));
                    gm_t88rcucg1b7uk t543 = gm_f_simd_eafgrv9((void *)NULL, cx, NULL, t539, t540, t541);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t544 = (void *)((uint8_t *)&gm_l11);
                    uint64_t t545 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t546;
                    GM_ST(void *, (uint8_t *)&t546, (void *)(((uint8_t *)t544 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t546 + 8, (uintptr_t)(t545));
                    gm_b16_8 t547 = GM_LD(gm_b16_8, ((uint8_t *)&t546));
                    gm_tl874t2atnlh3 t548 = gm_l5;
                    void * t549 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t542, t543, t547, t548);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t549;
                    goto gm_fret;
                }
gm_lb44:;
            }
            {
                {
                    gm_b16_8 t550 = gm_l3;
                    gm_b16_8 t551;
                    GM_ST(void *, (uint8_t *)&t551, (void *)(gm_s398novfl4jrd));
                    GM_ST(uintptr_t, (uint8_t *)&t551 + 8, (uintptr_t)(4));
                    uint8_t t552 = (gm_eq0iqiubfm7e(((uint8_t *)&t550), ((uint8_t *)&t551)));
                    if (!t552) {
                        goto gm_lb47;
                    }
                    void * t553 = gm_l0;
                    gm_b16_8 t554 = gm_l4;
                    gm_b16_8 t555 = gm_l3;
                    gm_tl874t2atnlh3 t556 = gm_l5;
                    uint8_t t557 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t553, t554, ((uint64_t)0ULL), t555, t556);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t558 = (uint8_t)!t557;
                    if (t558) {
                        void * t559 = gm_l0;
                        void * t560 = GM_LD(void *, (((uint8_t *)t559) + 384));
                        gm_tl874t2atnlh3 t561 = gm_l5;
                        void * t562 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t560, t561);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t562;
                        goto gm_fret;
                    }
                    void * t563 = gm_l6;
                    gm_t88rcucg1b7uk t564 = gm_l9;
                    uint8_t t565 = gm_f_is_float_3jk89qu(t563, GM_CONV(gm_csguankko4lmhd, t564));
                    uint8_t t566 = (uint8_t)!t565;
                    if (t566) {
                        void * t567 = gm_l0;
                        gm_b16_8 t568 = gm_l3;
                        gm_t88rcucg1b7uk t569 = gm_l2;
                        gm_b16_8 t570;
                        GM_ST(void *, (uint8_t *)&t570, (void *)(gm_s0b4nsmmmqukr));
                        GM_ST(uintptr_t, (uint8_t *)&t570 + 8, (uintptr_t)(11));
                        gm_tl874t2atnlh3 t571 = gm_l5;
                        void * t572 = gm_f_lane_needs_a6gcpil((void *)NULL, cx, NULL, t567, t568, t569, t570, t571);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t572;
                        goto gm_fret;
                    }
                    gm_t9qkh0rsooc8d t573;
                    GM_ST(uint8_t, ((uint8_t *)&t573 + 0), ((uint8_t)0ULL));
                    gm_t88rcucg1b7uk t574 = gm_l2;
                    void * t575 = (void *)((uint8_t *)&gm_l11);
                    uint64_t t576 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t577;
                    GM_ST(void *, (uint8_t *)&t577, (void *)(((uint8_t *)t575 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t577 + 8, (uintptr_t)(t576));
                    gm_b16_8 t578 = GM_LD(gm_b16_8, ((uint8_t *)&t577));
                    gm_tl874t2atnlh3 t579 = gm_l5;
                    gm_t15hmfia7l7vj t580;
                    GM_ST(uint8_t, (uint8_t *)&t580 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t580 + 2, 0);
                    GM_ST(uint8_t, (uint8_t *)&t580 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t580 + 6, 0);
                    GM_ST(uint32_t, (uint8_t *)&t580 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t580 + 0), ((uint8_t)59ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t580 + 4), t573);
                    void * t581 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t580, t574, t578, t579);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t581;
                    goto gm_fret;
                }
gm_lb47:;
                {
                    {
                        {
                            gm_b16_8 t582 = gm_l3;
                            gm_b16_8 t583;
                            GM_ST(void *, (uint8_t *)&t583, (void *)(gm_s7f68g16j7a3o));
                            GM_ST(uintptr_t, (uint8_t *)&t583 + 8, (uintptr_t)(5));
                            uint8_t t584 = (gm_eq0iqiubfm7e(((uint8_t *)&t582), ((uint8_t *)&t583)));
                            if (!t584) {
                                goto gm_lb50;
                            }
                            goto gm_lb49;
                        }
gm_lb50:;
                        {
                            gm_b16_8 t585 = gm_l3;
                            gm_b16_8 t586;
                            GM_ST(void *, (uint8_t *)&t586, (void *)(gm_smfcg1br7cqb0));
                            GM_ST(uintptr_t, (uint8_t *)&t586 + 8, (uintptr_t)(4));
                            uint8_t t587 = (gm_eq0iqiubfm7e(((uint8_t *)&t585), ((uint8_t *)&t586)));
                            if (!t587) {
                                goto gm_lb51;
                            }
                            goto gm_lb49;
                        }
gm_lb51:;
                        {
                            gm_b16_8 t588 = gm_l3;
                            gm_b16_8 t589;
                            GM_ST(void *, (uint8_t *)&t589, (void *)(gm_sjb60mo5hejk2));
                            GM_ST(uintptr_t, (uint8_t *)&t589 + 8, (uintptr_t)(5));
                            uint8_t t590 = (gm_eq0iqiubfm7e(((uint8_t *)&t588), ((uint8_t *)&t589)));
                            if (!t590) {
                                goto gm_lb52;
                            }
                            goto gm_lb49;
                        }
gm_lb52:;
                        {
                            gm_b16_8 t591 = gm_l3;
                            gm_b16_8 t592;
                            GM_ST(void *, (uint8_t *)&t592, (void *)(gm_shne2m0cj5kgi));
                            GM_ST(uintptr_t, (uint8_t *)&t592 + 8, (uintptr_t)(5));
                            uint8_t t593 = (gm_eq0iqiubfm7e(((uint8_t *)&t591), ((uint8_t *)&t592)));
                            if (!t593) {
                                goto gm_lb53;
                            }
                            goto gm_lb49;
                        }
gm_lb53:;
                        {
                            gm_b16_8 t594 = gm_l3;
                            gm_b16_8 t595;
                            GM_ST(void *, (uint8_t *)&t595, (void *)(gm_shb5mqv6etf1t));
                            GM_ST(uintptr_t, (uint8_t *)&t595 + 8, (uintptr_t)(4));
                            uint8_t t596 = (gm_eq0iqiubfm7e(((uint8_t *)&t594), ((uint8_t *)&t595)));
                            if (!t596) {
                                goto gm_lb54;
                            }
                            goto gm_lb49;
                        }
gm_lb54:;
                        {
                            gm_b16_8 t597 = gm_l3;
                            gm_b16_8 t598;
                            GM_ST(void *, (uint8_t *)&t598, (void *)(gm_sbanjlvk3n14i));
                            GM_ST(uintptr_t, (uint8_t *)&t598 + 8, (uintptr_t)(3));
                            uint8_t t599 = (gm_eq0iqiubfm7e(((uint8_t *)&t597), ((uint8_t *)&t598)));
                            if (!t599) {
                                goto gm_lb55;
                            }
                            goto gm_lb49;
                        }
gm_lb55:;
                        goto gm_lb48;
                    }
gm_lb49:;
                    void * t600 = gm_l0;
                    void * t601 = gm_l1;
                    gm_t88rcucg1b7uk t602 = gm_l2;
                    gm_b16_8 t603 = gm_l3;
                    gm_b16_8 t604 = gm_l4;
                    gm_tl874t2atnlh3 t605 = gm_l5;
                    void * t606 = gm_f_vector_lane_conversion_chta07f((void *)NULL, cx, NULL, t600, t601, t602, t603, t604, t605);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t606;
                    goto gm_fret;
                }
gm_lb48:;
            }
            {
                {
                    gm_b16_8 t607 = gm_l3;
                    gm_b16_8 t608;
                    GM_ST(void *, (uint8_t *)&t608, (void *)(gm_salpeh0v5rqdf));
                    GM_ST(uintptr_t, (uint8_t *)&t608 + 8, (uintptr_t)(7));
                    uint8_t t609 = (gm_eq0iqiubfm7e(((uint8_t *)&t607), ((uint8_t *)&t608)));
                    if (!t609) {
                        goto gm_lb56;
                    }
                    void * t610 = gm_l0;
                    void * t611 = gm_l1;
                    gm_t88rcucg1b7uk t612 = gm_l2;
                    gm_b16_8 t613 = gm_l4;
                    gm_tl874t2atnlh3 t614 = gm_l5;
                    void * t615 = gm_f_vector_shuffle_5ime7a7((void *)NULL, cx, NULL, t610, t611, t612, t613, t614);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t615;
                    goto gm_fret;
                }
gm_lb56:;
                {
                    gm_b16_8 t616 = gm_l3;
                    gm_b16_8 t617;
                    GM_ST(void *, (uint8_t *)&t617, (void *)(gm_s4ceg2s9rcn7a));
                    GM_ST(uintptr_t, (uint8_t *)&t617 + 8, (uintptr_t)(7));
                    uint8_t t618 = (gm_eq0iqiubfm7e(((uint8_t *)&t616), ((uint8_t *)&t617)));
                    if (!t618) {
                        goto gm_lb57;
                    }
                    void * t619 = gm_l0;
                    gm_b16_8 t620 = gm_l4;
                    gm_b16_8 t621 = gm_l3;
                    gm_tl874t2atnlh3 t622 = gm_l5;
                    uint8_t t623 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t619, t620, ((uint64_t)1ULL), t621, t622);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t624 = (uint8_t)!t623;
                    if (t624) {
                        void * t625 = gm_l0;
                        void * t626 = GM_LD(void *, (((uint8_t *)t625) + 384));
                        gm_tl874t2atnlh3 t627 = gm_l5;
                        void * t628 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t626, t627);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t628;
                        goto gm_fret;
                    }
                    {
                        void * t629 = gm_l6;
                        gm_t88rcucg1b7uk t630 = gm_l9;
                        gm_tlehlk3mrhb8h t631;
                        gm_f_kind_jcnt4hm((void *)&t631, t629, GM_CONV(gm_csguankko4lmhd, t630));
                        gm_tjcj4j2gbh6c8 t632;
                        GM_ST(uint8_t, (uint8_t *)&t632 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t632 + 0), ((uint8_t)0));
                        GM_ST(uint16_t, ((uint8_t *)&t632 + 2), ((uint16_t)8ULL));
                        uint8_t t633 = GM_LD(uint8_t, (((uint8_t *)&t631) + 0));
                        uint8_t t634 = (uint8_t)(t633 == ((uint8_t)0ULL));
                        if (t634) {
                            gm_tjcj4j2gbh6c8 t635 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t631) + 8));
                            t634 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t635), ((uint8_t *)&t632));
                        }
                        uint8_t t636 = (uint8_t)(t634);
                        gm_tlehlk3mrhb8h t637;
                        memset(&t637, 0, sizeof t637);
                        GM_ST(uint8_t, ((uint8_t *)&t637 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t637 + 8), t632);
                        if (t636) {
                            gm_l40 = ((uint8_t)1);
                        } else {
                            void * t638 = gm_l6;
                            gm_t88rcucg1b7uk t639 = gm_l9;
                            gm_tlehlk3mrhb8h t640;
                            gm_f_kind_jcnt4hm((void *)&t640, t638, GM_CONV(gm_csguankko4lmhd, t639));
                            gm_tjcj4j2gbh6c8 t641;
                            GM_ST(uint8_t, (uint8_t *)&t641 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t641 + 0), ((uint8_t)1));
                            GM_ST(uint16_t, ((uint8_t *)&t641 + 2), ((uint16_t)8ULL));
                            uint8_t t642 = GM_LD(uint8_t, (((uint8_t *)&t640) + 0));
                            uint8_t t643 = (uint8_t)(t642 == ((uint8_t)0ULL));
                            if (t643) {
                                gm_tjcj4j2gbh6c8 t644 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t640) + 8));
                                t643 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t644), ((uint8_t *)&t641));
                            }
                            uint8_t t645 = (uint8_t)(t643);
                            gm_tlehlk3mrhb8h t646;
                            memset(&t646, 0, sizeof t646);
                            GM_ST(uint8_t, ((uint8_t *)&t646 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t646 + 8), t641);
                            gm_l40 = t645;
                        }
                    }
                    uint8_t t647 = gm_l40;
                    uint8_t t648 = (uint8_t)!t647;
                    if (t648) {
                        void * t649 = gm_l0;
                        gm_b16_8 t650 = gm_l3;
                        gm_t88rcucg1b7uk t651 = gm_l2;
                        gm_b16_8 t652;
                        GM_ST(void *, (uint8_t *)&t652, (void *)(gm_s5heu4ih8me3r));
                        GM_ST(uintptr_t, (uint8_t *)&t652 + 8, (uintptr_t)(25));
                        gm_tl874t2atnlh3 t653 = gm_l5;
                        void * t654 = gm_f_lane_needs_a6gcpil((void *)NULL, cx, NULL, t649, t650, t651, t652, t653);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t654;
                        goto gm_fret;
                    }
                    void * t655 = gm_l0;
                    gm_b16_8 t656 = gm_l4;
                    void * t657 = gm_l6;
                    uint64_t t658 = gm_l8;
                    void * t659 = gm_l6;
                    gm_t88rcucg1b7uk t660 = gm_f_u8_ty_afkvj25((void *)NULL, cx, NULL, t659);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t88rcucg1b7uk t661 = gm_f_simd_eafgrv9((void *)NULL, cx, NULL, t657, t658, t660);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t662 = gm_l5;
                    void * t663 = gm_f_value_arg_i5l23i1((void *)NULL, cx, NULL, t655, t656, ((uint64_t)0ULL), t661, t662);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l27 = t663;
                    gm_t88rcucg1b7uk t664 = gm_l2;
                    void * t665 = gm_l1;
                    void * t666 = gm_l27;
                    gm_t5fru0lp11n7t t667;
                    GM_ST(void *, ((uint8_t *)&t667 + 0), t665);
                    GM_ST(void *, ((uint8_t *)&t667 + 8), t666);
                    gm_t15hmfia7l7vj t668;
                    GM_ST(uint8_t, (uint8_t *)&t668 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t668 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t668 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t668 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t668 + 0), ((uint8_t)61ULL));
                    gm_l28 = t667;
                    void * t669 = (void *)((uint8_t *)&gm_l28);
                    uint64_t t670 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t671;
                    GM_ST(void *, (uint8_t *)&t671, (void *)(((uint8_t *)t669 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t671 + 8, (uintptr_t)(t670));
                    gm_tl874t2atnlh3 t672 = gm_l5;
                    void * t673 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t668, t664, t671, t672);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t673;
                    goto gm_fret;
                }
gm_lb57:;
            }
            {
                {
                    gm_b16_8 t674 = gm_l3;
                    gm_b16_8 t675;
                    GM_ST(void *, (uint8_t *)&t675, (void *)(gm_s0ugop4l95o1j));
                    GM_ST(uintptr_t, (uint8_t *)&t675 + 8, (uintptr_t)(5));
                    uint8_t t676 = (gm_eq0iqiubfm7e(((uint8_t *)&t674), ((uint8_t *)&t675)));
                    if (!t676) {
                        goto gm_lb58;
                    }
                    void * t677 = gm_l0;
                    gm_b16_8 t678 = gm_l4;
                    gm_b16_8 t679 = gm_l3;
                    gm_tl874t2atnlh3 t680 = gm_l5;
                    uint8_t t681 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t677, t678, ((uint64_t)1ULL), t679, t680);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t682 = (uint8_t)!t681;
                    if (t682) {
                        void * t683 = gm_l0;
                        void * t684 = GM_LD(void *, (((uint8_t *)t683) + 384));
                        gm_tl874t2atnlh3 t685 = gm_l5;
                        void * t686 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t684, t685);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t686;
                        goto gm_fret;
                    }
                    void * t687 = gm_l0;
                    gm_b16_8 t688 = gm_l4;
                    void * t689 = gm_l6;
                    gm_t88rcucg1b7uk t690 = gm_l9;
                    gm_t88rcucg1b7uk t691 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t689, ((uint8_t)0), t690);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t692 = gm_l5;
                    void * t693 = gm_f_value_arg_i5l23i1((void *)NULL, cx, NULL, t687, t688, ((uint64_t)0ULL), t691, t692);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t693;
                    void * t694 = gm_l6;
                    gm_t15hmfia7l7vj t695;
                    GM_ST(uint8_t, (uint8_t *)&t695 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t695 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t695 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t695 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t695 + 0), ((uint8_t)63ULL));
                    gm_t88rcucg1b7uk t696 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t694);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t697 = gm_l1;
                    void * t698 = gm_l29;
                    gm_t5fru0lp11n7t t699;
                    GM_ST(void *, ((uint8_t *)&t699 + 0), t697);
                    GM_ST(void *, ((uint8_t *)&t699 + 8), t698);
                    gm_l30 = t699;
                    void * t700 = (void *)((uint8_t *)&gm_l30);
                    uint64_t t701 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t702;
                    GM_ST(void *, (uint8_t *)&t702, (void *)(((uint8_t *)t700 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t702 + 8, (uintptr_t)(t701));
                    gm_tl874t2atnlh3 t703 = gm_l5;
                    void * t704 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t695, t696, t702, t703);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t704;
                    goto gm_fret;
                }
gm_lb58:;
                {
                    goto gm_lb1;
                }
gm_lb59:;
                gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 157, 5);
            }
        }
gm_lb1:;
    }
    {
        void * t705 = gm_l0;
        gm_tl874t2atnlh3 t706 = gm_l5;
        gm_b16_8 t707 = gm_l3;
        gm_tnpifv20irnph t708;
        GM_ST(gm_b16_8, ((uint8_t *)&t708 + 0), t707);
        gm_b16_8 t709 = gm_f_format_a4u9qv5((void *)NULL, cx, NULL, t708);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t710 = GM_LD(gm_b16_8, ((uint8_t *)&t709));
        gm_b0_1 t711 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t705, t706, t710);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t712 = gm_l0;
        void * t713 = GM_LD(void *, (((uint8_t *)t712) + 384));
        gm_tl874t2atnlh3 t714 = gm_l5;
        void * t715 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t713, t714);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t715;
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
__attribute__((aligned(4))) void * gm_f_vector_method_hgn4sb1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_vector_method_hgn4sb1 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* recv */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    gm_b16_8 gm_l3; /* n */
    gm_b16_8 gm_l4; /* args */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* tys */
    gm_tlcm4lvu3g1a8 gm_l7; /* parts */
    uint64_t gm_l8; /* len */
    gm_t88rcucg1b7uk gm_l9; /* lane */
    uint8_t gm_l10; /* numeric */
    gm_tn3r4rvlh0rsv gm_l11; /* one */
    gm_t15hmfia7l7vj gm_l12; /* op */
    void * gm_l13; /* y */
    gm_t15hmfia7l7vj gm_l14; /* op */
    gm_t5fru0lp11n7t gm_l15; /* <temporary array> */
    void * gm_l17; /* x */
    gm_t88rcucg1b7uk gm_l18; /* xt */
    uint8_t gm_l19; /* same_lanes */
    gm_tlcm4lvu3g1a8 gm_l20; /* xp */
    void * gm_l21; /* y */
    gm_thmgeksj5pdth gm_l22; /* <temporary array> */
    void * gm_l23; /* y */
    gm_t5fru0lp11n7t gm_l24; /* <temporary array> */
    gm_t88rcucg1b7uk gm_l25; /* f */
    gm_b16_8 gm_l26; /* msg */
    void * gm_l27; /* idx */
    gm_t5fru0lp11n7t gm_l28; /* <temporary array> */
    void * gm_l29; /* dst */
    gm_t5fru0lp11n7t gm_l30; /* <temporary array> */
    GM_STACK_CHECK(&F, 6609u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tb7u19loo3j87 gm_l31;
    uint8_t gm_l32;
    gm_tb7u19loo3j87 gm_l33;
    gm_t15hmfia7l7vj gm_l34;
    uint8_t gm_l35;
    gm_tkn42u7na3t81 gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    gm_th2lqbo77pvsc gm_l39;
    uint8_t gm_l40;
    {
        void * t61 = gm_l0;
        void * t62 = GM_LD(void *, (((uint8_t *)t61) + 384));
        void * t63 = (void *)(((uint8_t *)t62) + 8);
        gm_l6 = t63;
        void * t64 = gm_l6;
        gm_t88rcucg1b7uk t65 = gm_l2;
        gm_f_vector_parts_crrfopm((void *)&gm_l31, t64, GM_CONV(gm_csguankko4lmhd, t65));
        uint8_t t66 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
        if (t66) {
            gm_tlcm4lvu3g1a8 t67 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l31));
            gm_l7 = t67;
        } else {
            void * t68 = gm_l0;
            void * t69 = GM_LD(void *, (((uint8_t *)t68) + 384));
            gm_tl874t2atnlh3 t70 = gm_l5;
            void * t71 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t69, t70);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t71;
            goto gm_fret;
        }
        uint64_t t72 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
        gm_l8 = t72;
        gm_t88rcucg1b7uk t73 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
        gm_l9 = t73;
        void * t74 = gm_l6;
        gm_t88rcucg1b7uk t75 = gm_l9;
        uint8_t t76 = gm_f_is_integer_8d4f9ek(t74, GM_CONV(gm_csguankko4lmhd, t75));
        if (t76) {
            gm_l32 = ((uint8_t)1);
        } else {
            void * t77 = gm_l6;
            gm_t88rcucg1b7uk t78 = gm_l9;
            uint8_t t79 = gm_f_is_float_3jk89qu(t77, GM_CONV(gm_csguankko4lmhd, t78));
            gm_l32 = t79;
        }
        uint8_t t80 = gm_l32;
        gm_l10 = t80;
        void * t81 = gm_l1;
        gm_tn3r4rvlh0rsv t82;
        GM_ST(void *, ((uint8_t *)&t82 + 0), t81);
        gm_l11 = t82;
        {
            {
                {
                    {
                        {
                            gm_b16_8 t83 = gm_l3;
                            gm_b16_8 t84;
                            GM_ST(void *, (uint8_t *)&t84, (void *)(gm_sut92jpq3kk88));
                            GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(10));
                            uint8_t t85 = (gm_eq0iqiubfm7e(((uint8_t *)&t83), ((uint8_t *)&t84)));
                            if (!t85) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            gm_b16_8 t86 = gm_l3;
                            gm_b16_8 t87;
                            GM_ST(void *, (uint8_t *)&t87, (void *)(gm_sbqoiitqtfv75));
                            GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(10));
                            uint8_t t88 = (gm_eq0iqiubfm7e(((uint8_t *)&t86), ((uint8_t *)&t87)));
                            if (!t88) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            gm_b16_8 t89 = gm_l3;
                            gm_b16_8 t90;
                            GM_ST(void *, (uint8_t *)&t90, (void *)(gm_sf1qp7r4ktsd1));
                            GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(10));
                            uint8_t t91 = (gm_eq0iqiubfm7e(((uint8_t *)&t89), ((uint8_t *)&t90)));
                            if (!t91) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t92 = gm_l0;
                    gm_b16_8 t93 = gm_l4;
                    gm_b16_8 t94 = gm_l3;
                    gm_tl874t2atnlh3 t95 = gm_l5;
                    uint8_t t96 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t92, t93, ((uint64_t)0ULL), t94, t95);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t97 = (uint8_t)!t96;
                    if (t97) {
                        void * t98 = gm_l0;
                        void * t99 = GM_LD(void *, (((uint8_t *)t98) + 384));
                        gm_tl874t2atnlh3 t100 = gm_l5;
                        void * t101 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t99, t100);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t101;
                        goto gm_fret;
                    }
                    uint8_t t102 = gm_l10;
                    uint8_t t103 = (uint8_t)!t102;
                    if (t103) {
                        void * t104 = gm_l0;
                        gm_b16_8 t105 = gm_l3;
                        gm_t88rcucg1b7uk t106 = gm_l2;
                        gm_b16_8 t107;
                        GM_ST(void *, (uint8_t *)&t107, (void *)(gm_sfmov9pb6t5lt));
                        GM_ST(uintptr_t, (uint8_t *)&t107 + 8, (uintptr_t)(13));
                        gm_tl874t2atnlh3 t108 = gm_l5;
                        void * t109 = gm_f_lane_needs_a6gcpil_sso7d0d((void *)NULL, cx, NULL, t104, t105, t106, t107, t108);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t109;
                        goto gm_fret;
                    }
                    {
                        {
                            gm_b16_8 t110 = gm_l3;
                            gm_b16_8 t111;
                            GM_ST(void *, (uint8_t *)&t111, (void *)(gm_sut92jpq3kk88));
                            GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(10));
                            uint8_t t112 = (gm_eq0iqiubfm7e(((uint8_t *)&t110), ((uint8_t *)&t111)));
                            if (!t112) {
                                goto gm_lb8;
                            }
                            gm_t15hmfia7l7vj t113;
                            GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t113 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t113 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)47ULL));
                            gm_l12 = t113;
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            gm_b16_8 t114 = gm_l3;
                            gm_b16_8 t115;
                            GM_ST(void *, (uint8_t *)&t115, (void *)(gm_sbqoiitqtfv75));
                            GM_ST(uintptr_t, (uint8_t *)&t115 + 8, (uintptr_t)(10));
                            uint8_t t116 = (gm_eq0iqiubfm7e(((uint8_t *)&t114), ((uint8_t *)&t115)));
                            if (!t116) {
                                goto gm_lb9;
                            }
                            gm_t15hmfia7l7vj t117;
                            GM_ST(uint8_t, (uint8_t *)&t117 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t117 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t117 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t117 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)48ULL));
                            gm_l12 = t117;
                            goto gm_lb7;
                        }
gm_lb9:;
                        {
                            gm_t15hmfia7l7vj t118;
                            GM_ST(uint8_t, (uint8_t *)&t118 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t118 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t118 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t118 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)49ULL));
                            gm_l12 = t118;
                            goto gm_lb7;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 161, 31);
                    }
gm_lb7:;
                    gm_t15hmfia7l7vj t119 = gm_l12;
                    gm_t88rcucg1b7uk t120 = gm_l9;
                    void * t121 = (void *)((uint8_t *)&gm_l11);
                    uint64_t t122 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t123;
                    GM_ST(void *, (uint8_t *)&t123, (void *)(((uint8_t *)t121 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(t122));
                    gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
                    gm_tl874t2atnlh3 t125 = gm_l5;
                    void * t126 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t119, t120, t124, t125);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t126;
                    goto gm_fret;
                }
gm_lb2:;
            }
            {
                {
                    {
                        {
                            gm_b16_8 t127 = gm_l3;
                            gm_b16_8 t128;
                            GM_ST(void *, (uint8_t *)&t128, (void *)(gm_sj7s3tnnvob4e));
                            GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(8));
                            uint8_t t129 = (gm_eq0iqiubfm7e(((uint8_t *)&t127), ((uint8_t *)&t128)));
                            if (!t129) {
                                goto gm_lb13;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            gm_b16_8 t130 = gm_l3;
                            gm_b16_8 t131;
                            GM_ST(void *, (uint8_t *)&t131, (void *)(gm_s6lddausbiitu));
                            GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(8));
                            uint8_t t132 = (gm_eq0iqiubfm7e(((uint8_t *)&t130), ((uint8_t *)&t131)));
                            if (!t132) {
                                goto gm_lb14;
                            }
                            goto gm_lb12;
                        }
gm_lb14:;
                        {
                            gm_b16_8 t133 = gm_l3;
                            gm_b16_8 t134;
                            GM_ST(void *, (uint8_t *)&t134, (void *)(gm_sh1to1i0u67lu));
                            GM_ST(uintptr_t, (uint8_t *)&t134 + 8, (uintptr_t)(8));
                            uint8_t t135 = (gm_eq0iqiubfm7e(((uint8_t *)&t133), ((uint8_t *)&t134)));
                            if (!t135) {
                                goto gm_lb15;
                            }
                            goto gm_lb12;
                        }
gm_lb15:;
                        {
                            gm_b16_8 t136 = gm_l3;
                            gm_b16_8 t137;
                            GM_ST(void *, (uint8_t *)&t137, (void *)(gm_sv8pauo1bhltl));
                            GM_ST(uintptr_t, (uint8_t *)&t137 + 8, (uintptr_t)(8));
                            uint8_t t138 = (gm_eq0iqiubfm7e(((uint8_t *)&t136), ((uint8_t *)&t137)));
                            if (!t138) {
                                goto gm_lb16;
                            }
                            goto gm_lb12;
                        }
gm_lb16:;
                        {
                            gm_b16_8 t139 = gm_l3;
                            gm_b16_8 t140;
                            GM_ST(void *, (uint8_t *)&t140, (void *)(gm_s1t08grtrn18m));
                            GM_ST(uintptr_t, (uint8_t *)&t140 + 8, (uintptr_t)(8));
                            uint8_t t141 = (gm_eq0iqiubfm7e(((uint8_t *)&t139), ((uint8_t *)&t140)));
                            if (!t141) {
                                goto gm_lb17;
                            }
                            goto gm_lb12;
                        }
gm_lb17:;
                        {
                            gm_b16_8 t142 = gm_l3;
                            gm_b16_8 t143;
                            GM_ST(void *, (uint8_t *)&t143, (void *)(gm_scqrlin5l437v));
                            GM_ST(uintptr_t, (uint8_t *)&t143 + 8, (uintptr_t)(8));
                            uint8_t t144 = (gm_eq0iqiubfm7e(((uint8_t *)&t142), ((uint8_t *)&t143)));
                            if (!t144) {
                                goto gm_lb18;
                            }
                            goto gm_lb12;
                        }
gm_lb18:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    void * t145 = gm_l0;
                    gm_b16_8 t146 = gm_l4;
                    gm_b16_8 t147 = gm_l3;
                    gm_tl874t2atnlh3 t148 = gm_l5;
                    uint8_t t149 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t145, t146, ((uint64_t)1ULL), t147, t148);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t150 = (uint8_t)!t149;
                    if (t150) {
                        void * t151 = gm_l0;
                        void * t152 = GM_LD(void *, (((uint8_t *)t151) + 384));
                        gm_tl874t2atnlh3 t153 = gm_l5;
                        void * t154 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t152, t153);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t154;
                        goto gm_fret;
                    }
                    {
                        {
                            gm_b16_8 t155 = gm_l3;
                            gm_b16_8 t156;
                            GM_ST(void *, (uint8_t *)&t156, (void *)(gm_sj7s3tnnvob4e));
                            GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(8));
                            gm_b16_8 t157;
                            GM_ST(void *, (uint8_t *)&t157, (void *)(gm_s6lddausbiitu));
                            GM_ST(uintptr_t, (uint8_t *)&t157 + 8, (uintptr_t)(8));
                            gm_t6j6smj7qoctu t158;
                            GM_ST(gm_b16_8, ((uint8_t *)&t158 + 0), t156);
                            GM_ST(gm_b16_8, ((uint8_t *)&t158 + 16), t157);
                            uint8_t t159 = 0;
                            if (gm_eq0iqiubfm7e(((uint8_t *)&t158) + 0, ((uint8_t *)&t155))) t159 = 1;
                            if (gm_eq0iqiubfm7e(((uint8_t *)&t158) + 16, ((uint8_t *)&t155))) t159 = 1;
                            uint8_t t160 = (uint8_t)(!t159);
                            if (!t160) {
                                goto gm_lb20;
                            }
                            uint8_t t161 = gm_l10;
                            uint8_t t162 = (uint8_t)!t161;
                            if (!t162) {
                                goto gm_lb20;
                            }
                            void * t163 = gm_l0;
                            gm_b16_8 t164 = gm_l3;
                            gm_t88rcucg1b7uk t165 = gm_l2;
                            gm_b16_8 t166;
                            GM_ST(void *, (uint8_t *)&t166, (void *)(gm_sfmov9pb6t5lt));
                            GM_ST(uintptr_t, (uint8_t *)&t166 + 8, (uintptr_t)(13));
                            gm_tl874t2atnlh3 t167 = gm_l5;
                            void * t168 = gm_f_lane_needs_a6gcpil_sso7d0d((void *)NULL, cx, NULL, t163, t164, t165, t166, t167);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t168;
                            goto gm_fret;
                        }
gm_lb20:;
                    }
gm_lb19:;
                    void * t169 = gm_l0;
                    gm_b16_8 t170 = gm_l4;
                    gm_t88rcucg1b7uk t171 = gm_l2;
                    gm_tl874t2atnlh3 t172 = gm_l5;
                    void * t173 = gm_f_value_arg_i5l23i1_sso7d0d((void *)NULL, cx, NULL, t169, t170, ((uint64_t)0ULL), t171, t172);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l13 = t173;
                    {
                        {
                            gm_b16_8 t174 = gm_l3;
                            gm_b16_8 t175;
                            GM_ST(void *, (uint8_t *)&t175, (void *)(gm_sj7s3tnnvob4e));
                            GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(8));
                            uint8_t t176 = (gm_eq0iqiubfm7e(((uint8_t *)&t174), ((uint8_t *)&t175)));
                            if (!t176) {
                                goto gm_lb22;
                            }
                            gm_t15hmfia7l7vj t177;
                            GM_ST(uint8_t, (uint8_t *)&t177 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t177 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t177 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t177 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)41ULL));
                            gm_l14 = t177;
                            goto gm_lb21;
                        }
gm_lb22:;
                        {
                            gm_b16_8 t178 = gm_l3;
                            gm_b16_8 t179;
                            GM_ST(void *, (uint8_t *)&t179, (void *)(gm_s6lddausbiitu));
                            GM_ST(uintptr_t, (uint8_t *)&t179 + 8, (uintptr_t)(8));
                            uint8_t t180 = (gm_eq0iqiubfm7e(((uint8_t *)&t178), ((uint8_t *)&t179)));
                            if (!t180) {
                                goto gm_lb23;
                            }
                            gm_t15hmfia7l7vj t181;
                            GM_ST(uint8_t, (uint8_t *)&t181 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t181 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t181 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t181 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t181 + 0), ((uint8_t)42ULL));
                            gm_l14 = t181;
                            goto gm_lb21;
                        }
gm_lb23:;
                        {
                            gm_b16_8 t182 = gm_l3;
                            gm_b16_8 t183;
                            GM_ST(void *, (uint8_t *)&t183, (void *)(gm_sh1to1i0u67lu));
                            GM_ST(uintptr_t, (uint8_t *)&t183 + 8, (uintptr_t)(8));
                            uint8_t t184 = (gm_eq0iqiubfm7e(((uint8_t *)&t182), ((uint8_t *)&t183)));
                            if (!t184) {
                                goto gm_lb24;
                            }
                            gm_t15hmfia7l7vj t185;
                            GM_ST(uint8_t, (uint8_t *)&t185 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t185 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t185 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t185 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t185 + 0), ((uint8_t)43ULL));
                            gm_l14 = t185;
                            goto gm_lb21;
                        }
gm_lb24:;
                        {
                            gm_b16_8 t186 = gm_l3;
                            gm_b16_8 t187;
                            GM_ST(void *, (uint8_t *)&t187, (void *)(gm_sv8pauo1bhltl));
                            GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(8));
                            uint8_t t188 = (gm_eq0iqiubfm7e(((uint8_t *)&t186), ((uint8_t *)&t187)));
                            if (!t188) {
                                goto gm_lb25;
                            }
                            gm_t15hmfia7l7vj t189;
                            GM_ST(uint8_t, (uint8_t *)&t189 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t189 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t189 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t189 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t189 + 0), ((uint8_t)44ULL));
                            gm_l14 = t189;
                            goto gm_lb21;
                        }
gm_lb25:;
                        {
                            gm_b16_8 t190 = gm_l3;
                            gm_b16_8 t191;
                            GM_ST(void *, (uint8_t *)&t191, (void *)(gm_s1t08grtrn18m));
                            GM_ST(uintptr_t, (uint8_t *)&t191 + 8, (uintptr_t)(8));
                            uint8_t t192 = (gm_eq0iqiubfm7e(((uint8_t *)&t190), ((uint8_t *)&t191)));
                            if (!t192) {
                                goto gm_lb26;
                            }
                            gm_t15hmfia7l7vj t193;
                            GM_ST(uint8_t, (uint8_t *)&t193 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t193 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t193 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t193 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t193 + 0), ((uint8_t)45ULL));
                            gm_l14 = t193;
                            goto gm_lb21;
                        }
gm_lb26:;
                        {
                            gm_t15hmfia7l7vj t194;
                            GM_ST(uint8_t, (uint8_t *)&t194 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t194 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t194 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t194 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t194 + 0), ((uint8_t)46ULL));
                            gm_l14 = t194;
                            goto gm_lb21;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 172, 31);
                    }
gm_lb21:;
                    gm_t15hmfia7l7vj t195 = gm_l14;
                    void * t196 = gm_l6;
                    uint64_t t197 = gm_l8;
                    gm_t88rcucg1b7uk t198 = gm_f_mask_ty_cj7ln0g_sso7d0d((void *)NULL, cx, NULL, t196, t197);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t199 = gm_l1;
                    void * t200 = gm_l13;
                    gm_t5fru0lp11n7t t201;
                    GM_ST(void *, ((uint8_t *)&t201 + 0), t199);
                    GM_ST(void *, ((uint8_t *)&t201 + 8), t200);
                    gm_l15 = t201;
                    void * t202 = (void *)((uint8_t *)&gm_l15);
                    uint64_t t203 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t204;
                    GM_ST(void *, (uint8_t *)&t204, (void *)(((uint8_t *)t202 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t204 + 8, (uintptr_t)(t203));
                    gm_tl874t2atnlh3 t205 = gm_l5;
                    void * t206 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t195, t198, t204, t205);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t206;
                    goto gm_fret;
                }
gm_lb11:;
            }
            {
                {
                    gm_b16_8 t207 = gm_l3;
                    gm_b16_8 t208;
                    GM_ST(void *, (uint8_t *)&t208, (void *)(gm_snivf25e5fme8));
                    GM_ST(uintptr_t, (uint8_t *)&t208 + 8, (uintptr_t)(5));
                    uint8_t t209 = (gm_eq0iqiubfm7e(((uint8_t *)&t207), ((uint8_t *)&t208)));
                    if (!t209) {
                        goto gm_lb28;
                    }
                    void * t210 = gm_l0;
                    gm_b16_8 t211 = gm_l4;
                    gm_b16_8 t212 = gm_l3;
                    gm_tl874t2atnlh3 t213 = gm_l5;
                    uint8_t t214 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t210, t211, ((uint64_t)0ULL), t212, t213);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t215 = (uint8_t)!t214;
                    if (t215) {
                        void * t216 = gm_l0;
                        void * t217 = GM_LD(void *, (((uint8_t *)t216) + 384));
                        gm_tl874t2atnlh3 t218 = gm_l5;
                        void * t219 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t217, t218);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t219;
                        goto gm_fret;
                    }
                    void * t220 = gm_l6;
                    gm_t88rcucg1b7uk t221 = gm_l9;
                    uint8_t t222 = gm_f_is_bool_ajhjgeg(t220, GM_CONV(gm_csguankko4lmhd, t221));
                    uint8_t t223 = (uint8_t)!t222;
                    if (t223) {
                        void * t224 = gm_l0;
                        gm_b16_8 t225 = gm_l3;
                        gm_t88rcucg1b7uk t226 = gm_l2;
                        gm_b16_8 t227;
                        GM_ST(void *, (uint8_t *)&t227, (void *)(gm_s8guqcjcce9oc));
                        GM_ST(uintptr_t, (uint8_t *)&t227 + 8, (uintptr_t)(21));
                        gm_tl874t2atnlh3 t228 = gm_l5;
                        void * t229 = gm_f_lane_needs_a6gcpil_sso7d0d((void *)NULL, cx, NULL, t224, t225, t226, t227, t228);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t229;
                        goto gm_fret;
                    }
                    void * t230 = gm_l6;
                    void * t231 = gm_l6;
                    gm_t15hmfia7l7vj t232;
                    GM_ST(uint8_t, (uint8_t *)&t232 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t232 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t232 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t232 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t232 + 0), ((uint8_t)53ULL));
                    gm_t88rcucg1b7uk t233 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t231);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t88rcucg1b7uk t234 = gm_f_optional_rh6okj3_sso7d0d((void *)NULL, cx, NULL, t230, t233);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t235 = (void *)((uint8_t *)&gm_l11);
                    uint64_t t236 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t237;
                    GM_ST(void *, (uint8_t *)&t237, (void *)(((uint8_t *)t235 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(t236));
                    gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&t237));
                    gm_tl874t2atnlh3 t239 = gm_l5;
                    void * t240 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t232, t234, t238, t239);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t240;
                    goto gm_fret;
                }
gm_lb28:;
                {
                    {
                        {
                            gm_b16_8 t241 = gm_l3;
                            gm_b16_8 t242;
                            GM_ST(void *, (uint8_t *)&t242, (void *)(gm_s0nf1rg04f3m5));
                            GM_ST(uintptr_t, (uint8_t *)&t242 + 8, (uintptr_t)(3));
                            uint8_t t243 = (gm_eq0iqiubfm7e(((uint8_t *)&t241), ((uint8_t *)&t242)));
                            if (!t243) {
                                goto gm_lb31;
                            }
                            goto gm_lb30;
                        }
gm_lb31:;
                        {
                            gm_b16_8 t244 = gm_l3;
                            gm_b16_8 t245;
                            GM_ST(void *, (uint8_t *)&t245, (void *)(gm_skftljk77e6mu));
                            GM_ST(uintptr_t, (uint8_t *)&t245 + 8, (uintptr_t)(3));
                            uint8_t t246 = (gm_eq0iqiubfm7e(((uint8_t *)&t244), ((uint8_t *)&t245)));
                            if (!t246) {
                                goto gm_lb32;
                            }
                            goto gm_lb30;
                        }
gm_lb32:;
                        {
                            gm_b16_8 t247 = gm_l3;
                            gm_b16_8 t248;
                            GM_ST(void *, (uint8_t *)&t248, (void *)(gm_snc5ns3akncuq));
                            GM_ST(uintptr_t, (uint8_t *)&t248 + 8, (uintptr_t)(5));
                            uint8_t t249 = (gm_eq0iqiubfm7e(((uint8_t *)&t247), ((uint8_t *)&t248)));
                            if (!t249) {
                                goto gm_lb33;
                            }
                            goto gm_lb30;
                        }
gm_lb33:;
                        goto gm_lb29;
                    }
gm_lb30:;
                    void * t250 = gm_l0;
                    gm_b16_8 t251 = gm_l4;
                    gm_b16_8 t252 = gm_l3;
                    gm_tl874t2atnlh3 t253 = gm_l5;
                    uint8_t t254 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t250, t251, ((uint64_t)0ULL), t252, t253);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t255 = (uint8_t)!t254;
                    if (t255) {
                        void * t256 = gm_l0;
                        void * t257 = GM_LD(void *, (((uint8_t *)t256) + 384));
                        gm_tl874t2atnlh3 t258 = gm_l5;
                        void * t259 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t257, t258);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t259;
                        goto gm_fret;
                    }
                    void * t260 = gm_l6;
                    gm_t88rcucg1b7uk t261 = gm_l9;
                    uint8_t t262 = gm_f_is_bool_ajhjgeg(t260, GM_CONV(gm_csguankko4lmhd, t261));
                    uint8_t t263 = (uint8_t)!t262;
                    if (t263) {
                        void * t264 = gm_l0;
                        gm_b16_8 t265 = gm_l3;
                        gm_t88rcucg1b7uk t266 = gm_l2;
                        gm_b16_8 t267;
                        GM_ST(void *, (uint8_t *)&t267, (void *)(gm_s8guqcjcce9oc));
                        GM_ST(uintptr_t, (uint8_t *)&t267 + 8, (uintptr_t)(21));
                        gm_tl874t2atnlh3 t268 = gm_l5;
                        void * t269 = gm_f_lane_needs_a6gcpil_sso7d0d((void *)NULL, cx, NULL, t264, t265, t266, t267, t268);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t269;
                        goto gm_fret;
                    }
                    gm_b16_8 t270 = gm_l3;
                    gm_b16_8 t271;
                    GM_ST(void *, (uint8_t *)&t271, (void *)(gm_s0nf1rg04f3m5));
                    GM_ST(uintptr_t, (uint8_t *)&t271 + 8, (uintptr_t)(3));
                    uint8_t t272 = (gm_eq0iqiubfm7e(((uint8_t *)&t270), ((uint8_t *)&t271)));
                    if (t272) {
                        void * t273 = gm_l6;
                        gm_t15hmfia7l7vj t274;
                        GM_ST(uint8_t, (uint8_t *)&t274 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t274 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t274 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t274 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t274 + 0), ((uint8_t)50ULL));
                        gm_t88rcucg1b7uk t275 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t273);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t276 = (void *)((uint8_t *)&gm_l11);
                        uint64_t t277 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t278;
                        GM_ST(void *, (uint8_t *)&t278, (void *)(((uint8_t *)t276 + (uintptr_t)((uint64_t)0ULL) * 8)));
                        GM_ST(uintptr_t, (uint8_t *)&t278 + 8, (uintptr_t)(t277));
                        gm_b16_8 t279 = GM_LD(gm_b16_8, ((uint8_t *)&t278));
                        gm_tl874t2atnlh3 t280 = gm_l5;
                        void * t281 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t274, t275, t279, t280);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t281;
                        goto gm_fret;
                    }
                    gm_b16_8 t282 = gm_l3;
                    gm_b16_8 t283;
                    GM_ST(void *, (uint8_t *)&t283, (void *)(gm_skftljk77e6mu));
                    GM_ST(uintptr_t, (uint8_t *)&t283 + 8, (uintptr_t)(3));
                    uint8_t t284 = (gm_eq0iqiubfm7e(((uint8_t *)&t282), ((uint8_t *)&t283)));
                    if (t284) {
                        void * t285 = gm_l6;
                        gm_t15hmfia7l7vj t286;
                        GM_ST(uint8_t, (uint8_t *)&t286 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t286 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t286 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t286 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t286 + 0), ((uint8_t)51ULL));
                        gm_t88rcucg1b7uk t287 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t285);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t288 = (void *)((uint8_t *)&gm_l11);
                        uint64_t t289 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t290;
                        GM_ST(void *, (uint8_t *)&t290, (void *)(((uint8_t *)t288 + (uintptr_t)((uint64_t)0ULL) * 8)));
                        GM_ST(uintptr_t, (uint8_t *)&t290 + 8, (uintptr_t)(t289));
                        gm_b16_8 t291 = GM_LD(gm_b16_8, ((uint8_t *)&t290));
                        gm_tl874t2atnlh3 t292 = gm_l5;
                        void * t293 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t286, t287, t291, t292);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t293;
                        goto gm_fret;
                    }
                    void * t294 = gm_l6;
                    gm_t15hmfia7l7vj t295;
                    GM_ST(uint8_t, (uint8_t *)&t295 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t295 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t295 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t295 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t295 + 0), ((uint8_t)52ULL));
                    gm_t88rcucg1b7uk t296 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t294);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t297 = (void *)((uint8_t *)&gm_l11);
                    uint64_t t298 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t299;
                    GM_ST(void *, (uint8_t *)&t299, (void *)(((uint8_t *)t297 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t299 + 8, (uintptr_t)(t298));
                    gm_b16_8 t300 = GM_LD(gm_b16_8, ((uint8_t *)&t299));
                    gm_tl874t2atnlh3 t301 = gm_l5;
                    void * t302 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t295, t296, t300, t301);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t302;
                    goto gm_fret;
                }
gm_lb29:;
            }
            {
                {
                    gm_b16_8 t303 = gm_l3;
                    gm_b16_8 t304;
                    GM_ST(void *, (uint8_t *)&t304, (void *)(gm_svgoe41piv341));
                    GM_ST(uintptr_t, (uint8_t *)&t304 + 8, (uintptr_t)(6));
                    uint8_t t305 = (gm_eq0iqiubfm7e(((uint8_t *)&t303), ((uint8_t *)&t304)));
                    if (!t305) {
                        goto gm_lb34;
                    }
                    void * t306 = gm_l0;
                    gm_b16_8 t307 = gm_l4;
                    gm_b16_8 t308 = gm_l3;
                    gm_tl874t2atnlh3 t309 = gm_l5;
                    uint8_t t310 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t306, t307, ((uint64_t)2ULL), t308, t309);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t311 = (uint8_t)!t310;
                    if (t311) {
                        void * t312 = gm_l0;
                        void * t313 = GM_LD(void *, (((uint8_t *)t312) + 384));
                        gm_tl874t2atnlh3 t314 = gm_l5;
                        void * t315 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t313, t314);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t315;
                        goto gm_fret;
                    }
                    void * t316 = gm_l6;
                    gm_t88rcucg1b7uk t317 = gm_l9;
                    uint8_t t318 = gm_f_is_bool_ajhjgeg(t316, GM_CONV(gm_csguankko4lmhd, t317));
                    uint8_t t319 = (uint8_t)!t318;
                    if (t319) {
                        void * t320 = gm_l0;
                        gm_b16_8 t321 = gm_l3;
                        gm_t88rcucg1b7uk t322 = gm_l2;
                        gm_b16_8 t323;
                        GM_ST(void *, (uint8_t *)&t323, (void *)(gm_s8guqcjcce9oc));
                        GM_ST(uintptr_t, (uint8_t *)&t323 + 8, (uintptr_t)(21));
                        gm_tl874t2atnlh3 t324 = gm_l5;
                        void * t325 = gm_f_lane_needs_a6gcpil_sso7d0d((void *)NULL, cx, NULL, t320, t321, t322, t323, t324);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t325;
                        goto gm_fret;
                    }
                    {
                        {
                            {
                                void * t326 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t327)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t327, gm_src7u9cfdjh7s0n, 198, 31);
                                uint8_t t328 = GM_LD(uint8_t, ((((uint8_t *)t326) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                                uint8_t t329 = (uint8_t)(t328 == ((uint8_t)0ULL));
                                if (!t329) {
                                    goto gm_lb36;
                                }
                                memmove(((uint8_t *)&F.l16), ((((uint8_t *)t326) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                            }
                            void * t330 = gm_l0;
                            void * t331 = (void *)((uint8_t *)&F.l16);
                            gm_tkn42u7na3t81 t332;
                            memset(&t332, 0, sizeof t332);
                            void * t333 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t330, t331, t332);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l17 = t333;
                            void * t334 = gm_l0;
                            void * t335 = (void *)(((uint8_t *)t334) + 440);
                            void * t336 = gm_l0;
                            void * t337 = GM_LD(void *, (((uint8_t *)t336) + 384));
                            void * t338 = gm_l17;
                            gm_t88rcucg1b7uk t339 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t338));
                            gm_t88rcucg1b7uk t340 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t335, t337, t339);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t340;
                            void * t341 = gm_l6;
                            gm_t88rcucg1b7uk t342 = gm_l18;
                            uint8_t t343 = gm_f_is_error_8k27gd1(t341, GM_CONV(gm_csguankko4lmhd, t342));
                            if (t343) {
                                void * t344 = gm_l0;
                                void * t345 = GM_LD(void *, (((uint8_t *)t344) + 384));
                                gm_tl874t2atnlh3 t346 = gm_l5;
                                void * t347 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t345, t346);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t347;
                                goto gm_fret;
                            }
                            gm_l19 = ((uint8_t)0);
                            {
                                {
                                    void * t348 = gm_l6;
                                    gm_t88rcucg1b7uk t349 = gm_l18;
                                    gm_f_vector_parts_crrfopm((void *)&gm_l33, t348, GM_CONV(gm_csguankko4lmhd, t349));
                                    uint8_t t350 = (uint8_t)((((uint8_t *)&gm_l33))[16] != 0);
                                    if (!t350) {
                                        goto gm_lb38;
                                    }
                                    gm_tlcm4lvu3g1a8 t351 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l33));
                                    gm_l20 = t351;
                                    uint64_t t352 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
                                    uint64_t t353 = gm_l8;
                                    uint8_t t354 = ((t352 == t353));
                                    gm_l19 = t354;
                                    goto gm_lb37;
                                }
gm_lb38:;
                            }
gm_lb37:;
                            uint8_t t355 = gm_l19;
                            uint8_t t356 = (uint8_t)!t355;
                            if (t356) {
                                void * t357 = gm_l0;
                                void * t358 = gm_l17;
                                gm_tl874t2atnlh3 t359 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t358) + 72));
                                uint64_t t360 = gm_l8;
                                void * t361 = gm_l0;
                                gm_t88rcucg1b7uk t362 = gm_l2;
                                gm_b16_8 t363 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t361, t362);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t364 = gm_l0;
                                gm_t88rcucg1b7uk t365 = gm_l18;
                                gm_b16_8 t366 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t364, t365);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t7neromnu8t62 t367;
                                GM_ST(uint64_t, ((uint8_t *)&t367 + 0), t360);
                                GM_ST(gm_b16_8, ((uint8_t *)&t367 + 8), t363);
                                GM_ST(gm_b16_8, ((uint8_t *)&t367 + 24), t366);
                                gm_b16_8 t368 = gm_f_format_4nuejdf_sso7d0d((void *)NULL, cx, NULL, &t367);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t369 = GM_LD(gm_b16_8, ((uint8_t *)&t368));
                                gm_b0_1 t370 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t357, t359, t369);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t371 = gm_l0;
                                void * t372 = GM_LD(void *, (((uint8_t *)t371) + 384));
                                gm_tl874t2atnlh3 t373 = gm_l5;
                                void * t374 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t372, t373);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t374;
                                goto gm_fret;
                            }
                            void * t375 = gm_l0;
                            gm_b16_8 t376 = gm_l4;
                            gm_t88rcucg1b7uk t377 = gm_l18;
                            gm_tl874t2atnlh3 t378 = gm_l5;
                            void * t379 = gm_f_value_arg_i5l23i1_sso7d0d((void *)NULL, cx, NULL, t375, t376, ((uint64_t)1ULL), t377, t378);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l21 = t379;
                            {
                                gm_t88rcucg1b7uk t380 = gm_l18;
                                void * t381 = gm_l1;
                                void * t382 = gm_l17;
                                void * t383 = gm_l21;
                                gm_thmgeksj5pdth t384;
                                GM_ST(void *, ((uint8_t *)&t384 + 0), t381);
                                GM_ST(void *, ((uint8_t *)&t384 + 8), t382);
                                GM_ST(void *, ((uint8_t *)&t384 + 16), t383);
                                gm_t15hmfia7l7vj t385;
                                GM_ST(uint8_t, (uint8_t *)&t385 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t385 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t385 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t385 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t385 + 0), ((uint8_t)54ULL));
                                gm_l22 = t384;
                                void * t386 = (void *)((uint8_t *)&gm_l22);
                                uint64_t t387 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t388;
                                GM_ST(void *, (uint8_t *)&t388, (void *)(((uint8_t *)t386 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                GM_ST(uintptr_t, (uint8_t *)&t388 + 8, (uintptr_t)(t387));
                                gm_tl874t2atnlh3 t389 = gm_l5;
                                void * t390 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t385, t380, t388, t389);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t390;
                                goto gm_fret;
                            }
                        }
gm_lb36:;
                        void * t391 = gm_l0;
                        void * t392 = GM_LD(void *, (((uint8_t *)t391) + 384));
                        gm_tl874t2atnlh3 t393 = gm_l5;
                        void * t394 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t392, t393);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t394;
                        goto gm_fret;
                    }
gm_lb35:;
                }
gm_lb34:;
            }
            {
                {
                    {
                        {
                            gm_b16_8 t395 = gm_l3;
                            gm_b16_8 t396;
                            GM_ST(void *, (uint8_t *)&t396, (void *)(gm_sm3o0uerjumpm));
                            GM_ST(uintptr_t, (uint8_t *)&t396 + 8, (uintptr_t)(3));
                            uint8_t t397 = (gm_eq0iqiubfm7e(((uint8_t *)&t395), ((uint8_t *)&t396)));
                            if (!t397) {
                                goto gm_lb41;
                            }
                            goto gm_lb40;
                        }
gm_lb41:;
                        {
                            gm_b16_8 t398 = gm_l3;
                            gm_b16_8 t399;
                            GM_ST(void *, (uint8_t *)&t399, (void *)(gm_s2mtoab140jp6));
                            GM_ST(uintptr_t, (uint8_t *)&t399 + 8, (uintptr_t)(3));
                            uint8_t t400 = (gm_eq0iqiubfm7e(((uint8_t *)&t398), ((uint8_t *)&t399)));
                            if (!t400) {
                                goto gm_lb42;
                            }
                            goto gm_lb40;
                        }
gm_lb42:;
                        goto gm_lb39;
                    }
gm_lb40:;
                    void * t401 = gm_l0;
                    gm_b16_8 t402 = gm_l4;
                    gm_b16_8 t403 = gm_l3;
                    gm_tl874t2atnlh3 t404 = gm_l5;
                    uint8_t t405 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t401, t402, ((uint64_t)1ULL), t403, t404);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t406 = (uint8_t)!t405;
                    if (t406) {
                        void * t407 = gm_l0;
                        void * t408 = GM_LD(void *, (((uint8_t *)t407) + 384));
                        gm_tl874t2atnlh3 t409 = gm_l5;
                        void * t410 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t408, t409);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t410;
                        goto gm_fret;
                    }
                    uint8_t t411 = gm_l10;
                    uint8_t t412 = (uint8_t)!t411;
                    if (t412) {
                        void * t413 = gm_l0;
                        gm_b16_8 t414 = gm_l3;
                        gm_t88rcucg1b7uk t415 = gm_l2;
                        gm_b16_8 t416;
                        GM_ST(void *, (uint8_t *)&t416, (void *)(gm_sfmov9pb6t5lt));
                        GM_ST(uintptr_t, (uint8_t *)&t416 + 8, (uintptr_t)(13));
                        gm_tl874t2atnlh3 t417 = gm_l5;
                        void * t418 = gm_f_lane_needs_a6gcpil_sso7d0d((void *)NULL, cx, NULL, t413, t414, t415, t416, t417);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t418;
                        goto gm_fret;
                    }
                    void * t419 = gm_l0;
                    gm_b16_8 t420 = gm_l4;
                    gm_t88rcucg1b7uk t421 = gm_l2;
                    gm_tl874t2atnlh3 t422 = gm_l5;
                    void * t423 = gm_f_value_arg_i5l23i1_sso7d0d((void *)NULL, cx, NULL, t419, t420, ((uint64_t)0ULL), t421, t422);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l23 = t423;
                    gm_b16_8 t424 = gm_l3;
                    gm_b16_8 t425;
                    GM_ST(void *, (uint8_t *)&t425, (void *)(gm_sm3o0uerjumpm));
                    GM_ST(uintptr_t, (uint8_t *)&t425 + 8, (uintptr_t)(3));
                    uint8_t t426 = (gm_eq0iqiubfm7e(((uint8_t *)&t424), ((uint8_t *)&t425)));
                    if (t426) {
                        gm_t15hmfia7l7vj t427;
                        GM_ST(uint8_t, (uint8_t *)&t427 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t427 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t427 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t427 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t427 + 0), ((uint8_t)55ULL));
                        gm_l34 = t427;
                    } else {
                        gm_t15hmfia7l7vj t428;
                        GM_ST(uint8_t, (uint8_t *)&t428 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t428 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t428 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t428 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t428 + 0), ((uint8_t)56ULL));
                        gm_l34 = t428;
                    }
                    gm_t15hmfia7l7vj t429 = gm_l34;
                    gm_t88rcucg1b7uk t430 = gm_l2;
                    void * t431 = gm_l1;
                    void * t432 = gm_l23;
                    gm_t5fru0lp11n7t t433;
                    GM_ST(void *, ((uint8_t *)&t433 + 0), t431);
                    GM_ST(void *, ((uint8_t *)&t433 + 8), t432);
                    gm_l24 = t433;
                    void * t434 = (void *)((uint8_t *)&gm_l24);
                    uint64_t t435 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t436;
                    GM_ST(void *, (uint8_t *)&t436, (void *)(((uint8_t *)t434 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t436 + 8, (uintptr_t)(t435));
                    gm_tl874t2atnlh3 t437 = gm_l5;
                    void * t438 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t429, t430, t436, t437);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t438;
                    goto gm_fret;
                }
gm_lb39:;
                {
                    gm_b16_8 t439 = gm_l3;
                    gm_b16_8 t440;
                    GM_ST(void *, (uint8_t *)&t440, (void *)(gm_sbl3pbs9195ho));
                    GM_ST(uintptr_t, (uint8_t *)&t440 + 8, (uintptr_t)(3));
                    uint8_t t441 = (gm_eq0iqiubfm7e(((uint8_t *)&t439), ((uint8_t *)&t440)));
                    if (!t441) {
                        goto gm_lb43;
                    }
                    void * t442 = gm_l0;
                    gm_b16_8 t443 = gm_l4;
                    gm_b16_8 t444 = gm_l3;
                    gm_tl874t2atnlh3 t445 = gm_l5;
                    uint8_t t446 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t442, t443, ((uint64_t)0ULL), t444, t445);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t447 = (uint8_t)!t446;
                    if (t447) {
                        void * t448 = gm_l0;
                        void * t449 = GM_LD(void *, (((uint8_t *)t448) + 384));
                        gm_tl874t2atnlh3 t450 = gm_l5;
                        void * t451 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t449, t450);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t451;
                        goto gm_fret;
                    }
                    void * t452 = gm_l6;
                    gm_t88rcucg1b7uk t453 = gm_l9;
                    uint8_t t454 = gm_f_is_signed_integer_s66djm7(t452, GM_CONV(gm_csguankko4lmhd, t453));
                    if (t454) {
                        gm_l35 = ((uint8_t)1);
                    } else {
                        void * t455 = gm_l6;
                        gm_t88rcucg1b7uk t456 = gm_l9;
                        uint8_t t457 = gm_f_is_float_3jk89qu(t455, GM_CONV(gm_csguankko4lmhd, t456));
                        gm_l35 = t457;
                    }
                    uint8_t t458 = gm_l35;
                    uint8_t t459 = (uint8_t)!t458;
                    if (t459) {
                        void * t460 = gm_l0;
                        gm_b16_8 t461 = gm_l3;
                        gm_t88rcucg1b7uk t462 = gm_l2;
                        gm_b16_8 t463;
                        GM_ST(void *, (uint8_t *)&t463, (void *)(gm_salin070nim24));
                        GM_ST(uintptr_t, (uint8_t *)&t463 + 8, (uintptr_t)(29));
                        gm_tl874t2atnlh3 t464 = gm_l5;
                        void * t465 = gm_f_lane_needs_a6gcpil_sso7d0d((void *)NULL, cx, NULL, t460, t461, t462, t463, t464);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t465;
                        goto gm_fret;
                    }
                    gm_t88rcucg1b7uk t466 = gm_l2;
                    void * t467 = (void *)((uint8_t *)&gm_l11);
                    uint64_t t468 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t469;
                    GM_ST(void *, (uint8_t *)&t469, (void *)(((uint8_t *)t467 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t469 + 8, (uintptr_t)(t468));
                    gm_b16_8 t470 = GM_LD(gm_b16_8, ((uint8_t *)&t469));
                    gm_tl874t2atnlh3 t471 = gm_l5;
                    gm_t15hmfia7l7vj t472;
                    GM_ST(uint8_t, (uint8_t *)&t472 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t472 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t472 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t472 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t472 + 0), ((uint8_t)57ULL));
                    void * t473 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t472, t466, t470, t471);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t473;
                    goto gm_fret;
                }
gm_lb43:;
            }
            {
                {
                    gm_b16_8 t474 = gm_l3;
                    gm_b16_8 t475;
                    GM_ST(void *, (uint8_t *)&t475, (void *)(gm_sfrjcsmisriv1));
                    GM_ST(uintptr_t, (uint8_t *)&t475 + 8, (uintptr_t)(2));
                    uint8_t t476 = (gm_eq0iqiubfm7e(((uint8_t *)&t474), ((uint8_t *)&t475)));
                    if (!t476) {
                        goto gm_lb44;
                    }
                    void * t477 = gm_l0;
                    gm_b16_8 t478 = gm_l4;
                    gm_b16_8 t479 = gm_l3;
                    gm_tl874t2atnlh3 t480 = gm_l5;
                    uint8_t t481 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t477, t478, ((uint64_t)1ULL), t479, t480);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t482 = (uint8_t)!t481;
                    if (t482) {
                        void * t483 = gm_l0;
                        void * t484 = GM_LD(void *, (((uint8_t *)t483) + 384));
                        gm_tl874t2atnlh3 t485 = gm_l5;
                        void * t486 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t484, t485);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t486;
                        goto gm_fret;
                    }
                    void * t487 = gm_l0;
                    gm_b16_8 t488 = gm_l4;
                    gm_tl874t2atnlh3 t489 = gm_l5;
                    gm_tkn42u7na3t81 t490 = gm_f_type_arg_grgffgp_sso7d0d((void *)NULL, cx, NULL, t487, t488, ((uint64_t)0ULL), t489);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l36 = t490;
                    uint8_t t491 = (uint8_t)((((uint8_t *)&gm_l36))[4] != 0);
                    if (t491) {
                        gm_t88rcucg1b7uk t492 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l36));
                        gm_l25 = t492;
                    } else {
                        void * t493 = gm_l0;
                        void * t494 = GM_LD(void *, (((uint8_t *)t493) + 384));
                        gm_tl874t2atnlh3 t495 = gm_l5;
                        void * t496 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t494, t495);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t496;
                        goto gm_fret;
                    }
                    void * t497 = gm_l6;
                    gm_t88rcucg1b7uk t498 = gm_l25;
                    uint8_t t499 = gm_f_is_float_3jk89qu(t497, GM_CONV(gm_csguankko4lmhd, t498));
                    uint8_t t500 = (uint8_t)!t499;
                    if (t500) {
                        gm_l38 = ((uint8_t)1);
                    } else {
                        void * t501 = gm_l6;
                        gm_t88rcucg1b7uk t502 = gm_l25;
                        uint8_t t503 = gm_f_lane_type_ok_rp8uq1p(t501, GM_CONV(gm_csguankko4lmhd, t502));
                        uint8_t t504 = (uint8_t)!t503;
                        gm_l38 = t504;
                    }
                    uint8_t t505 = gm_l38;
                    if (t505) {
                        gm_l37 = ((uint8_t)1);
                    } else {
                        uint8_t t506 = gm_l10;
                        uint8_t t507 = (uint8_t)!t506;
                        gm_l37 = t507;
                    }
                    uint8_t t508 = gm_l37;
                    if (t508) {
                        void * t509 = gm_l0;
                        gm_tl874t2atnlh3 t510 = gm_l5;
                        void * t511 = gm_l0;
                        gm_t88rcucg1b7uk t512 = gm_l9;
                        gm_b16_8 t513 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t511, t512);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t514 = gm_l0;
                        gm_t88rcucg1b7uk t515 = gm_l25;
                        gm_b16_8 t516 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t514, t515);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t517;
                        GM_ST(gm_b16_8, ((uint8_t *)&t517 + 0), t513);
                        GM_ST(gm_b16_8, ((uint8_t *)&t517 + 16), t516);
                        gm_b16_8 t518 = gm_f_format_m1f4vhf_sso7d0d((void *)NULL, cx, NULL, &t517);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t519 = GM_LD(gm_b16_8, ((uint8_t *)&t518));
                        gm_b0_1 t520 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t509, t510, t519);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t521 = gm_l0;
                        void * t522 = GM_LD(void *, (((uint8_t *)t521) + 384));
                        gm_tl874t2atnlh3 t523 = gm_l5;
                        void * t524 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t522, t523);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t524;
                        goto gm_fret;
                    }
                    {
                        {
                            void * t525 = gm_l0;
                            void * t526 = GM_LD(void *, (((uint8_t *)t525) + 384));
                            uint64_t t527 = gm_l8;
                            gm_t88rcucg1b7uk t528 = gm_l25;
                            gm_f_vector_shape_error_3invhhe_sso7d0d((void *)&gm_l39, (void *)NULL, cx, NULL, t526, t527, t528);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t529 = (uint8_t)((((uint8_t *)&gm_l39))[16] != 0);
                            if (!t529) {
                                goto gm_lb46;
                            }
                            gm_b16_8 t530 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l39));
                            gm_l26 = t530;
                            void * t531 = gm_l0;
                            gm_tl874t2atnlh3 t532 = gm_l5;
                            gm_b16_8 t533 = gm_l26;
                            gm_b0_1 t534 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t531, t532, t533);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t535 = gm_l0;
                            void * t536 = GM_LD(void *, (((uint8_t *)t535) + 384));
                            gm_tl874t2atnlh3 t537 = gm_l5;
                            void * t538 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t536, t537);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t538;
                            goto gm_fret;
                        }
gm_lb46:;
                    }
gm_lb45:;
                    void * t539 = gm_l6;
                    uint64_t t540 = gm_l8;
                    gm_t88rcucg1b7uk t541 = gm_l25;
                    gm_t15hmfia7l7vj t542;
                    GM_ST(uint8_t, (uint8_t *)&t542 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t542 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t542 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t542 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t542 + 0), ((uint8_t)58ULL));
                    gm_t88rcucg1b7uk t543 = gm_f_simd_eafgrv9_sso7d0d((void *)NULL, cx, NULL, t539, t540, t541);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t544 = (void *)((uint8_t *)&gm_l11);
                    uint64_t t545 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t546;
                    GM_ST(void *, (uint8_t *)&t546, (void *)(((uint8_t *)t544 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t546 + 8, (uintptr_t)(t545));
                    gm_b16_8 t547 = GM_LD(gm_b16_8, ((uint8_t *)&t546));
                    gm_tl874t2atnlh3 t548 = gm_l5;
                    void * t549 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t542, t543, t547, t548);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t549;
                    goto gm_fret;
                }
gm_lb44:;
            }
            {
                {
                    gm_b16_8 t550 = gm_l3;
                    gm_b16_8 t551;
                    GM_ST(void *, (uint8_t *)&t551, (void *)(gm_s398novfl4jrd));
                    GM_ST(uintptr_t, (uint8_t *)&t551 + 8, (uintptr_t)(4));
                    uint8_t t552 = (gm_eq0iqiubfm7e(((uint8_t *)&t550), ((uint8_t *)&t551)));
                    if (!t552) {
                        goto gm_lb47;
                    }
                    void * t553 = gm_l0;
                    gm_b16_8 t554 = gm_l4;
                    gm_b16_8 t555 = gm_l3;
                    gm_tl874t2atnlh3 t556 = gm_l5;
                    uint8_t t557 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t553, t554, ((uint64_t)0ULL), t555, t556);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t558 = (uint8_t)!t557;
                    if (t558) {
                        void * t559 = gm_l0;
                        void * t560 = GM_LD(void *, (((uint8_t *)t559) + 384));
                        gm_tl874t2atnlh3 t561 = gm_l5;
                        void * t562 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t560, t561);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t562;
                        goto gm_fret;
                    }
                    void * t563 = gm_l6;
                    gm_t88rcucg1b7uk t564 = gm_l9;
                    uint8_t t565 = gm_f_is_float_3jk89qu(t563, GM_CONV(gm_csguankko4lmhd, t564));
                    uint8_t t566 = (uint8_t)!t565;
                    if (t566) {
                        void * t567 = gm_l0;
                        gm_b16_8 t568 = gm_l3;
                        gm_t88rcucg1b7uk t569 = gm_l2;
                        gm_b16_8 t570;
                        GM_ST(void *, (uint8_t *)&t570, (void *)(gm_s0b4nsmmmqukr));
                        GM_ST(uintptr_t, (uint8_t *)&t570 + 8, (uintptr_t)(11));
                        gm_tl874t2atnlh3 t571 = gm_l5;
                        void * t572 = gm_f_lane_needs_a6gcpil_sso7d0d((void *)NULL, cx, NULL, t567, t568, t569, t570, t571);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t572;
                        goto gm_fret;
                    }
                    gm_t9qkh0rsooc8d t573;
                    GM_ST(uint8_t, ((uint8_t *)&t573 + 0), ((uint8_t)0ULL));
                    gm_t88rcucg1b7uk t574 = gm_l2;
                    void * t575 = (void *)((uint8_t *)&gm_l11);
                    uint64_t t576 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t577;
                    GM_ST(void *, (uint8_t *)&t577, (void *)(((uint8_t *)t575 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t577 + 8, (uintptr_t)(t576));
                    gm_b16_8 t578 = GM_LD(gm_b16_8, ((uint8_t *)&t577));
                    gm_tl874t2atnlh3 t579 = gm_l5;
                    gm_t15hmfia7l7vj t580;
                    GM_ST(uint8_t, (uint8_t *)&t580 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t580 + 2, 0);
                    GM_ST(uint8_t, (uint8_t *)&t580 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t580 + 6, 0);
                    GM_ST(uint32_t, (uint8_t *)&t580 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t580 + 0), ((uint8_t)59ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t580 + 4), t573);
                    void * t581 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t580, t574, t578, t579);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t581;
                    goto gm_fret;
                }
gm_lb47:;
                {
                    {
                        {
                            gm_b16_8 t582 = gm_l3;
                            gm_b16_8 t583;
                            GM_ST(void *, (uint8_t *)&t583, (void *)(gm_s7f68g16j7a3o));
                            GM_ST(uintptr_t, (uint8_t *)&t583 + 8, (uintptr_t)(5));
                            uint8_t t584 = (gm_eq0iqiubfm7e(((uint8_t *)&t582), ((uint8_t *)&t583)));
                            if (!t584) {
                                goto gm_lb50;
                            }
                            goto gm_lb49;
                        }
gm_lb50:;
                        {
                            gm_b16_8 t585 = gm_l3;
                            gm_b16_8 t586;
                            GM_ST(void *, (uint8_t *)&t586, (void *)(gm_smfcg1br7cqb0));
                            GM_ST(uintptr_t, (uint8_t *)&t586 + 8, (uintptr_t)(4));
                            uint8_t t587 = (gm_eq0iqiubfm7e(((uint8_t *)&t585), ((uint8_t *)&t586)));
                            if (!t587) {
                                goto gm_lb51;
                            }
                            goto gm_lb49;
                        }
gm_lb51:;
                        {
                            gm_b16_8 t588 = gm_l3;
                            gm_b16_8 t589;
                            GM_ST(void *, (uint8_t *)&t589, (void *)(gm_sjb60mo5hejk2));
                            GM_ST(uintptr_t, (uint8_t *)&t589 + 8, (uintptr_t)(5));
                            uint8_t t590 = (gm_eq0iqiubfm7e(((uint8_t *)&t588), ((uint8_t *)&t589)));
                            if (!t590) {
                                goto gm_lb52;
                            }
                            goto gm_lb49;
                        }
gm_lb52:;
                        {
                            gm_b16_8 t591 = gm_l3;
                            gm_b16_8 t592;
                            GM_ST(void *, (uint8_t *)&t592, (void *)(gm_shne2m0cj5kgi));
                            GM_ST(uintptr_t, (uint8_t *)&t592 + 8, (uintptr_t)(5));
                            uint8_t t593 = (gm_eq0iqiubfm7e(((uint8_t *)&t591), ((uint8_t *)&t592)));
                            if (!t593) {
                                goto gm_lb53;
                            }
                            goto gm_lb49;
                        }
gm_lb53:;
                        {
                            gm_b16_8 t594 = gm_l3;
                            gm_b16_8 t595;
                            GM_ST(void *, (uint8_t *)&t595, (void *)(gm_shb5mqv6etf1t));
                            GM_ST(uintptr_t, (uint8_t *)&t595 + 8, (uintptr_t)(4));
                            uint8_t t596 = (gm_eq0iqiubfm7e(((uint8_t *)&t594), ((uint8_t *)&t595)));
                            if (!t596) {
                                goto gm_lb54;
                            }
                            goto gm_lb49;
                        }
gm_lb54:;
                        {
                            gm_b16_8 t597 = gm_l3;
                            gm_b16_8 t598;
                            GM_ST(void *, (uint8_t *)&t598, (void *)(gm_sbanjlvk3n14i));
                            GM_ST(uintptr_t, (uint8_t *)&t598 + 8, (uintptr_t)(3));
                            uint8_t t599 = (gm_eq0iqiubfm7e(((uint8_t *)&t597), ((uint8_t *)&t598)));
                            if (!t599) {
                                goto gm_lb55;
                            }
                            goto gm_lb49;
                        }
gm_lb55:;
                        goto gm_lb48;
                    }
gm_lb49:;
                    void * t600 = gm_l0;
                    void * t601 = gm_l1;
                    gm_t88rcucg1b7uk t602 = gm_l2;
                    gm_b16_8 t603 = gm_l3;
                    gm_b16_8 t604 = gm_l4;
                    gm_tl874t2atnlh3 t605 = gm_l5;
                    void * t606 = gm_f_vector_lane_conversion_chta07f_sso7d0d((void *)NULL, cx, NULL, t600, t601, t602, t603, t604, t605);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t606;
                    goto gm_fret;
                }
gm_lb48:;
            }
            {
                {
                    gm_b16_8 t607 = gm_l3;
                    gm_b16_8 t608;
                    GM_ST(void *, (uint8_t *)&t608, (void *)(gm_salpeh0v5rqdf));
                    GM_ST(uintptr_t, (uint8_t *)&t608 + 8, (uintptr_t)(7));
                    uint8_t t609 = (gm_eq0iqiubfm7e(((uint8_t *)&t607), ((uint8_t *)&t608)));
                    if (!t609) {
                        goto gm_lb56;
                    }
                    void * t610 = gm_l0;
                    void * t611 = gm_l1;
                    gm_t88rcucg1b7uk t612 = gm_l2;
                    gm_b16_8 t613 = gm_l4;
                    gm_tl874t2atnlh3 t614 = gm_l5;
                    void * t615 = gm_f_vector_shuffle_5ime7a7_sso7d0d((void *)NULL, cx, NULL, t610, t611, t612, t613, t614);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t615;
                    goto gm_fret;
                }
gm_lb56:;
                {
                    gm_b16_8 t616 = gm_l3;
                    gm_b16_8 t617;
                    GM_ST(void *, (uint8_t *)&t617, (void *)(gm_s4ceg2s9rcn7a));
                    GM_ST(uintptr_t, (uint8_t *)&t617 + 8, (uintptr_t)(7));
                    uint8_t t618 = (gm_eq0iqiubfm7e(((uint8_t *)&t616), ((uint8_t *)&t617)));
                    if (!t618) {
                        goto gm_lb57;
                    }
                    void * t619 = gm_l0;
                    gm_b16_8 t620 = gm_l4;
                    gm_b16_8 t621 = gm_l3;
                    gm_tl874t2atnlh3 t622 = gm_l5;
                    uint8_t t623 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t619, t620, ((uint64_t)1ULL), t621, t622);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t624 = (uint8_t)!t623;
                    if (t624) {
                        void * t625 = gm_l0;
                        void * t626 = GM_LD(void *, (((uint8_t *)t625) + 384));
                        gm_tl874t2atnlh3 t627 = gm_l5;
                        void * t628 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t626, t627);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t628;
                        goto gm_fret;
                    }
                    {
                        void * t629 = gm_l6;
                        gm_t88rcucg1b7uk t630 = gm_l9;
                        gm_tlehlk3mrhb8h t631;
                        gm_f_kind_jcnt4hm((void *)&t631, t629, GM_CONV(gm_csguankko4lmhd, t630));
                        gm_tjcj4j2gbh6c8 t632;
                        GM_ST(uint8_t, (uint8_t *)&t632 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t632 + 0), ((uint8_t)0));
                        GM_ST(uint16_t, ((uint8_t *)&t632 + 2), ((uint16_t)8ULL));
                        uint8_t t633 = GM_LD(uint8_t, (((uint8_t *)&t631) + 0));
                        uint8_t t634 = (uint8_t)(t633 == ((uint8_t)0ULL));
                        if (t634) {
                            gm_tjcj4j2gbh6c8 t635 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t631) + 8));
                            t634 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t635), ((uint8_t *)&t632));
                        }
                        uint8_t t636 = (uint8_t)(t634);
                        gm_tlehlk3mrhb8h t637;
                        memset(&t637, 0, sizeof t637);
                        GM_ST(uint8_t, ((uint8_t *)&t637 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t637 + 8), t632);
                        if (t636) {
                            gm_l40 = ((uint8_t)1);
                        } else {
                            void * t638 = gm_l6;
                            gm_t88rcucg1b7uk t639 = gm_l9;
                            gm_tlehlk3mrhb8h t640;
                            gm_f_kind_jcnt4hm((void *)&t640, t638, GM_CONV(gm_csguankko4lmhd, t639));
                            gm_tjcj4j2gbh6c8 t641;
                            GM_ST(uint8_t, (uint8_t *)&t641 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t641 + 0), ((uint8_t)1));
                            GM_ST(uint16_t, ((uint8_t *)&t641 + 2), ((uint16_t)8ULL));
                            uint8_t t642 = GM_LD(uint8_t, (((uint8_t *)&t640) + 0));
                            uint8_t t643 = (uint8_t)(t642 == ((uint8_t)0ULL));
                            if (t643) {
                                gm_tjcj4j2gbh6c8 t644 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t640) + 8));
                                t643 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t644), ((uint8_t *)&t641));
                            }
                            uint8_t t645 = (uint8_t)(t643);
                            gm_tlehlk3mrhb8h t646;
                            memset(&t646, 0, sizeof t646);
                            GM_ST(uint8_t, ((uint8_t *)&t646 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t646 + 8), t641);
                            gm_l40 = t645;
                        }
                    }
                    uint8_t t647 = gm_l40;
                    uint8_t t648 = (uint8_t)!t647;
                    if (t648) {
                        void * t649 = gm_l0;
                        gm_b16_8 t650 = gm_l3;
                        gm_t88rcucg1b7uk t651 = gm_l2;
                        gm_b16_8 t652;
                        GM_ST(void *, (uint8_t *)&t652, (void *)(gm_s5heu4ih8me3r));
                        GM_ST(uintptr_t, (uint8_t *)&t652 + 8, (uintptr_t)(25));
                        gm_tl874t2atnlh3 t653 = gm_l5;
                        void * t654 = gm_f_lane_needs_a6gcpil_sso7d0d((void *)NULL, cx, NULL, t649, t650, t651, t652, t653);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t654;
                        goto gm_fret;
                    }
                    void * t655 = gm_l0;
                    gm_b16_8 t656 = gm_l4;
                    void * t657 = gm_l6;
                    uint64_t t658 = gm_l8;
                    void * t659 = gm_l6;
                    gm_t88rcucg1b7uk t660 = gm_f_u8_ty_afkvj25_sso7d0d((void *)NULL, cx, NULL, t659);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t88rcucg1b7uk t661 = gm_f_simd_eafgrv9_sso7d0d((void *)NULL, cx, NULL, t657, t658, t660);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t662 = gm_l5;
                    void * t663 = gm_f_value_arg_i5l23i1_sso7d0d((void *)NULL, cx, NULL, t655, t656, ((uint64_t)0ULL), t661, t662);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l27 = t663;
                    gm_t88rcucg1b7uk t664 = gm_l2;
                    void * t665 = gm_l1;
                    void * t666 = gm_l27;
                    gm_t5fru0lp11n7t t667;
                    GM_ST(void *, ((uint8_t *)&t667 + 0), t665);
                    GM_ST(void *, ((uint8_t *)&t667 + 8), t666);
                    gm_t15hmfia7l7vj t668;
                    GM_ST(uint8_t, (uint8_t *)&t668 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t668 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t668 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t668 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t668 + 0), ((uint8_t)61ULL));
                    gm_l28 = t667;
                    void * t669 = (void *)((uint8_t *)&gm_l28);
                    uint64_t t670 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t671;
                    GM_ST(void *, (uint8_t *)&t671, (void *)(((uint8_t *)t669 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t671 + 8, (uintptr_t)(t670));
                    gm_tl874t2atnlh3 t672 = gm_l5;
                    void * t673 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t668, t664, t671, t672);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t673;
                    goto gm_fret;
                }
gm_lb57:;
            }
            {
                {
                    gm_b16_8 t674 = gm_l3;
                    gm_b16_8 t675;
                    GM_ST(void *, (uint8_t *)&t675, (void *)(gm_s0ugop4l95o1j));
                    GM_ST(uintptr_t, (uint8_t *)&t675 + 8, (uintptr_t)(5));
                    uint8_t t676 = (gm_eq0iqiubfm7e(((uint8_t *)&t674), ((uint8_t *)&t675)));
                    if (!t676) {
                        goto gm_lb58;
                    }
                    void * t677 = gm_l0;
                    gm_b16_8 t678 = gm_l4;
                    gm_b16_8 t679 = gm_l3;
                    gm_tl874t2atnlh3 t680 = gm_l5;
                    uint8_t t681 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t677, t678, ((uint64_t)1ULL), t679, t680);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t682 = (uint8_t)!t681;
                    if (t682) {
                        void * t683 = gm_l0;
                        void * t684 = GM_LD(void *, (((uint8_t *)t683) + 384));
                        gm_tl874t2atnlh3 t685 = gm_l5;
                        void * t686 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t684, t685);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t686;
                        goto gm_fret;
                    }
                    void * t687 = gm_l0;
                    gm_b16_8 t688 = gm_l4;
                    void * t689 = gm_l6;
                    gm_t88rcucg1b7uk t690 = gm_l9;
                    gm_t88rcucg1b7uk t691 = gm_f_slice_5dt9121_sso7d0d((void *)NULL, cx, NULL, t689, ((uint8_t)0), t690);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t692 = gm_l5;
                    void * t693 = gm_f_value_arg_i5l23i1_sso7d0d((void *)NULL, cx, NULL, t687, t688, ((uint64_t)0ULL), t691, t692);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t693;
                    void * t694 = gm_l6;
                    gm_t15hmfia7l7vj t695;
                    GM_ST(uint8_t, (uint8_t *)&t695 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t695 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t695 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t695 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t695 + 0), ((uint8_t)63ULL));
                    gm_t88rcucg1b7uk t696 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t694);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t697 = gm_l1;
                    void * t698 = gm_l29;
                    gm_t5fru0lp11n7t t699;
                    GM_ST(void *, ((uint8_t *)&t699 + 0), t697);
                    GM_ST(void *, ((uint8_t *)&t699 + 8), t698);
                    gm_l30 = t699;
                    void * t700 = (void *)((uint8_t *)&gm_l30);
                    uint64_t t701 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t702;
                    GM_ST(void *, (uint8_t *)&t702, (void *)(((uint8_t *)t700 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t702 + 8, (uintptr_t)(t701));
                    gm_tl874t2atnlh3 t703 = gm_l5;
                    void * t704 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t695, t696, t702, t703);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t704;
                    goto gm_fret;
                }
gm_lb58:;
                {
                    goto gm_lb1;
                }
gm_lb59:;
                gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 157, 5);
            }
        }
gm_lb1:;
    }
    {
        void * t705 = gm_l0;
        gm_tl874t2atnlh3 t706 = gm_l5;
        gm_b16_8 t707 = gm_l3;
        gm_tnpifv20irnph t708;
        GM_ST(gm_b16_8, ((uint8_t *)&t708 + 0), t707);
        gm_b16_8 t709 = gm_f_format_a4u9qv5_sso7d0d((void *)NULL, cx, NULL, t708);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t710 = GM_LD(gm_b16_8, ((uint8_t *)&t709));
        gm_b0_1 t711 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t705, t706, t710);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t712 = gm_l0;
        void * t713 = GM_LD(void *, (((uint8_t *)t712) + 384));
        gm_tl874t2atnlh3 t714 = gm_l5;
        void * t715 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t713, t714);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t715;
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
__attribute__((aligned(4))) void * gm_f_vector_shuffle_5ime7a7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_vector_shuffle_5ime7a7 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* recv */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    gm_b16_8 gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_tlcm4lvu3g1a8 gm_l6; /* parts */
    gm_t88rcucg1b7uk gm_l7; /* usize_t */
    void * gm_l8; /* second */
    void * gm_l9; /* first */
    void * gm_l11; /* v */
    uint64_t gm_l12; /* len */
    void * gm_l13; /* w */
    gm_t88rcucg1b7uk gm_l14; /* wt */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* k */
    void * gm_l21; /* v */
    uint64_t gm_l22; /* x */
    uint64_t gm_l23; /* m */
    gm_b16_8 gm_l24; /* msg */
    void * gm_l26; /* w */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint8_t gm_l30; /* nv */
    GM_STACK_CHECK(&F, 2160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tb7u19loo3j87 gm_l31;
    gm_tpenp0d3d50a5 gm_l32;
    uint8_t gm_l33;
    uint8_t gm_l34;
    gm_tf5srh4mp4b3i gm_l35;
    gm_th2lqbo77pvsc gm_l36;
    uint8_t gm_l37;
    {
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 384));
        void * t35 = (void *)(((uint8_t *)t34) + 8);
        gm_l5 = t35;
        void * t36 = gm_l5;
        gm_t88rcucg1b7uk t37 = gm_l2;
        gm_f_vector_parts_crrfopm((void *)&gm_l31, t36, GM_CONV(gm_csguankko4lmhd, t37));
        uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
        if (t38) {
            gm_tlcm4lvu3g1a8 t39 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l31));
            gm_l6 = t39;
        } else {
            void * t40 = gm_l0;
            void * t41 = GM_LD(void *, (((uint8_t *)t40) + 384));
            gm_tl874t2atnlh3 t42 = gm_l4;
            void * t43 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t41, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t43;
            goto gm_fret;
        }
        void * t44 = gm_l5;
        gm_t88rcucg1b7uk t45 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t45;
        gm_l8 = ((void *)0);
        gm_l9 = ((void *)0);
        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t47 = (t46 > ((uint64_t)0ULL));
        if (t47) {
            {
                {
                    void * t48 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t48) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)0ULL));
                    if (!t51) {
                        goto gm_lb2;
                    }
                    memmove(((uint8_t *)&F.l10), ((((uint8_t *)t48) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                    void * t52 = gm_l0;
                    void * t53 = (void *)((uint8_t *)&F.l10);
                    gm_tkn42u7na3t81 t54;
                    memset(&t54, 0, sizeof t54);
                    void * t55 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t52, t53, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t55;
                    void * t56 = gm_l5;
                    void * t57 = gm_l0;
                    void * t58 = (void *)(((uint8_t *)t57) + 440);
                    void * t59 = gm_l0;
                    void * t60 = GM_LD(void *, (((uint8_t *)t59) + 384));
                    void * t61 = gm_l11;
                    gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t61));
                    gm_t88rcucg1b7uk t63 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t58, t60, t62);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t64 = gm_f_is_vector_gkq6b88(t56, GM_CONV(gm_csguankko4lmhd, t63));
                    if (t64) {
                        void * t65 = gm_l11;
                        gm_l8 = t65;
                    } else {
                        void * t66 = gm_l11;
                        gm_l9 = t66;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
gm_lb1:;
        }
        uint64_t t67 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l12 = t67;
        {
            {
                uint8_t t68 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                if (!t68) {
                    goto gm_lb4;
                }
                void * t69 = GM_LD(void *, ((uint8_t *)&gm_l8));
                gm_l13 = t69;
                void * t70 = gm_l0;
                void * t71 = (void *)(((uint8_t *)t70) + 440);
                void * t72 = gm_l0;
                void * t73 = GM_LD(void *, (((uint8_t *)t72) + 384));
                void * t74 = gm_l13;
                gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
                gm_t88rcucg1b7uk t76 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t71, t73, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l14 = t76;
                gm_t88rcucg1b7uk t77 = gm_l14;
                gm_t88rcucg1b7uk t78 = gm_l2;
                uint8_t t79 = (!gm_eq9m6mvtmgde(((uint8_t *)&t77), ((uint8_t *)&t78)));
                if (t79) {
                    void * t80 = gm_l0;
                    void * t81 = gm_l13;
                    gm_tl874t2atnlh3 t82 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t81) + 72));
                    void * t83 = gm_l0;
                    gm_t88rcucg1b7uk t84 = gm_l2;
                    gm_b16_8 t85 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t83, t84);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t86 = gm_l0;
                    gm_t88rcucg1b7uk t87 = gm_l14;
                    gm_b16_8 t88 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t86, t87);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t6j6smj7qoctu t89;
                    GM_ST(gm_b16_8, ((uint8_t *)&t89 + 0), t85);
                    GM_ST(gm_b16_8, ((uint8_t *)&t89 + 16), t88);
                    gm_b16_8 t90 = gm_f_format_f8dhsig((void *)NULL, cx, NULL, &t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
                    gm_b0_1 t92 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t80, t82, t91);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t93 = gm_l0;
                    void * t94 = GM_LD(void *, (((uint8_t *)t93) + 384));
                    gm_tl874t2atnlh3 t95 = gm_l4;
                    void * t96 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t94, t95);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t96;
                    goto gm_fret;
                }
                uint64_t t97 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                uint64_t r98; bool o99 = __builtin_mul_overflow(((uint64_t)2ULL), t97, &r98);
                if (o99) gm_trap("integer overflow in `*`", gm_src7u9cfdjh7s0n, 322, 15);
                uint64_t t100 = r98;
                gm_l12 = t100;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        gm_trqfvmjtt4sij t101;
        gm_f_list_vp1djv1_2((void *)&t101, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t101;
        gm_b16_8 t102 = gm_l3;
        gm_l16 = t102;
        gm_l17 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t103 = gm_l17;
                uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                uint8_t t105 = (t103 < t104);
                if (!t105) {
                    goto gm_lb5;
                }
                {
                    {
                        uint64_t t106 = gm_l17;
                        void * t107 = GM_LD(void *, ((uint8_t *)&gm_l16));
                        uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                        uint64_t t109 = gm_l17;
                        gm_tghiimnea794m t110 = GM_LD(gm_tghiimnea794m, (((uint8_t *)t107) + (uintptr_t)t109 * 152));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l32 + 0), t106);
                        GM_ST(gm_tghiimnea794m, ((uint8_t *)&gm_l32 + 8), t110);
                    }
                    {
                        {
                            uint64_t t111 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                            gm_l18 = t111;
                            memmove(((uint8_t *)&F.l19), (((uint8_t *)&gm_l32) + 8), 152);
                            {
                                {
                                    uint64_t t112 = gm_l18;
                                    uint8_t t113 = ((t112 == ((uint64_t)0ULL)));
                                    if (!t113) {
                                        goto gm_lb11;
                                    }
                                    {
                                        {
                                            uint8_t t114 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                                            if (t114) {
                                                goto gm_lb13;
                                            }
                                            gm_l33 = ((uint8_t)0);
                                            goto gm_lb12;
                                        }
gm_lb13:;
                                        {
                                            gm_l33 = ((uint8_t)1);
                                            goto gm_lb12;
                                        }
gm_lb14:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 326, 23);
                                    }
gm_lb12:;
                                    uint8_t t115 = gm_l33;
                                    if (!t115) {
                                        goto gm_lb11;
                                    }
                                    goto gm_lb7;
                                }
gm_lb11:;
                            }
gm_lb10:;
                            {
                                {
                                    uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&F.l19) + 0));
                                    uint8_t t117 = (uint8_t)(t116 == ((uint8_t)0ULL));
                                    if (!t117) {
                                        goto gm_lb16;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l20), (((uint8_t *)&F.l19) + 8), 96);
                                    }
                                    uint64_t t118 = gm_l18;
                                    uint8_t t119 = ((t118 == ((uint64_t)0ULL)));
                                    if (t119) {
                                        uint8_t t120 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l9)) != 0);
                                        if (!t120) gm_trap("unwrap of null", gm_src7u9cfdjh7s0n, 331, 27);
                                        void * t121 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                        gm_l21 = t121;
                                    } else {
                                        void * t122 = gm_l0;
                                        void * t123 = (void *)((uint8_t *)&F.l20);
                                        gm_t88rcucg1b7uk t124 = gm_l7;
                                        gm_tkn42u7na3t81 t125;
                                        GM_ST(uint8_t, (uint8_t *)&t125 + 5, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t125 + 6, 0);
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t125), t124);
                                        ((uint8_t *)&t125)[4] = 1;
                                        void * t126 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t122, t123, t125);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l21 = t126;
                                    }
                                    void * t127 = gm_l0;
                                    void * t128 = gm_l21;
                                    gm_t88rcucg1b7uk t129 = gm_l2;
                                    uint64_t t130 = gm_l12;
                                    {
                                        {
                                            uint8_t t131 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                                            if (t131) {
                                                goto gm_lb18;
                                            }
                                            gm_l34 = ((uint8_t)0);
                                            goto gm_lb17;
                                        }
gm_lb18:;
                                        {
                                            gm_l34 = ((uint8_t)1);
                                            goto gm_lb17;
                                        }
gm_lb19:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 332, 43);
                                    }
gm_lb17:;
                                    uint8_t t132 = gm_l34;
                                    gm_tf5srh4mp4b3i t133 = gm_f_shuffle_index_atl9l9i((void *)NULL, cx, NULL, t127, t128, t129, t130, t132);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l35 = t133;
                                    uint8_t t134 = (uint8_t)((((uint8_t *)&gm_l35))[8] != 0);
                                    if (t134) {
                                        uint64_t t135 = GM_LD(uint64_t, ((uint8_t *)&gm_l35));
                                        gm_l22 = t135;
                                    } else {
                                        void * t136 = gm_l0;
                                        void * t137 = GM_LD(void *, (((uint8_t *)t136) + 384));
                                        gm_tl874t2atnlh3 t138 = gm_l4;
                                        void * t139 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t137, t138);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t139;
                                        goto gm_fret;
                                    }
                                    {
                                        void * t140 = (void *)((uint8_t *)&F.l15);
                                        gm_t88rcucg1b7uk t141 = gm_l7;
                                        uint64_t t142 = gm_l22;
                                        gm_tbil905j7kv47 t143;
                                        gm_f_from_u64_ud13q5v((void *)&t143, (void *)NULL, cx, NULL, t142);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t144 = gm_l21;
                                        gm_tl874t2atnlh3 t145 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t144) + 72));
                                        gm_t2utdmquh0c0o t146;
                                        GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t146 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t146 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t146 + 56, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)0ULL));
                                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t146 + 8), t143);
                                        void * t147 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t141, &t146, t145);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t148 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t140, &(*(gm_tu9od693vb52r *)((uint8_t *)t147)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb15;
                                }
gm_lb16:;
                                void * t149 = gm_l0;
                                gm_tl874t2atnlh3 t150 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l19) + 136));
                                gm_b16_8 t151;
                                GM_ST(void *, (uint8_t *)&t151, (void *)(gm_sioam4mlrjuar));
                                GM_ST(uintptr_t, (uint8_t *)&t151 + 8, (uintptr_t)(51));
                                gm_b0_1 t152 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t149, t150, t151);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t153 = gm_l0;
                                void * t154 = GM_LD(void *, (((uint8_t *)t153) + 384));
                                gm_tl874t2atnlh3 t155 = gm_l4;
                                void * t156 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t154, t155);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t156;
                                goto gm_fret;
                            }
gm_lb15:;
                            goto gm_lb8;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 325, 5);
                    }
gm_lb8:;
                }
gm_lb7:;
                uint64_t t157 = gm_l17;
                uint64_t t158 = (uint64_t)((uint64_t)t157 + (uint64_t)((uint64_t)1ULL));
                gm_l17 = t158;
            }
        }
gm_lb5:;
    }
    {
        uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
        uint64_t t160 = (uint64_t)t159;
        gm_l23 = t160;
        {
            {
                void * t161 = gm_l0;
                void * t162 = GM_LD(void *, (((uint8_t *)t161) + 384));
                uint64_t t163 = gm_l23;
                gm_t88rcucg1b7uk t164 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
                gm_f_vector_shape_error_3invhhe((void *)&gm_l36, (void *)NULL, cx, NULL, t162, t163, t164);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t165 = (uint8_t)((((uint8_t *)&gm_l36))[16] != 0);
                if (!t165) {
                    goto gm_lb21;
                }
                gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l36));
                gm_l24 = t166;
                void * t167 = gm_l0;
                gm_tl874t2atnlh3 t168 = gm_l4;
                gm_b16_8 t169 = gm_l24;
                gm_tnpifv20irnph t170;
                GM_ST(gm_b16_8, ((uint8_t *)&t170 + 0), t169);
                gm_b16_8 t171 = gm_f_format_7cgva50((void *)NULL, cx, NULL, t170);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t172 = GM_LD(gm_b16_8, ((uint8_t *)&t171));
                gm_b0_1 t173 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t167, t168, t172);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t174 = gm_l0;
                void * t175 = GM_LD(void *, (((uint8_t *)t174) + 384));
                gm_tl874t2atnlh3 t176 = gm_l4;
                void * t177 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t175, t176);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t177;
                goto gm_fret;
            }
gm_lb21:;
        }
gm_lb20:;
        gm_trqfvmjtt4sij t178;
        gm_f_list_vp1djv1_2((void *)&t178, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l25 = t178;
        void * t179 = (void *)((uint8_t *)&F.l25);
        void * t180 = gm_l1;
        gm_b0_1 t181 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t179, &(*(gm_tu9od693vb52r *)((uint8_t *)t180)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t182 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                if (!t182) {
                    goto gm_lb23;
                }
                void * t183 = GM_LD(void *, ((uint8_t *)&gm_l8));
                gm_l26 = t183;
                void * t184 = (void *)((uint8_t *)&F.l25);
                void * t185 = gm_l26;
                gm_b0_1 t186 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t184, &(*(gm_tu9od693vb52r *)((uint8_t *)t185)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb22;
            }
gm_lb23:;
        }
gm_lb22:;
        gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
        gm_l27 = t187;
        gm_l28 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t188 = gm_l28;
                uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                uint8_t t190 = (t188 < t189);
                if (!t190) {
                    goto gm_lb24;
                }
                {
                    void * t191 = GM_LD(void *, ((uint8_t *)&gm_l27));
                    uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                    uint64_t t193 = gm_l28;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l29), (((uint8_t *)t191) + (uintptr_t)t193 * 88), 88);
                            }
                            {
                                void * t194 = (void *)((uint8_t *)&F.l25);
                                gm_b0_1 t195 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t194, &(*(gm_tu9od693vb52r *)((uint8_t *)&F.l29)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb27;
                        }
gm_lb28:;
                        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 343, 5);
                    }
gm_lb27:;
                }
gm_lb26:;
                uint64_t t196 = gm_l28;
                uint64_t t197 = (uint64_t)((uint64_t)t196 + (uint64_t)((uint64_t)1ULL));
                gm_l28 = t197;
            }
        }
gm_lb24:;
    }
    {
        {
            {
                uint8_t t198 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                if (t198) {
                    goto gm_lb30;
                }
                gm_l37 = ((uint8_t)1);
                goto gm_lb29;
            }
gm_lb30:;
            {
                gm_l37 = ((uint8_t)0);
                goto gm_lb29;
            }
gm_lb31:;
            gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 344, 17);
        }
gm_lb29:;
        uint8_t t199 = gm_l37;
        if (t199) {
            gm_l30 = ((uint8_t)1ULL);
        } else {
            gm_l30 = ((uint8_t)2ULL);
        }
        void * t200 = gm_l5;
        uint64_t t201 = gm_l23;
        gm_t88rcucg1b7uk t202 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
        gm_t88rcucg1b7uk t203 = gm_f_simd_eafgrv9((void *)NULL, cx, NULL, t200, t201, t202);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t204 = gm_l30;
        gm_b16_8 t205 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
        gm_t15hmfia7l7vj t206;
        GM_ST(uint8_t, (uint8_t *)&t206 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t206 + 2, 0);
        GM_ST(uint8_t, (uint8_t *)&t206 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t206 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t206 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t206 + 0), ((uint8_t)60ULL));
        GM_ST(uint8_t, ((uint8_t *)&t206 + 4), t204);
        gm_tljc3t68rn7vt t207;
        GM_ST(uint32_t, (uint8_t *)&t207 + 12, 0);
        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t207 + 0), t206);
        GM_ST(gm_b16_8, ((uint8_t *)&t207 + 16), t205);
        gm_tl874t2atnlh3 t208 = gm_l4;
        gm_t2utdmquh0c0o t209;
        GM_ST(uint8_t, (uint8_t *)&t209 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t209 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t209 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t209 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t209 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t209 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t209 + 0), ((uint8_t)34ULL));
        GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t209 + 8), t207);
        void * t210 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t203, &t209, t208);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t210;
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
__attribute__((aligned(4))) void * gm_f_vector_shuffle_5ime7a7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_vector_shuffle_5ime7a7 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* recv */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    gm_b16_8 gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_tlcm4lvu3g1a8 gm_l6; /* parts */
    gm_t88rcucg1b7uk gm_l7; /* usize_t */
    void * gm_l8; /* second */
    void * gm_l9; /* first */
    void * gm_l11; /* v */
    uint64_t gm_l12; /* len */
    void * gm_l13; /* w */
    gm_t88rcucg1b7uk gm_l14; /* wt */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* k */
    void * gm_l21; /* v */
    uint64_t gm_l22; /* x */
    uint64_t gm_l23; /* m */
    gm_b16_8 gm_l24; /* msg */
    void * gm_l26; /* w */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint8_t gm_l30; /* nv */
    GM_STACK_CHECK(&F, 2160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tb7u19loo3j87 gm_l31;
    gm_tpenp0d3d50a5 gm_l32;
    uint8_t gm_l33;
    uint8_t gm_l34;
    gm_tf5srh4mp4b3i gm_l35;
    gm_th2lqbo77pvsc gm_l36;
    uint8_t gm_l37;
    {
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 384));
        void * t35 = (void *)(((uint8_t *)t34) + 8);
        gm_l5 = t35;
        void * t36 = gm_l5;
        gm_t88rcucg1b7uk t37 = gm_l2;
        gm_f_vector_parts_crrfopm((void *)&gm_l31, t36, GM_CONV(gm_csguankko4lmhd, t37));
        uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
        if (t38) {
            gm_tlcm4lvu3g1a8 t39 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l31));
            gm_l6 = t39;
        } else {
            void * t40 = gm_l0;
            void * t41 = GM_LD(void *, (((uint8_t *)t40) + 384));
            gm_tl874t2atnlh3 t42 = gm_l4;
            void * t43 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t41, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t43;
            goto gm_fret;
        }
        void * t44 = gm_l5;
        gm_t88rcucg1b7uk t45 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t45;
        gm_l8 = ((void *)0);
        gm_l9 = ((void *)0);
        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t47 = (t46 > ((uint64_t)0ULL));
        if (t47) {
            {
                {
                    void * t48 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t48) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)0ULL));
                    if (!t51) {
                        goto gm_lb2;
                    }
                    memmove(((uint8_t *)&F.l10), ((((uint8_t *)t48) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                    void * t52 = gm_l0;
                    void * t53 = (void *)((uint8_t *)&F.l10);
                    gm_tkn42u7na3t81 t54;
                    memset(&t54, 0, sizeof t54);
                    void * t55 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t52, t53, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l11 = t55;
                    void * t56 = gm_l5;
                    void * t57 = gm_l0;
                    void * t58 = (void *)(((uint8_t *)t57) + 440);
                    void * t59 = gm_l0;
                    void * t60 = GM_LD(void *, (((uint8_t *)t59) + 384));
                    void * t61 = gm_l11;
                    gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t61));
                    gm_t88rcucg1b7uk t63 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t58, t60, t62);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t64 = gm_f_is_vector_gkq6b88(t56, GM_CONV(gm_csguankko4lmhd, t63));
                    if (t64) {
                        void * t65 = gm_l11;
                        gm_l8 = t65;
                    } else {
                        void * t66 = gm_l11;
                        gm_l9 = t66;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
gm_lb1:;
        }
        uint64_t t67 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l12 = t67;
        {
            {
                uint8_t t68 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                if (!t68) {
                    goto gm_lb4;
                }
                void * t69 = GM_LD(void *, ((uint8_t *)&gm_l8));
                gm_l13 = t69;
                void * t70 = gm_l0;
                void * t71 = (void *)(((uint8_t *)t70) + 440);
                void * t72 = gm_l0;
                void * t73 = GM_LD(void *, (((uint8_t *)t72) + 384));
                void * t74 = gm_l13;
                gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
                gm_t88rcucg1b7uk t76 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t71, t73, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l14 = t76;
                gm_t88rcucg1b7uk t77 = gm_l14;
                gm_t88rcucg1b7uk t78 = gm_l2;
                uint8_t t79 = (!gm_eq9m6mvtmgde(((uint8_t *)&t77), ((uint8_t *)&t78)));
                if (t79) {
                    void * t80 = gm_l0;
                    void * t81 = gm_l13;
                    gm_tl874t2atnlh3 t82 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t81) + 72));
                    void * t83 = gm_l0;
                    gm_t88rcucg1b7uk t84 = gm_l2;
                    gm_b16_8 t85 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t83, t84);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t86 = gm_l0;
                    gm_t88rcucg1b7uk t87 = gm_l14;
                    gm_b16_8 t88 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t86, t87);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t6j6smj7qoctu t89;
                    GM_ST(gm_b16_8, ((uint8_t *)&t89 + 0), t85);
                    GM_ST(gm_b16_8, ((uint8_t *)&t89 + 16), t88);
                    gm_b16_8 t90 = gm_f_format_f8dhsig_sso7d0d((void *)NULL, cx, NULL, &t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
                    gm_b0_1 t92 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t80, t82, t91);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t93 = gm_l0;
                    void * t94 = GM_LD(void *, (((uint8_t *)t93) + 384));
                    gm_tl874t2atnlh3 t95 = gm_l4;
                    void * t96 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t94, t95);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t96;
                    goto gm_fret;
                }
                uint64_t t97 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                uint64_t r98; bool o99 = __builtin_mul_overflow(((uint64_t)2ULL), t97, &r98);
                if (o99) gm_trap("integer overflow in `*`", gm_src7u9cfdjh7s0n, 322, 15);
                uint64_t t100 = r98;
                gm_l12 = t100;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        gm_trqfvmjtt4sij t101;
        gm_f_list_vp1djv1_2_sso7d0d((void *)&t101, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t101;
        gm_b16_8 t102 = gm_l3;
        gm_l16 = t102;
        gm_l17 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t103 = gm_l17;
                uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                uint8_t t105 = (t103 < t104);
                if (!t105) {
                    goto gm_lb5;
                }
                {
                    {
                        uint64_t t106 = gm_l17;
                        void * t107 = GM_LD(void *, ((uint8_t *)&gm_l16));
                        uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                        uint64_t t109 = gm_l17;
                        gm_tghiimnea794m t110 = GM_LD(gm_tghiimnea794m, (((uint8_t *)t107) + (uintptr_t)t109 * 152));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l32 + 0), t106);
                        GM_ST(gm_tghiimnea794m, ((uint8_t *)&gm_l32 + 8), t110);
                    }
                    {
                        {
                            uint64_t t111 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                            gm_l18 = t111;
                            memmove(((uint8_t *)&F.l19), (((uint8_t *)&gm_l32) + 8), 152);
                            {
                                {
                                    uint64_t t112 = gm_l18;
                                    uint8_t t113 = ((t112 == ((uint64_t)0ULL)));
                                    if (!t113) {
                                        goto gm_lb11;
                                    }
                                    {
                                        {
                                            uint8_t t114 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                                            if (t114) {
                                                goto gm_lb13;
                                            }
                                            gm_l33 = ((uint8_t)0);
                                            goto gm_lb12;
                                        }
gm_lb13:;
                                        {
                                            gm_l33 = ((uint8_t)1);
                                            goto gm_lb12;
                                        }
gm_lb14:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 326, 23);
                                    }
gm_lb12:;
                                    uint8_t t115 = gm_l33;
                                    if (!t115) {
                                        goto gm_lb11;
                                    }
                                    goto gm_lb7;
                                }
gm_lb11:;
                            }
gm_lb10:;
                            {
                                {
                                    uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&F.l19) + 0));
                                    uint8_t t117 = (uint8_t)(t116 == ((uint8_t)0ULL));
                                    if (!t117) {
                                        goto gm_lb16;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l20), (((uint8_t *)&F.l19) + 8), 96);
                                    }
                                    uint64_t t118 = gm_l18;
                                    uint8_t t119 = ((t118 == ((uint64_t)0ULL)));
                                    if (t119) {
                                        uint8_t t120 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l9)) != 0);
                                        if (!t120) gm_trap("unwrap of null", gm_src7u9cfdjh7s0n, 331, 27);
                                        void * t121 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                        gm_l21 = t121;
                                    } else {
                                        void * t122 = gm_l0;
                                        void * t123 = (void *)((uint8_t *)&F.l20);
                                        gm_t88rcucg1b7uk t124 = gm_l7;
                                        gm_tkn42u7na3t81 t125;
                                        GM_ST(uint8_t, (uint8_t *)&t125 + 5, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t125 + 6, 0);
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t125), t124);
                                        ((uint8_t *)&t125)[4] = 1;
                                        void * t126 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t122, t123, t125);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l21 = t126;
                                    }
                                    void * t127 = gm_l0;
                                    void * t128 = gm_l21;
                                    gm_t88rcucg1b7uk t129 = gm_l2;
                                    uint64_t t130 = gm_l12;
                                    {
                                        {
                                            uint8_t t131 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                                            if (t131) {
                                                goto gm_lb18;
                                            }
                                            gm_l34 = ((uint8_t)0);
                                            goto gm_lb17;
                                        }
gm_lb18:;
                                        {
                                            gm_l34 = ((uint8_t)1);
                                            goto gm_lb17;
                                        }
gm_lb19:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 332, 43);
                                    }
gm_lb17:;
                                    uint8_t t132 = gm_l34;
                                    gm_tf5srh4mp4b3i t133 = gm_f_shuffle_index_atl9l9i_sso7d0d((void *)NULL, cx, NULL, t127, t128, t129, t130, t132);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l35 = t133;
                                    uint8_t t134 = (uint8_t)((((uint8_t *)&gm_l35))[8] != 0);
                                    if (t134) {
                                        uint64_t t135 = GM_LD(uint64_t, ((uint8_t *)&gm_l35));
                                        gm_l22 = t135;
                                    } else {
                                        void * t136 = gm_l0;
                                        void * t137 = GM_LD(void *, (((uint8_t *)t136) + 384));
                                        gm_tl874t2atnlh3 t138 = gm_l4;
                                        void * t139 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t137, t138);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t139;
                                        goto gm_fret;
                                    }
                                    {
                                        void * t140 = (void *)((uint8_t *)&F.l15);
                                        gm_t88rcucg1b7uk t141 = gm_l7;
                                        uint64_t t142 = gm_l22;
                                        gm_tbil905j7kv47 t143;
                                        gm_f_from_u64_ud13q5v_sso7d0d((void *)&t143, (void *)NULL, cx, NULL, t142);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t144 = gm_l21;
                                        gm_tl874t2atnlh3 t145 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t144) + 72));
                                        gm_t2utdmquh0c0o t146;
                                        GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t146 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t146 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t146 + 56, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)0ULL));
                                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t146 + 8), t143);
                                        void * t147 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t141, &t146, t145);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t148 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t140, &(*(gm_tu9od693vb52r *)((uint8_t *)t147)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb15;
                                }
gm_lb16:;
                                void * t149 = gm_l0;
                                gm_tl874t2atnlh3 t150 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l19) + 136));
                                gm_b16_8 t151;
                                GM_ST(void *, (uint8_t *)&t151, (void *)(gm_sioam4mlrjuar));
                                GM_ST(uintptr_t, (uint8_t *)&t151 + 8, (uintptr_t)(51));
                                gm_b0_1 t152 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t149, t150, t151);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t153 = gm_l0;
                                void * t154 = GM_LD(void *, (((uint8_t *)t153) + 384));
                                gm_tl874t2atnlh3 t155 = gm_l4;
                                void * t156 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t154, t155);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t156;
                                goto gm_fret;
                            }
gm_lb15:;
                            goto gm_lb8;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 325, 5);
                    }
gm_lb8:;
                }
gm_lb7:;
                uint64_t t157 = gm_l17;
                uint64_t t158 = (uint64_t)((uint64_t)t157 + (uint64_t)((uint64_t)1ULL));
                gm_l17 = t158;
            }
        }
gm_lb5:;
    }
    {
        uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
        uint64_t t160 = (uint64_t)t159;
        gm_l23 = t160;
        {
            {
                void * t161 = gm_l0;
                void * t162 = GM_LD(void *, (((uint8_t *)t161) + 384));
                uint64_t t163 = gm_l23;
                gm_t88rcucg1b7uk t164 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
                gm_f_vector_shape_error_3invhhe_sso7d0d((void *)&gm_l36, (void *)NULL, cx, NULL, t162, t163, t164);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t165 = (uint8_t)((((uint8_t *)&gm_l36))[16] != 0);
                if (!t165) {
                    goto gm_lb21;
                }
                gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l36));
                gm_l24 = t166;
                void * t167 = gm_l0;
                gm_tl874t2atnlh3 t168 = gm_l4;
                gm_b16_8 t169 = gm_l24;
                gm_tnpifv20irnph t170;
                GM_ST(gm_b16_8, ((uint8_t *)&t170 + 0), t169);
                gm_b16_8 t171 = gm_f_format_7cgva50_sso7d0d((void *)NULL, cx, NULL, t170);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t172 = GM_LD(gm_b16_8, ((uint8_t *)&t171));
                gm_b0_1 t173 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t167, t168, t172);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t174 = gm_l0;
                void * t175 = GM_LD(void *, (((uint8_t *)t174) + 384));
                gm_tl874t2atnlh3 t176 = gm_l4;
                void * t177 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t175, t176);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t177;
                goto gm_fret;
            }
gm_lb21:;
        }
gm_lb20:;
        gm_trqfvmjtt4sij t178;
        gm_f_list_vp1djv1_2_sso7d0d((void *)&t178, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l25 = t178;
        void * t179 = (void *)((uint8_t *)&F.l25);
        void * t180 = gm_l1;
        gm_b0_1 t181 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t179, &(*(gm_tu9od693vb52r *)((uint8_t *)t180)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t182 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                if (!t182) {
                    goto gm_lb23;
                }
                void * t183 = GM_LD(void *, ((uint8_t *)&gm_l8));
                gm_l26 = t183;
                void * t184 = (void *)((uint8_t *)&F.l25);
                void * t185 = gm_l26;
                gm_b0_1 t186 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t184, &(*(gm_tu9od693vb52r *)((uint8_t *)t185)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb22;
            }
gm_lb23:;
        }
gm_lb22:;
        gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
        gm_l27 = t187;
        gm_l28 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t188 = gm_l28;
                uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                uint8_t t190 = (t188 < t189);
                if (!t190) {
                    goto gm_lb24;
                }
                {
                    void * t191 = GM_LD(void *, ((uint8_t *)&gm_l27));
                    uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                    uint64_t t193 = gm_l28;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l29), (((uint8_t *)t191) + (uintptr_t)t193 * 88), 88);
                            }
                            {
                                void * t194 = (void *)((uint8_t *)&F.l25);
                                gm_b0_1 t195 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t194, &(*(gm_tu9od693vb52r *)((uint8_t *)&F.l29)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb27;
                        }
gm_lb28:;
                        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 343, 5);
                    }
gm_lb27:;
                }
gm_lb26:;
                uint64_t t196 = gm_l28;
                uint64_t t197 = (uint64_t)((uint64_t)t196 + (uint64_t)((uint64_t)1ULL));
                gm_l28 = t197;
            }
        }
gm_lb24:;
    }
    {
        {
            {
                uint8_t t198 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                if (t198) {
                    goto gm_lb30;
                }
                gm_l37 = ((uint8_t)1);
                goto gm_lb29;
            }
gm_lb30:;
            {
                gm_l37 = ((uint8_t)0);
                goto gm_lb29;
            }
gm_lb31:;
            gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 344, 17);
        }
gm_lb29:;
        uint8_t t199 = gm_l37;
        if (t199) {
            gm_l30 = ((uint8_t)1ULL);
        } else {
            gm_l30 = ((uint8_t)2ULL);
        }
        void * t200 = gm_l5;
        uint64_t t201 = gm_l23;
        gm_t88rcucg1b7uk t202 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
        gm_t88rcucg1b7uk t203 = gm_f_simd_eafgrv9_sso7d0d((void *)NULL, cx, NULL, t200, t201, t202);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t204 = gm_l30;
        gm_b16_8 t205 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
        gm_t15hmfia7l7vj t206;
        GM_ST(uint8_t, (uint8_t *)&t206 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t206 + 2, 0);
        GM_ST(uint8_t, (uint8_t *)&t206 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t206 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t206 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t206 + 0), ((uint8_t)60ULL));
        GM_ST(uint8_t, ((uint8_t *)&t206 + 4), t204);
        gm_tljc3t68rn7vt t207;
        GM_ST(uint32_t, (uint8_t *)&t207 + 12, 0);
        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t207 + 0), t206);
        GM_ST(gm_b16_8, ((uint8_t *)&t207 + 16), t205);
        gm_tl874t2atnlh3 t208 = gm_l4;
        gm_t2utdmquh0c0o t209;
        GM_ST(uint8_t, (uint8_t *)&t209 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t209 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t209 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t209 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t209 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t209 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t209 + 0), ((uint8_t)34ULL));
        GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t209 + 8), t207);
        void * t210 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t203, &t209, t208);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t210;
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
__attribute__((aligned(4))) void * gm_f_vector_unary_2mbe97t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_vector_unary_2mbe97t F;
    void * gm_l0; /* cx */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    void * gm_l2; /* v */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* vt */
    gm_tlcm4lvu3g1a8 gm_l6; /* parts */
    gm_t88rcucg1b7uk gm_l7; /* lane */
    gm_b16_8 gm_l8; /* hint */
    gm_b16_8 gm_l9; /* s */
    GM_STACK_CHECK(&F, 957u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tb7u19loo3j87 gm_l10;
    uint8_t gm_l11;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 384));
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_l4 = t9;
    void * t10 = gm_l0;
    void * t11 = (void *)(((uint8_t *)t10) + 440);
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 384));
    void * t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t14));
    gm_t88rcucg1b7uk t16 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t11, t13, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t16;
    {
        void * t17 = gm_l4;
        gm_t88rcucg1b7uk t18 = gm_l5;
        gm_f_vector_parts_crrfopm((void *)&gm_l10, t17, GM_CONV(gm_csguankko4lmhd, t18));
    }
    uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
    if (t19) {
        gm_tlcm4lvu3g1a8 t20 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l10));
        gm_l6 = t20;
    } else {
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 384));
        gm_tl874t2atnlh3 t23 = gm_l3;
        void * t24 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t22, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t24;
        goto gm_fret;
    }
    gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
    gm_l7 = t25;
    {
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)0ULL));
            if (!t27) {
                goto gm_lb2;
            }
            void * t28 = gm_l4;
            gm_t88rcucg1b7uk t29 = gm_l7;
            uint8_t t30 = gm_f_is_signed_integer_s66djm7(t28, GM_CONV(gm_csguankko4lmhd, t29));
            if (t30) {
                gm_l11 = ((uint8_t)1);
            } else {
                void * t31 = gm_l4;
                gm_t88rcucg1b7uk t32 = gm_l7;
                uint8_t t33 = gm_f_is_float_3jk89qu(t31, GM_CONV(gm_csguankko4lmhd, t32));
                gm_l11 = t33;
            }
            uint8_t t34 = gm_l11;
            if (t34) {
                gm_t88rcucg1b7uk t35 = gm_l5;
                void * t36 = gm_l2;
                gm_t9qkh0rsooc8d t37;
                GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)0ULL));
                gm_t8ghgl2jj0qha t38;
                GM_ST(uint8_t, (uint8_t *)&t38 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t38 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t38 + 4, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t38 + 0), t37);
                GM_ST(void *, ((uint8_t *)&t38 + 8), t36);
                gm_tl874t2atnlh3 t39 = gm_l3;
                gm_t2utdmquh0c0o t40;
                memset(&t40, 0, sizeof t40);
                GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)30ULL));
                GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t40 + 8), t38);
                void * t41 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t35, &t40, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t41;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)1ULL));
            if (!t43) {
                goto gm_lb3;
            }
            void * t44 = gm_l4;
            gm_t88rcucg1b7uk t45 = gm_l7;
            uint8_t t46 = gm_f_is_float_3jk89qu(t44, GM_CONV(gm_csguankko4lmhd, t45));
            uint8_t t47 = (uint8_t)!t46;
            if (t47) {
                gm_t88rcucg1b7uk t48 = gm_l5;
                void * t49 = gm_l2;
                gm_t9qkh0rsooc8d t50;
                GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)1ULL));
                gm_t8ghgl2jj0qha t51;
                GM_ST(uint8_t, (uint8_t *)&t51 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t51 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t51 + 0), t50);
                GM_ST(void *, ((uint8_t *)&t51 + 8), t49);
                gm_tl874t2atnlh3 t52 = gm_l3;
                gm_t2utdmquh0c0o t53;
                memset(&t53, 0, sizeof t53);
                GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)30ULL));
                GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t53 + 8), t51);
                void * t54 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t48, &t53, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t54;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)5ULL));
            if (!t56) {
                goto gm_lb4;
            }
            void * t57 = gm_l4;
            gm_t88rcucg1b7uk t58 = gm_l7;
            uint8_t t59 = gm_f_is_bool_ajhjgeg(t57, GM_CONV(gm_csguankko4lmhd, t58));
            if (t59) {
                gm_b16_8 t60;
                GM_ST(void *, (uint8_t *)&t60, (void *)(gm_sajso5sujsruj));
                GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(46));
                gm_l8 = t60;
            } else {
                gm_b16_8 t61;
                GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(0));
                gm_l8 = t61;
            }
            void * t62 = gm_l0;
            gm_tl874t2atnlh3 t63 = gm_l3;
            void * t64 = gm_l0;
            gm_t88rcucg1b7uk t65 = gm_l5;
            gm_b16_8 t66 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t64, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t67 = gm_l8;
            gm_t6j6smj7qoctu t68;
            GM_ST(gm_b16_8, ((uint8_t *)&t68 + 0), t66);
            GM_ST(gm_b16_8, ((uint8_t *)&t68 + 16), t67);
            gm_b16_8 t69 = gm_f_format_s7ci5ul((void *)NULL, cx, NULL, &t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&t69));
            gm_b0_1 t71 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t62, t63, t70);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t72 = gm_l0;
            void * t73 = GM_LD(void *, (((uint8_t *)t72) + 384));
            gm_tl874t2atnlh3 t74 = gm_l3;
            void * t75 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t73, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t75;
            goto gm_fret;
        }
gm_lb4:;
        {
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 134, 5);
    }
gm_lb1:;
    gm_t9qkh0rsooc8d t76 = gm_l1;
    uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&t76) + 0));
    uint8_t t78 = (uint8_t)((t77 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t79;
    GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)0ULL));
    if (t78) {
        gm_b16_8 t80;
        GM_ST(void *, (uint8_t *)&t80, (void *)(gm_skolmnfc0ccbd));
        GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(1));
        gm_l9 = t80;
    } else {
        gm_b16_8 t81;
        GM_ST(void *, (uint8_t *)&t81, (void *)(gm_sa831sfid0hf3));
        GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(1));
        gm_l9 = t81;
    }
    {
        void * t82 = gm_l0;
        gm_tl874t2atnlh3 t83 = gm_l3;
        gm_b16_8 t84 = gm_l9;
        void * t85 = gm_l0;
        gm_t88rcucg1b7uk t86 = gm_l5;
        gm_b16_8 t87 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t85, t86);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t88;
        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t84);
        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 16), t87);
        gm_b16_8 t89 = gm_f_format_ul5ufam((void *)NULL, cx, NULL, &t88);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
        gm_b0_1 t91 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t82, t83, t90);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t92 = gm_l0;
    void * t93 = GM_LD(void *, (((uint8_t *)t92) + 384));
    gm_tl874t2atnlh3 t94 = gm_l3;
    void * t95 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t93, t94);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t95;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_vector_unary_2mbe97t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_vector_unary_2mbe97t F;
    void * gm_l0; /* cx */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    void * gm_l2; /* v */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* vt */
    gm_tlcm4lvu3g1a8 gm_l6; /* parts */
    gm_t88rcucg1b7uk gm_l7; /* lane */
    gm_b16_8 gm_l8; /* hint */
    gm_b16_8 gm_l9; /* s */
    GM_STACK_CHECK(&F, 957u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tb7u19loo3j87 gm_l10;
    uint8_t gm_l11;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 384));
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_l4 = t9;
    void * t10 = gm_l0;
    void * t11 = (void *)(((uint8_t *)t10) + 440);
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 384));
    void * t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t14));
    gm_t88rcucg1b7uk t16 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t11, t13, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t16;
    {
        void * t17 = gm_l4;
        gm_t88rcucg1b7uk t18 = gm_l5;
        gm_f_vector_parts_crrfopm((void *)&gm_l10, t17, GM_CONV(gm_csguankko4lmhd, t18));
    }
    uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
    if (t19) {
        gm_tlcm4lvu3g1a8 t20 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l10));
        gm_l6 = t20;
    } else {
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 384));
        gm_tl874t2atnlh3 t23 = gm_l3;
        void * t24 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t22, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t24;
        goto gm_fret;
    }
    gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
    gm_l7 = t25;
    {
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)0ULL));
            if (!t27) {
                goto gm_lb2;
            }
            void * t28 = gm_l4;
            gm_t88rcucg1b7uk t29 = gm_l7;
            uint8_t t30 = gm_f_is_signed_integer_s66djm7(t28, GM_CONV(gm_csguankko4lmhd, t29));
            if (t30) {
                gm_l11 = ((uint8_t)1);
            } else {
                void * t31 = gm_l4;
                gm_t88rcucg1b7uk t32 = gm_l7;
                uint8_t t33 = gm_f_is_float_3jk89qu(t31, GM_CONV(gm_csguankko4lmhd, t32));
                gm_l11 = t33;
            }
            uint8_t t34 = gm_l11;
            if (t34) {
                gm_t88rcucg1b7uk t35 = gm_l5;
                void * t36 = gm_l2;
                gm_t9qkh0rsooc8d t37;
                GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)0ULL));
                gm_t8ghgl2jj0qha t38;
                GM_ST(uint8_t, (uint8_t *)&t38 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t38 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t38 + 4, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t38 + 0), t37);
                GM_ST(void *, ((uint8_t *)&t38 + 8), t36);
                gm_tl874t2atnlh3 t39 = gm_l3;
                gm_t2utdmquh0c0o t40;
                memset(&t40, 0, sizeof t40);
                GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)30ULL));
                GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t40 + 8), t38);
                void * t41 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t35, &t40, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t41;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)1ULL));
            if (!t43) {
                goto gm_lb3;
            }
            void * t44 = gm_l4;
            gm_t88rcucg1b7uk t45 = gm_l7;
            uint8_t t46 = gm_f_is_float_3jk89qu(t44, GM_CONV(gm_csguankko4lmhd, t45));
            uint8_t t47 = (uint8_t)!t46;
            if (t47) {
                gm_t88rcucg1b7uk t48 = gm_l5;
                void * t49 = gm_l2;
                gm_t9qkh0rsooc8d t50;
                GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)1ULL));
                gm_t8ghgl2jj0qha t51;
                GM_ST(uint8_t, (uint8_t *)&t51 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t51 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t51 + 0), t50);
                GM_ST(void *, ((uint8_t *)&t51 + 8), t49);
                gm_tl874t2atnlh3 t52 = gm_l3;
                gm_t2utdmquh0c0o t53;
                memset(&t53, 0, sizeof t53);
                GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)30ULL));
                GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t53 + 8), t51);
                void * t54 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t48, &t53, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t54;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)5ULL));
            if (!t56) {
                goto gm_lb4;
            }
            void * t57 = gm_l4;
            gm_t88rcucg1b7uk t58 = gm_l7;
            uint8_t t59 = gm_f_is_bool_ajhjgeg(t57, GM_CONV(gm_csguankko4lmhd, t58));
            if (t59) {
                gm_b16_8 t60;
                GM_ST(void *, (uint8_t *)&t60, (void *)(gm_sajso5sujsruj));
                GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(46));
                gm_l8 = t60;
            } else {
                gm_b16_8 t61;
                GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(0));
                gm_l8 = t61;
            }
            void * t62 = gm_l0;
            gm_tl874t2atnlh3 t63 = gm_l3;
            void * t64 = gm_l0;
            gm_t88rcucg1b7uk t65 = gm_l5;
            gm_b16_8 t66 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t64, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t67 = gm_l8;
            gm_t6j6smj7qoctu t68;
            GM_ST(gm_b16_8, ((uint8_t *)&t68 + 0), t66);
            GM_ST(gm_b16_8, ((uint8_t *)&t68 + 16), t67);
            gm_b16_8 t69 = gm_f_format_s7ci5ul_sso7d0d((void *)NULL, cx, NULL, &t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&t69));
            gm_b0_1 t71 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t62, t63, t70);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t72 = gm_l0;
            void * t73 = GM_LD(void *, (((uint8_t *)t72) + 384));
            gm_tl874t2atnlh3 t74 = gm_l3;
            void * t75 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t73, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t75;
            goto gm_fret;
        }
gm_lb4:;
        {
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src7u9cfdjh7s0n, 134, 5);
    }
gm_lb1:;
    gm_t9qkh0rsooc8d t76 = gm_l1;
    uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&t76) + 0));
    uint8_t t78 = (uint8_t)((t77 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t79;
    GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)0ULL));
    if (t78) {
        gm_b16_8 t80;
        GM_ST(void *, (uint8_t *)&t80, (void *)(gm_skolmnfc0ccbd));
        GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(1));
        gm_l9 = t80;
    } else {
        gm_b16_8 t81;
        GM_ST(void *, (uint8_t *)&t81, (void *)(gm_sa831sfid0hf3));
        GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(1));
        gm_l9 = t81;
    }
    {
        void * t82 = gm_l0;
        gm_tl874t2atnlh3 t83 = gm_l3;
        gm_b16_8 t84 = gm_l9;
        void * t85 = gm_l0;
        gm_t88rcucg1b7uk t86 = gm_l5;
        gm_b16_8 t87 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t85, t86);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t88;
        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t84);
        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 16), t87);
        gm_b16_8 t89 = gm_f_format_ul5ufam_sso7d0d((void *)NULL, cx, NULL, &t88);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
        gm_b0_1 t91 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t82, t83, t90);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t92 = gm_l0;
    void * t93 = GM_LD(void *, (((uint8_t *)t92) + 384));
    gm_tl874t2atnlh3 t94 = gm_l3;
    void * t95 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t93, t94);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t95;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
