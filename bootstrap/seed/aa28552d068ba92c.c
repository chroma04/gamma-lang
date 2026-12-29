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
typedef struct gm_csc7lc6jlkqkuq { uint64_t f0; uint64_t f1; } gm_csc7lc6jlkqkuq;
typedef struct gm_csff7attl2ehc5 { uint64_t f0; uint32_t f1; } gm_csff7attl2ehc5;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1gpm544osk_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k31gq95hnt3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_khk26estnmu_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kibr35ilp54_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kj0l2sa0a21_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjnp2i2crqo_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kpclhf1j4tq_t;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { void * f0; } gm_t3p0qn9o5e53o;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { void * f0; uint32_t f1; uint8_t p2[4]; void * f2; } gm_tfim8ting9n8a;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; uint32_t f2; uint8_t pe[4]; } gm_tk20dunvmmkbp;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint8_t v0; void * v1; } f1; } gm_tljvbvj59adij;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
_Static_assert(sizeof(gm_csff7attl2ehc5) == 16 && _Alignof(gm_csff7attl2ehc5) == 8 && offsetof(gm_csff7attl2ehc5, f0) == 0 && offsetof(gm_csff7attl2ehc5, f1) == 8, "layout of `WithKey`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t3p0qn9o5e53o) == 8 && _Alignof(gm_t3p0qn9o5e53o) == 8 && offsetof(gm_t3p0qn9o5e53o, f0) == 0, "layout of `Sched`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tn68el8d14vku f1; } gm_t4qfihdig0mro;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
typedef struct { uint64_t f0; gm_b16_8 f1; gm_b16_8 f2; } gm_t7neromnu8t62;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_tn68el8d14vku f0; uint64_t f1; } gm_t8bj1pf5g7mv1;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint32_t f2; uint8_t pe[4]; } gm_td7tfovebirdn;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tfim8ting9n8a) == 24 && _Alignof(gm_tfim8ting9n8a) == 8 && offsetof(gm_tfim8ting9n8a, f0) == 0 && offsetof(gm_tfim8ting9n8a, f1) == 8 && offsetof(gm_tfim8ting9n8a, f2) == 16, "layout of `(fr: ^Frame, cx: u32, code: ^Code)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tk20dunvmmkbp) == 24 && _Alignof(gm_tk20dunvmmkbp) == 8 && offsetof(gm_tk20dunvmmkbp, f0) == 0 && offsetof(gm_tk20dunvmmkbp, f1) == 8 && offsetof(gm_tk20dunvmmkbp, f2) == 16, "layout of `(id: u32, env: ?^Frame, cx: u32)`");
typedef struct { uint64_t f0; gm_tf5srh4mp4b3i f1; } gm_tk4qs2jduhfn8;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; } f1; } gm_tl2g3fsjpi9op;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tljvbvj59adij) == 16 && _Alignof(gm_tljvbvj59adij) == 8 && offsetof(gm_tljvbvj59adij, f0) == 0 && offsetof(gm_tljvbvj59adij, f1) == 8, "layout of `Outcome`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; gm_b16_8 f3; gm_tl874t2atnlh3 f4; uint8_t pe[4]; } gm_tnsjse4su5jue;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_b16_8 f2; uint32_t f3; gm_tl874t2atnlh3 f4; } gm_tonn1ba3fjh5g;
typedef struct { gm_b16_8 a[1]; } gm_tpmdr2hmdhsqr;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_t76123gfet73g f0; uint8_t f1; uint8_t pe[7]; } gm_t07lf02ct4q61;
typedef struct { gm_trqfvmjtt4sij f0; uint64_t f1; uint64_t f2; } gm_t16gj5so0pj6j;
_Static_assert(sizeof(gm_t4qfihdig0mro) == 24 && _Alignof(gm_t4qfihdig0mro) == 8 && offsetof(gm_t4qfihdig0mro, f0) == 0 && offsetof(gm_t4qfihdig0mro, f1) == 8, "layout of `(fiber: u32, key: WithKey)`");
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t7neromnu8t62) == 40 && _Alignof(gm_t7neromnu8t62) == 8 && offsetof(gm_t7neromnu8t62, f0) == 0 && offsetof(gm_t7neromnu8t62, f1) == 8 && offsetof(gm_t7neromnu8t62, f2) == 24, "layout of `(u64, string, string)`");
_Static_assert(sizeof(gm_t8bj1pf5g7mv1) == 24 && _Alignof(gm_t8bj1pf5g7mv1) == 8 && offsetof(gm_t8bj1pf5g7mv1, f0) == 0 && offsetof(gm_t8bj1pf5g7mv1, f1) == 16, "layout of `(WithKey, usize)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tfim8ting9n8a v0; gm_tonn1ba3fjh5g v1; gm_t79rbdv4rafe5 v2; } f1; } gm_t8dl9beiqk70v;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; } f1; } gm_tcfa6l7reoosn;
_Static_assert(sizeof(gm_td7tfovebirdn) == 40 && _Alignof(gm_td7tfovebirdn) == 8 && offsetof(gm_td7tfovebirdn, f0) == 0 && offsetof(gm_td7tfovebirdn, f1) == 16 && offsetof(gm_td7tfovebirdn, f2) == 32, "layout of `([]u8, string, u32)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tk4qs2jduhfn8 v1; uint64_t v2; void * v3; } f1; } gm_tdkjirf1g83ud;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { gm_t8bj1pf5g7mv1 f0; uint8_t f1; uint8_t pe[7]; } gm_tjlb5c7t2i6os;
_Static_assert(sizeof(gm_tk4qs2jduhfn8) == 24 && _Alignof(gm_tk4qs2jduhfn8) == 8 && offsetof(gm_tk4qs2jduhfn8, f0) == 0 && offsetof(gm_tk4qs2jduhfn8, f1) == 8, "layout of `(seen: u64, deadline: ?u64)`");
_Static_assert(sizeof(gm_tl2g3fsjpi9op) == 24 && _Alignof(gm_tl2g3fsjpi9op) == 8 && offsetof(gm_tl2g3fsjpi9op, f0) == 0 && offsetof(gm_tl2g3fsjpi9op, f1) == 8, "layout of `FState`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; gm_t4qfihdig0mro v1; } f1; } gm_tmr8tdh5g7uj6;
_Static_assert(sizeof(gm_tnsjse4su5jue) == 48 && _Alignof(gm_tnsjse4su5jue) == 8 && offsetof(gm_tnsjse4su5jue, f0) == 0 && offsetof(gm_tnsjse4su5jue, f1) == 4 && offsetof(gm_tnsjse4su5jue, f2) == 8 && offsetof(gm_tnsjse4su5jue, f3) == 16 && offsetof(gm_tnsjse4su5jue, f4) == 32, "layout of `(fiber: u32, node: u32, op: u32, args: []const []u8, span: Span)`");
_Static_assert(sizeof(gm_tonn1ba3fjh5g) == 56 && _Alignof(gm_tonn1ba3fjh5g) == 8 && offsetof(gm_tonn1ba3fjh5g, f0) == 0 && offsetof(gm_tonn1ba3fjh5g, f1) == 16 && offsetof(gm_tonn1ba3fjh5g, f2) == 24 && offsetof(gm_tonn1ba3fjh5g, f3) == 40 && offsetof(gm_tonn1ba3fjh5g, f4) == 44, "layout of `(f: []u8, fty: Ty, arg: []u8, cx: u32, span: Span)`");
_Static_assert(sizeof(gm_tpmdr2hmdhsqr) == 16 && _Alignof(gm_tpmdr2hmdhsqr) == 8 && offsetof(gm_tpmdr2hmdhsqr, a) == 0, "layout of `[1]string`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tk20dunvmmkbp v0; gm_td7tfovebirdn v1; gm_t9qkh0rsooc8d v2; } f1; } gm_tte9vgf6noic9;
_Static_assert(sizeof(gm_t07lf02ct4q61) == 32 && _Alignof(gm_t07lf02ct4q61) == 8 && offsetof(gm_t07lf02ct4q61, f0) == 0 && offsetof(gm_t07lf02ct4q61, f1) == 24, "layout of `?Flow`");
_Static_assert(sizeof(gm_t16gj5so0pj6j) == 56 && _Alignof(gm_t16gj5so0pj6j) == 8 && offsetof(gm_t16gj5so0pj6j, f0) == 0 && offsetof(gm_t16gj5so0pj6j, f1) == 40 && offsetof(gm_t16gj5so0pj6j, f2) == 48, "layout of `Scratch`");
_Static_assert(sizeof(gm_t8dl9beiqk70v) == 64 && _Alignof(gm_t8dl9beiqk70v) == 8 && offsetof(gm_t8dl9beiqk70v, f0) == 0 && offsetof(gm_t8dl9beiqk70v, f1) == 8, "layout of `Start`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; gm_trqfvmjtt4sij f2; gm_tjlb5c7t2i6os f3; } gm_tao5k8kpojnbb;
_Static_assert(sizeof(gm_tcfa6l7reoosn) == 32 && _Alignof(gm_tcfa6l7reoosn) == 8 && offsetof(gm_tcfa6l7reoosn, f0) == 0 && offsetof(gm_tcfa6l7reoosn, f1) == 8, "layout of `Flow!()`");
_Static_assert(sizeof(gm_tdkjirf1g83ud) == 32 && _Alignof(gm_tdkjirf1g83ud) == 8 && offsetof(gm_tdkjirf1g83ud, f0) == 0 && offsetof(gm_tdkjirf1g83ud, f1) == 8, "layout of `ThreadState`");
typedef struct { gm_t16gj5so0pj6j f0; gm_trqfvmjtt4sij f1; uint32_t f2; uint8_t p3[4]; uint64_t f3; uint64_t f4; } gm_ten9vdv99tdrc;
typedef struct { gm_t8dl9beiqk70v f0; uint8_t f1; uint8_t pe[7]; } gm_ti21gmc3edt0a;
_Static_assert(sizeof(gm_tjlb5c7t2i6os) == 32 && _Alignof(gm_tjlb5c7t2i6os) == 8 && offsetof(gm_tjlb5c7t2i6os, f0) == 0 && offsetof(gm_tjlb5c7t2i6os, f1) == 24, "layout of `?(WithKey, usize)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tiilmfd16v3fc f1; gm_tte9vgf6noic9 f2; uint64_t f3; uint32_t f4; uint8_t p5[4]; void * f5; uint64_t f6; } gm_tjsm4kosd5pev;
_Static_assert(sizeof(gm_tmr8tdh5g7uj6) == 32 && _Alignof(gm_tmr8tdh5g7uj6) == 8 && offsetof(gm_tmr8tdh5g7uj6, f0) == 0 && offsetof(gm_tmr8tdh5g7uj6, f1) == 8, "layout of `Flow!(fiber: u32, key: WithKey)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t07lf02ct4q61 f1; } gm_tslj4ghflekdk;
_Static_assert(sizeof(gm_tte9vgf6noic9) == 48 && _Alignof(gm_tte9vgf6noic9) == 8 && offsetof(gm_tte9vgf6noic9, f0) == 0 && offsetof(gm_tte9vgf6noic9, f1) == 8, "layout of `Installed`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tnsjse4su5jue v1; gm_tslj4ghflekdk v2; } f1; } gm_t9hl37efuvhj8;
_Static_assert(sizeof(gm_tao5k8kpojnbb) == 104 && _Alignof(gm_tao5k8kpojnbb) == 8 && offsetof(gm_tao5k8kpojnbb, f0) == 0 && offsetof(gm_tao5k8kpojnbb, f1) == 16 && offsetof(gm_tao5k8kpojnbb, f2) == 32 && offsetof(gm_tao5k8kpojnbb, f3) == 72, "layout of `Trap`");
typedef struct { gm_ten9vdv99tdrc f0; uint8_t f1; uint8_t pe[7]; } gm_tbn7ncobn33o2;
_Static_assert(sizeof(gm_ten9vdv99tdrc) == 120 && _Alignof(gm_ten9vdv99tdrc) == 8 && offsetof(gm_ten9vdv99tdrc, f0) == 0 && offsetof(gm_ten9vdv99tdrc, f1) == 56 && offsetof(gm_ten9vdv99tdrc, f2) == 96 && offsetof(gm_ten9vdv99tdrc, f3) == 104 && offsetof(gm_ten9vdv99tdrc, f4) == 112, "layout of `Saved`");
_Static_assert(sizeof(gm_ti21gmc3edt0a) == 72 && _Alignof(gm_ti21gmc3edt0a) == 8 && offsetof(gm_ti21gmc3edt0a, f0) == 0 && offsetof(gm_ti21gmc3edt0a, f1) == 64, "layout of `?Start`");
_Static_assert(sizeof(gm_tjsm4kosd5pev) == 112 && _Alignof(gm_tjsm4kosd5pev) == 8 && offsetof(gm_tjsm4kosd5pev, f0) == 0 && offsetof(gm_tjsm4kosd5pev, f1) == 8 && offsetof(gm_tjsm4kosd5pev, f2) == 32 && offsetof(gm_tjsm4kosd5pev, f3) == 80 && offsetof(gm_tjsm4kosd5pev, f4) == 88 && offsetof(gm_tjsm4kosd5pev, f5) == 96 && offsetof(gm_tjsm4kosd5pev, f6) == 104, "layout of `CtxNode`");
_Static_assert(sizeof(gm_tslj4ghflekdk) == 40 && _Alignof(gm_tslj4ghflekdk) == 8 && offsetof(gm_tslj4ghflekdk, f0) == 0 && offsetof(gm_tslj4ghflekdk, f1) == 8, "layout of `(fiber: u32, flow: ?Flow)`");
typedef struct { gm_th2lqbo77pvsc f0; uint8_t f1; uint8_t f2; uint8_t p3[6]; void * f3; gm_b16_8 f4; gm_tbn7ncobn33o2 f5; gm_tn68el8d14vku f6; uint64_t f7; gm_tl2g3fsjpi9op f8; gm_ti21gmc3edt0a f9; uint64_t f10; uint32_t f11; uint8_t pe[4]; } gm_t21ecqb9qn9j9;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; gm_t9hl37efuvhj8 f3; gm_b16_8 f4; gm_trqfvmjtt4sij f5; } gm_t5rqrtiuf7cri;
_Static_assert(sizeof(gm_t9hl37efuvhj8) == 56 && _Alignof(gm_t9hl37efuvhj8) == 8 && offsetof(gm_t9hl37efuvhj8, f0) == 0 && offsetof(gm_t9hl37efuvhj8, f1) == 8, "layout of `Msg`");
_Static_assert(sizeof(gm_tbn7ncobn33o2) == 128 && _Alignof(gm_tbn7ncobn33o2) == 8 && offsetof(gm_tbn7ncobn33o2, f0) == 0 && offsetof(gm_tbn7ncobn33o2, f1) == 120, "layout of `?Saved`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; gm_t9hl37efuvhj8 v1; } f1; } gm_tv90d8meul1fb;
_Static_assert(sizeof(gm_t21ecqb9qn9j9) == 320 && _Alignof(gm_t21ecqb9qn9j9) == 8 && offsetof(gm_t21ecqb9qn9j9, f0) == 0 && offsetof(gm_t21ecqb9qn9j9, f1) == 24 && offsetof(gm_t21ecqb9qn9j9, f2) == 25 && offsetof(gm_t21ecqb9qn9j9, f3) == 32 && offsetof(gm_t21ecqb9qn9j9, f4) == 40 && offsetof(gm_t21ecqb9qn9j9, f5) == 56 && offsetof(gm_t21ecqb9qn9j9, f6) == 184 && offsetof(gm_t21ecqb9qn9j9, f7) == 200 && offsetof(gm_t21ecqb9qn9j9, f8) == 208 && offsetof(gm_t21ecqb9qn9j9, f9) == 232 && offsetof(gm_t21ecqb9qn9j9, f10) == 304 && offsetof(gm_t21ecqb9qn9j9, f11) == 312, "layout of `CoroRec`");
_Static_assert(sizeof(gm_t5rqrtiuf7cri) == 200 && _Alignof(gm_t5rqrtiuf7cri) == 8 && offsetof(gm_t5rqrtiuf7cri, f0) == 0 && offsetof(gm_t5rqrtiuf7cri, f1) == 8 && offsetof(gm_t5rqrtiuf7cri, f2) == 48 && offsetof(gm_t5rqrtiuf7cri, f3) == 88 && offsetof(gm_t5rqrtiuf7cri, f4) == 144 && offsetof(gm_t5rqrtiuf7cri, f5) == 160, "layout of `Fibers`");
_Static_assert(sizeof(gm_tv90d8meul1fb) == 64 && _Alignof(gm_tv90d8meul1fb) == 8 && offsetof(gm_tv90d8meul1fb, f0) == 0 && offsetof(gm_tv90d8meul1fb, f1) == 8, "layout of `Flow!Msg`");
struct gm_fr_abort_all_4him68f {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* rest */
    gm_b0_1 ret;
};
struct gm_fr_aborted_ua52qs6 {
    gm_frame h;
    gm_t76123gfet73g ret;
};
struct gm_fr_add_coro_k13bkpe {
    gm_frame h;
    gm_t8dl9beiqk70v l1; /* start */
    uint32_t ret;
};
struct gm_fr_cancel_fiber_n4k6buo {
    gm_frame h;
    gm_tslj4ghflekdk l4; /* x */
    gm_tnsjse4su5jue l7; /* x */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_check_stack_eei454t {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_complete_ok_ufvdohe {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_complete_u18qm88 {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_consume_u5eqint {
    gm_frame h;
    gm_tmr8tdh5g7uj6 ret;
};
struct gm_fr_copy_from_f7j6p05 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_coro_entry_62llbbf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_coro_main_hqntcv4 {
    gm_frame h;
    gm_t9hl37efuvhj8 l3; /* first */
    gm_t8dl9beiqk70v l4; /* start */
    gm_t8dl9beiqk70v l7; /* start */
    gm_tonn1ba3fjh5g l11; /* x */
    gm_t79rbdv4rafe5 l13; /* x */
    gm_b0_1 ret;
};
struct gm_fr_ctl_perform_kobk825 {
    gm_frame h;
    gm_tjsm4kosd5pev l6; /* node */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_padgogk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_tq06jtm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_drive_i7nr5mu {
    gm_frame h;
    gm_t9hl37efuvhj8 l4; /* msg */
    gm_tnsjse4su5jue l5; /* x */
    gm_trqfvmjtt4sij l9; /* args */
    gm_tslj4ghflekdk l17; /* x */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_empty_slice_2p7d2kv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_54qkesi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8othtri_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fbf7s1e {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_end_thread_j1ah2vh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_exits_past_2b4ebbp {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_extend_5tfshb9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fast_23em7sv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fibers_i2ha6hs {
    gm_frame h;
    gm_t5rqrtiuf7cri ret;
};
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_40t0ers {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ialr6ut {
    gm_frame h;
    gm_t7neromnu8t62 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_frame_scale_pd2c6kg {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_handoff_mtsh8r2 {
    gm_frame h;
    gm_t9hl37efuvhj8 l2; /* msg */
    gm_ten9vdv99tdrc l4; /* s */
    gm_t9hl37efuvhj8 l5; /* r */
    gm_t9hl37efuvhj8 ret;
};
struct gm_fr_host_stack_gpfprtr {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_list_12h90il {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_fufbgf7 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_j8jr9cr_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_jmo8t51 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mark_kpppm1j {
    gm_frame h;
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_new_coro_06nq12a {
    gm_frame h;
    gm_t8dl9beiqk70v l1; /* start */
    uint32_t ret;
};
struct gm_fr_new_fiber_39221jf {
    gm_frame h;
    gm_t8dl9beiqk70v l2; /* start */
    uint32_t ret;
};
struct gm_fr_pop_570g79n {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_rluch9r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vpv1j2p {
    gm_frame h;
    gm_t21ecqb9qn9j9 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_put_cont_vgnbja2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_bslikk9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_f62s8ln {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_release_jn5kqdi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_root_host_stack_e3obr0f {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_run_coroutines_0a7hn79 {
    gm_frame h;
    void * l0; /* m */
    gm_closure l1; /* body */
    gm_t3p0qn9o5e53o l2; /* sched */
    gm_b16_8 l3; /* stack */
    gm_tljvbvj59adij l4; /* outcome */
    gm_tljvbvj59adij l5;
    gm_th2lqbo77pvsc l6;
    gm_tljvbvj59adij l7;
    gm_tljvbvj59adij ret;
    gm_tljvbvj59adij w0;
};
struct gm_fr_same_key_a5oh9pl {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_set_stack_floor_f15muof {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_stack_position_cf6599d {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_switch_to_gq9vlt3 {
    gm_frame h;
    gm_t9hl37efuvhj8 l4; /* msg */
    gm_tv90d8meul1fb ret;
};
struct gm_fr_tmp_8k6u9c9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_transfer_oerg5af {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_mkrk8uj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_vm_sub_uskpr78 {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_with_rec_2eah8tp {
    gm_frame h;
    void * ret;
};
struct gm_pr_coro_main_hqntcv4_145 { gm_node *n; uint32_t a0; };
struct gm_pr_handoff_mtsh8r2_23 { gm_node *n; uint32_t a0; };
struct gm_pr_run_coroutines_0a7hn79_46 { gm_node *n; uint32_t a0; };
struct gm_pr_run_coroutines_0a7hn79_s8bq5vr_46 { gm_node *n; uint32_t a0; };
struct gm_pr_run_coroutines_0a7hn79_sso7d0d_46 { gm_node *n; uint32_t a0; };
gm_b0_1 gm_dt365sua5c99_0(void *env, gm_node *cx, gm_node *inst, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_abort_all_4him68f(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2);
__attribute__((aligned(4))) void gm_f_aborted_ua52qs6(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint32_t gm_f_add_coro_k13bkpe(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, uint32_t a3);
__attribute__((aligned(4))) void gm_f_call_clause_bjbs6l1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_call_value_fm9m0cc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) void gm_f_cancel_fiber_n4k6buo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2, uint32_t a3);
__attribute__((aligned(4))) void gm_f_check_stack_eei454t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_complete_ok_ufvdohe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2);
__attribute__((aligned(4))) void gm_f_complete_u18qm88(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2, const void * a3, uint8_t a4);
__attribute__((aligned(4))) void gm_f_consume_u5eqint(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_coro_entry_62llbbf(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_coro_main_hqntcv4(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_ctl_perform_kobk825(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, gm_b16_8 a5);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_padgogk(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_tq06jtm(void * a0);
__attribute__((aligned(4))) void gm_f_drive_i7nr5mu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2, uint32_t a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2p7d2kv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_54qkesi(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8othtri_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fbf7s1e(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_thread_j1ah2vh(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_exits_past_2b4ebbp(const void * a0, gm_csff7attl2ehc5 a1);
__attribute__((aligned(4))) uint8_t gm_f_exits_past_2b4ebbp_c(gm_t76123gfet73g a0, gm_csff7attl2ehc5 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_5tfshb9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fast_23em7sv(void * a0);
__attribute__((aligned(4))) void gm_f_fibers_i2ha6hs(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_fibers_i2ha6hs_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_fibers_i2ha6hs_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2t66fge(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_40t0ers(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ialr6ut(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ig8f8pl(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_frame_scale_pd2c6kg(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_rkuh2rm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) void gm_f_handoff_mtsh8r2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
inline __attribute__((aligned(4))) void gm_f_host_stack_gpfprtr(void *gm_out, uint64_t a0);
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_host_stack_gpfprtr_c(uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_list_12h90il(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_12h90il_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_12h90il_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fufbgf7(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fufbgf7_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fufbgf7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_j8jr9cr_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jmo8t51(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jmo8t51_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jmo8t51_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_jpvm0kc(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_new_coro_06nq12a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_new_fiber_39221jf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tn68el8d14vku a1, const void * a2, const void * a3, gm_b16_8 a4);
__attribute__((aligned(4))) void * gm_f_new_jd11mvt(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_mbrm063(void *env, gm_node *cx, gm_node *inst, gm_tbl8il92l97ut a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rluch9r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vpv1j2p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vpv1j2p_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vpv1j2p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_put_cont_vgnbja2(void * a0, gm_b16_8 a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_put_word_tfn443i(void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bslikk9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_f62s8ln(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_f62s8ln_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_f62s8ln_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1);
__attribute__((aligned(4))) uint32_t gm_f_remove_10muhi8(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_root_host_stack_e3obr0f(void *gm_out);
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_root_host_stack_e3obr0f_c(void);
__attribute__((aligned(4))) gm_tljvbvj59adij gm_f_run_coroutines_0a7hn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_tljvbvj59adij gm_f_run_coroutines_0a7hn79_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_tljvbvj59adij gm_f_run_coroutines_0a7hn79_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_same_key_a5oh9pl(gm_csff7attl2ehc5 a0, gm_csff7attl2ehc5 a1);
inline __attribute__((aligned(4))) void gm_f_set_stack_floor_f15muof(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_slice_parts_1se5hu4(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_stack_position_cf6599d(void);
__attribute__((aligned(4))) gm_b16_8 gm_f_swap_remove_vmt3jr9(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_switch_thread_m7aoqko(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) void gm_f_switch_to_gq9vlt3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2, uint32_t a3, const void * a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_thread_main_n6r943c(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b16_8 gm_f_tmp_next_dalgo1f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_transfer_oerg5af(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_trap_qh84l9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_truncate_mkrk8uj(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) void gm_f_vm_run_j1mlbuk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) void gm_f_vm_sub_uskpr78(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2);
__attribute__((aligned(4))) void * gm_f_with_rec_2eah8tp(void * a0, gm_csff7attl2ehc5 a1);
__attribute__((aligned(4))) uint64_t gm_f_word_o2rcrhs(void * a0, gm_b16_8 a1, uint64_t a2);
void gm_fs_transfer_oerg5af_80(gm_fiber *fb);
void gm_pt_coro_main_hqntcv4_145(void *req, gm_cont k);
void gm_pt_handoff_mtsh8r2_23(void *req, gm_cont k);
void gm_pt_run_coroutines_0a7hn79_46(void *req, gm_cont k);
void gm_pt_run_coroutines_0a7hn79_s8bq5vr_46(void *req, gm_cont k);
void gm_pt_run_coroutines_0a7hn79_sso7d0d_46(void *req, gm_cont k);
void gm_wb_run_coroutines_0a7hn79_0_26(gm_fiber *fb);
void gm_wb_run_coroutines_0a7hn79_s8bq5vr_0_26(gm_fiber *fb);
void gm_wb_run_coroutines_0a7hn79_sso7d0d_0_26(gm_fiber *fb);
extern void * gm_x_calloc_frbisnq(uint64_t, uint64_t) __asm__(GM_SYM("calloc"));
extern void gm_x_free_7ca7vfb(void *) __asm__(GM_SYM("free"));
extern uint32_t gm_x_gm_frame_scale_6euf2b6(void) __asm__(GM_SYM("gm_frame_scale"));
extern uint64_t gm_x_gm_stack_position_9u2kgdb(void) __asm__(GM_SYM("gm_stack_position"));
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern void *const gm_hd365sua5c99[];
extern const gm_k1gpm544osk_t gm_k1gpm544osk[1] __attribute__((aligned(8)));
extern const gm_k31gq95hnt3_t gm_k31gq95hnt3[1] __attribute__((aligned(8)));
extern const gm_khk26estnmu_t gm_khk26estnmu[1] __attribute__((aligned(8)));
extern const gm_kibr35ilp54_t gm_kibr35ilp54[1] __attribute__((aligned(8)));
extern const gm_kj0l2sa0a21_t gm_kj0l2sa0a21[1] __attribute__((aligned(8)));
extern const gm_kjnp2i2crqo_t gm_kjnp2i2crqo[1] __attribute__((aligned(8)));
extern const gm_kpclhf1j4tq_t gm_kpclhf1j4tq[1] __attribute__((aligned(8)));
extern const uint8_t gm_s03pmf867dcsr[2];
extern const uint8_t gm_s0e9nt7u0mvf9[66];
extern const uint8_t gm_s3hali1afgel3[28];
extern const uint8_t gm_s6t0sieqs3tpi[48];
extern const uint8_t gm_s7doqph2gqafo[60];
extern const uint8_t gm_s7m5v91ik4pn5[52];
extern const uint8_t gm_sba0bp6ej30io[30];
extern const uint8_t gm_sdko2shp3619i[4];
extern const uint8_t gm_sgpdmvc9s0d2p[3];
extern const uint8_t gm_sij6bc8bh95o1[59];
extern const uint8_t gm_sjtfkltao8c2o[49];
extern const uint8_t gm_skfrgfcfg8vrf[36];
extern const uint8_t gm_skg1c046vhqs5[45];
extern const uint8_t gm_skq2uj9oi1243[41];
extern const uint8_t gm_sl52kab9m437h[74];
extern const uint8_t gm_smovtms5ssgir[88];
extern const uint8_t gm_sp7r202318t40[57];
extern const uint8_t gm_sqofr58g480ri[39];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcp0l171g2m7ho[];
extern const char gm_srcpit8mdn0781q[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srmistf0k19ab[72];
extern const gm_tmpl gm_tpl11g5872m2bht;
extern const gm_tmpl gm_tplktj7cco9lq40;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_coro_entry_62llbbf(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_coro_entry_62llbbf F;
    void * gm_l0; /* p */
    void * gm_l1; /* arg */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    if ((uintptr_t)t2 % 8 != 0) gm_trap_misaligned((uintptr_t)t2, 8, gm_srcp0l171g2m7ho, 258, 12);
    void * t3 = t2;
    gm_l1 = t3;
    void * t4 = gm_l1;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = gm_l1;
    uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)t6) + 8));
    gm_b0_1 t8 = gm_f_coro_main_hqntcv4((void *)NULL, cx, NULL, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trap("reached `@unreachable()`", gm_srcp0l171g2m7ho, 260, 5);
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
inline __attribute__((aligned(4))) void gm_f_deinit_tq06jtm(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_tq06jtm F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)16ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_2p7d2kv();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2p7d2kv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_2p7d2kv F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_54qkesi(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_54qkesi F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 128)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8othtri_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8othtri_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fbf7s1e(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fbf7s1e F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 320)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_5tfshb9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_5tfshb9 F;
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
        gm_b0_1 t16 = gm_f_regrow_bslikk9((void *)NULL, cx, NULL, t13, t14, t15);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_40t0ers(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_40t0ers F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl52kab9m437h));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(73));
    gm_b16_8 t4 = gm_f_format_ig8f8pl((void *)NULL, cx, NULL, t2, ((void *)&gm_tplktj7cco9lq40), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ialr6ut(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ialr6ut F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skg1c046vhqs5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(44));
    gm_b16_8 t3 = gm_f_format_2t66fge((void *)NULL, cx, NULL, &(*(gm_t7neromnu8t62 *)((uint8_t *)a0)), ((void *)&gm_tpl11g5872m2bht), t2);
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
inline __attribute__((aligned(4))) uint64_t gm_f_frame_scale_pd2c6kg(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_frame_scale_pd2c6kg F;
    GM_STACK_CHECK(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint32_t t2 = gm_x_gm_frame_scale_6euf2b6();
    uint64_t t3 = (uint64_t)t2;
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_host_stack_gpfprtr(void *gm_out, uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_host_stack_gpfprtr F;
    uint64_t gm_l0; /* n */
    void * gm_l1; /* p */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * gm_l2;
    uint64_t t2 = gm_l0;
    void * t3 = gm_x_calloc_frbisnq(((uint64_t)1ULL), t2);
    gm_l2 = t3;
    uint8_t t4 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
    if (t4) {
        void * t5 = GM_LD(void *, ((uint8_t *)&gm_l2));
        gm_l1 = t5;
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t6 = gm_l1;
    uint64_t t7 = gm_l0;
    uint64_t t8 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t6 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t9);
    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_12h90il(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_12h90il F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fbf7s1e();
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
inline __attribute__((aligned(4))) void gm_f_list_12h90il_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_12h90il F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fbf7s1e();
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
inline __attribute__((aligned(4))) void gm_f_list_12h90il_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_12h90il F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fbf7s1e();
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
inline __attribute__((aligned(4))) void gm_f_list_fufbgf7(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fufbgf7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_2p7d2kv();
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
inline __attribute__((aligned(4))) void gm_f_list_fufbgf7_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fufbgf7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_2p7d2kv();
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
inline __attribute__((aligned(4))) void gm_f_list_fufbgf7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fufbgf7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_2p7d2kv();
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
inline __attribute__((aligned(4))) void gm_f_list_j8jr9cr_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_j8jr9cr_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8othtri_2();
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
inline __attribute__((aligned(4))) void gm_f_list_jmo8t51(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jmo8t51 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_54qkesi();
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
inline __attribute__((aligned(4))) void gm_f_list_jmo8t51_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jmo8t51 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_54qkesi();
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
inline __attribute__((aligned(4))) void gm_f_list_jmo8t51_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jmo8t51 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_54qkesi();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mark_kpppm1j F;
    void * gm_l0; /* m */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 288) + 40));
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 288) + 48));
    gm_t2lqu8jsj511d t6;
    GM_ST(uint64_t, ((uint8_t *)&t6 + 0), t3);
    GM_ST(uint64_t, ((uint8_t *)&t6 + 8), t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
gm_fprop:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
}
inline __attribute__((aligned(4))) uint32_t gm_f_new_coro_06nq12a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2) {
    struct gm_fr_new_coro_06nq12a F;
    void * gm_l0; /* m */
    uint32_t gm_l2; /* thread */
    GM_STACK_CHECK(&F, 124u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    void * t2 = gm_l0;
    unsigned __int128 n3 = (unsigned __int128)((uint64_t)20ULL);
    if (n3 >= 64) gm_trap_shift((uint64_t)n3, "usize", gm_srcp0l171g2m7ho, 362, 97);
    uint64_t r4 = (uint64_t)((uint64_t)((uint64_t)8ULL) << (int)n3);
    bool o5 = (uint64_t)(r4 >> (int)n3) != ((uint64_t)8ULL);
    if (o5) gm_trap("integer overflow in `<<`", gm_srcp0l171g2m7ho, 362, 97);
    uint64_t t6 = r4;
    gm_t8dl9beiqk70v t7 = GM_LD(gm_t8dl9beiqk70v, ((uint8_t *)&F.l1));
    uint64_t t8 = gm_f_frame_scale_pd2c6kg();
    uint64_t r9; bool o10 = __builtin_mul_overflow(t6, t8, &r9);
    if (o10) gm_trap("integer overflow in `*`", gm_srcp0l171g2m7ho, 362, 96);
    uint64_t t11 = r9;
    uint32_t t12 = gm_l2;
    uint32_t t13 = gm_f_add_coro_k13bkpe((void *)NULL, cx, NULL, t2, &t7, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rluch9r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_rluch9r F;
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
        gm_b16_8 t9 = gm_f_empty_slice_2p7d2kv();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_bslikk9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vpv1j2p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_vpv1j2p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fbf7s1e();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_f62s8ln((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 320), ((uint8_t *)a1), 320);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 320)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vpv1j2p_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_vpv1j2p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fbf7s1e();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_f62s8ln_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 320), ((uint8_t *)a1), 320);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 320)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vpv1j2p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_vpv1j2p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fbf7s1e();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_f62s8ln_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 320), ((uint8_t *)a1), 320);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 320)));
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
inline __attribute__((aligned(4))) void gm_f_put_cont_vgnbja2(void * a0, gm_b16_8 a1, uint32_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_put_cont_vgnbja2 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* dst */
    uint32_t gm_l2; /* fiber */
    uint64_t gm_l3; /* epoch */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    uint32_t t4 = gm_l2;
    uint64_t t5 = (uint64_t)t4;
    gm_f_put_word_tfn443i(t2, t3, ((uint64_t)0ULL), t5);
    void * t6 = gm_l0;
    gm_b16_8 t7 = gm_l1;
    uint64_t t8 = gm_l3;
    gm_f_put_word_tfn443i(t6, t7, ((uint64_t)1ULL), t8);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bslikk9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_bslikk9 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_f62s8ln(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_f62s8ln F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)320ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_f62s8ln_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_f62s8ln F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)320ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_f62s8ln_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_f62s8ln F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)320ULL), ((uint64_t)8ULL));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_release_jn5kqdi F;
    void * gm_l0; /* m */
    gm_t2lqu8jsj511d gm_l1; /* mk */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t2lqu8jsj511d, a1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    GM_ST(uint64_t, ((((uint8_t *)t2) + 288) + 40), t3);
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    GM_ST(uint64_t, ((((uint8_t *)t4) + 288) + 48), t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_same_key_a5oh9pl(gm_csff7attl2ehc5 a0, gm_csff7attl2ehc5 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_same_key_a5oh9pl F;
    gm_tn68el8d14vku gm_l0; /* a */
    gm_tn68el8d14vku gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 62u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_tn68el8d14vku, a0);
    gm_l1 = GM_CONV(gm_tn68el8d14vku, a1);
    uint8_t gm_l2;
    uint64_t t2 = GM_LD(uint64_t, ((uint8_t *)&gm_l0));
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    uint8_t t4 = ((t2 == t3));
    if (t4) {
        uint32_t t5 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 8));
        uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t7 = ((t5 == t6));
        gm_l2 = t7;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t8 = gm_l2;
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_set_stack_floor_f15muof(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_set_stack_floor_f15muof F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* here */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_f_stack_position_cf6599d();
    gm_l2 = t2;
    void * t3 = gm_l0;
    uint64_t t4 = gm_l2;
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l1;
    if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcp0l171g2m7ho, 253, 53);
    uint64_t t7 = (uint64_t)(t6 / ((uint64_t)2ULL));
    uint64_t t8 = (((uint64_t)1048576ULL) < t7 ? ((uint64_t)1048576ULL) : t7);
    uint64_t x11 = t5;
    uint64_t r9 = (uint64_t)(x11 - t8); bool o10 = r9 > x11;
    if (o10) gm_trap("integer overflow in `-`", gm_srcp0l171g2m7ho, 253, 29);
    uint64_t t12 = r9;
    uint64_t x15 = t4;
    uint64_t r13 = (uint64_t)(x15 - t12); bool o14 = r13 > x15;
    if (o14) gm_trap("integer overflow in `-`", gm_srcp0l171g2m7ho, 253, 21);
    uint64_t t16 = r13;
    GM_ST(uint64_t, (((uint8_t *)t3) + 680), t16);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_stack_position_cf6599d(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stack_position_cf6599d F;
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_x_gm_stack_position_9u2kgdb();
    F.ret = t2;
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
inline __attribute__((aligned(4))) void gm_f_truncate_mkrk8uj(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_mkrk8uj F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
inline __attribute__((aligned(4))) void gm_f_vm_sub_uskpr78(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2) {
    struct gm_fr_vm_sub_uskpr78 F;
    void * gm_l0; /* m */
    gm_tbl8il92l97ut gm_l1; /* a */
    void * gm_l2; /* code */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tbl8il92l97ut t3 = gm_l1;
    void * t4 = gm_l2;
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t5) + 24));
    gm_f_vm_run_j1mlbuk((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4, t6);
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
gm_b0_1 gm_dt365sua5c99_0(void *env, gm_node *cx, gm_node *inst, uint32_t a1, gm_b16_8 a2) { return gm_f_transfer_oerg5af(NULL, cx, inst, GM_LD(void *, env), a1, a2); }
__attribute__((aligned(4))) gm_b0_1 gm_f_abort_all_4him68f(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2) {
    struct gm_fr_abort_all_4him68f F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_tn68el8d14vku gm_l2; /* key */
    void * gm_l3; /* w */
    uint32_t gm_l4; /* id */
    void * gm_l5; /* w */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* id */
    void * gm_l10; /* r */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint32_t gm_l13; /* id */
    GM_STACK_CHECK(&F, 868u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l14;
    gm_t9805qtonbsag gm_l15;
    void * gm_l16;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t17 = gm_l0;
                gm_tn68el8d14vku t18 = gm_l2;
                void * t19 = gm_f_with_rec_2eah8tp(t17, GM_CONV(gm_csff7attl2ehc5, t18));
                gm_l14 = t19;
                uint8_t t20 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                if (t20) {
                    void * t21 = GM_LD(void *, ((uint8_t *)&gm_l14));
                    gm_l3 = t21;
                } else {
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
                void * t22 = gm_l3;
                void * t23 = (void *)(((uint8_t *)t22) + 24);
                gm_t9805qtonbsag t24 = gm_f_pop_570g79n(t23);
                gm_l15 = t24;
                uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l15))[4] != 0);
                if (t25) {
                    uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)&gm_l15));
                    gm_l4 = t26;
                } else {
                    goto gm_lb1;
                }
                {
                    void * t27 = gm_l0;
                    gm_tl874t2atnlh3 t28 = gm_l1;
                    gm_tn68el8d14vku t29 = gm_l2;
                    uint32_t t30 = gm_l4;
                    gm_t9hl37efuvhj8 t31;
                    memset(&t31, 0, sizeof t31);
                    GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)3ULL));
                    gm_tv90d8meul1fb t32;
                    gm_f_switch_to_gq9vlt3((void *)&t32, (void *)NULL, cx, NULL, t27, t28, t29, t30, &t31);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t33 = gm_l0;
    gm_tn68el8d14vku t34 = gm_l2;
    void * t35 = gm_f_with_rec_2eah8tp(t33, GM_CONV(gm_csff7attl2ehc5, t34));
    gm_l16 = t35;
    uint8_t t36 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
    if (t36) {
        void * t37 = GM_LD(void *, ((uint8_t *)&gm_l16));
        gm_l5 = t37;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_trqfvmjtt4sij t38;
    gm_f_list_go2qg0b((void *)&t38, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t38;
    void * t39 = gm_l5;
    gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)t39) + 72));
    gm_l7 = t40;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t41 = gm_l8;
            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t43 = (t41 < t42);
            if (!t43) {
                goto gm_lb4;
            }
            {
                void * t44 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t46 = gm_l8;
                {
                    {
                        uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)t44) + (uintptr_t)t46 * 4));
                        gm_l9 = t47;
                        void * t48 = gm_l0;
                        void * t49 = GM_LD(void *, ((((uint8_t *)t48) + 1024) + 8));
                        uint64_t t50 = GM_LD(uint64_t, (((((uint8_t *)t48) + 1024) + 8) + 8));
                        uint32_t t51 = gm_l9;
                        uint64_t t52 = (uint64_t)t51;
                        uint64_t t53 = gm_f_us_cuv01fp(t52);
                        if ((uintptr_t)t53 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t53, t50, gm_srcp0l171g2m7ho, 471, 15);
                        void * t54 = (void *)(((uint8_t *)t49) + (uintptr_t)t53 * 320);
                        gm_l10 = t54;
                        {
                            {
                                void * t55 = gm_l10;
                                uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t55) + 24));
                                if (!t56) {
                                    goto gm_lb10;
                                }
                                void * t57 = gm_l10;
                                uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)t57) + 25));
                                uint8_t t59 = (uint8_t)!t58;
                                if (!t59) {
                                    goto gm_lb10;
                                }
                                void * t60 = (void *)((uint8_t *)&F.l6);
                                uint32_t t61 = gm_l9;
                                gm_b0_1 t62 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                        }
gm_lb9:;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 470, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t63 = gm_l8;
            uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t64;
        }
    }
gm_lb4:;
    gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    gm_l11 = t65;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t66 = gm_l12;
            uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t68 = (t66 < t67);
            if (!t68) {
                goto gm_lb11;
            }
            {
                void * t69 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t71 = gm_l12;
                {
                    {
                        uint32_t t72 = GM_LD(uint32_t, (((uint8_t *)t69) + (uintptr_t)t71 * 4));
                        gm_l13 = t72;
                        {
                            void * t73 = gm_l0;
                            gm_tl874t2atnlh3 t74 = gm_l1;
                            gm_tn68el8d14vku t75 = gm_l2;
                            uint32_t t76 = gm_l13;
                            gm_t9hl37efuvhj8 t77;
                            memset(&t77, 0, sizeof t77);
                            GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)3ULL));
                            gm_tv90d8meul1fb t78;
                            gm_f_switch_to_gq9vlt3((void *)&t78, (void *)NULL, cx, NULL, t73, t74, t75, t76, &t77);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 474, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t79 = gm_l12;
            uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t80;
        }
    }
gm_lb11:;
    void * t81 = (void *)((uint8_t *)&F.l6);
    gm_f_deinit_padgogk(t81);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_aborted_ua52qs6(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_aborted_ua52qs6 F;
    GM_STACK_CHECK(&F, 212u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sba0bp6ej30io));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    gm_trqfvmjtt4sij t4;
    gm_f_list_j8jr9cr_2((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tjlb5c7t2i6os t5;
    memset(&t5, 0, sizeof t5);
    gm_tao5k8kpojnbb t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 28, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t2);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 16), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t6 + 32), t4);
    GM_ST(gm_tjlb5c7t2i6os, ((uint8_t *)&t6 + 72), t5);
    void * t7 = gm_f_new_jd11mvt((void *)NULL, cx, NULL, &t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k31gq95hnt3)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t76123gfet73g *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t76123gfet73g *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t76123gfet73g *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t76123gfet73g *)gm_out) + 16, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t76123gfet73g *)gm_out) + 0), ((uint8_t)4ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t76123gfet73g *)gm_out) + 8), t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_add_coro_k13bkpe(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, uint32_t a3) {
    struct gm_fr_add_coro_k13bkpe F;
    void * gm_l0; /* m */
    uint64_t gm_l2; /* want */
    uint32_t gm_l3; /* thread */
    gm_b16_8 gm_l4; /* host */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    uint32_t gm_l8; /* id */
    void * gm_l9; /* arg */
    GM_STACK_CHECK(&F, 1068u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_th2lqbo77pvsc gm_l10;
    gm_b16_8 t7 = gm_f_empty_slice_ijtp9lo();
    gm_l4 = t7;
    gm_l6 = ((uint64_t)0ULL);
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, (((((uint8_t *)t8) + 1024) + 160) + 8));
    gm_l5 = t9;
    {
        for (;;) {
            uint64_t t10 = gm_l6;
            uint64_t t11 = gm_l5;
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t13 = gm_l6;
                        gm_l7 = t13;
                        void * t14 = gm_l0;
                        void * t15 = GM_LD(void *, ((((uint8_t *)t14) + 1024) + 160));
                        uint64_t t16 = GM_LD(uint64_t, (((((uint8_t *)t14) + 1024) + 160) + 8));
                        uint64_t t17 = gm_l7;
                        if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_srcp0l171g2m7ho, 368, 12);
                        uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t15) + (uintptr_t)t17 * 16) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = (t18 >= t19);
                        if (t20) {
                            void * t21 = gm_l0;
                            void * t22 = (void *)((((uint8_t *)t21) + 1024) + 160);
                            uint64_t t23 = gm_l7;
                            gm_b16_8 t24 = gm_f_swap_remove_vmt3jr9(t22, t23);
                            gm_l4 = t24;
                            goto gm_lb1;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 367, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l6;
            uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t26;
        }
    }
gm_lb1:;
    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint8_t t28 = ((t27 == ((uint64_t)0ULL)));
    if (t28) {
        uint64_t t29 = gm_l2;
        gm_f_host_stack_gpfprtr((void *)&gm_l10, t29);
        uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
        if (!t30) gm_trap("unwrap of null", gm_srcp0l171g2m7ho, 373, 31);
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
        gm_l4 = t31;
    }
    void * t32 = gm_l0;
    uint64_t t33 = GM_LD(uint64_t, (((((uint8_t *)t32) + 1024) + 8) + 8));
    if (!((uint64_t)(t33) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcp0l171g2m7ho, 374, 11);
    uint32_t t34 = (uint32_t)t33;
    gm_l8 = t34;
    {
        void * t35 = gm_l0;
        uint32_t t36 = gm_l8;
        gm_tbl8il92l97ut t37;
        GM_ST(uint32_t, (uint8_t *)&t37 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t37 + 0), t35);
        GM_ST(uint32_t, ((uint8_t *)&t37 + 8), t36);
        void * t38 = gm_f_new_mbrm063((void *)NULL, cx, NULL, t37, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kibr35ilp54)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t38;
    }
    {
        void * t39 = gm_l0;
        void * t40 = (void *)((((uint8_t *)t39) + 1024) + 8);
        gm_th2lqbo77pvsc t41;
        memset(&t41, 0, sizeof t41);
        void * t42 = gm_l9;
        void * t43 = t42;
        gm_b16_8 t44 = gm_l4;
        gm_tbn7ncobn33o2 t45;
        memset(&t45, 0, sizeof t45);
        gm_tn68el8d14vku t46;
        GM_ST(uint32_t, (uint8_t *)&t46 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t46 + 0), ((uint64_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t46 + 8), ((uint32_t)0ULL));
        gm_t8dl9beiqk70v t47 = GM_LD(gm_t8dl9beiqk70v, ((uint8_t *)a1));
        gm_ti21gmc3edt0a t48;
        GM_ST(uint8_t, (uint8_t *)&t48 + 65, 0);
        GM_ST(uint16_t, (uint8_t *)&t48 + 66, 0);
        GM_ST(uint32_t, (uint8_t *)&t48 + 68, 0);
        GM_ST(gm_t8dl9beiqk70v, ((uint8_t *)&t48), t47);
        ((uint8_t *)&t48)[64] = 1;
        uint64_t t49 = (uint64_t)~((uint64_t)0ULL);
        uint32_t t50 = gm_l3;
        gm_tl2g3fsjpi9op t51;
        GM_ST(uint8_t, (uint8_t *)&t51 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t51 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t51 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t51 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)0ULL));
        gm_t21ecqb9qn9j9 t52;
        GM_ST(uint16_t, (uint8_t *)&t52 + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&t52 + 28, 0);
        GM_ST(uint32_t, (uint8_t *)&t52 + 316, 0);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t52 + 0), t41);
        GM_ST(uint8_t, ((uint8_t *)&t52 + 24), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t52 + 25), ((uint8_t)0));
        GM_ST(void *, ((uint8_t *)&t52 + 32), t43);
        GM_ST(gm_b16_8, ((uint8_t *)&t52 + 40), t44);
        GM_ST(gm_tbn7ncobn33o2, ((uint8_t *)&t52 + 56), t45);
        GM_ST(gm_tn68el8d14vku, ((uint8_t *)&t52 + 184), t46);
        GM_ST(uint64_t, ((uint8_t *)&t52 + 200), ((uint64_t)1ULL));
        GM_ST(gm_tl2g3fsjpi9op, ((uint8_t *)&t52 + 208), t51);
        GM_ST(gm_ti21gmc3edt0a, ((uint8_t *)&t52 + 232), t48);
        GM_ST(uint64_t, ((uint8_t *)&t52 + 304), t49);
        GM_ST(uint32_t, ((uint8_t *)&t52 + 312), t50);
        gm_b0_1 t53 = gm_f_push_vpv1j2p((void *)NULL, cx, NULL, t40, &t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t54 = gm_l8;
    F.ret = t54;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_cancel_fiber_n4k6buo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2, uint32_t a3) {
    struct gm_fr_cancel_fiber_n4k6buo F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_tn68el8d14vku gm_l2; /* key */
    uint32_t gm_l3; /* id */
    gm_t76123gfet73g gm_l5; /* f */
    void * gm_l6; /* t */
    GM_STACK_CHECK(&F, 704u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tcfa6l7reoosn gm_l8;
    gm_tv90d8meul1fb gm_l9;
    gm_t9hl37efuvhj8 gm_l10;
    {
        void * t9 = gm_l0;
        gm_tl874t2atnlh3 t10 = gm_l1;
        gm_tn68el8d14vku t11 = gm_l2;
        uint32_t t12 = gm_l3;
        gm_t9hl37efuvhj8 t13;
        memset(&t13, 0, sizeof t13);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)2ULL));
        gm_f_switch_to_gq9vlt3((void *)&gm_l9, (void *)NULL, cx, NULL, t9, t10, t11, t12, &t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t14) {
    } else {
        gm_t76123gfet73g t15 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l9) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l10), (((uint8_t *)&gm_l9) + 8), 56);
    }
    {
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)0ULL));
            if (!t17) {
                goto gm_lb2;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l8 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l8 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
            ((uint8_t *)&gm_l8)[0] = 0;
            GM_ST(gm_b0_1, ((uint8_t *)&gm_l8 + 8), GM_ZERO(gm_b0_1));
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)5ULL));
            if (!t19) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l10) + 8), 40);
            }
            {
                void * t20 = gm_l0;
                void * t21 = GM_LD(void *, ((((uint8_t *)t20) + 1024) + 8));
                uint64_t t22 = GM_LD(uint64_t, (((((uint8_t *)t20) + 1024) + 8) + 8));
                uint32_t t23 = GM_LD(uint32_t, ((uint8_t *)&F.l4));
                if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcp0l171g2m7ho, 484, 13);
                gm_tl2g3fsjpi9op t24;
                GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t24 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t24 + 16, 0);
                GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)2ULL));
                GM_ST(gm_tl2g3fsjpi9op, ((((uint8_t *)t21) + (uintptr_t)t23 * 320) + 208), t24);
            }
            uint8_t t25 = (uint8_t)(((((uint8_t *)&F.l4) + 8))[24] != 0);
            if (t25) {
                memmove(((uint8_t *)&gm_l5), (((uint8_t *)&F.l4) + 8), 24);
            } else {
                void * t26 = gm_l0;
                gm_tl874t2atnlh3 t27 = gm_l1;
                gm_b16_8 t28;
                GM_ST(void *, (uint8_t *)&t28, (void *)(gm_s7m5v91ik4pn5));
                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(51));
                gm_t76123gfet73g t29;
                gm_f_trap_qh84l9d((void *)&t29, (void *)NULL, cx, NULL, t26, t27, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t29);
                goto gm_fdone;
            }
            {
                gm_t76123gfet73g t30 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&gm_l5));
                uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&t30) + 0));
                uint8_t t32 = (uint8_t)((t31 == ((uint8_t)6ULL)));
                gm_t76123gfet73g t33;
                GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t33 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t33 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t33 + 16, 0);
                GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)6ULL));
                if (t32) {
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
                {
                    uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                    uint8_t t35 = (uint8_t)(t34 == ((uint8_t)4ULL));
                    if (!t35) {
                        goto gm_lb5;
                    }
                    void * t36 = GM_LD(void *, (((uint8_t *)&gm_l5) + 8));
                    gm_l6 = t36;
                    {
                        void * t37 = gm_l6;
                        gm_tn68el8d14vku t38 = gm_l2;
                        void * t39 = gm_l6;
                        uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t39) + 32) + 8));
                        gm_t8bj1pf5g7mv1 t41;
                        GM_ST(gm_tn68el8d14vku, ((uint8_t *)&t41 + 0), t38);
                        GM_ST(uint64_t, ((uint8_t *)&t41 + 16), t40);
                        gm_tjlb5c7t2i6os t42;
                        GM_ST(uint8_t, (uint8_t *)&t42 + 25, 0);
                        GM_ST(uint16_t, (uint8_t *)&t42 + 26, 0);
                        GM_ST(uint32_t, (uint8_t *)&t42 + 28, 0);
                        GM_ST(gm_t8bj1pf5g7mv1, ((uint8_t *)&t42), t41);
                        ((uint8_t *)&t42)[24] = 1;
                        GM_ST(gm_tjlb5c7t2i6os, (((uint8_t *)t37) + 72), t42);
                    }
                    goto gm_lb4;
                }
gm_lb5:;
            }
gm_lb4:;
            {
                gm_t76123gfet73g t43 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&gm_l5));
                GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                ((uint8_t *)&gm_l8)[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l8 + 8), t43);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)4ULL));
            if (!t45) {
                goto gm_lb6;
            }
            {
                memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l10) + 8), 48);
            }
            {
                void * t46 = gm_l0;
                gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l7) + 32));
                gm_b16_8 t48;
                GM_ST(void *, (uint8_t *)&t48, (void *)(gm_s0e9nt7u0mvf9));
                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(65));
                gm_t76123gfet73g t49;
                gm_f_trap_qh84l9d((void *)&t49, (void *)NULL, cx, NULL, t46, t47, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                ((uint8_t *)&gm_l8)[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l8 + 8), t49);
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l8 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l8 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l8 + 24, 0);
            ((uint8_t *)&gm_l8)[0] = 0;
            GM_ST(gm_b0_1, ((uint8_t *)&gm_l8 + 8), GM_ZERO(gm_b0_1));
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 481, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l8), 32);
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
inline __attribute__((aligned(4))) void gm_f_check_stack_eei454t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_check_stack_eei454t F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* stack */
    uint64_t gm_l3; /* len */
    GM_STACK_CHECK(&F, 227u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t2lqu8jsj511d gm_l4;
    void * t4 = gm_l0;
    gm_b16_8 t5 = gm_l2;
    gm_t2lqu8jsj511d t6 = gm_f_slice_parts_1se5hu4(t4, t5);
    gm_l4 = t6;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            uint8_t t9 = gm_f_fast_23em7sv(t8);
            uint8_t t10 = (uint8_t)!t9;
            if (!t10) {
                goto gm_lb2;
            }
            uint64_t t11 = gm_l3;
            uint8_t t12 = (t11 < ((uint64_t)16384ULL));
            if (!t12) {
                goto gm_lb2;
            }
            {
                void * t13 = gm_l0;
                gm_tl874t2atnlh3 t14 = gm_l1;
                uint64_t t15 = gm_l3;
                gm_t2lqu8jsj511d t16;
                GM_ST(uint64_t, ((uint8_t *)&t16 + 0), ((uint64_t)16384ULL));
                GM_ST(uint64_t, ((uint8_t *)&t16 + 8), t15);
                gm_b16_8 t17 = gm_f_format_40t0ers((void *)NULL, cx, NULL, t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
                gm_t76123gfet73g t19;
                gm_f_trap_qh84l9d((void *)&t19, (void *)NULL, cx, NULL, t13, t14, t18);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t19);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_complete_ok_ufvdohe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2) {
    struct gm_fr_complete_ok_ufvdohe F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_tn68el8d14vku gm_l2; /* key */
    uint64_t gm_l3; /* n */
    gm_b16_8 gm_l4; /* s */
    GM_STACK_CHECK(&F, 432u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l5;
    void * gm_l6;
    gm_b16_8 gm_l7;
    void * t2 = gm_l0;
    gm_tn68el8d14vku t3 = gm_l2;
    void * t4 = gm_f_with_rec_2eah8tp(t2, GM_CONV(gm_csff7attl2ehc5, t3));
    gm_l6 = t4;
    uint8_t t5 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, ((uint8_t *)&gm_l6));
        gm_l5 = t6;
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
    void * t7 = gm_l5;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 24) + 8));
    gm_l3 = t8;
    uint64_t t9 = gm_l3;
    uint8_t t10 = (t9 > ((uint64_t)0ULL));
    if (t10) {
        void * t11 = gm_l0;
        gm_tl874t2atnlh3 t12 = gm_l1;
        gm_tn68el8d14vku t13 = gm_l2;
        gm_b0_1 t14 = gm_f_abort_all_4him68f((void *)NULL, cx, NULL, t11, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t15 = gm_l3;
        uint8_t t16 = ((t15 == ((uint64_t)1ULL)));
        if (t16) {
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(0));
            gm_l4 = t17;
        } else {
            gm_b16_8 t18;
            GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s03pmf867dcsr));
            GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(1));
            gm_l4 = t18;
        }
        {
            void * t19 = gm_l0;
            gm_tl874t2atnlh3 t20 = gm_l1;
            uint64_t t21 = gm_l3;
            gm_b16_8 t22 = gm_l4;
            uint64_t t23 = gm_l3;
            uint8_t t24 = ((t23 == ((uint64_t)1ULL)));
            if (t24) {
                gm_b16_8 t25;
                GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sgpdmvc9s0d2p));
                GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(2));
                gm_l7 = t25;
            } else {
                gm_b16_8 t26;
                GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sdko2shp3619i));
                GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(3));
                gm_l7 = t26;
            }
            gm_b16_8 t27 = gm_l7;
            gm_t7neromnu8t62 t28;
            GM_ST(uint64_t, ((uint8_t *)&t28 + 0), t21);
            GM_ST(gm_b16_8, ((uint8_t *)&t28 + 8), t22);
            GM_ST(gm_b16_8, ((uint8_t *)&t28 + 24), t27);
            gm_b16_8 t29 = gm_f_format_ialr6ut((void *)NULL, cx, NULL, &t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
            gm_t76123gfet73g t31;
            gm_f_trap_qh84l9d((void *)&t31, (void *)NULL, cx, NULL, t19, t20, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t31);
            goto gm_fdone;
        }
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
inline __attribute__((aligned(4))) void gm_f_complete_u18qm88(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2, const void * a3, uint8_t a4) {
    struct gm_fr_complete_u18qm88 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_tn68el8d14vku gm_l2; /* key */
    gm_t76123gfet73g gm_l3; /* f */
    uint8_t gm_l4; /* crossing */
    void * gm_l5; /* w */
    uint32_t gm_l6; /* id */
    gm_t76123gfet73g gm_l7; /* g */
    GM_STACK_CHECK(&F, 524u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = a4;
    uint8_t gm_l8;
    void * gm_l9;
    gm_t9805qtonbsag gm_l10;
    gm_tcfa6l7reoosn gm_l11;
    gm_tcfa6l7reoosn gm_l12;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)a3) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)4ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_l8 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)a3) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)3ULL));
            if (!t12) {
                goto gm_lb3;
            }
            gm_l8 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l8 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 439, 8);
    }
gm_lb1:;
    uint8_t t13 = gm_l8;
    if (t13) {
        void * t14 = gm_l0;
        gm_tl874t2atnlh3 t15 = gm_l1;
        gm_tn68el8d14vku t16 = gm_l2;
        gm_b0_1 t17 = gm_f_abort_all_4him68f((void *)NULL, cx, NULL, t14, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            gm_t76123gfet73g t18 = GM_LD(gm_t76123gfet73g, ((uint8_t *)a3));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t18);
            goto gm_fdone;
        }
    }
    uint8_t t19 = gm_l4;
    if (t19) {
        {
            for (;;) {
                if (!((uint8_t)1)) {
                    goto gm_lb5;
                }
                {
                    void * t20 = gm_l0;
                    gm_tn68el8d14vku t21 = gm_l2;
                    void * t22 = gm_f_with_rec_2eah8tp(t20, GM_CONV(gm_csff7attl2ehc5, t21));
                    gm_l9 = t22;
                    uint8_t t23 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l9)) != 0);
                    if (t23) {
                        void * t24 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        gm_l5 = t24;
                    } else {
                        goto gm_lb5;
                    }
                    void * t25 = gm_l5;
                    void * t26 = (void *)(((uint8_t *)t25) + 24);
                    gm_t9805qtonbsag t27 = gm_f_pop_570g79n(t26);
                    gm_l10 = t27;
                    uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
                    if (t28) {
                        uint32_t t29 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                        gm_l6 = t29;
                    } else {
                        goto gm_lb5;
                    }
                    void * t30 = gm_l0;
                    gm_tl874t2atnlh3 t31 = gm_l1;
                    gm_tn68el8d14vku t32 = gm_l2;
                    uint32_t t33 = gm_l6;
                    gm_f_cancel_fiber_n4k6buo((void *)&gm_l11, (void *)NULL, cx, NULL, t30, t31, t32, t33);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t34 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
                    if (t34) {
                    } else {
                        {
                            memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l11) + 8), 24);
                        }
                        void * t35 = gm_l0;
                        gm_tl874t2atnlh3 t36 = gm_l1;
                        gm_tn68el8d14vku t37 = gm_l2;
                        gm_b0_1 t38 = gm_f_abort_all_4him68f((void *)NULL, cx, NULL, t35, t36, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            gm_t76123gfet73g t39 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&gm_l7));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t39);
                            goto gm_fdone;
                        }
                    }
                }
gm_lb7:;
            }
        }
gm_lb5:;
        {
            gm_t76123gfet73g t40 = GM_LD(gm_t76123gfet73g, ((uint8_t *)a3));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t40);
            goto gm_fdone;
        }
    }
    {
        void * t41 = gm_l0;
        gm_tl874t2atnlh3 t42 = gm_l1;
        gm_tn68el8d14vku t43 = gm_l2;
        gm_f_complete_ok_ufvdohe((void *)&gm_l12, (void *)NULL, cx, NULL, t41, t42, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t44 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t44) {
    } else {
        gm_t76123gfet73g t45 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l12) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t45);
        goto gm_fdone;
    }
    {
        gm_t76123gfet73g t46 = GM_LD(gm_t76123gfet73g, ((uint8_t *)a3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t46);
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
__attribute__((aligned(4))) void gm_f_consume_u5eqint(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_consume_u5eqint F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* fr */
    gm_b16_8 gm_l3; /* k */
    uint64_t gm_l4; /* id */
    uint64_t gm_l5; /* epoch */
    gm_tbl8il92l97ut gm_l6; /* inst */
    gm_tn68el8d14vku gm_l7; /* clause_with */
    void * gm_l8; /* rec */
    gm_tn68el8d14vku gm_l9; /* w */
    void * gm_l10; /* wr */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    GM_STACK_CHECK(&F, 1152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l14;
    gm_tmr8tdh5g7uj6 gm_l15;
    void * gm_l16;
    void * t13 = gm_l0;
    gm_b16_8 t14 = gm_l3;
    uint64_t t15 = gm_f_word_o2rcrhs(t13, t14, ((uint64_t)0ULL));
    gm_l4 = t15;
    void * t16 = gm_l0;
    gm_b16_8 t17 = gm_l3;
    uint64_t t18 = gm_f_word_o2rcrhs(t16, t17, ((uint64_t)1ULL));
    gm_l5 = t18;
    void * t19 = gm_l2;
    uint8_t t20 = (uint8_t)(((((uint8_t *)t19) + 176))[16] != 0);
    if (t20) {
        gm_tbl8il92l97ut t21 = GM_LD(gm_tbl8il92l97ut, (((uint8_t *)t19) + 176));
        gm_l6 = t21;
    } else {
        void * t22 = gm_l0;
        gm_tl874t2atnlh3 t23 = gm_l1;
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sp7r202318t40));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(56));
        gm_t76123gfet73g t25;
        gm_f_trap_qh84l9d((void *)&t25, (void *)NULL, cx, NULL, t22, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 8), t25);
        goto gm_fdone;
    }
    void * t26 = GM_LD(void *, ((uint8_t *)&gm_l6));
    uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)t26));
    uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
    gm_tn68el8d14vku t29;
    GM_ST(uint32_t, (uint8_t *)&t29 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t29 + 0), t27);
    GM_ST(uint32_t, ((uint8_t *)&t29 + 8), t28);
    gm_l7 = t29;
    uint64_t t30 = gm_l4;
    uint8_t t31 = ((t30 == ((uint64_t)0ULL)));
    if (t31) {
        gm_l14 = ((uint8_t)1);
    } else {
        uint64_t t32 = gm_l4;
        void * t33 = gm_l0;
        uint64_t t34 = GM_LD(uint64_t, (((((uint8_t *)t33) + 1024) + 8) + 8));
        uint64_t t35 = (uint64_t)t34;
        uint8_t t36 = (t32 >= t35);
        gm_l14 = t36;
    }
    uint8_t t37 = gm_l14;
    if (t37) {
        void * t38 = gm_l0;
        gm_tl874t2atnlh3 t39 = gm_l1;
        gm_b16_8 t40;
        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_srmistf0k19ab));
        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(71));
        gm_t76123gfet73g t41;
        gm_f_trap_qh84l9d((void *)&t41, (void *)NULL, cx, NULL, t38, t39, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 8), t41);
        goto gm_fdone;
    }
    void * t42 = gm_l0;
    void * t43 = GM_LD(void *, ((((uint8_t *)t42) + 1024) + 8));
    uint64_t t44 = GM_LD(uint64_t, (((((uint8_t *)t42) + 1024) + 8) + 8));
    uint64_t t45 = gm_l4;
    uint64_t t46 = gm_f_us_cuv01fp(t45);
    if ((uintptr_t)t46 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t46, t44, gm_srcp0l171g2m7ho, 540, 13);
    void * t47 = (void *)(((uint8_t *)t43) + (uintptr_t)t46 * 320);
    gm_l8 = t47;
    {
        {
            void * t48 = gm_l8;
            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)t48) + 25));
            if (!t49) {
                goto gm_lb2;
            }
            {
                void * t50 = gm_l8;
                gm_tl2g3fsjpi9op t51 = GM_LD(gm_tl2g3fsjpi9op, (((uint8_t *)t50) + 208));
                uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&t51) + 0));
                uint8_t t53 = (uint8_t)((t52 == ((uint8_t)2ULL)));
                if (!t53) {
                    goto gm_lb2;
                }
            }
            {
                void * t54 = gm_l0;
                gm_tl874t2atnlh3 t55 = gm_l1;
                gm_b16_8 t56;
                GM_ST(void *, (uint8_t *)&t56, (void *)(gm_srmistf0k19ab));
                GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(71));
                gm_t76123gfet73g t57;
                gm_f_trap_qh84l9d((void *)&t57, (void *)NULL, cx, NULL, t54, t55, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 8), t57);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t58 = gm_l8;
            uint8_t t59 = GM_LD(uint8_t, ((((uint8_t *)t58) + 208) + 0));
            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)1ULL));
            if (!t60) {
                goto gm_lb4;
            }
            gm_tn68el8d14vku t61 = GM_LD(gm_tn68el8d14vku, ((((uint8_t *)t58) + 208) + 8));
            gm_l9 = t61;
            void * t62 = gm_l8;
            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)t62) + 200));
            uint64_t t64 = gm_l5;
            uint8_t t65 = (!(t63 == t64));
            if (t65) {
                void * t66 = gm_l0;
                gm_tl874t2atnlh3 t67 = gm_l1;
                gm_b16_8 t68;
                GM_ST(void *, (uint8_t *)&t68, (void *)(gm_s6t0sieqs3tpi));
                GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(47));
                gm_t76123gfet73g t69;
                gm_f_trap_qh84l9d((void *)&t69, (void *)NULL, cx, NULL, t66, t67, t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 8), t69);
                goto gm_fdone;
            }
            gm_tn68el8d14vku t70 = gm_l9;
            gm_tn68el8d14vku t71 = gm_l7;
            uint8_t t72 = gm_f_same_key_a5oh9pl(GM_CONV(gm_csff7attl2ehc5, t70), GM_CONV(gm_csff7attl2ehc5, t71));
            uint8_t t73 = (uint8_t)!t72;
            if (t73) {
                void * t74 = gm_l0;
                gm_tl874t2atnlh3 t75 = gm_l1;
                gm_b16_8 t76;
                GM_ST(void *, (uint8_t *)&t76, (void *)(gm_smovtms5ssgir));
                GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(87));
                gm_t76123gfet73g t77;
                gm_f_trap_qh84l9d((void *)&t77, (void *)NULL, cx, NULL, t74, t75, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 8), t77);
                goto gm_fdone;
            }
            {
                {
                    void * t78 = gm_l0;
                    gm_tn68el8d14vku t79 = gm_l9;
                    void * t80 = gm_f_with_rec_2eah8tp(t78, GM_CONV(gm_csff7attl2ehc5, t79));
                    gm_l16 = t80;
                    uint8_t t81 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
                    if (!t81) {
                        goto gm_lb6;
                    }
                    void * t82 = GM_LD(void *, ((uint8_t *)&gm_l16));
                    gm_l10 = t82;
                    gm_l12 = ((uint64_t)0ULL);
                    void * t83 = gm_l10;
                    uint64_t t84 = GM_LD(uint64_t, ((((uint8_t *)t83) + 24) + 8));
                    gm_l11 = t84;
                    {
                        for (;;) {
                            uint64_t t85 = gm_l12;
                            uint64_t t86 = gm_l11;
                            uint8_t t87 = (t85 < t86);
                            if (!t87) {
                                goto gm_lb7;
                            }
                            {
                                {
                                    {
                                        uint64_t t88 = gm_l12;
                                        gm_l13 = t88;
                                        void * t89 = gm_l10;
                                        void * t90 = GM_LD(void *, (((uint8_t *)t89) + 24));
                                        uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)t89) + 24) + 8));
                                        uint64_t t92 = gm_l13;
                                        if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srcp0l171g2m7ho, 547, 16);
                                        uint32_t t93 = GM_LD(uint32_t, (((uint8_t *)t90) + (uintptr_t)t92 * 4));
                                        uint64_t t94 = gm_l4;
                                        if (!((uint64_t)(t94) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcp0l171g2m7ho, 547, 35);
                                        uint32_t t95 = (uint32_t)t94;
                                        uint8_t t96 = ((t93 == t95));
                                        if (t96) {
                                            void * t97 = gm_l10;
                                            void * t98 = (void *)(((uint8_t *)t97) + 24);
                                            uint64_t t99 = gm_l13;
                                            uint32_t t100 = gm_f_remove_10muhi8(t98, t99);
                                            goto gm_lb7;
                                        }
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 546, 9);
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
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
            {
                void * t103 = gm_l8;
                gm_tl2g3fsjpi9op t104;
                GM_ST(uint8_t, (uint8_t *)&t104 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t104 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t104 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t104 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t104 + 16, 0);
                GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tl2g3fsjpi9op, (((uint8_t *)t103) + 208), t104);
            }
            {
                uint64_t t105 = gm_l4;
                if (!((uint64_t)(t105) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcp0l171g2m7ho, 554, 13);
                uint32_t t106 = (uint32_t)t105;
                gm_tn68el8d14vku t107 = gm_l9;
                gm_t4qfihdig0mro t108;
                GM_ST(uint32_t, (uint8_t *)&t108 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t108 + 0), t106);
                GM_ST(gm_tn68el8d14vku, ((uint8_t *)&t108 + 8), t107);
                GM_ST(uint8_t, (uint8_t *)&gm_l15 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l15 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l15 + 4, 0);
                ((uint8_t *)&gm_l15)[0] = 0;
                GM_ST(gm_t4qfihdig0mro, ((uint8_t *)&gm_l15 + 8), t108);
            }
            goto gm_lb3;
        }
gm_lb4:;
        {
            void * t109 = gm_l0;
            gm_tl874t2atnlh3 t110 = gm_l1;
            gm_b16_8 t111;
            GM_ST(void *, (uint8_t *)&t111, (void *)(gm_s6t0sieqs3tpi));
            GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(47));
            gm_t76123gfet73g t112;
            gm_f_trap_qh84l9d((void *)&t112, (void *)NULL, cx, NULL, t109, t110, t111);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tmr8tdh5g7uj6 *)gm_out) + 8), t112);
            goto gm_fdone;
        }
        gm_l15 = GM_ZERO(gm_tmr8tdh5g7uj6);
    }
gm_lb3:;
    memmove(gm_out, ((uint8_t *)&gm_l15), 32);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_coro_entry_62llbbf(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_coro_main_hqntcv4(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_coro_main_hqntcv4 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* id */
    void * gm_l2; /* rec */
    gm_t07lf02ct4q61 gm_l5; /* flow */
    gm_b16_8 gm_l6; /* v */
    void * gm_l8; /* fr */
    uint32_t gm_l9; /* cx */
    void * gm_l10; /* code */
    gm_tpmdr2hmdhsqr gm_l12; /* args */
    gm_tcfa6l7reoosn gm_l14; /* r */
    gm_t76123gfet73g gm_l15; /* f */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_b16_8 gm_l18; /* c */
    void * gm_l19; /* driver */
    GM_STACK_CHECK(&F, 1532u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l20;
    void * gm_l21;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((((uint8_t *)t20) + 1024) + 8));
    uint64_t t22 = GM_LD(uint64_t, (((((uint8_t *)t20) + 1024) + 8) + 8));
    uint32_t t23 = gm_l1;
    uint64_t t24 = (uint64_t)t23;
    uint64_t t25 = gm_f_us_cuv01fp(t24);
    if ((uintptr_t)t25 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t25, t22, gm_srcp0l171g2m7ho, 265, 13);
    void * t26 = (void *)(((uint8_t *)t21) + (uintptr_t)t25 * 320);
    gm_l2 = t26;
    void * t27 = gm_l0;
    void * t28 = gm_l2;
    uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t28) + 40) + 8));
    gm_f_set_stack_floor_f15muof(t27, t29);
    {
        void * t30 = gm_l0;
        gm_trqfvmjtt4sij t31;
        gm_f_list_fufbgf7((void *)&t31, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t16gj5so0pj6j t32;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t32 + 0), t31);
        GM_ST(uint64_t, ((uint8_t *)&t32 + 40), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t32 + 48), ((uint64_t)0ULL));
        GM_ST(gm_t16gj5so0pj6j, (((uint8_t *)t30) + 288), t32);
    }
    {
        void * t33 = gm_l0;
        void * t34 = (void *)(((uint8_t *)t33) + 288);
        gm_b16_8 t35 = gm_f_make_fill_jpvm0kc((void *)NULL, cx, NULL, ((uint64_t)65536ULL), ((uint8_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kjnp2i2crqo)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t36 = gm_f_push_rluch9r((void *)NULL, cx, NULL, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t37 = gm_l0;
        gm_trqfvmjtt4sij t38;
        gm_f_list_fufbgf7((void *)&t38, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t37) + 440), t38);
    }
    void * t39 = gm_l0;
    GM_ST(uint32_t, (((uint8_t *)t39) + 672), ((uint32_t)0ULL));
    void * t40 = gm_l0;
    void * t41 = gm_l2;
    uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)t41) + 304));
    GM_ST(uint64_t, (((uint8_t *)t40) + 1224), t42);
    {
        void * t43 = gm_l0;
        memmove(((uint8_t *)&F.l3), ((((uint8_t *)t43) + 1024) + 88), 56);
    }
    {
        void * t44 = gm_l0;
        gm_t9hl37efuvhj8 t45;
        memset(&t45, 0, sizeof t45);
        GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t9hl37efuvhj8, ((((uint8_t *)t44) + 1024) + 88), t45);
    }
    {
        {
            {
                void * t46 = gm_l2;
                uint8_t t47 = (uint8_t)(((((uint8_t *)t46) + 232))[64] != 0);
                if (!t47) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l4), (((uint8_t *)t46) + 232), 64);
            }
            {
                {
                    uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                    uint8_t t49 = (uint8_t)(t48 == ((uint8_t)2ULL));
                    if (!t49) {
                        goto gm_lb4;
                    }
                    gm_l20 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l20 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 274, 31);
            }
gm_lb3:;
            uint8_t t50 = gm_l20;
            if (!t50) {
                goto gm_lb2;
            }
            {
                gm_b16_8 t51 = gm_f_empty_slice_ijtp9lo();
                memset(&F.l3, 0, sizeof F.l3);
                GM_ST(uint8_t, ((uint8_t *)&F.l3 + 0), ((uint8_t)1ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&F.l3 + 8), t51);
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        memset(&gm_l5, 0, sizeof gm_l5);
    }
    {
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)1ULL));
            if (!t53) {
                goto gm_lb7;
            }
            gm_b16_8 t54 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 8));
            gm_l6 = t54;
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t56 = (t55 > ((uint64_t)0ULL));
            if (t56) {
                gm_b16_8 t57 = gm_l6;
                gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
                gm_b0_1 t59 = gm_f_free_rkuh2rm((void *)NULL, cx, NULL, t58, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k1gpm544osk)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t60 = gm_l2;
            uint8_t t61 = (uint8_t)(((((uint8_t *)t60) + 232))[64] != 0);
            if (t61) {
                memmove(((uint8_t *)&F.l7), (((uint8_t *)t60) + 232), 64);
            } else {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                void * t62 = gm_l2;
                gm_ti21gmc3edt0a t63;
                memset(&t63, 0, sizeof t63);
                GM_ST(gm_ti21gmc3edt0a, (((uint8_t *)t62) + 232), t63);
            }
            {
                {
                    uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                    uint8_t t65 = (uint8_t)(t64 == ((uint8_t)0ULL));
                    if (!t65) {
                        goto gm_lb9;
                    }
                    void * t66 = GM_LD(void *, (((uint8_t *)&F.l7) + 8));
                    gm_l8 = t66;
                    uint32_t t67 = GM_LD(uint32_t, ((((uint8_t *)&F.l7) + 8) + 8));
                    gm_l9 = t67;
                    void * t68 = GM_LD(void *, ((((uint8_t *)&F.l7) + 8) + 16));
                    gm_l10 = t68;
                    void * t69 = gm_l0;
                    void * t70 = gm_l8;
                    uint32_t t71 = gm_l9;
                    gm_tbl8il92l97ut t72;
                    GM_ST(uint32_t, (uint8_t *)&t72 + 12, 0);
                    GM_ST(void *, ((uint8_t *)&t72 + 0), t70);
                    GM_ST(uint32_t, ((uint8_t *)&t72 + 8), t71);
                    void * t73 = gm_l10;
                    gm_f_vm_sub_uskpr78((void *)&gm_l14, (void *)NULL, cx, NULL, t69, t72, t73);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb8;
                }
gm_lb9:;
                {
                    uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                    uint8_t t75 = (uint8_t)(t74 == ((uint8_t)1ULL));
                    if (!t75) {
                        goto gm_lb10;
                    }
                    {
                        memmove(((uint8_t *)&F.l11), (((uint8_t *)&F.l7) + 8), 56);
                    }
                    gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 24));
                    gm_tpmdr2hmdhsqr t77;
                    GM_ST(gm_b16_8, ((uint8_t *)&t77 + 0), t76);
                    gm_l12 = t77;
                    {
                        void * t78 = gm_l0;
                        uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)&F.l11) + 40));
                        gm_tl874t2atnlh3 t80 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l11) + 44));
                        gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                        gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
                        gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 16));
                        void * t84 = (void *)((uint8_t *)&gm_l12);
                        uint64_t t85 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t86;
                        GM_ST(void *, (uint8_t *)&t86, (void *)(((uint8_t *)t84 + (uintptr_t)((uint64_t)0ULL) * 16)));
                        GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(t85));
                        gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&t86));
                        gm_b16_8 t88 = gm_f_empty_slice_ijtp9lo();
                        gm_f_call_value_fm9m0cc((void *)&gm_l14, (void *)NULL, cx, NULL, t78, t79, t80, t82, t83, t87, t88);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb8;
                }
gm_lb10:;
                {
                    uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                    uint8_t t90 = (uint8_t)(t89 == ((uint8_t)2ULL));
                    if (!t90) {
                        goto gm_lb11;
                    }
                    memmove(((uint8_t *)&F.l13), (((uint8_t *)&F.l7) + 8), 40);
                    void * t91 = gm_l0;
                    uint32_t t92 = GM_LD(uint32_t, ((uint8_t *)&F.l13));
                    gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 8));
                    gm_tl874t2atnlh3 t94 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l13) + 24));
                    gm_b0_1 t95 = gm_f_thread_main_n6r943c((void *)NULL, cx, NULL, t91, t92, t93, t94);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t96 = gm_l0;
                    uint32_t t97 = gm_l1;
                    gm_b0_1 t98 = gm_f_end_thread_j1ah2vh((void *)NULL, cx, NULL, t96, t97);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb11:;
                gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 281, 18);
            }
gm_lb8:;
            {
                memmove(((uint8_t *)&gm_l14), ((uint8_t *)&gm_l14), 32);
            }
            uint8_t t99 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
            if (t99) {
            } else {
                {
                    memmove(((uint8_t *)&gm_l15), (((uint8_t *)&gm_l14) + 8), 24);
                }
                {
                    gm_t76123gfet73g t100 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&gm_l15));
                    GM_ST(uint8_t, (uint8_t *)&gm_l5 + 25, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l5 + 26, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l5 + 28, 0);
                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l5), t100);
                    ((uint8_t *)&gm_l5)[24] = 1;
                }
            }
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)2ULL));
            if (!t102) {
                goto gm_lb12;
            }
            {
                gm_t76123gfet73g t103;
                GM_ST(uint8_t, (uint8_t *)&t103 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t103 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t103 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t103 + 16, 0);
                GM_ST(uint8_t, ((uint8_t *)&t103 + 0), ((uint8_t)6ULL));
                GM_ST(uint8_t, (uint8_t *)&gm_l5 + 25, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l5 + 26, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l5 + 28, 0);
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l5), t103);
                ((uint8_t *)&gm_l5)[24] = 1;
            }
            goto gm_lb6;
        }
gm_lb12:;
        {
            {
                gm_t76123gfet73g t104;
                gm_f_aborted_ua52qs6((void *)&t104, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l5 + 25, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l5 + 26, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l5 + 28, 0);
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l5), t104);
                ((uint8_t *)&gm_l5)[24] = 1;
            }
            goto gm_lb6;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 276, 5);
    }
gm_lb6:;
    void * t105 = gm_l0;
    gm_b16_8 t106 = GM_LD(gm_b16_8, (((uint8_t *)t105) + 288));
    gm_l16 = t106;
    gm_l17 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t107 = gm_l17;
            uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
            uint8_t t109 = (t107 < t108);
            if (!t109) {
                goto gm_lb14;
            }
            {
                void * t110 = GM_LD(void *, ((uint8_t *)&gm_l16));
                uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                uint64_t t112 = gm_l17;
                {
                    {
                        gm_b16_8 t113 = GM_LD(gm_b16_8, (((uint8_t *)t110) + (uintptr_t)t112 * 16));
                        gm_l18 = t113;
                        gm_b16_8 t114 = gm_l18;
                        gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
                        gm_b0_1 t116 = gm_f_free_rkuh2rm((void *)NULL, cx, NULL, t115, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kpclhf1j4tq)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb17;
                    }
gm_lb18:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 298, 5);
                }
gm_lb17:;
            }
gm_lb16:;
            uint64_t t117 = gm_l17;
            uint64_t t118 = (uint64_t)((uint64_t)t117 + (uint64_t)((uint64_t)1ULL));
            gm_l17 = t118;
        }
    }
gm_lb14:;
    void * t119 = gm_l0;
    void * t120 = (void *)(((uint8_t *)t119) + 288);
    gm_f_deinit_tq06jtm(t120);
    void * t121 = gm_l0;
    void * t122 = (void *)(((uint8_t *)t121) + 440);
    gm_f_deinit_tq06jtm(t122);
    void * t123 = gm_l0;
    void * t124 = GM_LD(void *, ((((uint8_t *)t123) + 1024) + 8));
    uint64_t t125 = GM_LD(uint64_t, (((((uint8_t *)t123) + 1024) + 8) + 8));
    uint32_t t126 = gm_l1;
    uint64_t t127 = (uint64_t)t126;
    uint64_t t128 = gm_f_us_cuv01fp(t127);
    if ((uintptr_t)t128 >= (uintptr_t)(t125)) gm_trap_index((uintptr_t)t128, t125, gm_srcp0l171g2m7ho, 301, 12);
    void * t129 = (void *)(((uint8_t *)t124) + (uintptr_t)t128 * 320);
    gm_l2 = t129;
    void * t130 = gm_l2;
    GM_ST(uint8_t, (((uint8_t *)t130) + 25), ((uint8_t)1));
    void * t131 = gm_l0;
    void * t132 = gm_l2;
    gm_tn68el8d14vku t133 = GM_LD(gm_tn68el8d14vku, (((uint8_t *)t132) + 184));
    void * t134 = gm_f_with_rec_2eah8tp(t131, GM_CONV(gm_csff7attl2ehc5, t133));
    gm_l21 = t134;
    uint8_t t135 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l21)) != 0);
    if (t135) {
        void * t136 = GM_LD(void *, ((uint8_t *)&gm_l21));
        gm_l19 = t136;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t137 = gm_l0;
        uint32_t t138 = gm_l1;
        gm_t07lf02ct4q61 t139 = GM_LD(gm_t07lf02ct4q61, ((uint8_t *)&gm_l5));
        gm_tslj4ghflekdk t140;
        GM_ST(uint32_t, (uint8_t *)&t140 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t140 + 0), t138);
        GM_ST(gm_t07lf02ct4q61, ((uint8_t *)&t140 + 8), t139);
        gm_t9hl37efuvhj8 t141;
        GM_ST(uint8_t, (uint8_t *)&t141 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t141 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t141 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t141 + 48, 0);
        GM_ST(uint8_t, ((uint8_t *)&t141 + 0), ((uint8_t)5ULL));
        GM_ST(gm_tslj4ghflekdk, ((uint8_t *)&t141 + 8), t140);
        GM_ST(gm_t9hl37efuvhj8, ((((uint8_t *)t137) + 1024) + 88), t141);
    }
    void * t142 = gm_l19;
    uint32_t t143 = GM_LD(uint32_t, (((uint8_t *)t142) + 16));
    gm_node *pn144 = gm_find(cx, 734392322);
    if (!pn144) gm_trap("no handler installed for effect `Coro`", gm_srcp0l171g2m7ho, 305, 5);
    struct gm_pr_coro_main_hqntcv4_145 pr146 = {pn144, t143};
    gm_ctl_perform(pn144->fw, gm_pt_coro_main_hqntcv4_145, &pr146, NULL);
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
__attribute__((aligned(4))) void gm_f_ctl_perform_kobk825(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, gm_b16_8 a5) {
    struct gm_fr_ctl_perform_kobk825 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    uint32_t gm_l2; /* n */
    uint32_t gm_l3; /* op */
    gm_b16_8 gm_l4; /* args */
    gm_b16_8 gm_l5; /* dst */
    gm_tn68el8d14vku gm_l7; /* key */
    void * gm_l8; /* w */
    uint32_t gm_l9; /* id */
    void * gm_l10; /* rec */
    gm_b16_8 gm_l11; /* v */
    GM_STACK_CHECK(&F, 963u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    void * gm_l12;
    gm_tcfa6l7reoosn gm_l13;
    gm_t9hl37efuvhj8 gm_l14;
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 520));
        uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t6) + 520) + 8));
        uint32_t t9 = gm_l2;
        if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_srcp0l171g2m7ho, 513, 13);
        memmove(((uint8_t *)&F.l6), (((uint8_t *)t7) + (uintptr_t)t9 * 112), 112);
    }
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 80));
    uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 88));
    gm_tn68el8d14vku t12;
    GM_ST(uint32_t, (uint8_t *)&t12 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t12 + 0), t10);
    GM_ST(uint32_t, ((uint8_t *)&t12 + 8), t11);
    gm_l7 = t12;
    void * t13 = gm_l0;
    gm_tn68el8d14vku t14 = gm_l7;
    void * t15 = gm_f_with_rec_2eah8tp(t13, GM_CONV(gm_csff7attl2ehc5, t14));
    gm_l12 = t15;
    uint8_t t16 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l12)) != 0);
    if (t16) {
        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l12));
        gm_l8 = t17;
    } else {
        void * t18 = gm_l0;
        gm_tl874t2atnlh3 t19 = gm_l1;
        gm_b16_8 t20;
        GM_ST(void *, (uint8_t *)&t20, (void *)(gm_sij6bc8bh95o1));
        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(58));
        gm_t76123gfet73g t21;
        gm_f_trap_qh84l9d((void *)&t21, (void *)NULL, cx, NULL, t18, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t21);
        goto gm_fdone;
    }
    void * t22 = gm_l0;
    uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)t22) + 1024));
    gm_l9 = t23;
    uint32_t t24 = gm_l9;
    uint8_t t25 = ((t24 == ((uint32_t)0ULL)));
    if (t25) {
        void * t26 = gm_l0;
        gm_tl874t2atnlh3 t27 = gm_l1;
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_s7doqph2gqafo));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(59));
        gm_t76123gfet73g t29;
        gm_f_trap_qh84l9d((void *)&t29, (void *)NULL, cx, NULL, t26, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t29);
        goto gm_fdone;
    }
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, ((((uint8_t *)t30) + 1024) + 8));
    uint64_t t32 = GM_LD(uint64_t, (((((uint8_t *)t30) + 1024) + 8) + 8));
    uint32_t t33 = gm_l9;
    uint64_t t34 = (uint64_t)t33;
    uint64_t t35 = gm_f_us_cuv01fp(t34);
    if ((uintptr_t)t35 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t35, t32, gm_srcp0l171g2m7ho, 518, 13);
    void * t36 = (void *)(((uint8_t *)t31) + (uintptr_t)t35 * 320);
    gm_l10 = t36;
    void * t37 = gm_l10;
    void * t38 = gm_l10;
    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 200));
    uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
    if (o41) gm_trap("integer overflow in `+`", gm_srcp0l171g2m7ho, 519, 5);
    uint64_t t42 = r40;
    GM_ST(uint64_t, (((uint8_t *)t37) + 200), t42);
    {
        void * t43 = gm_l10;
        gm_tn68el8d14vku t44 = gm_l7;
        gm_tl2g3fsjpi9op t45;
        GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tn68el8d14vku, ((uint8_t *)&t45 + 8), t44);
        GM_ST(gm_tl2g3fsjpi9op, (((uint8_t *)t43) + 208), t45);
    }
    void * t46 = gm_l8;
    void * t47 = (void *)(((uint8_t *)t46) + 24);
    uint32_t t48 = gm_l9;
    gm_b0_1 t49 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t47, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t50 = gm_l0;
        void * t51 = gm_l8;
        uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t51) + 16));
        uint32_t t53 = gm_l9;
        uint32_t t54 = gm_l2;
        uint32_t t55 = gm_l3;
        gm_b16_8 t56 = gm_l4;
        gm_tl874t2atnlh3 t57 = gm_l1;
        gm_tnsjse4su5jue t58;
        GM_ST(uint32_t, (uint8_t *)&t58 + 12, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 44, 0);
        GM_ST(uint32_t, ((uint8_t *)&t58 + 0), t53);
        GM_ST(uint32_t, ((uint8_t *)&t58 + 4), t54);
        GM_ST(uint32_t, ((uint8_t *)&t58 + 8), t55);
        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 16), t56);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t58 + 32), t57);
        gm_t9hl37efuvhj8 t59;
        GM_ST(uint8_t, (uint8_t *)&t59 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t59 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t59 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)4ULL));
        GM_ST(gm_tnsjse4su5jue, ((uint8_t *)&t59 + 8), t58);
        gm_f_handoff_mtsh8r2((void *)&gm_l14, (void *)NULL, cx, NULL, t50, t52, &t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t61 = (uint8_t)(t60 == ((uint8_t)1ULL));
            if (!t61) {
                goto gm_lb2;
            }
            gm_b16_8 t62 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
            gm_l11 = t62;
            gm_b16_8 t63 = gm_l5;
            void * t64 = GM_LD(void *, ((uint8_t *)&gm_l11));
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint64_t t67 = (uintptr_t)((uint64_t)0ULL);
            uint64_t t68 = (uintptr_t)t66;
            if (t67 > t68 || t68 > (uintptr_t)t65) gm_trap_slice(t67, t68, t65, gm_srcp0l171g2m7ho, 524, 27);
            uint64_t t69 = ((uintptr_t)t66) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t70;
            GM_ST(void *, (uint8_t *)&t70, (void *)(((uint8_t *)t64 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(t69));
            gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
            gm_f_copy_from_f7j6p05(t63, t71);
            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t73 = (t72 > ((uint64_t)0ULL));
            if (t73) {
                gm_b16_8 t74 = gm_l11;
                gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
                gm_b0_1 t76 = gm_f_free_rkuh2rm((void *)NULL, cx, NULL, t75, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kj0l2sa0a21)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l13 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l13 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l13 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l13 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l13 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l13 + 24, 0);
            ((uint8_t *)&gm_l13)[0] = 0;
            GM_ST(gm_b0_1, ((uint8_t *)&gm_l13 + 8), GM_ZERO(gm_b0_1));
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)2ULL));
            if (!t78) {
                goto gm_lb3;
            }
            {
                gm_t76123gfet73g t79;
                GM_ST(uint8_t, (uint8_t *)&t79 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t79 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t79 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t79 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t79 + 16, 0);
                GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)6ULL));
                GM_ST(uint8_t, (uint8_t *)&gm_l13 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l13 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l13 + 4, 0);
                ((uint8_t *)&gm_l13)[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l13 + 8), t79);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            {
                gm_t76123gfet73g t80;
                gm_f_aborted_ua52qs6((void *)&t80, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l13 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l13 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l13 + 4, 0);
                ((uint8_t *)&gm_l13)[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l13 + 8), t80);
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 522, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l13), 32);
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
__attribute__((aligned(4))) void gm_f_drive_i7nr5mu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2, uint32_t a3) {
    struct gm_fr_drive_i7nr5mu F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_tn68el8d14vku gm_l2; /* key */
    uint32_t gm_l3; /* first */
    uint64_t gm_l6; /* epoch */
    gm_t2lqu8jsj511d gm_l7; /* mk */
    gm_b16_8 gm_l8; /* k */
    gm_tcfa6l7reoosn gm_l10; /* r */
    gm_t76123gfet73g gm_l11; /* f */
    uint32_t gm_l12; /* fiber */
    gm_b16_8 gm_l13; /* v */
    void * gm_l14; /* t */
    gm_tn68el8d14vku gm_l15; /* at */
    uint64_t gm_l16; /* n */
    gm_t76123gfet73g gm_l18; /* f */
    GM_STACK_CHECK(&F, 1600u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tv90d8meul1fb gm_l19;
    gm_tv90d8meul1fb gm_l20;
    {
        void * t15 = gm_l0;
        gm_tl874t2atnlh3 t16 = gm_l1;
        gm_tn68el8d14vku t17 = gm_l2;
        uint32_t t18 = gm_l3;
        gm_b16_8 t19 = gm_f_empty_slice_ijtp9lo();
        gm_t9hl37efuvhj8 t20;
        memset(&t20, 0, sizeof t20);
        GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)1ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t20 + 8), t19);
        gm_f_switch_to_gq9vlt3((void *)&gm_l19, (void *)NULL, cx, NULL, t15, t16, t17, t18, &t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
    if (t21) {
    } else {
        gm_t76123gfet73g t22 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l19) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t22);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l19) + 8), 56);
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                        uint8_t t24 = (uint8_t)(t23 == ((uint8_t)4ULL));
                        if (!t24) {
                            goto gm_lb5;
                        }
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)&F.l4) + 8), 48);
                        }
                        void * t25 = gm_l0;
                        void * t26 = GM_LD(void *, ((((uint8_t *)t25) + 1024) + 8));
                        uint64_t t27 = GM_LD(uint64_t, (((((uint8_t *)t25) + 1024) + 8) + 8));
                        uint32_t t28 = GM_LD(uint32_t, ((uint8_t *)&F.l5));
                        if ((uintptr_t)t28 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t28, t27, gm_srcp0l171g2m7ho, 391, 26);
                        uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t26) + (uintptr_t)t28 * 320) + 200));
                        gm_l6 = t29;
                        void * t30 = gm_l0;
                        gm_t2lqu8jsj511d t31 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_kpppm1j(t30));
                        gm_l7 = t31;
                        void * t32 = gm_l0;
                        void * t33 = gm_l0;
                        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)t33) + 104));
                        uint64_t r35; bool o36 = __builtin_mul_overflow(((uint64_t)2ULL), t34, &r35);
                        if (o36) gm_trap("integer overflow in `*`", gm_srcp0l171g2m7ho, 393, 28);
                        uint64_t t37 = r35;
                        gm_b16_8 t38 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t32, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t38;
                        void * t39 = gm_l0;
                        gm_b16_8 t40 = gm_l8;
                        uint32_t t41 = GM_LD(uint32_t, ((uint8_t *)&F.l5));
                        uint64_t t42 = gm_l6;
                        gm_f_put_cont_vgnbja2(t39, t40, t41, t42);
                        {
                            gm_trqfvmjtt4sij t43;
                            gm_f_list_fufbgf7((void *)&t43, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l9 = t43;
                        }
                        void * t44 = (void *)((uint8_t *)&F.l9);
                        gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 16));
                        gm_b0_1 t46 = gm_f_extend_5tfshb9((void *)NULL, cx, NULL, t44, t45);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t47 = (void *)((uint8_t *)&F.l9);
                        gm_b16_8 t48 = gm_l8;
                        gm_b0_1 t49 = gm_f_push_rluch9r((void *)NULL, cx, NULL, t47, t48);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            void * t50 = gm_l0;
                            gm_tl874t2atnlh3 t51 = gm_l1;
                            uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 4));
                            uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 8));
                            gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                            gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&t54));
                            gm_b16_8 t56 = gm_f_empty_slice_ijtp9lo();
                            gm_f_call_clause_bjbs6l1((void *)&gm_l10, (void *)NULL, cx, NULL, t50, t51, t52, t53, t55, t56);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t57 = (void *)((uint8_t *)&F.l9);
                        gm_f_deinit_tq06jtm(t57);
                        void * t58 = gm_l0;
                        gm_t2lqu8jsj511d t59 = gm_l7;
                        gm_f_release_jn5kqdi(t58, GM_CONV(gm_csc7lc6jlkqkuq, t59));
                        uint8_t t60 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                        if (t60) {
                        } else {
                            {
                                memmove(((uint8_t *)&gm_l11), (((uint8_t *)&gm_l10) + 8), 24);
                            }
                            {
                                {
                                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)5ULL));
                                    if (!t62) {
                                        goto gm_lb7;
                                    }
                                    uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)&gm_l11) + 8));
                                    gm_l12 = t63;
                                    void * t64 = gm_l0;
                                    gm_b16_8 t65 = GM_LD(gm_b16_8, ((((uint8_t *)t64) + 1024) + 144));
                                    gm_l13 = t65;
                                    void * t66 = gm_l0;
                                    gm_b16_8 t67 = gm_f_empty_slice_ijtp9lo();
                                    GM_ST(gm_b16_8, ((((uint8_t *)t66) + 1024) + 144), t67);
                                    {
                                        void * t68 = gm_l0;
                                        gm_tl874t2atnlh3 t69 = gm_l1;
                                        gm_tn68el8d14vku t70 = gm_l2;
                                        uint32_t t71 = gm_l12;
                                        gm_b16_8 t72 = gm_l13;
                                        gm_t9hl37efuvhj8 t73;
                                        memset(&t73, 0, sizeof t73);
                                        GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)1ULL));
                                        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 8), t72);
                                        gm_f_switch_to_gq9vlt3((void *)&gm_l20, (void *)NULL, cx, NULL, t68, t69, t70, t71, &t73);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t74 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                                    if (t74) {
                                    } else {
                                        gm_t76123gfet73g t75 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l20) + 8));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t75);
                                        goto gm_fdone;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l20) + 8), 56);
                                    }
                                    goto gm_lb3;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            {
                                {
                                    uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                                    uint8_t t77 = (uint8_t)(t76 == ((uint8_t)4ULL));
                                    if (!t77) {
                                        goto gm_lb9;
                                    }
                                    void * t78 = GM_LD(void *, (((uint8_t *)&gm_l11) + 8));
                                    gm_l14 = t78;
                                    void * t79 = gm_l14;
                                    uint8_t t80 = (uint8_t)(((((uint8_t *)t79) + 72))[24] != 0);
                                    if (!t80) {
                                        goto gm_lb9;
                                    }
                                    gm_tn68el8d14vku t81 = GM_LD(gm_tn68el8d14vku, (((uint8_t *)t79) + 72));
                                    gm_l15 = t81;
                                    uint64_t t82 = GM_LD(uint64_t, ((((uint8_t *)t79) + 72) + 16));
                                    gm_l16 = t82;
                                    gm_tn68el8d14vku t83 = gm_l15;
                                    gm_tn68el8d14vku t84 = gm_l2;
                                    uint8_t t85 = gm_f_same_key_a5oh9pl(GM_CONV(gm_csff7attl2ehc5, t83), GM_CONV(gm_csff7attl2ehc5, t84));
                                    if (!t85) {
                                        goto gm_lb9;
                                    }
                                    void * t86 = gm_l14;
                                    void * t87 = (void *)(((uint8_t *)t86) + 32);
                                    uint64_t t88 = gm_l16;
                                    gm_f_truncate_mkrk8uj(t87, t88);
                                    goto gm_lb8;
                                }
gm_lb9:;
                            }
gm_lb8:;
                            {
                                void * t89 = gm_l0;
                                gm_tl874t2atnlh3 t90 = gm_l1;
                                gm_tn68el8d14vku t91 = gm_l2;
                                gm_tn68el8d14vku t92 = gm_l2;
                                gm_t76123gfet73g t93 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&gm_l11));
                                uint8_t t94 = gm_f_exits_past_2b4ebbp(&(*(gm_t76123gfet73g *)((uint8_t *)&gm_l11)), GM_CONV(gm_csff7attl2ehc5, t92));
                                gm_f_complete_u18qm88((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t89, t90, t91, &t93, t94);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                        }
                        {
                            void * t95 = gm_l0;
                            gm_tl874t2atnlh3 t96 = gm_l1;
                            gm_tn68el8d14vku t97 = gm_l2;
                            void * t98 = gm_l0;
                            gm_tl874t2atnlh3 t99 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l5) + 32));
                            gm_b16_8 t100;
                            GM_ST(void *, (uint8_t *)&t100, (void *)(gm_sjtfkltao8c2o));
                            GM_ST(uintptr_t, (uint8_t *)&t100 + 8, (uintptr_t)(48));
                            gm_t76123gfet73g t101;
                            gm_f_trap_qh84l9d((void *)&t101, (void *)NULL, cx, NULL, t98, t99, t100);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_f_complete_u18qm88((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t95, t96, t97, &t101, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                    }
gm_lb5:;
                    {
                        uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                        uint8_t t103 = (uint8_t)(t102 == ((uint8_t)5ULL));
                        if (!t103) {
                            goto gm_lb10;
                        }
                        {
                            memmove(((uint8_t *)&F.l17), (((uint8_t *)&F.l4) + 8), 40);
                        }
                        {
                            void * t104 = gm_l0;
                            void * t105 = GM_LD(void *, ((((uint8_t *)t104) + 1024) + 8));
                            uint64_t t106 = GM_LD(uint64_t, (((((uint8_t *)t104) + 1024) + 8) + 8));
                            uint32_t t107 = GM_LD(uint32_t, ((uint8_t *)&F.l17));
                            if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_srcp0l171g2m7ho, 416, 17);
                            gm_tl2g3fsjpi9op t108;
                            GM_ST(uint8_t, (uint8_t *)&t108 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t108 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t108 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t108 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t108 + 16, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_tl2g3fsjpi9op, ((((uint8_t *)t105) + (uintptr_t)t107 * 320) + 208), t108);
                        }
                        {
                            {
                                uint8_t t109 = (uint8_t)(((((uint8_t *)&F.l17) + 8))[24] != 0);
                                if (!t109) {
                                    goto gm_lb12;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l18), (((uint8_t *)&F.l17) + 8), 24);
                                }
                                {
                                    void * t110 = gm_l0;
                                    gm_tl874t2atnlh3 t111 = gm_l1;
                                    gm_tn68el8d14vku t112 = gm_l2;
                                    gm_t76123gfet73g t113 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&gm_l18));
                                    gm_f_complete_u18qm88((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t110, t111, t112, &t113, ((uint8_t)1));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_fdone;
                                }
                            }
gm_lb12:;
                        }
gm_lb11:;
                        uint32_t t114 = GM_LD(uint32_t, ((uint8_t *)&F.l17));
                        uint32_t t115 = gm_l3;
                        uint8_t t116 = (!(t114 == t115));
                        if (t116) {
                            void * t117 = gm_l0;
                            gm_tl874t2atnlh3 t118 = gm_l1;
                            gm_tn68el8d14vku t119 = gm_l2;
                            void * t120 = gm_l0;
                            gm_tl874t2atnlh3 t121 = gm_l1;
                            gm_b16_8 t122;
                            GM_ST(void *, (uint8_t *)&t122, (void *)(gm_s3hali1afgel3));
                            GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(27));
                            gm_t76123gfet73g t123;
                            gm_f_trap_qh84l9d((void *)&t123, (void *)NULL, cx, NULL, t120, t121, t122);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_f_complete_u18qm88((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t117, t118, t119, &t123, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                        {
                            void * t124 = gm_l0;
                            gm_tl874t2atnlh3 t125 = gm_l1;
                            gm_tn68el8d14vku t126 = gm_l2;
                            gm_f_complete_ok_ufvdohe((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t124, t125, t126);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                    }
gm_lb10:;
                    {
                        void * t127 = gm_l0;
                        gm_tl874t2atnlh3 t128 = gm_l1;
                        gm_b16_8 t129;
                        GM_ST(void *, (uint8_t *)&t129, (void *)(gm_skfrgfcfg8vrf));
                        GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(35));
                        gm_t76123gfet73g t130;
                        gm_f_trap_qh84l9d((void *)&t130, (void *)NULL, cx, NULL, t127, t128, t129);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t130);
                        goto gm_fdone;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 389, 9);
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_end_thread_j1ah2vh(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_end_thread_j1ah2vh F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* id */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_b16_8 gm_l4; /* c */
    void * gm_l5; /* rec */
    uint32_t gm_l6; /* t */
    GM_STACK_CHECK(&F, 474u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_tcfa6l7reoosn gm_l10;
    void * t13 = gm_l0;
    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t13) + 288));
    gm_l2 = t14;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l3;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t20 = gm_l3;
                {
                    {
                        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t18) + (uintptr_t)t20 * 16));
                        gm_l4 = t21;
                        gm_b16_8 t22 = gm_l4;
                        gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
                        gm_b0_1 t24 = gm_f_free_rkuh2rm((void *)NULL, cx, NULL, t23, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_khk26estnmu)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 221, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l3;
            uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t26;
        }
    }
gm_lb1:;
    void * t27 = gm_l0;
    void * t28 = (void *)(((uint8_t *)t27) + 288);
    gm_f_deinit_tq06jtm(t28);
    void * t29 = gm_l0;
    void * t30 = (void *)(((uint8_t *)t29) + 440);
    gm_f_deinit_tq06jtm(t30);
    void * t31 = gm_l0;
    void * t32 = GM_LD(void *, ((((uint8_t *)t31) + 1024) + 8));
    uint64_t t33 = GM_LD(uint64_t, (((((uint8_t *)t31) + 1024) + 8) + 8));
    uint32_t t34 = gm_l1;
    if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_srcp0l171g2m7ho, 224, 13);
    void * t35 = (void *)(((uint8_t *)t32) + (uintptr_t)t34 * 320);
    gm_l5 = t35;
    void * t36 = gm_l5;
    GM_ST(uint8_t, (((uint8_t *)t36) + 25), ((uint8_t)1));
    void * t37 = gm_l5;
    uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)t37) + 312));
    gm_l6 = t38;
    {
        void * t39 = gm_l0;
        void * t40 = GM_LD(void *, (((uint8_t *)t39) + 1680));
        uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 1680) + 8));
        uint32_t t42 = gm_l6;
        if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srcp0l171g2m7ho, 227, 5);
        gm_tdkjirf1g83ud t43;
        GM_ST(uint8_t, (uint8_t *)&t43 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t43 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t43 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t43 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t43 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t43 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)5ULL));
        GM_ST(gm_tdkjirf1g83ud, ((((uint8_t *)t40) + (uintptr_t)t42 * 48) + 8), t43);
    }
    void * t44 = gm_l0;
    {
        {
            uint8_t t45 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t44) + 1680) + 64)) != 0);
            if (t45) {
                goto gm_lb7;
            }
            gm_l8 = ((uint8_t)0);
            goto gm_lb6;
        }
gm_lb7:;
        {
            gm_l8 = ((uint8_t)1);
            goto gm_lb6;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 229, 8);
    }
gm_lb6:;
    uint8_t t46 = gm_l8;
    if (t46) {
        gm_l7 = ((uint8_t)1);
    } else {
        void * t47 = gm_l0;
        {
            {
                uint8_t t48 = (uint8_t)((((((uint8_t *)t47) + 1680) + 72))[1] != 0);
                if (t48) {
                    goto gm_lb10;
                }
                gm_l9 = ((uint8_t)0);
                goto gm_lb9;
            }
gm_lb10:;
            {
                gm_l9 = ((uint8_t)1);
                goto gm_lb9;
            }
gm_lb11:;
            gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 229, 39);
        }
gm_lb9:;
        uint8_t t49 = gm_l9;
        gm_l7 = t49;
    }
    uint8_t t50 = gm_l7;
    if (t50) {
        void * t51 = gm_l0;
        void * t52 = GM_LD(void *, (((uint8_t *)t51) + 1680));
        uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t51) + 1680) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t53, gm_srcp0l171g2m7ho, 229, 68);
        gm_tdkjirf1g83ud t54;
        GM_ST(uint8_t, (uint8_t *)&t54 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t54 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t54 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t54 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t54 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t54 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tdkjirf1g83ud, ((((uint8_t *)t52) + (uintptr_t)((uint64_t)0ULL) * 48) + 8), t54);
    }
    {
        void * t55 = gm_l0;
        gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
        gm_f_switch_thread_m7aoqko((void *)&gm_l10, (void *)NULL, cx, NULL, t55, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t57 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t57) {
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
inline __attribute__((aligned(4))) uint8_t gm_f_exits_past_2b4ebbp(const void * a0, gm_csff7attl2ehc5 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_exits_past_2b4ebbp F;
    gm_t76123gfet73g gm_l0; /* f */
    gm_tn68el8d14vku gm_l1; /* key */
    uint64_t gm_l2; /* frame */
    uint32_t gm_l3; /* label */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = GM_CONV(gm_tn68el8d14vku, a1);
    uint8_t gm_l4;
    uint8_t gm_l5;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)a0) + 8));
            gm_l2 = t12;
            uint32_t t13 = GM_LD(uint32_t, ((((uint8_t *)a0) + 8) + 8));
            gm_l3 = t13;
            uint64_t t14 = gm_l2;
            uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
            uint8_t t16 = (!(t14 == t15));
            if (t16) {
                gm_l5 = ((uint8_t)1);
            } else {
                uint32_t t17 = gm_l3;
                uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t19 = (!(t17 == t18));
                gm_l5 = t19;
            }
            uint8_t t20 = gm_l5;
            gm_l4 = t20;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)1ULL));
                    if (!t22) {
                        goto gm_lb5;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)2ULL));
                    if (!t24) {
                        goto gm_lb6;
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)6ULL));
                    if (!t26) {
                        goto gm_lb7;
                    }
                    goto gm_lb4;
                }
gm_lb7:;
                goto gm_lb3;
            }
gm_lb4:;
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 559, 52);
    }
gm_lb1:;
    uint8_t t27 = gm_l4;
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_exits_past_2b4ebbp_c(gm_t76123gfet73g a0, gm_csff7attl2ehc5 a1) { return gm_f_exits_past_2b4ebbp(&a0, a1); }
inline __attribute__((aligned(4))) void gm_f_fibers_i2ha6hs(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fibers_i2ha6hs F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_12h90il((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t3;
    gm_f_list_jmo8t51((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9hl37efuvhj8 t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)0ULL));
    gm_b16_8 t5 = gm_f_empty_slice_ijtp9lo();
    gm_trqfvmjtt4sij t6;
    gm_f_list_fufbgf7((void *)&t6, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 4, 0);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 0), ((uint32_t)0ULL));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 8), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 48), t3);
    GM_ST(gm_t9hl37efuvhj8, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 88), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 144), t5);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 160), t6);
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
inline __attribute__((aligned(4))) void gm_f_fibers_i2ha6hs_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fibers_i2ha6hs F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_12h90il_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t3;
    gm_f_list_jmo8t51_s8bq5vr((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9hl37efuvhj8 t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)0ULL));
    gm_b16_8 t5 = gm_f_empty_slice_ijtp9lo();
    gm_trqfvmjtt4sij t6;
    gm_f_list_fufbgf7_s8bq5vr((void *)&t6, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 4, 0);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 0), ((uint32_t)0ULL));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 8), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 48), t3);
    GM_ST(gm_t9hl37efuvhj8, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 88), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 144), t5);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 160), t6);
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
inline __attribute__((aligned(4))) void gm_f_fibers_i2ha6hs_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fibers_i2ha6hs F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_12h90il_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t3;
    gm_f_list_jmo8t51_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9hl37efuvhj8 t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)0ULL));
    gm_b16_8 t5 = gm_f_empty_slice_ijtp9lo();
    gm_trqfvmjtt4sij t6;
    gm_f_list_fufbgf7_sso7d0d((void *)&t6, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 4, 0);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 0), ((uint32_t)0ULL));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 8), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 48), t3);
    GM_ST(gm_t9hl37efuvhj8, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 88), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 144), t5);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t5rqrtiuf7cri *)gm_out) + 160), t6);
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
inline __attribute__((aligned(4))) void gm_f_handoff_mtsh8r2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_handoff_mtsh8r2 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* to */
    uint32_t gm_l3; /* me */
    GM_STACK_CHECK(&F, 789u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)t2) + 1024));
    gm_l3 = t3;
    {
        void * t4 = gm_l0;
        void * t5 = GM_LD(void *, ((((uint8_t *)t4) + 1024) + 8));
        uint64_t t6 = GM_LD(uint64_t, (((((uint8_t *)t4) + 1024) + 8) + 8));
        uint32_t t7 = gm_l3;
        if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srcp0l171g2m7ho, 315, 5);
        void * t8 = gm_l0;
        void * t9 = gm_l0;
        void * t10 = gm_l0;
        uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)t10) + 672));
        void * t12 = gm_l0;
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 1224));
        void * t14 = gm_l0;
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 680));
        gm_t16gj5so0pj6j t16 = GM_LD(gm_t16gj5so0pj6j, (((uint8_t *)t8) + 288));
        gm_trqfvmjtt4sij t17 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t9) + 440));
        gm_ten9vdv99tdrc t18;
        GM_ST(uint32_t, (uint8_t *)&t18 + 100, 0);
        GM_ST(gm_t16gj5so0pj6j, ((uint8_t *)&t18 + 0), t16);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t18 + 56), t17);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 96), t11);
        GM_ST(uint64_t, ((uint8_t *)&t18 + 104), t13);
        GM_ST(uint64_t, ((uint8_t *)&t18 + 112), t15);
        gm_tbn7ncobn33o2 t19;
        GM_ST(uint8_t, (uint8_t *)&t19 + 121, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 122, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 124, 0);
        GM_ST(gm_ten9vdv99tdrc, ((uint8_t *)&t19), t18);
        ((uint8_t *)&t19)[120] = 1;
        GM_ST(gm_tbn7ncobn33o2, ((((uint8_t *)t5) + (uintptr_t)t7 * 320) + 56), t19);
    }
    {
        void * t20 = gm_l0;
        memmove(((((uint8_t *)t20) + 1024) + 88), ((uint8_t *)&F.l2), 56);
    }
    uint32_t t21 = gm_l1;
    gm_node *pn22 = gm_find(cx, 734392322);
    if (!pn22) gm_trap("no handler installed for effect `Coro`", gm_srcp0l171g2m7ho, 317, 5);
    struct gm_pr_handoff_mtsh8r2_23 pr24 = {pn22, t21};
    gm_ctl_perform(pn22->fw, gm_pt_handoff_mtsh8r2_23, &pr24, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, ((((uint8_t *)t25) + 1024) + 8));
    uint64_t t27 = GM_LD(uint64_t, (((((uint8_t *)t25) + 1024) + 8) + 8));
    uint32_t t28 = gm_l3;
    if ((uintptr_t)t28 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t28, t27, gm_srcp0l171g2m7ho, 318, 10);
    uint8_t t29 = (uint8_t)((((((uint8_t *)t26) + (uintptr_t)t28 * 320) + 56))[120] != 0);
    if (t29) {
        memmove(((uint8_t *)&F.l4), ((((uint8_t *)t26) + (uintptr_t)t28 * 320) + 56), 120);
    } else {
        memset(&(*(gm_t9hl37efuvhj8 *)gm_out), 0, sizeof (*(gm_t9hl37efuvhj8 *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t9hl37efuvhj8 *)gm_out) + 0), ((uint8_t)0ULL));
        goto gm_fdone;
    }
    {
        void * t30 = gm_l0;
        void * t31 = GM_LD(void *, ((((uint8_t *)t30) + 1024) + 8));
        uint64_t t32 = GM_LD(uint64_t, (((((uint8_t *)t30) + 1024) + 8) + 8));
        uint32_t t33 = gm_l3;
        if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcp0l171g2m7ho, 319, 5);
        gm_tbn7ncobn33o2 t34;
        memset(&t34, 0, sizeof t34);
        GM_ST(gm_tbn7ncobn33o2, ((((uint8_t *)t31) + (uintptr_t)t33 * 320) + 56), t34);
    }
    {
        void * t35 = gm_l0;
        memmove((((uint8_t *)t35) + 288), ((uint8_t *)&F.l4), 56);
    }
    {
        void * t36 = gm_l0;
        memmove((((uint8_t *)t36) + 440), (((uint8_t *)&F.l4) + 56), 40);
    }
    void * t37 = gm_l0;
    uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 96));
    GM_ST(uint32_t, (((uint8_t *)t37) + 672), t38);
    void * t39 = gm_l0;
    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 104));
    GM_ST(uint64_t, (((uint8_t *)t39) + 1224), t40);
    void * t41 = gm_l0;
    uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 112));
    GM_ST(uint64_t, (((uint8_t *)t41) + 680), t42);
    {
        void * t43 = gm_l0;
        memmove(((uint8_t *)&F.l5), ((((uint8_t *)t43) + 1024) + 88), 56);
    }
    {
        void * t44 = gm_l0;
        gm_t9hl37efuvhj8 t45;
        memset(&t45, 0, sizeof t45);
        GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t9hl37efuvhj8, ((((uint8_t *)t44) + 1024) + 88), t45);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l5), 56);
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
extern __attribute__((aligned(4))) void gm_f_host_stack_gpfprtr(void *gm_out, uint64_t a0);
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_host_stack_gpfprtr_c(uint64_t a0) { gm_th2lqbo77pvsc gm_r; gm_f_host_stack_gpfprtr(&gm_r, a0); return gm_r; }
extern __attribute__((aligned(4))) uint32_t gm_f_new_coro_06nq12a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_new_fiber_39221jf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tn68el8d14vku a1, const void * a2, const void * a3, gm_b16_8 a4) {
    struct gm_fr_new_fiber_39221jf F;
    void * gm_l0; /* m */
    gm_tn68el8d14vku gm_l1; /* owner */
    gm_tl2g3fsjpi9op gm_l3; /* state */
    gm_b16_8 gm_l4; /* stack */
    uint64_t gm_l5; /* size */
    uint64_t gm_l6; /* budget */
    uint32_t gm_l7; /* id */
    void * gm_l8; /* rec */
    void * gm_l9; /* w */
    GM_STACK_CHECK(&F, 514u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    memcpy(&gm_l3, a3, sizeof gm_l3);
    gm_l4 = a4;
    gm_t2lqu8jsj511d gm_l10;
    void * gm_l11;
    void * t4 = gm_l0;
    gm_b16_8 t5 = gm_l4;
    gm_t2lqu8jsj511d t6 = gm_f_slice_parts_1se5hu4(t4, t5);
    gm_l10 = t6;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
    gm_l5 = t7;
    uint64_t t8 = gm_l5;
    uint8_t t9 = (t8 > ((uint64_t)8192ULL));
    if (t9) {
        uint64_t t10 = gm_l5;
        uint64_t x13 = t10;
        uint64_t r11 = (uint64_t)(x13 - ((uint64_t)8192ULL)); bool o12 = r11 > x13;
        if (o12) gm_trap("integer overflow in `-`", gm_srcp0l171g2m7ho, 349, 47);
        uint64_t t14 = r11;
        gm_l6 = t14;
    } else {
        gm_l6 = ((uint64_t)0ULL);
    }
    {
        void * t15 = gm_l0;
        uint64_t t16 = gm_l5;
        unsigned __int128 n17 = (unsigned __int128)((uint64_t)20ULL);
        if (n17 >= 64) gm_trap_shift((uint64_t)n17, "u64", gm_srcp0l171g2m7ho, 352, 42);
        uint64_t r18 = (uint64_t)((uint64_t)((uint64_t)8ULL) << (int)n17);
        bool o19 = (uint64_t)(r18 >> (int)n17) != ((uint64_t)8ULL);
        if (o19) gm_trap("integer overflow in `<<`", gm_srcp0l171g2m7ho, 352, 42);
        uint64_t t20 = r18;
        gm_t8dl9beiqk70v t21 = GM_LD(gm_t8dl9beiqk70v, ((uint8_t *)&F.l2));
        uint64_t t22 = (t16 < t20 ? t16 : t20);
        uint64_t t23 = gm_f_us_cuv01fp(t22);
        uint64_t r24; bool o25 = __builtin_mul_overflow(t23, ((uint64_t)32ULL), &r24);
        if (o25) gm_trap("integer overflow in `*`", gm_srcp0l171g2m7ho, 352, 30);
        uint64_t t26 = r24;
        unsigned __int128 n27 = (unsigned __int128)((uint64_t)20ULL);
        if (n27 >= 64) gm_trap_shift((uint64_t)n27, "usize", gm_srcp0l171g2m7ho, 352, 62);
        uint64_t r28 = (uint64_t)((uint64_t)((uint64_t)4ULL) << (int)n27);
        bool o29 = (uint64_t)(r28 >> (int)n27) != ((uint64_t)4ULL);
        if (o29) gm_trap("integer overflow in `<<`", gm_srcp0l171g2m7ho, 352, 62);
        uint64_t t30 = r28;
        uint64_t t31 = (t26 > t30 ? t26 : t30);
        uint64_t t32 = gm_f_frame_scale_pd2c6kg();
        uint64_t r33; bool o34 = __builtin_mul_overflow(t31, t32, &r33);
        if (o34) gm_trap("integer overflow in `*`", gm_srcp0l171g2m7ho, 352, 29);
        uint64_t t35 = r33;
        void * t36 = gm_l0;
        uint32_t t37 = GM_LD(uint32_t, ((((uint8_t *)t36) + 1680) + 40));
        uint32_t t38 = gm_f_add_coro_k13bkpe((void *)NULL, cx, NULL, t15, &t21, t35, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t38;
    }
    void * t39 = gm_l0;
    void * t40 = GM_LD(void *, ((((uint8_t *)t39) + 1024) + 8));
    uint64_t t41 = GM_LD(uint64_t, (((((uint8_t *)t39) + 1024) + 8) + 8));
    uint32_t t42 = gm_l7;
    if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srcp0l171g2m7ho, 353, 13);
    void * t43 = (void *)(((uint8_t *)t40) + (uintptr_t)t42 * 320);
    gm_l8 = t43;
    void * t44 = gm_l8;
    gm_tn68el8d14vku t45 = gm_l1;
    GM_ST(gm_tn68el8d14vku, (((uint8_t *)t44) + 184), t45);
    {
        void * t46 = gm_l8;
        memmove((((uint8_t *)t46) + 208), ((uint8_t *)&gm_l3), 24);
    }
    void * t47 = gm_l8;
    uint64_t t48 = gm_l6;
    GM_ST(uint64_t, (((uint8_t *)t47) + 304), t48);
    {
        {
            void * t49 = gm_l0;
            gm_tn68el8d14vku t50 = gm_l1;
            void * t51 = gm_f_with_rec_2eah8tp(t49, GM_CONV(gm_csff7attl2ehc5, t50));
            gm_l11 = t51;
            uint8_t t52 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l11)) != 0);
            if (!t52) {
                goto gm_lb2;
            }
            void * t53 = GM_LD(void *, ((uint8_t *)&gm_l11));
            gm_l9 = t53;
            void * t54 = gm_l9;
            void * t55 = (void *)(((uint8_t *)t54) + 72);
            uint32_t t56 = gm_l7;
            gm_b0_1 t57 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t55, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    uint32_t t58 = gm_l7;
    F.ret = t58;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_put_cont_vgnbja2(void * a0, gm_b16_8 a1, uint32_t a2, uint64_t a3);
inline __attribute__((aligned(4))) void gm_f_root_host_stack_e3obr0f(void *gm_out) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_root_host_stack_e3obr0f F;
    uint64_t gm_l0; /* n */
    gm_b16_8 gm_l1; /* s */
    GM_STACK_CHECK(&F, 147u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_th2lqbo77pvsc gm_l2;
    uint64_t t7 = (uint64_t)((uint64_t)18446744073709551615ULL);
    uint8_t t8 = (t7 > ((uint64_t)4294967296ULL));
    if (t8) {
        uint64_t t9 = (uint64_t)((uint64_t)4294967296ULL);
        gm_l0 = t9;
    } else {
        uint64_t t10 = (uint64_t)((uint64_t)1073741824ULL);
        gm_l0 = t10;
    }
    {
        for (;;) {
            uint64_t t11 = gm_l0;
            uint64_t t12 = (uint64_t)t11;
            uint8_t t13 = (t12 >= ((uint64_t)1073741824ULL));
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        {
                            uint64_t t14 = gm_l0;
                            gm_f_host_stack_gpfprtr((void *)&gm_l2, t14);
                        }
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                        gm_l1 = t16;
                        {
                            gm_b16_8 t17 = gm_l1;
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t17);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t18 = gm_l0;
                if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcp0l171g2m7ho, 94, 9);
                uint64_t t19 = (uint64_t)(t18 / ((uint64_t)2ULL));
                gm_l0 = t19;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_root_host_stack_e3obr0f_c(void) { gm_th2lqbo77pvsc gm_r; gm_f_root_host_stack_e3obr0f(&gm_r); return gm_r; }
inline __attribute__((aligned(4))) gm_tljvbvj59adij gm_f_run_coroutines_0a7hn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1) {
    struct gm_fr_run_coroutines_0a7hn79 F;
    GM_STACK_CHECK(&F, 881u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    {
        {
            void * t5 = F.l0;
            void * t6 = (void *)((((uint8_t *)t5) + 1024) + 8);
            gm_th2lqbo77pvsc t7;
            memset(&t7, 0, sizeof t7);
            void * t8 = F.l0;
            void * t9 = t8;
            gm_b16_8 t10 = gm_f_empty_slice_ijtp9lo();
            gm_tbn7ncobn33o2 t11;
            memset(&t11, 0, sizeof t11);
            gm_tn68el8d14vku t12;
            GM_ST(uint32_t, (uint8_t *)&t12 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t12 + 0), ((uint64_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t12 + 8), ((uint32_t)0ULL));
            gm_ti21gmc3edt0a t13;
            memset(&t13, 0, sizeof t13);
            gm_tl2g3fsjpi9op t14;
            GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t14 + 16, 0);
            GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0ULL));
            gm_t21ecqb9qn9j9 t15;
            GM_ST(uint16_t, (uint8_t *)&t15 + 26, 0);
            GM_ST(uint32_t, (uint8_t *)&t15 + 28, 0);
            GM_ST(uint32_t, (uint8_t *)&t15 + 316, 0);
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t15 + 0), t7);
            GM_ST(uint8_t, ((uint8_t *)&t15 + 24), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t15 + 25), ((uint8_t)0));
            GM_ST(void *, ((uint8_t *)&t15 + 32), t9);
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 40), t10);
            GM_ST(gm_tbn7ncobn33o2, ((uint8_t *)&t15 + 56), t11);
            GM_ST(gm_tn68el8d14vku, ((uint8_t *)&t15 + 184), t12);
            GM_ST(uint64_t, ((uint8_t *)&t15 + 200), ((uint64_t)0ULL));
            GM_ST(gm_tl2g3fsjpi9op, ((uint8_t *)&t15 + 208), t14);
            GM_ST(gm_ti21gmc3edt0a, ((uint8_t *)&t15 + 232), t13);
            GM_ST(uint64_t, ((uint8_t *)&t15 + 304), ((uint64_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t15 + 312), ((uint32_t)0ULL));
            gm_b0_1 t16 = gm_f_push_vpv1j2p((void *)NULL, cx, NULL, t6, &t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t17 = F.l0;
        gm_t3p0qn9o5e53o t18;
        GM_ST(void *, ((uint8_t *)&t18 + 0), t17);
        F.l2 = t18;
        {
            gm_f_root_host_stack_e3obr0f((void *)&F.l6);
        }
        uint8_t t19 = (uint8_t)((((uint8_t *)&F.l6))[16] != 0);
        if (!t19) gm_trap("unwrap of null", gm_srcp0l171g2m7ho, 237, 14);
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        F.l3 = t20;
        gm_b16_8 t21 = F.l3;
        {
            gm_with gw22; memset(&gw22, 0, sizeof gw22);
            void * t23 = (void *)((uint8_t *)&F.l2);
            void * t24 = t23;
            gm_node wn25 = {.eff = 734392322, .kind = GM_DECL, .clauses = gm_hd365sua5c99, .env = (void *)&t24, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = &gw22, .next = cx};
            gw22.body_cx = (&wn25);
            gm_fiber *fb49 = gm_fiber_new(&gw22, (uint8_t *)GM_LD(void *, ((uint8_t *)&t21)), GM_LD(uintptr_t, ((uint8_t *)&t21) + 8), gm_wb_run_coroutines_0a7hn79_0_26, 0, gm_srcp0l171g2m7ho, 239, 5);
            fb49->frame = &F; fb49->env = env; fb49->inst = inst; fb49->cx = (&wn25);
            gm_with_go(&gw22, fb49);
            for (;;) {
                if (gw22.event == GM_EV_PERFORM) {
                    gm_with_clause(&gw22);
                    if (gm_unw.kind == GM_RESUME) { gm_unw.kind = GM_NONE; gm_with_go(&gw22, gw22.next); continue; }
                    gm_with_end(&gw22, !(gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0), gm_srcp0l171g2m7ho, 239, 5);
                } else if (gw22.event_fiber == fb49 && !gm_unw.kind) {
                    gm_with_end(&gw22, false, gm_srcp0l171g2m7ho, 239, 5);
                    goto gm_lb2;
                } else {
                    if (!gm_unw.kind) gm_trap("a fiber's function returned", gm_srcp0l171g2m7ho, 239, 5);
                    gm_with_end(&gw22, true, gm_srcp0l171g2m7ho, 239, 5);
                }
                if (!gm_unw.kind) gm_trap("internal error: a `ctl` clause finished normally", gm_srcp0l171g2m7ho, 239, 5);
                goto gm_ll51;
gm_ll51:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
                gm_unw.kind = GM_NONE; goto we50; }
                goto gm_ld4_1;
            }
        }
we50:;
        F.l7 = F.w0;
gm_lb2:;
        gm_tljvbvj59adij t52 = F.l7;
        F.l5 = t52;
    }
    {
        void * t54 = GM_LD(void *, ((uint8_t *)&F.l3));
        gm_x_free_7ca7vfb(t54);
    }
    goto gm_ls55;
gm_ld4_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t57 = GM_LD(void *, ((uint8_t *)&F.l3));
        gm_x_free_7ca7vfb(t57);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls55:;
gm_lb1:;
    gm_tljvbvj59adij t58 = F.l5;
    F.ret = t58;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tljvbvj59adij gm_f_run_coroutines_0a7hn79_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1) {
    struct gm_fr_run_coroutines_0a7hn79 F;
    GM_STACK_CHECK(&F, 881u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    {
        {
            void * t5 = F.l0;
            void * t6 = (void *)((((uint8_t *)t5) + 1024) + 8);
            gm_th2lqbo77pvsc t7;
            memset(&t7, 0, sizeof t7);
            void * t8 = F.l0;
            void * t9 = t8;
            gm_b16_8 t10 = gm_f_empty_slice_ijtp9lo();
            gm_tbn7ncobn33o2 t11;
            memset(&t11, 0, sizeof t11);
            gm_tn68el8d14vku t12;
            GM_ST(uint32_t, (uint8_t *)&t12 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t12 + 0), ((uint64_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t12 + 8), ((uint32_t)0ULL));
            gm_ti21gmc3edt0a t13;
            memset(&t13, 0, sizeof t13);
            gm_tl2g3fsjpi9op t14;
            GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t14 + 16, 0);
            GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0ULL));
            gm_t21ecqb9qn9j9 t15;
            GM_ST(uint16_t, (uint8_t *)&t15 + 26, 0);
            GM_ST(uint32_t, (uint8_t *)&t15 + 28, 0);
            GM_ST(uint32_t, (uint8_t *)&t15 + 316, 0);
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t15 + 0), t7);
            GM_ST(uint8_t, ((uint8_t *)&t15 + 24), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t15 + 25), ((uint8_t)0));
            GM_ST(void *, ((uint8_t *)&t15 + 32), t9);
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 40), t10);
            GM_ST(gm_tbn7ncobn33o2, ((uint8_t *)&t15 + 56), t11);
            GM_ST(gm_tn68el8d14vku, ((uint8_t *)&t15 + 184), t12);
            GM_ST(uint64_t, ((uint8_t *)&t15 + 200), ((uint64_t)0ULL));
            GM_ST(gm_tl2g3fsjpi9op, ((uint8_t *)&t15 + 208), t14);
            GM_ST(gm_ti21gmc3edt0a, ((uint8_t *)&t15 + 232), t13);
            GM_ST(uint64_t, ((uint8_t *)&t15 + 304), ((uint64_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t15 + 312), ((uint32_t)0ULL));
            gm_b0_1 t16 = gm_f_push_vpv1j2p_s8bq5vr((void *)NULL, cx, NULL, t6, &t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t17 = F.l0;
        gm_t3p0qn9o5e53o t18;
        GM_ST(void *, ((uint8_t *)&t18 + 0), t17);
        F.l2 = t18;
        {
            gm_f_root_host_stack_e3obr0f((void *)&F.l6);
        }
        uint8_t t19 = (uint8_t)((((uint8_t *)&F.l6))[16] != 0);
        if (!t19) gm_trap("unwrap of null", gm_srcp0l171g2m7ho, 237, 14);
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        F.l3 = t20;
        gm_b16_8 t21 = F.l3;
        {
            gm_with gw22; memset(&gw22, 0, sizeof gw22);
            void * t23 = (void *)((uint8_t *)&F.l2);
            void * t24 = t23;
            gm_node wn25 = {.eff = 734392322, .kind = GM_DECL, .clauses = gm_hd365sua5c99, .env = (void *)&t24, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = &gw22, .next = cx};
            gw22.body_cx = (&wn25);
            gm_fiber *fb49 = gm_fiber_new(&gw22, (uint8_t *)GM_LD(void *, ((uint8_t *)&t21)), GM_LD(uintptr_t, ((uint8_t *)&t21) + 8), gm_wb_run_coroutines_0a7hn79_s8bq5vr_0_26, 0, gm_srcp0l171g2m7ho, 239, 5);
            fb49->frame = &F; fb49->env = env; fb49->inst = inst; fb49->cx = (&wn25);
            gm_with_go(&gw22, fb49);
            for (;;) {
                if (gw22.event == GM_EV_PERFORM) {
                    gm_with_clause(&gw22);
                    if (gm_unw.kind == GM_RESUME) { gm_unw.kind = GM_NONE; gm_with_go(&gw22, gw22.next); continue; }
                    gm_with_end(&gw22, !(gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0), gm_srcp0l171g2m7ho, 239, 5);
                } else if (gw22.event_fiber == fb49 && !gm_unw.kind) {
                    gm_with_end(&gw22, false, gm_srcp0l171g2m7ho, 239, 5);
                    goto gm_lb2;
                } else {
                    if (!gm_unw.kind) gm_trap("a fiber's function returned", gm_srcp0l171g2m7ho, 239, 5);
                    gm_with_end(&gw22, true, gm_srcp0l171g2m7ho, 239, 5);
                }
                if (!gm_unw.kind) gm_trap("internal error: a `ctl` clause finished normally", gm_srcp0l171g2m7ho, 239, 5);
                goto gm_ll51;
gm_ll51:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
                gm_unw.kind = GM_NONE; goto we50; }
                goto gm_ld4_1;
            }
        }
we50:;
        F.l7 = F.w0;
gm_lb2:;
        gm_tljvbvj59adij t52 = F.l7;
        F.l5 = t52;
    }
    {
        void * t54 = GM_LD(void *, ((uint8_t *)&F.l3));
        gm_x_free_7ca7vfb(t54);
    }
    goto gm_ls55;
gm_ld4_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t57 = GM_LD(void *, ((uint8_t *)&F.l3));
        gm_x_free_7ca7vfb(t57);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls55:;
gm_lb1:;
    gm_tljvbvj59adij t58 = F.l5;
    F.ret = t58;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tljvbvj59adij gm_f_run_coroutines_0a7hn79_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1) {
    struct gm_fr_run_coroutines_0a7hn79 F;
    GM_STACK_CHECK(&F, 881u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    {
        {
            void * t5 = F.l0;
            void * t6 = (void *)((((uint8_t *)t5) + 1024) + 8);
            gm_th2lqbo77pvsc t7;
            memset(&t7, 0, sizeof t7);
            void * t8 = F.l0;
            void * t9 = t8;
            gm_b16_8 t10 = gm_f_empty_slice_ijtp9lo();
            gm_tbn7ncobn33o2 t11;
            memset(&t11, 0, sizeof t11);
            gm_tn68el8d14vku t12;
            GM_ST(uint32_t, (uint8_t *)&t12 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t12 + 0), ((uint64_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t12 + 8), ((uint32_t)0ULL));
            gm_ti21gmc3edt0a t13;
            memset(&t13, 0, sizeof t13);
            gm_tl2g3fsjpi9op t14;
            GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t14 + 16, 0);
            GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0ULL));
            gm_t21ecqb9qn9j9 t15;
            GM_ST(uint16_t, (uint8_t *)&t15 + 26, 0);
            GM_ST(uint32_t, (uint8_t *)&t15 + 28, 0);
            GM_ST(uint32_t, (uint8_t *)&t15 + 316, 0);
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t15 + 0), t7);
            GM_ST(uint8_t, ((uint8_t *)&t15 + 24), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t15 + 25), ((uint8_t)0));
            GM_ST(void *, ((uint8_t *)&t15 + 32), t9);
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 40), t10);
            GM_ST(gm_tbn7ncobn33o2, ((uint8_t *)&t15 + 56), t11);
            GM_ST(gm_tn68el8d14vku, ((uint8_t *)&t15 + 184), t12);
            GM_ST(uint64_t, ((uint8_t *)&t15 + 200), ((uint64_t)0ULL));
            GM_ST(gm_tl2g3fsjpi9op, ((uint8_t *)&t15 + 208), t14);
            GM_ST(gm_ti21gmc3edt0a, ((uint8_t *)&t15 + 232), t13);
            GM_ST(uint64_t, ((uint8_t *)&t15 + 304), ((uint64_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t15 + 312), ((uint32_t)0ULL));
            gm_b0_1 t16 = gm_f_push_vpv1j2p_sso7d0d((void *)NULL, cx, NULL, t6, &t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t17 = F.l0;
        gm_t3p0qn9o5e53o t18;
        GM_ST(void *, ((uint8_t *)&t18 + 0), t17);
        F.l2 = t18;
        {
            gm_f_root_host_stack_e3obr0f((void *)&F.l6);
        }
        uint8_t t19 = (uint8_t)((((uint8_t *)&F.l6))[16] != 0);
        if (!t19) gm_trap("unwrap of null", gm_srcp0l171g2m7ho, 237, 14);
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        F.l3 = t20;
        gm_b16_8 t21 = F.l3;
        {
            gm_with gw22; memset(&gw22, 0, sizeof gw22);
            void * t23 = (void *)((uint8_t *)&F.l2);
            void * t24 = t23;
            gm_node wn25 = {.eff = 734392322, .kind = GM_DECL, .clauses = gm_hd365sua5c99, .env = (void *)&t24, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = &gw22, .next = cx};
            gw22.body_cx = (&wn25);
            gm_fiber *fb49 = gm_fiber_new(&gw22, (uint8_t *)GM_LD(void *, ((uint8_t *)&t21)), GM_LD(uintptr_t, ((uint8_t *)&t21) + 8), gm_wb_run_coroutines_0a7hn79_sso7d0d_0_26, 0, gm_srcp0l171g2m7ho, 239, 5);
            fb49->frame = &F; fb49->env = env; fb49->inst = inst; fb49->cx = (&wn25);
            gm_with_go(&gw22, fb49);
            for (;;) {
                if (gw22.event == GM_EV_PERFORM) {
                    gm_with_clause(&gw22);
                    if (gm_unw.kind == GM_RESUME) { gm_unw.kind = GM_NONE; gm_with_go(&gw22, gw22.next); continue; }
                    gm_with_end(&gw22, !(gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0), gm_srcp0l171g2m7ho, 239, 5);
                } else if (gw22.event_fiber == fb49 && !gm_unw.kind) {
                    gm_with_end(&gw22, false, gm_srcp0l171g2m7ho, 239, 5);
                    goto gm_lb2;
                } else {
                    if (!gm_unw.kind) gm_trap("a fiber's function returned", gm_srcp0l171g2m7ho, 239, 5);
                    gm_with_end(&gw22, true, gm_srcp0l171g2m7ho, 239, 5);
                }
                if (!gm_unw.kind) gm_trap("internal error: a `ctl` clause finished normally", gm_srcp0l171g2m7ho, 239, 5);
                goto gm_ll51;
gm_ll51:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
                gm_unw.kind = GM_NONE; goto we50; }
                goto gm_ld4_1;
            }
        }
we50:;
        F.l7 = F.w0;
gm_lb2:;
        gm_tljvbvj59adij t52 = F.l7;
        F.l5 = t52;
    }
    {
        void * t54 = GM_LD(void *, ((uint8_t *)&F.l3));
        gm_x_free_7ca7vfb(t54);
    }
    goto gm_ls55;
gm_ld4_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t57 = GM_LD(void *, ((uint8_t *)&F.l3));
        gm_x_free_7ca7vfb(t57);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls55:;
gm_lb1:;
    gm_tljvbvj59adij t58 = F.l5;
    F.ret = t58;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_same_key_a5oh9pl(gm_csff7attl2ehc5 a0, gm_csff7attl2ehc5 a1);
extern __attribute__((aligned(4))) void gm_f_set_stack_floor_f15muof(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_switch_to_gq9vlt3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2, uint32_t a3, const void * a4) {
    struct gm_fr_switch_to_gq9vlt3 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_tn68el8d14vku gm_l2; /* key */
    uint32_t gm_l3; /* fiber */
    void * gm_l5; /* rec */
    uint8_t gm_l6; /* resuming */
    GM_STACK_CHECK(&F, 447u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&F.l4, a4, sizeof F.l4);
    uint8_t gm_l7;
    void * gm_l8;
    gm_tl2g3fsjpi9op gm_l9;
    void * t10 = gm_l0;
    gm_tn68el8d14vku t11 = gm_l2;
    void * t12 = gm_f_with_rec_2eah8tp(t10, GM_CONV(gm_csff7attl2ehc5, t11));
    gm_l8 = t12;
    {
        {
            uint8_t t13 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
            if (t13) {
                goto gm_lb2;
            }
            gm_l7 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l7 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 498, 8);
    }
gm_lb1:;
    uint8_t t14 = gm_l7;
    if (t14) {
        void * t15 = gm_l0;
        gm_tl874t2atnlh3 t16 = gm_l1;
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_skq2uj9oi1243));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(40));
        gm_t76123gfet73g t18;
        gm_f_trap_qh84l9d((void *)&t18, (void *)NULL, cx, NULL, t15, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_tv90d8meul1fb *)gm_out), 0, sizeof (*(gm_tv90d8meul1fb *)gm_out));
        ((uint8_t *)&(*(gm_tv90d8meul1fb *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tv90d8meul1fb *)gm_out) + 8), t18);
        goto gm_fdone;
    }
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((((uint8_t *)t19) + 1024) + 8));
    uint64_t t21 = GM_LD(uint64_t, (((((uint8_t *)t19) + 1024) + 8) + 8));
    uint32_t t22 = gm_l3;
    if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcp0l171g2m7ho, 499, 13);
    void * t23 = (void *)(((uint8_t *)t20) + (uintptr_t)t22 * 320);
    gm_l5 = t23;
    {
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)1ULL));
            if (!t25) {
                goto gm_lb5;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb4;
        }
gm_lb5:;
        {
            gm_l6 = ((uint8_t)0);
            goto gm_lb4;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 500, 17);
    }
gm_lb4:;
    {
        void * t26 = gm_l5;
        uint8_t t27 = gm_l6;
        if (t27) {
            GM_ST(uint8_t, (uint8_t *)&gm_l9 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l9 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l9 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l9 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l9 + 16, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l9 + 0), ((uint8_t)0ULL));
        } else {
            GM_ST(uint8_t, (uint8_t *)&gm_l9 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l9 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l9 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l9 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l9 + 16, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l9 + 0), ((uint8_t)2ULL));
        }
        memmove((((uint8_t *)t26) + 208), ((uint8_t *)&gm_l9), 24);
    }
    {
        {
            void * t28 = gm_l5;
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t28) + 24));
            uint8_t t30 = (uint8_t)!t29;
            if (!t30) {
                goto gm_lb8;
            }
            uint8_t t31 = gm_l6;
            uint8_t t32 = (uint8_t)!t31;
            if (!t32) {
                goto gm_lb8;
            }
            {
                void * t33 = gm_l5;
                gm_ti21gmc3edt0a t34;
                memset(&t34, 0, sizeof t34);
                GM_ST(gm_ti21gmc3edt0a, (((uint8_t *)t33) + 232), t34);
            }
            void * t35 = gm_l5;
            GM_ST(uint8_t, (((uint8_t *)t35) + 25), ((uint8_t)1));
            {
                gm_t9hl37efuvhj8 t36;
                memset(&t36, 0, sizeof t36);
                GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)0ULL));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tv90d8meul1fb *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tv90d8meul1fb *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tv90d8meul1fb *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tv90d8meul1fb *)gm_out))[0] = 0;
                GM_ST(gm_t9hl37efuvhj8, ((uint8_t *)&(*(gm_tv90d8meul1fb *)gm_out) + 8), t36);
                goto gm_fdone;
            }
        }
gm_lb8:;
    }
gm_lb7:;
    {
        void * t37 = gm_l0;
        uint32_t t38 = gm_l3;
        gm_t9hl37efuvhj8 t39;
        gm_f_handoff_mtsh8r2((void *)&t39, (void *)NULL, cx, NULL, t37, t38, &(*(gm_t9hl37efuvhj8 *)((uint8_t *)&F.l4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tv90d8meul1fb *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tv90d8meul1fb *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tv90d8meul1fb *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tv90d8meul1fb *)gm_out))[0] = 0;
        GM_ST(gm_t9hl37efuvhj8, ((uint8_t *)&(*(gm_tv90d8meul1fb *)gm_out) + 8), t39);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_transfer_oerg5af(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_transfer_oerg5af F;
    void * gm_l0; /* self */
    uint32_t gm_l1; /* to */
    gm_b16_8 gm_l2; /* k */
    void * gm_l3; /* f */
    void * gm_l4; /* cur */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    gm_b16_8 gm_l8; /* x */
    gm_b16_8 gm_l9; /* r */
    void * gm_l10; /* target */
    gm_b16_8 gm_l11; /* r */
    GM_STACK_CHECK(&F, 836u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_node gm_inst = *inst; inst = &gm_inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    void * t11 = (void *)(((uint8_t *)t10) + 1024);
    gm_l3 = t11;
    void * t12 = gm_l3;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 8));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
    void * t15 = gm_l3;
    uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)t15));
    if ((uintptr_t)t16 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t16, t14, gm_srcp0l171g2m7ho, 32, 17);
    void * t17 = (void *)(((uint8_t *)t13) + (uintptr_t)t16 * 320);
    gm_l4 = t17;
    void * t18 = gm_l4;
    uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t18) + 25));
    if (t19) {
        gm_b16_8 t20 = gm_l2;
        gm_cancel_cont(inst->fw, ((uint8_t *)&t20), gm_srcp0l171g2m7ho, 36, 13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t21 = gm_l3;
        void * t22 = (void *)(((uint8_t *)t21) + 160);
        void * t23 = gm_l4;
        gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)t23) + 40));
        gm_b0_1 t25 = gm_f_push_rluch9r((void *)NULL, cx, NULL, t22, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t26 = gm_l4;
        gm_b16_8 t27 = gm_f_empty_slice_ijtp9lo();
        GM_ST(gm_b16_8, (((uint8_t *)t26) + 40), t27);
    } else {
        void * t28 = gm_l4;
        gm_b16_8 t29 = gm_l2;
        gm_th2lqbo77pvsc t30;
        GM_ST(uint8_t, (uint8_t *)&t30 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t30 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t30 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t30), t29);
        ((uint8_t *)&t30)[16] = 1;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t28), t30);
    }
    void * t31 = gm_l3;
    uint32_t t32 = gm_l1;
    GM_ST(uint32_t, ((uint8_t *)t31), t32);
    uint32_t t33 = gm_l1;
    uint8_t t34 = ((t33 == ((uint32_t)4294967295ULL)));
    if (t34) {
        gm_l6 = ((uint64_t)1ULL);
        void * t35 = gm_l3;
        uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t35) + 8) + 8));
        gm_l5 = t36;
        {
            for (;;) {
                uint64_t t37 = gm_l6;
                uint64_t t38 = gm_l5;
                uint8_t t39 = (t37 < t38);
                if (!t39) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t40 = gm_l6;
                            gm_l7 = t40;
                            {
                                {
                                    void * t41 = gm_l3;
                                    void * t42 = GM_LD(void *, (((uint8_t *)t41) + 8));
                                    uint64_t t43 = GM_LD(uint64_t, ((((uint8_t *)t41) + 8) + 8));
                                    uint64_t t44 = gm_l7;
                                    if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_srcp0l171g2m7ho, 47, 25);
                                    uint8_t t45 = (uint8_t)(((((uint8_t *)t42) + (uintptr_t)t44 * 320))[16] != 0);
                                    if (!t45) {
                                        goto gm_lb7;
                                    }
                                    gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)t42) + (uintptr_t)t44 * 320));
                                    gm_l8 = t46;
                                    void * t47 = gm_l3;
                                    void * t48 = GM_LD(void *, (((uint8_t *)t47) + 8));
                                    uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 8) + 8));
                                    uint64_t t50 = gm_l7;
                                    if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srcp0l171g2m7ho, 48, 21);
                                    gm_th2lqbo77pvsc t51;
                                    memset(&t51, 0, sizeof t51);
                                    GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t48) + (uintptr_t)t50 * 320), t51);
                                    gm_b16_8 t52 = gm_l8;
                                    gm_cancel_cont(inst->fw, ((uint8_t *)&t52), gm_srcp0l171g2m7ho, 49, 21);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 46, 13);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t53 = gm_l6;
                uint64_t t54 = (uint64_t)((uint64_t)t53 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t54;
            }
        }
gm_lb1:;
        void * t55 = gm_l3;
        GM_ST(uint32_t, ((uint8_t *)t55), ((uint32_t)0ULL));
        void * t56 = gm_l3;
        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 8));
        uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t56) + 8) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t58, gm_srcp0l171g2m7ho, 53, 18);
        uint8_t t59 = (uint8_t)(((((uint8_t *)t57) + (uintptr_t)((uint64_t)0ULL) * 320))[16] != 0);
        if (t59) {
            gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)t57) + (uintptr_t)((uint64_t)0ULL) * 320));
            gm_l9 = t60;
        } else {
            gm_trap("reached `@unreachable()`", gm_srcp0l171g2m7ho, 53, 34);
        }
        void * t61 = gm_l3;
        void * t62 = GM_LD(void *, (((uint8_t *)t61) + 8));
        uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t61) + 8) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t63, gm_srcp0l171g2m7ho, 54, 13);
        gm_th2lqbo77pvsc t64;
        memset(&t64, 0, sizeof t64);
        GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t62) + (uintptr_t)((uint64_t)0ULL) * 320), t64);
        gm_b16_8 t65 = gm_l9;
        void *rp66 = gm_resume(inst->fw, ((uint8_t *)&t65), gm_srcp0l171g2m7ho, 55, 13);
        (void)rp66;
        gm_unw.kind = GM_RESUME; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
        goto gm_lad;
    }
    void * t67 = gm_l3;
    void * t68 = GM_LD(void *, (((uint8_t *)t67) + 8));
    uint64_t t69 = GM_LD(uint64_t, ((((uint8_t *)t67) + 8) + 8));
    uint32_t t70 = gm_l1;
    if ((uintptr_t)t70 >= (uintptr_t)(t69)) gm_trap_index((uintptr_t)t70, t69, gm_srcp0l171g2m7ho, 57, 20);
    void * t71 = (void *)(((uint8_t *)t68) + (uintptr_t)t70 * 320);
    gm_l10 = t71;
    void * t72 = gm_l10;
    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)t72) + 24));
    uint8_t t74 = (uint8_t)!t73;
    if (t74) {
        void * t75 = gm_l10;
        GM_ST(uint8_t, (((uint8_t *)t75) + 24), ((uint8_t)1));
        void * t76 = gm_l10;
        void * t77 = GM_LD(void *, (((uint8_t *)t76) + 32));
        void * t78 = gm_l10;
        gm_b16_8 t79 = GM_LD(gm_b16_8, (((uint8_t *)t78) + 40));
        gm_fiber *nf83 = gm_fiber_new(inst->fw, (uint8_t *)GM_LD(void *, ((uint8_t *)&t79)), GM_LD(uintptr_t, ((uint8_t *)&t79) + 8), gm_fs_transfer_oerg5af_80, 8, gm_srcp0l171g2m7ho, 60, 20);
        nf83->fn = (void *)((void *)gm_f_coro_entry_62llbbf); nf83->cx = inst->fw->body_cx;
        GM_ST(void *, nf83->arg, t77);
        gm_cont kc84 = gm_fiber_cont(inst->fw, nf83);
        gm_b16_8 t85 = GM_LD(gm_b16_8, &kc84);
        void *rp86 = gm_resume(inst->fw, ((uint8_t *)&t85), gm_srcp0l171g2m7ho, 60, 13);
        (void)rp86;
        gm_unw.kind = GM_RESUME; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
        goto gm_lad;
    }
    void * t87 = gm_l10;
    uint8_t t88 = (uint8_t)((((uint8_t *)t87))[16] != 0);
    if (t88) {
        gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)t87));
        gm_l11 = t89;
    } else {
        gm_trap("reached `@unreachable()`", gm_srcp0l171g2m7ho, 62, 26);
    }
    void * t90 = gm_l10;
    gm_th2lqbo77pvsc t91;
    memset(&t91, 0, sizeof t91);
    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t90), t91);
    gm_b16_8 t92 = gm_l11;
    void *rp93 = gm_resume(inst->fw, ((uint8_t *)&t92), gm_srcp0l171g2m7ho, 64, 9);
    (void)rp93;
    gm_unw.kind = GM_RESUME; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
    goto gm_lad;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_with_rec_2eah8tp(void * a0, gm_csff7attl2ehc5 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_with_rec_2eah8tp F;
    void * gm_l0; /* m */
    gm_tn68el8d14vku gm_l1; /* key */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    void * gm_l5; /* w */
    GM_STACK_CHECK_SHALLOW(&F, 219u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tn68el8d14vku, a1);
    gm_l3 = ((uint64_t)0ULL);
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((((uint8_t *)t9) + 1024) + 48) + 8));
    gm_l2 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l3;
            uint64_t t12 = gm_l2;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l3;
                        gm_l4 = t14;
                        void * t15 = gm_l0;
                        void * t16 = GM_LD(void *, ((((uint8_t *)t15) + 1024) + 48));
                        uint64_t t17 = GM_LD(uint64_t, (((((uint8_t *)t15) + 1024) + 48) + 8));
                        uint64_t t18 = gm_l4;
                        if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srcp0l171g2m7ho, 332, 15);
                        void * t19 = (void *)(((uint8_t *)t16) + (uintptr_t)t18 * 128);
                        gm_l5 = t19;
                        {
                            {
                                void * t20 = gm_l5;
                                uint64_t t21 = GM_LD(uint64_t, ((uint8_t *)t20));
                                uint64_t t22 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
                                uint8_t t23 = ((t21 == t22));
                                if (!t23) {
                                    goto gm_lb7;
                                }
                                void * t24 = gm_l5;
                                uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)t24) + 8));
                                uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
                                uint8_t t27 = ((t25 == t26));
                                if (!t27) {
                                    goto gm_lb7;
                                }
                                void * t28 = gm_l5;
                                F.ret = t28;
                                goto gm_fret;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp0l171g2m7ho, 331, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l3;
            uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t30;
        }
    }
gm_lb1:;
    F.ret = ((void *)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
void gm_fs_transfer_oerg5af_80(gm_fiber *fb) {
    void * t81 = GM_LD(void *, fb->arg);
    void * t82 = fb->fn;
    if (GM_PTR_TAGGED(t82)) {
        ((void (*)(void *))GM_PTR_UNTAG(t82))(t81);
    } else {
        ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t82)(NULL, fb->cx, NULL, t81);
    }
}
void gm_pt_coro_main_hqntcv4_145(void *req, gm_cont k) { struct gm_pr_coro_main_hqntcv4_145 *r = (struct gm_pr_coro_main_hqntcv4_145 *)req; gm_node *n = r->n; gm_b16_8 kb; memset(&kb, 0, sizeof kb); memcpy(&kb, &k, sizeof k); ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, gm_b16_8))n->clauses[0])(n->env, n->hctx, n, r->a0, kb); }
void gm_pt_handoff_mtsh8r2_23(void *req, gm_cont k) { struct gm_pr_handoff_mtsh8r2_23 *r = (struct gm_pr_handoff_mtsh8r2_23 *)req; gm_node *n = r->n; gm_b16_8 kb; memset(&kb, 0, sizeof kb); memcpy(&kb, &k, sizeof k); ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, gm_b16_8))n->clauses[0])(n->env, n->hctx, n, r->a0, kb); }
void gm_pt_run_coroutines_0a7hn79_46(void *req, gm_cont k) { struct gm_pr_run_coroutines_0a7hn79_46 *r = (struct gm_pr_run_coroutines_0a7hn79_46 *)req; gm_node *n = r->n; gm_b16_8 kb; memset(&kb, 0, sizeof kb); memcpy(&kb, &k, sizeof k); ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, gm_b16_8))n->clauses[0])(n->env, n->hctx, n, r->a0, kb); }
void gm_pt_run_coroutines_0a7hn79_s8bq5vr_46(void *req, gm_cont k) { struct gm_pr_run_coroutines_0a7hn79_s8bq5vr_46 *r = (struct gm_pr_run_coroutines_0a7hn79_s8bq5vr_46 *)req; gm_node *n = r->n; gm_b16_8 kb; memset(&kb, 0, sizeof kb); memcpy(&kb, &k, sizeof k); ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, gm_b16_8))n->clauses[0])(n->env, n->hctx, n, r->a0, kb); }
void gm_pt_run_coroutines_0a7hn79_sso7d0d_46(void *req, gm_cont k) { struct gm_pr_run_coroutines_0a7hn79_sso7d0d_46 *r = (struct gm_pr_run_coroutines_0a7hn79_sso7d0d_46 *)req; gm_node *n = r->n; gm_b16_8 kb; memset(&kb, 0, sizeof kb); memcpy(&kb, &k, sizeof k); ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, gm_b16_8))n->clauses[0])(n->env, n->hctx, n, r->a0, kb); }
void gm_wb_run_coroutines_0a7hn79_0_26(gm_fiber *fb) {
    struct gm_fr_run_coroutines_0a7hn79 *gm_Fp = (struct gm_fr_run_coroutines_0a7hn79 *)fb->frame;
    void *env = fb->env; gm_node *cx = fb->cx; gm_node *inst = fb->inst;
    (void)env; (void)cx; (void)inst;
#define F (*gm_Fp)
    void * t28 = F.l0;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    gm_f_set_stack_floor_f15muof(t28, t29);
    gm_closure t30 = F.l1;
    gm_closure t31 = t30;
    gm_node *ccx32 = t31.cx;
    gm_node cn33; { gm_node *f = gm_find(cx, 515083575); if (f) { cn33 = *f; cn33.next = ccx32; ccx32 = &cn33; } }
    gm_node cn34; { gm_node *f = gm_find(cx, 2063121243); if (f) { cn34 = *f; cn34.next = ccx32; ccx32 = &cn34; } }
    gm_node cn35; { gm_node *f = gm_find(cx, 621690230); if (f) { cn35 = *f; cn35.next = ccx32; ccx32 = &cn35; } }
    gm_node cn36; { gm_node *f = gm_find(cx, 587034433); if (f) { cn36 = *f; cn36.next = ccx32; ccx32 = &cn36; } }
    gm_node cn37; { gm_node *f = gm_find(cx, 1119945002); if (f) { cn37 = *f; cn37.next = ccx32; ccx32 = &cn37; } }
    gm_node cn38; { gm_node *f = gm_find(cx, 1579066750); if (f) { cn38 = *f; cn38.next = ccx32; ccx32 = &cn38; } }
    gm_node cn39; { gm_node *f = gm_find(cx, 1087599154); if (f) { cn39 = *f; cn39.next = ccx32; ccx32 = &cn39; } }
    gm_node cn40; { gm_node *f = gm_find(cx, 2126215853); if (f) { cn40 = *f; cn40.next = ccx32; ccx32 = &cn40; } }
    gm_node cn41; { gm_node *f = gm_find(cx, 2119230); if (f) { cn41 = *f; cn41.next = ccx32; ccx32 = &cn41; } }
    gm_node cn42; { gm_node *f = gm_find(cx, 734392322); if (f) { cn42 = *f; cn42.next = ccx32; ccx32 = &cn42; } }
    void * t43 = t31.code;
    gm_tljvbvj59adij t44;
    if (GM_PTR_TAGGED(t43)) {
        t44 = ((gm_tljvbvj59adij (*)(void))GM_PTR_UNTAG(t43))();
    } else {
        t44 = ((gm_tljvbvj59adij (*)(void *, gm_node *, gm_node *))t43)(t31.env, ccx32, NULL);
    }
    if (gm_unw.kind) {
        goto gm_fprop;
    }
    F.l4 = t44;
    gm_node *pn45 = gm_find(cx, 734392322);
    if (!pn45) gm_trap("no handler installed for effect `Coro`", gm_srcp0l171g2m7ho, 244, 9);
    struct gm_pr_run_coroutines_0a7hn79_46 pr47 = {pn45, ((uint32_t)4294967295ULL)};
    gm_ctl_perform(pn45->fw, gm_pt_run_coroutines_0a7hn79_46, &pr47, NULL);
    if (gm_unw.kind) {
        goto gm_fprop;
    }
    gm_tljvbvj59adij t48 = F.l4;
    F.l7 = t48;
gm_lb27:;
gm_fprop:;
    gm_fiber_finish(fb);
#undef F
}
void gm_wb_run_coroutines_0a7hn79_s8bq5vr_0_26(gm_fiber *fb) {
    struct gm_fr_run_coroutines_0a7hn79 *gm_Fp = (struct gm_fr_run_coroutines_0a7hn79 *)fb->frame;
    void *env = fb->env; gm_node *cx = fb->cx; gm_node *inst = fb->inst;
    (void)env; (void)cx; (void)inst;
#define F (*gm_Fp)
    void * t28 = F.l0;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    gm_f_set_stack_floor_f15muof(t28, t29);
    gm_closure t30 = F.l1;
    gm_closure t31 = t30;
    gm_node *ccx32 = t31.cx;
    gm_node cn33; { gm_node *f = gm_find(cx, 515083575); if (f) { cn33 = *f; cn33.next = ccx32; ccx32 = &cn33; } }
    gm_node cn34; { gm_node *f = gm_find(cx, 2063121243); if (f) { cn34 = *f; cn34.next = ccx32; ccx32 = &cn34; } }
    gm_node cn35; { gm_node *f = gm_find(cx, 621690230); if (f) { cn35 = *f; cn35.next = ccx32; ccx32 = &cn35; } }
    gm_node cn36; { gm_node *f = gm_find(cx, 587034433); if (f) { cn36 = *f; cn36.next = ccx32; ccx32 = &cn36; } }
    gm_node cn37; { gm_node *f = gm_find(cx, 1119945002); if (f) { cn37 = *f; cn37.next = ccx32; ccx32 = &cn37; } }
    gm_node cn38; { gm_node *f = gm_find(cx, 1579066750); if (f) { cn38 = *f; cn38.next = ccx32; ccx32 = &cn38; } }
    gm_node cn39; { gm_node *f = gm_find(cx, 1087599154); if (f) { cn39 = *f; cn39.next = ccx32; ccx32 = &cn39; } }
    gm_node cn40; { gm_node *f = gm_find(cx, 2126215853); if (f) { cn40 = *f; cn40.next = ccx32; ccx32 = &cn40; } }
    gm_node cn41; { gm_node *f = gm_find(cx, 2119230); if (f) { cn41 = *f; cn41.next = ccx32; ccx32 = &cn41; } }
    gm_node cn42; { gm_node *f = gm_find(cx, 734392322); if (f) { cn42 = *f; cn42.next = ccx32; ccx32 = &cn42; } }
    void * t43 = t31.code;
    gm_tljvbvj59adij t44;
    if (GM_PTR_TAGGED(t43)) {
        t44 = ((gm_tljvbvj59adij (*)(void))GM_PTR_UNTAG(t43))();
    } else {
        t44 = ((gm_tljvbvj59adij (*)(void *, gm_node *, gm_node *))t43)(t31.env, ccx32, NULL);
    }
    if (gm_unw.kind) {
        goto gm_fprop;
    }
    F.l4 = t44;
    gm_node *pn45 = gm_find(cx, 734392322);
    if (!pn45) gm_trap("no handler installed for effect `Coro`", gm_srcp0l171g2m7ho, 244, 9);
    struct gm_pr_run_coroutines_0a7hn79_s8bq5vr_46 pr47 = {pn45, ((uint32_t)4294967295ULL)};
    gm_ctl_perform(pn45->fw, gm_pt_run_coroutines_0a7hn79_s8bq5vr_46, &pr47, NULL);
    if (gm_unw.kind) {
        goto gm_fprop;
    }
    gm_tljvbvj59adij t48 = F.l4;
    F.l7 = t48;
gm_lb27:;
gm_fprop:;
    gm_fiber_finish(fb);
#undef F
}
void gm_wb_run_coroutines_0a7hn79_sso7d0d_0_26(gm_fiber *fb) {
    struct gm_fr_run_coroutines_0a7hn79 *gm_Fp = (struct gm_fr_run_coroutines_0a7hn79 *)fb->frame;
    void *env = fb->env; gm_node *cx = fb->cx; gm_node *inst = fb->inst;
    (void)env; (void)cx; (void)inst;
#define F (*gm_Fp)
    void * t28 = F.l0;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    gm_f_set_stack_floor_f15muof(t28, t29);
    gm_closure t30 = F.l1;
    gm_closure t31 = t30;
    gm_node *ccx32 = t31.cx;
    gm_node cn33; { gm_node *f = gm_find(cx, 515083575); if (f) { cn33 = *f; cn33.next = ccx32; ccx32 = &cn33; } }
    gm_node cn34; { gm_node *f = gm_find(cx, 2063121243); if (f) { cn34 = *f; cn34.next = ccx32; ccx32 = &cn34; } }
    gm_node cn35; { gm_node *f = gm_find(cx, 621690230); if (f) { cn35 = *f; cn35.next = ccx32; ccx32 = &cn35; } }
    gm_node cn36; { gm_node *f = gm_find(cx, 587034433); if (f) { cn36 = *f; cn36.next = ccx32; ccx32 = &cn36; } }
    gm_node cn37; { gm_node *f = gm_find(cx, 1119945002); if (f) { cn37 = *f; cn37.next = ccx32; ccx32 = &cn37; } }
    gm_node cn38; { gm_node *f = gm_find(cx, 1579066750); if (f) { cn38 = *f; cn38.next = ccx32; ccx32 = &cn38; } }
    gm_node cn39; { gm_node *f = gm_find(cx, 1087599154); if (f) { cn39 = *f; cn39.next = ccx32; ccx32 = &cn39; } }
    gm_node cn40; { gm_node *f = gm_find(cx, 2126215853); if (f) { cn40 = *f; cn40.next = ccx32; ccx32 = &cn40; } }
    gm_node cn41; { gm_node *f = gm_find(cx, 2119230); if (f) { cn41 = *f; cn41.next = ccx32; ccx32 = &cn41; } }
    gm_node cn42; { gm_node *f = gm_find(cx, 734392322); if (f) { cn42 = *f; cn42.next = ccx32; ccx32 = &cn42; } }
    void * t43 = t31.code;
    gm_tljvbvj59adij t44;
    if (GM_PTR_TAGGED(t43)) {
        t44 = ((gm_tljvbvj59adij (*)(void))GM_PTR_UNTAG(t43))();
    } else {
        t44 = ((gm_tljvbvj59adij (*)(void *, gm_node *, gm_node *))t43)(t31.env, ccx32, NULL);
    }
    if (gm_unw.kind) {
        goto gm_fprop;
    }
    F.l4 = t44;
    gm_node *pn45 = gm_find(cx, 734392322);
    if (!pn45) gm_trap("no handler installed for effect `Coro`", gm_srcp0l171g2m7ho, 244, 9);
    struct gm_pr_run_coroutines_0a7hn79_sso7d0d_46 pr47 = {pn45, ((uint32_t)4294967295ULL)};
    gm_ctl_perform(pn45->fw, gm_pt_run_coroutines_0a7hn79_sso7d0d_46, &pr47, NULL);
    if (gm_unw.kind) {
        goto gm_fprop;
    }
    gm_tljvbvj59adij t48 = F.l4;
    F.l7 = t48;
gm_lb27:;
gm_fprop:;
    gm_fiber_finish(fb);
#undef F
}
